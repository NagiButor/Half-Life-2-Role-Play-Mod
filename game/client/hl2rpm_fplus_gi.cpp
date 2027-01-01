//========= HL2RPM ============================================================//
//
// Purpose: Forward+ Baked Per-ToD 3D SH Irradiance Volume (.fpgi) +
//          Per-Time-of-Day Parallax-Corrected Cubemaps (PCC).
//
// Part A (.fpgi 3D SH GI):
//   - Disk cache: maps/fpgi/<mapname>.fpgi (versioned header + BSP size/hash).
//   - Up to 48x48x16 probes over playable world bounds (64-128u spacing).
//   - 8 ToD slots (00:00, 05:30, 08:30, 12:00, 16:00, 18:15, 20:00, Overcast)
//     + separate static local BSP map lamps layer (LUMP_WORLDLIGHTS).
//   - 2-bounce radiosity: Fibonacci sphere raytracing -> sky visibility +
//     1st-bounce sunlit wall albedo (IMaterial::GetReflectivity) -> 2nd-bounce
//     wall-aware LOS-gated spatial diffusion across neighboring valid probes.
//   - Packs each slot as 2x2 RGBA16F texels/probe (pre-convolved L1 SH R/G/B +
//     DominantOpenDir.xyz / ProbeValid_SkyVis.w) and blends on GPU in 1 pass
//     via FPLUS_GI_BLEND into _rt_FPlusGIActive (~0.05 ms).
//
// Part B (Per-ToD PCC Cubemaps):
//   - Discovers probes from BSP LUMP_CUBEMAPS + material scanner, computes
//     room AABB / Lagarde OBB bounds.
//   - Stepped non-blocking 6-face 128x128 capture for 5 key ToD slots
//     (Night 00:00, Dawn 05:30, Day 12:00, Sunset 18:15, Overcast), Karis 2013
//     Hammersley GGX roughness prefiltering for mips 0..5, serialized directly
//     as standard cubemap .vtf via IVTFTexture to
//     materials/maps/<mapname>/fplus_tod/cX_Y_Z_t<k>.vtf.
//   - Runtime smooth crossfade via ForwardPlus_GetToDCubemaps().
//
//=============================================================================//

#include "cbase.h"
#include "hl2rpm_fplus_gi.h"
#include "hl2rpm_pcc_cycle.h"
#include "hl2rpm_fplus_sky.h"
#include "hl2rpm_forwardplus.h"

#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_map_lighting.h"
#include "deferred/deferred_occlusion.h"
#include "deferred/deferred_probe_bake.h"
#include "timecycle/env_timecycle.h"

#include "bspfile.h"
#include "mapentities_shared.h"
#include "filesystem.h"
#include "hl2rpm_map_inputs.h"
#include "vtf/vtf.h"
#include "bitmap/imageformat.h"
#include "tier1/utlbuffer.h"
#include "tier1/utldict.h"
#include "tier1/KeyValues.h"
#include "tier1/callqueue.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imesh.h"
#include "ivrenderview.h"
#include "clientleafsystem.h"
#include "engine/IStaticPropMgr.h"
#include "view_shared.h"
#include "igamesystem.h"

#include <math.h>
#include <string.h>
#include <stdlib.h>

#include "tier0/memdbgon.h"

// ---------------------------------------------------------------------------
// ConVars for GI & PCC baking
// ---------------------------------------------------------------------------
static ConVar r_forwardplus_gi_spacing( "r_forwardplus_gi_spacing", "96", FCVAR_ARCHIVE,
	"Forward+ .fpgi baker: target probe grid spacing in world units (64..128)", true, 64.0f, true, 256.0f );
static ConVar r_forwardplus_gi_rays( "r_forwardplus_gi_rays", "48", FCVAR_ARCHIVE,
	"Forward+ .fpgi baker: Fibonacci sphere rays per probe (24..128)", true, 24.0f, true, 128.0f );
static ConVar r_forwardplus_gi_budget_ms( "r_forwardplus_gi_budget_ms", "14.0", FCVAR_ARCHIVE,
	"Forward+ .fpgi baker: max CPU milliseconds per frame during interactive bake", true, 2.0f, true, 100.0f );
static ConVar r_forwardplus_gi_bounce_gain( "r_forwardplus_gi_bounce_gain", "1.15", FCVAR_ARCHIVE,
	"Forward+ .fpgi baker: indirect bounce radiance multiplier", true, 0.25f, true, 3.0f );
static ConVar r_forwardplus_gi_lamp_scale( "r_forwardplus_gi_lamp_scale", "1.0", FCVAR_ARCHIVE,
	"Forward+ .fpgi: static BSP map lamp SH intensity scale", true, 0.0f, true, 3.0f );
static ConVar r_forwardplus_gi_autobake( "r_forwardplus_gi_autobake", "0", FCVAR_ARCHIVE,
	"Forward+ .fpgi: automatically start non-blocking GI bake on maps without a cached .fpgi file" );

// ---------------------------------------------------------------------------
// Constants & ToD slot schedules
// ---------------------------------------------------------------------------
static const int kGIMaxDimX = 48;
static const int kGIMaxDimY = 48;
static const int kGIMaxDimZ = 16;
static const int kGISlicesPerRow = 4;
static const int kGIAtlasMaxW = kGISlicesPerRow * kGIMaxDimX * 2; // 384
static const int kGIAtlasMaxH = ( kGIMaxDimZ / kGISlicesPerRow ) * kGIMaxDimY * 2; // 384

static const float s_GISlotHours[FPLUS_GI_TOD_SLOTS] =
{
	0.0f,   // 0: Midnight
	5.5f,   // 1: Pre-Dawn
	8.5f,   // 2: Morning
	12.0f,  // 3: Noon
	16.0f,  // 4: Late Afternoon / Golden
	18.25f, // 5: Sunset
	20.0f,  // 6: Deep Dusk
	12.0f,  // 7: Overcast (FPLUS_GI_SLOT_OVERCAST)
};
static const float s_GISlotOvercast[FPLUS_GI_TOD_SLOTS] =
{
	0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f
};

// 5 PCC Cubemap slots: Night 00:00, Dawn 05:30, Day 12:00, Sunset 18:15, Overcast
static const float s_PCCSlotHours[FPLUS_PCC_TOD_SLOTS] =
{
	0.0f,   // 0: Night
	5.5f,   // 1: Dawn
	12.0f,  // 2: Day
	18.25f, // 3: Sunset
	12.0f,  // 4: Overcast (FPLUS_PCC_SLOT_OVERCAST)
};
static const float s_PCCSlotOvercast[FPLUS_PCC_TOD_SLOTS] =
{
	0.0f, 0.10f, 0.0f, 0.15f, 1.0f
};
static const char *s_PCCSlotLabels[FPLUS_PCC_TOD_SLOTS] =
{
	"Night", "Dawn", "Day", "Sunset", "Overcast"
};

static const int kPCCCubeRes = 128;
static const int kPCCCubeMips = 8; // 128, 64, 32, 16, 8, 4, 2, 1

// ---------------------------------------------------------------------------
// FP16 packing helpers for compact .fpgi disk storage
// ---------------------------------------------------------------------------
static uint16 FloatToHalf( float f )
{
	if ( !IsFinite( f ) ) // NaN / Inf guard
		return 0;
	f = clamp( f, -65000.0f, 65000.0f );

	union { float fv; uint32 u; } conv;
	conv.fv = f;
	uint32 x = conv.u;

	uint32 sign = ( x >> 16 ) & 0x8000u;
	int exp = (int)( ( x >> 23 ) & 0xFFu ) - 127 + 15;
	uint32 mant = x & 0x007FFFFFu;

	if ( exp <= 0 )
	{
		if ( exp < -10 )
			return (uint16)sign;
		mant = ( mant | 0x00800000u ) >> ( 1 - exp );
		return (uint16)( sign | ( ( mant + 0x00001000u ) >> 13 ) );
	}
	if ( exp >= 31 )
	{
		return (uint16)( sign | 0x7BFFu ); // max finite half
	}
	return (uint16)( sign | ( (uint32)exp << 10 ) | ( ( mant + 0x00001000u ) >> 13 ) );
}

static float HalfToFloat( uint16 h )
{
	uint32 sign = ( (uint32)( h & 0x8000u ) ) << 16;
	uint32 exp  = ( h >> 10 ) & 0x1Fu;
	uint32 mant = h & 0x03FFu;

	union { float fv; uint32 u; } conv;
	if ( exp == 0 )
	{
		if ( mant == 0 )
		{
			conv.u = sign;
			return conv.fv;
		}
		// Subnormal
		float val = (float)mant * ( 1.0f / 16777216.0f ); // mant * 2^-24
		return sign ? -val : val;
	}
	if ( exp == 31 )
	{
		conv.u = sign | 0x7F800000u;
		return 0.0f;
	}
	conv.u = sign | ( ( exp + ( 127 - 15 ) ) << 23 ) | ( mant << 13 );
	return conv.fv;
}

static inline float GISmoothStep01( float x )
{
	x = clamp( x, 0.0f, 1.0f );
	return x * x * ( 3.0f - 2.0f * x );
}

static inline float GILuminance( const Vector &c )
{
	return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f;
}

static inline float SRGBByteToLin( unsigned char b )
{
	float s = (float)b * ( 1.0f / 255.0f );
	return ( s <= 0.04045f ) ? ( s / 12.92f ) : powf( ( s + 0.055f ) / 1.055f, 2.4f );
}

static inline float SanitizeCubemapLinear( float v )
{
	if ( !IsFinite( v ) || v < 0.0f )
		return 0.0f;
	return Min( v, 8.0f );
}

static inline unsigned char LinToSRGBByte( float c )
{
	if ( !IsFinite( c ) )
		return 0;
	c = clamp( c, 0.0f, 1.0f );
	float s = ( c <= 0.0031308f ) ? ( c * 12.92f ) : ( 1.055f * powf( c, 1.0f / 2.4f ) - 0.055f );
	return (unsigned char)clamp( (int)( s * 255.0f + 0.5f ), 0, 255 );
}

// ---------------------------------------------------------------------------
// Pre-convolved L1 SH structure for one probe (3 float4s: R, G, B)
// Evaluation in PS3.0: irradiance = max(0, dot(sh, float4(1, N.x, N.y, N.z)))
// ---------------------------------------------------------------------------
struct ProbeSH_t
{
	Vector4D shR;
	Vector4D shG;
	Vector4D shB;

	void Zero()
	{
		shR.Init( 0.0f, 0.0f, 0.0f, 0.0f );
		shG.Init( 0.0f, 0.0f, 0.0f, 0.0f );
		shB.Init( 0.0f, 0.0f, 0.0f, 0.0f );
	}

	// Accumulate directional radiance L arriving from unit direction D with solid angle dOmega
	inline void AddRadiance( const Vector &D, const Vector &L, float flSolidAngle )
	{
		const float w0 = flSolidAngle * ( 1.0f / ( 4.0f * M_PI_F ) );
		const float w1 = flSolidAngle * ( 1.0f / ( 2.0f * M_PI_F ) );
		shR.x += L.x * w0; shR.y += L.x * D.x * w1; shR.z += L.x * D.y * w1; shR.w += L.x * D.z * w1;
		shG.x += L.y * w0; shG.y += L.y * D.x * w1; shG.z += L.y * D.y * w1; shG.w += L.y * D.z * w1;
		shB.x += L.z * w0; shB.y += L.z * D.x * w1; shB.z += L.z * D.y * w1; shB.w += L.z * D.z * w1;
	}

	// Accumulate direct irradiance E (e.g. from a point/spot lamp) arriving from unit direction D
	inline void AddDirectIrradiance( const Vector &D, const Vector &E )
	{
		// L1 projection of max(dot(N, D), 0) = 0.25 + 0.5 * dot(N, D)
		shR.x += E.x * 0.25f; shR.y += E.x * D.x * 0.5f; shR.z += E.x * D.y * 0.5f; shR.w += E.x * D.z * 0.5f;
		shG.x += E.y * 0.25f; shG.y += E.y * D.x * 0.5f; shG.z += E.y * D.y * 0.5f; shG.w += E.y * D.z * 0.5f;
		shB.x += E.z * 0.25f; shB.y += E.z * D.x * 0.5f; shB.z += E.z * D.y * 0.5f; shB.w += E.z * D.z * 0.5f;
	}

	inline Vector Evaluate( const Vector &N ) const
	{
		float r = shR.x + shR.y * N.x + shR.z * N.y + shR.w * N.z;
		float g = shG.x + shG.y * N.x + shG.z * N.y + shG.w * N.z;
		float b = shB.x + shB.y * N.x + shB.z * N.y + shB.w * N.z;
		return Vector( Max( r, 0.0f ), Max( g, 0.0f ), Max( b, 0.0f ) );
	}

	static inline void ClampChannelL1( Vector4D &sh, float flMaxSH )
	{
		sh.x = IsFinite( sh.x ) ? clamp( sh.x, 0.0f, flMaxSH ) : 0.0f;
		sh.y = IsFinite( sh.y ) ? clamp( sh.y, -flMaxSH, flMaxSH ) : 0.0f;
		sh.z = IsFinite( sh.z ) ? clamp( sh.z, -flMaxSH, flMaxSH ) : 0.0f;
		sh.w = IsFinite( sh.w ) ? clamp( sh.w, -flMaxSH, flMaxSH ) : 0.0f;

		// Defense-in-depth alongside Geomerics nonlinear SH (fplus_common_fxc.h):
		// Bound |L1| <= 1.8 * L0 so directional SH magnitude stays physically well-behaved
		// and prevents extreme negative ringing on unidirectional tunnel/window probes.
		const float flMaxL1 = sh.x * 1.8f;
		const float flLenSq = sh.y * sh.y + sh.z * sh.z + sh.w * sh.w;
		if ( flLenSq > flMaxL1 * flMaxL1 )
		{
			const float flScale = ( flLenSq > 1e-10f ) ? ( flMaxL1 / sqrtf( flLenSq ) ) : 0.0f;
			sh.y *= flScale;
			sh.z *= flScale;
			sh.w *= flScale;
		}
	}

	inline void ClampFinite()
	{
		const float kMaxSH = 16.0f;
		ClampChannelL1( shR, kMaxSH );
		ClampChannelL1( shG, kMaxSH );
		ClampChannelL1( shB, kMaxSH );
	}
};

// ---------------------------------------------------------------------------
// .fpgi Disk Cache File Format
// ---------------------------------------------------------------------------
#define FPGI_MAGIC   0x49475046u // 'FPGI' little-endian
#define FPGI_VERSION 1u
// Optional v1 marker. The SH layout is unchanged. Older readers already
// combine the time-of-day and fixed layers and can ignore this tag.
static const uint32 kWindowLayers = 0x314c5944u; // DYL1

#pragma pack(push, 1)
struct FPGIFileHeader_t
{
	uint32 uMagic;
	uint32 uVersion;
	uint32 uBspFileSize;
	uint32 uBspHash;
	float  flGridOrigin[3];
	float  flGridMax[3];
	int32  nDims[3];
	int32  nSlots;
	int32  nValidProbes;
	uint32 uReserved[4];
};
#pragma pack(pop)

// ---------------------------------------------------------------------------
// GI Volume Runtime Storage & GPU Render Targets
// ---------------------------------------------------------------------------
struct GIVolumeData_t
{
	bool   bLoaded;
	bool   windowLayers;
	Vector vecOrigin;
	Vector vecMax;
	int    nDims[3];
	int    nTotalProbes;
	int    nValidProbes;

	// Per-probe metadata: (openDir.x, openDir.y, openDir.z, valid ? skyVis : -1.0f)
	CUtlVector< Vector4D > vecMeta;
	// Separate static BSP map lamps SH layer (size = nTotalProbes)
	CUtlVector< ProbeSH_t > staticLamps;
	// 8 ToD slots (size = FPLUS_GI_TOD_SLOTS * nTotalProbes)
	CUtlVector< ProbeSH_t > todSlots;

	void Clear()
	{
		bLoaded = false;
		windowLayers = false;
		vecOrigin.Init();
		vecMax.Init();
		nDims[0] = nDims[1] = nDims[2] = 0;
		nTotalProbes = 0;
		nValidProbes = 0;
		vecMeta.Purge();
		staticLamps.Purge();
		todSlots.Purge();
	}
};

static GIVolumeData_t s_GIVolume;
static ForwardPlus_GIGridInfo_t s_GIGridInfo;

// GPU Render Targets (5x 384x384 RGBA16F = 5.6 MiB total VRAM, allocated when Forward+ active)
static CTextureReference s_rtGIActive;
static CTextureReference s_rtGISlotA;
static CTextureReference s_rtGISlotB;
static CTextureReference s_rtGIOvercast;
static CTextureReference s_rtGIStaticLamps;
static CTextureReference s_rtCubeFace;     // 128x128 BGRA8888 RT for PCC cubemap capture
static bool s_bGIRTsReady = false;

static IMaterial *s_pMatGIUpload = NULL;   // DEFERRED_GI_UPLOAD
static IMaterial *s_pMatGIBlend = NULL;    // FPLUS_GI_BLEND
static bool s_bGIMaterialsInit = false;
static bool s_bGIBlendShaderAvail = false;

// GPU upload/blend cache tracking
static int   s_iUploadedSlotA = -1;
static int   s_iUploadedSlotB = -1;
static bool  s_bUploadedStatic = false;
static bool  s_bGIBlendDirty = true;
static float s_flLastBlendHour = -100.0f;
static float s_flLastBlendOvercast = -100.0f;
static bool  s_bForcedToDOverride = false;

// ---------------------------------------------------------------------------
// Incremental Non-Blocking GI Baker State Machine
// ---------------------------------------------------------------------------
enum GIBakePhase_e
{
	GIBAKE_IDLE = 0,
	GIBAKE_PLACE_PROBES,
	GIBAKE_NEIGHBOR_LOS,
	GIBAKE_RAYTRACE_AND_BOUNCE1,
	GIBAKE_STATIC_LAMPS,
	GIBAKE_DIFFUSE_BOUNCE2,
	GIBAKE_SAVE_AND_UPLOAD
};

struct GIBakeSlotLighting_t
{
	Vector vecSunDir;
	Vector vecSunColor;
	Vector vecSkyZenith;
	Vector vecSkyHorizon;
	Vector vecGround;
};

struct GIBakeState_t
{
	GIBakePhase_e ePhase;
	int  iCursor;
	int  iDiffusionPass;
	int  nRays;
	bool bChainPCCAfterGI;
	double flStartTime;

	Vector vecOrigin;
	Vector vecMax;
	Vector vecSpacing;
	int    nDims[3];
	int    nTotalProbes;
	int    nValidProbes;

	CUtlVector< Vector >   vecProbePos;     // snapped open-space probe position
	CUtlVector< uint8 >    bProbeValid;
	CUtlVector< uint8 >    uNeighborMask;   // bits 0..5 = +X,-X,+Y,-Y,+Z,-Z unobstructed LOS
	CUtlVector< Vector4D > vecMeta;
	CUtlVector< ProbeSH_t > staticLamps;
	CUtlVector< ProbeSH_t > todSlots;
	CUtlVector< ProbeSH_t > diffuseScratch;
	CUtlVector< Vector >   vecFibDirs;
	CUtlVector< dworldlight_t > bspLamps;
	CUtlDict< Vector, int > materialAlbedoCache;

	GIBakeSlotLighting_t slotLights[FPLUS_GI_TOD_SLOTS];
	CUtlVector<byte> windowLamp;
	int windowCount;
	float windowScale[FPLUS_GI_TOD_SLOTS];

	void Reset()
	{
		ePhase = GIBAKE_IDLE;
		iCursor = 0;
		iDiffusionPass = 0;
		nRays = 48;
		bChainPCCAfterGI = false;
		nTotalProbes = 0;
		nValidProbes = 0;
		vecProbePos.Purge();
		bProbeValid.Purge();
		uNeighborMask.Purge();
		vecMeta.Purge();
		staticLamps.Purge();
		todSlots.Purge();
		diffuseScratch.Purge();
		vecFibDirs.Purge();
		bspLamps.Purge();
		windowLamp.Purge();
		windowCount = 0;
		materialAlbedoCache.Purge();
	}
};
static GIBakeState_t s_GIBake;

// ---------------------------------------------------------------------------
// PART B — Per-ToD PCC Cubemap State
// ---------------------------------------------------------------------------
struct PCCProbeRuntime_t
{
	ForwardPlus_PCCProbe_t info;
	ITexture *pToDTex[FPLUS_PCC_TOD_SLOTS];
	bool      bSlotTriedLoad[FPLUS_PCC_TOD_SLOTS];
	int       iLastDeferredFrame;
};

static CUtlVector< PCCProbeRuntime_t > s_PCCProbes;
static char s_szCurrentMapName[128] = "";

struct PCCBakeState_t
{
	bool bActive;
	bool bPartOfBakeAll;
	int  iProbeIdx;
	int  iSlotIdx;
	int  nTotalSteps;
	int  nDoneSteps;
	double flStartTime;
};
static PCCBakeState_t s_PCCBake = { false, false, 0, 0, 0, 0, 0.0 };
static bool s_bIsCapturingCubemapNow = false;
static CClientRenderablesList *s_pCubeRenderablesList = NULL;

// ---------------------------------------------------------------------------
// Map name & BSP hash helpers
// ---------------------------------------------------------------------------
static bool ExtractCurrentMapName( char *pszOut, int nOutSize )
{
	if ( !pszOut || nOutSize <= 0 )
		return false;
	pszOut[0] = '\0';

	if ( !modelinfo )
		return false;
	const model_t *pWorld = modelinfo->GetModel( 1 );
	if ( !pWorld )
		return false;
	const char *pszPath = modelinfo->GetModelName( pWorld );
	if ( !pszPath || !pszPath[0] )
		return false;

	V_FileBase( pszPath, pszOut, nOutSize );
	V_strlower( pszOut );
	return pszOut[0] != '\0';
}

