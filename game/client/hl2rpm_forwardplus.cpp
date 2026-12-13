//========= HL2RPM ============================================================//
//
// Purpose: Forward+ renderer — manages the Forward / Forward+ mode ConVar,
//          automatic & Hammer-authored Parallax-Corrected Cubemaps (PCC),
//          and render pipeline extension points.
//
// How automatic Parallax-Corrected Cubemaps work on stock & custom BSPs:
//   1. When a map loads, we scan all loaded materials that support the
//      Mapbase/SDK parallax shader parameters ($envmapparallax,
//      $envmapparallaxobb1..3, $envmaporigin) — SDK_LightmappedGeneric,
//      SDK_WorldVertexTransition, SDK_ShatteredGlass, sdk_windowimposter.
//   2. Any material whose VMT already has Hammer-authored $envmapparallax 1
//      keeps its exact authored OBB matrix.
//   3. For standard stock-map cubemap materials ($envmap "maps/<map>/cX_Y_Z"),
//      we parse the cubemap capture origin (X, Y, Z) and automatically measure
//      the enclosing room AABB using a 3x3 grid of MASK_SOLID_BRUSHONLY traces
//      per cardinal direction (+/-X, +/-Y, +/-Z), taking the upper-median hit
//      distance so thin pillars or narrow doorways don't distort the room box.
//   4. The room AABB [boxMin, boxMax] is encoded into the inverse local-space
//      matrix mapping boxMin -> (0,0,0) and boxMax -> (1,1,1):
//        obb1 = [ 1/Sx,  0,     0,    -boxMin.x / Sx ]
//        obb2 = [ 0,     1/Sy,  0,    -boxMin.y / Sy ]
//        obb3 = [ 0,     0,     1/Sz, -boxMin.z / Sz ]
//      matching SDK_lightmappedgeneric_ps20b/ps30 (Sebastien Lagarde's PCC).
//   5. Toggling r_forwardplus or r_forwardplus_pcc refreshes the tracked
//      materials via RefreshPreservingMaterialVars() on the next PreRender
//      for instant live switching between Forward and Forward+.
//
//=============================================================================//

#include "cbase.h"
#include "hl2rpm_forwardplus.h"
#include "deferred/cdeferred_manager_client.h"
#include "worldlight.h"
#include "iclientshadowmgr.h"
#include "igamesystem.h"
#include "tier0/icommandline.h"
#include "view_shared.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/itexture.h"
#include "engine/ivdebugoverlay.h"
#include "KeyValues.h"
#include "utlvector.h"
#include "mathlib/mathlib.h"
#include <stdlib.h>
#include <math.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static void OnForwardPlusModeChanged( IConVar *pVar, const char *pOldValue, float flOldValue );
static void OnForwardPlusPCCChanged( IConVar *pVar, const char *pOldValue, float flOldValue );
static void OnForwardPlusShadowChanged( IConVar *pVar, const char *pOldValue, float flOldValue );

ConVar r_forwardplus(
	"r_forwardplus", "0", FCVAR_ARCHIVE,
	"Renderer mode: 0 = Classic Forward, 1 = Forward+",
	true, 0.0f, true, 1.0f,
	OnForwardPlusModeChanged );

ConVar r_forwardplus_pcc(
	"r_forwardplus_pcc", "1", FCVAR_ARCHIVE,
	"Forward+: Parallax-Corrected Cubemaps (0 = off, 1 = on)",
	true, 0.0f, true, 1.0f,
	OnForwardPlusPCCChanged );

ConVar r_forwardplus_shadows(
	"r_forwardplus_shadows", "1", FCVAR_ARCHIVE,
	"Forward+: Hybrid real-time dynamic shadows (local worldlight RTT + sun CSM)",
	true, 0.0f, true, 1.0f,
	OnForwardPlusShadowChanged );

ConVar r_forwardplus_csm(
	"r_forwardplus_csm", "1", FCVAR_ARCHIVE,
	"Forward+: 2-cascade real-time sun shadow maps (CSM) blended with baked lightmaps",
	true, 0.0f, true, 1.0f,
	OnForwardPlusShadowChanged );

ConVar r_forwardplus_player_shadow(
	"r_forwardplus_player_shadow", "1", FCVAR_ARCHIVE,
	"Forward+: Full-body local player real-time shadow (first-person legs + torso + arms + head)",
	true, 0.0f, true, 1.0f,
	OnForwardPlusShadowChanged );

static ConVar r_forwardplus_csm_res(
	"r_forwardplus_csm_res", "2048", 0,
	"Forward+: CSM Cascade 0 shadow depth texture resolution (512..2048)",
	true, 512.0f, true, 2048.0f );

static ConVar r_forwardplus_csm_c0_radius(
	"r_forwardplus_csm_c0_radius", "300", 0,
	"Forward+: Cascade 0 half-extent in world units (near flashlight-crisp shadows)",
	true, 160.0f, true, 1200.0f );

static ConVar r_forwardplus_csm_c1_radius(
	"r_forwardplus_csm_c1_radius", "1600", 0,
	"Forward+: Cascade 1 half-extent in world units (far shadows)",
	true, 600.0f, true, 4096.0f );

static ConVar r_forwardplus_csm_strength(
	"r_forwardplus_csm_strength", "1.0", 0,
	"Forward+: Dynamic sun shadow strength multiplier (1.0 = exact VRAD physical match)",
	true, 0.0f, true, 1.0f );

static ConVar r_forwardplus_csm_model_strength(
	"r_forwardplus_csm_model_strength", "1.0", 0,
	"Forward+: CSM shadow strength onto dynamic models & viewmodel (0..1)",
	true, 0.0f, true, 1.0f );

static ConVar r_forwardplus_csm_bounce(
	"r_forwardplus_csm_bounce", "0.015", 0,
	"Forward+: Indirect radiosity bounce fraction added to BSP skyambient to match VRAD baked shadows",
	true, 0.0f, true, 0.5f );

static ConVar r_forwardplus_csm_static_edge(
	"r_forwardplus_csm_static_edge", "0.0", 0,
	"Forward+: Optional static-world shadow edge reinforcement (0 = pure baked lightmaps)",
	true, 0.0f, true, 0.6f );

static ConVar r_forwardplus_csm_bias0(
	"r_forwardplus_csm_bias0", "0.00014", 0,
	"Forward+: CSM Cascade 0 depth bias" );

static ConVar r_forwardplus_csm_bias1(
	"r_forwardplus_csm_bias1", "0.00045", 0,
	"Forward+: CSM Cascade 1 depth bias" );

static ConVar r_forwardplus_csm_normalbias0(
	"r_forwardplus_csm_normalbias0", "0.65", 0,
	"Forward+: CSM Cascade 0 slope-scaled normal-offset bias in world units" );

static ConVar r_forwardplus_csm_normalbias1(
	"r_forwardplus_csm_normalbias1", "2.6", 0,
	"Forward+: CSM Cascade 1 normal-offset bias in world units" );

static ConVar r_forwardplus_csm_suppress_rtt(
	"r_forwardplus_csm_suppress_rtt", "1", 0,
	"Forward+: Suppress duplicate RTT shadow decals under entities directly in sunlight when CSM is active" );

static ConVar r_forwardplus_csm_debug(
	"r_forwardplus_csm_debug", "0", FCVAR_CHEAT,
	"Forward+: CSM debug visualization (0 = normal, 1 = cascade & mask tint)" );

static ConVar r_forwardplus_pcc_debug(
	"r_forwardplus_pcc_debug", "0", FCVAR_CHEAT,
	"Forward+: draw measured cubemap OBB boxes (1 = nearest cubemap, 2 = all cubemaps within 1500 units)" );

static ConVar r_forwardplus_pcc_maxdist(
	"r_forwardplus_pcc_maxdist", "2048", 0,
	"Forward+: maximum trace distance per axis when auto-measuring cubemap room bounds",
	true, 128.0f, true, 8192.0f );

static ConVar r_forwardplus_pcc_pad(
	"r_forwardplus_pcc_pad", "6.0", 0,
	"Forward+: outward padding (units) added to measured cubemap bounds so boundary surfaces stay inside (0..1)",
	true, 0.0f, true, 64.0f );

static bool s_bForwardPlusForceDisabled = false;
static bool s_bPCCStateDirty = false;
static bool s_bPCCNeedsScan = false;
static bool s_bPCCApplied = false;
static bool s_bShadowStateDirty = false;
static bool s_bRenderingCSM = false;
static bool s_bRenderingPlayerRTTShadow = false;

// ---------------------------------------------------------------------------
// Forward+ CSM render targets, materials & per-frame cascade state
// ---------------------------------------------------------------------------
static CTextureReference s_rtSceneDepth;
static CTextureReference s_rtCSMDummy[FORWARDPLUS_CSM_CASCADES];
static CTextureReference s_rtCSMWorld[FORWARDPLUS_CSM_CASCADES];
static CTextureReference s_rtCSMDyn[FORWARDPLUS_CSM_CASCADES];
static CTextureReference s_rtLampDummy;
static CTextureReference s_rtLampWorld[FORWARDPLUS_MAX_LAMPS];
static CTextureReference s_rtLampDyn[FORWARDPLUS_MAX_LAMPS];
static bool s_bRenderTargetsReady = false;
static bool s_bLampRTsReady = false;
static int  s_nCSMRes[FORWARDPLUS_CSM_CASCADES] = { 2048, 1024 };
static const int kLampShadowRes = 1024;

static IMaterial *s_pMatCSMFullscreen = NULL;
static IMaterial *s_pMatCSMFullscreenDebug = NULL;
static IMaterial *s_pMatCSMModel = NULL;
static IMaterial *s_pMatLampShadow[FORWARDPLUS_MAX_LAMPS] = {};
static IMaterial *s_pMatLampModel[FORWARDPLUS_MAX_LAMPS] = {};

struct CSMCascadeState_t
{
	Vector vecWorldSnapCenter;
	Vector vecDynSnapCenter;
	float  flWorldHalfExtent;
	float  flDynHalfExtent;
	float  matWorldRows[3][4];
	float  matDynRows[3][4];
	bool   bWorldValid;
	bool   bDynValid;
};

struct LocalLampShadowState_t
{
	ForwardPlusLocalLamp_t lamp;
	Vector vecSmoothDir;
	Vector vecCachedWorldDir;
	int    iCachedLightIndex;
	float  flFade;
	float  flSmoothStrength;
	float  flSmoothFloorLin;
	float  matVP[4][4];
	bool   bActive;
	bool   bWorldValid;
	bool   bDynValid;
};

static CSMCascadeState_t s_Cascades[FORWARDPLUS_CSM_CASCADES];
static LocalLampShadowState_t s_Lamps[FORWARDPLUS_MAX_LAMPS];
static int    s_nActiveLamps = 0;
static float  s_flLastLampUpdateTime = -1.0f;
static Vector s_vecSunDir( 0.0f, 0.0f, -1.0f );
static Vector s_vecSunColor( 1.0f, 1.0f, 1.0f );
static Vector s_vecSkyAmbient( 0.2f, 0.22f, 0.25f );
static float  s_flSunSpreadTan = 0.0524f;
static bool   s_bHasSunLight = false;
static bool   s_bCSMActiveThisFrame = false;
static bool   s_bForceCSMWorldRebuild = true;
static float  s_flMaxShadowDist = 1600.0f;

// Throttled per-entity sunlight cache so ForwardPlus_ShouldSuppressRTTShadow
// never spams traces every frame
struct EntSunCache_t
{
	float flNextCheckTime;
	bool  bInSunlight;
};
static EntSunCache_t s_EntSunCache[MAX_EDICTS];

static void ResetCSMCaches()
{
	for ( int i = 0; i < FORWARDPLUS_CSM_CASCADES; ++i )
	{
		memset( &s_Cascades[i], 0, sizeof( s_Cascades[i] ) );
	}
	for ( int i = 0; i < FORWARDPLUS_MAX_LAMPS; ++i )
	{
		memset( &s_Lamps[i], 0, sizeof( s_Lamps[i] ) );
		s_Lamps[i].iCachedLightIndex = -1;
	}
	s_nActiveLamps = 0;
	s_flLastLampUpdateTime = -1.0f;
	memset( s_EntSunCache, 0, sizeof( s_EntSunCache ) );
	s_bHasSunLight = false;
	s_bCSMActiveThisFrame = false;
	s_bForceCSMWorldRebuild = true;
}

bool ForwardPlus_IsEnabled()
{
	if ( s_bForwardPlusForceDisabled )
		return false;
	if ( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() )
		return false;
	return r_forwardplus.GetBool();
}

