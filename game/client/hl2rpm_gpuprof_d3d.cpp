//========= HL2RPM ============================================================//
//
// GPU timestamps of the frame's passes - D3D9 side (see hl2rpm_gpuprof_d3d.h).
// No precompiled header: <windows.h> / <d3d9.h> only.
//
//=============================================================================//

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>	// the IIDs of <d3d9.h> defined here (no dxguid.lib)
#include <d3d9.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#include "hl2rpm_gpuprof_d3d.h"
#include "../shared/hl2rpm_crashdebug.h"

// The normal G-buffer uses 32 bits per target. A 64-bit fourth attachment
// requires independent MRT bit depths and a renderable UNORM16x4 format.
// Query the same adapter through the runtime already loaded by Source.
bool DeferredD3D_CanStoreMotion( int adapter )
{
	HMODULE module = GetModuleHandleA( "d3d9.dll" );
	if ( !module || adapter < 0 )
		return false;
	typedef IDirect3D9 *(WINAPI *Create9Fn)( UINT );
	Create9Fn create = (Create9Fn)GetProcAddress( module, "Direct3DCreate9" );
	IDirect3D9 *api = create ? create( D3D_SDK_VERSION ) : NULL;
	if ( !api )
		return false;

	D3DCAPS9 caps;
	D3DDISPLAYMODE mode;
	const bool supported = (UINT)adapter < api->GetAdapterCount()
		&& SUCCEEDED( api->GetDeviceCaps( adapter, D3DDEVTYPE_HAL, &caps ) )
		&& caps.NumSimultaneousRTs >= 4
		&& ( caps.PrimitiveMiscCaps & D3DPMISCCAPS_MRTINDEPENDENTBITDEPTHS )
		&& SUCCEEDED( api->GetAdapterDisplayMode( adapter, &mode ) )
		&& SUCCEEDED( api->CheckDeviceFormat( adapter, D3DDEVTYPE_HAL, mode.Format,
			D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_A16B16G16R16 ) );
	api->Release();
	return supported;
}

static IDirect3DDevice9 *s_pDevice = NULL;

struct GPUProfFrameQueries_t
{
	IDirect3DQuery9 *pDisjoint;
	IDirect3DQuery9 *pFreq;
	IDirect3DQuery9 *pMarks[ GPUPROF_MAX_MARKS ];
	bool bIssued;
};
static GPUProfFrameQueries_t s_Frames[ GPUPROF_MAX_FRAMES ];
static bool s_bQueriesFailed = false;

//-----------------------------------------------------------------------------
// Memory checks without exceptions (VirtualQuery, the last readable region cached)
//-----------------------------------------------------------------------------
static const unsigned char *s_pReadBase = NULL;
static const unsigned char *s_pReadEnd = NULL;

static bool IsReadable( const void *p, unsigned int nBytes )
{
	const unsigned char *pc = (const unsigned char *)p;
	if ( pc >= s_pReadBase && pc + nBytes <= s_pReadEnd )
		return true;

	MEMORY_BASIC_INFORMATION mbi;
	if ( VirtualQuery( p, &mbi, sizeof( mbi ) ) == 0 )
		return false;
	if ( mbi.State != MEM_COMMIT || ( mbi.Protect & ( PAGE_GUARD | PAGE_NOACCESS ) ) || mbi.Protect == 0 )
		return false;
	s_pReadBase = (const unsigned char *)mbi.BaseAddress;
	s_pReadEnd = s_pReadBase + mbi.RegionSize;
	return pc + nBytes <= s_pReadEnd;
}

