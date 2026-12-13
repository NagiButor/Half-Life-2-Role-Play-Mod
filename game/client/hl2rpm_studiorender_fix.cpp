//========= HL2RPM ============================================================//
//
// Purpose: Fix a 64-bit pointer-arithmetic bug in Valve's x64 studiorender.dll
//          (R_StudioSoftwareProcessMesh 4-vertex SSE loops for LIGHTING_SOFTWARE
//          and LIGHTING_MOUTH, e.g. citizen mouth/face SWSKIN strip groups).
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
//
//=============================================================================//

#if defined( _WIN64 )
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>
#include <string.h>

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