bool ForwardPlus_IsPCCEnabled()
{
	return ForwardPlus_IsEnabled() && r_forwardplus_pcc.GetBool();
}

bool ForwardPlus_IsDynamicShadowsEnabled()
{
	return ForwardPlus_IsEnabled() && r_forwardplus_shadows.GetBool();
}

bool ForwardPlus_IsPlayerShadowEnabled()
{
	return ForwardPlus_IsDynamicShadowsEnabled() && r_forwardplus_player_shadow.GetBool();
}

bool ForwardPlus_IsCSMActive()
{
	return ForwardPlus_IsDynamicShadowsEnabled()
		&& r_forwardplus_csm.GetBool()
		&& s_bRenderTargetsReady
		&& s_bCSMActiveThisFrame;
}

bool ForwardPlus_HasActiveLocalLamps()
{
	return ForwardPlus_IsDynamicShadowsEnabled()
		&& s_bLampRTsReady
		&& s_nActiveLamps > 0;
}

bool ForwardPlus_IsRenderingCSM()
{
	return s_bRenderingCSM;
}

bool ForwardPlus_IsRenderingPlayerRTTShadow()
{
	return s_bRenderingPlayerRTTShadow;
}

bool ForwardPlus_IsRenderingFullBodyPlayerShadow()
{
	return ( s_bRenderingCSM || s_bRenderingPlayerRTTShadow ) && ForwardPlus_IsPlayerShadowEnabled();
}

void ForwardPlus_SetRenderingCSM( bool bActive )
{
	s_bRenderingCSM = bActive;
}

void ForwardPlus_SetRenderingPlayerRTTShadow( bool bActive )
{
	s_bRenderingPlayerRTTShadow = bActive;
}

void ForwardPlus_InitRenderTargets( IMaterialSystem *pMaterialSystem )
{
	if ( !pMaterialSystem || !g_pMaterialSystemHardwareConfig )
		return;

	if ( !g_pMaterialSystemHardwareConfig->SupportsPixelShaders_2_b() )
	{
		s_bRenderTargetsReady = false;
		return;
	}

	s_nCSMRes[0] = clamp( r_forwardplus_csm_res.GetInt(), 512, 2048 );
	s_nCSMRes[1] = Min( s_nCSMRes[0], 1024 );
	const ImageFormat shadowFmt = pMaterialSystem->GetShadowDepthTextureFormat();
	const ImageFormat nullFmt = pMaterialSystem->GetNullTextureFormat();

	ITexture *pSceneDepth = pMaterialSystem->CreateNamedRenderTargetTextureEx(
		"_rt_FPlusSceneDepth",
		1, 1,
		RT_SIZE_FULL_FRAME_BUFFER,
		IMAGE_FORMAT_R32F,
		MATERIAL_RT_DEPTH_SEPARATE,
		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_POINTSAMPLE,
		CREATERENDERTARGETFLAGS_HDR );
	s_rtSceneDepth.Init( pSceneDepth );

	for ( int i = 0; i < FORWARDPLUS_CSM_CASCADES; ++i )
	{
		char szDummy[64];
		char szWorld[64];
		char szDyn[64];
		Q_snprintf( szDummy, sizeof( szDummy ), "_rt_FPlusCSMDummy%d", i );
		Q_snprintf( szWorld, sizeof( szWorld ), "_rt_FPlusCSMWorld%d", i );
		Q_snprintf( szDyn, sizeof( szDyn ), "_rt_FPlusCSMDyn%d", i );

		s_rtCSMDummy[i].InitRenderTarget(
			s_nCSMRes[i], s_nCSMRes[i],
			RT_SIZE_NO_CHANGE,
			nullFmt,
			MATERIAL_RT_DEPTH_NONE,
			false,
			szDummy );

		s_rtCSMWorld[i].InitRenderTarget(
			s_nCSMRes[i], s_nCSMRes[i],
			RT_SIZE_NO_CHANGE,
			shadowFmt,
			MATERIAL_RT_DEPTH_NONE,
			false,
			szWorld );

		s_rtCSMDyn[i].InitRenderTarget(
			s_nCSMRes[i], s_nCSMRes[i],
			RT_SIZE_NO_CHANGE,
			shadowFmt,
			MATERIAL_RT_DEPTH_NONE,
			false,
			szDyn );
	}

	s_bRenderTargetsReady = s_rtSceneDepth.IsValid()
		&& s_rtCSMDummy[0].IsValid() && s_rtCSMDummy[1].IsValid()
		&& s_rtCSMWorld[0].IsValid() && s_rtCSMWorld[1].IsValid()
		&& s_rtCSMDyn[0].IsValid() && s_rtCSMDyn[1].IsValid();

	// Local indoor lamp perspective shadow maps (512x512 D24S8)
	s_rtLampDummy.InitRenderTarget(
		kLampShadowRes, kLampShadowRes,
		RT_SIZE_NO_CHANGE,
		nullFmt,
		MATERIAL_RT_DEPTH_NONE,
		false,
		"_rt_FPlusLampDummy" );

	s_bLampRTsReady = s_rtSceneDepth.IsValid() && s_rtLampDummy.IsValid();
	for ( int i = 0; i < FORWARDPLUS_MAX_LAMPS; ++i )
	{
		char szLWorld[64];
		char szLDyn[64];
		Q_snprintf( szLWorld, sizeof( szLWorld ), "_rt_FPlusLampWorld%d", i );
		Q_snprintf( szLDyn, sizeof( szLDyn ), "_rt_FPlusLampDyn%d", i );

		s_rtLampWorld[i].InitRenderTarget(
			kLampShadowRes, kLampShadowRes,
			RT_SIZE_NO_CHANGE,
			shadowFmt,
			MATERIAL_RT_DEPTH_NONE,
			false,
			szLWorld );

		s_rtLampDyn[i].InitRenderTarget(
			kLampShadowRes, kLampShadowRes,
			RT_SIZE_NO_CHANGE,
			shadowFmt,
			MATERIAL_RT_DEPTH_NONE,
			false,
			szLDyn );

		s_bLampRTsReady = s_bLampRTsReady && s_rtLampWorld[i].IsValid() && s_rtLampDyn[i].IsValid();
	}

	if ( s_bRenderTargetsReady )
	{
		s_nCSMRes[0] = s_rtCSMWorld[0]->GetActualWidth();
		s_nCSMRes[1] = s_rtCSMWorld[1]->GetActualWidth();
		Msg( "[HL2RPM Forward+] CSM (C0=%dx%d, C1=%dx%d) + Local Lamp (%dx%d x %d) shadow RTs initialized\n",
			s_nCSMRes[0], s_nCSMRes[0], s_nCSMRes[1], s_nCSMRes[1],
			kLampShadowRes, kLampShadowRes, FORWARDPLUS_MAX_LAMPS );
	}
	else
	{
		Warning( "[HL2RPM Forward+] Failed to initialize CSM render targets.\n" );
	}
}

static void ShutdownCSMMaterials()
{
	if ( s_pMatCSMFullscreen )
	{
		s_pMatCSMFullscreen->DecrementReferenceCount();
		s_pMatCSMFullscreen = NULL;
	}
	if ( s_pMatCSMFullscreenDebug )
	{
		s_pMatCSMFullscreenDebug->DecrementReferenceCount();
		s_pMatCSMFullscreenDebug = NULL;
	}
	if ( s_pMatCSMModel )
	{
		s_pMatCSMModel->DecrementReferenceCount();
		s_pMatCSMModel = NULL;
	}
	for ( int i = 0; i < FORWARDPLUS_MAX_LAMPS; ++i )
	{
		if ( s_pMatLampShadow[i] )
		{
			s_pMatLampShadow[i]->DecrementReferenceCount();
			s_pMatLampShadow[i] = NULL;
		}
		if ( s_pMatLampModel[i] )
		{
			s_pMatLampModel[i]->DecrementReferenceCount();
			s_pMatLampModel[i] = NULL;
		}
	}
}

void ForwardPlus_ShutdownRenderTargets()
{
	ShutdownCSMMaterials();
	s_rtSceneDepth.Shutdown();
	s_rtLampDummy.Shutdown();
	for ( int i = 0; i < FORWARDPLUS_CSM_CASCADES; ++i )
	{
		s_rtCSMDummy[i].Shutdown();
		s_rtCSMWorld[i].Shutdown();
		s_rtCSMDyn[i].Shutdown();
	}
	for ( int i = 0; i < FORWARDPLUS_MAX_LAMPS; ++i )
	{
		s_rtLampWorld[i].Shutdown();
		s_rtLampDyn[i].Shutdown();
	}
	s_bRenderTargetsReady = false;
	s_bLampRTsReady = false;
	ResetCSMCaches();
}

static void EnsureCSMMaterials()
{
	if ( !materials || !s_bRenderTargetsReady )
		return;

	if ( !s_pMatCSMFullscreen )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_CSM" );
		pKV->SetString( "$scenedepth", "_rt_FPlusSceneDepth" );
		pKV->SetString( "$world0", "_rt_FPlusCSMWorld0" );
		pKV->SetString( "$dyn0", "_rt_FPlusCSMDyn0" );
		pKV->SetString( "$world1", "_rt_FPlusCSMWorld1" );
		pKV->SetString( "$dyn1", "_rt_FPlusCSMDyn1" );
		pKV->SetInt( "$debugmode", 0 );
		s_pMatCSMFullscreen = materials->CreateMaterial( "__hl2rpm_fplus_csm", pKV );
		if ( s_pMatCSMFullscreen )
			s_pMatCSMFullscreen->Refresh();
	}

	if ( !s_pMatCSMFullscreenDebug )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_CSM" );
		pKV->SetString( "$scenedepth", "_rt_FPlusSceneDepth" );
		pKV->SetString( "$world0", "_rt_FPlusCSMWorld0" );
		pKV->SetString( "$dyn0", "_rt_FPlusCSMDyn0" );
		pKV->SetString( "$world1", "_rt_FPlusCSMWorld1" );
		pKV->SetString( "$dyn1", "_rt_FPlusCSMDyn1" );
		pKV->SetInt( "$debugmode", 1 );
		s_pMatCSMFullscreenDebug = materials->CreateMaterial( "__hl2rpm_fplus_csm_dbg", pKV );
		if ( s_pMatCSMFullscreenDebug )
			s_pMatCSMFullscreenDebug->Refresh();
	}

	if ( !s_pMatCSMModel )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_CSM_MODEL" );
		pKV->SetString( "$world0", "_rt_FPlusCSMWorld0" );
		pKV->SetString( "$dyn0",   "_rt_FPlusCSMDyn0" );
		pKV->SetString( "$world1", "_rt_FPlusCSMWorld1" );
		pKV->SetString( "$dyn1",   "_rt_FPlusCSMDyn1" );
		s_pMatCSMModel = materials->CreateMaterial( "__hl2rpm_fplus_csm_model", pKV );
		if ( s_pMatCSMModel )
			s_pMatCSMModel->Refresh();
	}

	if ( s_bLampRTsReady )
	{
		for ( int i = 0; i < FORWARDPLUS_MAX_LAMPS; ++i )
		{
			char szW[64], szD[64];
			Q_snprintf( szW, sizeof( szW ), "_rt_FPlusLampWorld%d", i );
			Q_snprintf( szD, sizeof( szD ), "_rt_FPlusLampDyn%d", i );

			if ( !s_pMatLampShadow[i] )
			{
				char szName[64];
				Q_snprintf( szName, sizeof( szName ), "__hl2rpm_fplus_lamp_%d", i );
				KeyValues *pKV = new KeyValues( "HL2RPM_LAMP" );
				pKV->SetString( "$scenedepth", "_rt_FPlusSceneDepth" );
				pKV->SetString( "$lampworld", szW );
				pKV->SetString( "$lampdyn", szD );
				s_pMatLampShadow[i] = materials->CreateMaterial( szName, pKV );
				if ( s_pMatLampShadow[i] )
					s_pMatLampShadow[i]->Refresh();
			}

			if ( !s_pMatLampModel[i] )
			{
				char szMName[64];
				Q_snprintf( szMName, sizeof( szMName ), "__hl2rpm_fplus_lamp_mdl_%d", i );
				KeyValues *pKV = new KeyValues( "HL2RPM_LAMP_MODEL" );
				pKV->SetString( "$lampworld", szW );
				pKV->SetString( "$lampdyn", szD );
				s_pMatLampModel[i] = materials->CreateMaterial( szMName, pKV );
				if ( s_pMatLampModel[i] )
					s_pMatLampModel[i]->Refresh();
			}
		}
	}
}