// The module whose image holds p, if its file name has "d3d9" in it (d3d9.dll; on Optimus laptops
// the device the game gets can be NVIDIA's wrapper, nvd3d9wrap.dll). Only such modules' objects are
// asked QueryInterface: a call through the vtable of an arbitrary C++ object would not be safe.
static HMODULE D3D9ModuleOf( const void *p, char *pszName, int nNameLen )
{
	MEMORY_BASIC_INFORMATION mbi;
	if ( VirtualQuery( p, &mbi, sizeof( mbi ) ) == 0 || mbi.Type != MEM_IMAGE || mbi.State != MEM_COMMIT )
		return NULL;
	HMODULE hMod = NULL;
	if ( !GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)p, &hMod ) || !hMod )
		return NULL;
	char szPath[ MAX_PATH ];
	if ( !GetModuleFileNameA( hMod, szPath, sizeof( szPath ) ) )
		return NULL;
	const char *pszFile = strrchr( szPath, '\\' );
	pszFile = pszFile ? pszFile + 1 : szPath;
	char szLower[ MAX_PATH ];
	int i = 0;
	for ( ; pszFile[ i ] && i < MAX_PATH - 1; i++ )
		szLower[ i ] = (char)tolower( (unsigned char)pszFile[ i ] );
	szLower[ i ] = 0;
	if ( !strstr( szLower, "d3d9" ) )
		return NULL;
	_snprintf( pszName, nNameLen, "%s", pszFile );
	return hMod;
}

static bool IsCodeOf( HMODULE hMod, UINT_PTR uAddr )
{
	HMODULE hOther = NULL;
	if ( !GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)uAddr, &hOther ) )
		return false;
	if ( hOther != hMod )
		return false;
	MEMORY_BASIC_INFORMATION mbi;
	if ( VirtualQuery( (const void *)uAddr, &mbi, sizeof( mbi ) ) == 0 )
		return false;
	return ( mbi.Protect & ( PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY ) ) != 0;
}

