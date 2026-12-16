//========= HL2RPM ============================================================//
//
// Purpose: Forward+ Core Pipeline — Cross-DLL IDeferredExtension bridge,
//          Unified 4-Cascade CSM Atlas (Black Mesa CSM 2.0 style) + WorldMesh,
//          Dynamic Lamp Shadow Atlas (2048x2048, up to 16 active lights / 8 shadowed),
//          Rain Occlusion Map (1024x1024), Dual Phong/PBR Material Routing to
//          FPLUS_BRUSH / FPLUS_MODEL with PBR Asset Auto-Discovery & Per-ToD PCC,
//          F1 Light Editor / CLightingManager hooks, and Quarter-Res Volumetrics.
//
//=============================================================================//

#include "cbase.h"
#include "hl2rpm_forwardplus.h"
#include "hl2rpm_fplus_gi.h"
#include "hl2rpm_fplus_sky.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_occlusion.h"
#include "deferred/deferred_worldmesh.h"
#include "deferred/deferred_gpuprof.h"
#include "weather/c_weather_system.h"
#include "weather/weather_render.h"
#include "worldlight.h"
#include "iclientshadowmgr.h"
#include "iefx.h"
#include "dlight.h"
#include "igamesystem.h"
#include "filesystem.h"
#include "tier0/icommandline.h"
#include "tier1/callqueue.h"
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

extern ConVar r_csm_quality; // defined in deferred/cascade_t.cpp

static void OnForwardPlusModeChanged( IConVar *pVar, const char *pOldValue, float flOldValue );
static void OnForwardPlusPCCChanged( IConVar *pVar, const char *pOldValue, float flOldValue );
static void OnForwardPlusShadowChanged( IConVar *pVar, const char *pOldValue, float flOldValue );
static void OnForwardPlusStaticCascadeChanged( IConVar *pVar, const char *pOldValue, float flOldValue );

// ---------------------------------------------------------------------------
// Public Forward+ ConVars
// ---------------------------------------------------------------------------
ConVar r_forwardplus(
	"r_forwardplus", "0", FCVAR_ARCHIVE,
	"Renderer mode: 0 = Classic Forward, 1 = Forward+",
	true, 0.0f, true, 1.0f,
	OnForwardPlusModeChanged );

ConVar r_forwardplus_shading(
	"r_forwardplus_shading", "0", FCVAR_ARCHIVE,
	"Forward+ live shading model: 0 = Original Valve (Vanilla), 1 = Source Phong, 2 = Forward+ PBR (GGX)",
	true, 0.0f, true, 2.0f );

ConVar r_forwardplus_pbr_delit(
	"r_forwardplus_pbr_delit", "0", FCVAR_ARCHIVE,
	"Forward+: Opt-in to materials/pbr/*_delit.vtf ($hdtexture) albedo override in Mode 2 PBR (0 = stock Valve albedo, 1 = delit PBR albedo)",
	true, 0.0f, true, 1.0f );

ConVar r_forwardplus_gi(
	"r_forwardplus_gi", "1", FCVAR_ARCHIVE,
	"Forward+: Use Per-Time-of-Day baked .fpgi 3D SH indirect GI volume (0 = procedural fallback, 1 = baked .fpgi)",
	true, 0.0f, true, 1.0f );

ConVar r_forwardplus_pcc(
	"r_forwardplus_pcc", "1", FCVAR_ARCHIVE,
	"Forward+: Parallax-Corrected Cubemaps with Per-Time-of-Day crossfade (0 = off, 1 = on)",
	true, 0.0f, true, 1.0f,
	OnForwardPlusPCCChanged );

ConVar r_forwardplus_shadows(
	"r_forwardplus_shadows", "1", FCVAR_ARCHIVE,
	"Forward+: Real-time dynamic shadows master toggle (4-cascade CSM + dynamic lamp atlas)",
	true, 0.0f, true, 1.0f,
	OnForwardPlusShadowChanged );

ConVar r_forwardplus_csm(
	"r_forwardplus_csm", "1", FCVAR_ARCHIVE,
	"Forward+: Unified 4-cascade real-time sun/moon shadow map atlas (4096x4096 2x2)",
	true, 0.0f, true, 1.0f,
	OnForwardPlusShadowChanged );

ConVar r_forwardplus_csm_style(
	"r_forwardplus_csm_style", "0", FCVAR_ARCHIVE,
	"Forward+: Sun shadow style (0 = Crisp 4-CSM, 1 = Soft HL2 VRAD-style dynamic 4-CSM)",
	true, 0.0f, true, 1.0f );

ConVar r_forwardplus_csm_static_cascade(
	"r_forwardplus_csm_static_cascade", "1", FCVAR_ARCHIVE,
	"Forward+: Black Mesa CSM 2.0 static far cascade mode (0 = off/all-dynamic, 1 = auto on Low/Med, 2 = always on)",
	true, 0.0f, true, 2.0f,
	OnForwardPlusStaticCascadeChanged );

ConVar r_forwardplus_csm_debug(
	"r_forwardplus_csm_debug", "0", FCVAR_CHEAT,
	"Forward+: CSM cascade tint debug overlay (0 = off, 1 = on)",
	true, 0.0f, true, 1.0f );

ConVar r_forwardplus_player_shadow(
	"r_forwardplus_player_shadow", "1", FCVAR_ARCHIVE,
	"Forward+: Full-body local player real-time shadow (legs + torso + arms + head)",
	true, 0.0f, true, 1.0f,
	OnForwardPlusShadowChanged );

ConVar r_forwardplus_lamp_shadows(
	"r_forwardplus_lamp_shadows", "2", FCVAR_ARCHIVE,
	"Forward+: Dynamic lamp shadow atlas quality/count (0 = off, 1 = 2x1024, 2 = 4x1024, 3 = 8x512)",
	true, 0.0f, true, 3.0f,
	OnForwardPlusShadowChanged );

ConVar r_forwardplus_volumetrics_sun(
	"r_forwardplus_volumetrics_sun", "2", FCVAR_ARCHIVE,
	"Forward+: Quarter-res volumetric sun/moon shafts (0 = off, 1 = low, 2 = medium, 3 = high)",
	true, 0.0f, true, 3.0f );

ConVar r_forwardplus_volumetrics_lights(
	"r_forwardplus_volumetrics_lights", "2", FCVAR_ARCHIVE,
	"Forward+: Quarter-res volumetric dynamic lights (0 = off, 1 = low, 2 = medium, 3 = high)",
	true, 0.0f, true, 3.0f );

ConVar r_forwardplus_sky_preset(
	"r_forwardplus_sky_preset", "auto", FCVAR_ARCHIVE,
	"Forward+: Skybox preset override (\"auto\" for dynamic Time-of-Day, or any HL2/EP1/EP2/LC or fplus_* skybox name)" );

// Internal / tuning ConVars
static ConVar r_forwardplus_csm_stagger(
	"r_forwardplus_csm_stagger", "1", FCVAR_ARCHIVE,
	"Forward+: Staggered distant cascade updates (max 1 distant cascade per frame)" );

static ConVar r_forwardplus_csm_slope_bias(
	"r_forwardplus_csm_slope_bias", "0.50", 0,
	"Forward+: Hardware slope-scaled depth bias for CSM rasterization" );

static ConVar r_forwardplus_csm_const_bias(
	"r_forwardplus_csm_const_bias", "0.35", 0,
	"Forward+: Hardware constant depth bias multiplier (in texel depth steps) for CSM rasterization" );

static ConVar r_forwardplus_csm_suppress_rtt(
	"r_forwardplus_csm_suppress_rtt", "1", 0,
	"Forward+: Suppress Valve's legacy planar RTT shadow decals when covered by Forward+ CSM/lamp shadows" );

static ConVar r_forwardplus_pbr_auto_assets(
	"r_forwardplus_pbr_auto_assets", "1", FCVAR_ARCHIVE,
	"Forward+: Auto-discover materials/pbr/*_mrao.vtf, *_normal.vtf, *_delit.vtf and materials/hd/*.vtf" );

static ConVar r_forwardplus_pcc_debug(
	"r_forwardplus_pcc_debug", "0", FCVAR_CHEAT,
	"Forward+: Draw measured cubemap OBB boxes (1 = nearest cubemap, 2 = all within 1500u)" );

static ConVar r_forwardplus_pcc_maxdist(
	"r_forwardplus_pcc_maxdist", "2048", 0,
	"Forward+: Maximum trace distance per axis when auto-measuring cubemap room bounds",
	true, 128.0f, true, 8192.0f );

static ConVar r_forwardplus_pcc_pad(
	"r_forwardplus_pcc_pad", "6.0", 0,
	"Forward+: Outward padding (units) added to measured cubemap bounds",
	true, 0.0f, true, 64.0f );

// ---------------------------------------------------------------------------
// Global Forward+ state
// ---------------------------------------------------------------------------
static const int kCSMAtlasRes  = 4096;
static const int kLampAtlasRes = 2048;
static const int kRainMapRes   = 1024;
static const int kOrigSunRes   = 4096;
static const float kRainMapHeightAbove = 6000.0f;
static const float kRainMapZFar        = 14000.0f;
static const float kRainMapWorldSize   = 4096.0f;

static bool s_bForwardPlusForceDisabled = false;
static bool s_bWeConnectedExt = false;
static bool s_bMaterialsDirty = false;
static bool s_bMaterialsNeedScan = false;
static bool s_bMaterialsUpgraded = false;
static bool s_bShadowStateDirty = false;
static bool s_bRenderingCSM = false;
static bool s_bRenderingPlayerRTTShadow = false;
static int  s_iShadowExcludeEnt = -1;
static bool s_bForceCSMRebuild = true;
static bool s_bInMaterialRestore = false;
static float s_flNextRescanTime = 0.0f;
static int   s_nLastMaterialCount = 0;

// Depth precision scalar of _rt_FPlusCSMAtlas (2^16 for DST16, 2^24 for DST24)
static double s_flCSMDepthScalar  = 65536.0;
static double s_flLampDepthScalar = 65536.0;

// Render targets (allocated once in ForwardPlus_InitRenderTargets when !Deferred)
static CTextureReference s_rtCSMAtlas;
static CTextureReference s_rtCSMNull;
static CTextureReference s_rtLampAtlas;
static CTextureReference s_rtLampNull;
static CTextureReference s_rtRainMap;
static CTextureReference s_rtRainNull;
static CTextureReference s_rtOrigSunDepth;
static CTextureReference s_rtOrigSunNull;
static CTextureReference s_rtSceneDepth;
static CTextureReference s_rtDepthHalf;
static CTextureReference s_rtDepthQuarter;
static CTextureReference s_rtVolum[2];

static bool s_bCSMRTsReady     = false;
static bool s_bLampRTsReady    = false;
static bool s_bRainRTsReady    = false;
static bool s_bOrigSunRTsReady = false;
static bool s_bVolumRTsReady   = false;

// Lazy Stage-6 Volumetric materials (separate materials for multicore mat_queue_mode safety!)
static IMaterial *s_pMatVolDownHalf    = NULL;
static IMaterial *s_pMatVolDownQuarter = NULL;
static IMaterial *s_pMatVolSun         = NULL;
static IMaterial *s_pMatVolLights      = NULL;
static IMaterial *s_pMatVolBlurH       = NULL;
static IMaterial *s_pMatVolBlurV       = NULL;
static IMaterial *s_pMatVolBlend       = NULL;

// Per-cascade CSM state & cache
struct FPlusCascadeCache_t
{
	bool     bValid;
	bool     bWasStatic;
	int      iLastFrame;
	Vector   vecViewPos;
	Vector   vecViewFwd;
	Vector   vecLightDir;
	float    flFov;
	float    flSplitFar;
	float    flHalfExtent;
	VMatrix  matWorldToTex;
	Vector4D vecUVTransform;
	Vector4D vecBiasParams;
};

static FPlusCascadeCache_t s_Cascades[FORWARDPLUS_CSM_MAX_CASCADES];
static int    s_nActiveCascades = 0;
static bool   s_bCSMActiveThisFrame = false;
static float  s_flMaxCSMShadowDist = 4000.0f;
static Vector s_vecActiveLightDir( 0.0f, 0.0f, 1.0f );   // unit vector TOWARD active sun/moon/lightning
static Vector s_vecActiveLightColor( 1.0f, 0.96f, 0.90f );
static Vector s_vecSkyAmbHigh( 0.16f, 0.20f, 0.26f );
static Vector s_vecSkyAmbLow( 0.08f, 0.08f, 0.08f );
static bool   s_bHasDirectionalLight = false;
static bool   s_bWasCloseLightning = false;
static forwardPlusData_t s_LastMainFrameData;
static bool   s_bHasLastMainFrameData = false;

// Rain occlusion map cache
static bool    s_bRainMapValid = false;
static Vector  s_vecRainMapCenter( 0.0f, 0.0f, 0.0f );
static float   s_flRainMapLastTime = -100.0f;
static VMatrix s_matRainMap;

// Wave 3: 1-time static original-sun depth map cache (0.00 ms/frame after initial map bake!)
static bool     s_bOrigSunRendered = false;
static bool     s_bOrigSunValid = false;
static int      s_nOrigSunWaitFrames = 0;
static VMatrix  s_matOrigSunWorldToTex;
static Vector4D s_vecOrigSunParams( 1.0f / 4096.0f, 4.0f, 1.75f, 0.0018f );
static float    s_flOrigSunWorldSpan = 0.0f;

// Wave 3: Native map C_FogController & C_SkyCamera baseline snapshot (captured on map load)
struct FPlus_NativeFogSnapshot_t
{
	bool    bEnable;
	bool    bBlend;
	Vector  vecDirPrimary;
	color32 colorPrimary;
	color32 colorSecondary;
	float   flStart;
	float   flEnd;
	float   flMaxDensity;
	float   flFarZ;
};
static bool s_bNativeFogCaptured = false;
static FPlus_NativeFogSnapshot_t s_NativeWorldFog;
static FPlus_NativeFogSnapshot_t s_NativeSkyFog;

// Dynamic lights & lamp shadow atlas cache for current frame
struct FPlusLampSlotCache_t
{
	const def_light_t *pLight;
	Vector   vecPos;
	QAngle   angDir;
	float    flFov;
	float    flRadius;
	int      iLastFrame;
	bool     bValid;
	VMatrix  matWorldToTex;
	Vector4D vecAtlasRect;
	Vector4D vecBiasParams;
};

static FPlusLampSlotCache_t s_LampSlots[FORWARDPLUS_MAX_SHADOW_LAMPS];
static forwardPlusLights_t  s_FrameLights;
static int                  s_nActiveVolumetricLights = 0;
static bool                 s_bCLightingActiveThisFrame = false;

// Frame camera matrices cached in ForwardPlus_BeginViewFrame
static Vector   s_vecFrameEyePos( 0.0f, 0.0f, 0.0f );
static Vector   s_vecFrameCamFwd( 1.0f, 0.0f, 0.0f );
static Vector   s_vecFrameCamRightTan( 0.0f, -1.0f, 0.0f );
static Vector   s_vecFrameCamUpTan( 0.0f, 0.0f, 1.0f );
static float    s_flFrameZNear = 7.0f;
static float    s_flFrameZFar  = 16384.0f;

// ---------------------------------------------------------------------------
// Safe QUEUE_FIRE helper for IDeferredExtension (never crashes if ext == NULL)
// ---------------------------------------------------------------------------
#define FPLUS_QUEUE_FIRE( fnName, ... ) \
	do { \
		IDeferredExtension *pFPlusExt = GetDeferredExt(); \
		if ( pFPlusExt ) \
		{ \
			CMatRenderContextPtr pRC( materials ); \
			ICallQueue *pCQ = pRC->GetCallQueue(); \
			if ( pCQ ) \
				pCQ->QueueCall( pFPlusExt, &IDeferredExtension::fnName, __VA_ARGS__ ); \
			else \
				pFPlusExt->fnName( __VA_ARGS__ ); \
		} \
	} while ( 0 )

static void ResetShadowCaches()
{
	for ( int i = 0; i < FORWARDPLUS_CSM_MAX_CASCADES; ++i )
	{
		memset( &s_Cascades[i], 0, sizeof( s_Cascades[i] ) );
		s_Cascades[i].matWorldToTex.Identity();
	}
	for ( int i = 0; i < FORWARDPLUS_MAX_SHADOW_LAMPS; ++i )
	{
		memset( &s_LampSlots[i], 0, sizeof( s_LampSlots[i] ) );
		s_LampSlots[i].matWorldToTex.Identity();
	}
	s_nActiveCascades = 0;
	s_bCSMActiveThisFrame = false;
	s_bForceCSMRebuild = true;
	s_bRainMapValid = false;
	s_flRainMapLastTime = -100.0f;
	s_matRainMap.Identity();
	s_bOrigSunRendered = false;
	s_bOrigSunValid = false;
	s_nOrigSunWaitFrames = 0;
	s_matOrigSunWorldToTex.Identity();
	s_vecOrigSunParams.Init( 1.0f / (float)kOrigSunRes, 4.0f, 1.75f, 0.0018f );
	s_flOrigSunWorldSpan = 0.0f;
	s_FrameLights = forwardPlusLights_t();
	s_nActiveVolumetricLights = 0;
	s_bHasLastMainFrameData = false;
}

// ---------------------------------------------------------------------------
// Feature Queries
// ---------------------------------------------------------------------------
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
		&& s_bCSMRTsReady
		&& s_bCSMActiveThisFrame
		&& s_nActiveCascades > 0;
}

bool ForwardPlus_HasActiveLocalLamps()
{
	return ForwardPlus_IsEnabled() && s_FrameLights.iLightCount > 0;
}

bool ForwardPlus_WantsVolumetrics()
{
	if ( !ForwardPlus_IsEnabled() || !s_bVolumRTsReady )
		return false;
	const bool bDoSun    = ( r_forwardplus_volumetrics_sun.GetInt() > 0 ) && ForwardPlus_IsCSMActive();
	const bool bDoLights = ( r_forwardplus_volumetrics_lights.GetInt() > 0 ) && ( s_nActiveVolumetricLights > 0 );
	return bDoSun || bDoLights;
}

bool ForwardPlus_WantsRainMap()
{
	if ( !ForwardPlus_IsEnabled() || !s_bRainRTsReady )
		return false;
	C_WeatherSystem *pWS = GetWeatherSystem();
	if ( !pWS || !pWS->IsActive() )
		return false;
	const WeatherParams_t &wp = pWS->GetParams();
	return ( pWS->GetWetness() > 0.01f ) || ( wp.flRain > 0.01f ) || ( wp.flSnow > 0.01f );
}

void ForwardPlus_ForceCSMRebuild()
{
	s_bForceCSMRebuild = true;
	for ( int i = 0; i < FORWARDPLUS_CSM_MAX_CASCADES; ++i )
		s_Cascades[i].bValid = false;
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

int ForwardPlus_GetShadowExcludeEntIndex()
{
	return s_iShadowExcludeEnt;
}

void ForwardPlus_SetShadowExcludeEntIndex( int iEntIndex )
{
	s_iShadowExcludeEnt = iEntIndex;
}

bool ForwardPlus_ShouldReceiveWorldCSM( const Vector &vecSamplePos )
{
	if ( !ForwardPlus_IsCSMActive() )
		return false;
	if ( g_pWorldLights )
		return g_pWorldLights->IsPointInSunlight( vecSamplePos );
	return true;
}

bool ForwardPlus_ShouldSuppressRTTShadow( C_BaseEntity *pEntity )
{
	if ( !pEntity || !ForwardPlus_IsDynamicShadowsEnabled() || !r_forwardplus_csm_suppress_rtt.GetBool() )
		return false;

	if ( !ForwardPlus_IsCSMActive() && s_FrameLights.iShadowCount <= 0 )
		return false;

	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pLocal )
		return false;

	const Vector vecPos = pEntity->WorldSpaceCenter();
	const float flMaxDist = Max( s_flMaxCSMShadowDist * 0.90f, 1500.0f );
	return vecPos.DistToSqr( pLocal->EyePosition() ) <= flMaxDist * flMaxDist;
}

// ---------------------------------------------------------------------------
// Render Target Allocation & Shutdown
// ---------------------------------------------------------------------------
static void ShutdownVolumetricMaterials()
{
	IMaterial **ppMats[] = {
		&s_pMatVolDownHalf, &s_pMatVolDownQuarter, &s_pMatVolSun, &s_pMatVolLights,
		&s_pMatVolBlurH, &s_pMatVolBlurV, &s_pMatVolBlend
	};
	for ( int i = 0; i < ARRAYSIZE( ppMats ); ++i )
	{
		if ( *ppMats[i] )
		{
			(*ppMats[i])->DecrementReferenceCount();
			*ppMats[i] = NULL;
		}
	}
}