ITexture *ForwardPlus_GetSceneDepthTexture()
{
	return s_rtSceneDepth.IsValid() ? (ITexture *)s_rtSceneDepth : NULL;
}

ITexture *ForwardPlus_GetCSMDummyTexture( int iCascade )
{
	if ( iCascade < 0 || iCascade >= FORWARDPLUS_CSM_CASCADES )
		return NULL;
	return s_rtCSMDummy[iCascade].IsValid() ? (ITexture *)s_rtCSMDummy[iCascade] : NULL;
}

ITexture *ForwardPlus_GetCSMDepthTexture( int iCascade, bool bWorld )
{
	if ( iCascade < 0 || iCascade >= FORWARDPLUS_CSM_CASCADES )
		return NULL;
	CTextureReference &ref = bWorld ? s_rtCSMWorld[iCascade] : s_rtCSMDyn[iCascade];
	return ref.IsValid() ? (ITexture *)ref : NULL;
}

ITexture *ForwardPlus_GetLampDummyTexture()
{
	return s_rtLampDummy.IsValid() ? (ITexture *)s_rtLampDummy : NULL;
}

ITexture *ForwardPlus_GetLampDepthTexture( int iLamp, bool bWorld )
{
	if ( iLamp < 0 || iLamp >= FORWARDPLUS_MAX_LAMPS )
		return NULL;
	CTextureReference &ref = bWorld ? s_rtLampWorld[iLamp] : s_rtLampDyn[iLamp];
	return ref.IsValid() ? (ITexture *)ref : NULL;
}

static void SetMatVec4( IMaterial *pMat, const char *pszParam, float x, float y, float z, float w )
{
	bool bFound = false;
	IMaterialVar *pVar = pMat->FindVar( pszParam, &bFound, false );
	if ( bFound && pVar )
	{
		const float v[4] = { x, y, z, w };
		pVar->SetVecValue( v, 4 );
	}
}

static void SetMatVec4Array( IMaterial *pMat, const char *pszParam, const float v[4] )
{
	bool bFound = false;
	IMaterialVar *pVar = pMat->FindVar( pszParam, &bFound, false );
	if ( bFound && pVar )
	{
		pVar->SetVecValue( v, 4 );
	}
}

bool ForwardPlus_BeginCSMFrame( const CViewSetup &mainView, ForwardPlus_CSMCascade_t outCascades[FORWARDPLUS_CSM_CASCADES] )
{
	s_bCSMActiveThisFrame = false;

	if ( !ForwardPlus_IsDynamicShadowsEnabled() || !r_forwardplus_csm.GetBool() || !s_bRenderTargetsReady )
		return false;

	if ( !g_pWorldLights )
		return false;

	Vector vecSunDir, vecSunColor, vecSkyAmbient;
	float flSunSpreadDeg = 2.5f;
	if ( !g_pWorldLights->GetSunLight( vecSunDir, vecSunColor, &vecSkyAmbient, &flSunSpreadDeg ) )
	{
		s_bHasSunLight = false;
		return false;
	}
	s_flSunSpreadTan = tanf( DEG2RAD( clamp( flSunSpreadDeg, 0.5f, 12.0f ) ) );

	// Ensure sun direction actually points downward enough to cast stable ortho shadows
	if ( vecSunDir.z > -0.08f )
	{
		vecSunDir.z = -0.08f;
		VectorNormalize( vecSunDir );
	}

	if ( !s_bHasSunLight || DotProduct( vecSunDir, s_vecSunDir ) < 0.9995f )
	{
		s_bForceCSMWorldRebuild = true;
	}
	s_vecSunDir = vecSunDir;
	s_vecSunColor = vecSunColor;
	s_vecSkyAmbient = vecSkyAmbient;
	s_bHasSunLight = true;

	QAngle angSun;
	VectorAngles( vecSunDir, angSun );

	Vector sunFwd, sunRight, sunUp;
	AngleVectors( angSun, &sunFwd, &sunRight, &sunUp );
	const Vector vecToSun = -sunFwd;

	Vector camFwd, camRight, camUp;
	AngleVectors( mainView.angles, &camFwd, &camRight, &camUp );

	const float flRadii[FORWARDPLUS_CSM_CASCADES] =
	{
		r_forwardplus_csm_c0_radius.GetFloat(),
		r_forwardplus_csm_c1_radius.GetFloat()
	};
	const float flForwardBias[FORWARDPLUS_CSM_CASCADES] =
	{
		flRadii[0] * 0.25f,
		flRadii[1] * 0.40f
	};

	// Keep BOTH dynamic and static-world ortho cameras centered at the cascade (NOT pulled
	// back +2048u into the sky!) so static props with fademaxdist are NEVER distance-culled
	// out of sWorld0/1! BuildWorldRenderLists(..., bShadowDepth=true) uses R_RecursiveWorldNodeNoCull,
	// so zNear=-4096..zFar=+4096 captures roofs, opposite walls, and low-angle (-20 deg) valley cliffs!
	const float flHalfDepth = 2500.0f;
	const float flZNear = -flHalfDepth;
	const float flZFar = flHalfDepth;
	const float flWorldZNear = -4096.0f;
	const float flWorldZFar = 4096.0f;
	s_flMaxShadowDist = flRadii[1] * 1.15f;

	for ( int i = 0; i < FORWARDPLUS_CSM_CASCADES; ++i )
	{
		const float flHalf = flRadii[i];
		const float flWorldHalf = flHalf * 1.18f;
		const float flTexelSize = ( 2.0f * flHalf ) / (float)s_nCSMRes[i];
		const float flWorldTexelSize = ( 2.0f * flWorldHalf ) / (float)s_nCSMRes[i];

		// Center cascade slightly ahead of camera along horizontal view direction
		Vector vecHorizFwd( camFwd.x, camFwd.y, 0.0f );
		if ( vecHorizFwd.LengthSqr() > 1e-4f )
			VectorNormalize( vecHorizFwd );
		else
			vecHorizFwd = camFwd;

		const Vector vecTargetCenter = mainView.origin + vecHorizFwd * flForwardBias[i];

		// Snap dynamic cascade center to exact shadow-map texel grid to eliminate shimmering
		const float fR = floorf( DotProduct( vecTargetCenter, sunRight ) / flTexelSize + 0.5f ) * flTexelSize;
		const float fU = floorf( DotProduct( vecTargetCenter, sunUp ) / flTexelSize + 0.5f ) * flTexelSize;
		const float fF = DotProduct( vecTargetCenter, sunFwd );
		const Vector vecDynCenter = sunRight * fR + sunUp * fU + sunFwd * fF;

		// Decide whether static world shadow map needs a refresh (only when camera moves >12% of radius)
		bool bUpdateWorld = s_bForceCSMWorldRebuild || !s_Cascades[i].bWorldValid;
		if ( !bUpdateWorld )
		{
			const Vector vecDelta = vecDynCenter - s_Cascades[i].vecWorldSnapCenter;
			const float dR = fabsf( DotProduct( vecDelta, sunRight ) );
			const float dU = fabsf( DotProduct( vecDelta, sunUp ) );
			const float dF = fabsf( DotProduct( vecDelta, sunFwd ) );
			const float flThreshold = flHalf * 0.12f;
			if ( dR > flThreshold || dU > flThreshold || dF > flHalfDepth * 0.25f )
			{
				bUpdateWorld = true;
			}
		}

		Vector vecWorldCenter = s_Cascades[i].vecWorldSnapCenter;
		if ( bUpdateWorld )
		{
			const float wR = floorf( DotProduct( vecTargetCenter, sunRight ) / flWorldTexelSize + 0.5f ) * flWorldTexelSize;
			const float wU = floorf( DotProduct( vecTargetCenter, sunUp ) / flWorldTexelSize + 0.5f ) * flWorldTexelSize;
			vecWorldCenter = sunRight * wR + sunUp * wU + sunFwd * fF;
			s_Cascades[i].vecWorldSnapCenter = vecWorldCenter;
			s_Cascades[i].flWorldHalfExtent = flWorldHalf;
		}

		s_Cascades[i].vecDynSnapCenter = vecDynCenter;
		s_Cascades[i].flDynHalfExtent = flHalf;

		outCascades[i].vecOrigin = vecDynCenter;
		outCascades[i].vecWorldOrigin = vecWorldCenter;
		outCascades[i].angSun = angSun;
		outCascades[i].flHalfExtent = flHalf;
		outCascades[i].flWorldHalfExtent = flWorldHalf;
		outCascades[i].flZNear = flZNear;
		outCascades[i].flZFar = flZFar;
		outCascades[i].flWorldZNear = flWorldZNear;
		outCascades[i].flWorldZFar = flWorldZFar;
		outCascades[i].nResolution = s_nCSMRes[i];
		outCascades[i].bUpdateWorld = bUpdateWorld;
	}

	s_bForceCSMWorldRebuild = false;
	s_bCSMActiveThisFrame = true;
	return true;
}

void ForwardPlus_RecordCSMMatrix( int iCascade, bool bWorld, const VMatrix &matView, const VMatrix &matProj )
{
	if ( iCascade < 0 || iCascade >= FORWARDPLUS_CSM_CASCADES )
		return;

	VMatrix matClip;
	MatrixMultiply( matProj, matView, matClip );

	const float flHalfTexel = 0.5f / (float)Max( s_nCSMRes[iCascade], 1 );
	const float flOffset = 0.5f + flHalfTexel;

	float ( &dst )[3][4] = bWorld ? s_Cascades[iCascade].matWorldRows : s_Cascades[iCascade].matDynRows;
	for ( int c = 0; c < 4; ++c )
	{
		dst[0][c] =  0.5f * matClip[0][c] + flOffset * matClip[3][c];
		dst[1][c] = -0.5f * matClip[1][c] + flOffset * matClip[3][c];
		dst[2][c] =         matClip[2][c];
	}

	if ( bWorld )
		s_Cascades[iCascade].bWorldValid = true;
	else
		s_Cascades[iCascade].bDynValid = true;
}

static void ComputePhysicalShadowLighting( Vector &outSun, Vector &outAmb, float &outGammaExp )
{
	// Match VRAD's exact lightmap ratio:
	//   Sunlit radiance = skyVis * skyAmbient + radiosityBounce + sunIntensity * NdotL
	//   Baked shadow    = skyVis * skyAmbient + radiosityBounce
	// Surrounding walls/buildings occlude ~12% of the upper sky hemisphere on average
	// while sunlit ground bounces ~2% radiosity back into shadowed areas.
	outSun.x = Max( s_vecSunColor.x, 0.01f );
	outSun.y = Max( s_vecSunColor.y, 0.01f );
	outSun.z = Max( s_vecSunColor.z, 0.01f );

	const float flSkyVis = 0.82f;
	const float flSunUp = Max( -s_vecSunDir.z, 0.15f );
	const float flBounce = r_forwardplus_csm_bounce.GetFloat() * flSunUp;
	outAmb.x = Max( s_vecSkyAmbient.x * flSkyVis, 0.01f ) + outSun.x * flBounce;
	outAmb.y = Max( s_vecSkyAmbient.y * flSkyVis, 0.01f ) + outSun.y * flBounce;
	outAmb.z = Max( s_vecSkyAmbient.z * flSkyVis, 0.01f ) + outSun.z * flBounce;

	// In Source DX9, BOTH HDR_TYPE_NONE and HDR_TYPE_INTEGER render into an sRGB
	// backbuffer (LightmappedGeneric / VertexLitGeneric use EnableSRGBWrite(true)).
	// Only HDR_TYPE_FLOAT uses a linear FP16 render target.
	// Multiplying an sRGB framebuffer by a linear ratio requires raising the ratio
	// to ^(1/2.2):  (L_lit^(1/2.2)) * (L_amb/L_lit)^(1/2.2) = L_amb^(1/2.2).
	const bool bLinearFloatRT = g_pMaterialSystemHardwareConfig
		&& ( g_pMaterialSystemHardwareConfig->GetHDRType() == HDR_TYPE_FLOAT );
	outGammaExp = bLinearFloatRT ? 1.0f : ( 1.0f / 2.2f );
}