bool GPUProfD3D_FindDevice( char *pszInfo, int nInfoLen )
{
	if ( s_pDevice )
	{
		_snprintf( pszInfo, nInfoLen, "device %p (already found)", s_pDevice );
		return true;
	}

	const unsigned char *pStarts[ 64 ];
	unsigned int nSizes[ 64 ];
	const int nRegions = RPMCrash_GetModuleDataRegions( "shaderapidx9.dll", pStarts, nSizes, 64 );
	if ( nRegions <= 0 )
	{
		_snprintf( pszInfo, nInfoLen, "no data regions in shaderapidx9.dll" );
		return false;
	}

	int nCandidates = 0;
	char szModule[ 64 ] = "";
	char szSeen[ 160 ] = "";
	s_pReadBase = s_pReadEnd = NULL;

	for ( int r = 0; r < nRegions && !s_pDevice; r++ )
	{
		const UINT_PTR *pWords = (const UINT_PTR *)pStarts[ r ];
		const unsigned int nWords = nSizes[ r ] / sizeof( UINT_PTR );
		for ( unsigned int i = 0; i < nWords; i++ )
		{
			const UINT_PTR uObj = pWords[ i ];
			if ( uObj < 0x10000 || ( uObj & ( sizeof( UINT_PTR ) - 1 ) ) )
				continue;
			if ( !IsReadable( (const void *)uObj, sizeof( UINT_PTR ) ) )
				continue;
			const UINT_PTR uVtbl = *(const UINT_PTR *)uObj;
			if ( uVtbl < 0x10000 || ( uVtbl & ( sizeof( UINT_PTR ) - 1 ) ) || !IsReadable( (const void *)uVtbl, 3 * sizeof( UINT_PTR ) ) )
				continue;
			char szName[ 64 ];
			HMODULE hMod = D3D9ModuleOf( (const void *)uVtbl, szName, sizeof( szName ) );
			if ( !hMod )
				continue;
			// QueryInterface, AddRef, Release: code of the same module
			const UINT_PTR *pVtbl = (const UINT_PTR *)uVtbl;
			if ( !IsCodeOf( hMod, pVtbl[ 0 ] ) || !IsCodeOf( hMod, pVtbl[ 1 ] ) || !IsCodeOf( hMod, pVtbl[ 2 ] ) )
				continue;

			nCandidates++;
			if ( !strstr( szSeen, szName ) && strlen( szSeen ) + strlen( szName ) + 2 < sizeof( szSeen ) )
			{
				if ( szSeen[ 0 ] )
					strcat( szSeen, "," );
				strcat( szSeen, szName );
			}
			// the device itself, or any object of it that tells its device (surfaces, textures,
			// buffers, queries, shaders...): the engine keeps the device pointer elsewhere
			IUnknown *pUnk = (IUnknown *)uObj;
			IDirect3DDevice9 *pDev = NULL;
			const char *pszVia = NULL;
			void *pOut = NULL;
			if ( SUCCEEDED( pUnk->QueryInterface( IID_IDirect3DDevice9, &pOut ) ) && pOut )
			{
				pDev = (IDirect3DDevice9 *)pOut;
				pszVia = "device";
			}
			else if ( SUCCEEDED( pUnk->QueryInterface( IID_IDirect3DResource9, &pOut ) ) && pOut )
			{
				( (IDirect3DResource9 *)pOut )->GetDevice( &pDev );
				( (IDirect3DResource9 *)pOut )->Release();
				pszVia = "resource";
			}
			else if ( SUCCEEDED( pUnk->QueryInterface( IID_IDirect3DQuery9, &pOut ) ) && pOut )
			{
				( (IDirect3DQuery9 *)pOut )->GetDevice( &pDev );
				( (IDirect3DQuery9 *)pOut )->Release();
				pszVia = "query";
			}
			else if ( SUCCEEDED( pUnk->QueryInterface( IID_IDirect3DVertexDeclaration9, &pOut ) ) && pOut )
			{
				( (IDirect3DVertexDeclaration9 *)pOut )->GetDevice( &pDev );
				( (IDirect3DVertexDeclaration9 *)pOut )->Release();
				pszVia = "vertex declaration";
			}
			else if ( SUCCEEDED( pUnk->QueryInterface( IID_IDirect3DPixelShader9, &pOut ) ) && pOut )
			{
				( (IDirect3DPixelShader9 *)pOut )->GetDevice( &pDev );
				( (IDirect3DPixelShader9 *)pOut )->Release();
				pszVia = "pixel shader";
			}
			else if ( SUCCEEDED( pUnk->QueryInterface( IID_IDirect3DVertexShader9, &pOut ) ) && pOut )
			{
				( (IDirect3DVertexShader9 *)pOut )->GetDevice( &pDev );
				( (IDirect3DVertexShader9 *)pOut )->Release();
				pszVia = "vertex shader";
			}
			if ( pDev )
			{
				// keep our reference: the device outlives the profiler
				s_pDevice = pDev;
				_snprintf( szModule, sizeof( szModule ), "%s via %s", szName, pszVia );
				break;
			}
		}
	}

	if ( !s_pDevice )
	{
		_snprintf( pszInfo, nInfoLen, "no IDirect3DDevice9 among %d COM objects (%s) in shaderapidx9 globals", nCandidates, szSeen[ 0 ] ? szSeen : "-" );
		return false;
	}

	// is the timestamp query there at all (a NULL out pointer only asks for support)
	if ( FAILED( s_pDevice->CreateQuery( D3DQUERYTYPE_TIMESTAMP, NULL ) ) )
	{
		_snprintf( pszInfo, nInfoLen, "device %p (%s) found, but the driver has no D3DQUERYTYPE_TIMESTAMP", s_pDevice, szModule );
		s_pDevice->Release();
		s_pDevice = NULL;
		return false;
	}
	_snprintf( pszInfo, nInfoLen, "device %p of %s (%d candidates checked)", s_pDevice, szModule, nCandidates );
	return true;
}

bool GPUProfD3D_HasDevice()
{
	return s_pDevice != NULL;
}