static void EnsureVolumetricMaterials()
{
	if ( !materials || !s_bVolumRTsReady )
		return;

	if ( !s_pMatVolDownHalf )
	{
		KeyValues *pKV = new KeyValues( "FPLUS_VOLUMETRICS" );
		pKV->SetInt( "$mode", 3 );
		pKV->SetString( "$basetexture", "_rt_FPlusSceneDepth" );
		s_pMatVolDownHalf = materials->CreateMaterial( "__hl2rpm_fplus_vol_down_half", pKV );
		if ( s_pMatVolDownHalf )
		{
			s_pMatVolDownHalf->IncrementReferenceCount();
			s_pMatVolDownHalf->Refresh();
		}
	}

	if ( !s_pMatVolDownQuarter )
	{
		KeyValues *pKV = new KeyValues( "FPLUS_VOLUMETRICS" );
		pKV->SetInt( "$mode", 3 );
		pKV->SetString( "$basetexture", "_rt_FPlusDepthHalf" );
		s_pMatVolDownQuarter = materials->CreateMaterial( "__hl2rpm_fplus_vol_down_qtr", pKV );
		if ( s_pMatVolDownQuarter )
		{
			s_pMatVolDownQuarter->IncrementReferenceCount();
			s_pMatVolDownQuarter->Refresh();
		}
	}

	if ( !s_pMatVolSun )
	{
		KeyValues *pKV = new KeyValues( "FPLUS_VOLUMETRICS" );
		pKV->SetInt( "$mode", 0 );
		s_pMatVolSun = materials->CreateMaterial( "__hl2rpm_fplus_vol_sun", pKV );
		if ( s_pMatVolSun )
		{
			s_pMatVolSun->IncrementReferenceCount();
			s_pMatVolSun->Refresh();
		}
	}

	if ( !s_pMatVolLights )
	{
		KeyValues *pKV = new KeyValues( "FPLUS_VOLUMETRICS" );
		pKV->SetInt( "$mode", 1 );
		s_pMatVolLights = materials->CreateMaterial( "__hl2rpm_fplus_vol_lights", pKV );
		if ( s_pMatVolLights )
		{
			s_pMatVolLights->IncrementReferenceCount();
			s_pMatVolLights->Refresh();
		}
	}

	if ( !s_pMatVolBlurH )
	{
		KeyValues *pKV = new KeyValues( "FPLUS_VOLUMETRICS" );
		pKV->SetInt( "$mode", 4 );
		pKV->SetString( "$basetexture", "_rt_FPlusVolum0" );
		pKV->SetString( "$blur_dir", "[1 0 0 0]" );
		s_pMatVolBlurH = materials->CreateMaterial( "__hl2rpm_fplus_vol_blurh", pKV );
		if ( s_pMatVolBlurH )
		{
			s_pMatVolBlurH->IncrementReferenceCount();
			s_pMatVolBlurH->Refresh();
		}
	}

	if ( !s_pMatVolBlurV )
	{
		KeyValues *pKV = new KeyValues( "FPLUS_VOLUMETRICS" );
		pKV->SetInt( "$mode", 4 );
		pKV->SetString( "$basetexture", "_rt_FPlusVolum1" );
		pKV->SetString( "$blur_dir", "[0 1 0 0]" );
		s_pMatVolBlurV = materials->CreateMaterial( "__hl2rpm_fplus_vol_blurv", pKV );
		if ( s_pMatVolBlurV )
		{
			s_pMatVolBlurV->IncrementReferenceCount();
			s_pMatVolBlurV->Refresh();
		}
	}

	if ( !s_pMatVolBlend )
	{
		KeyValues *pKV = new KeyValues( "FPLUS_VOLUMETRICS" );
		pKV->SetInt( "$mode", 2 );
		s_pMatVolBlend = materials->CreateMaterial( "__hl2rpm_fplus_vol_blend", pKV );
		if ( s_pMatVolBlend )
		{
			s_pMatVolBlend->IncrementReferenceCount();
			s_pMatVolBlend->Refresh();
		}
	}
}

void ForwardPlus_InitRenderTargets( IMaterialSystem *pMaterialSystem )
{
	if ( !pMaterialSystem || !g_pMaterialSystemHardwareConfig )
		return;

	if ( !g_pMaterialSystemHardwareConfig->SupportsPixelShaders_2_b() )
	{
		s_bCSMRTsReady = s_bLampRTsReady = s_bRainRTsReady = s_bOrigSunRTsReady = s_bVolumRTsReady = false;
		return;
	}

	const ImageFormat hwShadowFmt = pMaterialSystem->GetShadowDepthTextureFormat();
	// Upgrade 16-bit NV_DST16 -> 24-bit NV_DST24 for crisp 4-cascade CSM & perspective lamp shadows without acne rings
	const ImageFormat shadowFmt = ( hwShadowFmt == IMAGE_FORMAT_NV_DST16 ) ? IMAGE_FORMAT_NV_DST24 : hwShadowFmt;
	const ImageFormat nullFmt   = pMaterialSystem->GetNullTextureFormat();

	if ( shadowFmt == IMAGE_FORMAT_NV_DST24 || shadowFmt == IMAGE_FORMAT_ATI_DST24 )
		s_flCSMDepthScalar = s_flLampDepthScalar = 16777216.0;
	else
		s_flCSMDepthScalar = s_flLampDepthScalar = 65536.0;

	// Bilinear (no POINTSAMPLE!) on shadow depth textures so DX9 hardware 2x2 PCF works natively
	const unsigned int depthFlags       = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
	const unsigned int nullFlags        = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE;
	const unsigned int linearDepthFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE;
	const unsigned int volumFlags       = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;

	// 1. Unified 4096x4096 2x2 4-Cascade CSM Depth Atlas + 0-byte NULL color RT
	s_rtCSMAtlas.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusCSMAtlas",
		kCSMAtlasRes, kCSMAtlasRes,
		RT_SIZE_NO_CHANGE,
		shadowFmt,
		MATERIAL_RT_DEPTH_NONE,
		depthFlags, 0 ) );

	s_rtCSMNull.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusCSMNull",
		kCSMAtlasRes, kCSMAtlasRes,
		RT_SIZE_NO_CHANGE,
		nullFmt,
		MATERIAL_RT_DEPTH_NONE,
		nullFlags, 0 ) );

	s_bCSMRTsReady = s_rtCSMAtlas.IsValid() && s_rtCSMNull.IsValid();

	// 2. Dynamic Lamp Shadow Atlas (2048x2048) + 0-byte NULL color RT
	s_rtLampAtlas.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusLampAtlas",
		kLampAtlasRes, kLampAtlasRes,
		RT_SIZE_NO_CHANGE,
		shadowFmt,
		MATERIAL_RT_DEPTH_NONE,
		depthFlags, 0 ) );

	s_rtLampNull.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusLampNull",
		kLampAtlasRes, kLampAtlasRes,
		RT_SIZE_NO_CHANGE,
		nullFmt,
		MATERIAL_RT_DEPTH_NONE,
		nullFlags, 0 ) );

	s_bLampRTsReady = s_rtLampAtlas.IsValid() && s_rtLampNull.IsValid();

	// 3. Rain Occlusion Map (1024x1024 ortho Z-only) + 0-byte NULL color RT
	s_rtRainMap.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusRainMap",
		kRainMapRes, kRainMapRes,
		RT_SIZE_NO_CHANGE,
		hwShadowFmt,
		MATERIAL_RT_DEPTH_NONE,
		depthFlags, 0 ) );

	s_rtRainNull.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusRainNull",
		kRainMapRes, kRainMapRes,
		RT_SIZE_NO_CHANGE,
		nullFmt,
		MATERIAL_RT_DEPTH_NONE,
		nullFlags, 0 ) );

	s_bRainRTsReady = s_rtRainMap.IsValid() && s_rtRainNull.IsValid();

	// 3b. Wave 3: 1-time static Original-Sun Depth Map (4096x4096, matching _rt_FPlusCSMAtlas format; 0.00 ms/frame after bake!)
	s_rtOrigSunDepth.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusOrigSunDepth",
		kOrigSunRes, kOrigSunRes,
		RT_SIZE_NO_CHANGE,
		shadowFmt,
		MATERIAL_RT_DEPTH_NONE,
		depthFlags, 0 ) );

	s_rtOrigSunNull.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusOrigSunNull",
		kOrigSunRes, kOrigSunRes,
		RT_SIZE_NO_CHANGE,
		nullFmt,
		MATERIAL_RT_DEPTH_NONE,
		nullFlags, 0 ) );

	s_bOrigSunRTsReady = s_rtOrigSunDepth.IsValid() && s_rtOrigSunNull.IsValid();

	// 4. Stage 6 Volumetrics RTs: full-res R32F scene depth -> half -> quarter R32F + 2x quarter-res RGBA16F
	s_rtSceneDepth.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusSceneDepth",
		1, 1,
		RT_SIZE_FULL_FRAME_BUFFER,
		IMAGE_FORMAT_R32F,
		MATERIAL_RT_DEPTH_SEPARATE,
		linearDepthFlags,
		CREATERENDERTARGETFLAGS_HDR ) );

	int bbW = 1280, bbH = 720;
	pMaterialSystem->GetBackBufferDimensions( bbW, bbH );
	const int halfW = Max( bbW / 2, 64 );
	const int halfH = Max( bbH / 2, 64 );

	s_rtDepthHalf.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusDepthHalf",
		halfW, halfH,
		RT_SIZE_LITERAL,
		IMAGE_FORMAT_R32F,
		MATERIAL_RT_DEPTH_NONE,
		linearDepthFlags, 0 ) );

	s_rtDepthQuarter.Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusDepthQuarter",
		1, 1,
		RT_SIZE_HDR,
		IMAGE_FORMAT_R32F,
		MATERIAL_RT_DEPTH_NONE,
		linearDepthFlags, 0 ) );

	s_rtVolum[0].Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusVolum0",
		1, 1,
		RT_SIZE_HDR,
		IMAGE_FORMAT_RGBA16161616F,
		MATERIAL_RT_DEPTH_NONE,
		volumFlags, 0 ) );

	s_rtVolum[1].Init( pMaterialSystem->CreateNamedRenderTargetTextureEx2(
		"_rt_FPlusVolum1",
		1, 1,
		RT_SIZE_HDR,
		IMAGE_FORMAT_RGBA16161616F,
		MATERIAL_RT_DEPTH_NONE,
		volumFlags, 0 ) );

	s_bVolumRTsReady = s_rtSceneDepth.IsValid()
		&& s_rtDepthHalf.IsValid()
		&& s_rtDepthQuarter.IsValid()
		&& s_rtVolum[0].IsValid()
		&& s_rtVolum[1].IsValid();

	// 5. Initialize .fpgi active atlas & PCC capture RTs
	ForwardPlusGI_InitRenderTargets( pMaterialSystem );

	Msg( "[HL2RPM Forward+] RTs ready: CSM=%d (%dx%d %s), LampAtlas=%d (%dx%d), RainMap=%d (%dx%d), OrigSun=%d (%dx%d), Volum=%d\n",
		s_bCSMRTsReady ? 1 : 0, kCSMAtlasRes, kCSMAtlasRes,
		( s_flCSMDepthScalar > 65536.0 ) ? "24-bit" : "16-bit",
		s_bLampRTsReady ? 1 : 0, kLampAtlasRes, kLampAtlasRes,
		s_bRainRTsReady ? 1 : 0, kRainMapRes, kRainMapRes,
		s_bOrigSunRTsReady ? 1 : 0, kOrigSunRes, kOrigSunRes,
		s_bVolumRTsReady ? 1 : 0 );
}

void ForwardPlus_ShutdownRenderTargets()
{
	ShutdownVolumetricMaterials();
	ForwardPlusGI_ShutdownRenderTargets();

	s_rtCSMAtlas.Shutdown();
	s_rtCSMNull.Shutdown();
	s_rtLampAtlas.Shutdown();
	s_rtLampNull.Shutdown();
	s_rtRainMap.Shutdown();
	s_rtRainNull.Shutdown();
	s_rtOrigSunDepth.Shutdown();
	s_rtOrigSunNull.Shutdown();
	s_rtSceneDepth.Shutdown();
	s_rtDepthHalf.Shutdown();
	s_rtDepthQuarter.Shutdown();
	s_rtVolum[0].Shutdown();
	s_rtVolum[1].Shutdown();

	s_bCSMRTsReady = s_bLampRTsReady = s_bRainRTsReady = s_bOrigSunRTsReady = s_bVolumRTsReady = false;
	ResetShadowCaches();
}

ITexture *ForwardPlus_GetCSMAtlasTexture()     { return s_rtCSMAtlas.IsValid() ? (ITexture *)s_rtCSMAtlas : NULL; }
ITexture *ForwardPlus_GetCSMNullTexture()      { return s_rtCSMNull.IsValid() ? (ITexture *)s_rtCSMNull : NULL; }
ITexture *ForwardPlus_GetLampAtlasTexture()    { return s_rtLampAtlas.IsValid() ? (ITexture *)s_rtLampAtlas : NULL; }
ITexture *ForwardPlus_GetLampNullTexture()     { return s_rtLampNull.IsValid() ? (ITexture *)s_rtLampNull : NULL; }
ITexture *ForwardPlus_GetRainMapTexture()      { return s_rtRainMap.IsValid() ? (ITexture *)s_rtRainMap : NULL; }
ITexture *ForwardPlus_GetRainMapNullTexture()  { return s_rtRainNull.IsValid() ? (ITexture *)s_rtRainNull : NULL; }
ITexture *ForwardPlus_GetOrigSunDepthTexture() { return s_rtOrigSunDepth.IsValid() ? (ITexture *)s_rtOrigSunDepth : NULL; }
ITexture *ForwardPlus_GetOrigSunNullTexture()  { return s_rtOrigSunNull.IsValid() ? (ITexture *)s_rtOrigSunNull : NULL; }
ITexture *ForwardPlus_GetSceneDepthTexture()   { return s_rtSceneDepth.IsValid() ? (ITexture *)s_rtSceneDepth : NULL; }
ITexture *ForwardPlus_GetDepthQuarterTexture() { return s_rtDepthQuarter.IsValid() ? (ITexture *)s_rtDepthQuarter : NULL; }
ITexture *ForwardPlus_GetVolumTexture( int i ) { return ( i >= 0 && i < 2 && s_rtVolum[i].IsValid() ) ? (ITexture *)s_rtVolum[i] : NULL; }

// ---------------------------------------------------------------------------
// Stage 2: Material Routing to FPLUS_BRUSH & FPLUS_MODEL + PBR Auto-Discovery + PCC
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
	int  iGIProbeIndex; // index in ForwardPlus_GetPCCProbe(), -1 if unmapped
};

struct FPlus_MaterialEntry_t
{
	IMaterial *pMaterial;
	KeyValues *pStockKV;        // Full snapshot of original stock VMT params for clean r_forwardplus 0 restore
	char       szTargetShader[32]; // "FPLUS_BRUSH" or "FPLUS_MODEL"
	int        iCubemapIndex;   // index into s_Cubemaps (-1 if none)
	bool       bAuthoredParallax;
	bool       bIsModel;
	bool       bIsWVT;
	bool       bOrigHasTangentSpace;
	bool       bCurrentlyUpgraded;
	ITexture  *pBoundCubeA;
	ITexture  *pBoundCubeB;
	float      flBoundCubeBlend;
};

struct FPlus_SkyFogCardEntry_t
{
	IMaterial *pMaterial;
	float      origColor[3];
};

struct FPlus_BrushDecalEntry_t
{
	IMaterial *pMaterial;
	float      origColor[3];
};

static CUtlVector< PCC_CubemapBox_t >        s_Cubemaps;
static CUtlVector< FPlus_MaterialEntry_t >   s_Materials;
static CUtlVector< FPlus_SkyFogCardEntry_t > s_SkyFogCards;
static CUtlVector< FPlus_BrushDecalEntry_t > s_BrushDecals;
static float  s_flLastPCCUpdateHour = -100.0f;
static float  s_flLastPCCUpdateOvercast = -1.0f;
static Vector s_vecLastSkyFogCardTint( -1.0f, -1.0f, -1.0f );
static Vector s_vecLastBrushDecalTint( -1.0f, -1.0f, -1.0f );

static void RestoreSkyFogCardTints()
{
	for ( int i = 0; i < s_SkyFogCards.Count(); ++i )
	{
		IMaterial *pMat = s_SkyFogCards[i].pMaterial;
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;
		bool bFound = false;
		IMaterialVar *pCol = pMat->FindVar( "$color", &bFound, false );
		if ( bFound && pCol )
			pCol->SetVecValue( s_SkyFogCards[i].origColor, 3 );
	}
	s_vecLastSkyFogCardTint.Init( -1.0f, -1.0f, -1.0f );
}

static bool IsSkyHorizonFogCardMaterial( IMaterial *pMat )
{
	if ( !pMat || IsErrorMaterial( pMat ) )
		return false;

	const char *pszShader = pMat->GetShaderName();
	if ( !pszShader )
		return false;
	if ( Q_stricmp( pszShader, "UnlitGeneric" ) != 0
		&& Q_stricmp( pszShader, "UnlitGeneric_DX9" ) != 0
		&& Q_stricmp( pszShader, "UnlitGeneric_DX8" ) != 0
		&& Q_stricmp( pszShader, "SDK_UnlitGeneric" ) != 0 )
		return false;

	const char *pszName = pMat->GetName();
	if ( !pszName || !pszName[0] )
		return false;

	if ( !V_strnicmp( pszName, "effects/fog_", 12 )
		|| !V_strnicmp( pszName, "effects/fake_fog", 16 )
		|| !V_strnicmp( pszName, "effects/fogcards/", 17 )
		|| V_stristr( pszName, "/effects/fogcards/" ) != NULL
		|| V_stristr( pszName, "/effects/fog_" ) != NULL
		|| V_stristr( pszName, "/effects/fake_fog" ) != NULL
		|| ( !V_strnicmp( pszName, "skybox/", 7 ) && V_stristr( pszName, "fog" ) != NULL ) )
		return true;

	return false;
}

static void TrackSkyFogCardMaterial( IMaterial *pMat )
{
	for ( int i = 0; i < s_SkyFogCards.Count(); ++i )
	{
		if ( s_SkyFogCards[i].pMaterial == pMat )
			return;
	}

	FPlus_SkyFogCardEntry_t entry;
	entry.pMaterial = pMat;
	entry.origColor[0] = entry.origColor[1] = entry.origColor[2] = 1.0f;
	bool bFound = false;
	IMaterialVar *pCol = pMat->FindVar( "$color", &bFound, false );
	if ( bFound && pCol && pCol->IsDefined() && pCol->GetType() == MATERIAL_VAR_TYPE_VECTOR )
		pCol->GetVecValue( entry.origColor, 3 );
	s_SkyFogCards.AddToTail( entry );
	s_vecLastSkyFogCardTint.Init( -1.0f, -1.0f, -1.0f );
}

static void UpdateSkyFogCardTints()
{
	if ( s_SkyFogCards.Count() == 0 )
		return;

	const float flShift = ( ForwardPlus_IsEnabled() && ForwardPlusSky_IsActive() )
		? ForwardPlusSky_GetShiftAmount() : 0.0f;

	Vector targetTint( 1.0f, 1.0f, 1.0f );
	if ( flShift > 0.001f )
	{
		float fogSRGB[3] = { 1.0f, 1.0f, 1.0f };
		if ( ForwardPlusSky_GetFogColorSRGB( fogSRGB ) )
		{
			targetTint.Init(
				Lerp( flShift, 1.0f, clamp( fogSRGB[0], 0.04f, 1.0f ) ),
				Lerp( flShift, 1.0f, clamp( fogSRGB[1], 0.04f, 1.0f ) ),
				Lerp( flShift, 1.0f, clamp( fogSRGB[2], 0.04f, 1.0f ) ) );
		}
	}

	if ( ( targetTint - s_vecLastSkyFogCardTint ).LengthSqr() < 0.000016f )
		return;

	for ( int i = 0; i < s_SkyFogCards.Count(); ++i )
	{
		IMaterial *pMat = s_SkyFogCards[i].pMaterial;
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;
		bool bFound = false;
		IMaterialVar *pCol = pMat->FindVar( "$color", &bFound, false );
		if ( bFound && pCol )
		{
			pCol->SetVecValue(
				s_SkyFogCards[i].origColor[0] * targetTint.x,
				s_SkyFogCards[i].origColor[1] * targetTint.y,
				s_SkyFogCards[i].origColor[2] * targetTint.z );
		}
	}
	s_vecLastSkyFogCardTint = targetTint;
}

// Wave 3: Unrouted LightmappedGeneric brush decals ("88", posters, graffiti) ToD tint
static void RestoreBrushDecalTints()
{
	for ( int i = 0; i < s_BrushDecals.Count(); ++i )
	{
		IMaterial *pMat = s_BrushDecals[i].pMaterial;
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;
		bool bFound = false;
		IMaterialVar *pCol = pMat->FindVar( "$color", &bFound, false );
		if ( bFound && pCol )
			pCol->SetVecValue( s_BrushDecals[i].origColor, 3 );
	}
	s_vecLastBrushDecalTint.Init( -1.0f, -1.0f, -1.0f );
}

static bool IsBrushDecalToDMaterial( IMaterial *pMat )
{
	if ( !pMat || IsErrorMaterial( pMat ) )
		return false;

	if ( pMat->GetMaterialVarFlag( MATERIAL_VAR_NO_DRAW )
		|| pMat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE )
		|| pMat->GetMaterialVarFlag( MATERIAL_VAR_IGNOREZ )
		|| pMat->GetMaterialVarFlag( MATERIAL_VAR_WIREFRAME )
		|| pMat->GetMaterialVarFlag( MATERIAL_VAR_SELFILLUM ) )
		return false;

	const char *pszShader = pMat->GetShaderName();
	if ( !pszShader || !V_stristr( pszShader, "LightmappedGeneric" ) )
		return false;

	if ( pMat->GetMaterialVarFlag( MATERIAL_VAR_DECAL ) )
		return true;

	const char *pszName = pMat->GetName();
	if ( pszName && ( !V_strnicmp( pszName, "decals/", 7 ) || V_stristr( pszName, "decal" ) != NULL ) )
		return true;

	return false;
}

static void TrackBrushDecalMaterial( IMaterial *pMat )
{
	for ( int i = 0; i < s_BrushDecals.Count(); ++i )
	{
		if ( s_BrushDecals[i].pMaterial == pMat )
			return;
	}

	FPlus_BrushDecalEntry_t entry;
	entry.pMaterial = pMat;
	entry.origColor[0] = entry.origColor[1] = entry.origColor[2] = 1.0f;
	bool bFound = false;
	IMaterialVar *pCol = pMat->FindVar( "$color", &bFound, false );
	if ( bFound && pCol && pCol->IsDefined() && pCol->GetType() == MATERIAL_VAR_TYPE_VECTOR )
		pCol->GetVecValue( entry.origColor, 3 );
	s_BrushDecals.AddToTail( entry );
	s_vecLastBrushDecalTint.Init( -1.0f, -1.0f, -1.0f );
}