void ForwardPlus_ApplyCSMFullscreen( const CViewSetup &mainView )
{
	if ( !ForwardPlus_IsCSMActive() )
		return;

	if ( !s_Cascades[0].bWorldValid || !s_Cascades[0].bDynValid ||
		 !s_Cascades[1].bWorldValid || !s_Cascades[1].bDynValid )
		return;

	EnsureCSMMaterials();
	IMaterial *pMat = ( r_forwardplus_csm_debug.GetInt() > 0 ) ? s_pMatCSMFullscreenDebug : s_pMatCSMFullscreen;
	if ( !pMat || IsErrorMaterial( pMat ) )
		return;

	ITexture *pDepthRT = ForwardPlus_GetSceneDepthTexture();
	if ( !pDepthRT )
		return;

	CMatRenderContextPtr pRenderContext( materials );

	// Read exact projection matrix so reconstructed view rays match Push3DView bit-for-bit
	VMatrix matProj;
	pRenderContext->GetMatrix( MATERIAL_PROJECTION, &matProj );

	float flTanHalfFovX = 1.0f;
	float flTanHalfFovY = 1.0f;
	if ( fabsf( matProj[0][0] ) > 1e-5f )
		flTanHalfFovX = 1.0f / fabsf( matProj[0][0] );
	if ( fabsf( matProj[1][1] ) > 1e-5f )
		flTanHalfFovY = 1.0f / fabsf( matProj[1][1] );

	Vector camFwd, camRight, camUp;
	AngleVectors( mainView.angles, &camFwd, &camRight, &camUp );
	const Vector vecRightTan = camRight * flTanHalfFovX;
	const Vector vecUpTan = camUp * flTanHalfFovY;
	const Vector vecToSun = -s_vecSunDir;

	const int rtW = Max( pDepthRT->GetActualWidth(), 1 );
	const int rtH = Max( pDepthRT->GetActualHeight(), 1 );
	const float invW = 1.0f / (float)rtW;
	const float invH = 1.0f / (float)rtH;
	const float invRes0 = 1.0f / (float)Max( s_nCSMRes[0], 1 );
	const float invRes1 = 1.0f / (float)Max( s_nCSMRes[1], 1 );

	const float uvMinX = (float)mainView.x * invW;
	const float uvMinY = (float)mainView.y * invH;
	const float uvSizeX = (float)mainView.width * invW;
	const float uvSizeY = (float)mainView.height * invH;

	Vector vecSunLit, vecAmbLit;
	float flGammaExp = 1.0f;
	ComputePhysicalShadowLighting( vecSunLit, vecAmbLit, flGammaExp );

	const float flWorldUnitToUV0 = 1.0f / Max( 2.0f * s_Cascades[0].flWorldHalfExtent, 1.0f );
	const float flWorldUnitToUV1 = 1.0f / Max( 2.0f * s_Cascades[1].flWorldHalfExtent, 1.0f );

	// Valve's stock DepthWrite (COLOR_DEPTH=1) divides vProjPos.w by hardcoded 4000.0f
	static const float kDepthWriteFarPlane = 4000.0f;
	SetMatVec4( pMat, "$camorigin",   mainView.origin.x, mainView.origin.y, mainView.origin.z, kDepthWriteFarPlane );
	SetMatVec4( pMat, "$camforward",  camFwd.x, camFwd.y, camFwd.z, r_forwardplus_csm_strength.GetFloat() );
	SetMatVec4( pMat, "$camright",    vecRightTan.x, vecRightTan.y, vecRightTan.z, invRes0 );
	SetMatVec4( pMat, "$camup",       vecUpTan.x, vecUpTan.y, vecUpTan.z, invRes1 );
	SetMatVec4( pMat, "$screentexel", invW, invH, flWorldUnitToUV0, flWorldUnitToUV1 );
	SetMatVec4( pMat, "$tosun",       vecToSun.x, vecToSun.y, vecToSun.z, s_flMaxShadowDist );
	SetMatVec4( pMat, "$suncolor",    vecSunLit.x, vecSunLit.y, vecSunLit.z, flGammaExp );
	SetMatVec4( pMat, "$ambcolor",    vecAmbLit.x, vecAmbLit.y, vecAmbLit.z, r_forwardplus_csm_normalbias0.GetFloat() );
	SetMatVec4( pMat, "$biasparams",
		r_forwardplus_csm_bias0.GetFloat(),
		r_forwardplus_csm_bias1.GetFloat(),
		r_forwardplus_csm_normalbias1.GetFloat(),
		s_flSunSpreadTan );
	SetMatVec4( pMat, "$viewrect",    uvMinX, uvMinY, uvSizeX, uvSizeY );

	SetMatVec4Array( pMat, "$mworld0_0", s_Cascades[0].matWorldRows[0] );
	SetMatVec4Array( pMat, "$mworld0_1", s_Cascades[0].matWorldRows[1] );
	SetMatVec4Array( pMat, "$mworld0_2", s_Cascades[0].matWorldRows[2] );
	SetMatVec4Array( pMat, "$mdyn0_0",   s_Cascades[0].matDynRows[0] );
	SetMatVec4Array( pMat, "$mdyn0_1",   s_Cascades[0].matDynRows[1] );
	SetMatVec4Array( pMat, "$mdyn0_2",   s_Cascades[0].matDynRows[2] );

	SetMatVec4Array( pMat, "$mworld1_0", s_Cascades[1].matWorldRows[0] );
	SetMatVec4Array( pMat, "$mworld1_1", s_Cascades[1].matWorldRows[1] );
	SetMatVec4Array( pMat, "$mworld1_2", s_Cascades[1].matWorldRows[2] );
	SetMatVec4Array( pMat, "$mdyn1_0",   s_Cascades[1].matDynRows[0] );
	SetMatVec4Array( pMat, "$mdyn1_1",   s_Cascades[1].matDynRows[1] );
	SetMatVec4Array( pMat, "$mdyn1_2",   s_Cascades[1].matDynRows[2] );

	pRenderContext->DrawScreenSpaceRectangle(
		pMat,
		mainView.x, mainView.y, mainView.width, mainView.height,
		(float)mainView.x, (float)mainView.y,
		(float)( mainView.x + mainView.width - 1 ), (float)( mainView.y + mainView.height - 1 ),
		rtW, rtH );
}

IMaterial *ForwardPlus_PrepareCSMModelMaterial( const CViewSetup &mainView, bool bIsViewModel )
{
	if ( !ForwardPlus_IsCSMActive() )
		return NULL;

	if ( !s_Cascades[0].bWorldValid || !s_Cascades[0].bDynValid ||
		 !s_Cascades[1].bWorldValid || !s_Cascades[1].bDynValid )
		return NULL;

	const float flStrength = r_forwardplus_csm_model_strength.GetFloat();
	if ( flStrength <= 0.001f )
		return NULL;

	EnsureCSMMaterials();
	if ( !s_pMatCSMModel || IsErrorMaterial( s_pMatCSMModel ) )
		return NULL;

	const Vector vecToSun = -s_vecSunDir;
	const float invRes0 = 1.0f / (float)Max( s_nCSMRes[0], 1 );
	const float invRes1 = 1.0f / (float)Max( s_nCSMRes[1], 1 );
	Vector vecSunLit, vecAmbLit;
	float flGammaExp = 1.0f;
	ComputePhysicalShadowLighting( vecSunLit, vecAmbLit, flGammaExp );

	SetMatVec4( s_pMatCSMModel, "$tosun",      vecToSun.x, vecToSun.y, vecToSun.z, s_flMaxShadowDist );
	SetMatVec4( s_pMatCSMModel, "$suncolor",   vecSunLit.x, vecSunLit.y, vecSunLit.z, flGammaExp );
	SetMatVec4( s_pMatCSMModel, "$ambcolor",   vecAmbLit.x, vecAmbLit.y, vecAmbLit.z, flStrength );
	SetMatVec4( s_pMatCSMModel, "$biasres",
		r_forwardplus_csm_bias0.GetFloat(),
		r_forwardplus_csm_bias1.GetFloat(),
		invRes0, invRes1 );
	SetMatVec4( s_pMatCSMModel, "$normalbias",
		bIsViewModel ? 0.5f : 0.75f,
		2.0f,
		bIsViewModel ? 0.0f : 1.0f,
		0.0f );

	SetMatVec4Array( s_pMatCSMModel, "$mworld0_0", s_Cascades[0].matWorldRows[0] );
	SetMatVec4Array( s_pMatCSMModel, "$mworld0_1", s_Cascades[0].matWorldRows[1] );
	SetMatVec4Array( s_pMatCSMModel, "$mworld0_2", s_Cascades[0].matWorldRows[2] );
	SetMatVec4Array( s_pMatCSMModel, "$mdyn0_0",   s_Cascades[0].matDynRows[0] );
	SetMatVec4Array( s_pMatCSMModel, "$mdyn0_1",   s_Cascades[0].matDynRows[1] );
	SetMatVec4Array( s_pMatCSMModel, "$mdyn0_2",   s_Cascades[0].matDynRows[2] );
	SetMatVec4Array( s_pMatCSMModel, "$mworld1_0", s_Cascades[1].matWorldRows[0] );
	SetMatVec4Array( s_pMatCSMModel, "$mworld1_1", s_Cascades[1].matWorldRows[1] );
	SetMatVec4Array( s_pMatCSMModel, "$mworld1_2", s_Cascades[1].matWorldRows[2] );
	SetMatVec4Array( s_pMatCSMModel, "$mdyn1_0",   s_Cascades[1].matDynRows[0] );
	SetMatVec4Array( s_pMatCSMModel, "$mdyn1_1",   s_Cascades[1].matDynRows[1] );
	SetMatVec4Array( s_pMatCSMModel, "$mdyn1_2",   s_Cascades[1].matDynRows[2] );

	return s_pMatCSMModel;
}

bool ForwardPlus_ShouldReceiveWorldCSM( const Vector &vecSamplePos )
{
	if ( !ForwardPlus_IsCSMActive() || !g_pWorldLights )
		return false;

	// Only apply static-world CSM onto models/viewmodels whose actual lighting origin
	// receives direct sunlight, so under-roof/indoor entities (whose ambient cube is
	// already shadowed in VRAD) are NEVER falsely darkened!
	return g_pWorldLights->IsPointInSunlight( vecSamplePos );
}

bool ForwardPlus_ShouldSuppressRTTShadow( C_BaseEntity *pEntity )
{
	if ( !pEntity || !ForwardPlus_IsDynamicShadowsEnabled() || !r_forwardplus_csm_suppress_rtt.GetBool() )
		return false;

	if ( !ForwardPlus_IsCSMActive() && !ForwardPlus_HasActiveLocalLamps() )
		return false;

	// Forward+ replaces Valve's blurry 2004 planar RTT shadow decals with real 3D
	// depth-mapped sun CSM outdoors and real 3D perspective lamp shadow maps indoors!
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pLocal )
		return false;

	const Vector vecPos = pEntity->WorldSpaceCenter();
	const float flMaxDist = r_forwardplus_csm_c1_radius.GetFloat() * 0.92f;
	return vecPos.DistToSqr( pLocal->EyePosition() ) <= flMaxDist * flMaxDist;
}