static bool EnsureQueries( int iSlot )
{
	if ( !s_pDevice || s_bQueriesFailed || iSlot < 0 || iSlot >= GPUPROF_MAX_FRAMES )
		return false;

	GPUProfFrameQueries_t &f = s_Frames[ iSlot ];
	if ( f.pDisjoint )
		return true;

	bool bOk = SUCCEEDED( s_pDevice->CreateQuery( D3DQUERYTYPE_TIMESTAMPDISJOINT, &f.pDisjoint ) )
		&& SUCCEEDED( s_pDevice->CreateQuery( D3DQUERYTYPE_TIMESTAMPFREQ, &f.pFreq ) );
	for ( int i = 0; bOk && i < GPUPROF_MAX_MARKS; i++ )
		bOk = SUCCEEDED( s_pDevice->CreateQuery( D3DQUERYTYPE_TIMESTAMP, &f.pMarks[ i ] ) );

	if ( !bOk )
	{
		s_bQueriesFailed = true;
		return false;
	}
	return true;
}

bool GPUProfD3D_BeginFrame( int iSlot )
{
	if ( !EnsureQueries( iSlot ) )
		return false;
	GPUProfFrameQueries_t &f = s_Frames[ iSlot ];
	f.pDisjoint->Issue( D3DISSUE_BEGIN );
	f.bIssued = true;
	return true;
}

bool GPUProfD3D_Timestamp( int iSlot, int iMark )
{
	if ( iMark < 0 || iMark >= GPUPROF_MAX_MARKS || !EnsureQueries( iSlot ) )
		return false;
	s_Frames[ iSlot ].pMarks[ iMark ]->Issue( D3DISSUE_END );
	return true;
}

bool GPUProfD3D_EndFrame( int iSlot )
{
	if ( !EnsureQueries( iSlot ) )
		return false;
	GPUProfFrameQueries_t &f = s_Frames[ iSlot ];
	f.pFreq->Issue( D3DISSUE_END );
	f.pDisjoint->Issue( D3DISSUE_END );
	return true;
}

int GPUProfD3D_Collect( int iSlot, int nMarks, unsigned __int64 *pTicks, unsigned __int64 *pFreq )
{
	if ( !s_pDevice || iSlot < 0 || iSlot >= GPUPROF_MAX_FRAMES )
		return -1;
	GPUProfFrameQueries_t &f = s_Frames[ iSlot ];
	if ( !f.pDisjoint || !f.bIssued )
		return -1;

	// no D3DGETDATA_FLUSH: never wait for the GPU here
	BOOL bDisjoint = TRUE;
	HRESULT hr = f.pDisjoint->GetData( &bDisjoint, sizeof( bDisjoint ), 0 );
	if ( hr == S_FALSE )
		return 0;
	if ( hr != S_OK )
	{
		f.bIssued = false;
		return -1;
	}
	UINT64 uFreq = 0;
	hr = f.pFreq->GetData( &uFreq, sizeof( uFreq ), 0 );
	if ( hr == S_FALSE )
		return 0;
	if ( hr != S_OK || bDisjoint || uFreq == 0 )
	{
		f.bIssued = false;
		return -1;
	}

	if ( nMarks > GPUPROF_MAX_MARKS )
		nMarks = GPUPROF_MAX_MARKS;
	for ( int i = 0; i < nMarks; i++ )
	{
		UINT64 uTick = 0;
		hr = f.pMarks[ i ]->GetData( &uTick, sizeof( uTick ), 0 );
		if ( hr == S_FALSE )
			return 0;
		if ( hr != S_OK )
		{
			f.bIssued = false;
			return -1;
		}
		pTicks[ i ] = uTick;
	}
	*pFreq = uFreq;
	f.bIssued = false;
	return 1;
}

// Small independent surface rather than a D3DUSAGE_RENDERTARGET texture:
// the latter cannot be locked. Capture only the displayed color buffer. Do
// not change render states or hold a reference to the engine back buffer.
static IDirect3DSurface9 *s_thumb = NULL;
static IDirect3DQuery9 *s_thumbFence = NULL;

void GPUThumbD3D_Release()
{
	if ( s_thumbFence ) s_thumbFence->Release();
	if ( s_thumb ) s_thumb->Release();
	s_thumbFence = NULL;
	s_thumb = NULL;
}