static void UpdateBrushDecalTints()
{
	if ( s_BrushDecals.Count() == 0 )
		return;

	const float flShift = ( ForwardPlus_IsEnabled() && ForwardPlusSky_IsActive() )
		? ForwardPlusSky_GetShiftAmount() : 0.0f;

	Vector targetTint( 1.0f, 1.0f, 1.0f );
	if ( flShift > 0.001f )
	{
		Vector vecOrigDir, vecOrigSun, vecOrigAmb;
		if ( ForwardPlusSky_GetOrigSunData( vecOrigDir, vecOrigSun, &vecOrigAmb ) )
		{
			Vector vecSkyAmbRatio( 1.0f, 1.0f, 1.0f );
			float flEnvToDScale = 1.0f;
			ForwardPlusSky_GetSkyAmbRatio( vecSkyAmbRatio, flEnvToDScale );

			const Vector vecOrigSurf = vecOrigSun * 0.45f + vecOrigAmb;
			const Vector vecLiveSun  = s_bHasDirectionalLight ? s_vecActiveLightColor : Vector( 0.0f, 0.0f, 0.0f );
			const Vector vecLiveAmb(
				vecOrigAmb.x * vecSkyAmbRatio.x,
				vecOrigAmb.y * vecSkyAmbRatio.y,
				vecOrigAmb.z * vecSkyAmbRatio.z );
			const Vector vecLiveSurf = vecLiveSun * 0.45f + vecLiveAmb;

			for ( int c = 0; c < 3; ++c )
			{
				const float flLinRatio = clamp( vecLiveSurf[c] / Max( vecOrigSurf[c], 0.04f ), 0.04f, 1.50f );
				// LightmappedGeneric decodes $color from sRGB -> linear before multiplying the lightmap
				const float flSRGBRatio = clamp( powf( flLinRatio, 1.0f / 2.2f ), 0.14f, 1.20f );
				targetTint[c] = Lerp( flShift, 1.0f, flSRGBRatio );
			}
		}
	}

	if ( ( targetTint - s_vecLastBrushDecalTint ).LengthSqr() < 0.000016f )
		return;

	for ( int i = 0; i < s_BrushDecals.Count(); ++i )
	{
		IMaterial *pMat = s_BrushDecals[i].pMaterial;
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;
		bool bFound = false;
		IMaterialVar *pCol = pMat->FindVar( "$color", &bFound, false );
		if ( bFound && pCol )
		{
			pCol->SetVecValue(
				s_BrushDecals[i].origColor[0] * targetTint.x,
				s_BrushDecals[i].origColor[1] * targetTint.y,
				s_BrushDecals[i].origColor[2] * targetTint.z );
		}
	}
	s_vecLastBrushDecalTint = targetTint;
}

static void ClearMaterialTracking()
{
	RestoreSkyFogCardTints();
	s_SkyFogCards.Purge();
	RestoreBrushDecalTints();
	s_BrushDecals.Purge();
	for ( int i = 0; i < s_Materials.Count(); ++i )
	{
		if ( s_Materials[i].pStockKV )
		{
			s_Materials[i].pStockKV->deleteThis();
			s_Materials[i].pStockKV = NULL;
		}
	}
	s_Materials.Purge();
	s_Cubemaps.Purge();
	s_bMaterialsUpgraded = false;
	s_flLastPCCUpdateHour = -100.0f;
	s_flLastPCCUpdateOvercast = -1.0f;
}

static bool IsMaterialExcludedFromForwardPlus( IMaterial *pMat )
{
	if ( !pMat || IsErrorMaterial( pMat ) )
		return true;

	if ( pMat->GetMaterialVarFlag( MATERIAL_VAR_NO_DRAW )
		|| pMat->GetMaterialVarFlag( MATERIAL_VAR_DECAL )
		|| pMat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE )
		|| pMat->GetMaterialVarFlag( MATERIAL_VAR_IGNOREZ )
		|| pMat->GetMaterialVarFlag( MATERIAL_VAR_WIREFRAME ) )
		return true;

	const char *pszName = pMat->GetName();
	if ( !pszName || !pszName[0] )
		return true;

	// Never override UI, HUD, skybox, particles, sprites, decals, tools, debug, or internal shader materials
	if ( !V_strnicmp( pszName, "vgui", 4 )
		|| !V_strnicmp( pszName, "hud", 3 )
		|| !V_strnicmp( pszName, "console", 7 )
		|| !V_strnicmp( pszName, "debug/", 6 )
		|| !V_strnicmp( pszName, "tools/", 6 )
		|| !V_strnicmp( pszName, "editor/", 7 )
		|| !V_strnicmp( pszName, "deferred/", 9 )
		|| !V_strnicmp( pszName, "skybox/", 7 )
		|| !V_strnicmp( pszName, "__", 2 )
		|| !V_strnicmp( pszName, "particle", 8 )
		|| !V_strnicmp( pszName, "sprites/", 8 )
		|| !V_strnicmp( pszName, "effects/", 8 )
		|| !V_strnicmp( pszName, "decals/", 7 )
		|| !V_strnicmp( pszName, "hl2rpm/weather", 14 )
		|| !V_strnicmp( pszName, "hl2rpm/deferred", 15 )
		|| !V_strnicmp( pszName, "materials/skybox/", 17 )
		|| V_stristr( pszName, "decal" ) != NULL )
		return true;

	return false;
}

static bool ClassifyForwardPlusShader( const char *pszShaderName, char *pszOutBase, size_t nBaseSize, char *pszOutTarget, size_t nTargetSize, bool &bOutModel, bool &bOutWVT )
{
	bOutModel = false;
	bOutWVT = false;
	if ( !pszShaderName || !pszShaderName[0] )
		return false;

	// Already routed
	if ( !Q_stricmp( pszShaderName, "FPLUS_BRUSH" ) || !Q_stricmp( pszShaderName, "FPLUS_MODEL" ) )
		return false;

	if ( V_stristr( pszShaderName, "LightmappedGeneric" ) )
	{
		Q_strncpy( pszOutBase, "LightmappedGeneric", nBaseSize );
		Q_strncpy( pszOutTarget, "FPLUS_BRUSH", nTargetSize );
		return true;
	}
	if ( V_stristr( pszShaderName, "WorldVertexTransition" ) )
	{
		Q_strncpy( pszOutBase, "WorldVertexTransition", nBaseSize );
		Q_strncpy( pszOutTarget, "FPLUS_BRUSH", nTargetSize );
		bOutWVT = true;
		return true;
	}
	if ( V_stristr( pszShaderName, "WorldTwoTextureBlend" ) )
	{
		Q_strncpy( pszOutBase, "WorldTwoTextureBlend", nBaseSize );
		Q_strncpy( pszOutTarget, "FPLUS_BRUSH", nTargetSize );
		bOutWVT = true;
		return true;
	}
	if ( V_stristr( pszShaderName, "ShatteredGlass" ) )
	{
		Q_strncpy( pszOutBase, "ShatteredGlass", nBaseSize );
		Q_strncpy( pszOutTarget, "FPLUS_BRUSH", nTargetSize );
		return true;
	}
	if ( V_stristr( pszShaderName, "VertexLitGeneric" ) )
	{
		Q_strncpy( pszOutBase, "VertexLitGeneric", nBaseSize );
		Q_strncpy( pszOutTarget, "FPLUS_MODEL", nTargetSize );
		bOutModel = true;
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
	char szBuf[512];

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
				{
					const char *pszTex = pTex->GetName();
					// Wave 4: Stock HDR cubemaps report ".../cX_Y_Z.hdr" from GetName(); passing ".hdr" back into
					// SetShaderAndParams causes LoadCubeMap() to append ".hdr" a second time -> ".hdr.hdr.vtf"!
					if ( !Q_stricmp( pszName, "$envmap" ) || !Q_stricmp( pszName, "$envmap_a" ) || !Q_stricmp( pszName, "$envmap_b" ) )
					{
						V_strncpy( szBuf, pszTex, sizeof( szBuf ) );
						const int nLen = V_strlen( szBuf );
						if ( nLen > 4 && !Q_stricmp( szBuf + nLen - 4, ".hdr" ) )
							szBuf[ nLen - 4 ] = '\0';
						pKV->SetString( pszName, szBuf );
					}
					else
					{
						pKV->SetString( pszName, pszTex );
					}
				}
				break;
			}
			case MATERIAL_VAR_TYPE_STRING:
			{
				const char *pszVal = pVar->GetStringValue();
				if ( pszVal && pszVal[0] )
				{
					if ( !Q_stricmp( pszName, "$envmap" ) || !Q_stricmp( pszName, "$envmap_a" ) || !Q_stricmp( pszName, "$envmap_b" ) )
					{
						V_strncpy( szBuf, pszVal, sizeof( szBuf ) );
						const int nLen = V_strlen( szBuf );
						if ( nLen > 4 && !Q_stricmp( szBuf + nLen - 4, ".hdr" ) )
							szBuf[ nLen - 4 ] = '\0';
						pKV->SetString( pszName, szBuf );
					}
					else
					{
						pKV->SetString( pszName, pszVal );
					}
				}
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
				if ( nComps == 2 )
					Q_snprintf( szBuf, sizeof( szBuf ), "[%.6g %.6g]", v[0], v[1] );
				else if ( nComps == 3 )
					Q_snprintf( szBuf, sizeof( szBuf ), "[%.6g %.6g %.6g]", v[0], v[1], v[2] );
				else if ( nComps == 4 )
					Q_snprintf( szBuf, sizeof( szBuf ), "[%.6g %.6g %.6g %.6g]", v[0], v[1], v[2], v[3] );
				else
					Q_snprintf( szBuf, sizeof( szBuf ), "%.6g", v[0] );
				pKV->SetString( pszName, szBuf );
				break;
			}
			case MATERIAL_VAR_TYPE_MATRIX:
			{
				if ( !pVar->MatrixIsIdentity() )
				{
					const float *m = pVar->GetMatrixValue().Base();
					Q_snprintf( szBuf, sizeof( szBuf ),
						"[%f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f]",
						m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7],
						m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15] );
					pKV->SetString( pszName, szBuf );
				}
				break;
			}
			default:
				break;
		}
	}

	// Preserve all VMT boolean flags that live in $flags (matching materialsystem_passthru.cpp)
	struct FlagMapping_t { MaterialVarFlags_t flag; const char *pszKey; };
	static const FlagMapping_t s_FlagMap[] =
	{
		{ MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK, "$normalmapalphaenvmapmask" },
		{ MATERIAL_VAR_BASEALPHAENVMAPMASK,      "$basealphaenvmapmask" },
		{ MATERIAL_VAR_HALFLAMBERT,              "$halflambert" },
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
		{ MATERIAL_VAR_MODEL,                    "$model" },
	};
	for ( int f = 0; f < ARRAYSIZE( s_FlagMap ); ++f )
	{
		if ( pMat->GetMaterialVarFlag( s_FlagMap[f].flag ) )
			pKV->SetInt( s_FlagMap[f].pszKey, 1 );
	}
	if ( pMat->IsTwoSided() )
		pKV->SetInt( "$nocull", 1 );

	return pKV;
}

// Auto-discover offline PBR & HD assets (matching materialsystem_passthru.cpp:1092-1149)
static void InjectAutoPBRAssets( KeyValues *pKV, bool bIsModel, bool bIsWVT, bool bCanInjectBump )
{
	if ( !pKV || !filesystem || !r_forwardplus_pbr_auto_assets.GetBool() )
		return;

	const bool bTranslucent = ( pKV->GetInt( "$translucent", 0 ) != 0 );
	const bool bAlphaTest   = ( pKV->GetInt( "$alphatest", 0 ) != 0 );
	if ( bTranslucent )
		return;

	const char *pszBase = pKV->GetString( "$basetexture", "" );
	if ( !pszBase || !pszBase[0] )
		return;

	char szClean[MAX_PATH], szPath[MAX_PATH], szFile[MAX_PATH];
	V_strncpy( szClean, pszBase, sizeof( szClean ) );
	V_FixSlashes( szClean, '/' );
	V_StripExtension( szClean, szClean, sizeof( szClean ) );

	if ( !pKV->FindKey( "$mraotexture" ) )
	{
		V_snprintf( szPath, sizeof( szPath ), "pbr/%s_mrao", szClean );
		V_snprintf( szFile, sizeof( szFile ), "materials/%s.vtf", szPath );
		if ( filesystem->FileExists( szFile, "GAME" ) )
			pKV->SetString( "$mraotexture", szPath );
	}

	// CRITICAL: Never overwrite stock Valve $bumpmap! Write auto-discovered PBR normals
	// to $pbrbumpmap (used ONLY in Mode 2 PBR), and STILL gate on bCanInjectBump so stock
	// unbumped BSP brush static meshes (which lack VERTEX_TANGENT_SPACE) are never rejected!
	const bool bHasBump = ( pKV->GetString( "$bumpmap", "" )[0] != '\0' )
		|| ( pKV->GetInt( "$ssbump", 0 ) != 0 );
	if ( bCanInjectBump && !bHasBump && !bIsWVT && !bAlphaTest && !pKV->FindKey( "$pbrbumpmap" ) )
	{
		V_snprintf( szPath, sizeof( szPath ), "pbr/%s_normal", szClean );
		V_snprintf( szFile, sizeof( szFile ), "materials/%s.vtf", szPath );
		if ( filesystem->FileExists( szFile, "GAME" ) )
			pKV->SetString( "$pbrbumpmap", szPath );
	}

	if ( !bAlphaTest && !pKV->FindKey( "$hdtexture" ) )
	{
		V_snprintf( szPath, sizeof( szPath ), "pbr/%s_delit", szClean );
		V_snprintf( szFile, sizeof( szFile ), "materials/%s.vtf", szPath );
		if ( filesystem->FileExists( szFile, "GAME" ) )
		{
			pKV->SetString( "$hdtexture", szPath );
		}
		else if ( !bIsModel )
		{
			static ConVarRef s_mat_picmip( "mat_picmip" );
			if ( !s_mat_picmip.IsValid() || s_mat_picmip.GetInt() <= 0 )
			{
				V_snprintf( szPath, sizeof( szPath ), "hd/%s", szClean );
				V_snprintf( szFile, sizeof( szFile ), "materials/%s.vtf", szPath );
				if ( filesystem->FileExists( szFile, "GAME" ) )
					pKV->SetString( "$hdtexture", szPath );
			}
		}
	}

	if ( !bIsModel && bIsWVT && !bAlphaTest && !pKV->FindKey( "$hdtexture2" ) )
	{
		const char *pszBase2 = pKV->GetString( "$basetexture2", "" );
		if ( pszBase2 && pszBase2[0] )
		{
			char szClean2[MAX_PATH];
			V_strncpy( szClean2, pszBase2, sizeof( szClean2 ) );
			V_FixSlashes( szClean2, '/' );
			V_StripExtension( szClean2, szClean2, sizeof( szClean2 ) );
			V_snprintf( szPath, sizeof( szPath ), "pbr/%s_delit", szClean2 );
			V_snprintf( szFile, sizeof( szFile ), "materials/%s.vtf", szPath );
			if ( filesystem->FileExists( szFile, "GAME" ) )
				pKV->SetString( "$hdtexture2", szPath );
		}
	}
}

// Parses a cubemap world origin from Source's patched $envmap naming convention:
//   "maps/<mapname>/c-3996_-810_137" or "maps/<mapname>/c-3996_-810_137.hdr"
static bool ParseCubemapOriginFromEnvmap( const char *pszEnvmap, int &outX, int &outY, int &outZ )
{
	if ( !pszEnvmap || !pszEnvmap[0] )
		return false;

	const char *pSlash = strrchr( pszEnvmap, '/' );
	const char *pBack  = strrchr( pszEnvmap, '\\' );
	const char *pName  = ( pBack && ( !pSlash || pBack > pSlash ) ) ? ( pBack + 1 ) : ( pSlash ? pSlash + 1 : pszEnvmap );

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

static void MeasureCubemapRoomAABB( const Vector &vecOrigin, Vector &vecBoxMin, Vector &vecBoxMax, bool &bOutOutdoor )
{
	const float flMaxDist = r_forwardplus_pcc_maxdist.GetFloat();
	const float flPad = r_forwardplus_pcc_pad.GetFloat();

	static const Vector s_Dirs[6] =
	{
		Vector(  1.0f,  0.0f,  0.0f ), Vector( -1.0f,  0.0f,  0.0f ),
		Vector(  0.0f,  1.0f,  0.0f ), Vector(  0.0f, -1.0f,  0.0f ),
		Vector(  0.0f,  0.0f,  1.0f ), Vector(  0.0f,  0.0f, -1.0f ),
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
						Vector vecDelta = trOff.endpos - vecOrigin;
						const float flLen = vecDelta.Length();
						vecStart = ( flLen > 4.0f ) ? ( vecOrigin + vecDelta * ( ( flLen - 2.0f ) / flLen ) ) : vecOrigin;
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
					d = 32.0f;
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
					d = DotProduct( tr.endpos - vecOrigin, dir );

				dists[nDists++] = clamp( d, 16.0f, flMaxDist );
			}
		}

		SortFloats( dists, nDists );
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
	box.iGIProbeIndex = ForwardPlus_FindPCCProbeByCoords( ix, iy, iz );

	const ForwardPlus_PCCProbe_t *pGIProbe = ( box.iGIProbeIndex >= 0 ) ? ForwardPlus_GetPCCProbe( box.iGIProbeIndex ) : NULL;
	if ( pGIProbe )
	{
		box.vecBoxMin = pGIProbe->vecBoxMin;
		box.vecBoxMax = pGIProbe->vecBoxMax;
		memcpy( box.obb1, pGIProbe->obb1, sizeof( box.obb1 ) );
		memcpy( box.obb2, pGIProbe->obb2, sizeof( box.obb2 ) );
		memcpy( box.obb3, pGIProbe->obb3, sizeof( box.obb3 ) );
		box.bOutdoor = pGIProbe->bOutdoor;
	}
	else
	{
		MeasureCubemapRoomAABB( box.vecOrigin, box.vecBoxMin, box.vecBoxMax, box.bOutdoor );
		ComputeOBBMatrixFromAABB( box.vecBoxMin, box.vecBoxMax, box.obb1, box.obb2, box.obb3 );
	}

	return s_Cubemaps.AddToTail( box );
}

static bool IsMaterialAlreadyTracked( IMaterial *pMat )
{
	for ( int i = 0; i < s_Materials.Count(); ++i )
	{
		if ( s_Materials[i].pMaterial == pMat )
			return true;
	}
	return false;
}

static void ScanMapMaterials( bool bIncremental )
{
	if ( !materials || !enginetrace || s_bInMaterialRestore )
		return;

	if ( !bIncremental )
	{
		ClearMaterialTracking();
		ForwardPlus_SyncPCCProbesFromMap();
	}

	int nNewBrush = 0;
	int nNewModel = 0;
	int nTotalSeen = 0;

	for ( MaterialHandle_t h = materials->FirstMaterial(); h != materials->InvalidMaterial(); h = materials->NextMaterial( h ) )
	{
		++nTotalSeen;
		IMaterial *pMat = materials->GetMaterial( h );
		if ( IsSkyHorizonFogCardMaterial( pMat ) )
		{
			TrackSkyFogCardMaterial( pMat );
			continue;
		}
		if ( IsMaterialExcludedFromForwardPlus( pMat ) )
		{
			if ( IsBrushDecalToDMaterial( pMat ) )
				TrackBrushDecalMaterial( pMat );
			continue;
		}

		if ( bIncremental && IsMaterialAlreadyTracked( pMat ) )
			continue;

		char szBaseShader[48] = "";
		char szTargetShader[32] = "";
		bool bIsModel = false;
		bool bIsWVT = false;
		if ( !ClassifyForwardPlusShader( pMat->GetShaderName(), szBaseShader, sizeof( szBaseShader ), szTargetShader, sizeof( szTargetShader ), bIsModel, bIsWVT ) )
			continue;

		// Check optional PCC cubemap coordinates & Hammer-authored parallax
		bool bAuthoredParallax = false;
		int iCubemapIdx = -1;

		bool bHasParallax = false;
		IMaterialVar *pParallaxVar = pMat->FindVar( "$envmapparallax", &bHasParallax, false );
		if ( bHasParallax && pParallaxVar && pParallaxVar->IsDefined() && pParallaxVar->GetIntValue() > 0 )
		{
			bAuthoredParallax = true;
		}

		bool bHasEnvmap = false;
		IMaterialVar *pEnvmapVar = pMat->FindVar( "$envmap", &bHasEnvmap, false );
		if ( bHasEnvmap && pEnvmapVar && pEnvmapVar->IsDefined() )
		{
			const char *pszEnvmap = NULL;
			if ( pEnvmapVar->GetType() == MATERIAL_VAR_TYPE_STRING )
				pszEnvmap = pEnvmapVar->GetStringValue();
			else if ( pEnvmapVar->GetType() == MATERIAL_VAR_TYPE_TEXTURE && pEnvmapVar->GetTextureValue() )
				pszEnvmap = pEnvmapVar->GetTextureValue()->GetName();

			int cx = 0, cy = 0, cz = 0;
			if ( ParseCubemapOriginFromEnvmap( pszEnvmap, cx, cy, cz ) )
				iCubemapIdx = FindOrAddCubemap( cx, cy, cz );
		}

		FPlus_MaterialEntry_t entry;
		entry.pMaterial = pMat;
		entry.pStockKV = BuildMaterialKeyValuesSnapshot( pMat, szBaseShader );
		Q_strncpy( entry.szTargetShader, szTargetShader, sizeof( entry.szTargetShader ) );
		entry.iCubemapIndex = iCubemapIdx;
		entry.bAuthoredParallax = bAuthoredParallax;
		entry.bIsModel = bIsModel;
		entry.bIsWVT = bIsWVT;
		entry.bOrigHasTangentSpace = bIsModel || ( ( pMat->GetVertexFormat() & VERTEX_TANGENT_SPACE ) == VERTEX_TANGENT_SPACE );
		entry.bCurrentlyUpgraded = false;
		entry.pBoundCubeA = NULL;
		entry.pBoundCubeB = NULL;
		entry.flBoundCubeBlend = -1.0f;
		s_Materials.AddToTail( entry );

		if ( bIsModel )
			++nNewModel;
		else
			++nNewBrush;
	}

	s_nLastMaterialCount = nTotalSeen;

	if ( !bIncremental || nNewBrush > 0 || nNewModel > 0 )
	{
		Msg( "[HL2RPM Forward+] Material scan (%s): +%d brush, +%d model (total %d materials, %d PCC cubemaps)\n",
			bIncremental ? "incremental" : "full", nNewBrush, nNewModel, s_Materials.Count(), s_Cubemaps.Count() );
	}
}