int ForwardPlus_BeginLampFrame( const CViewSetup &mainView, ForwardPlus_LampView_t outLamps[FORWARDPLUS_MAX_LAMPS] )
{
	s_nActiveLamps = 0;
	for ( int i = 0; i < FORWARDPLUS_MAX_LAMPS; ++i )
	{
		outLamps[i].bActive = false;
		outLamps[i].bUpdateWorld = false;
	}

	if ( !ForwardPlus_IsDynamicShadowsEnabled() || !s_bLampRTsReady || !g_pWorldLights )
		return 0;

	const float flNow = gpGlobals ? gpGlobals->curtime : 0.0f;
	const bool bFirstFrame = ( s_flLastLampUpdateTime < 0.0f ) || ( flNow < s_flLastLampUpdateTime );
	const float dt = bFirstFrame ? 0.016f : clamp( flNow - s_flLastLampUpdateTime, 0.0f, 0.1f );
	s_flLastLampUpdateTime = flNow;

	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	const Vector vecPlayerPos = pLocal ? pLocal->GetAbsOrigin() : mainView.origin;
	Vector camFwd;
	AngleVectors( mainView.angles, &camFwd );
	const Vector vecFocusPos = mainView.origin + camFwd * 120.0f;

	int prevIdx[FORWARDPLUS_MAX_LAMPS];
	int nPrev = 0;
	for ( int i = 0; i < FORWARDPLUS_MAX_LAMPS; ++i )
	{
		if ( s_Lamps[i].bActive && s_Lamps[i].flFade > 0.05f && s_Lamps[i].iCachedLightIndex >= 0 )
			prevIdx[nPrev++] = s_Lamps[i].iCachedLightIndex;
	}

	// Query top 2 target lamps; 3rd slot provides smooth fade-out when transitioning between lamps
	static const int kTargetLamps = 2;
	ForwardPlusLocalLamp_t found[kTargetLamps];
	const int nFound = g_pWorldLights->GetBestLocalLamps( vecPlayerPos, vecFocusPos, prevIdx, nPrev, found, kTargetLamps );

	bool bFoundAssigned[kTargetLamps] = { false, false };
	int slotTargetRank[FORWARDPLUS_MAX_LAMPS];
	for ( int s = 0; s < FORWARDPLUS_MAX_LAMPS; ++s )
		slotTargetRank[s] = -1;

	// 1. Keep existing lamps in their exact RT slots so cached sLampWorld never shifts or pops
	for ( int s = 0; s < FORWARDPLUS_MAX_LAMPS; ++s )
	{
		if ( !s_Lamps[s].bActive )
			continue;
		for ( int k = 0; k < nFound; ++k )
		{
			if ( !bFoundAssigned[k] && s_Lamps[s].iCachedLightIndex == found[k].iLightIndex )
			{
				slotTargetRank[s] = k;
				bFoundAssigned[k] = true;
				break;
			}
		}
	}

	// 2. Allocate free (or lowest-fade leaving) slot for newly discovered lamps
	for ( int k = 0; k < nFound; ++k )
	{
		if ( bFoundAssigned[k] )
			continue;

		int bestSlot = -1;
		for ( int s = 0; s < FORWARDPLUS_MAX_LAMPS; ++s )
		{
			if ( !s_Lamps[s].bActive )
			{
				bestSlot = s;
				break;
			}
		}
		if ( bestSlot < 0 )
		{
			float flMinFade = 2.0f;
			for ( int s = 0; s < FORWARDPLUS_MAX_LAMPS; ++s )
			{
				if ( slotTargetRank[s] < 0 && s_Lamps[s].flFade < flMinFade )
				{
					flMinFade = s_Lamps[s].flFade;
					bestSlot = s;
				}
			}
		}
		if ( bestSlot < 0 )
			continue;

		LocalLampShadowState_t &st = s_Lamps[bestSlot];
		st.lamp = found[k];
		st.vecSmoothDir = found[k].vecDirection;
		st.vecCachedWorldDir = found[k].vecDirection;
		st.iCachedLightIndex = found[k].iLightIndex;
		st.flFade = bFirstFrame ? 1.0f : 0.05f;
		st.flSmoothStrength = ( k == 0 ) ? 0.95f : 0.60f;
		st.flSmoothFloorLin = ( k == 0 ) ? 0.20f : 0.40f;
		st.bActive = true;
		st.bWorldValid = false;
		st.bDynValid = false;
		slotTargetRank[bestSlot] = k;
		bFoundAssigned[k] = true;
	}

	// 3. Advance temporal fade-in/fade-out, smoothly damp direction & strength, emit render views
	const float flDamp = clamp( dt * 6.0f, 0.0f, 1.0f );
	for ( int s = 0; s < FORWARDPLUS_MAX_LAMPS; ++s )
	{
		LocalLampShadowState_t &st = s_Lamps[s];
		if ( !st.bActive )
			continue;

		if ( slotTargetRank[s] >= 0 )
		{
			const int k = slotTargetRank[s];
			st.lamp = found[k];

			if ( dt > 0.0f )
			{
				st.flFade = Min( 1.0f, st.flFade + dt / 0.25f );
				const float flTargetStr = ( k == 0 ) ? 0.95f : 0.60f;
				const float flTargetFloor = ( k == 0 ) ? 0.20f : 0.40f;
				st.flSmoothStrength += ( flTargetStr - st.flSmoothStrength ) * flDamp;
				st.flSmoothFloorLin += ( flTargetFloor - st.flSmoothFloorLin ) * flDamp;

				if ( found[k].bIsSpot )
				{
					st.vecSmoothDir = found[k].vecDirection;
				}
				else
				{
					st.vecSmoothDir = st.vecSmoothDir * ( 1.0f - flDamp ) + found[k].vecDirection * flDamp;
					if ( st.vecSmoothDir.LengthSqr() > 1e-4f )
						VectorNormalize( st.vecSmoothDir );
					else
						st.vecSmoothDir = found[k].vecDirection;
				}
			}
			st.lamp.vecDirection = st.vecSmoothDir;
		}
		else
		{
			// Gracefully fade out leaving lamp over 0.40s instead of popping!
			if ( dt > 0.0f )
				st.flFade = Max( 0.0f, st.flFade - dt / 0.40f );

			if ( st.flFade <= 0.001f )
			{
				st.bActive = false;
				st.iCachedLightIndex = -1;
				st.bWorldValid = false;
				st.bDynValid = false;
				continue;
			}
		}

		const bool bDirStable = st.bWorldValid && ( DotProduct( st.vecCachedWorldDir, st.vecSmoothDir ) > 0.992f );
		const bool bUpdateWorld = !bDirStable;
		if ( bUpdateWorld )
		{
			st.vecCachedWorldDir = st.vecSmoothDir;
			st.bWorldValid = false;
		}
		st.bDynValid = false;

		QAngle angLamp;
		VectorAngles( st.vecSmoothDir, angLamp );

		outLamps[s].vecOrigin = st.lamp.vecOrigin;
		outLamps[s].angLamp = angLamp;
		outLamps[s].flFovDeg = st.lamp.flFovDeg;
		outLamps[s].flZNear = 6.0f;
		outLamps[s].flZFar = st.lamp.flRadius;
		outLamps[s].nResolution = kLampShadowRes;
		outLamps[s].bUpdateWorld = bUpdateWorld;
		outLamps[s].bActive = true;
		++s_nActiveLamps;
	}

	return s_nActiveLamps;
}

void ForwardPlus_RecordLampMatrix( int iLamp, bool bWorld, const VMatrix &matView, const VMatrix &matProj )
{
	if ( iLamp < 0 || iLamp >= FORWARDPLUS_MAX_LAMPS )
		return;

	VMatrix matClip;
	MatrixMultiply( matProj, matView, matClip );

	const float flHalfTexel = 0.5f / (float)kLampShadowRes;
	const float flOffset = 0.5f + flHalfTexel;

	LocalLampShadowState_t &st = s_Lamps[iLamp];
	for ( int c = 0; c < 4; ++c )
	{
		st.matVP[0][c] =  0.5f * matClip[0][c] + flOffset * matClip[3][c];
		st.matVP[1][c] = -0.5f * matClip[1][c] + flOffset * matClip[3][c];
		st.matVP[2][c] =         matClip[2][c];
		st.matVP[3][c] =         matClip[3][c];
	}

	if ( bWorld )
		st.bWorldValid = true;
	else
		st.bDynValid = true;
}

void ForwardPlus_ApplyLampsFullscreen( const CViewSetup &mainView )
{
	if ( !ForwardPlus_HasActiveLocalLamps() )
		return;

	EnsureCSMMaterials();
	ITexture *pDepthRT = ForwardPlus_GetSceneDepthTexture();
	if ( !pDepthRT )
		return;

	CMatRenderContextPtr pRenderContext( materials );

	VMatrix matProj;
	pRenderContext->GetMatrix( MATERIAL_PROJECTION, &matProj );

	float flTanHalfFovX = 1.0f;
	float flTanHalfFovY = 1.0f;
	if ( fabsf( matProj[0][0] ) > 1e-5f )
		flTanHalfFovX = 1.0f / fabsf( matProj[0][0] );
	if ( fabsf( matProj[1][1] ) > 1e-5f )
		flTanHalfFovY = 1.0f / fabsf( matProj[1][1] );

	Vector camFwd, camRight, camUp;
	AngleVectors( mainView.angles, &camFwd, &camRight, &camUp );
	const Vector vecRightTan = camRight * flTanHalfFovX;
	const Vector vecUpTan = camUp * flTanHalfFovY;

	const int rtW = Max( pDepthRT->GetActualWidth(), 1 );
	const int rtH = Max( pDepthRT->GetActualHeight(), 1 );
	const float invW = 1.0f / (float)rtW;
	const float invH = 1.0f / (float)rtH;
	const float invLampRes = 1.0f / (float)kLampShadowRes;

	const float uvMinX = (float)mainView.x * invW;
	const float uvMinY = (float)mainView.y * invH;
	const float uvSizeX = (float)mainView.width * invW;
	const float uvSizeY = (float)mainView.height * invH;

	const bool bLinearFloatRT = g_pMaterialSystemHardwareConfig
		&& ( g_pMaterialSystemHardwareConfig->GetHDRType() == HDR_TYPE_FLOAT );
	const float flGammaExp = bLinearFloatRT ? 1.0f : ( 1.0f / 2.2f );
	static const float kDepthWriteFarPlane = 4000.0f;

	for ( int i = 0; i < FORWARDPLUS_MAX_LAMPS; ++i )
	{
		const LocalLampShadowState_t &st = s_Lamps[i];
		if ( !st.bActive || !st.bWorldValid || !st.bDynValid || st.flFade <= 0.002f )
			continue;

		IMaterial *pMat = s_pMatLampShadow[i];
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;

		const float flSmoothFade = st.flFade * st.flFade * ( 3.0f - 2.0f * st.flFade );
		const float flStrength = st.flSmoothStrength * flSmoothFade;
		const float flFloorLin = st.flSmoothFloorLin;

		SetMatVec4( pMat, "$camorigin",    mainView.origin.x, mainView.origin.y, mainView.origin.z, kDepthWriteFarPlane );
		SetMatVec4( pMat, "$camforward",   camFwd.x, camFwd.y, camFwd.z, flStrength );
		SetMatVec4( pMat, "$camright",     vecRightTan.x, vecRightTan.y, vecRightTan.z, invLampRes );
		SetMatVec4( pMat, "$camup",        vecUpTan.x, vecUpTan.y, vecUpTan.z, 0.0f );
		SetMatVec4( pMat, "$screentexel",  invW, invH, 0.0f, 0.0f );
		SetMatVec4( pMat, "$viewrect",     uvMinX, uvMinY, uvSizeX, uvSizeY );
		SetMatVec4( pMat, "$lamppos",      st.lamp.vecOrigin.x, st.lamp.vecOrigin.y, st.lamp.vecOrigin.z, st.lamp.flRadius );
		SetMatVec4( pMat, "$lampdir",      st.lamp.vecDirection.x, st.lamp.vecDirection.y, st.lamp.vecDirection.z, st.lamp.flOuterCos );
		SetMatVec4( pMat, "$lampcolor",    st.lamp.vecIntensity.x, st.lamp.vecIntensity.y, st.lamp.vecIntensity.z, st.lamp.flInnerCos );
		SetMatVec4( pMat, "$shadowparams", 0.00035f, 0.55f, flFloorLin, flGammaExp );

		SetMatVec4Array( pMat, "$mlamp0", st.matVP[0] );
		SetMatVec4Array( pMat, "$mlamp1", st.matVP[1] );
		SetMatVec4Array( pMat, "$mlamp2", st.matVP[2] );
		SetMatVec4Array( pMat, "$mlamp3", st.matVP[3] );

		pRenderContext->DrawScreenSpaceRectangle(
			pMat,
			mainView.x, mainView.y, mainView.width, mainView.height,
			(float)mainView.x, (float)mainView.y,
			(float)( mainView.x + mainView.width - 1 ), (float)( mainView.y + mainView.height - 1 ),
			rtW, rtH );
	}
}