static bool GPUThumbD3D_Start( int x, int y, int width, int height, int w, int h )
{
	IDirect3DSurface9 *src = NULL;
	if ( !s_pDevice || FAILED( s_pDevice->GetRenderTarget( 0, &src ) ) || !src )
		return false;
	D3DSURFACE_DESC desc;
	const RECT rect = { x, y, x + width, y + height };
	const bool ok = SUCCEEDED( src->GetDesc( &desc ) ) &&
		( desc.Format == D3DFMT_X8R8G8B8 || desc.Format == D3DFMT_A8R8G8B8 ) &&
		desc.MultiSampleType == D3DMULTISAMPLE_NONE &&
		x >= 0 && y >= 0 && rect.right <= (int)desc.Width && rect.bottom <= (int)desc.Height &&
		SUCCEEDED( s_pDevice->CreateRenderTarget( w, h, desc.Format, D3DMULTISAMPLE_NONE,
			0, TRUE, &s_thumb, NULL ) ) &&
		SUCCEEDED( s_pDevice->CreateQuery( D3DQUERYTYPE_EVENT, &s_thumbFence ) ) &&
		SUCCEEDED( s_pDevice->StretchRect( src, &rect, s_thumb, NULL, D3DTEXF_LINEAR ) ) &&
		SUCCEEDED( s_thumbFence->Issue( D3DISSUE_END ) );
	src->Release();
	return ok;
}

int GPUThumbD3D_Step( int step, int x, int y, int width, int height, int w, int h, unsigned char *rgb )
{
	if ( step == 0 )
	{
		GPUThumbD3D_Release();
		if ( GPUThumbD3D_Start( x, y, width, height, w, h ) )
			return 0;
	}
	else if ( s_thumb && s_thumbFence && step <= 30 )
	{
		// No D3DGETDATA_FLUSH. Let presentation advance the GPU.
		const HRESULT hr = s_thumbFence->GetData( NULL, 0, 0 );
		if ( hr == S_FALSE )
			return 0;
		if ( hr == S_OK )
		{
			D3DLOCKED_RECT lock;
			const HRESULT result = s_thumb->LockRect( &lock, NULL, D3DLOCK_READONLY | D3DLOCK_DONOTWAIT );
			if ( result == D3DERR_WASSTILLDRAWING )
				return 0;
			if ( SUCCEEDED( result ) )
			{
				for ( int row = 0; row < h; ++row )
				{
					const unsigned char *src = (const unsigned char *)lock.pBits + row * lock.Pitch;
					for ( int col = 0; col < w; ++col, src += 4 )
					{
						*rgb++ = src[2];
						*rgb++ = src[1];
						*rgb++ = src[0];
					}
				}
				s_thumb->UnlockRect();
				GPUThumbD3D_Release();
				return 1;
			}
		}
	}
	GPUThumbD3D_Release();
	return -1;
}

void GPUProfD3D_Release()
{
	for ( int s = 0; s < GPUPROF_MAX_FRAMES; s++ )
	{
		GPUProfFrameQueries_t &f = s_Frames[ s ];
		if ( f.pDisjoint ) f.pDisjoint->Release();
		if ( f.pFreq ) f.pFreq->Release();
		for ( int i = 0; i < GPUPROF_MAX_MARKS; i++ )
		{
			if ( f.pMarks[ i ] )
				f.pMarks[ i ]->Release();
		}
		memset( &f, 0, sizeof( f ) );
	}
	s_bQueriesFailed = false;
}