static void ApplyForwardPlusMaterialState( bool bEnable )
{
	if ( !materials || s_bInMaterialRestore )
		return;

	ConVarRef matSpecular( "mat_specular" );
	const bool bPCCEnable = bEnable && r_forwardplus_pcc.GetBool() && ( !matSpecular.IsValid() || matSpecular.GetBool() );

	int nUpdated = 0;
	for ( int i = 0; i < s_Materials.Count(); ++i )
	{
		FPlus_MaterialEntry_t &entry = s_Materials[i];
		IMaterial *pMat = entry.pMaterial;
		if ( !pMat || IsErrorMaterial( pMat ) || !entry.pStockKV )
			continue;

		if ( bEnable )
		{
			const bool bAlreadyFPlus = entry.bCurrentlyUpgraded
				&& !Q_stricmp( pMat->GetShaderName(), entry.szTargetShader );

			if ( !bAlreadyFPlus )
			{
				KeyValues *pKV = entry.pStockKV->MakeCopy();
				pKV->SetName( entry.szTargetShader );

				// Auto-discover offline HL2RPM PBR textures (materials/pbr/*_mrao.vtf, *_normal.vtf, *_delit.vtf)
				InjectAutoPBRAssets( pKV, entry.bIsModel, entry.bIsWVT, entry.bOrigHasTangentSpace );

				// Attach measured PCC room OBB if material has a cubemap and not Hammer-authored
				if ( bPCCEnable && !entry.bAuthoredParallax && entry.iCubemapIndex >= 0 && entry.iCubemapIndex < s_Cubemaps.Count() )
				{
					const PCC_CubemapBox_t &cube = s_Cubemaps[ entry.iCubemapIndex ];
					pKV->SetInt( "$envmapparallax", 1 );
					pKV->SetString( "$envmaporigin", VarArgs( "[%.6g %.6g %.6g]", cube.vecOrigin.x, cube.vecOrigin.y, cube.vecOrigin.z ) );
					pKV->SetString( "$envmapparallaxobb1", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb1[0], cube.obb1[1], cube.obb1[2], cube.obb1[3] ) );
					pKV->SetString( "$envmapparallaxobb2", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb2[0], cube.obb2[1], cube.obb2[2], cube.obb2[3] ) );
					pKV->SetString( "$envmapparallaxobb3", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb3[0], cube.obb3[1], cube.obb3[2], cube.obb3[3] ) );
				}
				else if ( !bPCCEnable && !entry.bAuthoredParallax )
				{
					pKV->SetInt( "$envmapparallax", 0 );
				}

				pMat->SetShaderAndParams( pKV );
				pKV->deleteThis();
				entry.bCurrentlyUpgraded = true;
				entry.pBoundCubeA = NULL;
				entry.pBoundCubeB = NULL;
				entry.flBoundCubeBlend = -1.0f;
				++nUpdated;
			}
			else if ( !entry.bAuthoredParallax && entry.iCubemapIndex >= 0 && entry.iCubemapIndex < s_Cubemaps.Count() )
			{
				// Live toggle of $envmapparallax without full SetShaderAndParams
				bool bFound = false;
				IMaterialVar *pP = pMat->FindVar( "$envmapparallax", &bFound, false );
				const int iDesired = bPCCEnable ? 1 : 0;
				if ( bFound && pP && pP->GetIntValue() != iDesired )
				{
					if ( bPCCEnable )
					{
						const PCC_CubemapBox_t &cube = s_Cubemaps[ entry.iCubemapIndex ];
						IMaterialVar *pOrg = pMat->FindVar( "$envmaporigin", &bFound, false );
						if ( bFound && pOrg ) pOrg->SetVecValue( cube.vecOrigin.x, cube.vecOrigin.y, cube.vecOrigin.z );
						IMaterialVar *pO1 = pMat->FindVar( "$envmapparallaxobb1", &bFound, false );
						if ( bFound && pO1 ) pO1->SetVecValue( cube.obb1, 4 );
						IMaterialVar *pO2 = pMat->FindVar( "$envmapparallaxobb2", &bFound, false );
						if ( bFound && pO2 ) pO2->SetVecValue( cube.obb2, 4 );
						IMaterialVar *pO3 = pMat->FindVar( "$envmapparallaxobb3", &bFound, false );
						if ( bFound && pO3 ) pO3->SetVecValue( cube.obb3, 4 );
					}
					pP->SetIntValue( iDesired );
					pMat->RefreshPreservingMaterialVars();
					++nUpdated;
				}
			}
		}
		else if ( entry.bCurrentlyUpgraded )
		{
			// Restore original stock LightmappedGeneric / WVT / VertexLitGeneric material for Classic Forward!
			KeyValues *pKV = entry.pStockKV->MakeCopy();
			pMat->SetShaderAndParams( pKV );
			pKV->deleteThis();
			entry.bCurrentlyUpgraded = false;
			entry.pBoundCubeA = NULL;
			entry.pBoundCubeB = NULL;
			entry.flBoundCubeBlend = -1.0f;
			++nUpdated;
		}
	}

	s_bMaterialsUpgraded = bEnable;
	s_bMaterialsDirty = false;
	s_flLastPCCUpdateHour = -100.0f;
	if ( !bEnable )
	{
		RestoreSkyFogCardTints();
		RestoreBrushDecalTints();
	}

	if ( nUpdated > 0 )
	{
		Msg( "[HL2RPM Forward+] Material routing %s (%d materials switched, PCC=%d)\n",
			bEnable ? "ENABLED (FPLUS_BRUSH + FPLUS_MODEL)" : "RESTORED (Classic Forward)",
			nUpdated, bPCCEnable ? 1 : 0 );
	}
}

// Fast per-material ToD PCC cubemap texture pointer update (zero Refresh() cost!)
static void UpdatePerMaterialToDCubemaps( float flHour, float flOvercast )
{
	if ( !s_bMaterialsUpgraded || !r_forwardplus_pcc.GetBool() || ForwardPlus_IsCapturingCubemaps() )
		return;

	if ( fabsf( flHour - s_flLastPCCUpdateHour ) < 0.02f && fabsf( flOvercast - s_flLastPCCUpdateOvercast ) < 0.02f )
		return;

	s_flLastPCCUpdateHour = flHour;
	s_flLastPCCUpdateOvercast = flOvercast;

	// Refresh GI probe links if a PCC bake recently completed
	for ( int c = 0; c < s_Cubemaps.Count(); ++c )
	{
		if ( s_Cubemaps[c].iGIProbeIndex < 0 )
			s_Cubemaps[c].iGIProbeIndex = ForwardPlus_FindPCCProbeByCoords( s_Cubemaps[c].ix, s_Cubemaps[c].iy, s_Cubemaps[c].iz );
	}

	for ( int i = 0; i < s_Materials.Count(); ++i )
	{
		FPlus_MaterialEntry_t &entry = s_Materials[i];
		if ( !entry.bCurrentlyUpgraded || entry.iCubemapIndex < 0 || entry.iCubemapIndex >= s_Cubemaps.Count() )
			continue;

		const int iProbe = s_Cubemaps[ entry.iCubemapIndex ].iGIProbeIndex;
		if ( iProbe < 0 )
			continue;

		ITexture *pTexA = NULL;
		ITexture *pTexB = NULL;
		float flBlend = 0.0f;
		if ( !ForwardPlus_GetToDCubemaps( iProbe, flHour, flOvercast, &pTexA, &pTexB, &flBlend ) )
			continue;

		IMaterial *pMat = entry.pMaterial;
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;

		bool bFound = false;
		if ( pTexA && pTexA != entry.pBoundCubeA )
		{
			IMaterialVar *pVarA = pMat->FindVar( "$envmap_a", &bFound, false );
			if ( bFound && pVarA )
				pVarA->SetTextureValue( pTexA );
			entry.pBoundCubeA = pTexA;
		}
		if ( pTexB && pTexB != entry.pBoundCubeB )
		{
			IMaterialVar *pVarB = pMat->FindVar( "$envmap_b", &bFound, false );
			if ( bFound && pVarB )
				pVarB->SetTextureValue( pTexB );
			entry.pBoundCubeB = pTexB;
		}
		if ( fabsf( flBlend - entry.flBoundCubeBlend ) > 0.004f )
		{
			IMaterialVar *pVarBlend = pMat->FindVar( "$envmap_tod_blend", &bFound, false );
			if ( bFound && pVarBlend )
				pVarBlend->SetFloatValue( flBlend );
			entry.flBoundCubeBlend = flBlend;
		}
	}
}

// ---------------------------------------------------------------------------
// F1 Light Editor & CLightingManager Frame Hooks (called from viewrender.cpp)
// ---------------------------------------------------------------------------
void ForwardPlus_ApplyEditorView( CViewSetup &view, bool bBuildingCubemaps )
{
	CLightingEditor *pLightEditor = GetLightingEditor();
	if ( !pLightEditor )
		return;

	if ( pLightEditor->IsEditorActive() && !bBuildingCubemaps )
		pLightEditor->GetEditorView( &view.origin, &view.angles );
	else
		pLightEditor->SetEditorView( &view.origin, &view.angles );
}

static void ComputeViewCameraBasis( const CViewSetup &view, Vector &outFwd, Vector &outRightTan, Vector &outUpTan )
{
	const float flTanHalfFovX = tanf( DEG2RAD( clamp( view.fov, 1.0f, 170.0f ) * 0.5f ) );
	const float flTanHalfFovY = flTanHalfFovX / Max( view.m_flAspectRatio, 0.01f );
	Vector camFwd, camRight, camUp;
	AngleVectors( view.angles, &camFwd, &camRight, &camUp );
	outFwd      = camFwd;
	outRightTan = camRight * flTanHalfFovX;
	outUpTan    = camUp * flTanHalfFovY;
}

static bool ResolveActiveDirectionalLighting( bool &bOutCloseLightning )
{
	bOutCloseLightning = false;

	const ForwardPlus_SkyState_t &sky = ForwardPlusSky_GetState();
	if ( sky.bStaticInterior )
	{
		s_bHasDirectionalLight = false;
		s_vecActiveLightColor.Init( 0.0f, 0.0f, 0.0f );
		s_vecSkyAmbHigh = sky.vecSkyZenith;
		s_vecSkyAmbLow  = sky.vecGroundAmbient;
		return false;
	}

	Vector vecToLight( 0.0f, 0.0f, 1.0f );
	Vector vecLightCol( 1.0f, 0.96f, 0.90f );
	bool bCastsShadows = false;

	if ( sky.bActive )
	{
		vecToLight      = sky.vecLightDir;
		vecLightCol     = sky.vecSunColor;
		s_vecSkyAmbHigh = sky.vecSkyZenith;
		s_vecSkyAmbLow  = sky.vecGroundAmbient;
		bCastsShadows   = sky.bLightCastsShadows;
	}
	else if ( g_pWorldLights )
	{
		Vector vecSunTravel, vecSunCol, vecAmb;
		if ( g_pWorldLights->GetSunLight( vecSunTravel, vecSunCol, &vecAmb ) )
		{
			vecToLight      = -vecSunTravel;
			vecLightCol     = vecSunCol;
			s_vecSkyAmbHigh = vecAmb;
			s_vecSkyAmbLow  = vecAmb * 0.45f;
			bCastsShadows   = true;
		}
	}

	// Close-strike lightning temporarily hijacks CSM direction for dramatic real-time bolt shadows!
	C_WeatherSystem *pWS = GetWeatherSystem();
	if ( pWS && pWS->IsActive() && pWS->IsCloseLightningStrike() && pWS->GetLightningFlashLight() > 0.05f )
	{
		vecToLight = pWS->GetBoltLightDir();
		if ( !sky.bActive )
		{
			const float flFlash = pWS->GetLightningFlashLight();
			vecLightCol += Vector( 0.72f, 0.86f, 1.0f ) * ( flFlash * 2.4f );
		}
		bCastsShadows = true;
		bOutCloseLightning = true;
	}

	// Allow F1 global light editor override if actively edited
	CLightingEditor *pEditor = GetLightingEditor();
	if ( pEditor && pEditor->IsEditorLightingActive() && pEditor->GetKVGlobalLight() != NULL )
	{
		const lightData_Global_t &edGlobal = pEditor->GetGlobalState();
		if ( edGlobal.bEnabled )
		{
			vecToLight      = edGlobal.vecLight.AsVector3D();
			vecLightCol     = edGlobal.diff.AsVector3D();
			s_vecSkyAmbHigh = edGlobal.ambh.AsVector3D();
			s_vecSkyAmbLow  = edGlobal.ambl.AsVector3D();
			bCastsShadows   = edGlobal.bShadow;
		}
		else
		{
			bCastsShadows = false;
			vecLightCol.Init( 0.0f, 0.0f, 0.0f );
		}
	}

	if ( vecToLight.LengthSqr() < 1e-4f )
	{
		s_bHasDirectionalLight = false;
		s_vecActiveLightColor.Init( 0.0f, 0.0f, 0.0f );
		return false;
	}

	VectorNormalize( vecToLight );
	const float flMinSunZ = ( ForwardPlusSky_GetShiftAmount() <= 0.001f ) ? 0.03f : 0.10f;
	if ( vecToLight.z < flMinSunZ )
	{
		vecToLight.z = flMinSunZ;
		VectorNormalize( vecToLight );
	}

	s_vecActiveLightDir = vecToLight;
	s_vecActiveLightColor = vecLightCol;
	const float flLum = vecLightCol.x + vecLightCol.y + vecLightCol.z;
	s_bHasDirectionalLight = ( flLum > 0.001f ) && ( bCastsShadows || sky.bActive );
	return bCastsShadows && s_bHasDirectionalLight;
}

static void SnapshotFogParams( const fogparams_t &src, FPlus_NativeFogSnapshot_t &dst )
{
	dst.bEnable        = ( src.enable != false );
	dst.bBlend         = ( src.blend != false );
	dst.vecDirPrimary  = src.dirPrimary;
	dst.colorPrimary   = src.colorPrimary.Get();
	dst.colorSecondary = src.colorSecondary.Get();
	dst.flStart        = src.start;
	dst.flEnd          = src.end;
	dst.flMaxDensity   = src.maxdensity;
	dst.flFarZ         = src.farz;
}

static void CaptureNativeFogBaselineIfNeeded()
{
	if ( s_bNativeFogCaptured )
		return;
	C_BasePlayer *pPl = C_BasePlayer::GetLocalPlayer();
	if ( !pPl )
		return;

	memset( &s_NativeWorldFog, 0, sizeof( s_NativeWorldFog ) );
	memset( &s_NativeSkyFog, 0, sizeof( s_NativeSkyFog ) );
	if ( fogparams_t *pWorldFog = pPl->GetFogParams() )
		SnapshotFogParams( *pWorldFog, s_NativeWorldFog );
	SnapshotFogParams( pPl->m_Local.m_skybox3d.fog, s_NativeSkyFog );
	s_bNativeFogCaptured = true;
}

bool ForwardPlus_BeginViewFrame( const CViewSetup &mainView )
{
	s_bCLightingActiveThisFrame = false;
	if ( !ForwardPlus_IsEnabled() )
		return false;

	CaptureNativeFogBaselineIfNeeded();

	// 1. Build camera view-proj & screen-to-world matrices (matching ProcessDeferredGlobals)
	VMatrix matPerspective, matView, matViewProj, matScreenToWorld;
	matView.Identity();
	matView.SetupMatrixOrgAngles( vec3_origin, mainView.angles );
	MatrixSourceToDeviceSpace( matView );
	matView = matView.Transpose3x3();
	Vector viewPos;
	Vector3DMultiply( matView, mainView.origin, viewPos );
	matView.SetTranslation( -viewPos );

	if ( mainView.m_bOffCenter )
	{
		MatrixBuildPerspectiveOffCenterX( matPerspective, mainView.fov, mainView.m_flAspectRatio,
			mainView.zNear, mainView.zFar, mainView.m_flOffCenterBottom, mainView.m_flOffCenterTop,
			mainView.m_flOffCenterLeft, mainView.m_flOffCenterRight );
	}
	else
	{
		MatrixBuildPerspectiveX( matPerspective, mainView.fov, mainView.m_flAspectRatio,
			mainView.zNear, mainView.zFar );
	}
	MatrixMultiply( matPerspective, matView, matViewProj );
	MatrixInverseGeneral( matViewProj, matScreenToWorld );

	// Cache camera basis for forwardPlusData_t & HL2RPM_FPLUS_SKY
	ComputeViewCameraBasis( mainView, s_vecFrameCamFwd, s_vecFrameCamRightTan, s_vecFrameCamUpTan );
	s_vecFrameEyePos      = mainView.origin;
	s_flFrameZNear        = mainView.zNear;
	s_flFrameZFar         = mainView.zFar;

	// 2. Update Forward+ Skybox & Time-of-Day / Weather state BEFORE CSkyboxView draws!
	ForwardPlusSky_UpdateFrame( mainView );
	const ForwardPlus_SkyState_t &sky = ForwardPlusSky_GetState();

	// Resolve active ToD / F1 directional light & sky ambient early so CSkyboxView & decals have real lighting!
	bool bCloseLightningUnused = false;
	ResolveActiveDirectionalLighting( bCloseLightningUnused );

	// Modulate Valve's UnlitGeneric 3D-skybox horizon fog cards & unrouted LightmappedGeneric brush decals when shifted
	UpdateSkyFogCardTints();
	UpdateBrushDecalTints();

	// 3. Update Per-ToD .fpgi indirect GI blend into _rt_FPlusGIActive
	ForwardPlusGI_Update(
		sky.flHourOfDay,
		sky.flOvercast,
		sky.vecSunDir,
		sky.vecSunColor,
		sky.vecSkyZenith,
		sky.vecSkyHorizon,
		sky.bStaticInterior );

	// 4. Update per-material ToD PCC cubemap texture links (cheap when hour unchanged)
	UpdatePerMaterialToDCubemaps( sky.flHourOfDay, sky.flOvercast );

	// 5. Push camera basis & live ToD lighting early to IDeferredExtension (before CSkyboxView)
	{
		int rtW = Max( mainView.width, 1 ), rtH = Max( mainView.height, 1 );
		if ( materials )
		{
			CMatRenderContextPtr pRC( materials );
			pRC->GetRenderTargetDimensions( rtW, rtH );
			if ( rtW <= 0 ) rtW = Max( mainView.width, 1 );
			if ( rtH <= 0 ) rtH = Max( mainView.height, 1 );
		}
		C_WeatherSystem *pWS = GetWeatherSystem();
		const float flEnvWorldScale = ( pWS && pWS->IsActive() ) ? pWS->GetEnvLightScale() : ( sky.bActive ? Lerp( sky.flNightFactor, 1.0f, 0.12f ) : 1.0f );

		Vector vecOrigToSun( 0.0f, 0.0f, 1.0f ), vecOrigSunColHDR( 0.0f, 0.0f, 0.0f ), vecOrigSkyAmbHDR( 0.12f, 0.14f, 0.16f );
		const bool bHasOrigSun = ForwardPlusSky_GetOrigSunData( vecOrigToSun, vecOrigSunColHDR, &vecOrigSkyAmbHDR );
		const float flShift = ForwardPlusSky_GetShiftAmount();
		Vector vecSkyAmbRatio( 1.0f, 1.0f, 1.0f );
		float flEnvToDScale = 1.0f;
		ForwardPlusSky_GetSkyAmbRatio( vecSkyAmbRatio, flEnvToDScale );

		forwardPlusData_t preData;
		preData.bActive           = true;
		preData.iShadingMode      = clamp( r_forwardplus_shading.GetInt(), 0, 2 );
		preData.bDebugCascades    = r_forwardplus_csm_debug.GetBool();
		preData.bCapturingCubemap = ForwardPlus_IsCapturingCubemaps();
		preData.bUsePBRDelit      = r_forwardplus_pbr_delit.GetBool();
		preData.vecSunDir.Init( s_vecActiveLightDir.x, s_vecActiveLightDir.y, s_vecActiveLightDir.z, sky.flNightFactor );
		preData.vecSunColor.Init( s_vecActiveLightColor.x, s_vecActiveLightColor.y, s_vecActiveLightColor.z, s_bHasDirectionalLight ? 1.0f : 0.0f );
		preData.vecSkyAmbientHigh.Init( s_vecSkyAmbHigh.x, s_vecSkyAmbHigh.y, s_vecSkyAmbHigh.z, flEnvWorldScale );
		preData.vecSkyAmbientLow.Init( s_vecSkyAmbLow.x, s_vecSkyAmbLow.y, s_vecSkyAmbLow.z, sky.bActive ? sky.flExposure : 1.0f );
		preData.vecEyePos.Init( s_vecFrameEyePos.x, s_vecFrameEyePos.y, s_vecFrameEyePos.z, gpGlobals ? gpGlobals->curtime : 0.0f );
		preData.vecCamForward.Init( s_vecFrameCamFwd.x, s_vecFrameCamFwd.y, s_vecFrameCamFwd.z, 4000.0f );
		preData.vecCamRightTan.Init( s_vecFrameCamRightTan.x, s_vecFrameCamRightTan.y, s_vecFrameCamRightTan.z, s_flFrameZNear );
		preData.vecCamUpTan.Init( s_vecFrameCamUpTan.x, s_vecFrameCamUpTan.y, s_vecFrameCamUpTan.z, s_flFrameZFar );
		preData.vecViewRect.Init(
			(float)mainView.x / (float)rtW,
			(float)mainView.y / (float)rtH,
			(float)mainView.width / (float)rtW,
			(float)mainView.height / (float)rtH );
		preData.matOrigSunViewProj = s_matOrigSunWorldToTex;
		preData.vecOrigSunDir.Init( vecOrigToSun.x, vecOrigToSun.y, vecOrigToSun.z, ( bHasOrigSun && s_bOrigSunValid ) ? 1.0f : 0.0f );
		preData.vecOrigSunColorHDR.Init( vecOrigSunColHDR.x, vecOrigSunColHDR.y, vecOrigSunColHDR.z, flShift );
		preData.vecOrigSunParams   = s_vecOrigSunParams;
		preData.vecSkyAmbRatio.Init( vecSkyAmbRatio.x, vecSkyAmbRatio.y, vecSkyAmbRatio.z, flEnvToDScale );
		preData.vecOrigSkyAmbHDR.Init( vecOrigSkyAmbHDR.x, vecOrigSkyAmbHDR.y, vecOrigSkyAmbHDR.z, 0.0f );
		preData.pOrigSunDepthTex   = ( bHasOrigSun && s_bOrigSunValid ) ? ForwardPlus_GetOrigSunDepthTexture() : NULL;
		FPLUS_QUEUE_FIRE( CommitForwardPlusData, preData );
	}

	// 6. Hook CLightingManager (F1 lights + dynamic lights)
	if ( GetLightingManager() )
	{
		GetLightingManager()->SetRenderConstants( matScreenToWorld, mainView );
		GetLightingManager()->LightSetup( mainView );
		s_bCLightingActiveThisFrame = true;
	}

	return s_bCLightingActiveThisFrame;
}