IMaterial *ForwardPlus_PrepareLampModelMaterial( int iSlot, bool bIsViewModel, Vector &outLampPos, float &outLampRadius )
{
	if ( iSlot < 0 || iSlot >= FORWARDPLUS_MAX_LAMPS || !ForwardPlus_HasActiveLocalLamps() )
		return NULL;

	const LocalLampShadowState_t &st = s_Lamps[iSlot];
	if ( !st.bActive || !st.bWorldValid || !st.bDynValid || st.flFade <= 0.005f )
		return NULL;

	EnsureCSMMaterials();
	IMaterial *pMat = s_pMatLampModel[iSlot];
	if ( !pMat || IsErrorMaterial( pMat ) )
		return NULL;

	const bool bLinearFloatRT = g_pMaterialSystemHardwareConfig
		&& ( g_pMaterialSystemHardwareConfig->GetHDRType() == HDR_TYPE_FLOAT );
	const float flGammaExp = bLinearFloatRT ? 1.0f : ( 1.0f / 2.2f );
	const float invLampRes = 1.0f / (float)kLampShadowRes;

	const float flSmoothFade = st.flFade * st.flFade * ( 3.0f - 2.0f * st.flFade );
	const float flStrength = st.flSmoothStrength * flSmoothFade;
	const float flFloorLin = st.flSmoothFloorLin;

	SetMatVec4( pMat, "$lamppos",      st.lamp.vecOrigin.x, st.lamp.vecOrigin.y, st.lamp.vecOrigin.z, st.lamp.flRadius );
	SetMatVec4( pMat, "$lampdir",      st.lamp.vecDirection.x, st.lamp.vecDirection.y, st.lamp.vecDirection.z, st.lamp.flOuterCos );
	SetMatVec4( pMat, "$lampcolor",    st.lamp.vecIntensity.x, st.lamp.vecIntensity.y, st.lamp.vecIntensity.z, st.lamp.flInnerCos );
	SetMatVec4( pMat, "$shadowparams", 0.00035f, 0.55f, flFloorLin, flGammaExp );
	SetMatVec4( pMat, "$miscparams",   invLampRes, flStrength, bIsViewModel ? 0.0f : 1.0f, 0.0f );

	SetMatVec4Array( pMat, "$mlamp0", st.matVP[0] );
	SetMatVec4Array( pMat, "$mlamp1", st.matVP[1] );
	SetMatVec4Array( pMat, "$mlamp2", st.matVP[2] );
	SetMatVec4Array( pMat, "$mlamp3", st.matVP[3] );

	outLampPos = st.lamp.vecOrigin;
	outLampRadius = st.lamp.flRadius;
	return pMat;
}

static void SyncForwardPlusShadowSystem()
{
	if ( g_pClientShadowMgr )
	{
		g_pClientShadowMgr->SetShadowFromWorldLightsEnabled( ForwardPlus_IsDynamicShadowsEnabled() );
	}

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( pPlayer )
	{
		pPlayer->DestroyShadow();
		pPlayer->CreateShadow();
	}

	s_bForceCSMWorldRebuild = true;
	s_bShadowStateDirty = false;
}

// ---------------------------------------------------------------------------
// Parallax-Corrected Cubemaps data structures & helpers
// ---------------------------------------------------------------------------
struct PCC_CubemapBox_t
{
	int ix, iy, iz;
	Vector vecOrigin;
	Vector vecBoxMin;
	Vector vecBoxMax;
	float obb1[4];
	float obb2[4];
	float obb3[4];
	bool bOutdoor;
};

struct PCC_MaterialEntry_t
{
	IMaterial *pMaterial;
	KeyValues *pStockKV;		// Snapshot of original stock VMT params (non-NULL when dynamically upgraded from stock shader)
	char szSDKShader[48];		// Target SDK_* shader name (e.g. "SDK_LightmappedGeneric")
	int iCubemapIndex;			// -1 if Hammer-authored only
	bool bAuthoredParallax;		// true if VMT already had $envmapparallax 1
	bool bNativeSDKShader;		// true if VMT natively loaded as SDK_* shader
	bool bCurrentlyUpgraded;	// true if stock material is currently switched to SDK_*
};

static CUtlVector< PCC_CubemapBox_t > s_Cubemaps;
static CUtlVector< PCC_MaterialEntry_t > s_PCCMaterials;

static void ClearPCCData()
{
	for ( int i = 0; i < s_PCCMaterials.Count(); ++i )
	{
		if ( s_PCCMaterials[i].pStockKV )
		{
			s_PCCMaterials[i].pStockKV->deleteThis();
			s_PCCMaterials[i].pStockKV = NULL;
		}
	}
	s_Cubemaps.Purge();
	s_PCCMaterials.Purge();
	s_bPCCApplied = false;
}

static bool MapStockShaderToSDK( const char *pszShaderName, char *pszOutBase, size_t nBaseSize, char *pszOutSDK, size_t nSDKSize )
{
	if ( !pszShaderName || !pszShaderName[0] )
		return false;

	if ( !Q_strnicmp( pszShaderName, "LightmappedGeneric", 18 ) )
	{
		Q_strncpy( pszOutBase, "LightmappedGeneric", nBaseSize );
		Q_strncpy( pszOutSDK, "SDK_LightmappedGeneric", nSDKSize );
		return true;
	}
	if ( !Q_strnicmp( pszShaderName, "WorldVertexTransition", 21 ) )
	{
		Q_strncpy( pszOutBase, "WorldVertexTransition", nBaseSize );
		Q_strncpy( pszOutSDK, "SDK_WorldVertexTransition", nSDKSize );
		return true;
	}
	if ( !Q_strnicmp( pszShaderName, "ShatteredGlass", 14 ) )
	{
		Q_strncpy( pszOutBase, "ShatteredGlass", nBaseSize );
		Q_strncpy( pszOutSDK, "SDK_ShatteredGlass", nSDKSize );
		return true;
	}
	return false;
}

static bool ShouldSkipParamForSnapshot( const char *pszName )
{
	if ( !pszName || !pszName[0] )
		return true;

	return !Q_stricmp( pszName, "$flags" )
		|| !Q_stricmp( pszName, "$flags_defined" )
		|| !Q_stricmp( pszName, "$flags2" )
		|| !Q_stricmp( pszName, "$flags_defined2" )
		|| !Q_stricmp( pszName, "$envmapparallax" )
		|| !Q_stricmp( pszName, "$envmapparallaxobb1" )
		|| !Q_stricmp( pszName, "$envmapparallaxobb2" )
		|| !Q_stricmp( pszName, "$envmapparallaxobb3" )
		|| !Q_stricmp( pszName, "$envmaporigin" )
		|| !Q_stricmp( pszName, "$flashlighttexture" )
		|| !Q_stricmp( pszName, "$flashlighttextureframe" )
		|| !Q_stricmp( pszName, "$fbtexture" )
		|| !Q_stricmp( pszName, "$lightmap" );
}

static KeyValues *BuildMaterialKeyValuesSnapshot( IMaterial *pMat, const char *pszShaderName )
{
	KeyValues *pKV = new KeyValues( pszShaderName );

	IMaterialVar **ppVars = pMat->GetShaderParams();
	const int nVars = pMat->ShaderParamCount();
	for ( int i = 0; i < nVars; ++i )
	{
		IMaterialVar *pVar = ppVars[i];
		if ( !pVar || !pVar->IsDefined() )
			continue;

		const char *pszName = pVar->GetName();
		if ( ShouldSkipParamForSnapshot( pszName ) )
			continue;

		switch ( pVar->GetType() )
		{
			case MATERIAL_VAR_TYPE_TEXTURE:
			{
				ITexture *pTex = pVar->GetTextureValue();
				if ( pTex && pTex->GetName() && pTex->GetName()[0] )
					pKV->SetString( pszName, pTex->GetName() );
				break;
			}
			case MATERIAL_VAR_TYPE_STRING:
			{
				const char *pszVal = pVar->GetStringValue();
				if ( pszVal && pszVal[0] )
					pKV->SetString( pszName, pszVal );
				break;
			}
			case MATERIAL_VAR_TYPE_INT:
				pKV->SetInt( pszName, pVar->GetIntValue() );
				break;
			case MATERIAL_VAR_TYPE_FLOAT:
				pKV->SetFloat( pszName, pVar->GetFloatValue() );
				break;
			case MATERIAL_VAR_TYPE_VECTOR:
			{
				const int nComps = clamp( pVar->VectorSize(), 1, 4 );
				const float *v = pVar->GetVecValue();
				char szVec[128];
				if ( nComps == 2 )
					Q_snprintf( szVec, sizeof( szVec ), "[%.6g %.6g]", v[0], v[1] );
				else if ( nComps == 3 )
					Q_snprintf( szVec, sizeof( szVec ), "[%.6g %.6g %.6g]", v[0], v[1], v[2] );
				else if ( nComps == 4 )
					Q_snprintf( szVec, sizeof( szVec ), "[%.6g %.6g %.6g %.6g]", v[0], v[1], v[2], v[3] );
				else
					Q_snprintf( szVec, sizeof( szVec ), "%.6g", v[0] );
				pKV->SetString( pszName, szVec );
				break;
			}
			default:
				break;
		}
	}

	// Explicitly preserve VMT boolean flags that live in $flags
	struct FlagMapping_t { MaterialVarFlags_t flag; const char *pszKey; };
	static const FlagMapping_t s_FlagMap[] =
	{
		{ MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK, "$normalmapalphaenvmapmask" },
		{ MATERIAL_VAR_BASEALPHAENVMAPMASK,      "$basealphaenvmapmask" },
		{ MATERIAL_VAR_TRANSLUCENT,              "$translucent" },
		{ MATERIAL_VAR_ALPHATEST,                "$alphatest" },
		{ MATERIAL_VAR_NOCULL,                   "$nocull" },
		{ MATERIAL_VAR_SELFILLUM,                "$selfillum" },
		{ MATERIAL_VAR_ADDITIVE,                 "$additive" },
		{ MATERIAL_VAR_VERTEXCOLOR,              "$vertexcolor" },
		{ MATERIAL_VAR_VERTEXALPHA,              "$vertexalpha" },
		{ MATERIAL_VAR_DECAL,                    "$decal" },
		{ MATERIAL_VAR_NOFOG,                    "$nofog" },
		{ MATERIAL_VAR_IGNOREZ,                  "$ignorez" },
		{ MATERIAL_VAR_SUPPRESS_DECALS,          "$nodecal" },
		{ MATERIAL_VAR_ALLOWALPHATOCOVERAGE,     "$allowalphatocoverage" },
	};
	for ( int f = 0; f < ARRAYSIZE( s_FlagMap ); ++f )
	{
		if ( pMat->GetMaterialVarFlag( s_FlagMap[f].flag ) )
			pKV->SetInt( s_FlagMap[f].pszKey, 1 );
	}

	return pKV;
}

static bool HasNonIdentityTextureTransform( IMaterial *pMat )
{
	static const char *s_pszTransforms[] = { "$basetexturetransform", "$bumptransform", "$detailtexturetransform", "$envmapmasktransform" };
	for ( int i = 0; i < ARRAYSIZE( s_pszTransforms ); ++i )
	{
		bool bFound = false;
		IMaterialVar *pVar = pMat->FindVar( s_pszTransforms[i], &bFound, false );
		if ( bFound && pVar && pVar->IsDefined() && pVar->GetType() == MATERIAL_VAR_TYPE_MATRIX && !pVar->MatrixIsIdentity() )
			return true;
	}
	return false;
}

// Parses a cubemap world origin from Source's patched $envmap naming convention:
//   "maps/<mapname>/c-3996_-810_137" or "maps/<mapname>/c-3996_-810_137.hdr"
static bool ParseCubemapOriginFromEnvmap( const char *pszEnvmap, int &outX, int &outY, int &outZ )
{
	if ( !pszEnvmap || !pszEnvmap[0] )
		return false;

	// Locate the filename after the last slash
	const char *pSlash = strrchr( pszEnvmap, '/' );
	const char *pBack = strrchr( pszEnvmap, '\\' );
	const char *pName = ( pBack && ( !pSlash || pBack > pSlash ) ) ? ( pBack + 1 ) : ( pSlash ? pSlash + 1 : pszEnvmap );

	if ( pName[0] != 'c' && pName[0] != 'C' )
		return false;

	const char *p = pName + 1;
	char *pEnd = NULL;

	long lx = strtol( p, &pEnd, 10 );
	if ( pEnd == p || *pEnd != '_' )
		return false;
	p = pEnd + 1;

	long ly = strtol( p, &pEnd, 10 );
	if ( pEnd == p || *pEnd != '_' )
		return false;
	p = pEnd + 1;

	long lz = strtol( p, &pEnd, 10 );
	if ( pEnd == p )
		return false;

	// Must end at string terminator or extension (.hdr / .vtf)
	if ( *pEnd != '\0' && *pEnd != '.' )
		return false;

	outX = (int)lx;
	outY = (int)ly;
	outZ = (int)lz;
	return true;
}

static void SortFloats( float *pVals, int nCount )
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