//-----------------------------------------------------------------------------
// HL2RPM: Fix a 64-bit pointer-arithmetic bug in Valve's x64 studiorender.dll
// (R_StudioSoftwareProcessMesh 4-vertex SSE loops for LIGHTING_SOFTWARE and
// LIGHTING_MOUTH, e.g. citizen mouth/face SWSKIN strip groups).
//
// In the 64-bit port, the 4-vertex memcpy loop computes vertex 1..3 target
// addresses using `m_pCurrPosition + k * m_VertexSize_Position` where
// m_pCurrPosition is `float*` and m_VertexSize_Position is in BYTES, scaling
// offsets by 4x (`leaq (%rax,%r8,4), %rcx` / `leaq (%rax,%rcx,4), %rcx`).
// This leaves 3 of every 4 SWSKIN vertices uninitialized in the dynamic VB
// (causing stretched mouth/face ribbons and corrupted shadows) and writes up
// to 12*stride bytes past the current position.
//
// We scan studiorender.dll's .text section for the exact 4-memcpy + advance
// sequence (verifying all 4 calls target the same memcpy and the trailing
// pointer advance adds 4*stride bytes) and patch only the three SIB scale
// bits from x4 (0x80/0x88) to x1 (0x00/0x08). If Valve fixes studiorender.dll
// in a future update, the pattern will not match and this becomes a safe no-op.
//-----------------------------------------------------------------------------
#if defined( _WIN64 )
static bool MatchLeaRdx( const unsigned char *p, size_t nAvail, size_t &nLen )
{
	// Matches `48 8d 54 24 xx` (leaq disp8(%rsp), %rdx) or `48 8d 55 xx` (leaq disp8(%rbp), %rdx)
	if ( nAvail >= 5 && p[0] == 0x48 && p[1] == 0x8D && p[2] == 0x54 && p[3] == 0x24 )
	{
		nLen = 5;
		return true;
	}
	if ( nAvail >= 4 && p[0] == 0x48 && p[1] == 0x8D && p[2] == 0x55 )
	{
		nLen = 4;
		return true;
	}
	return false;
}

static bool ReadCallTarget( const unsigned char *p, size_t nAvail, uintptr_t &target )
{
	if ( nAvail < 5 || p[0] != 0xE8 )
		return false;
	int rel = 0;
	memcpy( &rel, p + 1, sizeof( rel ) );
	target = (uintptr_t)( p + 5 ) + (intptr_t)rel;
	return true;
}