void ForwardPlus_EndViewFrame()
{
	if ( !s_bCLightingActiveThisFrame )
		return;

	if ( CLightingEditor *pLightEditor = GetLightingEditor() )
		pLightEditor->OnRender();

	if ( GetLightingManager() )
		GetLightingManager()->LightTearDown();

	s_bCLightingActiveThisFrame = false;
}

// ---------------------------------------------------------------------------
// Stage 1: Unified 4-Cascade CSM Atlas (Black Mesa CSM 2.0 style)
// ---------------------------------------------------------------------------
static bool IsCascadeStaticMode( int iCascade, int nActiveCascades )
{
	if ( nActiveCascades < 2 || iCascade != nActiveCascades - 1 )
		return false;

	const int iMode = r_forwardplus_csm_static_cascade.GetInt();
	if ( iMode == 2 )
		return true;
	if ( iMode == 1 )
		return ( r_csm_quality.GetInt() <= 2 && nActiveCascades >= 3 );
	return false;
}

static bool ShouldUpdateDynamicCascade( int iCascade, const cascade_t &c, const CViewSetup &mainView,
	const Vector &vecViewFwd, const Vector &vecLightDir, bool bForceNow, bool bStormOvercast )
{
	const FPlusCascadeCache_t &st = s_Cascades[iCascade];
	if ( bForceNow || !st.bValid || st.bWasStatic || !r_forwardplus_csm_stagger.GetBool() )
		return true;

	const int iAge = gpGlobals->framecount - st.iLastFrame;
	static const int s_iOvercastInt[4] = { 4, 15, 31, 53 };
	const int iInterval = bStormOvercast ? Max( c.iUpdateInterval, s_iOvercastInt[iCascade] ) : c.iUpdateInterval;
	if ( iAge >= iInterval )
		return true;

	// Camera translation check
	const float flMoveTol = ( iCascade == 0 ) ? 2.0f : Max( 16.0f, c.flSplitFar * 0.04f );
	if ( ( mainView.origin - st.vecViewPos ).LengthSqr() > flMoveTol * flMoveTol )
		return true;

	// Camera rotation check
	const float flTurnDot = ( iCascade == 0 ) ? 0.99998f : 0.9925f;
	if ( DotProduct( vecViewFwd, st.vecViewFwd ) < flTurnDot )
		return true;

	// Sun/moon/lightning direction change
	if ( DotProduct( vecLightDir, st.vecLightDir ) < 0.999995f )
		return true;

	if ( fabsf( mainView.fov - st.flFov ) > 0.5f || fabsf( c.flSplitFar - st.flSplitFar ) > 1.0f )
		return true;

	return false;
}

int ForwardPlus_PrepareCSMFrame( const CViewSetup &mainView, ForwardPlus_CSMCascadeView_t outCascades[FORWARDPLUS_CSM_MAX_CASCADES] )
{
	s_bCSMActiveThisFrame = false;
	s_nActiveCascades = 0;

	for ( int i = 0; i < FORWARDPLUS_CSM_MAX_CASCADES; ++i )
	{
		memset( &outCascades[i], 0, sizeof( outCascades[i] ) );
		outCascades[i].iCascade = i;
	}

	if ( !ForwardPlus_IsDynamicShadowsEnabled() || !r_forwardplus_csm.GetBool() || !s_bCSMRTsReady )
		return 0;

	// 1. Determine active directional light from ForwardPlusSky -> C_WeatherSystem -> WorldLights
	bool bCloseLightning = false;
	if ( !ResolveActiveDirectionalLighting( bCloseLightning ) )
		return 0;

	if ( bCloseLightning != s_bWasCloseLightning )
	{
		s_bForceCSMRebuild = true;
		s_bWasCloseLightning = bCloseLightning;
	}

	const Vector &vecToLight = s_vecActiveLightDir;
	C_WeatherSystem *pWS = GetWeatherSystem();

	// 2. Reuse cascade_t.cpp splits & quality presets (r_csm_quality 0..5)
	UpdateCascadeSplits( mainView.zNear, mainView.fov, mainView.m_flAspectRatio );
	const int nActive = clamp( GetActiveCascadeCount(), 1, FORWARDPLUS_CSM_MAX_CASCADES );
	s_nActiveCascades = nActive;
	s_flMaxCSMShadowDist = GetCascadeInfo( nActive - 1 ).flSplitFar;

	Vector vecViewFwd;
	AngleVectors( mainView.angles, &vecViewFwd );

	// Light camera looks FROM light toward world (-vecToLight)
	QAngle angLight;
	VectorAngles( -vecToLight, angLight );
	Vector lightFwd, lightRight, lightUp;
	AngleVectors( angLight, &lightFwd, &lightRight, &lightUp );

	Vector vecWorldMins, vecWorldMaxs;
	const bool bHasWorldBounds = DeferredOcclusion_GetPlayableWorldBounds( vecWorldMins, vecWorldMaxs );

	const bool bStormOvercast = ( !bCloseLightning ) && pWS && pWS->IsActive()
		&& ( pWS->GetParams().flCloudCoverage >= 0.90f ) && ( pWS->GetParams().flSunIntensity <= 0.14f );

	// 3. Staggering + max-1-distant-cascade/frame budget (matching viewrender_deferred.cpp:6956-6999)
	bool bWantDraw[FORWARDPLUS_CSM_MAX_CASCADES] = { false, false, false, false };
	int iBestDistant = -1;
	float flBestUrgency = -1.0f;

	for ( int i = 0; i < nActive; ++i )
	{
		const cascade_t &c = GetCascadeInfo( i );
		const bool bStatic = IsCascadeStaticMode( i, nActive );
		const FPlusCascadeCache_t &st = s_Cascades[i];

		if ( bStatic )
		{
			const bool bNeedStatic = s_bForceCSMRebuild || !st.bValid || !st.bWasStatic
				|| ( DotProduct( vecToLight, st.vecLightDir ) < 0.999999f );
			bWantDraw[i] = bNeedStatic;
			continue;
		}

		const bool bUrgent = ( i == 0 ) || s_bForceCSMRebuild || bCloseLightning || !st.bValid || st.bWasStatic
			|| !r_forwardplus_csm_stagger.GetBool()
			|| fabsf( mainView.fov - st.flFov ) > 0.5f || fabsf( c.flSplitFar - st.flSplitFar ) > 1.0f;

		if ( bUrgent )
		{
			bWantDraw[i] = ShouldUpdateDynamicCascade( i, c, mainView, vecViewFwd, vecToLight,
				s_bForceCSMRebuild || bCloseLightning, bStormOvercast );
			continue;
		}

		if ( !ShouldUpdateDynamicCascade( i, c, mainView, vecViewFwd, vecToLight, false, bStormOvercast ) )
			continue;

		const float flUrgency = (float)( gpGlobals->framecount - st.iLastFrame ) / (float)Max( c.iUpdateInterval, 1 )
			+ (float)( nActive - i ) * 0.05f;
		if ( flUrgency > flBestUrgency )
		{
			flBestUrgency = flUrgency;
			iBestDistant = i;
		}
	}
	if ( iBestDistant >= 0 )
		bWantDraw[ iBestDistant ] = true;

	// 4. Compute cascade-centered ortho views with negative zNear + double-precision texel/depth snapping
	const float flTanX = tanf( DEG2RAD( clamp( mainView.fov, 1.0f, 170.0f ) * 0.5f ) );
	const float flTanY = flTanX / Max( mainView.m_flAspectRatio, 0.01f );
	const float k2 = flTanX * flTanX + flTanY * flTanY;

	for ( int i = 0; i < nActive; ++i )
	{
		const cascade_t &c = GetCascadeInfo( i );
		const bool bStatic = IsCascadeStaticMode( i, nActive );
		ForwardPlus_CSMCascadeView_t &cv = outCascades[i];

		cv.iCascade    = i;
		cv.iViewportX  = c.iViewport_x;
		cv.iViewportY  = c.iViewport_y;
		cv.iResolution = c.iResolution;
		cv.angSun      = angLight;
		cv.bShouldDraw = bWantDraw[i];
		cv.bStaticOnly = bStatic;

		if ( !cv.bShouldDraw )
			continue;

		Vector vecOrigin;
		float flHalfOrtho;

		if ( bStatic && bHasWorldBounds )
		{
			// Black Mesa CSM 2.0 Static Cascade: covers entire playable map bounds
			vecOrigin = ( vecWorldMins + vecWorldMaxs ) * 0.5f;
			const float flMapRadius = ( vecWorldMaxs - vecWorldMins ).Length() * 0.5f;
			flHalfOrtho = clamp( ceilf( ( flMapRadius + 128.0f ) / 64.0f ) * 64.0f, 512.0f, 6144.0f );
		}
		else
		{
			// View-frustum slice bounding sphere (viewrender_deferred.cpp:4203-4229)
			const float n = c.flSplitNear;
			const float f = Max( c.flSplitFar, n + 1.0f );
			float flSphereCenter = 0.5f * ( n + f ) * ( 1.0f + k2 );
			float flSphereRadius;
			if ( flSphereCenter >= f )
			{
				flSphereCenter = f;
				flSphereRadius = Max( f * sqrtf( k2 ), sqrtf( ( f - n ) * ( f - n ) + n * n * k2 ) );
			}
			else
			{
				flSphereRadius = sqrtf( ( f - flSphereCenter ) * ( f - flSphereCenter ) + f * f * k2 );
			}

			flSphereRadius = ceilf( flSphereRadius / 16.0f ) * 16.0f;
			flSphereRadius *= (float)c.iResolution / (float)Max( c.iResolution - 8, 64 );

			vecOrigin = mainView.origin + vecViewFwd * flSphereCenter;
			flHalfOrtho = flSphereRadius;
		}

		// Tightly fit cascade Z range [-flBack, +flFront] to playable world bounds projected onto lightFwd
		// Negative zNear keeps ortho camera centered at the cascade -> static props with fademaxdist are NEVER culled!
		float flBack  = c.flOriginOffset;
		float flFront = flHalfOrtho + 2048.0f;
		if ( bHasWorldBounds )
		{
			float flMinProj = FLT_MAX;
			float flMaxProj = -FLT_MAX;
			for ( int cornerIdx = 0; cornerIdx < 8; ++cornerIdx )
			{
				const Vector corner(
					( cornerIdx & 1 ) ? vecWorldMaxs.x : vecWorldMins.x,
					( cornerIdx & 2 ) ? vecWorldMaxs.y : vecWorldMins.y,
					( cornerIdx & 4 ) ? vecWorldMaxs.z : vecWorldMins.z );
				const float p = DotProduct( corner - vecOrigin, lightFwd );
				flMinProj = Min( flMinProj, p );
				flMaxProj = Max( flMaxProj, p );
			}
			flBack  = clamp( ceilf( ( Max( -flMinProj, flHalfOrtho ) + 256.0f ) / 256.0f ) * 256.0f, 512.0f, c.flOriginOffset );
			flFront = clamp( ceilf( ( Max(  flMaxProj, flHalfOrtho ) + 256.0f ) / 256.0f ) * 256.0f, 512.0f, flHalfOrtho + 2048.0f );
		}

		const float flZNear = -flBack;
		const float flZFar  = flFront;
		const float flZRange = Max( flZFar - flZNear, 1.0f );

		// Double-precision light-space texel & depth-step snapping (zero shadow shimmer!)
		const double flTexel = ( 2.0 * (double)flHalfOrtho ) / (double)Max( c.iResolution, 1 );
		const double flDepthStep = (double)flZRange / s_flCSMDepthScalar;
		const double ox = vecOrigin.x, oy = vecOrigin.y, oz = vecOrigin.z;
		double r = (double)lightRight.x * ox + (double)lightRight.y * oy + (double)lightRight.z * oz;
		double u = (double)lightUp.x    * ox + (double)lightUp.y    * oy + (double)lightUp.z    * oz;
		double f = (double)lightFwd.x   * ox + (double)lightFwd.y   * oy + (double)lightFwd.z   * oz;
		r = floor( r / flTexel ) * flTexel;
		u = floor( u / flTexel ) * flTexel;
		if ( flDepthStep > 0.0 )
			f = floor( f / flDepthStep ) * flDepthStep;
		vecOrigin.x = (float)( r * lightRight.x + u * lightUp.x + f * lightFwd.x );
		vecOrigin.y = (float)( r * lightRight.y + u * lightUp.y + f * lightFwd.y );
		vecOrigin.z = (float)( r * lightRight.z + u * lightUp.z + f * lightFwd.z );

		const float flTexelWorld   = (float)flTexel;
		const float flOneTexelDepth = flTexelWorld / flZRange;
		const float flMinDepthStep = (float)( 1.5 / s_flCSMDepthScalar );

		cv.vecOrigin   = vecOrigin;
		cv.flHalfExtent = flHalfOrtho;
		cv.flZNear     = flZNear;
		cv.flZFar      = flZFar;
		cv.flSlopeBias = r_forwardplus_csm_slope_bias.GetFloat();
		cv.flConstBias = Max( flOneTexelDepth * r_forwardplus_csm_const_bias.GetFloat(), flMinDepthStep );

		// Record update metadata
		FPlusCascadeCache_t &st = s_Cascades[i];
		st.bWasStatic   = bStatic;
		st.iLastFrame   = gpGlobals->framecount;
		st.vecViewPos   = mainView.origin;
		st.vecViewFwd   = vecViewFwd;
		st.vecLightDir  = vecToLight;
		st.flFov        = mainView.fov;
		st.flSplitFar   = c.flSplitFar;
		st.flHalfExtent = flHalfOrtho;
	}

	s_bForceCSMRebuild = false;
	s_bCSMActiveThisFrame = true;
	return nActive;
}

void ForwardPlus_RecordCSMMatrix( int iCascade, const ForwardPlus_CSMCascadeView_t &cv, const VMatrix &matWorldToProj )
{
	if ( iCascade < 0 || iCascade >= FORWARDPLUS_CSM_MAX_CASCADES )
		return;

	VMatrix screenToTex;
	MatrixBuildScale( screenToTex, 0.5f, -0.5f, 1.0f );
	// D3D9 half-texel alignment in tile-local UV (matches viewrender_deferred.cpp:4398-4402)
	screenToTex[0][3] = 0.5f + 0.5f / (float)Max( cv.iResolution, 1 );
	screenToTex[1][3] = 0.5f + 0.5f / (float)Max( cv.iResolution, 1 );

	FPlusCascadeCache_t &st = s_Cascades[iCascade];
	MatrixMultiply( screenToTex, matWorldToProj, st.matWorldToTex );

	st.vecUVTransform.Init(
		(float)cv.iViewportX  / (float)kCSMAtlasRes,
		(float)cv.iViewportY  / (float)kCSMAtlasRes,
		(float)cv.iResolution / (float)kCSMAtlasRes,
		(float)cv.iResolution / (float)kCSMAtlasRes );

	const float flTexelWorld   = ( 2.0f * cv.flHalfExtent ) / (float)Max( cv.iResolution, 1 );
	const float flZRange       = Max( cv.flZFar - cv.flZNear, 1.0f );
	const float flOneTexelDepth = flTexelWorld / flZRange;

	// x = constBias, y = slopeBias, z = normalOffsetWorld, w = filterRadiusAtlasUV
	st.vecBiasParams.Init(
		flOneTexelDepth * 0.12f,
		flOneTexelDepth * 0.25f,
		flTexelWorld * 0.45f,
		1.35f / (float)kCSMAtlasRes );
	st.bValid = true;
}

// ---------------------------------------------------------------------------
// Stage 5: Active Dynamic Lights (up to 16) + Lamp Shadow Atlas (up to 4-8)
// ---------------------------------------------------------------------------
struct FPlusLightCandidate_t
{
	forwardPlusLight_t data;
	const def_light_t *pDefLight;
	QAngle angLight;
	float  flFovDeg;
	float  flScore;
	int    iExcludeEnt;
	bool   bWantsShadow;
	bool   bHighPriority;
};

static float EvalDefLightStyle( def_light_t *l )
{
	if ( !l || !l->HasLightstyle() )
		return 1.0f;
	const float flTime = gpGlobals ? gpGlobals->curtime : 0.0f;
	const float flWave = 0.5f + 0.5f * sinf( flTime * Max( l->flStyle_Speed, 0.1f ) * 6.2831853f + (float)l->iStyleSeed * 0.137f );
	return clamp( 1.0f - l->flStyle_Amount * ( 1.0f - flWave ), 0.05f, 1.0f );
}