static bool ComputeCurrentBSPIdentity( uint32 &outSize, uint32 &outHash )
{
	outSize = 0;
	outHash = 0;
	if ( !modelinfo || !g_pFullFileSystem )
		return false;
	const model_t *pWorld = modelinfo->GetModel( 1 );
	const char *pszMapPath = pWorld ? modelinfo->GetModelName( pWorld ) : NULL;
	if ( !pszMapPath || !pszMapPath[0] )
		return false;

	FileHandle_t fh = g_pFullFileSystem->Open( pszMapPath, "rb", "GAME" );
	if ( !fh )
		return false;

	outSize = (uint32)g_pFullFileSystem->Size( fh );
	dheader_t hdr;
	if ( g_pFullFileSystem->Read( &hdr, sizeof( hdr ), fh ) == sizeof( hdr ) )
	{
		// FNV-1a hash of BSP header (covers version, revision, and all lump offsets/sizes)
		uint32 h = 2166136261u;
		const unsigned char *pBytes = reinterpret_cast< const unsigned char * >( &hdr );
		for ( size_t i = 0; i < sizeof( hdr ); ++i )
		{
			h ^= pBytes[i];
			h *= 16777619u;
		}
		h ^= outSize;
		h *= 16777619u;
		outHash = h;
	}
	g_pFullFileSystem->Close( fh );
	return outSize >= sizeof( hdr ) && outHash != 0;
}

// ---------------------------------------------------------------------------
// GI GPU Materials & Render Targets
// ---------------------------------------------------------------------------
static void EnsureGIMaterials()
{
	if ( s_bGIMaterialsInit || !materials )
		return;
	s_bGIMaterialsInit = true;

	{
		s_pMatGIUpload = materials->CreateMaterial( "__hl2rpm_fplus_gi_upload", new KeyValues( "DEFERRED_GI_UPLOAD" ) );
		if ( s_pMatGIUpload )
		{
			s_pMatGIUpload->IncrementReferenceCount();
			s_pMatGIUpload->Refresh();
		}
	}
	{
		s_pMatGIBlend = materials->CreateMaterial( "__hl2rpm_fplus_gi_blend", new KeyValues( "FPLUS_GI_BLEND" ) );
		if ( s_pMatGIBlend )
		{
			s_pMatGIBlend->IncrementReferenceCount();
			s_pMatGIBlend->Refresh();
			s_bGIBlendShaderAvail = !s_pMatGIBlend->IsErrorMaterial();
		}
	}
}

static void ShutdownGIMaterials()
{
	if ( s_pMatGIUpload )
	{
		s_pMatGIUpload->DecrementReferenceCount();
		s_pMatGIUpload = NULL;
	}
	if ( s_pMatGIBlend )
	{
		s_pMatGIBlend->DecrementReferenceCount();
		s_pMatGIBlend = NULL;
	}
	s_bGIMaterialsInit = false;
	s_bGIBlendShaderAvail = false;
}

void ForwardPlusGI_InitRenderTargets( IMaterialSystem *pMaterialSystem )
{
	if ( !pMaterialSystem )
		return;

	const unsigned int kGIFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_RENDERTARGET;

	s_rtGIActive.Shutdown();
	s_rtGIActive.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusGIActive", kGIAtlasMaxW, kGIAtlasMaxH, RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, kGIFlags, 0 ) );

	s_rtGISlotA.Shutdown();
	s_rtGISlotA.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusGISlotA", kGIAtlasMaxW, kGIAtlasMaxH, RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, kGIFlags, 0 ) );

	s_rtGISlotB.Shutdown();
	s_rtGISlotB.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusGISlotB", kGIAtlasMaxW, kGIAtlasMaxH, RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, kGIFlags, 0 ) );

	s_rtGIOvercast.Shutdown();
	s_rtGIOvercast.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusGIOvercast", kGIAtlasMaxW, kGIAtlasMaxH, RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, kGIFlags, 0 ) );

	s_rtGIStaticLamps.Shutdown();
	s_rtGIStaticLamps.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusGIStaticLamps", kGIAtlasMaxW, kGIAtlasMaxH, RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, kGIFlags, 0 ) );

	s_rtCubeFace.Shutdown();
	s_rtCubeFace.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusCubeFace", kPCCCubeRes, kPCCCubeRes, RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_BGRA8888, MATERIAL_RT_DEPTH_SEPARATE,
		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET, 0 ) );

	s_bGIRTsReady = s_rtGIActive.IsValid() && s_rtGISlotA.IsValid() && s_rtGISlotB.IsValid();
	ForwardPlusGI_OnRTContentLost();
}

void ForwardPlusGI_ShutdownRenderTargets()
{
	s_rtGIActive.Shutdown();
	s_rtGISlotA.Shutdown();
	s_rtGISlotB.Shutdown();
	s_rtGIOvercast.Shutdown();
	s_rtGIStaticLamps.Shutdown();
	s_rtCubeFace.Shutdown();
	s_bGIRTsReady = false;
	ShutdownGIMaterials();
}

void ForwardPlusGI_OnRTContentLost()
{
	s_iUploadedSlotA = -1;
	s_iUploadedSlotB = -1;
	s_bUploadedStatic = false;
	s_bGIBlendDirty = true;
}

// ---------------------------------------------------------------------------
// GPU Slot Atlas Upload via DEFERRED_GI_UPLOAD (MATERIAL_POINTS)
// ---------------------------------------------------------------------------
static inline void EmitGITexelPoint( CMeshBuilder &mb, int u, int v, const Vector4D &val )
{
	// Exact D3D9 pixel center matching deferred_lightreach.cpp:265
	mb.Position3f( u * ( 2.0f / (float)kGIAtlasMaxW ) - 1.0f, 1.0f - v * ( 2.0f / (float)kGIAtlasMaxH ), 0.0f );
	mb.TexCoord4f( 0, val.x, val.y, val.z, val.w );
	mb.AdvanceVertex();
}

static void UploadProbeSHLayerToRT( ITexture *pTargetRT, const ProbeSH_t *pSHArray, const Vector4D *pMetaArray, int nx, int ny, int nz )
{
	if ( !pTargetRT || !pSHArray || !materials || nx <= 0 || ny <= 0 || nz <= 0 )
		return;
	EnsureGIMaterials();
	if ( !s_pMatGIUpload || s_pMatGIUpload->IsErrorMaterial() )
		return;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushRenderTargetAndViewport( pTargetRT, 0, 0, kGIAtlasMaxW, kGIAtlasMaxH );
	pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
	pRenderContext->ClearBuffers( true, false );
	pRenderContext->Bind( s_pMatGIUpload );

	const int kMaxPtsPerBatch = 16384; // multiple of 4 (4096 probes per draw call)
	const int kProbesPerBatch = kMaxPtsPerBatch / 4;
	const int nTotal = nx * ny * nz;
	const Vector4D vecZeroMeta( 0.0f, 0.0f, 1.0f, -1.0f );

	int iProbe = 0;
	while ( iProbe < nTotal )
	{
		const int nChunk = Min( kProbesPerBatch, nTotal - iProbe );
		IMesh *pMesh = pRenderContext->GetDynamicMesh( true );
		CMeshBuilder mb;
		mb.Begin( pMesh, MATERIAL_POINTS, nChunk * 4 );

		for ( int k = 0; k < nChunk; ++k )
		{
			const int idx = iProbe + k;
			const int ix = idx % nx;
			const int iy = ( idx / nx ) % ny;
			const int iz = idx / ( nx * ny );

			const int sliceX = ( iz % kGISlicesPerRow ) * ( nx * 2 );
			const int sliceY = ( iz / kGISlicesPerRow ) * ( ny * 2 );
			const int px = sliceX + ix * 2;
			const int py = sliceY + iy * 2;

			const ProbeSH_t &sh = pSHArray[idx];
			const Vector4D &meta = pMetaArray ? pMetaArray[idx] : vecZeroMeta;

			EmitGITexelPoint( mb, px + 0, py + 0, sh.shR );
			EmitGITexelPoint( mb, px + 1, py + 0, sh.shG );
			EmitGITexelPoint( mb, px + 0, py + 1, sh.shB );
			EmitGITexelPoint( mb, px + 1, py + 1, meta );
		}

		mb.End();
		pMesh->Draw();
		iProbe += nChunk;
	}

	pRenderContext->PopRenderTargetAndViewport();
}

static void SyncGIGridInfoStruct()
{
	if ( !s_GIVolume.bLoaded || s_GIVolume.nTotalProbes <= 0 )
	{
		Q_memset( &s_GIGridInfo, 0, sizeof( s_GIGridInfo ) );
		s_GIGridInfo.flSkyVisRainScale = 1.0f;
		return;
	}

	s_GIGridInfo.bValid = true;
	s_GIGridInfo.vecGridOrigin = s_GIVolume.vecOrigin;
	const Vector ext = s_GIVolume.vecMax - s_GIVolume.vecOrigin;
	s_GIGridInfo.vecGridInvExtent.Init(
		1.0f / Max( ext.x, 1.0f ),
		1.0f / Max( ext.y, 1.0f ),
		1.0f / Max( ext.z, 1.0f ) );
	s_GIGridInfo.nDims[0] = s_GIVolume.nDims[0];
	s_GIGridInfo.nDims[1] = s_GIVolume.nDims[1];
	s_GIGridInfo.nDims[2] = s_GIVolume.nDims[2];
	s_GIGridInfo.nAtlasWidth = kGIAtlasMaxW;
	s_GIGridInfo.nAtlasHeight = kGIAtlasMaxH;
	s_GIGridInfo.nSlicesPerRow = kGISlicesPerRow;
	s_GIGridInfo.flSkyVisRainScale = 1.0f;
}

// ---------------------------------------------------------------------------
// .fpgi Binary Disk Cache Save / Load (maps/fpgi/<mapname>.fpgi)
// ---------------------------------------------------------------------------
static bool SaveFPGIToDisk( const char *pszMapName )
{
	if ( !g_pFullFileSystem || !pszMapName || !pszMapName[0] || !s_GIVolume.bLoaded )
		return false;

	uint32 uBspSize = 0, uBspHash = 0;
	if ( !ComputeCurrentBSPIdentity( uBspSize, uBspHash ) )
		return false;

	// Stage locally. A short write or an interrupted bake must not
	// truncate the previous map solution or a cache from a mounted game.
	const char *pathID = "MOD_WRITE";
	g_pFullFileSystem->CreateDirHierarchy( "maps/fpgi", pathID );

	char szPath[MAX_PATH];
	Q_snprintf( szPath, sizeof( szPath ), "maps/fpgi/%s.fpgi", pszMapName );
	char staging[MAX_PATH], backup[MAX_PATH];
	Q_snprintf( staging, sizeof( staging ), "%s.tmp", szPath );
	Q_snprintf( backup, sizeof( backup ), "%s.bak", szPath );
	FileHandle_t fh = g_pFullFileSystem->Open( staging, "wb", pathID );
	if ( !fh )
	{
		Warning( "[HL2RPM Forward+ GI] Failed to open '%s' for writing.\n", szPath );
		return false;
	}

	FPGIFileHeader_t hdr;
	Q_memset( &hdr, 0, sizeof( hdr ) );
	hdr.uMagic = FPGI_MAGIC;
	hdr.uVersion = FPGI_VERSION;
	hdr.uBspFileSize = uBspSize;
	hdr.uBspHash = uBspHash;
	hdr.flGridOrigin[0] = s_GIVolume.vecOrigin.x;
	hdr.flGridOrigin[1] = s_GIVolume.vecOrigin.y;
	hdr.flGridOrigin[2] = s_GIVolume.vecOrigin.z;
	hdr.flGridMax[0] = s_GIVolume.vecMax.x;
	hdr.flGridMax[1] = s_GIVolume.vecMax.y;
	hdr.flGridMax[2] = s_GIVolume.vecMax.z;
	hdr.nDims[0] = s_GIVolume.nDims[0];
	hdr.nDims[1] = s_GIVolume.nDims[1];
	hdr.nDims[2] = s_GIVolume.nDims[2];
	hdr.nSlots = FPLUS_GI_TOD_SLOTS;
	hdr.nValidProbes = s_GIVolume.nValidProbes;
	hdr.uReserved[0] = s_GIVolume.windowLayers ? kWindowLayers : 0;

	bool complete = true;
	auto WriteBytes = [&]( const void *src, int size )
	{
		complete = complete && g_pFullFileSystem->Write( src, size, fh ) == size;
	};
	WriteBytes( &hdr, sizeof( hdr ) );

	const int nTotal = s_GIVolume.nTotalProbes;
	// Write meta (float4 per probe, uncompressed for exact openDir/valid/skyVis)
	WriteBytes( s_GIVolume.vecMeta.Base(), nTotal * sizeof( Vector4D ) );

	// Pack Static Lamps + 8 ToD slots as compact IEEE FP16 (12 uint16s per probe per layer)
	CUtlVector< uint16 > packed;
	packed.SetCount( nTotal * 12 );

	auto WriteSHLayer = [&]( const ProbeSH_t *pLayer )
	{
		uint16 *pDst = packed.Base();
		for ( int i = 0; i < nTotal; ++i )
		{
			const ProbeSH_t &s = pLayer[i];
			pDst[0]  = FloatToHalf( s.shR.x ); pDst[1]  = FloatToHalf( s.shR.y ); pDst[2]  = FloatToHalf( s.shR.z ); pDst[3]  = FloatToHalf( s.shR.w );
			pDst[4]  = FloatToHalf( s.shG.x ); pDst[5]  = FloatToHalf( s.shG.y ); pDst[6]  = FloatToHalf( s.shG.z ); pDst[7]  = FloatToHalf( s.shG.w );
			pDst[8]  = FloatToHalf( s.shB.x ); pDst[9]  = FloatToHalf( s.shB.y ); pDst[10] = FloatToHalf( s.shB.z ); pDst[11] = FloatToHalf( s.shB.w );
			pDst += 12;
		}
		WriteBytes( packed.Base(), packed.Count() * sizeof( uint16 ) );
	};

	WriteSHLayer( s_GIVolume.staticLamps.Base() );
	for ( int slot = 0; slot < FPLUS_GI_TOD_SLOTS; ++slot )
	{
		WriteSHLayer( &s_GIVolume.todSlots[ slot * nTotal ] );
	}

	g_pFullFileSystem->Close( fh );
	const int expected = sizeof( hdr ) + nTotal * ( sizeof( Vector4D ) + ( 1 + FPLUS_GI_TOD_SLOTS ) * 12 * sizeof( uint16 ) );
	if ( !complete || (int)g_pFullFileSystem->Size( staging, pathID ) != expected )
	{
		g_pFullFileSystem->RemoveFile( staging, pathID );
		return false;
	}
	const bool replace = g_pFullFileSystem->FileExists( szPath, pathID );
	if ( replace )
	{
		if ( g_pFullFileSystem->FileExists( backup, pathID ) )
			g_pFullFileSystem->RemoveFile( backup, pathID );
		if ( !g_pFullFileSystem->RenameFile( szPath, backup, pathID ) )
			return false;
	}
	if ( !g_pFullFileSystem->RenameFile( staging, szPath, pathID ) )
	{
		if ( replace )
			g_pFullFileSystem->RenameFile( backup, szPath, pathID );
		return false;
	}
	Msg( "[HL2RPM Forward+ GI] Saved '%s' (%dx%dx%d, %d/%d valid probes, %d ToD slots).\n",
		szPath, hdr.nDims[0], hdr.nDims[1], hdr.nDims[2], hdr.nValidProbes, nTotal, hdr.nSlots );
	return true;
}

static bool LoadFPGIFromDisk( const char *pszMapName )
{
	if ( !g_pFullFileSystem || !pszMapName || !pszMapName[0] )
		return false;

	char szPath[MAX_PATH];
	Q_snprintf( szPath, sizeof( szPath ), "maps/fpgi/%s.fpgi", pszMapName );
	FileHandle_t fh = g_pFullFileSystem->Open( szPath, "rb", RPMMapInputPathID() );
	if ( !fh )
		return false;

	FPGIFileHeader_t hdr;
	if ( g_pFullFileSystem->Read( &hdr, sizeof( hdr ), fh ) != sizeof( hdr ) )
	{
		g_pFullFileSystem->Close( fh );
		return false;
	}

	if ( hdr.uMagic != FPGI_MAGIC || hdr.uVersion != FPGI_VERSION || hdr.nSlots != FPLUS_GI_TOD_SLOTS )
	{
		Warning( "[HL2RPM Forward+ GI] Ignoring stale/invalid .fpgi cache '%s'.\n", szPath );
		g_pFullFileSystem->Close( fh );
		return false;
	}

	uint32 uBspSize = 0, uBspHash = 0;
	if ( !ComputeCurrentBSPIdentity( uBspSize, uBspHash ) ||
		hdr.uBspFileSize != uBspSize || hdr.uBspHash != uBspHash )
	{
		Warning( "[GI] BSP identity mismatch for '%s', using map lighting.\n", szPath );
		g_pFullFileSystem->Close( fh );
		return false;
	}

	if ( hdr.nDims[0] <= 0 || hdr.nDims[0] > kGIMaxDimX ||
		 hdr.nDims[1] <= 0 || hdr.nDims[1] > kGIMaxDimY ||
		 hdr.nDims[2] <= 0 || hdr.nDims[2] > kGIMaxDimZ )
	{
		g_pFullFileSystem->Close( fh );
		return false;
	}

	const int nTotal = hdr.nDims[0] * hdr.nDims[1] * hdr.nDims[2];
	const int expected = sizeof( hdr ) + nTotal * ( sizeof( Vector4D ) + ( 1 + FPLUS_GI_TOD_SLOTS ) * 12 * sizeof( uint16 ) );
	bool valid = (int)g_pFullFileSystem->Size( fh ) == expected &&
		hdr.nValidProbes > 0 && hdr.nValidProbes <= nTotal;
	for ( int k = 0; k < 3; ++k )
		valid = valid && IsFinite( hdr.flGridOrigin[k] ) && IsFinite( hdr.flGridMax[k] ) &&
			hdr.flGridMax[k] - hdr.flGridOrigin[k] >= 1.0f;
	if ( !valid )
	{
		Warning( "[GI] Invalid dimensions or incomplete cache '%s', using map lighting.\n", szPath );
		g_pFullFileSystem->Close( fh );
		return false;
	}
	s_GIVolume.Clear();
	s_GIVolume.vecOrigin.Init( hdr.flGridOrigin[0], hdr.flGridOrigin[1], hdr.flGridOrigin[2] );
	s_GIVolume.vecMax.Init( hdr.flGridMax[0], hdr.flGridMax[1], hdr.flGridMax[2] );
	s_GIVolume.nDims[0] = hdr.nDims[0];
	s_GIVolume.nDims[1] = hdr.nDims[1];
	s_GIVolume.nDims[2] = hdr.nDims[2];
	s_GIVolume.nTotalProbes = nTotal;
	s_GIVolume.nValidProbes = hdr.nValidProbes;
	s_GIVolume.windowLayers = hdr.uReserved[0] == kWindowLayers;

	s_GIVolume.vecMeta.SetCount( nTotal );
	s_GIVolume.staticLamps.SetCount( nTotal );
	s_GIVolume.todSlots.SetCount( FPLUS_GI_TOD_SLOTS * nTotal );

	if ( g_pFullFileSystem->Read( s_GIVolume.vecMeta.Base(), nTotal * sizeof( Vector4D ), fh ) != (int)( nTotal * sizeof( Vector4D ) ) )
	{
		s_GIVolume.Clear();
		g_pFullFileSystem->Close( fh );
		return false;
	}

	CUtlVector< uint16 > packed;
	packed.SetCount( nTotal * 12 );
	const int nLayerBytes = packed.Count() * sizeof( uint16 );

	auto ReadSHLayer = [&]( ProbeSH_t *pLayer ) -> bool
	{
		if ( g_pFullFileSystem->Read( packed.Base(), nLayerBytes, fh ) != nLayerBytes )
			return false;
		const uint16 *pSrc = packed.Base();
		for ( int i = 0; i < nTotal; ++i )
		{
			ProbeSH_t &s = pLayer[i];
			s.shR.Init( HalfToFloat( pSrc[0] ), HalfToFloat( pSrc[1] ), HalfToFloat( pSrc[2] ),  HalfToFloat( pSrc[3] ) );
			s.shG.Init( HalfToFloat( pSrc[4] ), HalfToFloat( pSrc[5] ), HalfToFloat( pSrc[6] ),  HalfToFloat( pSrc[7] ) );
			s.shB.Init( HalfToFloat( pSrc[8] ), HalfToFloat( pSrc[9] ), HalfToFloat( pSrc[10] ), HalfToFloat( pSrc[11] ) );
			if ( !s.shR.IsValid() || !s.shG.IsValid() || !s.shB.IsValid() )
				return false;
			pSrc += 12;
		}
		return true;
	};

	bool bOk = ReadSHLayer( s_GIVolume.staticLamps.Base() );
	for ( int slot = 0; bOk && slot < FPLUS_GI_TOD_SLOTS; ++slot )
	{
		bOk = ReadSHLayer( &s_GIVolume.todSlots[ slot * nTotal ] );
	}
	g_pFullFileSystem->Close( fh );

	if ( !bOk )
	{
		s_GIVolume.Clear();
		return false;
	}

	s_GIVolume.bLoaded = true;
	SyncGIGridInfoStruct();
	ForwardPlusGI_OnRTContentLost();

	Msg( "[HL2RPM Forward+ GI] Loaded '%s' (%dx%dx%d, %d/%d valid probes).\n",
		szPath, s_GIVolume.nDims[0], s_GIVolume.nDims[1], s_GIVolume.nDims[2], s_GIVolume.nValidProbes, nTotal );
	return true;
}