// Measures the enclosing room AABB around a cubemap origin using a 3x3 grid of
// world-brush traces along each of the 6 cardinal directions.
static void MeasureCubemapRoomAABB( const Vector &vecOrigin, Vector &vecBoxMin, Vector &vecBoxMax, bool &bOutOutdoor )
{
	const float flMaxDist = r_forwardplus_pcc_maxdist.GetFloat();
	const float flPad = r_forwardplus_pcc_pad.GetFloat();

	static const Vector s_Dirs[6] =
	{
		Vector(  1.0f,  0.0f,  0.0f ),
		Vector( -1.0f,  0.0f,  0.0f ),
		Vector(  0.0f,  1.0f,  0.0f ),
		Vector(  0.0f, -1.0f,  0.0f ),
		Vector(  0.0f,  0.0f,  1.0f ),
		Vector(  0.0f,  0.0f, -1.0f ),
	};
	static const Vector s_AxisU[6] =
	{
		Vector( 0.0f, 1.0f, 0.0f ), Vector( 0.0f, 1.0f, 0.0f ),
		Vector( 1.0f, 0.0f, 0.0f ), Vector( 1.0f, 0.0f, 0.0f ),
		Vector( 1.0f, 0.0f, 0.0f ), Vector( 1.0f, 0.0f, 0.0f ),
	};
	static const Vector s_AxisV[6] =
	{
		Vector( 0.0f, 0.0f, 1.0f ), Vector( 0.0f, 0.0f, 1.0f ),
		Vector( 0.0f, 0.0f, 1.0f ), Vector( 0.0f, 0.0f, 1.0f ),
		Vector( 0.0f, 1.0f, 0.0f ), Vector( 0.0f, 1.0f, 0.0f ),
	};
	static const float s_GridOffsets[3] = { -28.0f, 0.0f, 28.0f };

	CTraceFilterWorldOnly worldFilter;
	float flFaceDist[6];
	int nOutdoorFaces = 0;

	for ( int f = 0; f < 6; ++f )
	{
		const Vector &dir = s_Dirs[f];
		const Vector &u = s_AxisU[f];
		const Vector &v = s_AxisV[f];

		float dists[9];
		int nDists = 0;
		int nSkyHits = 0;

		for ( int iu = 0; iu < 3; ++iu )
		{
			for ( int iv = 0; iv < 3; ++iv )
			{
				Vector vecStart = vecOrigin;
				const float du = s_GridOffsets[iu];
				const float dv = s_GridOffsets[iv];

				if ( du != 0.0f || dv != 0.0f )
				{
					Vector vecTarget = vecOrigin + u * du + v * dv;
					Ray_t offsetRay;
					offsetRay.Init( vecOrigin, vecTarget );
					trace_t trOff;
					enginetrace->TraceRay( offsetRay, MASK_SOLID_BRUSHONLY, &worldFilter, &trOff );
					if ( trOff.startsolid )
					{
						vecStart = vecOrigin;
					}
					else if ( trOff.DidHit() )
					{
						// Back off slightly from the side wall so the main ray doesn't start inside solid
						Vector vecDelta = trOff.endpos - vecOrigin;
						const float flLen = vecDelta.Length();
						if ( flLen > 4.0f )
							vecStart = vecOrigin + vecDelta * ( ( flLen - 2.0f ) / flLen );
						else
							vecStart = vecOrigin;
					}
					else
					{
						vecStart = vecTarget;
					}
				}

				Ray_t ray;
				ray.Init( vecStart, vecStart + dir * flMaxDist );
				trace_t tr;
				enginetrace->TraceRay( ray, MASK_SOLID_BRUSHONLY, &worldFilter, &tr );

				float d = flMaxDist;
				if ( tr.startsolid )
				{
					d = 32.0f;
				}
				else if ( !tr.DidHit() )
				{
					d = flMaxDist;
					++nSkyHits;
				}
				else if ( ( tr.surface.flags & SURF_SKY ) != 0 )
				{
					d = Max( DotProduct( tr.endpos - vecOrigin, dir ), 1024.0f );
					++nSkyHits;
				}
				else
				{
					d = DotProduct( tr.endpos - vecOrigin, dir );
				}

				dists[nDists++] = clamp( d, 16.0f, flMaxDist );
			}
		}

		SortFloats( dists, nDists );

		// Upper-median (67th percentile) ignores narrow columns/trims while resisting
		// 1-2 rays escaping through a doorway or window.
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

static void ComputeOBBMatrixFromAABB( const Vector &vecBoxMin, const Vector &vecBoxMax, float obb1[4], float obb2[4], float obb3[4] )
{
	Vector vecSize = vecBoxMax - vecBoxMin;
	vecSize.x = Max( vecSize.x, 32.0f );
	vecSize.y = Max( vecSize.y, 32.0f );
	vecSize.z = Max( vecSize.z, 32.0f );

	const float invX = 1.0f / vecSize.x;
	const float invY = 1.0f / vecSize.y;
	const float invZ = 1.0f / vecSize.z;

	obb1[0] = invX; obb1[1] = 0.0f; obb1[2] = 0.0f; obb1[3] = -vecBoxMin.x * invX;
	obb2[0] = 0.0f; obb2[1] = invY; obb2[2] = 0.0f; obb2[3] = -vecBoxMin.y * invY;
	obb3[0] = 0.0f; obb3[1] = 0.0f; obb3[2] = invZ; obb3[3] = -vecBoxMin.z * invZ;
}

static int FindOrAddCubemap( int ix, int iy, int iz )
{
	for ( int i = 0; i < s_Cubemaps.Count(); ++i )
	{
		const PCC_CubemapBox_t &c = s_Cubemaps[i];
		if ( c.ix == ix && c.iy == iy && c.iz == iz )
			return i;
	}

	PCC_CubemapBox_t box;
	box.ix = ix;
	box.iy = iy;
	box.iz = iz;
	box.vecOrigin = Vector( (float)ix, (float)iy, (float)iz );
	MeasureCubemapRoomAABB( box.vecOrigin, box.vecBoxMin, box.vecBoxMax, box.bOutdoor );
	ComputeOBBMatrixFromAABB( box.vecBoxMin, box.vecBoxMax, box.obb1, box.obb2, box.obb3 );

	return s_Cubemaps.AddToTail( box );
}

static void ScanMapCubemapMaterials()
{
	ClearPCCData();

	if ( !materials || !enginetrace )
		return;

	int nAuthored = 0;
	int nStockUpgradeable = 0;
	for ( MaterialHandle_t h = materials->FirstMaterial(); h != materials->InvalidMaterial(); h = materials->NextMaterial( h ) )
	{
		IMaterial *pMat = materials->GetMaterial( h );
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;

		bool bHasEnvmap = false;
		IMaterialVar *pEnvmapVar = pMat->FindVar( "$envmap", &bHasEnvmap, false );
		if ( !bHasEnvmap || !pEnvmapVar || !pEnvmapVar->IsDefined() )
			continue;

		bool bHasParallax = false;
		IMaterialVar *pParallaxVar = pMat->FindVar( "$envmapparallax", &bHasParallax, false );

		char szBaseShader[48] = "";
		char szSDKShader[48] = "";
		const bool bNativeSDK = ( bHasParallax && pParallaxVar != NULL );
		if ( !bNativeSDK )
		{
			if ( pMat->HasProxy() || HasNonIdentityTextureTransform( pMat ) )
				continue;
			if ( !MapStockShaderToSDK( pMat->GetShaderName(), szBaseShader, sizeof( szBaseShader ), szSDKShader, sizeof( szSDKShader ) ) )
				continue;
		}

		// Preserve Hammer-authored parallax_obb materials without overwriting their OBB
		if ( bNativeSDK && pParallaxVar->GetIntValue() > 0 )
		{
			PCC_MaterialEntry_t entry;
			entry.pMaterial = pMat;
			entry.pStockKV = NULL;
			entry.szSDKShader[0] = '\0';
			entry.iCubemapIndex = -1;
			entry.bAuthoredParallax = true;
			entry.bNativeSDKShader = true;
			entry.bCurrentlyUpgraded = false;
			s_PCCMaterials.AddToTail( entry );
			++nAuthored;
			continue;
		}

		// Parse cubemap world coordinates from the patched $envmap texture path
		const char *pszEnvmap = NULL;
		if ( pEnvmapVar->GetType() == MATERIAL_VAR_TYPE_STRING )
		{
			pszEnvmap = pEnvmapVar->GetStringValue();
		}
		else if ( pEnvmapVar->GetType() == MATERIAL_VAR_TYPE_TEXTURE )
		{
			ITexture *pTex = pEnvmapVar->GetTextureValue();
			if ( pTex )
				pszEnvmap = pTex->GetName();
		}

		int cx = 0, cy = 0, cz = 0;
		if ( !ParseCubemapOriginFromEnvmap( pszEnvmap, cx, cy, cz ) )
			continue;

		const int iCube = FindOrAddCubemap( cx, cy, cz );
		PCC_MaterialEntry_t entry;
		entry.pMaterial = pMat;
		entry.pStockKV = bNativeSDK ? NULL : BuildMaterialKeyValuesSnapshot( pMat, szBaseShader );
		Q_strncpy( entry.szSDKShader, szSDKShader, sizeof( entry.szSDKShader ) );
		entry.iCubemapIndex = iCube;
		entry.bAuthoredParallax = false;
		entry.bNativeSDKShader = bNativeSDK;
		entry.bCurrentlyUpgraded = false;
		s_PCCMaterials.AddToTail( entry );
		if ( !bNativeSDK )
			++nStockUpgradeable;
	}

	Msg( "[HL2RPM Forward+] PCC scan: %d cubemaps, %d materials (%d stock upgradeable, %d Hammer-authored)\n",
		s_Cubemaps.Count(), s_PCCMaterials.Count(), nStockUpgradeable, nAuthored );
}

static void ApplyPCCState( bool bEnable )
{
	if ( !materials )
		return;

	ConVarRef matSpecular( "mat_specular" );
	const bool bEffectiveEnable = bEnable && ( !matSpecular.IsValid() || matSpecular.GetBool() );

	int nUpdated = 0;
	for ( int i = 0; i < s_PCCMaterials.Count(); ++i )
	{
		PCC_MaterialEntry_t &entry = s_PCCMaterials[i];
		IMaterial *pMat = entry.pMaterial;
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;

		if ( !entry.bNativeSDKShader )
		{
			if ( !entry.pStockKV )
				continue;

			if ( bEffectiveEnable )
			{
				if ( entry.iCubemapIndex < 0 || entry.iCubemapIndex >= s_Cubemaps.Count() )
					continue;

				const PCC_CubemapBox_t &cube = s_Cubemaps[ entry.iCubemapIndex ];
				KeyValues *pKV = entry.pStockKV->MakeCopy();
				pKV->SetName( entry.szSDKShader );
				pKV->SetInt( "$envmapparallax", 1 );
				pKV->SetString( "$envmaporigin", VarArgs( "[%.6g %.6g %.6g]", cube.vecOrigin.x, cube.vecOrigin.y, cube.vecOrigin.z ) );
				pKV->SetString( "$envmapparallaxobb1", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb1[0], cube.obb1[1], cube.obb1[2], cube.obb1[3] ) );
				pKV->SetString( "$envmapparallaxobb2", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb2[0], cube.obb2[1], cube.obb2[2], cube.obb2[3] ) );
				pKV->SetString( "$envmapparallaxobb3", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb3[0], cube.obb3[1], cube.obb3[2], cube.obb3[3] ) );
				pMat->SetShaderAndParams( pKV );
				pKV->deleteThis();
				entry.bCurrentlyUpgraded = true;
				++nUpdated;
			}
			else if ( entry.bCurrentlyUpgraded )
			{
				KeyValues *pKV = entry.pStockKV->MakeCopy();
				pMat->SetShaderAndParams( pKV );
				pKV->deleteThis();
				entry.bCurrentlyUpgraded = false;
				++nUpdated;
			}
			continue;
		}

		bool bFound = false;
		IMaterialVar *pParallaxVar = pMat->FindVar( "$envmapparallax", &bFound, false );
		if ( !bFound || !pParallaxVar )
			continue;

		if ( bEffectiveEnable && !entry.bAuthoredParallax && entry.iCubemapIndex >= 0 && entry.iCubemapIndex < s_Cubemaps.Count() )
		{
			const PCC_CubemapBox_t &cube = s_Cubemaps[ entry.iCubemapIndex ];

			IMaterialVar *pOriginVar = pMat->FindVar( "$envmaporigin", &bFound, false );
			if ( bFound && pOriginVar )
				pOriginVar->SetVecValue( cube.vecOrigin.x, cube.vecOrigin.y, cube.vecOrigin.z );

			IMaterialVar *pObb1 = pMat->FindVar( "$envmapparallaxobb1", &bFound, false );
			if ( bFound && pObb1 )
				pObb1->SetVecValue( cube.obb1, 4 );

			IMaterialVar *pObb2 = pMat->FindVar( "$envmapparallaxobb2", &bFound, false );
			if ( bFound && pObb2 )
				pObb2->SetVecValue( cube.obb2, 4 );

			IMaterialVar *pObb3 = pMat->FindVar( "$envmapparallaxobb3", &bFound, false );
			if ( bFound && pObb3 )
				pObb3->SetVecValue( cube.obb3, 4 );
		}

		const int iDesired = bEffectiveEnable ? 1 : 0;
		const bool bWasEnabled = ( pParallaxVar->GetIntValue() > 0 );
		if ( bWasEnabled != ( iDesired != 0 ) )
		{
			pParallaxVar->SetIntValue( iDesired );
			pMat->RefreshPreservingMaterialVars();
			++nUpdated;
		}
		else if ( bEffectiveEnable && !entry.bAuthoredParallax )
		{
			// Refresh semi-static constants if bounds were rebuilt while already enabled
			pMat->RefreshPreservingMaterialVars();
			++nUpdated;
		}
	}

	s_bPCCApplied = bEffectiveEnable;
	s_bPCCStateDirty = false;

	if ( nUpdated > 0 )
	{
		Msg( "[HL2RPM Forward+] Parallax-Corrected Cubemaps %s (%d materials refreshed)\n",
			bEffectiveEnable ? "ENABLED" : "DISABLED", nUpdated );
	}
}