int ForwardPlus_PrepareLampShadows( const CViewSetup &mainView, ForwardPlus_LampShadowView_t outLamps[FORWARDPLUS_MAX_SHADOW_LAMPS] )
{
	s_FrameLights = forwardPlusLights_t();
	s_nActiveVolumetricLights = 0;

	for ( int i = 0; i < FORWARDPLUS_MAX_SHADOW_LAMPS; ++i )
	{
		memset( &outLamps[i], 0, sizeof( outLamps[i] ) );
		outLamps[i].iSlot = i;
		outLamps[i].iExcludeEntIndex = -1;
	}

	if ( !ForwardPlus_IsEnabled() )
		return 0;

	Vector camFwd;
	AngleVectors( mainView.angles, &camFwd );

	CUtlVector< FPlusLightCandidate_t > cands;

	// 1. Collect all active F1 / entity / temp lights from CLightingManager
	if ( GetLightingManager() )
	{
		CUtlVector< def_light_t* > allDefLights;
		GetLightingManager()->GetAllDeferredLights( allDefLights );

		for ( int i = 0; i < allDefLights.Count(); ++i )
		{
			def_light_t *l = allDefLights[i];
			if ( !l || l->flRadius <= 2.0f || !( l->iFlags & DEFLIGHT_ENABLED ) )
				continue;
			if ( !l->IsPoint() && !l->IsSpot() )
				continue;

			const float flDist = ( l->pos - mainView.origin ).Length();
			float flDistFade = 1.0f;
			if ( l->iVisible_Dist > 0 )
				flDistFade = 1.0f - clamp( ( flDist - (float)l->iVisible_Dist ) / Max( (float)l->iVisible_Range, 1.0f ), 0.0f, 1.0f );
			else if ( flDist > l->flRadius + 3000.0f )
				continue;

			const float flMasterFade = flDistFade * EvalDefLightStyle( l );
			if ( flMasterFade <= 0.002f )
				continue;

			const Vector colDiff = l->col_diffuse * flMasterFade;
			const Vector colAmb  = l->col_ambient * flMasterFade;
			const float flLum = 0.2126f * colDiff.x + 0.7152f * colDiff.y + 0.0722f * colDiff.z
				+ 0.35f * ( 0.2126f * colAmb.x + 0.7152f * colAmb.y + 0.0722f * colAmb.z );
			if ( flLum <= 0.002f )
				continue;

			const Vector vecDirToLight = ( l->pos - mainView.origin ) / Max( flDist, 1.0f );
			const float flAhead = 0.55f + 0.45f * clamp( DotProduct( vecDirToLight, camFwd ), -1.0f, 1.0f );
			float flScore = flLum * flAhead * ( l->flRadius / Max( flDist + 96.0f, 96.0f ) );
			if ( l->bEditorLocked || l->HasShadow() )
				flScore *= 1.5f;

			FPlusLightCandidate_t cand;
			memset( &cand, 0, sizeof( cand ) );
			cand.pDefLight     = l;
			cand.flScore       = flScore;
			cand.iExcludeEnt   = l->iShadowExcludeEntIndex;
			cand.bWantsShadow  = l->IsSpot() && l->HasShadow() && ( l->GetFOV() <= 155.0f );
			cand.bHighPriority = l->bEditorLocked || l->IsHighPriorityShadow();

			cand.data.posRadius.Init( l->pos.x, l->pos.y, l->pos.z, l->flRadius );
			cand.data.diffPower.Init( colDiff.x, colDiff.y, colDiff.z, l->flFalloffPower );
			cand.data.iShadowIndex = -1;
			cand.data.flSourceRadius = clamp( l->flRadius * 0.025f, 3.0f, 18.0f );
			float flVolStr = 0.0f;
			if ( l->HasVolumetrics() )
			{
				const float flVolFadeStart = Max( l->flRadius * 1.8f, 512.0f );
				const float flVolFadeEnd   = flVolFadeStart + 1200.0f;
				const float flVolFade      = 1.0f - clamp( ( flDist - flVolFadeStart ) / ( flVolFadeEnd - flVolFadeStart ), 0.0f, 1.0f );
				flVolStr = ( l->IsSpot() ? 1.0f : 0.55f ) * flVolFade * flMasterFade;
			}
			cand.data.flVolumetricStrength = flVolStr;

			if ( l->IsSpot() )
			{
				Vector fwd;
				AngleVectors( l->ang, &fwd );
				cand.data.ambAux.Init( colAmb.x, colAmb.y, colAmb.z, l->flSpotCone_Outer );
				cand.data.spotDirInner.Init( -fwd.x, -fwd.y, -fwd.z, l->flSpotCone_Inner );
				cand.data.iFlags = 1;
				cand.angLight = l->ang;
				cand.flFovDeg = clamp( l->GetFOV(), 20.0f, 150.0f );
			}
			else
			{
				cand.data.ambAux.Init( colAmb.x, colAmb.y, colAmb.z, 0.0f );
				cand.data.spotDirInner.Init( 0.0f, 0.0f, 1.0f, -2.0f );
				cand.data.iFlags = 0;

				// For shadowed point lights in atlas, aim wide shadow cone toward camera / downward
				Vector vecAim = mainView.origin - l->pos;
				if ( vecAim.LengthSqr() < 16.0f )
					vecAim.Init( 0.0f, 0.0f, -1.0f );
				else
					VectorNormalize( vecAim );
				VectorAngles( vecAim, cand.angLight );
				cand.flFovDeg = 125.0f;
			}

			cands.AddToTail( cand );
		}
	}

	// 2. Collect active engine dlights (muzzle flashes, explosions, flares, light_dynamic) directly!
	if ( effects )
	{
		dlight_t *pDLights[MAX_DLIGHTS];
		const int nDL = effects->CL_GetActiveDLights( pDLights );
		const float flNow = gpGlobals ? gpGlobals->curtime : 0.0f;
		for ( int i = 0; i < nDL; ++i )
		{
			const dlight_t *dl = pDLights[i];
			if ( !dl || dl->die < flNow || dl->GetRadius() <= 4.0f )
				continue;

			Vector col(
				TexLightToLinear( dl->color.r, dl->color.exponent ),
				TexLightToLinear( dl->color.g, dl->color.exponent ),
				TexLightToLinear( dl->color.b, dl->color.exponent ) );
			const float flMaxC = Max( col.x, Max( col.y, col.z ) );
			if ( flMaxC <= 0.005f )
				continue;
			if ( flMaxC > 3.5f )
				col *= ( 3.5f / flMaxC );

			const float flDist = ( dl->origin - mainView.origin ).Length();
			const float flRad = Max( dl->GetRadius(), 16.0f );
			if ( flDist > flRad + 2500.0f )
				continue;

			const float flLift = ( flDist < 56.0f ) ? 2.0f : clamp( flRad * 0.08f, 4.0f, 20.0f );
			const Vector vecPos = dl->origin + Vector( 0.0f, 0.0f, flLift );

			FPlusLightCandidate_t cand;
			memset( &cand, 0, sizeof( cand ) );
			cand.pDefLight = NULL;
			cand.flScore = flMaxC * ( flRad / Max( flDist + 64.0f, 64.0f ) ) * 1.4f;
			cand.iExcludeEnt = -1;
			cand.bWantsShadow = false;
			cand.data.posRadius.Init( vecPos.x, vecPos.y, vecPos.z, flRad );
			cand.data.diffPower.Init( col.x, col.y, col.z, 1.6f );
			cand.data.iShadowIndex = -1;
			cand.data.flSourceRadius = 5.0f;
			cand.data.flVolumetricStrength = 0.0f;

			const bool bSpot = ( dl->m_OuterAngle > 0.0f ) && ( dl->m_Direction.LengthSqr() > 0.01f );
			if ( bSpot )
			{
				Vector dir = dl->m_Direction;
				VectorNormalize( dir );
				const float flOuterDeg = clamp( dl->m_OuterAngle * 2.0f, 4.0f, 170.0f );
				const float flInnerDeg = clamp( Min( dl->m_InnerAngle * 2.0f, flOuterDeg - 1.0f ), 1.0f, flOuterDeg );
				cand.data.ambAux.Init( 0.0f, 0.0f, 0.0f, SPOT_DEGREE_TO_RAD( flOuterDeg ) );
				cand.data.spotDirInner.Init( -dir.x, -dir.y, -dir.z, SPOT_DEGREE_TO_RAD( flInnerDeg ) );
				cand.data.iFlags = 1;
			}
			else
			{
				cand.data.ambAux.Init( 0.0f, 0.0f, 0.0f, 0.0f );
				cand.data.spotDirInner.Init( 0.0f, 0.0f, 1.0f, -2.0f );
				cand.data.iFlags = 0;
			}
			cands.AddToTail( cand );
		}
	}

	// Note (Wave 3): Static BSP map lamps are ALWAYS preserved at 100% authentic Valve fidelity in
	// FPLUS_BRUSH (TEXTURE_LIGHTMAP_BUMPED s12) and FPLUS_MODEL (cAmbientCube / vSpecular), so we do NOT
	// re-inject static BSP lamps as dynamic lights here (which would double-light indoor rooms!).

	// 3. Partial selection sort for top FPLUS_MAX_LIGHTS (16)
	const int nTake = Min( cands.Count(), FPLUS_MAX_LIGHTS );
	for ( int i = 0; i < nTake; ++i )
	{
		int iBest = i;
		for ( int j = i + 1; j < cands.Count(); ++j )
		{
			if ( cands[j].flScore > cands[iBest].flScore )
				iBest = j;
		}
		if ( iBest != i )
			V_swap( cands[i], cands[iBest] );
	}

	// 5. Assign shadow atlas tiles based on r_forwardplus_lamp_shadows (0..3)
	const int iLampShadowMode = ForwardPlus_IsDynamicShadowsEnabled() && s_bLampRTsReady
		? r_forwardplus_lamp_shadows.GetInt() : 0;
	int nMaxShadowLamps = 0;
	if ( iLampShadowMode == 1 )      nMaxShadowLamps = 2;
	else if ( iLampShadowMode == 2 ) nMaxShadowLamps = 4;
	else if ( iLampShadowMode >= 3 ) nMaxShadowLamps = 8;

	// Count how many selected lights actually want shadows so 4x1024 is used whenever <=4 shadowed lamps exist!
	int nShadowWanted = 0;
	for ( int i = 0; i < nTake && nShadowWanted < nMaxShadowLamps; ++i )
	{
		if ( cands[i].bWantsShadow )
			++nShadowWanted;
	}

	const bool bUse4x1024 = ( nShadowWanted <= 4 );
	const int  iTileRes   = bUse4x1024 ? 1024 : 512;
	const int  iTilesPerRow = kLampAtlasRes / iTileRes; // 2 for 1024, 4 for 512

	const int iVolLightQ = clamp( r_forwardplus_volumetrics_lights.GetInt(), 0, 3 );
	const int nMaxVolLights = ( iVolLightQ <= 0 ) ? 0 : ( ( iVolLightQ == 1 ) ? 2 : ( ( iVolLightQ == 2 ) ? 4 : 6 ) );

	int nShadowAssigned = 0;
	for ( int i = 0; i < nTake; ++i )
	{
		FPlusLightCandidate_t &cand = cands[i];
		s_FrameLights.lights[i] = cand.data;

		if ( cand.data.flVolumetricStrength > 0.001f )
		{
			if ( s_nActiveVolumetricLights < nMaxVolLights )
				++s_nActiveVolumetricLights;
			else
				s_FrameLights.lights[i].flVolumetricStrength = 0.0f;
		}

		if ( cand.bWantsShadow && nShadowAssigned < nMaxShadowLamps )
		{
			const int iSlot = nShadowAssigned++;
			s_FrameLights.lights[i].iShadowIndex = iSlot;

			const int tileX = ( iSlot % iTilesPerRow ) * iTileRes;
			const int tileY = ( iSlot / iTilesPerRow ) * iTileRes;

			FPlusLampSlotCache_t &sc = s_LampSlots[iSlot];
			const bool bSameLight = sc.bValid && ( sc.pLight == cand.pDefLight )
				&& ( sc.vecPos.DistToSqr( cand.data.posRadius.AsVector3D() ) < 0.25f )
				&& ( fabsf( sc.angDir.x - cand.angLight.x ) < 0.05f )
				&& ( fabsf( sc.angDir.y - cand.angLight.y ) < 0.05f )
				&& ( fabsf( sc.flFov - cand.flFovDeg ) < 0.1f )
				&& ( fabsf( sc.flRadius - cand.data.posRadius.w ) < 1.0f )
				&& ( (int)( sc.vecAtlasRect.z * kLampAtlasRes + 0.5f ) == iTileRes );

			// Refresh slot 0..1 every frame for moving entities; stagger distant slots 2..7 every 2-4 frames
			const int iAge = gpGlobals->framecount - sc.iLastFrame;
			const int iMaxAge = ( iSlot < 2 ) ? 1 : ( ( iSlot < 4 ) ? 2 : 4 );
			const bool bShouldDraw = !bSameLight || cand.bHighPriority || ( iAge >= iMaxAge );

			ForwardPlus_LampShadowView_t &lv = outLamps[iSlot];
			lv.iSlot            = iSlot;
			lv.iViewportX       = tileX;
			lv.iViewportY       = tileY;
			lv.iResolution      = iTileRes;
			lv.vecOrigin        = cand.data.posRadius.AsVector3D();
			lv.angLamp          = cand.angLight;
			lv.flFovDeg         = cand.flFovDeg;
			lv.flZNear          = DEFLIGHT_SPOT_ZNEAR;
			lv.flZFar           = Max( cand.data.posRadius.w, DEFLIGHT_SPOT_ZNEAR + 16.0f );
			lv.flSlopeBias      = 1.6f;
			lv.flConstBias      = (float)( 2.0 / s_flLampDepthScalar );
			lv.iExcludeEntIndex = cand.iExcludeEnt;
			lv.bShouldDraw      = bShouldDraw;

			if ( bShouldDraw )
			{
				sc.pLight     = cand.pDefLight;
				sc.vecPos     = lv.vecOrigin;
				sc.angDir     = lv.angLamp;
				sc.flFov      = lv.flFovDeg;
				sc.flRadius   = cand.data.posRadius.w;
				sc.iLastFrame = gpGlobals->framecount;
			}
			else
			{
				// Reuse cached matrix from previous frame
				s_FrameLights.lampShadows[iSlot].matWorldToTex = sc.matWorldToTex;
				s_FrameLights.lampShadows[iSlot].vecAtlasRect  = sc.vecAtlasRect;
				s_FrameLights.lampShadows[iSlot].vecBiasParams = sc.vecBiasParams;
			}
		}
	}

	s_FrameLights.iLightCount  = nTake;
	s_FrameLights.iShadowCount = nShadowAssigned;
	return nShadowAssigned;
}

void ForwardPlus_RecordLampShadowMatrix( int iSlot, const ForwardPlus_LampShadowView_t &lv, const VMatrix &matWorldToProj )
{
	if ( iSlot < 0 || iSlot >= FORWARDPLUS_MAX_SHADOW_LAMPS )
		return;

	VMatrix screenToTex;
	MatrixBuildScale( screenToTex, 0.5f, -0.5f, 1.0f );
	screenToTex[0][3] = 0.5f + 0.5f / (float)Max( lv.iResolution, 1 );
	screenToTex[1][3] = 0.5f + 0.5f / (float)Max( lv.iResolution, 1 );

	FPlusLampSlotCache_t &sc = s_LampSlots[iSlot];
	MatrixMultiply( screenToTex, matWorldToProj, sc.matWorldToTex );
	sc.vecAtlasRect.Init(
		(float)lv.iViewportX  / (float)kLampAtlasRes,
		(float)lv.iViewportY  / (float)kLampAtlasRes,
		(float)lv.iResolution / (float)kLampAtlasRes,
		(float)lv.iResolution / (float)kLampAtlasRes );
	sc.vecBiasParams.Init(
		0.00045f,
		0.9f,
		1.0f / (float)kLampAtlasRes,
		1.0f );
	sc.bValid = true;

	s_FrameLights.lampShadows[iSlot].matWorldToTex = sc.matWorldToTex;
	s_FrameLights.lampShadows[iSlot].vecAtlasRect  = sc.vecAtlasRect;
	s_FrameLights.lampShadows[iSlot].vecBiasParams = sc.vecBiasParams;
}

// ---------------------------------------------------------------------------
// Stage 4: Rain Occlusion Map (1024x1024 ortho Z-only)
// ---------------------------------------------------------------------------
bool ForwardPlus_PrepareRainMap( const CViewSetup &mainView, ForwardPlus_RainMapView_t &outRain )
{
	memset( &outRain, 0, sizeof( outRain ) );
	if ( !ForwardPlus_WantsRainMap() )
		return false;

	const float flNow = gpGlobals ? gpGlobals->curtime : 0.0f;
	const float flMoveDistSq = ( mainView.origin - s_vecRainMapCenter ).Length2DSqr();
	const bool bNeedUpdate = !s_bRainMapValid
		|| ( flMoveDistSq > 256.0f * 256.0f )
		|| ( flNow - s_flRainMapLastTime > 1.0f )
		|| ( flNow < s_flRainMapLastTime );

	outRain.iResolution = kRainMapRes;
	outRain.flSize      = kRainMapWorldSize;
	outRain.flZNear     = 0.0f;
	outRain.flZFar      = kRainMapZFar;
	outRain.angDown.Init( 90.0f, 0.0f, 0.0f );
	outRain.bShouldDraw = bNeedUpdate;

	if ( bNeedUpdate )
	{
		// Snap center to 32u grid for stability
		const float sx = floorf( mainView.origin.x / 32.0f + 0.5f ) * 32.0f;
		const float sy = floorf( mainView.origin.y / 32.0f + 0.5f ) * 32.0f;
		const float sz = mainView.origin.z;
		outRain.vecCenter.Init( sx, sy, sz );
		outRain.vecOrigin = outRain.vecCenter + Vector( 0.0f, 0.0f, kRainMapHeightAbove );
		s_vecRainMapCenter  = outRain.vecCenter;
		s_flRainMapLastTime = flNow;
	}
	else
	{
		outRain.vecCenter = s_vecRainMapCenter;
		outRain.vecOrigin = s_vecRainMapCenter + Vector( 0.0f, 0.0f, kRainMapHeightAbove );
	}

	return true;
}

void ForwardPlus_RecordRainMapMatrix( const ForwardPlus_RainMapView_t &rv, const VMatrix &matWorldToProj )
{
	VMatrix screenToTex;
	MatrixBuildScale( screenToTex, 0.5f, -0.5f, 1.0f );
	screenToTex[0][3] = 0.5f + 0.5f / (float)Max( rv.iResolution, 1 );
	screenToTex[1][3] = 0.5f + 0.5f / (float)Max( rv.iResolution, 1 );
	MatrixMultiply( screenToTex, matWorldToProj, s_matRainMap );
	s_bRainMapValid = true;
}

// ---------------------------------------------------------------------------
// Wave 3: 1-Time Static Original-Sun Depth Map (0.00 ms/frame after bake!)
// ---------------------------------------------------------------------------
bool ForwardPlus_PrepareOrigSunDepth( const CViewSetup &mainView, ForwardPlus_OrigSunView_t &outOrig )
{
	memset( &outOrig, 0, sizeof( outOrig ) );
	if ( s_bOrigSunRendered || !s_bOrigSunRTsReady || !ForwardPlus_IsEnabled() )
		return false;

	// Wait up to 4 frames for CDeferredWorldMeshSystem::PreRender() & local player to finish init so
	// watertight s_ShadowHullMeshes + playable bounds (excluding 3D skybox area) are guaranteed ready!
	if ( s_nOrigSunWaitFrames < 4 )
	{
		const bool bWantWorldMesh = ( DeferredWorldMesh_Mode() > 0 );
		if ( ( bWantWorldMesh && !DeferredWorldMesh_IsReady() ) || C_BasePlayer::GetLocalPlayer() == NULL )
		{
			++s_nOrigSunWaitFrames;
			return false;
		}
	}

	Vector vecOrigToSun( 0.0f, 0.0f, 1.0f );
	Vector vecOrigSunColHDR( 0.0f, 0.0f, 0.0f );
	Vector vecOrigSkyAmbHDR( 0.0f, 0.0f, 0.0f );
	const bool bHasOrigSun = !ForwardPlusSky_IsStaticInterior()
		&& ForwardPlusSky_GetOrigSunData( vecOrigToSun, vecOrigSunColHDR, &vecOrigSkyAmbHDR );
	if ( !bHasOrigSun || vecOrigToSun.LengthSqr() < 1e-4f || vecOrigSunColHDR.LengthSqr() < 1e-6f )
	{
		s_bOrigSunRendered = true;
		s_bOrigSunValid = false;
		return false;
	}

	VectorNormalize( vecOrigToSun );
	if ( vecOrigToSun.z < 0.03f )
	{
		vecOrigToSun.z = 0.03f;
		VectorNormalize( vecOrigToSun );
	}

	QAngle angOrigSun;
	VectorAngles( -vecOrigToSun, angOrigSun );
	Vector lightFwd, lightRight, lightUp;
	AngleVectors( angOrigSun, &lightFwd, &lightRight, &lightUp );

	Vector vecWorldMins, vecWorldMaxs;
	if ( !DeferredOcclusion_GetPlayableWorldBounds( vecWorldMins, vecWorldMaxs ) )
	{
		vecWorldMins = mainView.origin - Vector( 4096.0f, 4096.0f, 2048.0f );
		vecWorldMaxs = mainView.origin + Vector( 4096.0f, 4096.0f, 2048.0f );
	}

	const Vector vecCenter = ( vecWorldMins + vecWorldMaxs ) * 0.5f;
	float flMinR = FLT_MAX, flMaxR = -FLT_MAX;
	float flMinU = FLT_MAX, flMaxU = -FLT_MAX;
	float flMinF = FLT_MAX, flMaxF = -FLT_MAX;

	// Prefer tight per-cell static world geometry projection inside playable bounds (cuts empty diagonal AABB corners!)
	if ( !DeferredWorldMesh_ProjectBoundsInRegion(
		vecWorldMins, vecWorldMaxs, lightRight, lightUp, lightFwd, vecCenter,
		flMinR, flMaxR, flMinU, flMaxU, flMinF, flMaxF ) )
	{
		for ( int cornerIdx = 0; cornerIdx < 8; ++cornerIdx )
		{
			const Vector corner(
				( cornerIdx & 1 ) ? vecWorldMaxs.x : vecWorldMins.x,
				( cornerIdx & 2 ) ? vecWorldMaxs.y : vecWorldMins.y,
				( cornerIdx & 4 ) ? vecWorldMaxs.z : vecWorldMins.z );
			const Vector delta = corner - vecCenter;
			const float r = DotProduct( delta, lightRight );
			const float u = DotProduct( delta, lightUp );
			const float f = DotProduct( delta, lightFwd );
			flMinR = Min( flMinR, r ); flMaxR = Max( flMaxR, r );
			flMinU = Min( flMinU, u ); flMaxU = Max( flMaxU, u );
			flMinF = Min( flMinF, f ); flMaxF = Max( flMaxF, f );
		}
	}

	const float flMidR = 0.5f * ( flMinR + flMaxR );
	const float flMidU = 0.5f * ( flMinU + flMaxU );
	const float flMidF = 0.5f * ( flMinF + flMaxF );
	const float flHalfR = 0.5f * ( flMaxR - flMinR );
	const float flHalfU = 0.5f * ( flMaxU - flMinU );
	const float flHalfF = 0.5f * ( flMaxF - flMinF );
	const Vector vecTightOrigin = vecCenter + lightRight * flMidR + lightUp * flMidU + lightFwd * flMidF;

	const float flHalfExtent = clamp( ceilf( ( Max( flHalfR, flHalfU ) + 128.0f ) / 32.0f ) * 32.0f, 512.0f, 16384.0f );

	const float flBack   = Max( flHalfF, 512.0f ) + 256.0f;
	const float flFront  = Max( flHalfF, 512.0f ) + 256.0f;
	const float flZNear  = -flBack;
	const float flZFar   = flFront;
	const float flZRange = Max( flZFar - flZNear, 1.0f );

	const float flTexelWorld    = ( 2.0f * flHalfExtent ) / (float)kOrigSunRes;
	const float flOneTexelDepth = flTexelWorld / flZRange;

	outOrig.vecOrigin    = vecTightOrigin;
	outOrig.angSun       = angOrigSun;
	outOrig.flHalfExtent = flHalfExtent;
	outOrig.flZNear      = flZNear;
	outOrig.flZFar       = flZFar;
	outOrig.flSlopeBias  = 1.65f;
	outOrig.flConstBias  = Max( flOneTexelDepth * 1.25f, (float)( 4.0 / s_flCSMDepthScalar ) );
	outOrig.iResolution  = kOrigSunRes;
	outOrig.bShouldDraw  = true;

	s_bOrigSunRendered = true;
	return true;
}

void ForwardPlus_RecordOrigSunMatrix( const ForwardPlus_OrigSunView_t &ov, const VMatrix &matWorldToProj )
{
	VMatrix screenToTex;
	MatrixBuildScale( screenToTex, 0.5f, -0.5f, 1.0f );
	screenToTex[0][3] = 0.5f + 0.5f / (float)Max( ov.iResolution, 1 );
	screenToTex[1][3] = 0.5f + 0.5f / (float)Max( ov.iResolution, 1 );
	MatrixMultiply( screenToTex, matWorldToProj, s_matOrigSunWorldToTex );

	const float flWorldSpan     = 2.0f * ov.flHalfExtent;
	const float flTexelWorld    = flWorldSpan / (float)Max( ov.iResolution, 1 );
	const float flZRange        = Max( ov.flZFar - ov.flZNear, 1.0f );
	const float flOneTexelDepth = flTexelWorld / flZRange;

	float flSunSpreadDeg = 0.0f;
	if ( g_pWorldLights )
	{
		Vector vDummyDir, vDummyCol;
		g_pWorldLights->GetSunLight( vDummyDir, vDummyCol, NULL, &flSunSpreadDeg );
	}
	// Keep 5-tap PCF radius compact (~1 VRAD luxel, 1.25..2.25 texels) so grazing flat piers never self-shadow!
	const float flLuxelTexels = 12.0f / Max( flTexelWorld, 1.0f );
	const float flSpreadMul   = 1.0f + clamp( ( flSunSpreadDeg - 1.5f ) * 0.10f, 0.0f, 0.35f );
	const float flBlurTexels  = clamp( flLuxelTexels * flSpreadMul, 1.25f, 2.25f );
	const float flOrigSunBias = clamp( Max( 0.0012f, 2.2f * flOneTexelDepth ), 0.0012f, 0.015f );

	// x = invOrigSunTexSize, y = texelWorld (for normal-offset scaling), z = blurTexels, w = receiverDepthBias
	s_vecOrigSunParams.Init(
		1.0f / (float)Max( ov.iResolution, 1 ),
		flTexelWorld,
		flBlurTexels,
		flOrigSunBias );
	s_flOrigSunWorldSpan = flWorldSpan;
	s_bOrigSunValid = true;

	Msg( "[HL2RPM Forward+] Baked static _rt_FPlusOrigSunDepth (%dx%d, span=%.0fu, texel=%.2fu, blur=%.2ftx, bias=%.5f, z=[%.0f..%.0f])\n",
		ov.iResolution, ov.iResolution, flWorldSpan, flTexelWorld, flBlurTexels, flOrigSunBias, ov.flZNear, ov.flZFar );
}