// ---------------------------------------------------------------------------
// Baker Helpers: BSP worldlights, surface albedo lookup, Fibonacci sphere
// ---------------------------------------------------------------------------
// Use the same incident sky and sun as the rest of the bake. Normalise
// to the map's daylight strength. Do not multiply it by the sun twice.
static void WindowScales( float *out, const GIBakeSlotLighting_t *slots )
{
	for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
	{
		GIBakeSlotLighting_t tmp;
		if ( !slots )
			ForwardPlusSky_GetLightingForToD( s_GISlotHours[s], s_GISlotOvercast[s],
				tmp.vecSunDir, tmp.vecSunColor, tmp.vecSkyZenith, tmp.vecSkyHorizon, tmp.vecGround );
		const GIBakeSlotLighting_t &sl = slots ? slots[s] : tmp;
		const float sky = GILuminance( sl.vecSkyZenith + sl.vecSkyHorizon ) * 0.5f;
		out[s] = Max( 0.0f, sky + 0.25f * GILuminance( sl.vecSunColor ) * Max( sl.vecSunDir.z, 0.0f ) );
	}
	const float noon = Max( out[3], 0.01f );
	for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
		out[s] = clamp( out[s] / noon, 0.0f, 1.0f );
}

static void LoadBSPStaticLamps( CUtlVector< dworldlight_t > &outLamps )
{
	outLamps.Purge();
	if ( !modelinfo || !g_pFullFileSystem )
		return;
	const model_t *pWorld = modelinfo->GetModel( 1 );
	const char *pszMapPath = pWorld ? modelinfo->GetModelName( pWorld ) : NULL;
	if ( !pszMapPath || !pszMapPath[0] )
		return;

	FileHandle_t fh = g_pFullFileSystem->Open( pszMapPath, "rb", "GAME" );
	if ( !fh )
		return;

	dheader_t hdr;
	if ( g_pFullFileSystem->Read( &hdr, sizeof( hdr ), fh ) == sizeof( hdr ) )
	{
		const lump_t &lump = ( hdr.lumps[LUMP_WORLDLIGHTS_HDR].filelen > 0 )
			? hdr.lumps[LUMP_WORLDLIGHTS_HDR]
			: hdr.lumps[LUMP_WORLDLIGHTS];

		const int size = g_pFullFileSystem->Size( fh );
		if ( hdr.ident == IDBSPHEADER && lump.filelen > 0 && lump.fileofs >= 0 &&
			lump.filelen <= size && lump.fileofs <= size - lump.filelen &&
			lump.filelen <= MAX_MAP_WORLDLIGHTS * (int)sizeof( dworldlight_t ) &&
			( lump.filelen % sizeof( dworldlight_t ) ) == 0 )
		{
			const int nCount = lump.filelen / sizeof( dworldlight_t );
			CUtlVector< dworldlight_t > raw;
			raw.SetCount( nCount );
			g_pFullFileSystem->Seek( fh, lump.fileofs, FILESYSTEM_SEEK_HEAD );
			if ( g_pFullFileSystem->Read( raw.Base(), lump.filelen, fh ) != lump.filelen )
			{
				g_pFullFileSystem->Close( fh );
				return;
			}

			for ( int i = 0; i < nCount; ++i )
			{
				const dworldlight_t &wl = raw[i];
				// VRAD light styles follow I/O. A permanently baked copy
				// would keep a switched-off lamp visible on moving objects.
				if ( wl.style != 0 || ( wl.type != emit_surface && wl.type != emit_point && wl.type != emit_spotlight ) ||
					!wl.intensity.IsValid() || !wl.origin.IsValid() || !wl.normal.IsValid() )
					continue;
				if ( GILuminance( wl.intensity ) < 0.005f )
					continue;
				outLamps.AddToTail( wl );
			}
		}
	}
	g_pFullFileSystem->Close( fh );
}

static Vector LookupSurfaceAlbedo( const char *pszSurfaceName )
{
	const Vector kDefaultAlbedo( 0.34f, 0.34f, 0.34f );
	if ( !pszSurfaceName || !pszSurfaceName[0] || !materials )
		return kDefaultAlbedo;

	int idx = s_GIBake.materialAlbedoCache.Find( pszSurfaceName );
	if ( idx != s_GIBake.materialAlbedoCache.InvalidIndex() )
		return s_GIBake.materialAlbedoCache[idx];

	Vector refl = kDefaultAlbedo;
	IMaterial *pMat = materials->FindMaterial( pszSurfaceName, TEXTURE_GROUP_WORLD, false );
	if ( pMat && !IsErrorMaterial( pMat ) )
	{
		pMat->GetReflectivity( refl );
		refl.x = clamp( refl.x, 0.04f, 0.78f );
		refl.y = clamp( refl.y, 0.04f, 0.78f );
		refl.z = clamp( refl.z, 0.04f, 0.78f );
	}
	s_GIBake.materialAlbedoCache.Insert( pszSurfaceName, refl );
	return refl;
}

static void BuildFibonacciSphereDirs( int nRays, CUtlVector< Vector > &outDirs )
{
	outDirs.SetCount( nRays );
	const float flGoldenAngle = M_PI_F * ( 3.0f - sqrtf( 5.0f ) );
	for ( int i = 0; i < nRays; ++i )
	{
		const float y = 1.0f - ( ( (float)i + 0.5f ) / (float)nRays ) * 2.0f;
		const float r = sqrtf( Max( 0.0f, 1.0f - y * y ) );
		const float theta = flGoldenAngle * (float)i;
		float s, c;
		SinCos( theta, &s, &c );
		outDirs[i].Init( c * r, s * r, y );
		VectorNormalize( outDirs[i] );
	}
}

static float EvalWorldLightFalloff( const dworldlight_t &wl, const Vector &delta, float &outDist )
{
	const float d2 = delta.LengthSqr();
	outDist = sqrtf( d2 );
	const float flEffDist = Max( outDist, 24.0f ); // prevent near-bulb FP16 singularity
	const float flEffD2 = flEffDist * flEffDist;

	switch ( wl.type )
	{
	case emit_surface:
	{
		if ( wl.radius > 0.0f && outDist > wl.radius )
			return 0.0f;
		return 1.0f / flEffD2;
	}
	case emit_quakelight:
	{
		float f = wl.linear_attn - flEffDist;
		return ( f > 0.0f ) ? ( f / 255.0f ) : 0.0f;
	}
	case emit_point:
	case emit_spotlight:
	{
		if ( wl.radius > 0.0f && outDist > wl.radius )
			return 0.0f;
		// Preserve exact VRAD _fifty_percent_distance attenuation where constant_attn is 0.01..0.08
		const float denom = Max( wl.constant_attn + wl.linear_attn * flEffDist + wl.quadratic_attn * flEffD2, 0.01f );
		return 1.0f / denom;
	}
	default:
		return 0.0f;
	}
}

// ---------------------------------------------------------------------------
// Start / Step / Cancel Incremental GI Baker
// ---------------------------------------------------------------------------
static void BeginGIBakeInternal( bool bChainPCC )
{
	if ( !engine->IsInGame() || !enginetrace )
	{
		Warning( "[HL2RPM Forward+ GI] Cannot bake GI when not in a map.\n" );
		return;
	}

	ExtractCurrentMapName( s_szCurrentMapName, sizeof( s_szCurrentMapName ) );
	s_GIBake.Reset();
	s_GIBake.bChainPCCAfterGI = bChainPCC;
	s_GIBake.flStartTime = Plat_FloatTime();

	// 1. Obtain playable world AABB from DeferredOcclusion (fallback: world model bounds)
	Vector vecMin, vecMax;
	if ( !DeferredOcclusion_GetPlayableWorldBounds( vecMin, vecMax ) )
	{
		const model_t *pWorld = modelinfo ? modelinfo->GetModel( 1 ) : NULL;
		if ( pWorld )
			modelinfo->GetModelBounds( pWorld, vecMin, vecMax );
		else
		{
			vecMin.Init( -2048.0f, -2048.0f, -512.0f );
			vecMax.Init(  2048.0f,  2048.0f,  512.0f );
		}
	}

	// Clamp crazy skybox/void outliers and pad playable bounds slightly
	for ( int a = 0; a < 3; ++a )
	{
		vecMin[a] = clamp( vecMin[a], -16384.0f, 16384.0f ) - 32.0f;
		vecMax[a] = clamp( vecMax[a], -16384.0f, 16384.0f ) + 32.0f;
		if ( vecMax[a] - vecMin[a] < 128.0f )
		{
			const float mid = 0.5f * ( vecMin[a] + vecMax[a] );
			vecMin[a] = mid - 64.0f;
			vecMax[a] = mid + 64.0f;
		}
	}

	const Vector ext = vecMax - vecMin;
	const float flTargetSpacing = clamp( r_forwardplus_gi_spacing.GetFloat(), 64.0f, 256.0f );

	int nx = clamp( (int)ceilf( ext.x / flTargetSpacing ) + 1, 4, kGIMaxDimX );
	int ny = clamp( (int)ceilf( ext.y / flTargetSpacing ) + 1, 4, kGIMaxDimY );
	int nz = clamp( (int)ceilf( ext.z / Max( flTargetSpacing, 96.0f ) ) + 1, 2, kGIMaxDimZ );

	s_GIBake.vecOrigin = vecMin;
	s_GIBake.vecMax = vecMax;
	s_GIBake.nDims[0] = nx;
	s_GIBake.nDims[1] = ny;
	s_GIBake.nDims[2] = nz;
	s_GIBake.vecSpacing.Init(
		ext.x / (float)Max( nx - 1, 1 ),
		ext.y / (float)Max( ny - 1, 1 ),
		ext.z / (float)Max( nz - 1, 1 ) );

	const int nTotal = nx * ny * nz;
	s_GIBake.nTotalProbes = nTotal;
	s_GIBake.nValidProbes = 0;
	s_GIBake.nRays = clamp( r_forwardplus_gi_rays.GetInt(), 24, 128 );

	s_GIBake.vecProbePos.SetCount( nTotal );
	s_GIBake.bProbeValid.SetCount( nTotal );
	s_GIBake.uNeighborMask.SetCount( nTotal );
	s_GIBake.vecMeta.SetCount( nTotal );
	s_GIBake.staticLamps.SetCount( nTotal );
	s_GIBake.todSlots.SetCount( FPLUS_GI_TOD_SLOTS * nTotal );

	Q_memset( s_GIBake.bProbeValid.Base(), 0, nTotal );
	Q_memset( s_GIBake.uNeighborMask.Base(), 0, nTotal );
	for ( int i = 0; i < nTotal; ++i )
	{
		s_GIBake.vecMeta[i].Init( 0.0f, 0.0f, 1.0f, -1.0f );
		s_GIBake.staticLamps[i].Zero();
	}
	for ( int i = 0; i < s_GIBake.todSlots.Count(); ++i )
		s_GIBake.todSlots[i].Zero();

	BuildFibonacciSphereDirs( s_GIBake.nRays, s_GIBake.vecFibDirs );
	LoadBSPStaticLamps( s_GIBake.bspLamps );

	for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
	{
		GIBakeSlotLighting_t &sl = s_GIBake.slotLights[s];
		ForwardPlusSky_GetLightingForToD(
			s_GISlotHours[s], s_GISlotOvercast[s],
			sl.vecSunDir, sl.vecSunColor, sl.vecSkyZenith, sl.vecSkyHorizon, sl.vecGround );
	}

	const bool deferred = GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
	s_GIBake.windowCount = 0;
	s_GIBake.windowLamp.SetCount( s_GIBake.bspLamps.Count() );
	for ( int k = 0; k < s_GIBake.bspLamps.Count(); ++k )
	{
		const bool window = deferred && DeferredIsWindowEmitter( s_GIBake.bspLamps[k] );
		s_GIBake.windowLamp[k] = window;
		if ( window )
			++s_GIBake.windowCount;
	}
	if ( s_GIBake.windowCount )
	{
		WindowScales( s_GIBake.windowScale, s_GIBake.slotLights );
		Msg( "[deferred] GI moved %d window emitters to sky layers, midnight %.4f, overcast %.4f\n",
			s_GIBake.windowCount, s_GIBake.windowScale[0], s_GIBake.windowScale[7] );
	}

	s_GIBake.ePhase = GIBAKE_PLACE_PROBES;
	s_GIBake.iCursor = 0;
	s_GIBake.iDiffusionPass = 0;

	Msg( "[HL2RPM Forward+ GI] Starting bake for '%s': grid %dx%dx%d (%d cells, spacing %.0fx%.0fx%.0fu, %d rays, %d BSP lamps)...\n",
		s_szCurrentMapName, nx, ny, nz, nTotal,
		s_GIBake.vecSpacing.x, s_GIBake.vecSpacing.y, s_GIBake.vecSpacing.z,
		s_GIBake.nRays, s_GIBake.bspLamps.Count() );
}

static bool TrySnapProbeOutOfSolid( const Vector &vecCenter, const Vector &vecSpacing, Vector &outSnapped )
{
	const int contents = enginetrace->GetPointContents( vecCenter );
	if ( ( contents & MASK_SOLID_BRUSHONLY ) == 0 )
	{
		outSnapped = vecCenter;
		return true;
	}

	// Snap boundary probes cleanly into adjacent open space along cardinal & diagonal offsets
	const float flMaxOff = Min( Min( vecSpacing.x, vecSpacing.y ), vecSpacing.z ) * 0.42f;
	const float flStep1 = clamp( flMaxOff * 0.5f, 12.0f, 28.0f );
	const float flStep2 = clamp( flMaxOff, 24.0f, 48.0f );

	static const Vector s_Offsets[14] =
	{
		Vector(  0,  0,  1 ), Vector(  0,  0, -1 ),
		Vector(  1,  0,  0 ), Vector( -1,  0,  0 ),
		Vector(  0,  1,  0 ), Vector(  0, -1,  0 ),
		Vector(  0.707f,  0.707f, 0 ), Vector( -0.707f,  0.707f, 0 ),
		Vector(  0.707f, -0.707f, 0 ), Vector( -0.707f, -0.707f, 0 ),
		Vector(  0.577f,  0.577f,  0.577f ), Vector( -0.577f,  0.577f,  0.577f ),
		Vector(  0.577f, -0.577f,  0.577f ), Vector( -0.577f, -0.577f,  0.577f ),
	};

	const float radii[2] = { flStep1, flStep2 };
	for ( int r = 0; r < 2; ++r )
	{
		for ( int k = 0; k < 14; ++k )
		{
			const Vector cand = vecCenter + s_Offsets[k] * radii[r];
			if ( ( enginetrace->GetPointContents( cand ) & MASK_SOLID_BRUSHONLY ) == 0 )
			{
				outSnapped = cand;
				return true;
			}
		}
	}
	return false;
}

static void ApplyDeferredAmbientField();