int HL2RPM_FixStudioRenderX64SWSkin()
{
	HMODULE hMod = GetModuleHandleA( "studiorender.dll" );
	if ( !hMod )
		return 0;

	const unsigned char *pBase = (const unsigned char *)hMod;
	const IMAGE_DOS_HEADER *pDos = (const IMAGE_DOS_HEADER *)pBase;
	if ( pDos->e_magic != IMAGE_DOS_SIGNATURE )
		return 0;

	const IMAGE_NT_HEADERS64 *pNt = (const IMAGE_NT_HEADERS64 *)( pBase + pDos->e_lfanew );
	if ( pNt->Signature != IMAGE_NT_SIGNATURE )
		return 0;

	const IMAGE_SECTION_HEADER *pSec = IMAGE_FIRST_SECTION( pNt );
	unsigned char *pText = NULL;
	size_t nTextSize = 0;
	for ( WORD s = 0; s < pNt->FileHeader.NumberOfSections; ++s )
	{
		if ( memcmp( pSec[s].Name, ".text\0\0\0", 8 ) == 0 )
		{
			pText = (unsigned char *)( pBase + pSec[s].VirtualAddress );
			nTextSize = pSec[s].Misc.VirtualSize;
			break;
		}
	}
	if ( !pText || nTextSize < 160 )
		return 0;

	int nPatched = 0;
	for ( size_t i = 0; i + 150 < nTextSize; ++i )
	{
		// Start: 4c 63 (86|83) 58 01 00 00   movslq 0x158(%rsi|%rbx), %r8
		if ( pText[i] != 0x4C || pText[i + 1] != 0x63 )
			continue;
		unsigned char reg = pText[i + 2];
		if ( reg != 0x86 && reg != 0x83 )
			continue;
		if ( pText[i + 3] != 0x58 || pText[i + 4] != 0x01 || pText[i + 5] != 0x00 || pText[i + 6] != 0x00 )
			continue;

		size_t cur = i + 7;
		size_t leaLen = 0;
		if ( !MatchLeaRdx( pText + cur, nTextSize - cur, leaLen ) )
			continue;
		cur += leaLen;

		// 48 8b (reg+8) 60 02 00 00   movq 0x260(%reg), %rcx
		if ( pText[cur] != 0x48 || pText[cur + 1] != 0x8B || pText[cur + 2] != (unsigned char)( reg + 8 ) ||
			pText[cur + 3] != 0x60 || pText[cur + 4] != 0x02 || pText[cur + 5] != 0x00 || pText[cur + 6] != 0x00 )
			continue;
		cur += 7;

		uintptr_t pMemcpy = 0;
		if ( !ReadCallTarget( pText + cur, nTextSize - cur, pMemcpy ) )
			continue;
		cur += 5;

		// --- Vertex 1 ---
		// 4c 63 reg 58 01 00 00   movslq 0x158(%reg), %r8
		if ( pText[cur] != 0x4C || pText[cur + 1] != 0x63 || pText[cur + 2] != reg ||
			pText[cur + 3] != 0x58 || pText[cur + 4] != 0x01 || pText[cur + 5] != 0x00 || pText[cur + 6] != 0x00 )
			continue;
		cur += 7;

		if ( !MatchLeaRdx( pText + cur, nTextSize - cur, leaLen ) )
			continue;
		cur += leaLen;

		// 48 8b reg 60 02 00 00   movq 0x260(%reg), %rax
		if ( pText[cur] != 0x48 || pText[cur + 1] != 0x8B || pText[cur + 2] != reg ||
			pText[cur + 3] != 0x60 || pText[cur + 4] != 0x02 || pText[cur + 5] != 0x00 || pText[cur + 6] != 0x00 )
			continue;
		cur += 7;

		// BUG 1: 4a 8d 0c 80   leaq (%rax,%r8,4), %rcx
		if ( pText[cur] != 0x4A || pText[cur + 1] != 0x8D || pText[cur + 2] != 0x0C || pText[cur + 3] != 0x80 )
			continue;
		size_t sib1 = cur + 3;
		cur += 4;

		uintptr_t t1 = 0;
		if ( !ReadCallTarget( pText + cur, nTextSize - cur, t1 ) || t1 != pMemcpy )
			continue;
		cur += 5;

		// --- Vertex 2 ---
		// 48 63 reg 58 01 00 00   movslq 0x158(%reg), %rax
		if ( pText[cur] != 0x48 || pText[cur + 1] != 0x63 || pText[cur + 2] != reg ||
			pText[cur + 3] != 0x58 || pText[cur + 4] != 0x01 || pText[cur + 5] != 0x00 || pText[cur + 6] != 0x00 )
			continue;
		cur += 7;

		if ( !MatchLeaRdx( pText + cur, nTextSize - cur, leaLen ) )
			continue;
		cur += leaLen;

		// 4c 8b c0 03 c0 48 63 c8   movq %rax,%r8; addl %eax,%eax; movslq %eax,%rcx
		if ( pText[cur] != 0x4C || pText[cur + 1] != 0x8B || pText[cur + 2] != 0xC0 ||
			pText[cur + 3] != 0x03 || pText[cur + 4] != 0xC0 ||
			pText[cur + 5] != 0x48 || pText[cur + 6] != 0x63 || pText[cur + 7] != 0xC8 )
			continue;
		cur += 8;

		// 48 8b reg 60 02 00 00   movq 0x260(%reg), %rax
		if ( pText[cur] != 0x48 || pText[cur + 1] != 0x8B || pText[cur + 2] != reg ||
			pText[cur + 3] != 0x60 || pText[cur + 4] != 0x02 || pText[cur + 5] != 0x00 || pText[cur + 6] != 0x00 )
			continue;
		cur += 7;

		// BUG 2: 48 8d 0c 88   leaq (%rax,%rcx,4), %rcx
		if ( pText[cur] != 0x48 || pText[cur + 1] != 0x8D || pText[cur + 2] != 0x0C || pText[cur + 3] != 0x88 )
			continue;
		size_t sib2 = cur + 3;
		cur += 4;

		uintptr_t t2 = 0;
		if ( !ReadCallTarget( pText + cur, nTextSize - cur, t2 ) || t2 != pMemcpy )
			continue;
		cur += 5;

		// --- Vertex 3 ---
		// 48 63 reg 58 01 00 00   movslq 0x158(%reg), %rax
		if ( pText[cur] != 0x48 || pText[cur + 1] != 0x63 || pText[cur + 2] != reg ||
			pText[cur + 3] != 0x58 || pText[cur + 4] != 0x01 || pText[cur + 5] != 0x00 || pText[cur + 6] != 0x00 )
			continue;
		cur += 7;

		if ( !MatchLeaRdx( pText + cur, nTextSize - cur, leaLen ) )
			continue;
		cur += leaLen;

		// 4c 8b c0 8d 04 40 48 63 c8   movq %rax,%r8; leal (%rax,%rax,2),%eax; movslq %eax,%rcx
		if ( pText[cur] != 0x4C || pText[cur + 1] != 0x8B || pText[cur + 2] != 0xC0 ||
			pText[cur + 3] != 0x8D || pText[cur + 4] != 0x04 || pText[cur + 5] != 0x40 ||
			pText[cur + 6] != 0x48 || pText[cur + 7] != 0x63 || pText[cur + 8] != 0xC8 )
			continue;
		cur += 9;

		// 48 8b reg 60 02 00 00   movq 0x260(%reg), %rax
		if ( pText[cur] != 0x48 || pText[cur + 1] != 0x8B || pText[cur + 2] != reg ||
			pText[cur + 3] != 0x60 || pText[cur + 4] != 0x02 || pText[cur + 5] != 0x00 || pText[cur + 6] != 0x00 )
			continue;
		cur += 7;

		// BUG 3: 48 8d 0c 88   leaq (%rax,%rcx,4), %rcx
		if ( pText[cur] != 0x48 || pText[cur + 1] != 0x8D || pText[cur + 2] != 0x0C || pText[cur + 3] != 0x88 )
			continue;
		size_t sib3 = cur + 3;
		cur += 4;

		uintptr_t t3 = 0;
		if ( !ReadCallTarget( pText + cur, nTextSize - cur, t3 ) || t3 != pMemcpy )
			continue;
		cur += 5;

		// --- Trailing byte-stride advance (confirms 0x158 is in bytes!) ---
		// 8b reg 58 01 00 00 c1 e0 02 48 98 48 01 reg 60 02 00 00
		if ( cur + 18 > nTextSize ||
			pText[cur] != 0x8B || pText[cur + 1] != reg ||
			pText[cur + 2] != 0x58 || pText[cur + 3] != 0x01 || pText[cur + 4] != 0x00 || pText[cur + 5] != 0x00 ||
			pText[cur + 6] != 0xC1 || pText[cur + 7] != 0xE0 || pText[cur + 8] != 0x02 ||
			pText[cur + 9] != 0x48 || pText[cur + 10] != 0x98 ||
			pText[cur + 11] != 0x48 || pText[cur + 12] != 0x01 || pText[cur + 13] != reg ||
			pText[cur + 14] != 0x60 || pText[cur + 15] != 0x02 || pText[cur + 16] != 0x00 || pText[cur + 17] != 0x00 )
			continue;

		DWORD dwOldProt = 0;
		size_t nPatchSpan = ( sib3 - sib1 ) + 1;
		if ( VirtualProtect( pText + sib1, nPatchSpan, PAGE_EXECUTE_READWRITE, &dwOldProt ) )
		{
			pText[sib1] = 0x00; // leaq (%rax,%r8,1), %rcx
			pText[sib2] = 0x08; // leaq (%rax,%rcx,1), %rcx
			pText[sib3] = 0x08; // leaq (%rax,%rcx,1), %rcx
			DWORD dwDummy = 0;
			VirtualProtect( pText + sib1, nPatchSpan, dwOldProt, &dwDummy );
			FlushInstructionCache( GetCurrentProcess(), pText + sib1, nPatchSpan );
			++nPatched;
		}
		i = cur + 17;
	}

	return nPatched;
}
#else
int HL2RPM_FixStudioRenderX64SWSkin()
{
	return 0;
}
#endif