// ---------------------------------------------------------------------------
// Cross-DLL Shader Commit (IDeferredExtension)
// ---------------------------------------------------------------------------
void ForwardPlus_CommitFrameToShaders( const CViewSetup &mainView )
{
	if ( !ForwardPlus_IsEnabled() )
		return;

	const ForwardPlus_SkyState_t &sky = ForwardPlusSky_GetState();
	const ForwardPlus_GIGridInfo_t &gi = ForwardPlusGI_GetGridInfo();
	C_WeatherSystem *pWS = GetWeatherSystem();

	forwardPlusData_t data;
	data.bActive             = true;
	data.iShadingMode        = clamp( r_forwardplus_shading.GetInt(), 0, 2 );
	data.bDebugCascades      = r_forwardplus_csm_debug.GetBool();
	data.bGIEnabled          = r_forwardplus_gi.GetBool() && gi.bValid && ( ForwardPlusGI_GetActiveAtlas() != NULL );
	data.bCSMValid           = ForwardPlus_IsCSMActive();
	data.bRainMapValid       = s_bRainMapValid && ForwardPlus_WantsRainMap();
	data.bCapturingCubemap   = ForwardPlus_IsCapturingCubemaps();
	data.bUsePBRDelit        = r_forwardplus_pbr_delit.GetBool();
	data.iActiveCascadeCount = data.bCSMValid ? s_nActiveCascades : 0;

	for ( int i = 0; i < FPLUS_MAX_CASCADES; ++i )
	{
		if ( i < data.iActiveCascadeCount && s_Cascades[i].bValid )
		{
			data.matCSMWorldToTex[i]  = s_Cascades[i].matWorldToTex;
			data.vecCSMUVTransform[i] = s_Cascades[i].vecUVTransform;
			data.vecCSMBiasParams[i]  = s_Cascades[i].vecBiasParams;
		}
		else
		{
			data.matCSMWorldToTex[i].Identity();
			data.vecCSMUVTransform[i].Init( 0.0f, 0.0f, 0.0f, 0.0f );
			data.vecCSMBiasParams[i].Init( 0.0005f, 0.002f, 1.0f, 1.5f / (float)kCSMAtlasRes );
		}
	}
	data.vecCSMAtlasInfo.Init(
		1.0f / (float)kCSMAtlasRes,
		1.0f / (float)kCSMAtlasRes,
		s_flMaxCSMShadowDist,
		data.bCSMValid ? 1.0f : 0.0f );

	// Dual sun shadow style (0 = Crisp 4-CSM, 1 = Soft HL2 VRAD-style dynamic penumbra via SunSpreadAngle)
	float flSunSpreadDeg = 0.0f;
	if ( g_pWorldLights )
	{
		Vector vDummyDir, vDummyCol;
		g_pWorldLights->GetSunLight( vDummyDir, vDummyCol, NULL, &flSunSpreadDeg );
	}
	const float flEffectiveSpreadDeg = clamp( ( flSunSpreadDeg > 0.5f ? flSunSpreadDeg : 2.8f ) + sky.flOvercast * 2.2f, 1.8f, 6.0f );
	const float flSunSpreadTan = tanf( DEG2RAD( flEffectiveSpreadDeg ) );
	data.vecCSMStyleParams.Init(
		(float)clamp( r_forwardplus_csm_style.GetInt(), 0, 1 ),
		flSunSpreadTan,
		2.2f,
		14.0f );

	// Directional light + sky ambient fallback
	data.vecSunDir.Init( s_vecActiveLightDir.x, s_vecActiveLightDir.y, s_vecActiveLightDir.z, sky.flNightFactor );
	data.vecSunColor.Init( s_vecActiveLightColor.x, s_vecActiveLightColor.y, s_vecActiveLightColor.z, s_bHasDirectionalLight ? 1.0f : 0.0f );

	const float flEnvWorldScale = ( pWS && pWS->IsActive() ) ? pWS->GetEnvLightScale() : ( sky.bActive ? Lerp( sky.flNightFactor, 1.0f, 0.12f ) : 1.0f );
	const float flSkyVisRainScale = ( gi.flSkyVisRainScale > 0.0f ) ? gi.flSkyVisRainScale : flEnvWorldScale;
	data.vecSkyAmbientHigh.Init( s_vecSkyAmbHigh.x, s_vecSkyAmbHigh.y, s_vecSkyAmbHigh.z, flSkyVisRainScale );
	data.vecSkyAmbientLow.Init( s_vecSkyAmbLow.x, s_vecSkyAmbLow.y, s_vecSkyAmbLow.z, sky.bActive ? sky.flExposure : 1.0f );

	// .fpgi 3D SH grid metadata
	data.vecGIOrigin.Init( gi.vecGridOrigin.x, gi.vecGridOrigin.y, gi.vecGridOrigin.z, data.bGIEnabled ? 1.0f : 0.0f );
	data.vecGIInvExtent.Init( gi.vecGridInvExtent.x, gi.vecGridInvExtent.y, gi.vecGridInvExtent.z, 1.0f );
	data.vecGIDims.Init( (float)Max( gi.nDims[0], 1 ), (float)Max( gi.nDims[1], 1 ), (float)Max( gi.nDims[2], 1 ), (float)Max( gi.nSlicesPerRow, 1 ) );
	const float flGIW = (float)Max( gi.nAtlasWidth, 1 );
	const float flGIH = (float)Max( gi.nAtlasHeight, 1 );
	data.vecGIAtlasInfo.Init( 1.0f / flGIW, 1.0f / flGIH, flGIW, flGIH );

	// Global nearest Per-ToD PCC cubemap pair (for FPLUS_MODEL dynamic entities & fallback)
	ITexture *pGlobalCubeA = NULL;
	ITexture *pGlobalCubeB = NULL;
	float flGlobalCubeBlend = 0.0f;
	if ( r_forwardplus_pcc.GetBool() && !data.bCapturingCubemap )
	{
		ForwardPlus_GetToDCubemapsForPos( mainView.origin, sky.flHourOfDay, sky.flOvercast, &pGlobalCubeA, &pGlobalCubeB, &flGlobalCubeBlend );
	}
	const bool bHasBakedToDCube = ( pGlobalCubeA != NULL );
	data.vecPCCParams.Init(
		flGlobalCubeBlend,
		5.0f,
		( r_forwardplus_pcc.GetBool() && !data.bCapturingCubemap ) ? 1.0f : 0.0f,
		bHasBakedToDCube ? 1.0f : flEnvWorldScale );

	// Weather wetness, puddles, rain map & lightning
	const float flCurTime = gpGlobals ? gpGlobals->curtime : 0.0f;
	if ( pWS && pWS->IsActive() )
	{
		data.vecWeatherParams.Init( pWS->GetParams().flRain, pWS->GetWetness(), pWS->GetPuddles(), flCurTime );
		const Vector &vFlashDir = pWS->GetLightningFlashDir();
		data.vecLightning.Init( vFlashDir.x, vFlashDir.y, vFlashDir.z, pWS->GetLightningFlash() );
	}
	else
	{
		data.vecWeatherParams.Init( 0.0f, 0.0f, 0.0f, flCurTime );
		data.vecLightning.Init( sky.vecFlashDir.x, sky.vecFlashDir.y, sky.vecFlashDir.z, sky.flFlashIntensity );
	}
	data.matRainMap = s_matRainMap;
	data.vecRainMapParams.Init( 0.0004f, kRainMapWorldSize, 1.0f / (float)kRainMapRes, kRainMapZFar );

	// Camera basis & projection info
	data.vecEyePos.Init( s_vecFrameEyePos.x, s_vecFrameEyePos.y, s_vecFrameEyePos.z, flCurTime );
	data.vecCamForward.Init( s_vecFrameCamFwd.x, s_vecFrameCamFwd.y, s_vecFrameCamFwd.z, 4000.0f );
	data.vecCamRightTan.Init( s_vecFrameCamRightTan.x, s_vecFrameCamRightTan.y, s_vecFrameCamRightTan.z, s_flFrameZNear );
	data.vecCamUpTan.Init( s_vecFrameCamUpTan.x, s_vecFrameCamUpTan.y, s_vecFrameCamUpTan.z, s_flFrameZFar );

	// Atmospheric fog & volumetric settings (zero synthetic height-fog layer at native ToD!)
	const float flShift       = ForwardPlusSky_GetShiftAmount();
	const float flVolStrength = clamp( ( pWS && pWS->IsActive() ) ? pWS->GetParams().flVolumetricDensity : 0.25f, 0.0f, 1.5f );
	const float flRawFogDens  = ( pWS && pWS->IsActive() ) ? pWS->GetParams().flFogDensity : sky.flFogDensity;
	const float flFogDens     = sky.bActive ? ( flRawFogDens * flShift ) : flRawFogDens;
	const float flFogFalloff  = ( pWS && pWS->IsActive() ) ? pWS->GetParams().flFogHeightFalloff : 0.35f;
	data.vecFogColor.Init( sky.vecFogColor.x, sky.vecFogColor.y, sky.vecFogColor.z, sky.bActive ? ( sky.flFogMaxDensity * flShift ) : sky.flFogMaxDensity );
	data.vecFogParams.Init( flFogDens, flFogFalloff, mainView.origin.z - 96.0f, flVolStrength );

	const bool bLinearHDR = g_pMaterialSystemHardwareConfig
		&& ( g_pMaterialSystemHardwareConfig->GetHDRType() == HDR_TYPE_FLOAT );
	const int scrW = Max( mainView.width, 1 );
	const int scrH = Max( mainView.height, 1 );
	data.vecTonemapParams.Init( 1.0f, bLinearHDR ? 1.0f : 0.0f, 1.0f / (float)scrW, 1.0f / (float)scrH );

	const int iVolSun    = clamp( r_forwardplus_volumetrics_sun.GetInt(), 0, 3 );
	const int iVolLights = clamp( r_forwardplus_volumetrics_lights.GetInt(), 0, 3 );
	const float flSunVolMaxDist = Min( s_flMaxCSMShadowDist, ( iVolSun >= 3 ) ? 3600.0f : ( ( iVolSun == 2 ) ? 2600.0f : 1800.0f ) );
	data.vecVolumParams.Init( (float)iVolSun, (float)iVolLights, flSunVolMaxDist, 0.00045f );

	ITexture *pSceneDepth = ForwardPlus_GetSceneDepthTexture();
	const float rtW = (float)Max( pSceneDepth ? pSceneDepth->GetActualWidth() : scrW, 1 );
	const float rtH = (float)Max( pSceneDepth ? pSceneDepth->GetActualHeight() : scrH, 1 );
	data.vecViewRect.Init(
		(float)mainView.x / rtW,
		(float)mainView.y / rtH,
		(float)mainView.width / rtW,
		(float)mainView.height / rtH );

	data.iDynamicLightCount = s_FrameLights.iLightCount;
	data.iShadowedLampCount = s_FrameLights.iShadowCount;

	// Wave 3/4: Authentic Valve high-res indirect GI (1-time static original-sun depth map & native ToD ratios)
	Vector vecOrigToSun( 0.0f, 0.0f, 1.0f ), vecOrigSunColHDR( 0.0f, 0.0f, 0.0f ), vecOrigSkyAmbHDR( 0.12f, 0.14f, 0.16f );
	const bool bHasOrigSun = ForwardPlusSky_GetOrigSunData( vecOrigToSun, vecOrigSunColHDR, &vecOrigSkyAmbHDR );
	Vector vecSkyAmbRatio( 1.0f, 1.0f, 1.0f );
	float flEnvToDScale = 1.0f;
	ForwardPlusSky_GetSkyAmbRatio( vecSkyAmbRatio, flEnvToDScale );

	data.matOrigSunViewProj = s_matOrigSunWorldToTex;
	data.vecOrigSunDir.Init( vecOrigToSun.x, vecOrigToSun.y, vecOrigToSun.z, ( bHasOrigSun && s_bOrigSunValid ) ? 1.0f : 0.0f );
	data.vecOrigSunColorHDR.Init( vecOrigSunColHDR.x, vecOrigSunColHDR.y, vecOrigSunColHDR.z, flShift );
	data.vecOrigSunParams = s_vecOrigSunParams;
	data.vecSkyAmbRatio.Init( vecSkyAmbRatio.x, vecSkyAmbRatio.y, vecSkyAmbRatio.z, flEnvToDScale );
	data.vecOrigSkyAmbHDR.Init( vecOrigSkyAmbHDR.x, vecOrigSkyAmbHDR.y, vecOrigSkyAmbHDR.z, 0.0f );
	data.pOrigSunDepthTex = ( bHasOrigSun && s_bOrigSunValid ) ? ForwardPlus_GetOrigSunDepthTexture() : NULL;

	// Cache main frame data so water reflections / sub-views can temporarily override & restore cleanly
	s_LastMainFrameData = data;
	s_bHasLastMainFrameData = true;

	// Commit everything atomically through the material system call queue
	FPLUS_QUEUE_FIRE( CommitForwardPlusData, data );
	FPLUS_QUEUE_FIRE( CommitForwardPlusLights, s_FrameLights );
	FPLUS_QUEUE_FIRE( CommitForwardPlusTextures,
		ForwardPlus_GetCSMAtlasTexture(),
		ForwardPlus_GetLampAtlasTexture(),
		ForwardPlusGI_GetActiveAtlas(),
		ForwardPlus_GetRainMapTexture() );
	FPLUS_QUEUE_FIRE( CommitForwardPlusCubemaps, pGlobalCubeA, pGlobalCubeB, flGlobalCubeBlend );
}

void ForwardPlus_Commit3DSkyboxView( const CViewSetup &skyView )
{
	if ( !ForwardPlus_IsEnabled() )
		return;

	const ForwardPlus_SkyState_t &sky = ForwardPlusSky_GetState();
	C_WeatherSystem *pWS = GetWeatherSystem();
	const float flCurTime = gpGlobals ? gpGlobals->curtime : 0.0f;

	Vector camFwd, camRightTan, camUpTan;
	ComputeViewCameraBasis( skyView, camFwd, camRightTan, camUpTan );

	int rtW = Max( skyView.width, 1 ), rtH = Max( skyView.height, 1 );
	if ( materials )
	{
		CMatRenderContextPtr pRC( materials );
		pRC->GetRenderTargetDimensions( rtW, rtH );
		if ( rtW <= 0 ) rtW = Max( skyView.width, 1 );
		if ( rtH <= 0 ) rtH = Max( skyView.height, 1 );
	}

	forwardPlusData_t data;
	data.bActive             = true;
	data.iShadingMode        = clamp( r_forwardplus_shading.GetInt(), 0, 2 );
	data.bDebugCascades      = false;
	data.bGIEnabled          = false; // 3D skybox sits outside main-world .fpgi grid
	data.bCSMValid           = false; // 3D skybox is in 1/16 miniature room outside main-world CSM
	data.bRainMapValid       = false;
	data.bCapturingCubemap   = ForwardPlus_IsCapturingCubemaps();
	data.bUsePBRDelit        = r_forwardplus_pbr_delit.GetBool();
	data.iActiveCascadeCount = 0;

	// Live ToD directional sun/moon & sky/ground hemisphere ambient
	data.vecSunDir.Init( s_vecActiveLightDir.x, s_vecActiveLightDir.y, s_vecActiveLightDir.z, sky.flNightFactor );
	data.vecSunColor.Init( s_vecActiveLightColor.x, s_vecActiveLightColor.y, s_vecActiveLightColor.z, s_bHasDirectionalLight ? 1.0f : 0.0f );

	const float flEnvWorldScale = ( pWS && pWS->IsActive() ) ? pWS->GetEnvLightScale() : ( sky.bActive ? Lerp( sky.flNightFactor, 1.0f, 0.12f ) : 1.0f );
	data.vecSkyAmbientHigh.Init( s_vecSkyAmbHigh.x, s_vecSkyAmbHigh.y, s_vecSkyAmbHigh.z, flEnvWorldScale );
	data.vecSkyAmbientLow.Init( s_vecSkyAmbLow.x, s_vecSkyAmbLow.y, s_vecSkyAmbLow.z, sky.bActive ? sky.flExposure : 1.0f );

	// Nearest global ToD cubemap pair (parallax disabled in 1/16 miniature room)
	ITexture *pGlobalCubeA = NULL;
	ITexture *pGlobalCubeB = NULL;
	float flGlobalCubeBlend = 0.0f;
	if ( r_forwardplus_pcc.GetBool() && !data.bCapturingCubemap )
	{
		ForwardPlus_GetToDCubemapsForPos( s_vecFrameEyePos, sky.flHourOfDay, sky.flOvercast, &pGlobalCubeA, &pGlobalCubeB, &flGlobalCubeBlend );
	}
	const bool bHasBakedToDCube = ( pGlobalCubeA != NULL );
	data.vecPCCParams.Init( flGlobalCubeBlend, 5.0f, 0.0f, bHasBakedToDCube ? 1.0f : flEnvWorldScale );

	// Weather flash only (no puddle/wetness projection in miniature 3D skybox)
	if ( pWS && pWS->IsActive() )
	{
		const Vector &vFlashDir = pWS->GetLightningFlashDir();
		data.vecLightning.Init( vFlashDir.x, vFlashDir.y, vFlashDir.z, pWS->GetLightningFlash() );
	}
	else
	{
		data.vecLightning.Init( sky.vecFlashDir.x, sky.vecFlashDir.y, sky.vecFlashDir.z, sky.flFlashIntensity );
	}
	data.vecWeatherParams.Init( 0.0f, 0.0f, 0.0f, flCurTime );

	// CRITICAL: Use actual 3D skybox camera origin so CalcPixelFogFactor computes true 1/16-scale distance!
	data.vecEyePos.Init( skyView.origin.x, skyView.origin.y, skyView.origin.z, flCurTime );
	data.vecCamForward.Init( camFwd.x, camFwd.y, camFwd.z, 4000.0f );
	data.vecCamRightTan.Init( camRightTan.x, camRightTan.y, camRightTan.z, skyView.zNear );
	data.vecCamUpTan.Init( camUpTan.x, camUpTan.y, camUpTan.z, skyView.zFar );

	// Disable main-world atmospheric fog (Enable3dSkyboxFog handles 1/16-scale linear fog cleanly!)
	data.vecFogColor.Init( sky.vecFogColor.x, sky.vecFogColor.y, sky.vecFogColor.z, 0.0f );
	data.vecFogParams.Init( 0.0f, 0.0f, skyView.origin.z - 96.0f, 0.0f );

	const bool bLinearHDR = g_pMaterialSystemHardwareConfig
		&& ( g_pMaterialSystemHardwareConfig->GetHDRType() == HDR_TYPE_FLOAT );
	data.vecTonemapParams.Init( 1.0f, bLinearHDR ? 1.0f : 0.0f, 1.0f / (float)Max( skyView.width, 1 ), 1.0f / (float)Max( skyView.height, 1 ) );
	data.vecViewRect.Init(
		(float)skyView.x / (float)rtW,
		(float)skyView.y / (float)rtH,
		(float)skyView.width / (float)rtW,
		(float)skyView.height / (float)rtH );

	// Suppress main-world dynamic lamps & main-world static original-sun depth map in 1/16 miniature 3D skybox
	Vector vecOrigToSun( 0.0f, 0.0f, 1.0f ), vecOrigSunColHDR( 0.0f, 0.0f, 0.0f ), vecOrigSkyAmbHDR( 0.12f, 0.14f, 0.16f );
	ForwardPlusSky_GetOrigSunData( vecOrigToSun, vecOrigSunColHDR, &vecOrigSkyAmbHDR );
	const float flShift = ForwardPlusSky_GetShiftAmount();
	Vector vecSkyAmbRatio( 1.0f, 1.0f, 1.0f );
	float flEnvToDScale = 1.0f;
	ForwardPlusSky_GetSkyAmbRatio( vecSkyAmbRatio, flEnvToDScale );

	data.matOrigSunViewProj.Identity();
	data.vecOrigSunDir.Init( vecOrigToSun.x, vecOrigToSun.y, vecOrigToSun.z, 0.0f );
	data.vecOrigSunColorHDR.Init( vecOrigSunColHDR.x, vecOrigSunColHDR.y, vecOrigSunColHDR.z, flShift );
	data.vecOrigSunParams = s_vecOrigSunParams;
	data.vecSkyAmbRatio.Init( vecSkyAmbRatio.x, vecSkyAmbRatio.y, vecSkyAmbRatio.z, flEnvToDScale );
	data.vecOrigSkyAmbHDR.Init( vecOrigSkyAmbHDR.x, vecOrigSkyAmbHDR.y, vecOrigSkyAmbHDR.z, 0.0f );
	data.pOrigSunDepthTex = NULL;

	forwardPlusLights_t emptyLights;
	data.iDynamicLightCount = 0;
	data.iShadowedLampCount = 0;

	FPLUS_QUEUE_FIRE( CommitForwardPlusData, data );
	FPLUS_QUEUE_FIRE( CommitForwardPlusLights, emptyLights );
	FPLUS_QUEUE_FIRE( CommitForwardPlusCubemaps, pGlobalCubeA, pGlobalCubeB, flGlobalCubeBlend );
}