static void StepGIBake( double flBudgetMs )
{
	if ( s_GIBake.ePhase == GIBAKE_IDLE )
		return;

	const double flDeadline = Plat_FloatTime() + flBudgetMs * 0.001;
	const int nx = s_GIBake.nDims[0];
	const int ny = s_GIBake.nDims[1];
	const int nz = s_GIBake.nDims[2];
	const int nTotal = s_GIBake.nTotalProbes;
	CTraceFilterWorldAndPropsOnly worldFilter;

	while ( s_GIBake.ePhase != GIBAKE_IDLE )
	{
		if ( s_GIBake.ePhase == GIBAKE_PLACE_PROBES )
		{
			while ( s_GIBake.iCursor < nTotal )
			{
				const int iEnd = Min( s_GIBake.iCursor + 256, nTotal );
				for ( ; s_GIBake.iCursor < iEnd; ++s_GIBake.iCursor )
				{
					const int idx = s_GIBake.iCursor;
					const int ix = idx % nx;
					const int iy = ( idx / nx ) % ny;
					const int iz = idx / ( nx * ny );

					const Vector vecCenter(
						s_GIBake.vecOrigin.x + (float)ix * s_GIBake.vecSpacing.x,
						s_GIBake.vecOrigin.y + (float)iy * s_GIBake.vecSpacing.y,
						s_GIBake.vecOrigin.z + (float)iz * s_GIBake.vecSpacing.z );

					Vector vecSnapped;
					if ( TrySnapProbeOutOfSolid( vecCenter, s_GIBake.vecSpacing, vecSnapped ) )
					{
						s_GIBake.vecProbePos[idx] = vecSnapped;
						s_GIBake.bProbeValid[idx] = 1;
						++s_GIBake.nValidProbes;
					}
					else
					{
						s_GIBake.vecProbePos[idx] = vecCenter;
						s_GIBake.bProbeValid[idx] = 0;
					}
				}
				if ( Plat_FloatTime() >= flDeadline )
					return;
			}
			s_GIBake.ePhase = GIBAKE_NEIGHBOR_LOS;
			s_GIBake.iCursor = 0;
		}
		else if ( s_GIBake.ePhase == GIBAKE_NEIGHBOR_LOS )
		{
			// Precompute 6-neighbor LOS wall mask (3 forward traces per valid probe -> symmetric bits)
			static const int s_dx[3] = { 1, 0, 0 };
			static const int s_dy[3] = { 0, 1, 0 };
			static const int s_dz[3] = { 0, 0, 1 };

			while ( s_GIBake.iCursor < nTotal )
			{
				const int iEnd = Min( s_GIBake.iCursor + 128, nTotal );
				for ( ; s_GIBake.iCursor < iEnd; ++s_GIBake.iCursor )
				{
					const int idx = s_GIBake.iCursor;
					if ( !s_GIBake.bProbeValid[idx] )
						continue;

					const int ix = idx % nx;
					const int iy = ( idx / nx ) % ny;
					const int iz = idx / ( nx * ny );
					const Vector &p0 = s_GIBake.vecProbePos[idx];

					for ( int a = 0; a < 3; ++a )
					{
						const int jx = ix + s_dx[a];
						const int jy = iy + s_dy[a];
						const int jz = iz + s_dz[a];
						if ( jx >= nx || jy >= ny || jz >= nz )
							continue;
						const int jdx = jx + jy * nx + jz * nx * ny;
						if ( !s_GIBake.bProbeValid[jdx] )
							continue;

						Ray_t ray;
						ray.Init( p0, s_GIBake.vecProbePos[jdx] );
						trace_t tr;
						enginetrace->TraceRay( ray, MASK_OPAQUE, &worldFilter, &tr );
						if ( !tr.DidHit() && !tr.startsolid )
						{
							s_GIBake.uNeighborMask[idx] |= (uint8)( 1u << ( a * 2 + 0 ) );
							s_GIBake.uNeighborMask[jdx] |= (uint8)( 1u << ( a * 2 + 1 ) );
						}
					}
				}
				if ( Plat_FloatTime() >= flDeadline )
					return;
			}
			s_GIBake.ePhase = GIBAKE_RAYTRACE_AND_BOUNCE1;
			s_GIBake.iCursor = 0;
		}
		else if ( s_GIBake.ePhase == GIBAKE_RAYTRACE_AND_BOUNCE1 )
		{
			const int nRays = s_GIBake.nRays;
			const float flSolidAngle = ( 4.0f * M_PI_F ) / (float)nRays;
			const float flBounceGain = r_forwardplus_gi_bounce_gain.GetFloat();
			const float flMaxRayLen = 4096.0f;

			struct HitSurface_t
			{
				int    iRay;
				Vector pos;
				Vector normal;
				Vector albedo;
			};
			HitSurface_t hits[128];

			while ( s_GIBake.iCursor < nTotal )
			{
				const int iEnd = Min( s_GIBake.iCursor + 16, nTotal );
				for ( ; s_GIBake.iCursor < iEnd; ++s_GIBake.iCursor )
				{
					const int idx = s_GIBake.iCursor;
					if ( !s_GIBake.bProbeValid[idx] )
						continue;

					const Vector &p0 = s_GIBake.vecProbePos[idx];
					int nHits = 0;
					int nSkyRays = 0;
					int nUpperRays = 0;
					int nBackfaceOrSolid = 0;
					Vector vecOpenAccum( 0.0f, 0.0f, 0.0f );

					// Trace Fibonacci sphere rays ONCE per probe
					for ( int r = 0; r < nRays; ++r )
					{
						const Vector &D = s_GIBake.vecFibDirs[r];
						if ( D.z >= 0.0f )
							++nUpperRays;

						Ray_t ray;
						ray.Init( p0, p0 + D * flMaxRayLen );
						trace_t tr;
						enginetrace->TraceRay( ray, MASK_OPAQUE, &worldFilter, &tr );

						if ( tr.startsolid )
						{
							++nBackfaceOrSolid;
							continue;
						}

						const bool bHitSky = ( tr.DidHit() && ( ( tr.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) != 0 ) )
							|| ( !tr.DidHit() && D.z > 0.02f );

						if ( bHitSky )
						{
							if ( D.z >= 0.0f )
							{
								++nSkyRays;
								vecOpenAccum += D * 1.5f;

								// Upper hemisphere: direct sky dome contribution to all 8 ToD slots
								const float flElevT = sqrtf( clamp( D.z, 0.0f, 1.0f ) );
								for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
								{
									const GIBakeSlotLighting_t &sl = s_GIBake.slotLights[s];
									const Vector skyCol = Lerp( flElevT, sl.vecSkyHorizon, sl.vecSkyZenith );
									s_GIBake.todSlots[ s * nTotal + idx ].AddRadiance( D, skyCol, flSolidAngle );
								}
							}
							else
							{
								// Lower-hemisphere skybox brush (open courtyard / exterior edge):
								// emit physically grounded horizon-to-ground radiance so downward sky brushes
								// never cancel L1 vertical contrast or double-inflate outdoor ambient DC!
								vecOpenAccum += D * 0.45f;
								const float flDownT = clamp( -D.z * 2.5f, 0.0f, 1.0f );
								for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
								{
									const GIBakeSlotLighting_t &sl = s_GIBake.slotLights[s];
									const Vector gndCol = Lerp( flDownT, sl.vecSkyHorizon * 0.42f, sl.vecGround );
									s_GIBake.todSlots[ s * nTotal + idx ].AddRadiance( D, gndCol, flSolidAngle );
								}
							}
						}
						else if ( tr.DidHit() )
						{
							if ( DotProduct( tr.plane.normal, D ) > 0.1f )
							{
								++nBackfaceOrSolid;
								continue;
							}

							const float flDist = tr.fraction * flMaxRayLen;
							vecOpenAccum += D * clamp( flDist / 128.0f, 0.08f, 1.0f );

							if ( nHits < 128 )
							{
								HitSurface_t &h = hits[nHits++];
								h.iRay = r;
								h.pos = tr.endpos;
								h.normal = tr.plane.normal;
								h.albedo = LookupSurfaceAlbedo( tr.surface.name );
							}
						}
						else
						{
							vecOpenAccum += D * 0.5f;
						}
					}

					// Reject hollow-void / inside-brush probes
					if ( nBackfaceOrSolid * 2 > nRays )
					{
						s_GIBake.bProbeValid[idx] = 0;
						--s_GIBake.nValidProbes;
						s_GIBake.vecMeta[idx].Init( 0.0f, 0.0f, 1.0f, -1.0f );
						for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
							s_GIBake.todSlots[ s * nTotal + idx ].Zero();
						continue;
					}

					const float flSkyVis = clamp( (float)nSkyRays / (float)Max( nUpperRays, 1 ), 0.0f, 1.0f );
					if ( vecOpenAccum.LengthSqr() > 1e-4f )
						VectorNormalize( vecOpenAccum );
					else
						vecOpenAccum.Init( 0.0f, 0.0f, 1.0f );

					s_GIBake.vecMeta[idx].Init( vecOpenAccum.x, vecOpenAccum.y, vecOpenAccum.z, flSkyVis );

					// 1st-bounce sun + sky radiosity off hit walls/floors for all 8 ToD slots
					for ( int h = 0; h < nHits; ++h )
					{
						const HitSurface_t &hit = hits[h];
						const Vector &D = s_GIBake.vecFibDirs[ hit.iRay ];
						const Vector vecShadowStart = hit.pos + hit.normal * 3.0f;

						for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
						{
							const GIBakeSlotLighting_t &sl = s_GIBake.slotLights[s];
							Vector bounceRad( 0.0f, 0.0f, 0.0f );

							// Direct sun/moon bounce at hit surface (1 shadow ray only when facing light!)
							const float NdotL = DotProduct( hit.normal, sl.vecSunDir );
							if ( NdotL > 0.05f && sl.vecSunDir.z > 0.03f && GILuminance( sl.vecSunColor ) > 0.025f )
							{
								Ray_t sunRay;
								sunRay.Init( vecShadowStart, vecShadowStart + sl.vecSunDir * MAX_TRACE_LENGTH );
								trace_t trSun;
								enginetrace->TraceRay( sunRay, MASK_OPAQUE, &worldFilter, &trSun );
								const bool bSunLit = !trSun.startsolid && trSun.DidHit()
									&& ( ( trSun.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) != 0 );
								if ( bSunLit )
								{
									// Physical Lambertian bounce radiance: (albedo / PI) * sunColor * NdotL * gain
									const float k = ( NdotL * flBounceGain ) / M_PI_F;
									bounceRad.x += hit.albedo.x * sl.vecSunColor.x * k;
									bounceRad.y += hit.albedo.y * sl.vecSunColor.y * k;
									bounceRad.z += hit.albedo.z * sl.vecSunColor.z * k;
								}
							}

							// Soft sky-hemisphere bounce on outdoor/near-window walls & floors
							const float flSkyUp = clamp( hit.normal.z * 0.5f + 0.5f, 0.15f, 1.0f );
							const Vector avgSky = sl.vecSkyZenith * 0.45f + sl.vecSkyHorizon * 0.55f;
							const float flSkyBounce = flSkyVis * flSkyUp * 0.48f * flBounceGain;
							bounceRad.x += hit.albedo.x * avgSky.x * flSkyBounce;
							bounceRad.y += hit.albedo.y * avgSky.y * flSkyBounce;
							bounceRad.z += hit.albedo.z * avgSky.z * flSkyBounce;

							if ( bounceRad.LengthSqr() > 1e-8f )
							{
								s_GIBake.todSlots[ s * nTotal + idx ].AddRadiance( D, bounceRad, flSolidAngle );
							}
						}
					}

					// Guarantee finite & L1-bounded SH even on isolated probes with zero open neighbors
					for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
						s_GIBake.todSlots[ s * nTotal + idx ].ClampFinite();
				}
				if ( Plat_FloatTime() >= flDeadline )
					return;
			}
			s_GIBake.ePhase = GIBAKE_STATIC_LAMPS;
			s_GIBake.iCursor = 0;
		}
		else if ( s_GIBake.ePhase == GIBAKE_STATIC_LAMPS )
		{
			const int nLamps = s_GIBake.bspLamps.Count();
			while ( s_GIBake.iCursor < nTotal )
			{
				const int iEnd = Min( s_GIBake.iCursor + 64, nTotal );
				for ( ; s_GIBake.iCursor < iEnd; ++s_GIBake.iCursor )
				{
					const int idx = s_GIBake.iCursor;
					if ( !s_GIBake.bProbeValid[idx] )
						continue;

					const Vector &p0 = s_GIBake.vecProbePos[idx];
					ProbeSH_t &lampSH = s_GIBake.staticLamps[idx];
					ProbeSH_t windowSH;
					windowSH.Zero();

					for ( int l = 0; l < nLamps; ++l )
					{
						const dworldlight_t &wl = s_GIBake.bspLamps[l];
						const Vector delta = wl.origin - p0;
						const float flLum = GILuminance( wl.intensity );
						float flMaxRad = wl.radius;
						if ( flMaxRad <= 16.0f )
						{
							// Solve VRAD attenuation cutoff accurately (handles both raw quad=1.0 and normalized _fifty_percent_distance spotlights!)
							float flEst = 512.0f;
							if ( wl.type == emit_point || wl.type == emit_spotlight )
							{
								if ( wl.quadratic_attn > 1e-7f )
									flEst = sqrtf( flLum / ( 0.005f * wl.quadratic_attn ) );
								else if ( wl.linear_attn > 1e-6f )
									flEst = flLum / ( 0.005f * wl.linear_attn );
							}
							else
							{
								flEst = sqrtf( flLum / 0.005f );
							}
							flMaxRad = clamp( flEst, 256.0f, 1280.0f );
						}

						if ( delta.LengthSqr() > flMaxRad * flMaxRad )
							continue;

						float flDist = 0.0f;
						float flAtten = EvalWorldLightFalloff( wl, delta, flDist );
						if ( flAtten <= 1e-6f )
							continue;

						Vector dirToLamp = ( flDist > 1e-3f ) ? ( delta / flDist ) : Vector( 0, 0, 1 );
						const Vector dirFromLamp = -dirToLamp;

						// Spotlight cone / surface emitter angular falloff
						if ( wl.type == emit_spotlight && wl.normal.LengthSqr() > 1e-4f )
						{
							Vector spotDir = wl.normal;
							VectorNormalize( spotDir );
							const float flCos = DotProduct( dirFromLamp, spotDir );
							if ( flCos <= wl.stopdot2 )
							{
								// Soft local room-bounce fill from downward ceiling spotlights (emulates VRAD 1st bounce off floor!)
								if ( flDist < flMaxRad * 0.55f )
									flAtten *= 0.14f;
								else
									continue;
							}
							else if ( flCos < wl.stopdot )
							{
								const float t = clamp( ( flCos - wl.stopdot2 ) / Max( wl.stopdot - wl.stopdot2, 1e-4f ), 0.0f, 1.0f );
								flAtten *= Max( powf( t, Max( wl.exponent, 1.0f ) ), 0.14f );
							}
						}
						else if ( wl.type == emit_surface && wl.normal.LengthSqr() > 1e-4f )
						{
							Vector surfDir = wl.normal;
							VectorNormalize( surfDir );
							const float flCos = DotProduct( dirFromLamp, surfDir );
							if ( flCos <= 0.0f )
								continue;
							flAtten *= flCos;
						}

						// Scale VRAD worldlight radiance into Forward+ linear range with near-bulb cap
						Vector E = wl.intensity * ( flAtten * 0.72f );
						const float flELum = GILuminance( E );
						if ( flELum < 0.0025f )
							continue;
						if ( flELum > 3.5f )
							E *= ( 3.5f / flELum );

						// Static world + prop LOS check
						Ray_t ray;
						ray.Init( p0, wl.origin );
						trace_t tr;
						enginetrace->TraceRay( ray, MASK_OPAQUE, &worldFilter, &tr );
						if ( tr.DidHit() && ( tr.endpos - wl.origin ).LengthSqr() > 24.0f * 24.0f )
							continue;

						ProbeSH_t &target = s_GIBake.windowLamp[l] ? windowSH : lampSH;
						target.AddDirectIrradiance( dirToLamp, E );
					}
					lampSH.ClampFinite();
					if ( s_GIBake.windowCount )
					{
						windowSH.ClampFinite();
						for ( int s = 0; s < FPLUS_GI_TOD_SLOTS; ++s )
						{
							ProbeSH_t &sky = s_GIBake.todSlots[s * nTotal + idx];
							const float f = s_GIBake.windowScale[s];
							sky.shR += windowSH.shR * f;
							sky.shG += windowSH.shG * f;
							sky.shB += windowSH.shB * f;
							sky.ClampFinite();
						}
					}
				}
				if ( Plat_FloatTime() >= flDeadline )
					return;
			}

			s_GIBake.diffuseScratch.SetCount( nTotal );
			s_GIBake.ePhase = GIBAKE_DIFFUSE_BOUNCE2;
			s_GIBake.iCursor = 0;
			s_GIBake.iDiffusionPass = 0;
		}
		else if ( s_GIBake.ePhase == GIBAKE_DIFFUSE_BOUNCE2 )
		{
			// 2nd-bounce LOS-gated spatial radiosity diffusion across valid neighbors
			// Passes 0..7 = ToD slots 0..7, Pass 8 = static BSP lamps layer
			static const int s_dx[6] = { 1, -1, 0,  0, 0,  0 };
			static const int s_dy[6] = { 0,  0, 1, -1, 0,  0 };
			static const int s_dz[6] = { 0,  0, 0,  0, 1, -1 };
			static const Vector s_dir[6] =
			{
				Vector(  1,  0,  0 ), Vector( -1,  0,  0 ),
				Vector(  0,  1,  0 ), Vector(  0, -1,  0 ),
				Vector(  0,  0,  1 ), Vector(  0,  0, -1 ),
			};

			const int nLayerCount = FPLUS_GI_TOD_SLOTS + 1;
			const int nTotalPasses = nLayerCount * 2; // Hop 1 (all valid) + Hop 2 (enclosed indoor/tunnel multi-bounce!)

			while ( s_GIBake.iDiffusionPass < nTotalPasses )
			{
				const int iHop = s_GIBake.iDiffusionPass / nLayerCount;
				const int iLayer = s_GIBake.iDiffusionPass % nLayerCount;
				const bool bIsToDPass = ( iLayer < FPLUS_GI_TOD_SLOTS );
				ProbeSH_t *pLayer = bIsToDPass
					? &s_GIBake.todSlots[ iLayer * nTotal ]
					: s_GIBake.staticLamps.Base();

				for ( int idx = 0; idx < nTotal; ++idx )
				{
					s_GIBake.diffuseScratch[idx] = pLayer[idx];
					if ( !s_GIBake.bProbeValid[idx] )
						continue;

					const uint8 mask = s_GIBake.uNeighborMask[idx];
					if ( mask == 0 )
						continue;

					// Attenuate spatial diffusion outdoors (open air has no extra wall bounce!)
					// while propagating rich 2-hop daylight & lamp bounce into enclosed rooms & road tunnels.
					const float flEnclosure = 1.0f - clamp( s_GIBake.vecMeta[idx].w, 0.0f, 1.0f );
					if ( iHop > 0 && bIsToDPass && flEnclosure < 0.35f )
						continue;

					const float flBounceAlbedo = ( iHop == 0 )
						? ( bIsToDPass ? ( 0.04f + 0.28f * flEnclosure ) : 0.36f )
						: ( bIsToDPass ? ( 0.24f * flEnclosure ) : ( 0.28f * ( 0.25f + 0.75f * flEnclosure ) ) );

					const int ix = idx % nx;
					const int iy = ( idx / nx ) % ny;
					const int iz = idx / ( nx * ny );

					int nVisNeighbors = 0;
					for ( int b = 0; b < 6; ++b )
						if ( mask & ( 1u << b ) ) ++nVisNeighbors;

					const float flSolidPerNeighbor = ( 4.0f * M_PI_F ) / (float)Max( nVisNeighbors, 6 );

					for ( int b = 0; b < 6; ++b )
					{
						if ( ( mask & ( 1u << b ) ) == 0 )
							continue;
						const int jx = ix + s_dx[b];
						const int jy = iy + s_dy[b];
						const int jz = iz + s_dz[b];
						if ( jx < 0 || jx >= nx || jy < 0 || jy >= ny || jz < 0 || jz >= nz )
							continue;
						const int jdx = jx + jy * nx + jz * nx * ny;
						if ( !s_GIBake.bProbeValid[jdx] )
							continue;

						// Neighbor's irradiance facing back toward this probe -> bounced into this probe
						const Vector vecIn = pLayer[jdx].Evaluate( -s_dir[b] ) * flBounceAlbedo;
						s_GIBake.diffuseScratch[idx].AddRadiance( s_dir[b], vecIn, flSolidPerNeighbor );
					}
					s_GIBake.diffuseScratch[idx].ClampFinite();
				}

				V_memcpy( pLayer, s_GIBake.diffuseScratch.Base(), nTotal * sizeof( ProbeSH_t ) );
				++s_GIBake.iDiffusionPass;

				if ( Plat_FloatTime() >= flDeadline )
					return;
			}

			s_GIBake.ePhase = GIBAKE_SAVE_AND_UPLOAD;
		}
		else if ( s_GIBake.ePhase == GIBAKE_SAVE_AND_UPLOAD )
		{
			// Commit baked data into live s_GIVolume
			s_GIVolume.Clear();
			s_GIVolume.vecOrigin = s_GIBake.vecOrigin;
			s_GIVolume.vecMax = s_GIBake.vecMax;
			s_GIVolume.nDims[0] = s_GIBake.nDims[0];
			s_GIVolume.nDims[1] = s_GIBake.nDims[1];
			s_GIVolume.nDims[2] = s_GIBake.nDims[2];
			s_GIVolume.nTotalProbes = s_GIBake.nTotalProbes;
			s_GIVolume.nValidProbes = s_GIBake.nValidProbes;
			s_GIVolume.windowLayers = s_GIBake.windowCount > 0;

			s_GIVolume.vecMeta.Swap( s_GIBake.vecMeta );
			s_GIVolume.staticLamps.Swap( s_GIBake.staticLamps );
			s_GIVolume.todSlots.Swap( s_GIBake.todSlots );
			s_GIVolume.bLoaded = ( s_GIVolume.nValidProbes > 0 );

			SyncGIGridInfoStruct();
			ForwardPlusGI_OnRTContentLost();

			if ( s_GIVolume.bLoaded && !SaveFPGIToDisk( s_szCurrentMapName ) )
				Warning( "[GI] Could not save maps/fpgi/%s.fpgi. This bake is only in memory.\n", s_szCurrentMapName );

			const double flElapsed = Plat_FloatTime() - s_GIBake.flStartTime;
			const bool bChainPCC = s_GIBake.bChainPCCAfterGI;
			Msg( "[HL2RPM Forward+ GI] GI bake finished in %.2fs (%d/%d valid probes).\n",
				flElapsed, s_GIVolume.nValidProbes, s_GIVolume.nTotalProbes );

			if ( s_GIVolume.bLoaded && GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() )
				ApplyDeferredAmbientField();
			s_GIBake.Reset();

			if ( bChainPCC )
			{
				ForwardPlus_StartBakePCC();
				if ( s_PCCBake.bActive )
					s_PCCBake.bPartOfBakeAll = true;
			}
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// 1-Pass GPU Blend of Bracketing GI ToD Slots into _rt_FPlusGIActive
// ---------------------------------------------------------------------------
void PickGIBracketSlots( float flHour, int &outSlotA, int &outSlotB, float &outTimeAlpha )
{
	flHour = fmodf( flHour, 24.0f );
	if ( flHour < 0.0f )
		flHour += 24.0f;

	// Clear diurnal slots are 0..6 (7 keyframes sorted ascending in [0..20])
	static const int kClearSlots = FPLUS_GI_SLOT_OVERCAST; // 7
	int iPrev = kClearSlots - 1;
	int iNext = 0;

	for ( int i = 0; i < kClearSlots; ++i )
	{
		const int iNextCand = ( i + 1 ) % kClearSlots;
		const float h0 = s_GISlotHours[i];
		const float h1 = s_GISlotHours[iNextCand];
		if ( iNextCand > i )
		{
			if ( flHour >= h0 && flHour <= h1 )
			{
				iPrev = i;
				iNext = iNextCand;
				break;
			}
		}
		else
		{
			if ( flHour >= h0 || flHour <= h1 )
			{
				iPrev = i;
				iNext = iNextCand;
				break;
			}
		}
	}

	outSlotA = iPrev;
	outSlotB = iNext;

	const float hA = s_GISlotHours[outSlotA];
	float hB = s_GISlotHours[outSlotB];
	float hQ = flHour;
	if ( hB <= hA )
	{
		hB += 24.0f;
		if ( hQ < hA )
			hQ += 24.0f;
	}
	const float span = Max( hB - hA, 0.01f );
	outTimeAlpha = GISmoothStep01( ( hQ - hA ) / span );
}

static void ExecuteGIBlendPass( float flHour, float flOvercast )
{
	if ( !s_GIVolume.bLoaded || !s_bGIRTsReady || !materials )
		return;

	EnsureGIMaterials();

	const int nx = s_GIVolume.nDims[0];
	const int ny = s_GIVolume.nDims[1];
	const int nz = s_GIVolume.nDims[2];
	const int nTotal = s_GIVolume.nTotalProbes;

	int iSlotA = 3, iSlotB = 3;
	float flTimeAlpha = 0.0f;
	PickGIBracketSlots( flHour, iSlotA, iSlotB, flTimeAlpha );

	// The overcast SH layer was captured at noon. Use the same
	// daylight window as the Deferred irradiance field.
	const float daylight = clamp( ( 6.4f - fabsf( flHour - 12.0f ) ) * 0.45f, 0.0f, 1.0f );
	const float flEffOvercast = clamp( flOvercast, 0.0f, 1.0f ) * daylight;

	// Upload static overcast + static BSP lamp layers once per load / RT reset
	if ( !s_bUploadedStatic )
	{
		UploadProbeSHLayerToRT( s_rtGIOvercast, &s_GIVolume.todSlots[ FPLUS_GI_SLOT_OVERCAST * nTotal ], s_GIVolume.vecMeta.Base(), nx, ny, nz );
		UploadProbeSHLayerToRT( s_rtGIStaticLamps, s_GIVolume.staticLamps.Base(), s_GIVolume.vecMeta.Base(), nx, ny, nz );
		s_bUploadedStatic = true;
	}

	// Upload bracketing slots A / B only when slot indices actually change
	if ( s_iUploadedSlotA != iSlotA )
	{
		UploadProbeSHLayerToRT( s_rtGISlotA, &s_GIVolume.todSlots[ iSlotA * nTotal ], s_GIVolume.vecMeta.Base(), nx, ny, nz );
		s_iUploadedSlotA = iSlotA;
	}
	if ( s_iUploadedSlotB != iSlotB )
	{
		UploadProbeSHLayerToRT( s_rtGISlotB, &s_GIVolume.todSlots[ iSlotB * nTotal ], s_GIVolume.vecMeta.Base(), nx, ny, nz );
		s_iUploadedSlotB = iSlotB;
	}

	IDeferredExtension *pExt = GetDeferredExt();
	if ( s_bGIBlendShaderAvail && s_pMatGIBlend && pExt )
	{
		forwardPlusGIBlendData_t blend;
		blend.flTimeAlpha = flTimeAlpha;
		blend.flOvercastAlpha = flEffOvercast;
		blend.flStaticLampScale = r_forwardplus_gi_lamp_scale.GetFloat();
		blend.flGIScale = 1.0f;
		blend.vecSkyTint.Init( 1.0f, 1.0f, 1.0f, 1.0f ); // w = 1: add static map lamps
		blend.vecAtlasDims.Init( (float)kGIAtlasMaxW, (float)kGIAtlasMaxH, 1.0f / (float)kGIAtlasMaxW, 1.0f / (float)kGIAtlasMaxH );

		QUEUE_FIRE( CommitForwardPlusGIBlendData, blend );
		ITexture *pA = s_rtGISlotA;
		ITexture *pB = s_rtGISlotB;
		ITexture *pOv = s_rtGIOvercast;
		ITexture *pLamps = s_rtGIStaticLamps;
		QUEUE_FIRE( CommitForwardPlusGIBlendTextures, pA, pB, pOv, pLamps );

		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->PushRenderTargetAndViewport( s_rtGIActive, 0, 0, kGIAtlasMaxW, kGIAtlasMaxH );
		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatGIBlend,
			0, 0, kGIAtlasMaxW, kGIAtlasMaxH,
			0.0f, 0.0f, (float)( kGIAtlasMaxW - 1 ), (float)( kGIAtlasMaxH - 1 ),
			kGIAtlasMaxW, kGIAtlasMaxH );
		pRenderContext->PopRenderTargetAndViewport();
	}
	else
	{
		// Defensive CPU blend fallback when FPLUS_GI_BLEND shader isn't loaded
		static CUtlVector< ProbeSH_t > s_CpuBlended;
		static CUtlVector< Vector4D >  s_CpuMeta;
		s_CpuBlended.SetCount( nTotal );
		s_CpuMeta.SetCount( nTotal );
		const ProbeSH_t *pA = &s_GIVolume.todSlots[ iSlotA * nTotal ];
		const ProbeSH_t *pB = &s_GIVolume.todSlots[ iSlotB * nTotal ];
		const ProbeSH_t *pOv = &s_GIVolume.todSlots[ FPLUS_GI_SLOT_OVERCAST * nTotal ];
		const ProbeSH_t *pL = s_GIVolume.staticLamps.Base();
		const Vector4D *pMetaSrc = s_GIVolume.vecMeta.Base();
		const float flLampS = r_forwardplus_gi_lamp_scale.GetFloat();

		for ( int i = 0; i < nTotal; ++i )
		{
			auto BlendV4 = [&]( const Vector4D &a, const Vector4D &b, const Vector4D &ov, const Vector4D &lm ) -> Vector4D
			{
				Vector4D t;
				t.x = Lerp( flEffOvercast, Lerp( flTimeAlpha, a.x, b.x ), ov.x ) + lm.x * flLampS;
				t.y = Lerp( flEffOvercast, Lerp( flTimeAlpha, a.y, b.y ), ov.y ) + lm.y * flLampS;
				t.z = Lerp( flEffOvercast, Lerp( flTimeAlpha, a.z, b.z ), ov.z ) + lm.z * flLampS;
				t.w = Lerp( flEffOvercast, Lerp( flTimeAlpha, a.w, b.w ), ov.w ) + lm.w * flLampS;
				return t;
			};
			s_CpuBlended[i].shR = BlendV4( pA[i].shR, pB[i].shR, pOv[i].shR, pL[i].shR );
			s_CpuBlended[i].shG = BlendV4( pA[i].shG, pB[i].shG, pOv[i].shG, pL[i].shG );
			s_CpuBlended[i].shB = BlendV4( pA[i].shB, pB[i].shB, pOv[i].shB, pL[i].shB );

			// Wave 4 BUG 6b: mirror fplus_gi_blend_ps30.fxc skyBounceWeight = saturate(max(skyVis, 1 - lampFrac))
			// so unlit shacks darken smoothly at night while bulb-lit interiors stay warm & bright (invalid < 0 untouched).
			Vector4D meta = pMetaSrc[i];
			if ( meta.w >= 0.0f )
			{
				const float flLampLum = Max( pL[i].shR.x * 0.2126f + pL[i].shG.x * 0.7152f + pL[i].shB.x * 0.0722f, 0.0f ) * flLampS;
				const float flSkyBounceLum = Max( pOv[i].shR.x * 0.2126f + pOv[i].shG.x * 0.7152f + pOv[i].shB.x * 0.0722f, 0.0f );
				const float flTotalLum = flLampLum + flSkyBounceLum;
				const float flLampFrac = ( flTotalLum > 0.003f ) ? clamp( flLampLum / flTotalLum, 0.0f, 1.0f ) : 0.0f;
				meta.w = clamp( Max( meta.w, 1.0f - flLampFrac ), 0.0f, 1.0f );
			}
			s_CpuMeta[i] = meta;
		}
		UploadProbeSHLayerToRT( s_rtGIActive, s_CpuBlended.Base(), s_CpuMeta.Base(), nx, ny, nz );
	}

	s_flLastBlendHour = flHour;
	s_flLastBlendOvercast = flOvercast;
	s_bGIBlendDirty = false;
}

// ---------------------------------------------------------------------------
// PART B — PCC Probe Discovery, Room AABB Measurement & ToD Cubemap Lookup
// ---------------------------------------------------------------------------
static void SortFloatsAsc( float *pVals, int nCount )
{
	for ( int i = 1; i < nCount; ++i )
	{
		float key = pVals[i];
		int j = i - 1;
		while ( j >= 0 && pVals[j] > key )
		{
			pVals[j + 1] = pVals[j];
			--j;
		}
		pVals[j + 1] = key;
	}
}

static void MeasurePCCRoomAABB( const Vector &vecOrigin, Vector &vecBoxMin, Vector &vecBoxMax, bool &bOutOutdoor )
{
	const float flMaxDist = 2048.0f;
	const float flPad = 12.0f;

	static const Vector s_Dirs[6] =
	{
		Vector(  1,  0,  0 ), Vector( -1,  0,  0 ),
		Vector(  0,  1,  0 ), Vector(  0, -1,  0 ),
		Vector(  0,  0,  1 ), Vector(  0,  0, -1 ),
	};
	static const Vector s_AxisU[6] =
	{
		Vector( 0, 1, 0 ), Vector( 0, 1, 0 ),
		Vector( 1, 0, 0 ), Vector( 1, 0, 0 ),
		Vector( 1, 0, 0 ), Vector( 1, 0, 0 ),
	};
	static const Vector s_AxisV[6] =
	{
		Vector( 0, 0, 1 ), Vector( 0, 0, 1 ),
		Vector( 0, 0, 1 ), Vector( 0, 0, 1 ),
		Vector( 0, 1, 0 ), Vector( 0, 1, 0 ),
	};
	static const float s_Offsets[3] = { -28.0f, 0.0f, 28.0f };

	CTraceFilterWorldOnly worldFilter;
	float flFaceDist[6];
	int nOutdoorFaces = 0;

	for ( int f = 0; f < 6; ++f )
	{
		float dists[9];
		int nDists = 0;
		int nSkyHits = 0;

		for ( int iu = 0; iu < 3; ++iu )
		{
			for ( int iv = 0; iv < 3; ++iv )
			{
				Vector vecStart = vecOrigin;
				const float du = s_Offsets[iu];
				const float dv = s_Offsets[iv];
				if ( du != 0.0f || dv != 0.0f )
				{
					Vector vecTarget = vecOrigin + s_AxisU[f] * du + s_AxisV[f] * dv;
					Ray_t offRay;
					offRay.Init( vecOrigin, vecTarget );
					trace_t trOff;
					enginetrace->TraceRay( offRay, MASK_SOLID_BRUSHONLY, &worldFilter, &trOff );
					if ( !trOff.startsolid )
					{
						if ( trOff.DidHit() )
						{
							Vector delta = trOff.endpos - vecOrigin;
							float len = delta.Length();
							if ( len > 4.0f )
								vecStart = vecOrigin + delta * ( ( len - 2.0f ) / len );
						}
						else
						{
							vecStart = vecTarget;
						}
					}
				}

				Ray_t ray;
				ray.Init( vecStart, vecStart + s_Dirs[f] * flMaxDist );
				trace_t tr;
				enginetrace->TraceRay( ray, MASK_SOLID_BRUSHONLY, &worldFilter, &tr );

				float d = flMaxDist;
				if ( tr.startsolid )
					d = 32.0f;
				else if ( !tr.DidHit() )
				{
					d = flMaxDist;
					++nSkyHits;
				}
				else if ( ( tr.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) != 0 )
				{
					d = Max( DotProduct( tr.endpos - vecOrigin, s_Dirs[f] ), 1024.0f );
					++nSkyHits;
				}
				else
				{
					d = DotProduct( tr.endpos - vecOrigin, s_Dirs[f] );
				}
				dists[nDists++] = clamp( d, 16.0f, flMaxDist );
			}
		}

		SortFloatsAsc( dists, nDists );
		float flChosen = dists[ ( nDists * 2 ) / 3 ];
		if ( nSkyHits >= 5 )
		{
			flChosen = Max( flChosen, 1536.0f );
			++nOutdoorFaces;
		}
		flFaceDist[f] = clamp( flChosen + flPad, 20.0f, flMaxDist );
	}

	bOutOutdoor = ( nOutdoorFaces >= 2 );
	vecBoxMax.x = vecOrigin.x + flFaceDist[0];
	vecBoxMin.x = vecOrigin.x - flFaceDist[1];
	vecBoxMax.y = vecOrigin.y + flFaceDist[2];
	vecBoxMin.y = vecOrigin.y - flFaceDist[3];
	vecBoxMax.z = vecOrigin.z + flFaceDist[4];
	vecBoxMin.z = vecOrigin.z - flFaceDist[5];
}

static void ComputePCCOBBFromAABB( const Vector &vecBoxMin, const Vector &vecBoxMax, float obb1[4], float obb2[4], float obb3[4] )
{
	Vector sz = vecBoxMax - vecBoxMin;
	sz.x = Max( sz.x, 32.0f );
	sz.y = Max( sz.y, 32.0f );
	sz.z = Max( sz.z, 32.0f );
	const float invX = 1.0f / sz.x;
	const float invY = 1.0f / sz.y;
	const float invZ = 1.0f / sz.z;

	obb1[0] = invX; obb1[1] = 0.0f; obb1[2] = 0.0f; obb1[3] = -vecBoxMin.x * invX;
	obb2[0] = 0.0f; obb2[1] = invY; obb2[2] = 0.0f; obb2[3] = -vecBoxMin.y * invY;
	obb3[0] = 0.0f; obb3[1] = 0.0f; obb3[2] = invZ; obb3[3] = -vecBoxMin.z * invZ;
}

// FirstMaterial includes handles from unmounted BSPs. Querying a shader
// variable on one of them tries to load a patch VMT from the old pak.
// Check both the owning material and its texture, allowing shared art.
static bool IsCurrentProbeAsset( const char *path )
{
	if ( !path || !*path )
		return false;
	if ( !V_strnicmp( path, "materials", 9 ) && ( path[9] == '/' || path[9] == '\\' ) )
		path += 10;
	if ( !V_strnicmp( path, "maps", 4 ) && ( path[4] == '/' || path[4] == '\\' ) )
	{
		path += 5;
		const int len = V_strlen( s_szCurrentMapName );
		if ( len <= 0 || V_strnicmp( path, s_szCurrentMapName, len ) ||
			( path[len] != '/' && path[len] != '\\' ) )
			return false;
	}
	return true;
}

bool ForwardPlus_ParseMapCubemap( const char *pszEnvmap, int &outX, int &outY, int &outZ )
{
	if ( !IsCurrentProbeAsset( pszEnvmap ) )
		return false;

	const char *pName = V_UnqualifiedFileName( pszEnvmap );
	if ( !pName || ( pName[0] != 'c' && pName[0] != 'C' ) )
		return false;

	const char *p = pName + 1;
	char *pEnd = NULL;
	long lx = strtol( p, &pEnd, 10 );
	if ( pEnd == p || *pEnd != '_' ) return false;
	p = pEnd + 1;
	long ly = strtol( p, &pEnd, 10 );
	if ( pEnd == p || *pEnd != '_' ) return false;
	p = pEnd + 1;
	long lz = strtol( p, &pEnd, 10 );
	if ( pEnd == p ) return false;
	if ( *pEnd != '\0' && *pEnd != '.' ) return false;

	outX = (int)lx; outY = (int)ly; outZ = (int)lz;
	return true;
}

// ---------------------------------------------------------------------------
// Offline Deferred reflection capture. A single set of six faces is recorded
// at a fixed time. The caller controls the clock and keeps the player near
// the probe for network visibility. There is no second scene render.
// ---------------------------------------------------------------------------
static const QAngle s_ProbeAngles[6] =
{
	QAngle( 0, 0, 0 ), QAngle( 0, 180, 0 ), QAngle( 0, 90, 0 ),
	QAngle( 0, -90, 0 ), QAngle( -90, 0, 0 ), QAngle( 90, 0, 0 )
};

struct DeferredCubeCapture
{
	int index, slot, face, settle, side, x, y;
	CUtlVector< Vector > faces[6];
	CUtlVector< uint16 > pixels;

	DeferredCubeCapture() : index( -1 ), slot( 0 ), face( 0 ), settle( 0 ), side( 0 ), x( 0 ), y( 0 ) {}
	void Cancel()
	{
		index = -1;
		for ( int n = 0; n < 6; ++n )
			faces[n].Purge();
		pixels.Purge();
	}
};

static DeferredCubeCapture s_DeferredCapture;

// Some fixed furnishings and train shells cannot be compiled as prop_static
// because of their model metadata. During offline captures only, admit a
// dynamic prop if it still matches an unaddressable, stationary BSP fixture.
// An idle actor, a dropped weapon or a closed door cannot qualify by velocity.
struct DeferredProbeFixture
{
	int model;
	Vector origin;
	QAngle angles;
	bool seen;
};

static CUtlVector<DeferredProbeFixture> s_ProbeFixtures;
static bool s_bReadProbeFixtures = false;

static void BeginProbeFixtures()
{
	if ( s_bReadProbeFixtures )
	{
		FOR_EACH_VEC( s_ProbeFixtures, i )
			s_ProbeFixtures[i].seen = false;
		return;
	}
	s_bReadProbeFixtures = true;
	char token[MAPKEY_MAXLENGTH];
	for ( const char *p = engine->GetMapEntitiesString(); p; p = MapEntity_SkipToNextEntity( p, token ) )
	{
		p = MapEntity_ParseToken( p, token );
		if ( !p || token[0] != '{' )
			break;
		if ( !MapEntity_ExtractValue( p, "classname", token ) || Q_stricmp( token, "prop_dynamic_override" ) )
			continue;
		DeferredProbeFixture f;
		f.model = -1;
		f.angles.Init();
		f.seen = false;
		bool placed = false, controlled = false;
		CEntityMapData data( const_cast<char *>( p ) );
		char key[MAPKEY_MAXLENGTH];
		for ( bool more = data.GetFirstKey( key, token ); more; more = data.GetNextKey( key, token ) )
		{
			if ( !token[0] )
				continue;
			if ( !Q_stricmp( key, "model" ) )
				f.model = modelinfo->GetModelIndex( token );
			else if ( !Q_stricmp( key, "origin" ) )
			{
				UTIL_StringToVector( f.origin.Base(), token );
				placed = true;
			}
			else if ( !Q_stricmp( key, "angles" ) )
				UTIL_StringToVector( f.angles.Base(), token );
			else if ( !Q_stricmp( key, "targetname" ) || !Q_stricmp( key, "parentname" ) ||
				!Q_stricmp( key, "DefaultAnim" ) || !Q_stricmp( key, "vscripts" ) ||
				!Q_strnicmp( key, "On", 2 ) || ( V_atoi( token ) &&
				( !Q_stricmp( key, "RandomAnimation" ) || !Q_stricmp( key, "StartDisabled" ) ) ) )
				controlled = true;
		}
		if ( placed && f.model > 0 && !controlled )
			s_ProbeFixtures.AddToTail( f );
	}
	Msg( "[pcc-bake] %d stationary prop candidates\n", s_ProbeFixtures.Count() );
}

bool DeferredProbe_IsFixedProp( C_BaseAnimating *prop )
{
	if ( !DeferredProbe_Pending() || !prop || !prop->GetClientClass() ||
		Q_stricmp( prop->GetClientClass()->m_pNetworkName, "CDynamicProp" ) ||
		prop->GetEntityName()[0] || prop->GetMoveParent() || prop->GetOwnerEntity() ||
		prop->GetAbsVelocity().LengthSqr() > 0.01f )
		return false;
	const int model = prop->GetModelIndex();
	FOR_EACH_VEC( s_ProbeFixtures, i )
	{
		DeferredProbeFixture &f = s_ProbeFixtures[i];
		if ( model != f.model || prop->GetAbsOrigin().DistToSqr( f.origin ) > 0.25f )
			continue;
		const QAngle &a = prop->GetAbsAngles();
		if ( fabsf( AngleDiff( a.x, f.angles.x ) ) > 0.5f ||
			 fabsf( AngleDiff( a.y, f.angles.y ) ) > 0.5f ||
			 fabsf( AngleDiff( a.z, f.angles.z ) ) > 0.5f )
			continue;
		f.seen = true;
		return true;
	}
	return false;
}

static void ReleasePCCProbes()
{
	DeferredReleaseLocalProbes();
	s_DeferredCapture.Cancel();
	s_ProbeFixtures.Purge();
	s_bReadProbeFixtures = false;
	for ( int i = 0; i < s_PCCProbes.Count(); ++i )
	{
		for ( int k = 0; k < FPLUS_PCC_TOD_SLOTS; ++k )
		{
			if ( s_PCCProbes[i].pToDTex[k] )
			{
				s_PCCProbes[i].pToDTex[k]->DecrementReferenceCount();
				s_PCCProbes[i].pToDTex[k] = NULL;
			}
		}
	}
	s_PCCProbes.Purge();
}

static void BuildToDCubemapRelPath( const ForwardPlus_PCCProbe_t &p, int iSlot, char *pszTexName, int nTexSize, char *pszDiskPath, int nDiskSize )
{
	if ( pszTexName && nTexSize > 0 )
		Q_snprintf( pszTexName, nTexSize, "maps/%s/fplus_tod/c%d_%d_%d_t%d", s_szCurrentMapName, p.ix, p.iy, p.iz, iSlot );
	if ( pszDiskPath && nDiskSize > 0 )
		Q_snprintf( pszDiskPath, nDiskSize, "materials/maps/%s/fplus_tod/c%d_%d_%d_t%d.vtf", s_szCurrentMapName, p.ix, p.iy, p.iz, iSlot );
}

void ForwardPlus_GetToDCubemapName( int index, int slot, char *name, int size )
{
	BuildToDCubemapRelPath( s_PCCProbes[index].info, slot, name, size, NULL, 0 );
}

static void RefreshProbeToDAvailability( PCCProbeRuntime_t &pr )
{
	pr.info.bHasToDCubemaps = false;
	if ( !g_pFullFileSystem || !s_szCurrentMapName[0] )
		return;

	int nPresent = 0;
	for ( int k = 0; k < FPLUS_PCC_TOD_SLOTS; ++k )
	{
		char szDisk[MAX_PATH];
		BuildToDCubemapRelPath( pr.info, k, NULL, 0, szDisk, sizeof( szDisk ) );
		if ( g_pFullFileSystem->FileExists( szDisk, RPMMapInputPathID() ) )
			++nPresent;
	}
	pr.info.bHasToDCubemaps = ( nPresent == FPLUS_PCC_TOD_SLOTS );
}

static int FindOrAddPCCProbe( int ix, int iy, int iz )
{
	for ( int i = 0; i < s_PCCProbes.Count(); ++i )
	{
		const ForwardPlus_PCCProbe_t &p = s_PCCProbes[i].info;
		if ( p.ix == ix && p.iy == iy && p.iz == iz )
			return i;
	}

	PCCProbeRuntime_t pr;
	Q_memset( &pr, 0, sizeof( pr ) );
	pr.info.ix = ix;
	pr.info.iy = iy;
	pr.info.iz = iz;
	pr.info.vecOrigin.Init( (float)ix, (float)iy, (float)iz );
	if ( enginetrace )
		MeasurePCCRoomAABB( pr.info.vecOrigin, pr.info.vecBoxMin, pr.info.vecBoxMax, pr.info.bOutdoor );
	else
	{
		pr.info.vecBoxMin = pr.info.vecOrigin - Vector( 512, 512, 256 );
		pr.info.vecBoxMax = pr.info.vecOrigin + Vector( 512, 512, 256 );
		pr.info.bOutdoor = true;
	}
	ComputePCCOBBFromAABB( pr.info.vecBoxMin, pr.info.vecBoxMax, pr.info.obb1, pr.info.obb2, pr.info.obb3 );
	RefreshProbeToDAvailability( pr );
	return s_PCCProbes.AddToTail( pr );
}

void ForwardPlus_SyncPCCProbesFromMap()
{
	ReleasePCCProbes();
	ExtractCurrentMapName( s_szCurrentMapName, sizeof( s_szCurrentMapName ) );

	// 1. Parse BSP LUMP_CUBEMAPS directly for complete probe coverage
	if ( modelinfo && g_pFullFileSystem )
	{
		const model_t *pWorld = modelinfo->GetModel( 1 );
		const char *pszMapPath = pWorld ? modelinfo->GetModelName( pWorld ) : NULL;
		if ( pszMapPath && pszMapPath[0] )
		{
			FileHandle_t fh = g_pFullFileSystem->Open( pszMapPath, "rb", "GAME" );
			if ( fh )
			{
				dheader_t hdr;
				if ( g_pFullFileSystem->Read( &hdr, sizeof( hdr ), fh ) == sizeof( hdr ) )
				{
					const lump_t &lump = hdr.lumps[LUMP_CUBEMAPS];
					if ( lump.filelen > 0 && ( lump.filelen % sizeof( dcubemapsample_t ) ) == 0 )
					{
						const int nCount = lump.filelen / sizeof( dcubemapsample_t );
						CUtlVector< dcubemapsample_t > samples;
						samples.SetCount( nCount );
						g_pFullFileSystem->Seek( fh, lump.fileofs, FILESYSTEM_SEEK_HEAD );
						g_pFullFileSystem->Read( samples.Base(), lump.filelen, fh );
						for ( int i = 0; i < nCount; ++i )
						{
							FindOrAddPCCProbe( samples[i].origin[0], samples[i].origin[1], samples[i].origin[2] );
						}
					}
				}
				g_pFullFileSystem->Close( fh );
			}
		}
	}

	// 2. Also scan loaded materials for patched $envmap cubemap origins
	if ( materials )
	{
		for ( MaterialHandle_t h = materials->FirstMaterial(); h != materials->InvalidMaterial(); h = materials->NextMaterial( h ) )
		{
			IMaterial *pMat = materials->GetMaterial( h );
			if ( !pMat || !pMat->IsPrecached() || !IsCurrentProbeAsset( pMat->GetName() ) ||
				IsErrorMaterial( pMat ) )
				continue;
			bool bFound = false;
			IMaterialVar *pVar = pMat->FindVar( "$envmap", &bFound, false );
			if ( !bFound || !pVar || !pVar->IsDefined() )
				continue;

			const char *pszEnv = NULL;
			if ( pVar->GetType() == MATERIAL_VAR_TYPE_STRING )
				pszEnv = pVar->GetStringValue();
			else if ( pVar->GetType() == MATERIAL_VAR_TYPE_TEXTURE && pVar->GetTextureValue() )
				pszEnv = pVar->GetTextureValue()->GetName();

			int cx = 0, cy = 0, cz = 0;
			if ( ForwardPlus_ParseMapCubemap( pszEnv, cx, cy, cz ) )
				FindOrAddPCCProbe( cx, cy, cz );
		}
	}

	int nBaked = 0;
	for ( int i = 0; i < s_PCCProbes.Count(); ++i )
		if ( s_PCCProbes[i].info.bHasToDCubemaps ) ++nBaked;

	Msg( "[HL2RPM Forward+ PCC] Synced %d env_cubemap probes (%d have baked ToD cubemaps).\n",
		s_PCCProbes.Count(), nBaked );
}

int ForwardPlus_GetPCCProbeCount()
{
	return s_PCCProbes.Count();
}

const ForwardPlus_PCCProbe_t *ForwardPlus_GetPCCProbe( int iProbeIdx )
{
	if ( iProbeIdx < 0 || iProbeIdx >= s_PCCProbes.Count() )
		return NULL;
	return &s_PCCProbes[iProbeIdx].info;
}

int ForwardPlus_FindPCCProbeByCoords( int ix, int iy, int iz )
{
	for ( int i = 0; i < s_PCCProbes.Count(); ++i )
	{
		const ForwardPlus_PCCProbe_t &p = s_PCCProbes[i].info;
		if ( p.ix == ix && p.iy == iy && p.iz == iz )
			return i;
	}
	return -1;
}

int ForwardPlus_FindNearestPCCProbe( const Vector &vecPos )
{
	int iBest = -1;
	float flBestD2 = FLT_MAX;
	for ( int i = 0; i < s_PCCProbes.Count(); ++i )
	{
		const float d2 = vecPos.DistToSqr( s_PCCProbes[i].info.vecOrigin );
		if ( d2 < flBestD2 )
		{
			flBestD2 = d2;
			iBest = i;
		}
	}
	return iBest;
}

static ITexture *GetOrLoadProbeSlotTexture( PCCProbeRuntime_t &pr, int iSlot )
{
	if ( iSlot < 0 || iSlot >= FPLUS_PCC_TOD_SLOTS || !materials )
		return NULL;

	if ( pr.pToDTex[iSlot] )
		return pr.pToDTex[iSlot];
	if ( pr.bSlotTriedLoad[iSlot] )
		return NULL;
	pr.bSlotTriedLoad[iSlot] = true;

	char szTexName[MAX_PATH], szDisk[MAX_PATH];
	BuildToDCubemapRelPath( pr.info, iSlot, szTexName, sizeof( szTexName ), szDisk, sizeof( szDisk ) );
	if ( !g_pFullFileSystem || !g_pFullFileSystem->FileExists( szDisk, RPMMapInputPathID() ) )
		return NULL;

	// A 128^2 FP16 cube is over 1 MiB. In Deferred the fullscreen
	// resolve only needs the current room. Release stale slot references
	// on a cache miss, allowing for queued frames and short backtracking.
	// Forward+ still retains its per-material bindings for the entire map.
	if ( !ForwardPlus_IsEnabled() )
	{
		for ( int i = 0; i < s_PCCProbes.Count(); ++i )
		{
			PCCProbeRuntime_t &old = s_PCCProbes[i];
			if ( &old == &pr || gpGlobals->framecount - old.iLastDeferredFrame < 120 )
				continue;
			for ( int j = 0; j < FPLUS_PCC_TOD_SLOTS; ++j )
				if ( old.pToDTex[j] )
				{
					old.pToDTex[j]->DecrementReferenceCount();
					old.pToDTex[j] = NULL;
					old.bSlotTriedLoad[j] = false;
				}
		}
	}
	ITexture *pTex = materials->FindTexture( szTexName, TEXTURE_GROUP_CUBE_MAP, false );
	if ( pTex && !pTex->IsError() )
	{
		pTex->IncrementReferenceCount();
		pr.pToDTex[iSlot] = pTex;
		return pTex;
	}
	return NULL;
}

bool ForwardPlus_GetToDCubemaps(
	int iProbeIdx,
	float flHour,
	float flOvercast,
	ITexture **ppTexA,
	ITexture **ppTexB,
	float *pflBlend )
{
	if ( ppTexA ) *ppTexA = NULL;
	if ( ppTexB ) *ppTexB = NULL;
	if ( pflBlend ) *pflBlend = 0.0f;

	if ( iProbeIdx < 0 || iProbeIdx >= s_PCCProbes.Count() )
		return false;

	PCCProbeRuntime_t &pr = s_PCCProbes[iProbeIdx];
	if ( !pr.info.bHasToDCubemaps )
		return false;

	static_assert( PCCCycle::CLOUDY == FPLUS_PCC_SLOT_OVERCAST, "Unexpected PCC slot order" );
	const PCCCycle::Pair slots = PCCCycle::Select( flHour, flOvercast );
	float flBlend = slots.weight;
	pr.iLastDeferredFrame = gpGlobals->framecount;
	ITexture *pA = GetOrLoadProbeSlotTexture( pr, slots.a );
	ITexture *pB = slots.b == slots.a ? pA : GetOrLoadProbeSlotTexture( pr, slots.b );
	if ( !pA && !pB )
		return false;
	if ( !pA ) { pA = pB; flBlend = 0.0f; }
	if ( !pB ) { pB = pA; flBlend = 0.0f; }

	if ( ppTexA ) *ppTexA = pA;
	if ( ppTexB ) *ppTexB = pB;
	if ( pflBlend ) *pflBlend = flBlend;
	return true;
}

bool ForwardPlus_GetToDCubemapsForPos(
	const Vector &vecPos,
	float flHour,
	float flOvercast,
	ITexture **ppTexA,
	ITexture **ppTexB,
	float *pflBlend,
	int *pOutProbeIdx )
{
	const int iProbe = ForwardPlus_FindNearestPCCProbe( vecPos );
	if ( pOutProbeIdx )
		*pOutProbeIdx = iProbe;
	if ( iProbe < 0 )
		return false;
	return ForwardPlus_GetToDCubemaps( iProbe, flHour, flOvercast, ppTexA, ppTexB, pflBlend );
}

// ---------------------------------------------------------------------------
// PART B — Karis 2013 Hammersley GGX Roughness Prefilter & Cubemap VTF Writer
// ---------------------------------------------------------------------------

// Exact D3D9 cubemap direction for face 0..5 (+X,-X,+Y,-Y,+Z,-Z) at pixel (x,y) of NxN
// Verified algebraically against Source's CVTFTexture::FixCubemapFaceOrientation().
static inline Vector D3D9CubemapDir( int iFace, float s, float t )
{
	Vector d;
	switch ( iFace )
	{
	case 0: d.Init(  1.0f, -t, -s ); break; // +X (CUBEMAP_FACE_RIGHT)
	case 1: d.Init( -1.0f, -t,  s ); break; // -X (CUBEMAP_FACE_LEFT)
	case 2: d.Init(  s,  1.0f,  t ); break; // +Y (CUBEMAP_FACE_BACK)
	case 3: d.Init(  s, -1.0f, -t ); break; // -Y (CUBEMAP_FACE_FRONT)
	case 4: d.Init(  s, -t,  1.0f ); break; // +Z (CUBEMAP_FACE_UP)
	default: d.Init( -s, -t, -1.0f ); break; // -Z (CUBEMAP_FACE_DOWN)
	}
	VectorNormalize( d );
	return d;
}

// Sample captured camera faces (6 x NxN linear RGB, matching CEnvProbeViewDeferred QAngles):
//   0:+X (0,0,0), 1:-X (0,180,0), 2:+Y (0,90,0), 3:-Y (0,-90,0), 4:+Z (-90,0,0), 5:-Z (90,0,0)
static Vector SampleLinearCamCube( const Vector *const pFaces[6], int nSize, const Vector &d, bool centres )
{
	const float ax = fabsf( d.x ), ay = fabsf( d.y ), az = fabsf( d.z );
	int iFace = 0;
	float u = 0.5f, v = 0.5f;

	if ( ax >= ay && ax >= az )
	{
		const float inv = 0.5f / Max( ax, 1e-5f );
		if ( d.x >= 0.0f ) { iFace = 0; u = 0.5f - d.y * inv; v = 0.5f - d.z * inv; }
		else               { iFace = 1; u = 0.5f + d.y * inv; v = 0.5f - d.z * inv; }
	}
	else if ( ay >= az )
	{
		const float inv = 0.5f / Max( ay, 1e-5f );
		if ( d.y >= 0.0f ) { iFace = 2; u = 0.5f + d.x * inv; v = 0.5f - d.z * inv; }
		else               { iFace = 3; u = 0.5f - d.x * inv; v = 0.5f - d.z * inv; }
	}
	else
	{
		const float inv = 0.5f / Max( az, 1e-5f );
		if ( d.z >= 0.0f ) { iFace = 4; u = 0.5f - d.y * inv; v = 0.5f + d.x * inv; }
		else               { iFace = 5; u = 0.5f - d.y * inv; v = 0.5f - d.x * inv; }
	}

	// A Deferred pixel at (i + 0.5) / N is already centred on texel i.
	// Scaling by N - 1 a second time pulls the two faces apart by up to
	// one texel and blurs features near the edges. Keep the original
	// Forward+ sampler for the legacy capture path.
	const float span = centres ? (float)nSize : (float)( nSize - 1 );
	const float offset = centres ? -0.5f : 0.0f;
	const float fx = clamp( u * span + offset, 0.0f, (float)( nSize - 1 ) );
	const float fy = clamp( v * span + offset, 0.0f, (float)( nSize - 1 ) );
	const int x0 = clamp( (int)fx, 0, nSize - 1 );
	const int y0 = clamp( (int)fy, 0, nSize - 1 );
	const int x1 = Min( x0 + 1, nSize - 1 );
	const int y1 = Min( y0 + 1, nSize - 1 );
	const float tx = fx - (float)x0;
	const float ty = fy - (float)y0;

	const Vector *pFace = pFaces[iFace];
	const Vector &c00 = pFace[ y0 * nSize + x0 ];
	const Vector &c10 = pFace[ y0 * nSize + x1 ];
	const Vector &c01 = pFace[ y1 * nSize + x0 ];
	const Vector &c11 = pFace[ y1 * nSize + x1 ];
	const Vector top = c00 * ( 1.0f - tx ) + c10 * tx;
	const Vector bot = c01 * ( 1.0f - tx ) + c11 * tx;
	return top * ( 1.0f - ty ) + bot * ty;
}

static inline float RadicalInverseVdC( uint32 bits )
{
	bits = ( bits << 16u ) | ( bits >> 16u );
	bits = ( ( bits & 0x55555555u ) << 1u ) | ( ( bits & 0xAAAAAAAAu ) >> 1u );
	bits = ( ( bits & 0x33333333u ) << 2u ) | ( ( bits & 0xCCCCCCCCu ) >> 2u );
	bits = ( ( bits & 0x0F0F0F0Fu ) << 4u ) | ( ( bits & 0xF0F0F0F0u ) >> 4u );
	bits = ( ( bits & 0x00FF00FFu ) << 8u ) | ( ( bits & 0xFF00FF00u ) >> 8u );
	return (float)bits * 2.3283064365386963e-10f; // / 2^32
}

static inline void BuildONBFrisvad( const Vector &N, Vector &T, Vector &B )
{
	const float s = ( N.z >= 0.0f ) ? 1.0f : -1.0f;
	const float a = -1.0f / ( s + N.z );
	const float b = N.x * N.y * a;
	T.Init( 1.0f + s * N.x * N.x * a, s * b, -s * N.x );
	B.Init( b, s + N.y * N.y * a, -N.y );
}

// Both capture paths feed the same GGX filter. Deferred passes linear RGB
// directly. Forward+ supplies 8-bit faces and the inverse capture exposure.
// flInvCaptureTone = 1.0 / flCaptureTone recovers true scene-linear HDR radiance from fixed-exposure RT capture.
static bool PrefilterAndWriteCubemapVTF( const PCCProbeRuntime_t &pr, int iSlot, const unsigned char *pCapturedRGBA[6], float flInvCaptureTone,
	const Vector *const *pLinear = NULL )
{
	if ( !g_pFullFileSystem || !s_szCurrentMapName[0] )
		return false;

	flInvCaptureTone = clamp( flInvCaptureTone, 0.25f, 8.0f );

	// Build 4-level linear box-filter pyramid (128, 64, 32, 16) for firefly-free filtered GGX sampling
	static const int kPyrLevels = 4;
	static const int kPyrSizes[kPyrLevels] = { 128, 64, 32, 16 };
	CUtlVector< Vector > pyr[kPyrLevels][6];

	for ( int f = 0; f < 6; ++f )
	{
		pyr[0][f].SetCount( 128 * 128 );
		const unsigned char *pSrc = pCapturedRGBA ? pCapturedRGBA[f] : NULL;
		for ( int i = 0; i < 128 * 128; ++i )
		{
			if ( pLinear )
			{
				pyr[0][f][i] = pLinear[f][i];
				continue;
			}
			pyr[0][f][i].Init(
				SanitizeCubemapLinear( SRGBByteToLin( pSrc[ i * 4 + 0 ] ) * flInvCaptureTone ),
				SanitizeCubemapLinear( SRGBByteToLin( pSrc[ i * 4 + 1 ] ) * flInvCaptureTone ),
				SanitizeCubemapLinear( SRGBByteToLin( pSrc[ i * 4 + 2 ] ) * flInvCaptureTone ) );
		}
		for ( int lv = 1; lv < kPyrLevels; ++lv )
		{
			const int prevN = kPyrSizes[ lv - 1 ];
			const int curN = kPyrSizes[ lv ];
			pyr[lv][f].SetCount( curN * curN );
			for ( int y = 0; y < curN; ++y )
			{
				for ( int x = 0; x < curN; ++x )
				{
					const Vector sum =
						pyr[lv - 1][f][ ( y * 2 + 0 ) * prevN + ( x * 2 + 0 ) ] +
						pyr[lv - 1][f][ ( y * 2 + 0 ) * prevN + ( x * 2 + 1 ) ] +
						pyr[lv - 1][f][ ( y * 2 + 1 ) * prevN + ( x * 2 + 0 ) ] +
						pyr[lv - 1][f][ ( y * 2 + 1 ) * prevN + ( x * 2 + 1 ) ];
					pyr[lv][f][ y * curN + x ].Init(
						SanitizeCubemapLinear( sum.x * 0.25f ),
						SanitizeCubemapLinear( sum.y * 0.25f ),
						SanitizeCubemapLinear( sum.z * 0.25f ) );
				}
			}
		}
	}

	const Vector *pPyrPtrs[kPyrLevels][6];
	for ( int lv = 0; lv < kPyrLevels; ++lv )
		for ( int f = 0; f < 6; ++f )
			pPyrPtrs[lv][f] = pyr[lv][f].Base();

	IVTFTexture *pVTF = CreateVTFTexture();
	if ( !pVTF )
		return false;

	// Match fplus_shared.h:52 (bCubeSRGB = (GetHDRType() == HDR_TYPE_NONE)):
	// Under DX9 HDR, FPLUS_BRUSH/FPLUS_MODEL sample s10/s11 linearly -> store RGBA16161616F linear HDR!
	// Under LDR, store BGRA8888 with TEXTUREFLAGS_SRGB.
	const bool bWriteLinearHDR = ( g_pMaterialSystemHardwareConfig != NULL )
		&& ( g_pMaterialSystemHardwareConfig->GetHDRType() != HDR_TYPE_NONE );
	const ImageFormat fmtInit = bWriteLinearHDR ? IMAGE_FORMAT_RGBA16161616F : IMAGE_FORMAT_RGBA8888;
	const int nFlags = TEXTUREFLAGS_ENVMAP | TEXTUREFLAGS_TRILINEAR | TEXTUREFLAGS_NOLOD
		| ( bWriteLinearHDR ? 0 : TEXTUREFLAGS_SRGB );

	if ( !pVTF->Init( kPCCCubeRes, kPCCCubeRes, 1, fmtInit, nFlags, 1, kPCCCubeMips ) )
	{
		DestroyVTFTexture( pVTF );
		return false;
	}

	// Prefilter every mip 0..7 in exact D3D9 cubemap face layout
	const int nActualMips = Min( pVTF->MipCount(), kPCCCubeMips );
	Vector vecReflAccum( 0.0f, 0.0f, 0.0f );
	int nReflCount = 0;

	struct GGXSampleTS_t
	{
		float hx, hy, hz; // tangent-space unit half-vector H
		float twoHz;      // 2 * NdotH = 2 * hz
		float w;          // NdotL = 2 * hz^2 - 1 (> 0)
	};

	for ( int iMip = 0; iMip < nActualMips; ++iMip )
	{
		int nW = 0, nH = 0, nD = 0;
		pVTF->ComputeMipLevelDimensions( iMip, &nW, &nH, &nD );
		const float flRough = clamp( (float)iMip / 5.0f, 0.0f, 1.0f );
		const float flA = flRough * flRough;
		const float flA2 = flA * flA;
		// Lobe-matched stratified Hammersley counts (Mip 1 is narrow on 64x64 pyr[1], Mip 2 on 32x32 pyr[2])
		const int nSamples = ( iMip == 0 ) ? 1 : ( ( iMip == 1 ) ? 12 : ( ( iMip == 2 ) ? 16 : 24 ) );
		// Choose prefiltered pyramid level proportional to roughness lobe width (firefly-free!)
		const int iSrcPyr = ( iMip == 0 ) ? 0 : clamp( iMip - 1, 0, kPyrLevels - 1 );
		const int nSrcN = kPyrSizes[iSrcPyr];
		const Vector *const *pSrcCube = pPyrPtrs[iSrcPyr];

		// Precompute exact Karis 2013 tangent-space GGX half-vectors & NdotL weights ONCE per mip!
		// Eliminates all SinCos/sqrtf/RadicalInverseVdC/normalize calls from the 32K+ pixel inner loop!
		GGXSampleTS_t samplesTS[32];
		int nValidSamples = 0;
		float flTotalW = 0.0f;
		if ( iMip > 0 )
		{
			for ( int si = 0; si < nSamples; ++si )
			{
				const float xi0 = ( (float)si + 0.5f ) / (float)nSamples;
				const float xi1 = RadicalInverseVdC( (uint32)si );
				const float phi = 2.0f * M_PI_F * xi0;
				const float cosTheta = sqrtf( Max( ( 1.0f - xi1 ) / ( 1.0f + ( flA2 - 1.0f ) * xi1 ), 1e-6f ) );
				const float ndotl = 2.0f * cosTheta * cosTheta - 1.0f;
				if ( ndotl <= 1e-4f )
					continue;
				const float sinTheta = sqrtf( Max( 1.0f - cosTheta * cosTheta, 0.0f ) );
				float sp, cp;
				SinCos( phi, &sp, &cp );
				GGXSampleTS_t &dst = samplesTS[nValidSamples++];
				dst.hx = cp * sinTheta;
				dst.hy = sp * sinTheta;
				dst.hz = cosTheta;
				dst.twoHz = 2.0f * cosTheta;
				dst.w = ndotl;
				flTotalW += ndotl;
			}
		}
		const float flInvTotalW = ( flTotalW > 1e-4f ) ? ( 1.0f / flTotalW ) : 0.0f;
		const float flInvW2 = 2.0f / (float)nW;
		const float flInvH2 = 2.0f / (float)nH;

		for ( int iFace = 0; iFace < 6; ++iFace )
		{
			unsigned char *pDst = pVTF->ImageData( 0, iFace, iMip );
			if ( !pDst )
				continue;

			for ( int y = 0; y < nH; ++y )
			{
				const float t = ( (float)y + 0.5f ) * flInvH2 - 1.0f;
				for ( int x = 0; x < nW; ++x )
				{
					const float s = ( (float)x + 0.5f ) * flInvW2 - 1.0f;
					const Vector N = D3D9CubemapDir( iFace, s, t );

					Vector col;
					if ( iMip == 0 || nValidSamples == 0 )
					{
						col = SampleLinearCamCube( pPyrPtrs[0], kPCCCubeRes, N, pLinear != NULL );
						if ( iMip == 0 )
						{
							vecReflAccum += col;
							++nReflCount;
						}
					}
					else
					{
						Vector T, B;
						BuildONBFrisvad( N, T, B );
						Vector accum( 0.0f, 0.0f, 0.0f );

						for ( int si = 0; si < nValidSamples; ++si )
						{
							const GGXSampleTS_t &gs = samplesTS[si];
							const float hx = T.x * gs.hx + B.x * gs.hy + N.x * gs.hz;
							const float hy = T.y * gs.hx + B.y * gs.hy + N.y * gs.hz;
							const float hz = T.z * gs.hx + B.z * gs.hy + N.z * gs.hz;
							const Vector L( hx * gs.twoHz - N.x, hy * gs.twoHz - N.y, hz * gs.twoHz - N.z );
							accum += SampleLinearCamCube( pSrcCube, nSrcN, L, pLinear != NULL ) * gs.w;
						}
						col = accum * flInvTotalW;
					}

					// Airtight NaN / Inf / negative / extreme-HDR-spike sanitization for baked VTFs
					col.x = SanitizeCubemapLinear( col.x );
					col.y = SanitizeCubemapLinear( col.y );
					col.z = SanitizeCubemapLinear( col.z );

					if ( bWriteLinearHDR )
					{
						uint16 *pHalf = reinterpret_cast< uint16 * >( pDst ) + ( y * nW + x ) * 4;
						pHalf[0] = FloatToHalf( col.x );
						pHalf[1] = FloatToHalf( col.y );
						pHalf[2] = FloatToHalf( col.z );
						pHalf[3] = FloatToHalf( 1.0f );
					}
					else
					{
						unsigned char *pPx = pDst + ( y * nW + x ) * 4;
						pPx[0] = LinToSRGBByte( col.x );
						pPx[1] = LinToSRGBByte( col.y );
						pPx[2] = LinToSRGBByte( col.z );
						pPx[3] = 255;
					}
				}
			}
		}

		// Populate fallback 7th spheremap face cleanly when writing RGBA16161616F
		if ( bWriteLinearHDR && pVTF->FaceCount() >= 7 )
		{
			unsigned char *pSrc0 = pVTF->ImageData( 0, 0, iMip );
			unsigned char *pDst6 = pVTF->ImageData( 0, 6, iMip );
			if ( pSrc0 && pDst6 )
				V_memcpy( pDst6, pSrc0, (size_t)nW * (size_t)nH * 8 );
		}
	}

	if ( bWriteLinearHDR )
	{
		if ( nReflCount > 0 )
		{
			const float invN = 1.0f / (float)nReflCount;
			Vector refl(
				SanitizeCubemapLinear( vecReflAccum.x * invN ),
				SanitizeCubemapLinear( vecReflAccum.y * invN ),
				SanitizeCubemapLinear( vecReflAccum.z * invN ) );
			pVTF->SetReflectivity( refl );
		}
	}
	else
	{
		if ( pVTF->FaceCount() >= 7 )
			pVTF->GenerateSpheremap( LOOK_DOWN_Z );
		pVTF->ComputeReflectivity();
		pVTF->ConvertImageFormat( IMAGE_FORMAT_BGRA8888, false );
	}

	CUtlBuffer outBuf;
	const bool bSerialized = pVTF->Serialize( outBuf );
	DestroyVTFTexture( pVTF );
	if ( !bSerialized || outBuf.TellPut() <= 0 )
		return false;

	char szDir[MAX_PATH];
	Q_snprintf( szDir, sizeof( szDir ), "materials/maps/%s/fplus_tod", s_szCurrentMapName );
	g_pFullFileSystem->CreateDirHierarchy( szDir, "MOD" );

	char szDiskPath[MAX_PATH];
	BuildToDCubemapRelPath( pr.info, iSlot, NULL, 0, szDiskPath, sizeof( szDiskPath ) );
	FileHandle_t fh = g_pFullFileSystem->Open( szDiskPath, "wb", "MOD" );
	if ( !fh )
	{
		Warning( "[HL2RPM Forward+ PCC] Failed to write '%s'.\n", szDiskPath );
		return false;
	}
	const int written = g_pFullFileSystem->Write( outBuf.Base(), outBuf.TellPut(), fh );
	g_pFullFileSystem->Close( fh );
	return written == outBuf.TellPut();
}

CON_COMMAND_F( r_deferred_capture_probe, "Offline linear HDR cubemap. x y z slot (0..4), or cancel.", FCVAR_CHEAT )
{
	DeferredCubeCapture &c = s_DeferredCapture;
	if ( args.ArgC() == 2 && !Q_stricmp( args[1], "cancel" ) )
	{
		c.Cancel();
		return;
	}
	if ( args.ArgC() != 5 || !engine->IsInGame() || !GetDeferredManager() ||
		!GetDeferredManager()->IsDeferredRenderingEnabled() || s_GIBake.ePhase != GIBAKE_IDLE ||
		s_PCCBake.bActive || c.index >= 0 )
	{
		Warning( "[pcc-bake] Need an idle Deferred view and x y z slot.\n" );
		return;
	}
	int values[4];
	for ( int k = 0; k < 4; ++k )
	{
		char *end = NULL;
		const long n = strtol( args[k+1], &end, 10 );
		if ( !end || *end || end == args[k+1] || n < -32768 || n > 32768 )
		{
			Warning( "[pcc-bake] Invalid probe coordinates or slot.\n" );
			return;
		}
		values[k] = (int)n;
	}
	if ( values[3] < 0 || values[3] >= FPLUS_PCC_TOD_SLOTS )
		return;
	for ( int i = 0; i < s_PCCProbes.Count(); ++i )
	{
		const ForwardPlus_PCCProbe_t &p = s_PCCProbes[i].info;
		if ( p.ix == values[0] && p.iy == values[1] && p.iz == values[2] )
		{
			BeginProbeFixtures();
			c.index = i;
			c.slot = values[3];
			c.face = 0;
			c.settle = 5;
			return;
		}
	}
	Warning( "[pcc-bake] No env_cubemap at requested coordinates.\n" );
}

bool DeferredProbe_Pending()
{
	return s_DeferredCapture.index >= 0;
}

bool DeferredProbe_BeginFace( CViewSetup &view, bool hdr )
{
	DeferredCubeCapture &c = s_DeferredCapture;
	if ( c.index < 0 )
		return false;
	static ConVarRef local( "r_deferred_ibl_local_cubemap" );
	static ConVarRef aa( "r_deferred_aa" );
	static ConVarRef actors( "r_drawothermodels", true );
	CMatRenderContextPtr ctx( materials );
	c.side = Min( 4, Min( view.width, view.height ) / kPCCCubeRes ) * kPCCCubeRes;
	if ( !hdr || c.side < kPCCCubeRes || ctx->GetCallQueue() || c.index >= s_PCCProbes.Count() ||
		local.GetBool() || aa.GetInt() >= 3 || !actors.IsValid() || actors.GetInt() != 0 || s_PCCBake.bActive )
	{
		Warning( "[pcc-bake] Use FP16 Deferred, mat_queue_mode 0, r_drawothermodels 0, no local IBL and no temporal AA.\n" );
		c.Cancel();
		return false;
	}

	// The centre square spans exactly 90 degrees. The guard band keeps
	// screen-space filters and culling off the six final face borders.
	c.x = ( view.width - c.side ) / 2;
	c.y = ( view.height - c.side ) / 2;
	view.origin = s_PCCProbes[c.index].info.vecOrigin;
	view.angles = s_ProbeAngles[c.face];
	view.fov = RAD2DEG( 2.0f * atanf( (float)view.width / c.side ) );
	view.m_flAspectRatio = (float)view.width / view.height;
	view.m_bOrtho = false;
	view.m_bOffCenter = false;
	view.zNear = 2.0f;
	return true;
}

void DeferredProbe_ReadFace( ITexture *pScene )
{
	DeferredCubeCapture &c = s_DeferredCapture;
	if ( c.index < 0 )
		return;
	if ( c.settle > 0 )
	{
		--c.settle;
		return;
	}
	CMatRenderContextPtr ctx( materials );
	if ( !pScene || ctx->GetCallQueue() || pScene->GetImageFormat() != IMAGE_FORMAT_RGBA16161616F ||
		c.x + c.side > pScene->GetActualWidth() || c.y + c.side > pScene->GetActualHeight() )
	{
		Warning( "[pcc-bake] Missing linear HDR target or graphics context.\n" );
		c.Cancel();
		return;
	}

	CEnvTimecycle *clock = GetTimecycle();
	const float hours = clock ? fabsf( clock->GetTimeOfDayHours() - s_PCCSlotHours[c.slot] ) : 12.0f;
	if ( Min( hours, fabsf( 24.0f - hours ) ) > 0.10f )
	{
		Warning( "[pcc-bake] Wrong time for slot %d.\n", c.slot );
		c.Cancel();
		return;
	}

	c.pixels.SetCount( c.side * c.side * 4 );
	ctx->PushRenderTargetAndViewport( pScene );
	ctx->ReadPixels( c.x, c.y, c.side, c.side, (unsigned char *)c.pixels.Base(), IMAGE_FORMAT_RGBA16161616F );
	ctx->PopRenderTargetAndViewport();
	ctx.SafeRelease();

	const int taps = c.side / kPCCCubeRes;
	const float weight = 1.0f / ( taps * taps );
	CUtlVector< Vector > &face = c.faces[c.face];
	face.SetCount( kPCCCubeRes * kPCCCubeRes );
	for ( int y = 0; y < kPCCCubeRes; ++y )
		for ( int x = 0; x < kPCCCubeRes; ++x )
		{
			Vector sum( 0, 0, 0 );
			for ( int j = 0; j < taps; ++j )
			{
				const uint16 *src = c.pixels.Base() + 4 * ( ( y * taps + j ) * c.side + x * taps );
				for ( int i = 0; i < taps; ++i, src += 4 )
					for ( int k = 0; k < 3; ++k )
						sum[k] += SanitizeCubemapLinear( HalfToFloat( src[k] ) );
			}
			face[y * kPCCCubeRes + x] = sum * weight;
		}

	if ( ++c.face < 6 )
	{
		c.settle = 2;
		return;
	}
	const Vector *samples[6];
	for ( int f = 0; f < 6; ++f )
		samples[f] = c.faces[f].Base();
	const PCCProbeRuntime_t &probe = s_PCCProbes[c.index];
	bool ok = PrefilterAndWriteCubemapVTF( probe, c.slot, NULL, 1.0f, samples );
	int seen = 0;
	FOR_EACH_VEC( s_ProbeFixtures, i )
		seen += s_ProbeFixtures[i].seen ? 1 : 0;
	Msg( "[pcc-bake] submitted %d fixed props\n", seen );
	Msg( "[pcc-bake] %s %d %d %d slot %d samples %d\n", ok ? "saved" : "failed",
		probe.info.ix, probe.info.iy, probe.info.iz, c.slot, taps * taps );
	c.Cancel();
}

// ---------------------------------------------------------------------------
// Stepped Cubemap Capture Hook (called from viewrender.cpp)
// ---------------------------------------------------------------------------
bool ForwardPlus_IsCapturingCubemaps()
{
	return s_bIsCapturingCubemapNow;
}

bool ForwardPlus_IsCubemapCapturePending()
{
	return s_PCCBake.bActive;
}

void ForwardPlus_RenderCubemapCaptureStep( const CViewSetup &mainView )
{
	if ( !s_PCCBake.bActive || !s_bGIRTsReady || !s_rtCubeFace.IsValid() || !materials || !render )
		return;

	if ( s_PCCBake.iProbeIdx >= s_PCCProbes.Count() )
	{
		const double flElapsed = Plat_FloatTime() - s_PCCBake.flStartTime;
		Msg( "[HL2RPM Forward+ PCC] Finished baking %d ToD cubemaps in %.2fs.\n",
			s_PCCBake.nDoneSteps, flElapsed );
		s_PCCBake.bActive = false;
		return;
	}

	PCCProbeRuntime_t &pr = s_PCCProbes[ s_PCCBake.iProbeIdx ];
	const int iSlot = s_PCCBake.iSlotIdx;
	const float flSlotHour = s_PCCSlotHours[iSlot];
	const float flSlotOvercast = s_PCCSlotOvercast[iSlot];

	// 1. Temporarily switch active GI atlas to this cubemap ToD slot
	s_bForcedToDOverride = true;
	if ( s_GIVolume.bLoaded )
	{
		ExecuteGIBlendPass( flSlotHour, flSlotOvercast );
	}

	// Compute target ToD slot's directional & sky lighting for shader constants
	Vector vecLightDir, vecSunCol, vecSkyZen, vecSkyHor, vecGround;
	ForwardPlusSky_GetLightingForToD( flSlotHour, flSlotOvercast, vecLightDir, vecSunCol, vecSkyZen, vecSkyHor, vecGround );

	// Suppress envmap reflections during capture so zero recursive feedback!
	s_bIsCapturingCubemapNow = true;

	if ( !s_pCubeRenderablesList )
		s_pCubeRenderablesList = new CClientRenderablesList;

	CUtlVector< unsigned char > faceBufs[6];
	const unsigned char *pFacePtrs[6];

	IDeferredExtension *pExt = GetDeferredExt();
	CMatRenderContextPtr pRenderContext( materials );

	// Wave 3 HDR Calibration: capture into RGBA8888 RT at a known fixed linear exposure so
	// auto-exposure never crushes daytime cubemaps to black (0.012..0.016), then invert by
	// flInvCaptureTone when packing into RGBA16161616F to match Valve env_cubemap radiance 1:1!
	const bool bHDRCapture = ( g_pMaterialSystemHardwareConfig != NULL )
		&& ( g_pMaterialSystemHardwareConfig->GetHDRType() != HDR_TYPE_NONE );
	const float flCaptureTone = bHDRCapture
		? ( ( iSlot == 0 ) ? 1.0f : ( ( iSlot == 2 ) ? 0.25f : 0.50f ) )
		: 1.0f;
	const float flInvCaptureTone = 1.0f / Max( flCaptureTone, 0.05f );
	const Vector vecSavedTone = pRenderContext->GetToneMappingScaleLinear();
	pRenderContext->SetToneMappingScaleLinear( Vector( flCaptureTone, flCaptureTone, flCaptureTone ) );

	for ( int f = 0; f < 6; ++f )
	{
		faceBufs[f].SetCount( kPCCCubeRes * kPCCCubeRes * 4 );
		pFacePtrs[f] = faceBufs[f].Base();

		CViewSetup faceView = mainView;
		faceView.x = 0;
		faceView.y = 0;
		faceView.width = kPCCCubeRes;
		faceView.height = kPCCCubeRes;
		faceView.fov = 90.0f;
		faceView.fovViewmodel = 90.0f;
		faceView.m_flAspectRatio = 1.0f;
		faceView.m_bOrtho = false;
		faceView.m_bOffCenter = false;
		faceView.zNear = 4.0f;
		faceView.zFar = 16384.0f;
		faceView.origin = pr.info.vecOrigin;
		faceView.angles = s_ProbeAngles[f];

		// Commit per-face Forward+ constants so HL2RPM_FPLUS_SKY + FPLUS_BRUSH/MODEL match this face & ToD!
		if ( pExt )
		{
			Vector fwd, right, up;
			AngleVectors( faceView.angles, &fwd, &right, &up );

			forwardPlusData_t fpData;
			fpData.bActive = true;
			fpData.iShadingMode = 0; // Neutral Vanilla capture so baked reflections never double-stylize
			fpData.bUsePBRDelit = false;
			fpData.bGIEnabled = s_GIVolume.bLoaded && r_forwardplus_gi.GetBool();
			fpData.bCSMValid = false; // clean sun+GI bounce capture without view-dependent CSM frustum cutoff
			fpData.bRainMapValid = false;
			fpData.bCapturingCubemap = true;
			fpData.iActiveCascadeCount = 0;

			fpData.vecSunDir.Init( vecLightDir.x, vecLightDir.y, vecLightDir.z, ( flSlotHour < 5.0f || flSlotHour > 20.5f ) ? 1.0f : 0.0f );
			fpData.vecSunColor.Init( vecSunCol.x, vecSunCol.y, vecSunCol.z, ( GILuminance( vecSunCol ) > 0.01f ) ? 1.0f : 0.0f );
			fpData.vecOrigSunDir.Init( 0.0f, 0.0f, 1.0f, 0.0f );
			fpData.vecOrigSunColorHDR.Init( 0.0f, 0.0f, 0.0f, 0.0f );
			fpData.vecOrigSunParams.Init( 0.0f, 0.0f, 0.0f, 0.0f );
			fpData.vecSkyAmbRatio.Init( 1.0f, 1.0f, 1.0f, 1.0f );
			fpData.pOrigSunDepthTex = NULL;
			fpData.vecSkyAmbientHigh.Init( vecSkyZen.x, vecSkyZen.y, vecSkyZen.z, 1.0f );
			fpData.vecSkyAmbientLow.Init( vecGround.x, vecGround.y, vecGround.z, 1.0f );
			fpData.vecFogColor.Init( vecSkyHor.x, vecSkyHor.y, vecSkyHor.z, 0.0f );
			fpData.vecFogParams.Init( 0.0f, 0.0f, 0.0f, 0.0f );

			if ( fpData.bGIEnabled )
			{
				fpData.vecGIOrigin.Init( s_GIGridInfo.vecGridOrigin.x, s_GIGridInfo.vecGridOrigin.y, s_GIGridInfo.vecGridOrigin.z, 1.0f );
				fpData.vecGIInvExtent.Init( s_GIGridInfo.vecGridInvExtent.x, s_GIGridInfo.vecGridInvExtent.y, s_GIGridInfo.vecGridInvExtent.z, 1.0f );
				fpData.vecGIDims.Init( (float)s_GIGridInfo.nDims[0], (float)s_GIGridInfo.nDims[1], (float)s_GIGridInfo.nDims[2], (float)s_GIGridInfo.nSlicesPerRow );
				fpData.vecGIAtlasInfo.Init( 1.0f / (float)kGIAtlasMaxW, 1.0f / (float)kGIAtlasMaxH, (float)kGIAtlasMaxW, (float)kGIAtlasMaxH );
			}

			fpData.vecPCCParams.Init( 0.0f, 5.0f, 0.0f, 0.0f ); // reflections disabled during capture!
			fpData.vecEyePos.Init( faceView.origin.x, faceView.origin.y, faceView.origin.z, gpGlobals->curtime );
			fpData.vecCamForward.Init( fwd.x, fwd.y, fwd.z, 4000.0f );
			fpData.vecCamRightTan.Init( right.x, right.y, right.z, faceView.zNear );
			fpData.vecCamUpTan.Init( up.x, up.y, up.z, faceView.zFar );
			fpData.vecViewRect.Init( 0.0f, 0.0f, 1.0f, 1.0f );
			fpData.vecTonemapParams.Init( flCaptureTone, 0.0f, 1.0f / (float)kPCCCubeRes, 1.0f / (float)kPCCCubeRes );

			QUEUE_FIRE( CommitForwardPlusData, fpData );
			ITexture *pGI = fpData.bGIEnabled ? (ITexture *)s_rtGIActive : NULL;
			QUEUE_FIRE( CommitForwardPlusTextures, (ITexture *)NULL, (ITexture *)NULL, pGI, (ITexture *)NULL );
		}

		Frustum frustum;
		pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
		render->Push3DView( faceView, VIEW_CLEAR_COLOR | VIEW_CLEAR_DEPTH, s_rtCubeFace, frustum );

		// Draw target ToD sky first (depth write off)
		ForwardPlusSky_DrawForToD( faceView, flSlotHour, flSlotOvercast );

		// Build & draw static world brushes + displacements + static props
		IWorldRenderList *pWorldList = render->CreateWorldList();
		if ( pWorldList )
		{
			WorldListInfo_t listInfo;
			render->BuildWorldLists( pWorldList, &listInfo, -1, NULL, false, NULL );
			render->DrawWorldLists(
				pWorldList,
				DRAWWORLDLISTS_DRAW_STRICTLYABOVEWATER | DRAWWORLDLISTS_DRAW_STRICTLYUNDERWATER |
				DRAWWORLDLISTS_DRAW_INTERSECTSWATER | DRAWWORLDLISTS_DRAW_WATERSURFACE,
				0.0f );

			// Draw static props in visible leaves so buildings/trees/props appear in ToD reflections
			if ( ClientLeafSystem() && staticpropmgr && s_pCubeRenderablesList )
			{
				SetupRenderInfo_t info;
				info.m_pWorldListInfo = &listInfo;
				info.m_pRenderList = s_pCubeRenderablesList;
				info.m_vecRenderOrigin = faceView.origin;
				AngleVectors( faceView.angles, &info.m_vecRenderForward );
				info.m_nRenderFrame = gpGlobals->framecount;
				info.m_nDetailBuildFrame = 0;
				info.m_flRenderDistSq = 4096.0f * 4096.0f;
				info.m_bDrawDetailObjects = false;
				info.m_bDrawTranslucentObjects = false;
				ClientLeafSystem()->BuildRenderablesList( info );

				static IClientRenderable *s_pPropBatch[256];
				for ( int bucket = 0; bucket < RENDER_GROUP_CFG_NUM_OPAQUE_ENT_BUCKETS; ++bucket )
				{
					const int iGroup = RENDER_GROUP_OPAQUE_STATIC_HUGE + 2 * bucket;
					const int nCnt = s_pCubeRenderablesList->m_RenderGroupCounts[iGroup];
					CClientRenderablesList::CEntry *pEnts = s_pCubeRenderablesList->m_RenderGroups[iGroup];
					int nBatch = 0;
					for ( int k = 0; k < nCnt; ++k )
					{
						if ( !pEnts[k].m_pRenderable )
							continue;
						s_pPropBatch[nBatch++] = pEnts[k].m_pRenderable;
						if ( nBatch == 256 )
						{
							staticpropmgr->DrawStaticProps( s_pPropBatch, nBatch, false, false );
							nBatch = 0;
						}
					}
					if ( nBatch > 0 )
						staticpropmgr->DrawStaticProps( s_pPropBatch, nBatch, false, false );
				}
			}

			pWorldList->Release();
		}

		// Read back captured 128x128 face pixels before popping view
		pRenderContext->Flush();
		pRenderContext->ReadPixels( 0, 0, kPCCCubeRes, kPCCCubeRes, faceBufs[f].Base(), IMAGE_FORMAT_RGBA8888 );

		render->PopView( frustum );
	}

	// Restore live auto-exposure tonemap scale immediately after cubemap readback
	pRenderContext->SetToneMappingScaleLinear( vecSavedTone );
	s_bIsCapturingCubemapNow = false;

	// 2. Karis GGX roughness prefilter (mips 0..5) and serialize VTF to disk
	if ( PrefilterAndWriteCubemapVTF( pr, iSlot, pFacePtrs, flInvCaptureTone ) )
	{
		// Invalidate cached texture slot so live runtime immediately loads the freshly baked VTF
		if ( pr.pToDTex[iSlot] )
		{
			pr.pToDTex[iSlot]->Download();
		}
		else
		{
			pr.bSlotTriedLoad[iSlot] = false;
		}
	}

	// Advance stepped bake cursor
	++s_PCCBake.nDoneSteps;
	++s_PCCBake.iSlotIdx;
	if ( s_PCCBake.iSlotIdx >= FPLUS_PCC_TOD_SLOTS )
	{
		RefreshProbeToDAvailability( pr );
		s_PCCBake.iSlotIdx = 0;
		++s_PCCBake.iProbeIdx;
	}

	// Restore live GI blend on next update
	s_bForcedToDOverride = false;
	s_bGIBlendDirty = true;

	if ( s_PCCBake.iProbeIdx >= s_PCCProbes.Count() )
	{
		const double flElapsed = Plat_FloatTime() - s_PCCBake.flStartTime;
		Msg( "[HL2RPM Forward+ PCC] Baked all %d probes x %d ToD slots (%d cubemaps) in %.2fs!\n",
			s_PCCProbes.Count(), FPLUS_PCC_TOD_SLOTS, s_PCCBake.nDoneSteps, flElapsed );
		s_PCCBake.bActive = false;
	}
}

// ---------------------------------------------------------------------------
// Public Lifecycle, Per-Frame Update & Programmatic Bake API
// ---------------------------------------------------------------------------
// Export only the diffuse (L0) term needed to supplement VRAD. Keep all
// hours on the GPU so clouds and clock changes require no texture uploads.
// The original coefficient arrays are released once the atlas is packed.
static void ApplyDeferredAmbientField()
{
	if ( !s_GIVolume.bLoaded )
		return;
	const int n = s_GIVolume.nTotalProbes;
	CUtlVector<color32> layers;
	layers.SetCount( n * ( FPLUS_GI_TOD_SLOTS + 1 ) );
	V_memset( layers.Base(), 0, layers.Count() * sizeof( color32 ) );
	auto Pack = []( float value ) -> unsigned char
	{
		return (unsigned char)( 255.0f * sqrtf( clamp( value, 0.0f, 1.0f ) ) + 0.5f );
	};
	auto Energy = []( const ProbeSH_t &p )
	{
		return Max( 0.0f, p.shR.x * 0.2126f + p.shG.x * 0.7152f + p.shB.x * 0.0722f );
	};
	const bool legacy = !s_GIVolume.windowLayers && DeferredGetBakeField().daylight
		&& s_GIVolume.nDims[0] > 1 && s_GIVolume.nDims[1] > 1 && s_GIVolume.nDims[2] > 1;
	float slotScale[FPLUS_GI_TOD_SLOTS] = {};
	if ( legacy )
		WindowScales( slotScale, NULL );
	int corrected = 0;
	const int nx = s_GIVolume.nDims[0], ny = s_GIVolume.nDims[1];
	const Vector span = s_GIVolume.vecMax - s_GIVolume.vecOrigin;
	for ( int i = 0; i < n; ++i )
	{
		const float sky = s_GIVolume.vecMeta[i].w;
		if ( !( sky >= 0.0f && sky <= 1.0f ) )
			continue;
		float daylight = 0.0f;
		const ProbeSH_t &fixed = s_GIVolume.staticLamps[i];
		if ( legacy && Energy( fixed ) > 0.0f )
		{
			const Vector pos = s_GIVolume.vecOrigin + Vector(
				span.x * ( i % nx ) / ( nx - 1 ),
				span.y * ( ( i / nx ) % ny ) / ( ny - 1 ),
				span.z * ( i / ( nx * ny ) ) / ( s_GIVolume.nDims[2] - 1 ) );
			daylight = DeferredWindowProbeFraction( pos );
			if ( daylight > 0.0f )
				++corrected;
		}
		for ( int slot = 0; slot <= FPLUS_GI_TOD_SLOTS; ++slot )
		{
			const int idx = slot * n + i;
			const bool lamp = slot == FPLUS_GI_TOD_SLOTS;
			const ProbeSH_t &p = lamp ? s_GIVolume.staticLamps[i] : s_GIVolume.todSlots[idx];
			color32 &dst = layers[idx];
			// Move the window share, preserving noon energy. No texture
			// updates or extra shader samples when weather or time changes.
			const float transfer = lamp ? -daylight : daylight * slotScale[slot];
			dst.r = Pack( p.shR.x + transfer * fixed.shR.x );
			dst.g = Pack( p.shG.x + transfer * fixed.shG.x );
			dst.b = Pack( p.shB.x + transfer * fixed.shB.x );
			dst.a = 255;
			if ( lamp )
			{
				// Approximate how much of a daytime lightmap survives
				// sunset using the separate lamp and noon solutions.
				const float source = Energy( p );
				const float local = source * ( 1.0f - daylight );
				const float noon = Energy( s_GIVolume.todSlots[3 * n + i] ) + daylight * source;
				dst.a = (unsigned char)( 255.0f * local / ( local + noon + 0.0001f ) + 0.5f );
			}
		}
	}
	if ( corrected )
		Msg( "[deferred] GI separated daylight in %d legacy probes, midnight %.4f, overcast %.4f\n",
			corrected, slotScale[0], slotScale[7] );
	DeferredBuildAmbientField( s_GIVolume.vecOrigin, s_GIVolume.vecMax, s_GIVolume.nDims, layers.Base() );
	s_GIVolume.Clear();
	SyncGIGridInfoStruct();
}

void ForwardPlusGI_LevelInit()
{
	s_GIBake.Reset();
	s_PCCBake.bActive = false;
	s_GIVolume.Clear();
	SyncGIGridInfoStruct();

	ExtractCurrentMapName( s_szCurrentMapName, sizeof( s_szCurrentMapName ) );
	ForwardPlus_SyncPCCProbesFromMap();

	if ( !ForwardPlus_IsEnabled() )
	{
		if ( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() &&
			LoadFPGIFromDisk( s_szCurrentMapName ) )
			ApplyDeferredAmbientField();
		return;
	}

	if ( !LoadFPGIFromDisk( s_szCurrentMapName ) )
	{
		if ( r_forwardplus_gi_autobake.GetBool() && !ForwardPlusSky_IsStaticInterior() )
		{
			BeginGIBakeInternal( false );
		}
	}
}

void ForwardPlusGI_LevelShutdown()
{
	s_GIBake.Reset();
	s_PCCBake.bActive = false;
	s_GIVolume.Clear();
	SyncGIGridInfoStruct();
	ReleasePCCProbes();
	s_szCurrentMapName[0] = '\0';
}

void ForwardPlusGI_Update(
	float flHour,
	float flOvercast,
	const Vector &vecSunDir,
	const Vector &vecSunColor,
	const Vector &vecSkyZenith,
	const Vector &vecSkyHorizon,
	bool bInteriorMap )
{
	NOTE_UNUSED( vecSunDir );
	NOTE_UNUSED( vecSunColor );
	NOTE_UNUSED( vecSkyZenith );
	NOTE_UNUSED( vecSkyHorizon );
	NOTE_UNUSED( bInteriorMap );

	if ( !ForwardPlus_IsEnabled() )
		return;

	// Step active non-blocking GI bake within per-frame ms budget
	if ( s_GIBake.ePhase != GIBAKE_IDLE )
	{
		StepGIBake( (double)r_forwardplus_gi_budget_ms.GetFloat() );
	}

	if ( !s_GIVolume.bLoaded || !r_forwardplus_gi.GetBool() || !s_bGIRTsReady || s_bForcedToDOverride )
		return;

	// Re-blend active GI atlas only when ToD or overcast changes meaningfully (or after RT reset)
	float flHourDiff = fabsf( flHour - s_flLastBlendHour );
	if ( flHourDiff > 12.0f )
		flHourDiff = 24.0f - flHourDiff;
	const float flOvDiff = fabsf( flOvercast - s_flLastBlendOvercast );

	if ( s_bGIBlendDirty || flHourDiff > 0.01f || flOvDiff > 0.01f )
	{
		ExecuteGIBlendPass( flHour, flOvercast );
	}
}

ITexture *ForwardPlusGI_GetActiveAtlas()
{
	if ( !ForwardPlusGI_IsBakedAndActive() || !s_rtGIActive.IsValid() )
		return NULL;
	return s_rtGIActive;
}

const ForwardPlus_GIGridInfo_t &ForwardPlusGI_GetGridInfo()
{
	return s_GIGridInfo;
}

bool ForwardPlusGI_IsBakedAndActive()
{
	return ForwardPlus_IsEnabled() && r_forwardplus_gi.GetBool() && s_GIVolume.bLoaded && s_bGIRTsReady;
}

void ForwardPlus_StartBakeGI()
{
	BeginGIBakeInternal( false );
}

void ForwardPlus_StartBakePCC()
{
	if ( !engine->IsInGame() )
	{
		Warning( "[HL2RPM Forward+ PCC] Cannot bake cubemaps when not in a map.\n" );
		return;
	}
	if ( s_PCCProbes.Count() == 0 )
		ForwardPlus_SyncPCCProbesFromMap();

	if ( s_PCCProbes.Count() == 0 )
	{
		Warning( "[HL2RPM Forward+ PCC] Map has 0 env_cubemap probes; skipping PCC bake.\n" );
		return;
	}

	s_PCCBake.bActive = true;
	s_PCCBake.bPartOfBakeAll = false;
	s_PCCBake.iProbeIdx = 0;
	s_PCCBake.iSlotIdx = 0;
	s_PCCBake.nTotalSteps = s_PCCProbes.Count() * FPLUS_PCC_TOD_SLOTS;
	s_PCCBake.nDoneSteps = 0;
	s_PCCBake.flStartTime = Plat_FloatTime();

	Msg( "[HL2RPM Forward+ PCC] Starting Per-ToD PCC bake: %d probes x %d ToD slots (%d cubemaps)...\n",
		s_PCCProbes.Count(), FPLUS_PCC_TOD_SLOTS, s_PCCBake.nTotalSteps );
}

void ForwardPlus_StartBakeAll()
{
	BeginGIBakeInternal( true );
}

void ForwardPlus_CancelBake()
{
	if ( s_GIBake.ePhase != GIBAKE_IDLE )
	{
		s_GIBake.Reset();
		Msg( "[HL2RPM Forward+ GI] GI bake cancelled.\n" );
	}
	if ( s_PCCBake.bActive )
	{
		s_PCCBake.bActive = false;
		Msg( "[HL2RPM Forward+ PCC] PCC cubemap bake cancelled.\n" );
	}
}

bool ForwardPlus_IsBaking()
{
	return ( s_GIBake.ePhase != GIBAKE_IDLE ) || s_PCCBake.bActive;
}

bool ForwardPlus_GetBakeProgress( float *pflFraction, char *pszStatusOut, int nStatusBufSize )
{
	if ( s_GIBake.ePhase != GIBAKE_IDLE )
	{
		const float flTotal = (float)Max( s_GIBake.nTotalProbes, 1 );
		float flFrac = 0.0f;
		const char *pszStage = "GI";

		switch ( s_GIBake.ePhase )
		{
		case GIBAKE_PLACE_PROBES:
			flFrac = 0.05f * ( (float)s_GIBake.iCursor / flTotal );
			pszStage = "Placing GI probes";
			break;
		case GIBAKE_NEIGHBOR_LOS:
			flFrac = 0.05f + 0.10f * ( (float)s_GIBake.iCursor / flTotal );
			pszStage = "Tracing wall visibility";
			break;
		case GIBAKE_RAYTRACE_AND_BOUNCE1:
			flFrac = 0.15f + 0.55f * ( (float)s_GIBake.iCursor / flTotal );
			pszStage = "Baking GI 1st bounce";
			break;
		case GIBAKE_STATIC_LAMPS:
			flFrac = 0.70f + 0.15f * ( (float)s_GIBake.iCursor / flTotal );
			pszStage = "Baking BSP map lamps";
			break;
		case GIBAKE_DIFFUSE_BOUNCE2:
			flFrac = 0.85f + 0.12f * ( (float)s_GIBake.iDiffusionPass / (float)( ( FPLUS_GI_TOD_SLOTS + 1 ) * 2 ) );
			pszStage = "Diffusing 2nd bounce";
			break;
		case GIBAKE_SAVE_AND_UPLOAD:
			flFrac = 0.98f;
			pszStage = "Saving .fpgi cache";
			break;
		default:
			break;
		}

		// When chaining GI + PCC, GI represents the first 60% of total progress
		const float flOutFrac = s_GIBake.bChainPCCAfterGI ? ( flFrac * 0.60f ) : flFrac;
		if ( pflFraction )
			*pflFraction = clamp( flOutFrac, 0.0f, 1.0f );
		if ( pszStatusOut && nStatusBufSize > 0 )
			Q_snprintf( pszStatusOut, nStatusBufSize, "%s (%.0f%%)...", pszStage, flOutFrac * 100.0f );
		return true;
	}

	if ( s_PCCBake.bActive )
	{
		const float flPCCFrac = (float)s_PCCBake.nDoneSteps / (float)Max( s_PCCBake.nTotalSteps, 1 );
		const float flOutFrac = s_PCCBake.bPartOfBakeAll ? ( 0.60f + flPCCFrac * 0.40f ) : flPCCFrac;
		if ( pflFraction )
			*pflFraction = clamp( flOutFrac, 0.0f, 1.0f );
		if ( pszStatusOut && nStatusBufSize > 0 )
		{
			const int iSlot = clamp( s_PCCBake.iSlotIdx, 0, FPLUS_PCC_TOD_SLOTS - 1 );
			Q_snprintf( pszStatusOut, nStatusBufSize, "Baking PCC %d/%d [%s] (%.0f%%)...",
				s_PCCBake.iProbeIdx + 1, s_PCCProbes.Count(), s_PCCSlotLabels[iSlot], flOutFrac * 100.0f );
		}
		return true;
	}

	// Idle status summary
	if ( pflFraction )
		*pflFraction = s_GIVolume.bLoaded ? 1.0f : 0.0f;
	if ( pszStatusOut && nStatusBufSize > 0 )
	{
		int nPCCBaked = 0;
		for ( int i = 0; i < s_PCCProbes.Count(); ++i )
			if ( s_PCCProbes[i].info.bHasToDCubemaps ) ++nPCCBaked;

		if ( s_GIVolume.bLoaded && nPCCBaked > 0 )
			Q_snprintf( pszStatusOut, nStatusBufSize, "GI (%d probes) + PCC (%d/%d) ready", s_GIVolume.nValidProbes, nPCCBaked, s_PCCProbes.Count() );
		else if ( s_GIVolume.bLoaded )
			Q_snprintf( pszStatusOut, nStatusBufSize, "GI ready (%d probes); PCC unbaked", s_GIVolume.nValidProbes );
		else
			Q_strncpy( pszStatusOut, "Not baked (hemisphere fallback)", nStatusBufSize );
	}
	return false;
}

// ---------------------------------------------------------------------------
// Console commands
// ---------------------------------------------------------------------------
// The same file works for both renderers. In Deferred, the lightmap
// stays visible while the baker builds and validates its replacement.
CON_COMMAND_F( r_deferred_bake_gi, "Bake diffuse GI for this BSP: [sync|status|cancel]. Default: update over several frames.", FCVAR_CHEAT )
{
	if ( !engine || !engine->IsInGame() || !GetDeferredManager() || !GetDeferredManager()->IsDeferredRenderingEnabled() )
	{
		Warning( "[GI] Load a map in Deferred first.\n" );
		return;
	}
	if ( args.ArgC() >= 2 && !Q_stricmp( args[1], "status" ) )
	{
		char status[128] = "idle";
		float fraction = DeferredGetBakeField().irradiance ? 1.0f : 0.0f;
		if ( s_GIBake.ePhase != GIBAKE_IDLE )
			ForwardPlus_GetBakeProgress( &fraction, status, sizeof( status ) );
		const deferredBakeField_t &field = DeferredGetBakeField();
		Msg( "[GI] %s %s %.1f%%, VRAD: %d, time GI: %d (%dx%dx%d), strength %.2f\n",
			s_szCurrentMapName, status, fraction * 100, DeferredMapUsesLightmaps() ? 1 : 0, field.irradiance ? 1 : 0,
			field.irradiance ? (int)field.gridMax.x + 1 : 0, field.irradiance ? (int)field.gridMax.y + 1 : 0,
			field.irradiance ? (int)field.gridMax.z + 1 : 0, field.gridMax.w );
		return;
	}
	if ( args.ArgC() >= 2 && !Q_stricmp( args[1], "cancel" ) )
	{
		ForwardPlus_CancelBake();
		return;
	}
	if ( args.ArgC() > 2 || ( args.ArgC() == 2 && Q_stricmp( args[1], "sync" ) ) || ForwardPlus_IsBaking() )
	{
		Warning( "[GI] r_deferred_bake_gi [sync|status|cancel]. Cancel an active bake before starting a new one.\n" );
		return;
	}
	BeginGIBakeInternal( false );
	if ( args.ArgC() == 2 )
	{
		while ( s_GIBake.ePhase != GIBAKE_IDLE )
			StepGIBake( 5000.0 );
	}
}

CON_COMMAND( fplus_bake_gi, "Forward+: bake Per-ToD 3D SH Irradiance Volume (.fpgi) for current map (optional 'sync' arg)" )
{
	ForwardPlus_StartBakeGI();
	if ( args.ArgC() >= 2 && !Q_stricmp( args[1], "sync" ) )
	{
		while ( s_GIBake.ePhase != GIBAKE_IDLE )
			StepGIBake( 5000.0 );
	}
}

CON_COMMAND( fplus_bake_pcc, "Forward+: bake Per-ToD Parallax-Corrected Cubemaps (.vtf) for current map" )
{
	ForwardPlus_StartBakePCC();
}

CON_COMMAND( fplus_bake_all, "Forward+: bake both Per-ToD .fpgi GI volume and Per-ToD PCC cubemaps for current map" )
{
	ForwardPlus_StartBakeAll();
}

CON_COMMAND( fplus_bake_cancel, "Forward+: cancel any running GI or PCC cubemap bake" )
{
	ForwardPlus_CancelBake();
}

CON_COMMAND( fplus_gi_info, "Forward+: print .fpgi irradiance volume and Per-ToD PCC cubemap status" )
{
	char szStatus[128];
	float flFrac = 0.0f;
	const bool bBaking = ForwardPlus_GetBakeProgress( &flFrac, szStatus, sizeof( szStatus ) );

	Msg( "[HL2RPM Forward+ GI] map='%s' loaded=%d active=%d baking=%d status='%s'\n",
		s_szCurrentMapName,
		s_GIVolume.bLoaded ? 1 : 0,
		ForwardPlusGI_IsBakedAndActive() ? 1 : 0,
		bBaking ? 1 : 0,
		szStatus );
	if ( s_GIVolume.bLoaded )
	{
		Msg( "  Grid: %dx%dx%d (%d/%d valid probes) Origin=(%.0f,%.0f,%.0f) Max=(%.0f,%.0f,%.0f) Atlas=%dx%d\n",
			s_GIVolume.nDims[0], s_GIVolume.nDims[1], s_GIVolume.nDims[2],
			s_GIVolume.nValidProbes, s_GIVolume.nTotalProbes,
			s_GIVolume.vecOrigin.x, s_GIVolume.vecOrigin.y, s_GIVolume.vecOrigin.z,
			s_GIVolume.vecMax.x, s_GIVolume.vecMax.y, s_GIVolume.vecMax.z,
			kGIAtlasMaxW, kGIAtlasMaxH );
	}
}

// ---------------------------------------------------------------------------
// Auto-lifecycle GameSystem
// ---------------------------------------------------------------------------
class CForwardPlusGIGameSystem : public CAutoGameSystemPerFrame
{
public:
	CForwardPlusGIGameSystem() : CAutoGameSystemPerFrame( "CForwardPlusGIGameSystem" ) {}
	virtual void Update( float frametime )
	{
		if ( s_GIBake.ePhase != GIBAKE_IDLE && !ForwardPlus_IsEnabled() && GetDeferredManager() &&
			GetDeferredManager()->IsDeferredRenderingEnabled() )
			StepGIBake( Min( 3.0, (double)r_forwardplus_gi_budget_ms.GetFloat() ) );
	}
	virtual void Shutdown()
	{
		ForwardPlusGI_LevelShutdown();
		if ( s_pCubeRenderablesList )
		{
			delete s_pCubeRenderablesList;
			s_pCubeRenderablesList = NULL;
		}
	}
	virtual void LevelInitPostEntity() { ForwardPlusGI_LevelInit(); }
	virtual void LevelShutdownPreEntity() { ForwardPlusGI_LevelShutdown(); }
};
static CForwardPlusGIGameSystem g_ForwardPlusGIGameSystem;