static void DrawPCCDebugOverlay()
{
	const int iMode = r_forwardplus_pcc_debug.GetInt();
	if ( iMode <= 0 || !debugoverlay || s_Cubemaps.Count() == 0 )
		return;

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return;

	const Vector vecEye = pPlayer->EyePosition();

	if ( iMode == 1 )
	{
		int iBest = -1;
		float flBestDistSqr = FLT_MAX;
		for ( int i = 0; i < s_Cubemaps.Count(); ++i )
		{
			const float d2 = vecEye.DistToSqr( s_Cubemaps[i].vecOrigin );
			if ( d2 < flBestDistSqr )
			{
				flBestDistSqr = d2;
				iBest = i;
			}
		}
		if ( iBest >= 0 )
		{
			const PCC_CubemapBox_t &c = s_Cubemaps[iBest];
			const Vector vecMins = c.vecBoxMin - c.vecOrigin;
			const Vector vecMaxs = c.vecBoxMax - c.vecOrigin;
			const int r = c.bOutdoor ? 80 : 0;
			const int g = c.bOutdoor ? 200 : 255;
			const int b = c.bOutdoor ? 255 : 140;
			debugoverlay->AddBoxOverlay( c.vecOrigin, vecMins, vecMaxs, vec3_angle, r, g, b, 24, 0.0f );
			debugoverlay->AddBoxOverlay( c.vecOrigin, Vector( -6, -6, -6 ), Vector( 6, 6, 6 ), vec3_angle, 255, 220, 40, 200, 0.0f );
		}
	}
	else
	{
		for ( int i = 0; i < s_Cubemaps.Count(); ++i )
		{
			const PCC_CubemapBox_t &c = s_Cubemaps[i];
			if ( vecEye.DistToSqr( c.vecOrigin ) > 1500.0f * 1500.0f )
				continue;
			const Vector vecMins = c.vecBoxMin - c.vecOrigin;
			const Vector vecMaxs = c.vecBoxMax - c.vecOrigin;
			debugoverlay->AddBoxOverlay( c.vecOrigin, vecMins, vecMaxs, vec3_angle, 0, 220, 160, 16, 0.0f );
			debugoverlay->AddBoxOverlay( c.vecOrigin, Vector( -4, -4, -4 ), Vector( 4, 4, 4 ), vec3_angle, 255, 220, 40, 180, 0.0f );
		}
	}
}

CON_COMMAND( r_forwardplus_pcc_rebuild, "Forward+: re-scan cubemaps and rebuild Parallax-Corrected Cubemap room bounds" )
{
	if ( !engine->IsInGame() )
	{
		Msg( "[HL2RPM Forward+] Not in a map.\n" );
		return;
	}
	ScanMapCubemapMaterials();
	ApplyPCCState( ForwardPlus_IsPCCEnabled() );
}

CON_COMMAND( r_forwardplus_pcc_info, "Forward+: print nearest cubemap PCC room bounds and active state" )
{
	Msg( "[HL2RPM Forward+] mode=%s, pcc=%d (applied=%d), cubemaps=%d, materials=%d\n",
		ForwardPlus_IsEnabled() ? "Forward+" : "Forward",
		r_forwardplus_pcc.GetInt(),
		s_bPCCApplied ? 1 : 0,
		s_Cubemaps.Count(),
		s_PCCMaterials.Count() );

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || s_Cubemaps.Count() == 0 )
		return;

	const Vector vecEye = pPlayer->EyePosition();
	int iBest = -1;
	float flBestDistSqr = FLT_MAX;
	for ( int i = 0; i < s_Cubemaps.Count(); ++i )
	{
		const float d2 = vecEye.DistToSqr( s_Cubemaps[i].vecOrigin );
		if ( d2 < flBestDistSqr )
		{
			flBestDistSqr = d2;
			iBest = i;
		}
	}
	if ( iBest >= 0 )
	{
		const PCC_CubemapBox_t &c = s_Cubemaps[iBest];
		const Vector sz = c.vecBoxMax - c.vecOrigin + ( c.vecOrigin - c.vecBoxMin );
		Msg( "  Nearest cubemap #%d: origin=(%d, %d, %d) dist=%.1f outdoor=%d\n",
			iBest, c.ix, c.iy, c.iz, sqrtf( flBestDistSqr ), c.bOutdoor ? 1 : 0 );
		Msg( "  BoxMin=(%.1f, %.1f, %.1f) BoxMax=(%.1f, %.1f, %.1f) Size=(%.1f x %.1f x %.1f)\n",
			c.vecBoxMin.x, c.vecBoxMin.y, c.vecBoxMin.z,
			c.vecBoxMax.x, c.vecBoxMax.y, c.vecBoxMax.z,
			sz.x, sz.y, sz.z );
	}
}

CON_COMMAND( r_forwardplus_csm_rebuild, "Forward+: force rebuild static world CSM shadow cascades" )
{
	s_bForceCSMWorldRebuild = true;
	memset( s_EntSunCache, 0, sizeof( s_EntSunCache ) );
	Msg( "[HL2RPM Forward+] CSM static cascades scheduled for rebuild.\n" );
}

CON_COMMAND( r_forwardplus_csm_info, "Forward+: print dynamic shadows & CSM diagnostic state" )
{
	Msg( "[HL2RPM Forward+] mode=%s shadows=%d csm=%d player_shadow=%d rt_ready=%d active=%d C0=%dx%d C1=%dx%d lamps=%d (%dx%d)\n",
		ForwardPlus_IsEnabled() ? "Forward+" : "Forward",
		r_forwardplus_shadows.GetInt(),
		r_forwardplus_csm.GetInt(),
		r_forwardplus_player_shadow.GetInt(),
		s_bRenderTargetsReady ? 1 : 0,
		s_bCSMActiveThisFrame ? 1 : 0,
		s_nCSMRes[0], s_nCSMRes[0],
		s_nCSMRes[1], s_nCSMRes[1],
		s_nActiveLamps, kLampShadowRes, kLampShadowRes );
	Msg( "  Sun: hasSun=%d dir=(%.3f, %.3f, %.3f) color=(%.2f, %.2f, %.2f)\n",
		s_bHasSunLight ? 1 : 0,
		s_vecSunDir.x, s_vecSunDir.y, s_vecSunDir.z,
		s_vecSunColor.x, s_vecSunColor.y, s_vecSunColor.z );
	Msg( "  Cascades: C0=%.0fu (worldValid=%d dynValid=%d), C1=%.0fu (worldValid=%d dynValid=%d)\n",
		s_Cascades[0].flDynHalfExtent, s_Cascades[0].bWorldValid ? 1 : 0, s_Cascades[0].bDynValid ? 1 : 0,
		s_Cascades[1].flDynHalfExtent, s_Cascades[1].bWorldValid ? 1 : 0, s_Cascades[1].bDynValid ? 1 : 0 );
	Msg( "  W0 row0=(%.5f,%.5f,%.5f,%.3f) row2=(%.5f,%.5f,%.5f,%.3f)\n",
		s_Cascades[0].matWorldRows[0][0], s_Cascades[0].matWorldRows[0][1], s_Cascades[0].matWorldRows[0][2], s_Cascades[0].matWorldRows[0][3],
		s_Cascades[0].matWorldRows[2][0], s_Cascades[0].matWorldRows[2][1], s_Cascades[0].matWorldRows[2][2], s_Cascades[0].matWorldRows[2][3] );
	Msg( "  D0 row0=(%.5f,%.5f,%.5f,%.3f) row2=(%.5f,%.5f,%.5f,%.3f)\n",
		s_Cascades[0].matDynRows[0][0], s_Cascades[0].matDynRows[0][1], s_Cascades[0].matDynRows[0][2], s_Cascades[0].matDynRows[0][3],
		s_Cascades[0].matDynRows[2][0], s_Cascades[0].matDynRows[2][1], s_Cascades[0].matDynRows[2][2], s_Cascades[0].matDynRows[2][3] );
}

static void OnForwardPlusModeChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	ConVarRef var( pVar );
	const bool bNewEnabled = var.IsValid() && var.GetBool();
	const bool bOldEnabled = ( flOldValue != 0.0f );
	if ( bNewEnabled == bOldEnabled )
		return;

	if ( s_bForwardPlusForceDisabled && bNewEnabled )
	{
		Msg( "[HL2RPM] Forward+ is disabled by -noforwardplus command line parameter.\n" );
		return;
	}

	Msg( "[HL2RPM] Renderer mode switched to: %s\n", bNewEnabled ? "Forward+" : "Forward" );
	s_bPCCStateDirty = true;
	s_bShadowStateDirty = true;
}

static void OnForwardPlusPCCChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	ConVarRef var( pVar );
	const bool bNewEnabled = var.IsValid() && var.GetBool();
	const bool bOldEnabled = ( flOldValue != 0.0f );
	if ( bNewEnabled == bOldEnabled )
		return;

	s_bPCCStateDirty = true;
}

static void OnForwardPlusShadowChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	ConVarRef var( pVar );
	const bool bNewEnabled = var.IsValid() && var.GetBool();
	const bool bOldEnabled = ( flOldValue != 0.0f );
	if ( bNewEnabled == bOldEnabled )
		return;

	s_bShadowStateDirty = true;
}

void ForwardPlus_OnPreRender( const CViewSetup &view )
{
	if ( !ForwardPlus_IsEnabled() )
		return;
}

void ForwardPlus_OnPostOpaqueRender( const CViewSetup &view )
{
	if ( !ForwardPlus_IsEnabled() )
		return;
}

void ForwardPlus_OnPostProcess( int x, int y, int w, int h )
{
	if ( !ForwardPlus_IsEnabled() )
		return;
}

class CForwardPlusSystem : public CAutoGameSystemPerFrame
{
public:
	CForwardPlusSystem() : CAutoGameSystemPerFrame( "CForwardPlusSystem" ) {}

	virtual bool Init()
	{
		s_bForwardPlusForceDisabled = ( CommandLine() && CommandLine()->FindParm( "-noforwardplus" ) != 0 );
		const bool bDef = GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
		Msg( "[HL2RPM] Renderer initialized: %s\n", bDef ? "Deferred" : ( ForwardPlus_IsEnabled() ? "Forward+" : "Forward" ) );
		return true;
	}

	virtual void Shutdown()
	{
		ClearPCCData();
		ShutdownCSMMaterials();
		ResetCSMCaches();
	}

	virtual void LevelInitPostEntity()
	{
		const bool bDef = GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
		s_bPCCNeedsScan = !bDef;
		s_bPCCStateDirty = !bDef;
		s_bShadowStateDirty = !bDef;
		ResetCSMCaches();
	}

	virtual void LevelShutdownPreEntity()
	{
		// Restore materials cleanly before map unload
		if ( s_bPCCApplied )
			ApplyPCCState( false );
		ClearPCCData();
		ResetCSMCaches();
		s_bPCCNeedsScan = false;
		s_bPCCStateDirty = false;
		s_bShadowStateDirty = false;
	}

	virtual void PreRender()
	{
		if ( !engine->IsInGame() )
			return;

		if ( s_bPCCNeedsScan )
		{
			s_bPCCNeedsScan = false;
			ScanMapCubemapMaterials();
			s_bPCCStateDirty = true;
		}

		if ( s_bPCCStateDirty )
		{
			ApplyPCCState( ForwardPlus_IsPCCEnabled() );
		}

		if ( s_bShadowStateDirty )
		{
			SyncForwardPlusShadowSystem();
		}

		DrawPCCDebugOverlay();
	}
};

static CForwardPlusSystem g_ForwardPlusSystem;