void ForwardPlus_CommitReflectionView( const CViewSetup &reflView )
{
	if ( !ForwardPlus_IsEnabled() || !s_bHasLastMainFrameData )
		return;

	forwardPlusData_t data = s_LastMainFrameData;
	Vector camFwd, camRightTan, camUpTan;
	ComputeViewCameraBasis( reflView, camFwd, camRightTan, camUpTan );

	const float flCurTime = gpGlobals ? gpGlobals->curtime : 0.0f;
	int rtW = Max( reflView.width, 1 ), rtH = Max( reflView.height, 1 );
	if ( materials )
	{
		CMatRenderContextPtr pRC( materials );
		pRC->GetRenderTargetDimensions( rtW, rtH );
		if ( rtW <= 0 ) rtW = Max( reflView.width, 1 );
		if ( rtH <= 0 ) rtH = Max( reflView.height, 1 );
	}

	data.vecEyePos.Init( reflView.origin.x, reflView.origin.y, reflView.origin.z, flCurTime );
	data.vecCamForward.Init( camFwd.x, camFwd.y, camFwd.z, 4000.0f );
	data.vecCamRightTan.Init( camRightTan.x, camRightTan.y, camRightTan.z, reflView.zNear );
	data.vecCamUpTan.Init( camUpTan.x, camUpTan.y, camUpTan.z, reflView.zFar );
	data.vecViewRect.Init(
		(float)reflView.x / (float)rtW,
		(float)reflView.y / (float)rtH,
		(float)reflView.width / (float)rtW,
		(float)reflView.height / (float)rtH );

	FPLUS_QUEUE_FIRE( CommitForwardPlusData, data );
}

void ForwardPlus_RestoreMainViewFrame()
{
	if ( !ForwardPlus_IsEnabled() || !s_bHasLastMainFrameData )
		return;

	FPLUS_QUEUE_FIRE( CommitForwardPlusData, s_LastMainFrameData );
}

// ---------------------------------------------------------------------------
// Stage 6: Quarter-Res Volumetrics (Sun + Dynamic Lights)
// ---------------------------------------------------------------------------
void ForwardPlus_RenderVolumetrics( const CViewSetup &mainView )
{
	if ( !ForwardPlus_WantsVolumetrics() )
		return;

	const bool bDoSun    = ( r_forwardplus_volumetrics_sun.GetInt() > 0 ) && ForwardPlus_IsCSMActive();
	const bool bDoLights = ( r_forwardplus_volumetrics_lights.GetInt() > 0 ) && ( s_nActiveVolumetricLights > 0 );
	if ( !bDoSun && !bDoLights )
		return;

	EnsureVolumetricMaterials();
	if ( !s_pMatVolDownHalf || !s_pMatVolDownQuarter || !s_pMatVolBlurH || !s_pMatVolBlurV || !s_pMatVolBlend )
		return;

	ITexture *pSceneDepth   = ForwardPlus_GetSceneDepthTexture();
	ITexture *pDepthHalf    = s_rtDepthHalf.IsValid() ? (ITexture *)s_rtDepthHalf : NULL;
	ITexture *pDepthQuarter = ForwardPlus_GetDepthQuarterTexture();
	ITexture *pVolum0       = ForwardPlus_GetVolumTexture( 0 );
	ITexture *pVolum1       = ForwardPlus_GetVolumTexture( 1 );
	if ( !pSceneDepth || !pDepthHalf || !pDepthQuarter || !pVolum0 || !pVolum1 )
		return;

	FPLUS_QUEUE_FIRE( CommitForwardPlusVolumTextures, pSceneDepth, pDepthQuarter, pVolum0, pVolum1 );

	CMatRenderContextPtr pRenderContext( materials );

	const int fullW = Max( pSceneDepth->GetActualWidth(), 1 );
	const int fullH = Max( pSceneDepth->GetActualHeight(), 1 );
	const int halfW = Max( pDepthHalf->GetActualWidth(), 1 );
	const int halfH = Max( pDepthHalf->GetActualHeight(), 1 );
	const int qtrW  = Max( pDepthQuarter->GetActualWidth(), 1 );
	const int qtrH  = Max( pDepthQuarter->GetActualHeight(), 1 );
	const int volW  = Max( pVolum0->GetActualWidth(), 1 );
	const int volH  = Max( pVolum0->GetActualHeight(), 1 );

	// 1. 2x2 min-non-sky depth downsample: full -> half -> quarter (dedicated materials for mat_queue_mode 2 safety!)
	{
		GPUPROF_SCOPE( "FPlus_VolDown" );
		pRenderContext->PushRenderTargetAndViewport( pDepthHalf, 0, 0, halfW, halfH );
		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatVolDownHalf,
			0, 0, halfW, halfH,
			0.0f, 0.0f, (float)( fullW - 1 ), (float)( fullH - 1 ),
			fullW, fullH );
		pRenderContext->PopRenderTargetAndViewport();

		pRenderContext->PushRenderTargetAndViewport( pDepthQuarter, 0, 0, qtrW, qtrH );
		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatVolDownQuarter,
			0, 0, qtrW, qtrH,
			0.0f, 0.0f, (float)( halfW - 1 ), (float)( halfH - 1 ),
			halfW, halfH );
		pRenderContext->PopRenderTargetAndViewport();
	}

	// 2. Render Sun & Dynamic Light Volumetrics into quarter-res FP16 _rt_FPlusVolum0
	pRenderContext->PushRenderTargetAndViewport( pVolum0, 0, 0, volW, volH );
	pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
	pRenderContext->ClearBuffers( true, false );

	if ( bDoSun && s_pMatVolSun && !IsErrorMaterial( s_pMatVolSun ) )
	{
		GPUPROF_SCOPE( "FPlus_VolSun" );
		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatVolSun,
			0, 0, volW, volH,
			0.0f, 0.0f, (float)( volW - 1 ), (float)( volH - 1 ),
			volW, volH );
	}

	if ( bDoLights && s_pMatVolLights && !IsErrorMaterial( s_pMatVolLights ) )
	{
		GPUPROF_SCOPE( "FPlus_VolLights" );
		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatVolLights,
			0, 0, volW, volH,
			0.0f, 0.0f, (float)( volW - 1 ), (float)( volH - 1 ),
			volW, volH );
	}
	pRenderContext->PopRenderTargetAndViewport();

	// 3. Separable bilateral blur (Volum0 -> Volum1 -> Volum0)
	{
		GPUPROF_SCOPE( "FPlus_VolBlur" );
		pRenderContext->PushRenderTargetAndViewport( pVolum1, 0, 0, volW, volH );
		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatVolBlurH,
			0, 0, volW, volH,
			0.0f, 0.0f, (float)( volW - 1 ), (float)( volH - 1 ),
			volW, volH );
		pRenderContext->PopRenderTargetAndViewport();

		pRenderContext->PushRenderTargetAndViewport( pVolum0, 0, 0, volW, volH );
		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatVolBlurV,
			0, 0, volW, volH,
			0.0f, 0.0f, (float)( volW - 1 ), (float)( volH - 1 ),
			volW, volH );
		pRenderContext->PopRenderTargetAndViewport();
	}

	// 4. Bilateral upsample + additive blend onto the currently bound main scene RT
	{
		GPUPROF_SCOPE( "FPlus_VolBlend" );
		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatVolBlend,
			mainView.x, mainView.y, mainView.width, mainView.height,
			(float)mainView.x, (float)mainView.y,
			(float)( mainView.x + mainView.width - 1 ), (float)( mainView.y + mainView.height - 1 ),
			fullW, fullH );
	}
}

// ---------------------------------------------------------------------------
// Shadow System Sync & Debug Overlays
// ---------------------------------------------------------------------------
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

	ForwardPlus_ForceCSMRebuild();
	s_bShadowStateDirty = false;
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

// ---------------------------------------------------------------------------
// Console Commands
// ---------------------------------------------------------------------------
CON_COMMAND( r_forwardplus_pcc_rebuild, "Forward+: re-scan materials & cubemaps and rebuild PCC room OBBs" )
{
	if ( !engine->IsInGame() )
	{
		Msg( "[HL2RPM Forward+] Not in a map.\n" );
		return;
	}
	if ( s_bMaterialsUpgraded )
		ApplyForwardPlusMaterialState( false );
	ScanMapMaterials( false );
	ApplyForwardPlusMaterialState( ForwardPlus_IsEnabled() );
}

CON_COMMAND( r_forwardplus_pcc_info, "Forward+: print nearest cubemap PCC room bounds and active state" )
{
	const int iShade = clamp( r_forwardplus_shading.GetInt(), 0, 2 );
	const char *pszShade = ( iShade == 0 ) ? "Vanilla" : ( ( iShade == 1 ) ? "Phong" : "PBR" );
	Msg( "[HL2RPM Forward+] mode=%s shading=%s(%d) delit=%d pcc=%d gi=%d (baked=%d) cubemaps=%d materials=%d (upgraded=%d) decals=%d\n",
		ForwardPlus_IsEnabled() ? "Forward+" : "Forward",
		pszShade, iShade,
		r_forwardplus_pbr_delit.GetInt(),
		r_forwardplus_pcc.GetInt(),
		r_forwardplus_gi.GetInt(),
		ForwardPlusGI_IsBakedAndActive() ? 1 : 0,
		s_Cubemaps.Count(),
		s_Materials.Count(),
		s_bMaterialsUpgraded ? 1 : 0,
		s_BrushDecals.Count() );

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
		const Vector sz = c.vecBoxMax - c.vecBoxMin;
		Msg( "  Nearest cubemap #%d: origin=(%d, %d, %d) dist=%.1f outdoor=%d giProbe=%d\n",
			iBest, c.ix, c.iy, c.iz, sqrtf( flBestDistSqr ), c.bOutdoor ? 1 : 0, c.iGIProbeIndex );
		Msg( "  BoxMin=(%.1f, %.1f, %.1f) BoxMax=(%.1f, %.1f, %.1f) Size=(%.1f x %.1f x %.1f)\n",
			c.vecBoxMin.x, c.vecBoxMin.y, c.vecBoxMin.z,
			c.vecBoxMax.x, c.vecBoxMax.y, c.vecBoxMax.z,
			sz.x, sz.y, sz.z );
	}
}

CON_COMMAND( r_forwardplus_csm_rebuild, "Forward+: force rebuild all 4-cascade CSM shadow tiles" )
{
	ForwardPlus_ForceCSMRebuild();
	Msg( "[HL2RPM Forward+] 4-cascade CSM atlas scheduled for rebuild.\n" );
}

CON_COMMAND( r_forwardplus_origsun_rebuild, "Forward+: force re-bake of static _rt_FPlusOrigSunDepth map" )
{
	s_bOrigSunRendered = false;
	s_bOrigSunValid = false;
	s_nOrigSunWaitFrames = 0;
	Msg( "[HL2RPM Forward+] Static _rt_FPlusOrigSunDepth scheduled for re-bake.\n" );
}

CON_COMMAND( r_forwardplus_csm_info, "Forward+: print Forward+ 4-cascade CSM, dynamic lights, GI & volumetrics state" )
{
	const ForwardPlus_SkyState_t &sky = ForwardPlusSky_GetState();
	const int iShade = clamp( r_forwardplus_shading.GetInt(), 0, 2 );
	const char *pszShade = ( iShade == 0 ) ? "Vanilla" : ( ( iShade == 1 ) ? "Phong" : "PBR" );
	Msg( "[HL2RPM Forward+] mode=%s ext=%s shading=%s(%d) delit=%d csm_quality=%d csm_style=%d cascades=%d (active=%d, staticMode=%d)\n",
		ForwardPlus_IsEnabled() ? "Forward+" : "Forward",
		GetDeferredExt() ? "connected" : "NULL",
		pszShade, iShade,
		r_forwardplus_pbr_delit.GetInt(),
		r_csm_quality.GetInt(),
		r_forwardplus_csm_style.GetInt(),
		s_nActiveCascades,
		s_bCSMActiveThisFrame ? 1 : 0,
		r_forwardplus_csm_static_cascade.GetInt() );
	Msg( "  Lights: active=%d shadowed=%d (quality=%d) volLights=%d | Volum: sun=%d lights=%d | RainMap=%d | OrigSun=%d (span=%.0fu)\n",
		s_FrameLights.iLightCount, s_FrameLights.iShadowCount, r_forwardplus_lamp_shadows.GetInt(),
		s_nActiveVolumetricLights,
		r_forwardplus_volumetrics_sun.GetInt(), r_forwardplus_volumetrics_lights.GetInt(),
		s_bRainMapValid ? 1 : 0,
		s_bOrigSunValid ? 1 : 0, s_flOrigSunWorldSpan );
	Msg( "  Sky: active=%d stockSky=%d interior=%d hour=%.2f (native=%.2f, shift=%.2f) overcast=%.2f skyA=%s skyB=%s blend=%.2f\n",
		sky.bActive ? 1 : 0, ForwardPlusSky_ShouldUseStockValveSky() ? 1 : 0, sky.bStaticInterior ? 1 : 0,
		sky.flHourOfDay, ForwardPlusSky_GetNativeMapHour(), ForwardPlusSky_GetShiftAmount(),
		sky.flOvercast, sky.szSkyA, sky.szSkyB, sky.flSkyBlend );
	if ( s_bNativeFogCaptured )
	{
		Msg( "  NativeFog: world(en=%d blend=%d start=%.0f end=%.0f max=%.2f) sky3d(en=%d blend=%d start=%.0f end=%.0f max=%.2f) decals=%d\n",
			s_NativeWorldFog.bEnable ? 1 : 0, s_NativeWorldFog.bBlend ? 1 : 0,
			s_NativeWorldFog.flStart, s_NativeWorldFog.flEnd, s_NativeWorldFog.flMaxDensity,
			s_NativeSkyFog.bEnable ? 1 : 0, s_NativeSkyFog.bBlend ? 1 : 0,
			s_NativeSkyFog.flStart, s_NativeSkyFog.flEnd, s_NativeSkyFog.flMaxDensity,
			s_BrushDecals.Count() );
	}
	Msg( "  LightDir=(%.3f, %.3f, %.3f) Color=(%.2f, %.2f, %.2f) | GI: baked=%d\n",
		s_vecActiveLightDir.x, s_vecActiveLightDir.y, s_vecActiveLightDir.z,
		s_vecActiveLightColor.x, s_vecActiveLightColor.y, s_vecActiveLightColor.z,
		ForwardPlusGI_IsBakedAndActive() ? 1 : 0 );
	for ( int i = 0; i < s_nActiveCascades; ++i )
	{
		const cascade_t &ci = GetCascadeInfo( i );
		Msg( "  C%d: %dx%d @(%d,%d) split=[%.0f..%.0f] half=%.0f static=%d valid=%d\n",
			i, ci.iResolution, ci.iResolution, ci.iViewport_x, ci.iViewport_y,
			ci.flSplitNear, ci.flSplitFar, s_Cascades[i].flHalfExtent,
			s_Cascades[i].bWasStatic ? 1 : 0, s_Cascades[i].bValid ? 1 : 0 );
	}
}

// ---------------------------------------------------------------------------
// ConVar Callbacks & Material Release/Restore Handlers
// ---------------------------------------------------------------------------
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

	Msg( "[HL2RPM] Renderer mode switched to: %s\n", bNewEnabled ? "Forward+" : "Classic Forward" );
	if ( bNewEnabled )
	{
		if ( s_Materials.Count() == 0 )
			s_bMaterialsNeedScan = true;
		if ( engine && engine->IsInGame() )
			engine->ClientCmd_Unrestricted( "sv_fplus_ensure_entities\n" );
	}
	s_bMaterialsDirty = true;
	s_bShadowStateDirty = true;
}

static void OnForwardPlusPCCChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	ConVarRef var( pVar );
	if ( ( var.IsValid() && var.GetBool() ) != ( flOldValue != 0.0f ) )
		s_bMaterialsDirty = true;
}

static void OnForwardPlusShadowChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	ConVarRef var( pVar );
	if ( ( var.IsValid() && var.GetInt() ) != (int)flOldValue )
		s_bShadowStateDirty = true;
}

static void OnForwardPlusStaticCascadeChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	NOTE_UNUSED( pVar );
	NOTE_UNUSED( pOldValue );
	NOTE_UNUSED( flOldValue );
	ForwardPlus_ForceCSMRebuild();
}

static void OnForwardPlusMaterialRelease()
{
	s_bInMaterialRestore = true;
	ForwardPlusGI_OnRTContentLost();
	ResetShadowCaches();
}

static void OnForwardPlusMaterialRestore( int nChangeFlags )
{
	NOTE_UNUSED( nChangeFlags );
	s_bInMaterialRestore = false;
	if ( ForwardPlus_IsEnabled() && engine && engine->IsInGame() )
	{
		// CRITICAL (Wave 4): Keep s_Materials & pStockKV intact across Alt-Tab / MSAA / video resets!
		// Calling ScanMapMaterials(false) here would delete pStockKV while materials are still FPLUS_BRUSH/FPLUS_MODEL,
		// stranding them un-restorable across r_forwardplus 0 & map transitions!
		for ( int i = 0; i < s_Materials.Count(); ++i )
		{
			s_Materials[i].pBoundCubeA = NULL;
			s_Materials[i].pBoundCubeB = NULL;
			s_Materials[i].flBoundCubeBlend = -1.0f;
		}
		s_flLastPCCUpdateHour = -100.0f;
		s_flLastPCCUpdateOvercast = -1.0f;
		s_vecLastSkyFogCardTint.Init( -1.0f, -1.0f, -1.0f );
		s_vecLastBrushDecalTint.Init( -1.0f, -1.0f, -1.0f );
		s_bMaterialsDirty = true;
		ForwardPlus_ForceCSMRebuild();
	}
}

// ---------------------------------------------------------------------------
// Pipeline Hooks & Game System Lifecycle
// ---------------------------------------------------------------------------
void ForwardPlus_OnPreRender( const CViewSetup &view )
{
	NOTE_UNUSED( view );
}

void ForwardPlus_OnPostOpaqueRender( const CViewSetup &view )
{
	NOTE_UNUSED( view );
}

void ForwardPlus_OnPostProcess( int x, int y, int w, int h )
{
	NOTE_UNUSED( x ); NOTE_UNUSED( y ); NOTE_UNUSED( w ); NOTE_UNUSED( h );
}

class CForwardPlusSystem : public CAutoGameSystemPerFrame
{
public:
	CForwardPlusSystem() : CAutoGameSystemPerFrame( "CForwardPlusSystem" ) {}

	virtual bool Init()
	{
		s_bForwardPlusForceDisabled = ( CommandLine() && CommandLine()->FindParm( "-noforwardplus" ) != 0 );

		// CRITICAL: Connect IDeferredExtension cross-DLL bridge WITHOUT enabling Deferred!
		// This allows Forward+ shaders (FPLUS_BRUSH, FPLUS_MODEL, HL2RPM_FPLUS_SKY, FPLUS_GI_BLEND, FPLUS_VOLUMETRICS)
		// to receive 4-CSM, .fpgi GI, 16 lights, lamp atlas, rain map & sky data when r_deferred == 0!
		if ( !GetDeferredExt() )
		{
			s_bWeConnectedExt = ConnectDeferredExt();
			if ( s_bWeConnectedExt )
				Msg( "[HL2RPM Forward+] Connected IDeferredExtension cross-DLL bridge (Deferred stays OFF).\n" );
		}

		if ( materials )
		{
			materials->AddReleaseFunc( OnForwardPlusMaterialRelease );
			materials->AddRestoreFunc( OnForwardPlusMaterialRestore );
		}

		ForwardPlusSky_Init();

		const bool bDef = GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
		Msg( "[HL2RPM] Renderer initialized: %s\n", bDef ? "Deferred" : ( ForwardPlus_IsEnabled() ? "Forward+" : "Classic Forward" ) );
		return true;
	}

	virtual void Shutdown()
	{
		if ( materials )
		{
			materials->RemoveReleaseFunc( OnForwardPlusMaterialRelease );
			materials->RemoveRestoreFunc( OnForwardPlusMaterialRestore );
		}

		ForwardPlusSky_Shutdown();
		ClearMaterialTracking();
		ShutdownVolumetricMaterials();
		ResetShadowCaches();

		if ( s_bWeConnectedExt )
		{
			ShutdownDeferredExt();
			s_bWeConnectedExt = false;
		}
	}

	virtual void LevelInitPostEntity()
	{
		if ( s_bMaterialsUpgraded )
			ApplyForwardPlusMaterialState( false );

		const bool bDef = GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
		const bool bFPlus = !bDef && ForwardPlus_IsEnabled();
		s_bMaterialsNeedScan = bFPlus;
		s_bMaterialsDirty    = bFPlus;
		s_bShadowStateDirty  = bFPlus;
		s_flNextRescanTime   = 0.0f;
		s_nLastMaterialCount = 0;
		s_bNativeFogCaptured = false;
		ResetShadowCaches();

		if ( !bDef )
		{
			ForwardPlusSky_LevelInit();
			ForwardPlusGI_LevelInit();
		}
	}

	virtual void LevelShutdownPreEntity()
	{
		if ( s_bMaterialsUpgraded )
			ApplyForwardPlusMaterialState( false );

		ForwardPlusGI_LevelShutdown();
		ForwardPlusSky_LevelShutdown();

		// Clear Forward+ active flag in game_shader_dx9 on level exit
		forwardPlusData_t inactive;
		inactive.bActive = false;
		FPLUS_QUEUE_FIRE( CommitForwardPlusData, inactive );

		ClearMaterialTracking();
		ResetShadowCaches();
		s_bNativeFogCaptured = false;
		s_bMaterialsNeedScan = false;
		s_bMaterialsDirty    = false;
		s_bShadowStateDirty  = false;
	}

	virtual void PreRender()
	{
		if ( !engine->IsInGame() || s_bInMaterialRestore )
			return;

		const bool bDef = GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
		if ( bDef )
			return;

		if ( s_bMaterialsNeedScan )
		{
			s_bMaterialsNeedScan = false;
			ScanMapMaterials( false );
			s_bMaterialsDirty = true;
		}
		else if ( ForwardPlus_IsEnabled() && gpGlobals && gpGlobals->realtime >= s_flNextRescanTime )
		{
			// Catch dynamically spawned NPCs / weapons / props loaded after LevelInitPostEntity
			s_flNextRescanTime = gpGlobals->realtime + 0.75f;
			if ( materials && materials->GetNumMaterials() != s_nLastMaterialCount )
			{
				const int nPrev = s_Materials.Count();
				ScanMapMaterials( true );
				if ( s_Materials.Count() > nPrev )
					s_bMaterialsDirty = true;
			}
		}

		if ( s_bMaterialsDirty )
		{
			ApplyForwardPlusMaterialState( ForwardPlus_IsEnabled() );
		}

		if ( s_bShadowStateDirty )
		{
			SyncForwardPlusShadowSystem();
		}

		DrawPCCDebugOverlay();
	}
};

static CForwardPlusSystem g_ForwardPlusSystem;
