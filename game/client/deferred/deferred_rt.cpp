
#include "cbase.h"
#include "deferred/deferred_shared_common.h"

#include "materialsystem/itexture.h"
#include "weather/weather_render.h"
#include "deferred/deferred_ssao.h"
#include "deferred/deferred_gi.h"
#include "deferred/deferred_lightreach.h"
#include "deferred/deferred_shadowcache.h"
#include "tier0/icommandline.h"
#include "deferred/deferred_postfx.h"
#include "hl2rpm_itempreview.h"
#if defined( _WIN32 ) && !defined( _X360 )
#include "hl2rpm_gpuprof_d3d.h"
#endif

extern void DeferredWaterTargets_Invalidate();
extern void InitTerminalScreenRT();
extern void InitLockpickRT( IMaterialSystem *pMatSys = NULL );

#include "tier0/memdbgon.h"

static CTextureReference g_tex_Normals;
static CTextureReference g_tex_Depth;
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
static CTextureReference g_tex_LightCtrl;
#endif
static CTextureReference g_tex_Lightaccum;
static CTextureReference g_tex_Albedo;
static CTextureReference g_tex_Specular;

static CTextureReference g_tex_VolumePrepass;
static CTextureReference g_tex_VolumetricsBuffer[ 2 ];
static CTextureReference g_tex_ShaftLayers[6];

static CTextureReference g_tex_ShadowColor_Ortho[ MAX_SHADOW_ORTHO ];
static bool g_bShadowRawDepth = false;	// HL2RPM: g_tex_ShadowColor_Ortho holds the caster depth (R32F)
static CTextureReference g_tex_ShadowDepth_Ortho[ MAX_SHADOW_ORTHO ];
static CTextureReference g_tex_ShadowNull_Ortho; // 0-byte FOURCC_NULL color RT for Z-only cascades 1..3
static CTextureReference g_tex_ShadowRad_Albedo_Ortho[ MAX_SHADOW_ORTHO ];
static CTextureReference g_tex_ShadowRad_Normal_Ortho[ MAX_SHADOW_ORTHO ];
static CTextureReference g_tex_ShadowColor_Proj[ MAX_SHADOW_PROJ ];
static CTextureReference g_tex_ShadowDepth_Proj[ MAX_SHADOW_PROJ ];
// HL2RPM: spot shadow maps kept between frames (deferred_shadowcache.cpp)
static CTextureReference g_tex_ShadowCache_Proj[ MAX_SHADOW_CACHE_PROJ ];
static int g_nShadowCacheProj = 0;
static bool g_bShadowSampleUsesColor = false;
static void OnShadowCacheCountChanged( IConVar *var, const char *pOldValue, float flOldValue )
{
	RequestDeferredRTRefresh();
}
static ConVar r_deferred_shadow_cache_spots( "r_deferred_shadow_cache_spots", "24", FCVAR_NONE,
	"HL2RPM: spot lamps whose shadow map is kept between frames (each one a map of the spot shadow resolution: "
	"2048^2 x 16 bit = 8 MB on Ultra; 0 = none; takes effect with the render targets - map change)", true, 0, true, MAX_SHADOW_CACHE_PROJ,
	OnShadowCacheCountChanged );
#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
static CTextureReference g_tex_ShadowColor_Proj_LOD1[ MAX_SHADOW_PROJ ];
static CTextureReference g_tex_ShadowDepth_Proj_LOD1[ MAX_SHADOW_PROJ ];
static CTextureReference g_tex_ShadowColor_Proj_LOD2[ MAX_SHADOW_PROJ ];
static CTextureReference g_tex_ShadowDepth_Proj_LOD2[ MAX_SHADOW_PROJ ];
#endif
static CTextureReference g_tex_ShadowColor_DP[ MAX_SHADOW_DP ];
static CTextureReference g_tex_ShadowDepth_DP[ MAX_SHADOW_DP ];
// HL2RPM: point-light cube shadow atlases kept between frames (deferred_shadowcache.cpp)
static CTextureReference g_tex_ShadowCache_DP[ MAX_SHADOW_CACHE_DP ];
static int g_nShadowCacheDP = 0;
static ConVar r_deferred_shadow_cache_points( "r_deferred_shadow_cache_points", "8", FCVAR_NONE,
	"HL2RPM: cached 3x2 cube shadow atlases for point lamps (atomic all-6-face validation; dynamic casters invalidate immediately)",
	true, 0, true, MAX_SHADOW_CACHE_DP, OnShadowCacheCountChanged );

// An unrestricted cache of 24 spot and 8 point maps at Ultra can need
// 576 MiB at D24, on top of this frame's scratch targets. Limit retention
// only. A light with no cache slot still renders normally.
static ConVar r_deferred_shadow_cache_mb( "r_deferred_shadow_cache_mb", "48", 0,
	"Maximum MiB per type of lamp shadow cache. 0 removes the budget.", true, 0, true, 512, OnShadowCacheCountChanged );

static int LimitedShadowCache( int count, int width, int height, ImageFormat format )
{
	int limit = r_deferred_shadow_cache_mb.GetInt();
	if ( !limit || !count )
		return count;
	int bytes = ( format == IMAGE_FORMAT_NV_DST16 || format == IMAGE_FORMAT_ATI_DST16 ) ? 2 : 4;
	const int64 perMap = (int64)width * height * bytes;
	return perMap > 0 ? Min( count, (int)( ( (int64)limit << 20 ) / perMap ) ) : 0;
}

static CTextureReference g_tex_RadiosityBuffer[ 2 ];
static CTextureReference g_tex_RadiosityNormal[ 2 ];

static CTextureReference g_tex_ProjectableVGUI[ NUM_PROJECTABLE_VGUI ];

static CTextureReference g_tex_SkyAtmoTransmittanceLUT;
static CTextureReference g_tex_SkyAtmoMultiScatteringLUT;
static CTextureReference g_tex_SkyAtmoSkyViewLUT;

// HL2RPM (Phase 3): Half-Res Depth Pyramid atlas, Dynamic Prefiltered Sky IBL (256x128 FP16), Half-Res Glossy SSR
static CTextureReference g_tex_DepthMip;
static CTextureReference g_tex_DepthQuarter;
static CTextureReference g_tex_SkyIBLSrc;
static CTextureReference g_tex_SkyIBL;
static CTextureReference g_tex_SSR;
static CTextureReference g_tex_ReflectTable;
static CTextureReference g_tex_ProbeMix;
static CTextureReference g_tex_SSRBlur;
static CTextureReference g_tex_PuddleRefl;
static CTextureReference g_tex_EnvFace;
static CTextureReference g_tex_EnvFaces;
static CTextureReference g_tex_EnvIBLSrc;
static CTextureReference g_tex_EnvIBL;
static int g_iDepthMipHalfW = 1, g_iDepthMipHalfH = 1, g_iDepthMipAtlasW = 1, g_iDepthMipAtlasH = 1;

static bool g_bRadiosityRTsFullSize = false;
bool AreRadiosityRTsAvailable() { return g_bRadiosityRTsFullSize; }

static void OnShadowOrthoDepthChanged( IConVar *var, const char *pOldValue, float flOldValue )
{
	RequestDeferredRTRefresh();
}
static ConVar r_deferred_shadow_ortho_depth24( "r_deferred_shadow_ortho_depth24", "0", 0,
	"Sun shadow cascades in a 24 bit depth map (0 = fast hardware 16 bit with world-bounds Z-fit; 1 = 24 bit, heavy on Maxwell GPUs)", OnShadowOrthoDepthChanged );
static ConVar r_deferred_shadow_proj_depth24( "r_deferred_shadow_proj_depth24", "0", 0,
	"Point and spot light shadow maps in a 24 bit depth map (0 = fast hardware 16 bit on Maxwell GPUs; 1 = 24 bit)", OnShadowOrthoDepthChanged );

static float g_flDepthScalar = 65536.0f;
static float g_flProjDepthScalar = 65536.0f;
static bool g_bDeferredRTRefreshPending = false;
static bool g_bModeChangeRTRefreshPending = false;
static ImageFormat g_fmtLastDepthOrtho = IMAGE_FORMAT_UNKNOWN;
static bool g_bLastRadiosity = false;
static bool g_bInDeferredRTInit = false;

// HL2RPM: render scale & Linear FP16 HDR scene target (see deferred_rt.h)
static ConVar r_deferred_live_resize( "r_deferred_live_resize", "1", 0, "Apply scale, HDR and local light quality at the next frame boundary" );
static bool s_bFrameResizeRequested = false;

static void OnRenderScaleChanged( IConVar *var, const char *pOldValue, float flOldValue )
{
	if ( static_cast<ConVar *>(var)->GetFloat() == flOldValue )
		return;
	RequestDeferredRTRefresh( true );
}
// FXAA and the unfiltered path need no AA scratch memory. TAA and
// compact TAA share both histories. Only SMAA needs the two edge passes.
static void OnAAModeChanged( IConVar *var, const char *, float oldValue )
{
	const int mode = static_cast<ConVar *>( var )->GetInt();
	if ( clamp( mode, 1, 3 ) != clamp( (int)oldValue, 1, 3 ) )
		RequestDeferredRTRefresh( true );
}
ConVar r_deferred_aa( "r_deferred_aa", "3", FCVAR_ARCHIVE,
	"Deferred AA: 0 off, 1 FXAA, 2 SMAA 1x, 3 full temporal AA, 4 compact temporal AA", true, 0, true, 4, OnAAModeChanged );
static ConVar r_hl2rpm_renderscale( "r_hl2rpm_renderscale", "0.75", FCVAR_ARCHIVE,
	"HL2RPM: the 3D view is drawn at this part of the screen resolution and stretched to the screen "
	"(1 = native). Applied at the next frame boundary with live resizing enabled.",
	true, 0.5f, true, 1.0f, OnRenderScaleChanged );
static ConVar r_hl2rpm_hdr_scene( "r_hl2rpm_hdr_scene", "1", FCVAR_ARCHIVE,
	"HL2RPM: render the 3D scene into a Linear FP16 HDR render target (RGBA16F) before filmic tonemapping (0 = legacy 8-bit LDR)",
	true, 0.0f, true, 1.0f, OnRenderScaleChanged );
static ConVar r_deferred_taau( "r_deferred_taau", "1", FCVAR_ARCHIVE,
	"Accumulate temporal samples at display resolution when rendering a scaled HDR scene",
	true, 0.0f, true, 1.0f, OnRenderScaleChanged );
static ConVar r_deferred_motion( "r_deferred_motion", "1", FCVAR_ARCHIVE,
	"Per-object temporal reprojection for moving deferred entities", true, 0, true, 1, OnRenderScaleChanged );
static bool g_bScreenRTsMotion = false;
static bool g_bWideMaterials = false;
bool DeferredObjectMotion_IsActive() { return g_bScreenRTsMotion; }
static bool g_bScreenRTsSMAA = false;
static bool g_bScreenRTsTemporal = false;
static bool g_bScreenRTsTAAU = false;
static bool g_bRenderScaled = false;
static bool g_bHDRScene = false;
static bool g_bScreenRTsScaled = false;
static bool g_bScreenRTsHDR = false;
static int g_iFrameW = 0, g_iFrameH = 0;
static int g_iScreenRTsW = -2, g_iScreenRTsH = -2;	// the frame the screen-sized targets were made for
static int g_iScreenRTsBackW = -2, g_iScreenRTsBackH = -2;	// backbuffer size (for literal backbuffer-sized RTs like Bloom)
static CTextureReference g_tex_Scene;
static CTextureReference g_tex_SceneCopy;
static CTextureReference g_tex_SceneHalf;
static CTextureReference g_tex_PostLDR;
static CTextureReference g_tex_SMAAEdges;
static CTextureReference g_tex_SMAABlend;
static CTextureReference g_tex_TAAHist[2];
static CTextureReference g_tex_TAADepthPrev;

bool DeferredRenderScale_IsActive()
{
	return g_bRenderScaled && g_tex_Scene.IsValid();
}

bool DeferredHDRScene_IsActive()
{
	return g_bHDRScene && g_tex_Scene.IsValid();
}

void DeferredRenderScale_GetFrameSize( int &w, int &h )
{
	int bw = 0, bh = 0;
	materials->GetBackBufferDimensions( bw, bh );
	if ( DeferredRenderScale_IsActive() && g_iFrameW > 0 && g_iFrameH > 0 )
	{
		w = ( bw > 0 ) ? Min( g_iFrameW, bw ) : g_iFrameW;
		h = ( bh > 0 ) ? Min( g_iFrameH, bh ) : g_iFrameH;
		if ( g_tex_Scene.IsValid() && g_tex_Scene->GetActualWidth() > 0 && g_tex_Scene->GetActualHeight() > 0 )
		{
			w = Min( w, g_tex_Scene->GetActualWidth() );
			h = Min( h, g_tex_Scene->GetActualHeight() );
		}
		return;
	}
	if ( bw > 0 && bh > 0 )
	{
		w = bw;
		h = bh;
		return;
	}
	w = g_iFrameW;
	h = g_iFrameH;
}

float DeferredRenderScale_GetScale()
{
	if ( !DeferredRenderScale_IsActive() )
		return 1.0f;
	int bw, bh;
	materials->GetBackBufferDimensions( bw, bh );
	return bw > 0 ? (float)g_iFrameW / (float)bw : 1.0f;
}

ITexture *GetDefRT_Scene()
{
	return ( ( g_bHDRScene || g_bRenderScaled || g_bScreenRTsTemporal ) && g_tex_Scene.IsValid() ) ? (ITexture *)g_tex_Scene : NULL;
}

ITexture *GetDefRT_SceneCopy()
{
	return ( ( g_bHDRScene || g_bRenderScaled || g_bScreenRTsTemporal ) && g_tex_SceneCopy.IsValid() ) ? (ITexture *)g_tex_SceneCopy : NULL;
}

ITexture *GetDefRT_SceneHalf()
{
	return ( ( g_bHDRScene || g_bRenderScaled || g_bScreenRTsTemporal ) && g_tex_SceneHalf.IsValid() && !g_tex_SceneHalf->IsError() ) ? (ITexture *)g_tex_SceneHalf : NULL;
}

ITexture *GetDefRT_PostLDR()
{
	return ( g_tex_PostLDR.IsValid() && !g_tex_PostLDR->IsError() ) ? (ITexture *)g_tex_PostLDR : NULL;
}

ITexture *GetDefRT_SMAAEdges()
{
	return ( g_tex_SMAAEdges.IsValid() && !g_tex_SMAAEdges->IsError() ) ? (ITexture *)g_tex_SMAAEdges : NULL;
}

ITexture *GetDefRT_SMAABlend()
{
	return ( g_tex_SMAABlend.IsValid() && !g_tex_SMAABlend->IsError() ) ? (ITexture *)g_tex_SMAABlend : NULL;
}

ITexture *GetDefRT_TAAHist( int index )
{
	const int i = ( index & 1 );
	return ( g_tex_TAAHist[i].IsValid() && !g_tex_TAAHist[i]->IsError() ) ? (ITexture *)g_tex_TAAHist[i] : NULL;
}

ITexture *GetDefRT_TAADepthPrev()
{
	return ( g_tex_TAADepthPrev.IsValid() && !g_tex_TAADepthPrev->IsError() ) ? (ITexture *)g_tex_TAADepthPrev : NULL;
}

ITexture *CreateFrameSizedRT( const char *pszName, int iDivisor, int iFormat, int iDepth, unsigned int nFlags )
{
	// HL2RPM:
	// - At native resolution (r_hl2rpm_renderscale == 1.0), full-res (iDivisor == 1) and quarter-res
	//   (iDivisor >= 4) targets MUST use RT_SIZE_FULL_FRAME_BUFFER / RT_SIZE_HDR so Source/D3D9
	//   automatically resizes them atomically with the backbuffer depth-stencil on EVERY resolution
	//   change (previously g_bHDRScene forced RT_SIZE_LITERAL + MATERIAL_RT_DEPTH_SHARED, causing
	//   D3D9 to silently drop all opaque draws whenever resolution was lowered!).
	// - When render-scaled (< 1.0), iDivisor == 1 uses RT_SIZE_DEFAULT so D3D9 clamps to <= backbuffer.
	// - Source has no RT_SIZE_HALF_FRAME_BUFFER, so iDivisor == 2 uses RT_SIZE_LITERAL (released and
	//   recreated in InitDeferredRTs on mode change).
	if ( !g_bRenderScaled )
	{
		if ( iDivisor == 1 )
			return materials->CreateNamedRenderTargetTextureEx2( pszName, 128, 128,
				RT_SIZE_FULL_FRAME_BUFFER, (ImageFormat)iFormat, (MaterialRenderTargetDepth_t)iDepth, nFlags, 0 );
		if ( iDivisor >= 4 )
			return materials->CreateNamedRenderTargetTextureEx2( pszName, 128, 128,
				RT_SIZE_HDR, (ImageFormat)iFormat, (MaterialRenderTargetDepth_t)iDepth, nFlags, 0 );
		if ( g_iFrameW > 0 && g_iFrameH > 0 )
			return materials->CreateNamedRenderTargetTextureEx2( pszName,
				Max( 1, g_iFrameW / iDivisor ), Max( 1, g_iFrameH / iDivisor ), RT_SIZE_LITERAL,
				(ImageFormat)iFormat, (MaterialRenderTargetDepth_t)iDepth, nFlags, 0 );
	}
	else if ( g_iFrameW > 0 && g_iFrameH > 0 )
	{
		const RenderTargetSizeMode_t sizeMode = ( iDivisor == 1 && iDepth == MATERIAL_RT_DEPTH_SHARED )
			? RT_SIZE_DEFAULT : RT_SIZE_LITERAL;
		return materials->CreateNamedRenderTargetTextureEx2( pszName,
			Max( 1, g_iFrameW / iDivisor ), Max( 1, g_iFrameH / iDivisor ), sizeMode,
			(ImageFormat)iFormat, (MaterialRenderTargetDepth_t)iDepth, nFlags, 0 );
	}
	return materials->CreateNamedRenderTargetTextureEx2( pszName, 128, 128,
		( iDivisor >= 4 ) ? RT_SIZE_HDR : RT_SIZE_FULL_FRAME_BUFFER,
		(ImageFormat)iFormat, (MaterialRenderTargetDepth_t)iDepth, nFlags, 0 );
}

// the size and format mode of the 3D frame for the render targets about to be made
static void LatchRenderScale()
{
	int bw = 0, bh = 0;
	materials->GetBackBufferDimensions( bw, bh );
	const float s = r_hl2rpm_renderscale.GetFloat();
	const bool bNotEngineFloatHDR = ( g_pMaterialSystemHardwareConfig->GetHDRType() != HDR_TYPE_FLOAT );
	g_bRenderScaled = s < 0.995f && bw > 0 && bh > 0 && bNotEngineFloatHDR
		&& !CommandLine()->FindParm( "-norenderscale" );
	g_bHDRScene = r_hl2rpm_hdr_scene.GetBool() && bw > 0 && bh > 0 && bNotEngineFloatHDR
		&& !CommandLine()->FindParm( "-nohdrscene" );
	g_iFrameW = g_bRenderScaled ? Max( 64, (int)( bw * s + 0.5f ) & ~1 ) : bw;
	g_iFrameH = g_bRenderScaled ? Max( 64, (int)( bh * s + 0.5f ) & ~1 ) : bh;
}
static int g_iShadowSpotResActive = 2048;
static int g_iShadowPointResActive = 1024;
#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
static int g_iShadowSpotResLod1Active = 1024;
static int g_iShadowSpotResLod2Active = 512;
static int g_iShadowPointResLod1Active = 512;
static int g_iShadowPointResLod2Active = 256;
#endif

static void LatchShadowResolutionsFromConVars()
{
	g_iShadowSpotResActive = Max( 1, r_deferred_rt_shadowspot_res.GetInt() );
	g_iShadowPointResActive = Max( 1, r_deferred_rt_shadowpoint_res.GetInt() );
#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
	g_iShadowSpotResLod1Active = Max( 1, r_deferred_rt_shadowspot_lod1_res.GetInt() );
	g_iShadowSpotResLod2Active = Max( 1, r_deferred_rt_shadowspot_lod2_res.GetInt() );
	g_iShadowPointResLod1Active = Max( 1, r_deferred_rt_shadowpoint_lod1_res.GetInt() );
	g_iShadowPointResLod2Active = Max( 1, r_deferred_rt_shadowpoint_lod2_res.GetInt() );
#endif
}

float GetDepthMapDepthResolution( float zDelta )
{
	return zDelta / g_flDepthScalar;
}

float GetProjShadowDepthStep()
{
	return 1.0f / Max( g_flProjDepthScalar, 65536.0f );
}

void RequestDeferredRTRefresh( bool bFrameSetting )
{
	if ( g_bInDeferredRTInit )
		return;

	// -nodeferred / r_deferred 0: the shadow quality convars (config.cfg) still call this,
	// and creating the deferred render targets then crashed at startup
	if ( !GetDeferredManager() || !GetDeferredManager()->IsDeferredRenderingEnabled() )
		return;

	if ( !engine->IsInGame() )
	{
		DevMsg( 2, "[deferred] render targets re-created (not in game)\n" );
		InitDeferredRTs();
		g_bDeferredRTRefreshPending = false;
		return;
	}

	if ( bFrameSetting && r_deferred_live_resize.GetBool() )
		s_bFrameResizeRequested = true;
	DevMsg( 2, "[deferred] render target refresh requested\n" );
	g_bDeferredRTRefreshPending = true;
}

// Timings apply to explicit changes at a frame boundary only. Logging
// synchronisation separately matters on queued D3D9: Lock may have to
// wait for a whole outstanding frame before any target is touched.
static ConVar r_deferred_resize_info( "r_deferred_resize_info", "0", 0,
	"Measure render-thread sync and resource allocation during live changes" );
struct DeferredRTTimes_t
{
	double lock, begin, scene, buffers, end, finish;
};
static DeferredRTTimes_t s_ResizeTimes;

void ServiceDeferredRTRefresh()
{
	if ( g_bInDeferredRTInit )
		return;
	if ( !GetDeferredManager() || !GetDeferredManager()->IsDeferredRenderingEnabled() )
		return;

	// Proactively detect backbuffer dimension changes every frame: ModeChangeCallBack can fire
	// before GetBackBufferDimensions updates (or be missed on certain mat_setvideomode paths).
	int iCurBackW = 0, iCurBackH = 0;
	materials->GetBackBufferDimensions( iCurBackW, iCurBackH );
	if ( iCurBackW > 0 && iCurBackH > 0 && g_iScreenRTsBackW > 0 && g_iScreenRTsBackH > 0
		&& ( iCurBackW != g_iScreenRTsBackW || iCurBackH != g_iScreenRTsBackH ) )
	{
		g_bModeChangeRTRefreshPending = true;
	}

	if ( !g_bDeferredRTRefreshPending && !g_bModeChangeRTRefreshPending )
		return;

	// Resolution/video-mode changes MUST rebuild literal screen RTs before the next 3D frame
	// even while in-game (otherwise D3D9 binds a smaller shared depth-stencil to oversized color RTs).
	if ( engine->IsInGame() && !g_bModeChangeRTRefreshPending && !s_bFrameResizeRequested )
		return;

	DevMsg( 2, "[deferred] render targets re-created (pending refresh, modeChange=%d)\n", g_bModeChangeRTRefreshPending ? 1 : 0 );
	if ( engine->IsInGame() )
	{
		// Finish the preceding view before releasing anything it sampled.
		const double started = Plat_FloatTime();
		MaterialLock_t lock = materials->Lock();
		s_ResizeTimes.lock = Plat_FloatTime();
		InitDeferredRTs();
		s_ResizeTimes.finish = Plat_FloatTime();
		materials->Unlock( lock );
		if ( r_deferred_resize_info.GetBool() )
		{
			const DeferredRTTimes_t &t = s_ResizeTimes;
			Msg( "[rt-ms] sync=%.2f release=%.2f scene=%.2f other=%.2f submit=%.2f reset=%.2f unlock=%.2f\n",
				( t.lock - started ) * 1000.0, ( t.begin - t.lock ) * 1000.0, ( t.scene - t.begin ) * 1000.0,
				( t.buffers - t.scene ) * 1000.0, ( t.end - t.buffers ) * 1000.0, ( t.finish - t.end ) * 1000.0,
				( Plat_FloatTime() - t.finish ) * 1000.0 );
		}
		ITexture *spot = g_tex_ShadowDepth_Proj[0];
		ITexture *point = g_tex_ShadowDepth_DP[0];
		Msg( "[deferred] Resize complete in %.1f ms, lamps %d/%d, cache %d/%d\n",
			1000.0 * ( Plat_FloatTime() - started ), spot && !spot->IsError() ? spot->GetActualWidth() : 0,
			point && !point->IsError() ? point->GetActualHeight() / 2 : 0, g_nShadowCacheProj, g_nShadowCacheDP );
	}
	else
		InitDeferredRTs();
	g_bDeferredRTRefreshPending = false;
	g_bModeChangeRTRefreshPending = false;
}

void DefRTsOnModeChanged()
{
	DevMsg( 2, "[deferred] video mode changed (in game %d)\n", engine->IsInGame() ? 1 : 0 );
	if ( engine->IsInGame() )
	{
		int iBackW = 0, iBackH = 0;
		materials->GetBackBufferDimensions( iBackW, iBackH );
		if ( iBackW != g_iScreenRTsBackW || iBackH != g_iScreenRTsBackH )
			g_bModeChangeRTRefreshPending = true;
		RequestDeferredRTRefresh();
		return;
	}

	InitDeferredRTs();
}

static bool SupportsObjectMotion()
{
#if defined( _WIN32 ) && !defined( _X360 )
	static int checkedAdapter = -1;
	static bool supported = false;
	const int adapter = materials->GetCurrentAdapter();
	if ( adapter < 0 )
		return false;
	if ( adapter != checkedAdapter )
	{
		checkedAdapter = adapter;
		supported = DeferredD3D_CanStoreMotion( adapter );
		if ( !supported )
			Msg( "[taa] adapter %d lacks mixed G-buffer support, using camera motion only\n", adapter );
	}
	return supported;
#else
	return false;
#endif
}

void InitDeferredRTs( bool bInitial )
{
	g_bInDeferredRTInit = true;
	s_bFrameResizeRequested = false;

	// HL2RPM: the screen-sized targets are made at the first init and rebuilt whenever the
	// 3D frame size, render-scale mode, or backbuffer dimensions change (literal half-res RTs
	// such as SSAO, clouds and packed Bloom need recreation on video mode changes too).
	LatchRenderScale();
	int iBackW = 0, iBackH = 0;
	materials->GetBackBufferDimensions( iBackW, iBackH );
	const bool temporal = r_deferred_aa.GetInt() >= 3 && iBackW > 0 && iBackH > 0
		&& g_pMaterialSystemHardwareConfig->GetHDRType() != HDR_TYPE_FLOAT;
	// Baked wall colours must survive switching between no AA, FXAA,
	// SMAA and the temporal modes. Motion is a separate consumer of
	// the same low bits, only on objects with an actual motion record.
	const bool wideMaterials = g_bHDRScene && SupportsObjectMotion();
	const bool objectMotion = temporal && wideMaterials && r_deferred_motion.GetBool();
	const bool upsampleHistory = temporal && g_bRenderScaled && g_bHDRScene && r_deferred_taau.GetBool();
	// A mode change at a fixed resolution should not replace the scene,
	// shadow caches, luminance or weather buffers. Native LDR is an
	// exception: its offscreen scene is needed only for temporal AA.
	const bool smaa = r_deferred_aa.GetInt() == 2 && iBackW > 0 && iBackH > 0;
	const bool haveScene = g_bScreenRTsHDR || g_bScreenRTsScaled || g_bScreenRTsTemporal;
	const bool wantScene = g_bHDRScene || g_bRenderScaled || temporal;
	const bool backChanged = bInitial || iBackW != g_iScreenRTsBackW || iBackH != g_iScreenRTsBackH;
	const bool bScaleModeChanged = g_bRenderScaled != g_bScreenRTsScaled;
	const bool bScreenRTs = backChanged || bScaleModeChanged || g_iFrameW != g_iScreenRTsW || g_iFrameH != g_iScreenRTsH;
	const bool sceneChanged = bScreenRTs || g_bHDRScene != g_bScreenRTsHDR || wantScene != haveScene;
	const bool historyChanged = sceneChanged || temporal != g_bScreenRTsTemporal || upsampleHistory != g_bScreenRTsTAAU;
	const bool materialChanged = bScreenRTs || wideMaterials != g_bWideMaterials;
	const bool smaaChanged = backChanged || smaa != g_bScreenRTsSMAA;
	if ( !bInitial && bScreenRTs )
		DevMsg( "[deferred] screen render targets rebuilt for %d x %d (backbuffer %d x %d, scaled %d, hdr %d)\n",
			g_iFrameW, g_iFrameH, iBackW, iBackH, g_bRenderScaled ? 1 : 0, g_bHDRScene ? 1 : 0 );
	EnsurePointSpotShadowQualityInitialized();
	LatchShadowResolutionsFromConVars();

	//int screen_w, screen_h;
	int dummy = 128;
	NOTE_UNUSED( dummy );

	//materials->GetBackBufferDimensions( screen_w, screen_h );

const ImageFormat fmt_gbuffer0 =
#if DEFCFG_LIGHTCTRL_PACKING
		IMAGE_FORMAT_RGBA8888;
#else
		IMAGE_FORMAT_RGB888;
#endif

#if !DEFCFG_LIGHTCTRL_PACKING
	const ImageFormat fmt_gbuffer2 = IMAGE_FORMAT_RGBA8888;
#endif

#if DEFCFG_DEFERRED_SHADING == 1
	// Full deferred PBR. Three 32-bit render targets plus material data.
	// RT0 = Albedo sRGB + AO (RGBA8888), RT1 = Linear Depth (R32F),
	// RT2 = OctNormal.rg + Roughness.b + Meta.a (RGBA8888),
	// RT3 = Metalness.r + F0.g + Transmission.b + Emissive.a, with
	// sub-byte tint or motion on adapters supporting mixed target sizes.
	const ImageFormat fmt_gbuffer2 = IMAGE_FORMAT_RGBA8888;
	const ImageFormat fmt_gbuffer3 = wideMaterials ? IMAGE_FORMAT_RGBA16161616 : IMAGE_FORMAT_RGBA8888;
#endif
	const ImageFormat fmt_gbuffer1 = IMAGE_FORMAT_R32F;
	const ImageFormat fmt_lightAccum =
#if DEFCFG_LIGHTACCUM_COMPRESSED
		IMAGE_FORMAT_RGBA8888;
#else
		IMAGE_FORMAT_RGBA16161616F;
#endif
	// HL2RPM: HDR so volumetric light (incl. the new sun shafts) doesn't band
	const ImageFormat fmt_volumAccum = IMAGE_FORMAT_RGBA16161616F;
	const ImageFormat fmt_projVGUI = IMAGE_FORMAT_RGB888;

	const bool bShadowUseColor =
#ifdef SHADOWMAPPING_USE_COLOR
		true;
#else
		false;
#endif

	const ImageFormat fmt_depth = GetDeferredManager()->GetShadowDepthFormat();
	// HL2RPM: the sun cascades in 24 bits. They reach ~13000 units toward the sun: 16 bits
	// over that are 0.2 unit steps - as coarse as a texel of the first cascade, too much for
	// the half texel of constant bias (acne on surfaces facing the sun). Point and spot
	// shadows keep the hardware's format (their depth range is the light's radius).
	const ImageFormat fmt_depthOrtho = ( fmt_depth == IMAGE_FORMAT_NV_DST16 && r_deferred_shadow_ortho_depth24.GetBool() )
		? IMAGE_FORMAT_NV_DST24 : fmt_depth;
	// HL2RPM: Point & spot perspective shadow maps lose ~96% of 16-bit depth precision past 100u (zNear=5),
	// causing circular quantization rings on flat walls facing the light (NdotL~1). Upgrade to 24-bit NV_DST24!
	const ImageFormat fmt_depthProj = ( fmt_depth == IMAGE_FORMAT_NV_DST16 && r_deferred_shadow_proj_depth24.GetBool() )
		? IMAGE_FORMAT_NV_DST24 : fmt_depth;
	const ImageFormat fmt_depthColor = bShadowUseColor ? IMAGE_FORMAT_R32F
		: materials->GetNullTextureFormat();
	const ImageFormat fmt_radAlbedo = IMAGE_FORMAT_RGB888;
	const ImageFormat fmt_radNormal = IMAGE_FORMAT_RGB888;
	const ImageFormat fmt_radBuffer = IMAGE_FORMAT_RGB888;

	// (the depth steps of the sun cascades: GetDepthMapDepthResolution snaps the cascades to them)
	if ( fmt_depthOrtho == IMAGE_FORMAT_NV_DST16 || fmt_depthOrtho == IMAGE_FORMAT_ATI_DST16 )
		g_flDepthScalar = pow( 2.0, 16 );
	else if ( fmt_depthOrtho == IMAGE_FORMAT_NV_DST24 || fmt_depthOrtho == IMAGE_FORMAT_ATI_DST24 )
		g_flDepthScalar = pow( 2.0, 24 );

	if ( fmt_depthProj == IMAGE_FORMAT_NV_DST16 || fmt_depthProj == IMAGE_FORMAT_ATI_DST16 )
		g_flProjDepthScalar = pow( 2.0, 16 );
	else if ( fmt_depthProj == IMAGE_FORMAT_NV_DST24 || fmt_depthProj == IMAGE_FORMAT_ATI_DST24 )
		g_flProjDepthScalar = pow( 2.0, 24 );
	{
		static ImageFormat s_LastReportedOrtho = IMAGE_FORMAT_UNKNOWN;
		static ImageFormat s_LastReportedProj = IMAGE_FORMAT_UNKNOWN;
		if ( s_LastReportedOrtho != fmt_depthOrtho || s_LastReportedProj != fmt_depthProj )
		{
			s_LastReportedOrtho = fmt_depthOrtho;
			s_LastReportedProj = fmt_depthProj;
			Msg( "[deferred] shadow depth: hardware %s, sun cascades %s, point/spot %s\n",
				( fmt_depth == IMAGE_FORMAT_NV_DST16 || fmt_depth == IMAGE_FORMAT_ATI_DST16 ) ? "16 bit" : "24 bit",
				( g_flDepthScalar > 65536.0f ) ? "24 bit" : "16 bit",
				( g_flProjDepthScalar > 65536.0f ) ? "24 bit" : "16 bit" );
		}
	}

	AssertMsg( fmt_depth == IMAGE_FORMAT_NV_DST16 || fmt_depth == IMAGE_FORMAT_NV_DST24 || fmt_depth == IMAGE_FORMAT_ATI_DST16 || fmt_depth == IMAGE_FORMAT_ATI_DST24, "Unexpected depth format" );

	const unsigned int gbufferFlags		=		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE;
	const unsigned int lightAccumFlags	=		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE;
	const unsigned int volumAccumFlags	=		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
	const unsigned int depthFlags		=		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
	const unsigned int shadowColorFlags =		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE;
	const unsigned int projVGUIFlags	=		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
	const unsigned int radAlbedoNormalFlags =	TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE;
	const unsigned int radBufferFlags	=		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
	const unsigned int radNormalFlags	=		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE;

	// The previous frame is drained under the material-system lock.
	// Clear raw shader references and material variables before the last
	// owner releases a target. Reuse named targets when merely resizing.
	if ( historyChanged )
	{
		GetDeferredExt()->CommitTexture_TAA( NULL, NULL );
		if ( temporal )
		{
			g_tex_TAAHist[0].Shutdown();
			g_tex_TAAHist[1].Shutdown();
			if ( !g_bHDRScene )
				g_tex_TAADepthPrev.Shutdown();
		}
	}
	if ( smaaChanged && !smaa )
		DeferredPostFX_SetSMAAInputs( NULL, NULL );
#if DEFCFG_LIGHTCTRL_PACKING && DEFCFG_DEFERRED_SHADING == 1
	if ( materialChanged && !bInitial )
		g_tex_Specular.Shutdown();
#endif
	// Native LDR bypasses the scene targets without changing the G-buffer.
	// The atlas, GI and weather do not depend on the scene colour format.
	if ( sceneChanged && !bInitial )
	{
		g_tex_Scene.Shutdown( !wantScene );
		g_tex_SceneCopy.Shutdown( !wantScene );
		g_tex_SceneHalf.Shutdown( !wantScene );
	}
	const bool bNeedLiteralDrop = !bInitial && bScreenRTs;
	if ( bNeedLiteralDrop )
	{
		// Drop prior references to RT_SIZE_LITERAL (and scaled) targets BEFORE BeginRenderTargetAllocation
		// so Source's texture manager destroys the old dimensions instead of handing back stale sizes.
		if ( g_bRenderScaled || bScaleModeChanged )
		{
			g_tex_Normals.Shutdown();
			g_tex_Lightaccum.Shutdown();
			g_tex_Depth.Shutdown();
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
			g_tex_LightCtrl.Shutdown();
#elif DEFCFG_DEFERRED_SHADING == 1
			g_tex_Albedo.Shutdown();
#endif
			for ( int i = 0; i < 2; i++ )
				g_tex_VolumetricsBuffer[ i ].Shutdown();
			for ( CTextureReference &layer : g_tex_ShaftLayers ) layer.Shutdown();
		}
		g_tex_DepthMip.Shutdown();
		g_tex_DepthQuarter.Shutdown();
		g_tex_SSR.Shutdown();
		g_tex_ReflectTable.Shutdown();
		g_tex_ProbeMix.Shutdown();
		g_tex_SSRBlur.Shutdown();
		g_tex_PuddleRefl.Shutdown();
	}

	// Always query _rt_FullFrameFB format for diagnostic logging, then allocate _rt_hl2rpm_post_ldr
	// unconditionally as 32-bit RGBA8888 + MATERIAL_RT_DEPTH_SHARED (0 extra depth VRAM).
	// Previously gating on startup fmtEngineFB raced HDR_TYPE_NONE (menu) -> HDR_TYPE_INTEGER (map),
	// leaving GetDefRT_PostLDR() == NULL so both postfx->aa and wet_gbuf fell back to 64-bit RTs!
	ImageFormat fmtEngineFB = IMAGE_FORMAT_UNKNOWN;
	if ( bScreenRTs )
	{
		ITexture *pEngineFB = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET, false );
		fmtEngineFB = ( pEngineFB && !pEngineFB->IsError() ) ? pEngineFB->GetImageFormat() : IMAGE_FORMAT_UNKNOWN;
	}

	materials->BeginRenderTargetAllocation();
	s_ResizeTimes.begin = Plat_FloatTime();

	shadowData_general_t generalShadowData;
	const bool bPointShadowLegacy = r_deferred_shadowpoint_legacy.GetBool();
	generalShadowData.iPointShadowMode = bPointShadowLegacy ? 0 : 1;

	const bool bOrthoRTs = bInitial || bScreenRTs
		|| ( fmt_depthOrtho != g_fmtLastDepthOrtho )
		|| ( r_deferred_radiosity.GetBool() != g_bLastRadiosity );

	// Linear FP16 scene for HDR. Scaled and temporal LDR match the
	// backbuffer format. All three cases share the main depth stencil.
	if ( sceneChanged && wantScene )
	{
		const ImageFormat fmtScene = g_bHDRScene ? IMAGE_FORMAT_RGBA16161616F : materials->GetBackBufferFormat();
		const unsigned int sceneFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
		g_tex_Scene.Init( CreateFrameSizedRT( "_rt_hl2rpm_scene", 1, fmtScene, MATERIAL_RT_DEPTH_SHARED, sceneFlags ) );
		g_tex_SceneCopy.Init( CreateFrameSizedRT( "_rt_hl2rpm_scenecopy", 1, fmtScene, MATERIAL_RT_DEPTH_NONE, sceneFlags ) );
		g_tex_SceneHalf.Init( CreateFrameSizedRT( "_rt_hl2rpm_scene_half", 2, fmtScene, MATERIAL_RT_DEPTH_NONE, sceneFlags ) );
	}
	if ( historyChanged )
	{
		if ( temporal )
		{
			const ImageFormat fmtScene = g_bHDRScene ? IMAGE_FORMAT_RGBA16161616F : materials->GetBackBufferFormat();
			const unsigned int sceneFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
			// Keep the G-buffer, shading, CSM, weather and HDR scene at the
			// selected render scale. Only the two colour/depth histories grow.
			const char *histNames[] = { "_rt_hl2rpm_taa_hist0", "_rt_hl2rpm_taa_hist1" };
			for ( int i = 0; i < 2; ++i )
			{
				g_tex_TAAHist[i].Init( upsampleHistory
					? materials->CreateNamedRenderTargetTextureEx2( histNames[i], 128, 128,
						RT_SIZE_FULL_FRAME_BUFFER, fmtScene, MATERIAL_RT_DEPTH_NONE, sceneFlags, 0 )
					: CreateFrameSizedRT( histNames[i], 1, fmtScene, MATERIAL_RT_DEPTH_NONE, sceneFlags ) );
			}
			if ( g_tex_TAAHist[0].IsValid() )
				Msg( "[deferred] temporal input %dx%d history %dx%d\n", g_iFrameW, g_iFrameH,
					g_tex_TAAHist[0]->GetActualWidth(), g_tex_TAAHist[0]->GetActualHeight() );
		}
		// FP16 history stores depth in alpha. LDR history requires a separate
		// depth copy, including at native resolution.
		if ( temporal && !g_bHDRScene )
			g_tex_TAADepthPrev.Init( CreateFrameSizedRT( "_rt_hl2rpm_taa_depth_prev", 1, IMAGE_FORMAT_R32F, MATERIAL_RT_DEPTH_NONE,
				TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_POINTSAMPLE | TEXTUREFLAGS_RENDERTARGET ) );
	}
	if ( historyChanged || materialChanged || objectMotion != g_bScreenRTsMotion )
		DeferredPostFX_ResetTAA();

	if ( smaaChanged && smaa )
	{
		const unsigned int postFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
		// HL2RPM (Phase 6): SMAA 1x edge and blending-weight targets (RGBA8888, sharing the main
		// backbuffer D24S8 surface so pass 0 stamps stencil=1 on detected edges and pass 1 skips non-edges).
		g_tex_SMAAEdges.Init( materials->CreateNamedRenderTargetTextureEx2(
			"_rt_hl2rpm_smaa_edges", 128, 128,
			RT_SIZE_FULL_FRAME_BUFFER,
			IMAGE_FORMAT_RGBA8888,
			MATERIAL_RT_DEPTH_SHARED,
			postFlags, 0 ) );
		g_tex_SMAABlend.Init( materials->CreateNamedRenderTargetTextureEx2(
			"_rt_hl2rpm_smaa_blend", 128, 128,
			RT_SIZE_FULL_FRAME_BUFFER,
			IMAGE_FORMAT_RGBA8888,
			MATERIAL_RT_DEPTH_SHARED,
			postFlags, 0 ) );
	}
#if DEFCFG_LIGHTCTRL_PACKING && DEFCFG_DEFERRED_SHADING == 1
	if ( materialChanged )
	{
		g_tex_Specular.Init( CreateFrameSizedRT( DEFRTNAME_GBUFFER3, 1,
			fmt_gbuffer3,
			MATERIAL_RT_DEPTH_NONE,
			gbufferFlags ) );
		if ( wideMaterials && g_tex_Specular.IsValid() )
			Msg( "[deferred] HDR material format %d (requested %d)\n", (int)g_tex_Specular->GetImageFormat(), (int)fmt_gbuffer3 );
	}
#endif
	g_bScreenRTsHDR = g_bHDRScene;
	g_bScreenRTsTemporal = temporal;
	g_bScreenRTsTAAU = upsampleHistory;
	g_bScreenRTsMotion = objectMotion;
	g_bWideMaterials = wideMaterials;
	g_bScreenRTsSMAA = smaa;
	s_ResizeTimes.scene = Plat_FloatTime();

	if ( bScreenRTs )
	{
		g_iScreenRTsW = g_iFrameW;
		g_iScreenRTsH = g_iFrameH;
		g_bScreenRTsScaled = g_bRenderScaled;
		g_iScreenRTsBackW = iBackW;
		g_iScreenRTsBackH = iBackH;

		{
			// Unconditional 32-bit RGBA8888 RT sharing the main backbuffer depth-stencil surface (0 extra depth VRAM):
			// reused pre-lighting by WeatherRender_WetGBuffer (-24.9 MB/f vs RGBA16F scratch w/ HW stencil sky-skip)
			// and post-tonemap by DeferredPostFX_Draw -> DrawDeferredFXAA (packed Rec.601 luma in alpha, full-rate ROP/TMU!).
			const unsigned int postFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
			g_tex_PostLDR.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_post_ldr", 128, 128,
				RT_SIZE_FULL_FRAME_BUFFER,
				IMAGE_FORMAT_RGBA8888,
				MATERIAL_RT_DEPTH_SHARED,
				postFlags, 0 ) );
		}
		DevMsg( "[deferred_rt] _rt_FullFrameFB fmt=%d postLDR valid=%d err=%d fmt=%d size=%dx%d scene=%dx%d sceneHalf=%dx%d\n",
			(int)fmtEngineFB,
			g_tex_PostLDR.IsValid() ? 1 : 0,
			( g_tex_PostLDR.IsValid() && g_tex_PostLDR->IsError() ) ? 1 : 0,
			( g_tex_PostLDR.IsValid() && !g_tex_PostLDR->IsError() ) ? (int)g_tex_PostLDR->GetImageFormat() : -1,
			( g_tex_PostLDR.IsValid() && !g_tex_PostLDR->IsError() ) ? g_tex_PostLDR->GetActualWidth() : 0,
			( g_tex_PostLDR.IsValid() && !g_tex_PostLDR->IsError() ) ? g_tex_PostLDR->GetActualHeight() : 0,
			( g_tex_Scene.IsValid() && !g_tex_Scene->IsError() ) ? g_tex_Scene->GetActualWidth() : 0,
			( g_tex_Scene.IsValid() && !g_tex_Scene->IsError() ) ? g_tex_Scene->GetActualHeight() : 0,
			( g_tex_SceneHalf.IsValid() && !g_tex_SceneHalf->IsError() ) ? g_tex_SceneHalf->GetActualWidth() : 0,
			( g_tex_SceneHalf.IsValid() && !g_tex_SceneHalf->IsError() ) ? g_tex_SceneHalf->GetActualHeight() : 0 );

		// Both Normals and Albedo share the backbuffer HW depth surface (0 extra VRAM):
		// G-Buffer pass binds RT0=Albedo, 1-Pass PBR Decal pass binds RT0=Normals.
		g_tex_Normals.Init( CreateFrameSizedRT( DEFRTNAME_GBUFFER0, 1,
			fmt_gbuffer0,
			MATERIAL_RT_DEPTH_SHARED,
			gbufferFlags ) );

		g_tex_Depth.Init( CreateFrameSizedRT( DEFRTNAME_GBUFFER1, 1,
			fmt_gbuffer1,
			MATERIAL_RT_DEPTH_NONE,
			gbufferFlags ) );

#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
		g_tex_LightCtrl.Init( CreateFrameSizedRT( DEFRTNAME_GBUFFER2, 1,
			fmt_gbuffer2,
			MATERIAL_RT_DEPTH_NONE,
			gbufferFlags ) );
#elif DEFCFG_DEFERRED_SHADING == 1
		g_tex_Albedo.Init( CreateFrameSizedRT( DEFRTNAME_GBUFFER2, 1,
			fmt_gbuffer2,
			MATERIAL_RT_DEPTH_SHARED,
			gbufferFlags ) );
#endif

#if ( DEFCFG_DEFERRED_SHADING == 0 )
		g_tex_Lightaccum.Init( CreateFrameSizedRT( DEFRTNAME_LIGHTACCUM, 1,
			fmt_lightAccum,
			MATERIAL_RT_DEPTH_NONE,
			lightAccumFlags ) );
#else
		// HL2RPM (Phase 2): Full Deferred PBR shades directly into _rt_hl2rpm_scene (RGBA16F);
		// _rt_LightAccum is deleted (-16.6 MB VRAM at 1080p!).
		g_tex_Lightaccum.Shutdown();
		NOTE_UNUSED( fmt_lightAccum );
		NOTE_UNUSED( lightAccumFlags );
#endif

		for ( int i = 0; i < 2; i++ )
			g_tex_VolumetricsBuffer[ i ].Init( CreateFrameSizedRT(
				VarArgs( "%s%02i", DEFRTNAME_VOLUMACCUM, i ), 4,
				fmt_volumAccum,
				MATERIAL_RT_DEPTH_NONE,
				volumAccumFlags ) );

		// 3.4 MiB at 1440 x 810. Keep these separate from additive RGB
		// spotlight fog and crepuscular rays. Those can coexist with the sun.
		for ( int i = 0; i < ARRAYSIZE( g_tex_ShaftLayers ); ++i )
			g_tex_ShaftLayers[i].Init( CreateFrameSizedRT( VarArgs( "_rt_meridian_shaft_%d", i ),
				4, fmt_volumAccum, MATERIAL_RT_DEPTH_NONE, volumAccumFlags ) );

		// HL2RPM (Phase 5): _rt_VolumPrepass deleted (replaced by exact analytical ray-sphere/cone intersection!)
		g_tex_VolumePrepass.Shutdown();

		g_tex_SkyAtmoTransmittanceLUT.Init( materials->CreateNamedRenderTargetTextureEx2(
			"_rt_SkyAtmoTransmittanceLUT",
			256, 64,
			RT_SIZE_NO_CHANGE,
			IMAGE_FORMAT_RGBA16161616F,
			MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT,	// HL2RPM: bilinear, point sampling made steps in the sky
			0 ) );

		g_tex_SkyAtmoMultiScatteringLUT.Init( materials->CreateNamedRenderTargetTextureEx2(
			"_rt_SkyAtmoMultiScatteringLUT",
			64, 16,
			RT_SIZE_NO_CHANGE,
			IMAGE_FORMAT_RGBA16161616F,
			MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT,	// HL2RPM: bilinear, point sampling made steps in the sky
			0 ) );

		g_tex_SkyAtmoSkyViewLUT.Init( materials->CreateNamedRenderTargetTextureEx2(
			"_rt_SkyAtmoSkyViewLUT",
			192, 108,
			RT_SIZE_NO_CHANGE,
			IMAGE_FORMAT_RGBA16161616F,
			MATERIAL_RT_DEPTH_NONE,
			TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT,	// HL2RPM: bilinear, point sampling made steps in the sky
			0 ) );

		// HL2RPM (Phase 3): Shared Half-Res Depth Pyramid atlas (Mip 1 W/2xH/2 + Mip 2 W/4xH/4 + Mip 3 W/8xH/8 + Mip 4 W/16xH/16)
		// Used by Unified 2-Tier SSR (Phase 3), Multi-Bounce GTAO & Temporal SSGI (Phase 4), and Bilateral Volumetrics (Phase 5).
		{
			const int iBaseW = ( g_iFrameW > 0 ) ? g_iFrameW : Max( iBackW, 128 );
			const int iBaseH = ( g_iFrameH > 0 ) ? g_iFrameH : Max( iBackH, 128 );
			const int wHalf = Max( 16, iBaseW / 2 );
			const int hHalf = Max( 16, iBaseH / 2 );
			const int wQuarter = Max( 8, wHalf / 2 );
			const int hQuarter = Max( 8, hHalf / 2 );
			const int atlasW = wHalf + wQuarter;
			const int atlasH = hHalf;
			g_iDepthMipHalfW = wHalf;
			g_iDepthMipHalfH = hHalf;
			g_iDepthMipAtlasW = atlasW;
			g_iDepthMipAtlasH = atlasH;

			g_tex_DepthMip.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_depth_mip",
				atlasW, atlasH,
				RT_SIZE_LITERAL,
				IMAGE_FORMAT_R32F,
				MATERIAL_RT_DEPTH_NONE,
				gbufferFlags,
				0 ) );

			g_tex_DepthQuarter.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_depth_q",
				wQuarter, hQuarter,
				RT_SIZE_LITERAL,
				IMAGE_FORMAT_R32F,
				MATERIAL_RT_DEPTH_NONE,
				gbufferFlags,
				0 ) );

			// Dynamic Prefiltered Sky IBL (128x128 sharp source + 256x128 5-level octahedral FP16 atlas = 0.37 MB)
			const unsigned int iblFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
			// Two 192x192 lattices for this view: sky and fixed lamps.
			g_tex_ProbeMix.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_meridian_probe_mix", 384, 192, RT_SIZE_NO_CHANGE,
				IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, iblFlags, 0 ) );
			g_tex_ReflectTable.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_meridian_reflect_table", 16, 4, RT_SIZE_NO_CHANGE,
				IMAGE_FORMAT_RGBA32323232F, MATERIAL_RT_DEPTH_NONE, iblFlags | TEXTUREFLAGS_POINTSAMPLE, 0 ) );
			g_tex_SkyIBLSrc.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_sky_ibl_src",
				128, 128,
				RT_SIZE_NO_CHANGE,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_NONE,
				iblFlags,
				0 ) );
			g_tex_SkyIBL.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_sky_ibl",
				256, 128,
				RT_SIZE_NO_CHANGE,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_NONE,
				iblFlags,
				0 ) );

			// Half-Res Glossy SSR & Bilateral Blur targets (RGBA16F)
			g_tex_SSR.Init( CreateFrameSizedRT(
				"_rt_hl2rpm_ssr", 2,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_NONE,
				iblFlags ) );
			g_tex_SSRBlur.Init( CreateFrameSizedRT(
				"_rt_hl2rpm_ssr_blur", 2,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_NONE,
				iblFlags ) );

			// Half-Res Linear HDR Planar Puddle Reflection target (separate depth preserves main HW Z-buffer)
			g_tex_PuddleRefl.Init( CreateFrameSizedRT(
				"_rt_hl2rpm_puddle_refl", 2,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_SEPARATE,
				iblFlags ) );

			// Real-time 360° Dynamic Camera Environment Probe (128x128 per face, 384x256 3x2 atlas, zero env_cubemap!)
			g_tex_EnvFace.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_env_face",
				128, 128,
				RT_SIZE_NO_CHANGE,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_SEPARATE,
				iblFlags,
				0 ) );
			g_tex_EnvFaces.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_env_faces",
				384, 256,
				RT_SIZE_NO_CHANGE,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_NONE,
				iblFlags,
				0 ) );
			g_tex_EnvIBLSrc.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_env_ibl_src",
				128, 128,
				RT_SIZE_NO_CHANGE,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_NONE,
				iblFlags,
				0 ) );
			g_tex_EnvIBL.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_hl2rpm_env_ibl",
				256, 128,
				RT_SIZE_NO_CHANGE,
				IMAGE_FORMAT_RGBA16161616F,
				MATERIAL_RT_DEPTH_NONE,
				iblFlags,
				0 ) );
		}

		for ( int i = 0; i < NUM_PROJECTABLE_VGUI; i++ )
		{
			g_tex_ProjectableVGUI[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_PROJECTABLE_VGUI, i ),
				PROJECTABLE_VGUI_RES, PROJECTABLE_VGUI_RES,
				RT_SIZE_NO_CHANGE,
				fmt_projVGUI,
				MATERIAL_RT_DEPTH_NONE,
				projVGUIFlags, 0 ) );
		}

		// HL2RPM: clouds, rain occlusion map, ambient occlusion
		InitWeatherRTs();
	}

	if ( bOrthoRTs )
	{
		g_fmtLastDepthOrtho = fmt_depthOrtho;
		g_bLastRadiosity = r_deferred_radiosity.GetBool();

		for ( int i = 0; i < MAX_SHADOW_ORTHO; i++ )
		{
#if CSM_USE_COMPOSITED_TARGET
			// HL2RPM: composited CSM only ever binds index 0 (4096x4096 2x2 atlas).
			// Previously slots 1..7 allocated 7 unused 4096x4096 NV_DST24 + R32F pairs = 896 MB dead VRAM,
			// overflowing 2 GB GPUs (GTX 960M) into PCIe system RAM thrashing!
			if ( i > 0 )
			{
				g_tex_ShadowDepth_Ortho[i].Init( g_tex_ShadowDepth_Ortho[0] );
				g_tex_ShadowColor_Ortho[i].Init( g_tex_ShadowColor_Ortho[0] );
#if DEFCFG_ENABLE_RADIOSITY
				g_tex_ShadowRad_Albedo_Ortho[i].Init( g_tex_ShadowRad_Albedo_Ortho[0] );
				g_tex_ShadowRad_Normal_Ortho[i].Init( g_tex_ShadowRad_Normal_Ortho[0] );
#endif
				continue;
			}
			int iResolution_x = CSM_COMP_RES_X;
			int iResolution_y = CSM_COMP_RES_Y;
#else
			const cascade_t &c = GetCascadeInfo( i );
			int iResolution_x = c.iResolution;
			int iResolution_y = c.iResolution;
#endif

			g_tex_ShadowDepth_Ortho[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWDEPTH_ORTHO, i ),
				iResolution_x, iResolution_y,
				RT_SIZE_NO_CHANGE,
				fmt_depthOrtho,
				MATERIAL_RT_DEPTH_NONE,
				depthFlags, 0 ) );

			// HL2RPM: the sun atlas' color target keeps the caster depth (R32F) for the
			// PCSS blocker search - the hardware shadow map can only be compared against.
			// (Not with radiosity on: its MRT albedo/normal targets are 24 bit.)
			const bool bRawDepth = !bShadowUseColor && !r_deferred_radiosity.GetBool();
			g_tex_ShadowColor_Ortho[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWCOLOR_ORTHO, i ),
				iResolution_x, iResolution_y,
				RT_SIZE_NO_CHANGE,
				bRawDepth ? IMAGE_FORMAT_R32F : fmt_depthColor,
				MATERIAL_RT_DEPTH_NONE,
				shadowColorFlags, 0 ) );
			g_bShadowRawDepth = bRawDepth;

#if DEFCFG_ENABLE_RADIOSITY
			// HL2RPM: the radiosity MRT targets must match the shadow atlas, but they're only
			// used when r_deferred_radiosity is on. Don't burn 2x the atlas in VRAM otherwise.
			g_bRadiosityRTsFullSize = r_deferred_radiosity.GetBool();
			const int iRadRes_x = g_bRadiosityRTsFullSize ? iResolution_x : 16;
			const int iRadRes_y = g_bRadiosityRTsFullSize ? iResolution_y : 16;

			g_tex_ShadowRad_Albedo_Ortho[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWRAD_ALBEDO_ORTHO, i ),
				iRadRes_x, iRadRes_y,
				RT_SIZE_NO_CHANGE,
				fmt_radAlbedo,
				MATERIAL_RT_DEPTH_NONE,
				radAlbedoNormalFlags, 0 ) );

			g_tex_ShadowRad_Normal_Ortho[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWRAD_NORMAL_ORTHO, i ),
				iRadRes_x, iRadRes_y,
				RT_SIZE_NO_CHANGE,
				fmt_radNormal,
				MATERIAL_RT_DEPTH_NONE,
				radAlbedoNormalFlags, 0 ) );
#endif

			Assert( iResolution_y == g_tex_ShadowDepth_Ortho[i]->GetActualHeight() );
			Assert( iResolution_y == g_tex_ShadowColor_Ortho[i]->GetActualHeight() );
			Assert( iResolution_x == g_tex_ShadowDepth_Ortho[i]->GetActualWidth() );
			Assert( iResolution_x == g_tex_ShadowColor_Ortho[i]->GetActualWidth() );
		}

		// HL2RPM: 0-byte NULL color RT matching the 4096x4096 ortho atlas so Cascades 1..3
		// run on Maxwell's 2x-4x hardware Z-only fast path (no R32F color clear or write!).
		if ( !bShadowUseColor )
		{
			g_tex_ShadowNull_Ortho.Init( materials->CreateNamedRenderTargetTextureEx2(
				"_rt_ShadowNull_ortho",
				CSM_COMP_RES_X, CSM_COMP_RES_Y,
				RT_SIZE_NO_CHANGE,
				materials->GetNullTextureFormat(),
				MATERIAL_RT_DEPTH_NONE,
				shadowColorFlags, 0 ) );
		}
		else
		{
			g_tex_ShadowNull_Ortho.Shutdown();
		}
	}

	if ( bScreenRTs )
	{
		InitSSAORTs();
		InitGIRTs();
		InitLightReachRTs();
		InitPostFXRTs();
		InitItemPreviewRT();
		InitTerminalScreenRT();
		InitLockpickRT();

#if DEFCFG_ENABLE_RADIOSITY
		for ( int i = 0; i < 2; i++ )
		{
			g_tex_RadiosityBuffer[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_RADIOSITY_BUFFER, i ),
				RADIOSITY_BUFFER_RES_X, RADIOSITY_BUFFER_RES_Y,
				RT_SIZE_NO_CHANGE,
				fmt_radBuffer,
				MATERIAL_RT_DEPTH_NONE,
				radBufferFlags, 0 ) );

			g_tex_RadiosityNormal[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_RADIOSITY_NORMAL, i ),
				RADIOSITY_BUFFER_RES_X, RADIOSITY_BUFFER_RES_Y,
				RT_SIZE_NO_CHANGE,
				fmt_radNormal,
				MATERIAL_RT_DEPTH_NONE,
				radNormalFlags, 0 ) );
		}
#endif
	}

	for ( int i = 0; i < MAX_SHADOW_PROJ; i++ )
	{
		int res = GetShadowResolution_Spot();
		generalShadowData.iPROJ_Res = res;
		bool bFirst = i == 0;

		if ( !bShadowUseColor || bFirst )
			g_tex_ShadowDepth_Proj[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWDEPTH_PROJ, i ),
				res, res,
				RT_SIZE_NO_CHANGE,
				fmt_depthProj,
				MATERIAL_RT_DEPTH_NONE,
				depthFlags, 0 ) );
		else
			g_tex_ShadowDepth_Proj[i].Init( g_tex_ShadowDepth_Proj[0] );

		if ( bShadowUseColor || bFirst )
			g_tex_ShadowColor_Proj[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWCOLOR_PROJ, i ),
				res, res,
				RT_SIZE_NO_CHANGE,
				fmt_depthColor,
				MATERIAL_RT_DEPTH_NONE,
				shadowColorFlags, 0 ) );
		else
			g_tex_ShadowColor_Proj[i].Init( g_tex_ShadowColor_Proj[0] );

		Assert( res == g_tex_ShadowDepth_Proj[i]->GetActualHeight() );
		Assert( res == g_tex_ShadowColor_Proj[i]->GetActualHeight() );
		Assert( res == g_tex_ShadowDepth_Proj[i]->GetActualWidth() );
		Assert( res == g_tex_ShadowColor_Proj[i]->GetActualWidth() );

#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
		res = GetShadowResolution_Spot_LOD1();
		generalShadowData.iPROJ_Res_LOD1 = res;

		if ( !bShadowUseColor || bFirst )
			g_tex_ShadowDepth_Proj_LOD1[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWDEPTH_PROJ_LOD1, i ),
				res, res,
				RT_SIZE_NO_CHANGE,
				fmt_depth,
				MATERIAL_RT_DEPTH_NONE,
				depthFlags, 0 ) );
		else
			g_tex_ShadowDepth_Proj_LOD1[i].Init( g_tex_ShadowDepth_Proj_LOD1[0] );

		if ( bShadowUseColor || bFirst )
			g_tex_ShadowColor_Proj_LOD1[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWCOLOR_PROJ_LOD1, i ),
				res, res,
				RT_SIZE_NO_CHANGE,
				fmt_depthColor,
				MATERIAL_RT_DEPTH_NONE,
				shadowColorFlags, 0 ) );
		else
			g_tex_ShadowColor_Proj_LOD1[i].Init( g_tex_ShadowColor_Proj_LOD1[0] );

		Assert( res == g_tex_ShadowDepth_Proj_LOD1[i]->GetActualHeight() );
		Assert( res == g_tex_ShadowColor_Proj_LOD1[i]->GetActualHeight() );
		Assert( res == g_tex_ShadowDepth_Proj_LOD1[i]->GetActualWidth() );
		Assert( res == g_tex_ShadowColor_Proj_LOD1[i]->GetActualWidth() );

		res = GetShadowResolution_Spot_LOD2();
		generalShadowData.iPROJ_Res_LOD2 = res;

		if ( !bShadowUseColor || bFirst )
			g_tex_ShadowDepth_Proj_LOD2[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWDEPTH_PROJ_LOD2, i ),
				res, res,
				RT_SIZE_NO_CHANGE,
				fmt_depth,
				MATERIAL_RT_DEPTH_NONE,
				depthFlags, 0 ) );
		else
			g_tex_ShadowDepth_Proj_LOD2[i].Init( g_tex_ShadowDepth_Proj_LOD2[0] );

		if ( bShadowUseColor || bFirst )
			g_tex_ShadowColor_Proj_LOD2[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWCOLOR_PROJ_LOD2, i ),
				res, res,
				RT_SIZE_NO_CHANGE,
				fmt_depthColor,
				MATERIAL_RT_DEPTH_NONE,
				shadowColorFlags, 0 ) );
		else
			g_tex_ShadowColor_Proj_LOD2[i].Init( g_tex_ShadowColor_Proj_LOD2[0] );

		Assert( res == g_tex_ShadowDepth_Proj_LOD2[i]->GetActualHeight() );
		Assert( res == g_tex_ShadowColor_Proj_LOD2[i]->GetActualHeight() );
		Assert( res == g_tex_ShadowDepth_Proj_LOD2[i]->GetActualWidth() );
		Assert( res == g_tex_ShadowColor_Proj_LOD2[i]->GetActualWidth() );
#endif
	}

	// HL2RPM: the spot shadow cache - same size and format as the spot slots (the hardware depth
	// path only: with color shadow maps the light pass reads the color targets)
	{
		const int res = GetShadowResolution_Spot();
		// HL2RPM: allow the full 24-slot cached spot shadow pool at all resolutions so dense indoor
		// maps (e.g. ep2_outland_06, d1_trainstation_02) never evict or drop spot shadows.
		const int nMaxCache = MAX_SHADOW_CACHE_PROJ;
		const int nCache = bShadowUseColor ? 0 : LimitedShadowCache(
			Clamp( r_deferred_shadow_cache_spots.GetInt(), 0, nMaxCache ), res, res, fmt_depthProj );
		for ( int i = 0; i < MAX_SHADOW_CACHE_PROJ; i++ )
		{
			if ( i < nCache )
				g_tex_ShadowCache_Proj[i].Init( materials->CreateNamedRenderTargetTextureEx2(
					VarArgs( "_rt_defShadowCacheProj%02i", i ),
					res, res,
					RT_SIZE_NO_CHANGE,
					fmt_depthProj,
					MATERIAL_RT_DEPTH_NONE,
					depthFlags, 0 ) );
			else
				g_tex_ShadowCache_Proj[i].Shutdown( true );
		}
		g_nShadowCacheProj = nCache;
		g_bShadowSampleUsesColor = bShadowUseColor;
	}

	for ( int i = 0; i < MAX_SHADOW_DP; i++ )
	{
		int res_face = GetShadowResolution_Point();
		int res_x = bPointShadowLegacy ? res_face : res_face * 3;
		int res_y = res_face * 2;

		generalShadowData.iDPSM_Res_x = res_x;
		generalShadowData.iDPSM_Res_y = res_y;

		bool bFirst = i == 0;

		if ( !bShadowUseColor || bFirst )
			g_tex_ShadowDepth_DP[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWDEPTH_DP, i ),
				res_x, res_y,
				RT_SIZE_NO_CHANGE,
				fmt_depthProj,
				MATERIAL_RT_DEPTH_NONE,
				depthFlags, 0 ) );
		else
			g_tex_ShadowDepth_DP[i].Init( g_tex_ShadowDepth_DP[0] );

		if ( bShadowUseColor || bFirst )
			g_tex_ShadowColor_DP[i].Init( materials->CreateNamedRenderTargetTextureEx2(
				VarArgs( "%s%02i", DEFRTNAME_SHADOWCOLOR_DP, i ),
				res_x, res_y,
				RT_SIZE_NO_CHANGE,
				fmt_depthColor,
				MATERIAL_RT_DEPTH_NONE,
				shadowColorFlags, 0 ) );
		else
			g_tex_ShadowColor_DP[i].Init( g_tex_ShadowColor_DP[0] );

		Assert( res_y == g_tex_ShadowDepth_DP[i]->GetActualHeight() );
		Assert( res_y == g_tex_ShadowColor_DP[i]->GetActualHeight() );
		Assert( res_x == g_tex_ShadowDepth_DP[i]->GetActualWidth() );
		Assert( res_x == g_tex_ShadowColor_DP[i]->GetActualWidth() );
	}

	// HL2RPM: point-light cube shadow atlas cache (hardware depth cube-atlas path only; allow up to 8 slots at Ultra 1024^2, 12 below)
	{
		const int res_face = GetShadowResolution_Point();
		const int nMaxCacheDP = ( res_face >= 1024 ) ? 8 : MAX_SHADOW_CACHE_DP;
		const int nCacheDP = ( bShadowUseColor || bPointShadowLegacy )
			? 0 : LimitedShadowCache( Clamp( r_deferred_shadow_cache_points.GetInt(), 0, nMaxCacheDP ),
				res_face * 3, res_face * 2, fmt_depthProj );
		const int res_x = res_face * 3;
		const int res_y = res_face * 2;
		for ( int i = 0; i < MAX_SHADOW_CACHE_DP; i++ )
		{
			if ( i < nCacheDP )
				g_tex_ShadowCache_DP[i].Init( materials->CreateNamedRenderTargetTextureEx2(
					VarArgs( "_rt_defShadowCacheDP%02i", i ),
					res_x, res_y,
					RT_SIZE_NO_CHANGE,
					fmt_depthProj,
					MATERIAL_RT_DEPTH_NONE,
					depthFlags, 0 ) );
			else
				g_tex_ShadowCache_DP[i].Shutdown( true );
		}
		g_nShadowCacheDP = nCacheDP;
		DeferredShadowCache_InvalidateAll();
	}



	s_ResizeTimes.buffers = Plat_FloatTime();
	materials->EndRenderTargetAllocation();
	s_ResizeTimes.end = Plat_FloatTime();

	// Destroy unused named targets outside Source's allocation batch.
	// No more references may reach the following view.
	if ( historyChanged && !temporal )
	{
		g_tex_TAAHist[0].Shutdown( true );
		g_tex_TAAHist[1].Shutdown( true );
	}
	if ( historyChanged && ( !temporal || g_bHDRScene ) )
		g_tex_TAADepthPrev.Shutdown( true );
	if ( smaaChanged && !smaa )
	{
		g_tex_SMAAEdges.Shutdown( true );
		g_tex_SMAABlend.Shutdown( true );
	}
	if ( smaaChanged && smaa )
		DeferredPostFX_SetSMAAInputs( GetDefRT_SMAAEdges(), GetDefRT_SMAABlend() );

	// Read back ACTUAL allocated surface sizes after EndRenderTargetAllocation() so shaders
	// and viewports never exceed a target or sample stale UV extents on resolution changes.
	if ( g_tex_Scene.IsValid() && g_tex_Scene->GetActualWidth() > 0 && g_tex_Scene->GetActualHeight() > 0 )
	{
		if ( g_bRenderScaled )
		{
			g_iFrameW = Min( g_iFrameW, g_tex_Scene->GetActualWidth() );
			g_iFrameH = Min( g_iFrameH, g_tex_Scene->GetActualHeight() );
		}
		else
		{
			g_iFrameW = g_tex_Scene->GetActualWidth();
			g_iFrameH = g_tex_Scene->GetActualHeight();
		}
		g_iScreenRTsW = g_iFrameW;
		g_iScreenRTsH = g_iFrameH;
	}
	if ( g_tex_DepthMip.IsValid() && g_tex_DepthMip->GetActualWidth() > 0 && g_tex_DepthMip->GetActualHeight() > 0 )
	{
		const int actualAtlasW = g_tex_DepthMip->GetActualWidth();
		const int actualAtlasH = g_tex_DepthMip->GetActualHeight();
		// The atlas is h + floor(h / 2) texels wide. Invert that
		// packing exactly, including odd h. The secondary buffer needs
		// only floor(h / 2) columns or rows. Truncating both ways lost
		// the last line at 1440x810, misaligning SSAO, SSR and depth.
		const int maxHalfW = Max( 4, ( actualAtlasW * 2 + 1 ) / 3 );
		const int wantHalfW = Max( 4, g_iFrameW / 2 );
		const int wantHalfH = Max( 4, g_iFrameH / 2 );
		g_iDepthMipHalfW = Min( wantHalfW, maxHalfW );
		g_iDepthMipHalfH = Min( wantHalfH, actualAtlasH );
		if ( g_tex_DepthQuarter.IsValid() && g_tex_DepthQuarter->GetActualWidth() > 0 && g_tex_DepthQuarter->GetActualHeight() > 0 )
		{
			g_iDepthMipHalfW = Min( g_iDepthMipHalfW, g_tex_DepthQuarter->GetActualWidth() * 2 + 1 );
			g_iDepthMipHalfH = Min( g_iDepthMipHalfH, g_tex_DepthQuarter->GetActualHeight() * 2 + 1 );
		}
		g_iDepthMipAtlasW = actualAtlasW;
		g_iDepthMipAtlasH = actualAtlasH;
	}
	if ( bScreenRTs )
	{
		Msg( "[deferred] screen RTs resized: back=%dx%d frame=%dx%d scene=%dx%d depth=%dx%d depthMip=%dx%d(half=%dx%d) ssr=%dx%d\n",
			iBackW, iBackH, g_iFrameW, g_iFrameH,
			g_tex_Scene.IsValid() ? g_tex_Scene->GetActualWidth() : 0,
			g_tex_Scene.IsValid() ? g_tex_Scene->GetActualHeight() : 0,
			g_tex_Depth.IsValid() ? g_tex_Depth->GetActualWidth() : 0,
			g_tex_Depth.IsValid() ? g_tex_Depth->GetActualHeight() : 0,
			g_iDepthMipAtlasW, g_iDepthMipAtlasH, g_iDepthMipHalfW, g_iDepthMipHalfH,
			g_tex_SSR.IsValid() ? g_tex_SSR->GetActualWidth() : 0,
			g_tex_SSR.IsValid() ? g_tex_SSR->GetActualHeight() : 0 );
	}

	ITexture *pEffectiveSceneCopy = g_tex_SceneCopy.IsValid()
		? (ITexture *)g_tex_SceneCopy
		: materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET, false );
	if ( pEffectiveSceneCopy && pEffectiveSceneCopy->IsError() )
		pEffectiveSceneCopy = NULL;

	GetDeferredExt()->CommitTexture_General( g_tex_Normals, g_tex_Depth,
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
		g_tex_LightCtrl,
#elif DEFCFG_DEFERRED_SHADING == 1
		g_tex_Albedo,
		g_tex_Specular,
#endif
#if DEFCFG_DEFERRED_SHADING == 1
		pEffectiveSceneCopy
#else
		g_tex_Lightaccum
#endif
	);

	for ( int i = 0; i < MAX_SHADOW_ORTHO; i++ )
	{
		GetDeferredExt()->CommitTexture_CascadedDepth( i,
			bShadowUseColor ? g_tex_ShadowColor_Ortho[i] : g_tex_ShadowDepth_Ortho[i]
		);
		GetDeferredExt()->CommitTexture_CascadedDepthRaw( i, g_bShadowRawDepth ? (ITexture*)g_tex_ShadowColor_Ortho[i] : NULL );
	}

	for ( int i = 0; i < MAX_SHADOW_DP; i++ )
		GetDeferredExt()->CommitTexture_DualParaboloidDepth( i,
			bShadowUseColor ? g_tex_ShadowColor_DP[i] : g_tex_ShadowDepth_DP[i]
		);

	for ( int i = 0; i < MAX_SHADOW_PROJ; i++ )
		GetDeferredExt()->CommitTexture_ProjectedDepth( i,
			bShadowUseColor ? g_tex_ShadowColor_Proj[i] : g_tex_ShadowDepth_Proj[i]
		);

	GetDeferredExt()->CommitTexture_VolumePrePass( g_tex_VolumePrepass.IsValid() ? (ITexture *)g_tex_VolumePrepass : NULL );
	GetDeferredExt()->CommitTexture_SceneCopy( pEffectiveSceneCopy );
	GetDeferredExt()->CommitTexture_DepthPyramid( g_tex_DepthMip, g_tex_DepthQuarter );
	for ( int i = 0; i < ARRAYSIZE( g_tex_ShaftLayers ); ++i )
		GetDeferredExt()->CommitTexture_ShaftLayer( i, g_tex_ShaftLayers[i] );
	GetDeferredExt()->CommitDepthMipAtlasInfo( Vector4D( (float)g_iDepthMipHalfW, (float)g_iDepthMipHalfH, (float)g_iDepthMipAtlasW, (float)g_iDepthMipAtlasH ) );
	GetDeferredExt()->CommitTexture_SkyIBL( g_tex_SkyIBLSrc, g_tex_SkyIBL );
	GetDeferredExt()->CommitTexture_SSR( g_tex_SSR, g_tex_SSRBlur );
	GetDeferredExt()->CommitTexture_EnvProbe( g_tex_EnvFaces, g_tex_EnvIBLSrc, g_tex_EnvIBL, false );

	GetDeferredExt()->CommitShadowData_General( generalShadowData );

#if DEFCFG_ENABLE_RADIOSITY
	AssertMsg( MAX_SHADOW_ORTHO == 1, "You gotta fix the commit func now.." );
	GetDeferredExt()->CommitTexture_ShadowRadOutput_Ortho( g_tex_ShadowRad_Albedo_Ortho[0],
		g_tex_ShadowRad_Normal_Ortho[0] );
	GetDeferredExt()->CommitTexture_Radiosity( g_tex_RadiosityBuffer[0], g_tex_RadiosityBuffer[1],
		g_tex_RadiosityNormal[0], g_tex_RadiosityNormal[1] );
#endif
	if ( !bInitial && bScreenRTs )
		DeferredRTContentsInvalidated();
	else if ( !bInitial && sceneChanged )
	{
		// The exposure meter and reflections depend on the radiance format.
		DeferredPostFX_Reset();
		DeferredWaterTargets_Invalidate();
	}
	g_bInDeferredRTInit = false;
}

int GetShadowResolution_Spot()
{
	return g_iShadowSpotResActive;
}

#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
int GetShadowResolution_Spot_LOD1()
{
	return g_iShadowSpotResLod1Active;
}

int GetShadowResolution_Spot_LOD2()
{
	return g_iShadowSpotResLod2Active;
}
#endif

int GetShadowResolution_Point()
{
	return g_iShadowPointResActive;
}

#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
int GetShadowResolution_Point_LOD1()
{
	return g_iShadowPointResLod1Active;
}

int GetShadowResolution_Point_LOD2()
{
	return g_iShadowPointResLod2Active;
}
#endif

ITexture *GetDefRT_Normals()
{
	Assert( g_tex_Normals.IsValid() );
	return g_tex_Normals;
}

ITexture *GetDefRT_Depth()
{
	Assert( g_tex_Depth.IsValid() );
	return g_tex_Depth;
}

ITexture *GetDefRT_Albedo()
{
	Assert( g_tex_Albedo.IsValid() );
	return g_tex_Albedo;
}

ITexture *GetDefRT_Specular()
{
	Assert( g_tex_Specular.IsValid() );
	return g_tex_Specular;
}

ITexture *GetDefRT_Material()
{
	Assert( g_tex_Specular.IsValid() );
	return g_tex_Specular;
}

#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
ITexture *GetDefRT_LightCtrl()
{
	return g_tex_LightCtrl;
}
#endif

ITexture *GetDefRT_Lightaccum()
{
#if DEFCFG_DEFERRED_SHADING == 1
	return GetDefRT_SceneCopy();
#else
	Assert( g_tex_Lightaccum.IsValid() );
	return g_tex_Lightaccum;
#endif
}

ITexture *GetDefRT_VolumePrepass()
{
	return g_tex_VolumePrepass.IsValid() ? (ITexture *)g_tex_VolumePrepass : NULL;
}

ITexture *GetDefRT_ShaftLayer( int index )
{
	Assert( index >= 0 && index < ARRAYSIZE( g_tex_ShaftLayers ) );
	return g_tex_ShaftLayers[index];
}

ITexture *GetDefRT_VolumetricsBuffer( int index )
{
	Assert( g_tex_VolumetricsBuffer[ index ].IsValid() );
	return g_tex_VolumetricsBuffer[ index ];
}

ITexture *GetDefRT_SkyAtmoLUT()
{
	return GetDefRT_SkyAtmoSkyViewLUT();
}

ITexture *GetDefRT_SkyAtmoTransmittanceLUT()
{
	Assert( g_tex_SkyAtmoTransmittanceLUT.IsValid() );
	return g_tex_SkyAtmoTransmittanceLUT;
}

ITexture *GetDefRT_SkyAtmoMultiScatteringLUT()
{
	Assert( g_tex_SkyAtmoMultiScatteringLUT.IsValid() );
	return g_tex_SkyAtmoMultiScatteringLUT;
}

ITexture *GetDefRT_SkyAtmoSkyViewLUT()
{
	Assert( g_tex_SkyAtmoSkyViewLUT.IsValid() );
	return g_tex_SkyAtmoSkyViewLUT;
}

ITexture *GetDefRT_DepthMip()
{
	return g_tex_DepthMip.IsValid() ? (ITexture *)g_tex_DepthMip : NULL;
}

ITexture *GetDefRT_DepthQuarter()
{
	return g_tex_DepthQuarter.IsValid() ? (ITexture *)g_tex_DepthQuarter : NULL;
}

ITexture *GetDefRT_SkyIBLSrc()
{
	return g_tex_SkyIBLSrc.IsValid() ? (ITexture *)g_tex_SkyIBLSrc : NULL;
}

ITexture *GetDefRT_SkyIBL()
{
	return g_tex_SkyIBL.IsValid() ? (ITexture *)g_tex_SkyIBL : NULL;
}

ITexture *GetDefRT_SSR()
{
	return g_tex_SSR.IsValid() ? (ITexture *)g_tex_SSR : NULL;
}

ITexture *GetDefRT_ProbeMix()
{
	return g_tex_ProbeMix.IsValid() ? (ITexture *)g_tex_ProbeMix : NULL;
}

ITexture *GetDefRT_ReflectTable()
{
	return g_tex_ReflectTable.IsValid() ? (ITexture *)g_tex_ReflectTable : NULL;
}

ITexture *GetDefRT_SSRBlur()
{
	return g_tex_SSRBlur.IsValid() ? (ITexture *)g_tex_SSRBlur : NULL;
}

ITexture *GetDefRT_PuddleRefl()
{
	return g_tex_PuddleRefl.IsValid() ? (ITexture *)g_tex_PuddleRefl : NULL;
}

ITexture *GetDefRT_EnvFace()
{
	return g_tex_EnvFace.IsValid() ? (ITexture *)g_tex_EnvFace : NULL;
}

ITexture *GetDefRT_EnvFaces()
{
	return g_tex_EnvFaces.IsValid() ? (ITexture *)g_tex_EnvFaces : NULL;
}

ITexture *GetDefRT_EnvIBLSrc()
{
	return g_tex_EnvIBLSrc.IsValid() ? (ITexture *)g_tex_EnvIBLSrc : NULL;
}

ITexture *GetDefRT_EnvIBL()
{
	return g_tex_EnvIBL.IsValid() ? (ITexture *)g_tex_EnvIBL : NULL;
}

void GetDefRT_DepthMipLayout( int &wHalf, int &hHalf, int &atlasW, int &atlasH )
{
	wHalf = g_iDepthMipHalfW;
	hHalf = g_iDepthMipHalfH;
	atlasW = g_iDepthMipAtlasW;
	atlasH = g_iDepthMipAtlasH;
}

ITexture *GetDefRT_RadiosityBuffer( int index )
{
	Assert( index >= 0 && index < 2 );
	Assert( g_tex_RadiosityBuffer[ index ].IsValid() );
	return g_tex_RadiosityBuffer[ index ];
}

ITexture *GetDefRT_RadiosityNormal( int index )
{
	Assert( index >= 0 && index < 2 );
	Assert( g_tex_RadiosityNormal[ index ].IsValid() );
	return g_tex_RadiosityNormal[ index ];
}

ITexture *GetShadowColorRT_Ortho( int index )
{
	Assert( index >= 0 && index < MAX_SHADOW_ORTHO );
	Assert( g_tex_ShadowColor_Ortho[ index ].IsValid() );
	return g_tex_ShadowColor_Ortho[ index ];
}
ITexture *GetShadowDepthRT_Ortho( int index )
{
	Assert( index >= 0 && index < MAX_SHADOW_ORTHO );
	Assert( g_tex_ShadowDepth_Ortho[ index ].IsValid() );
	return g_tex_ShadowDepth_Ortho[ index ];
}

ITexture *GetShadowNullRT_Ortho()
{
	return g_tex_ShadowNull_Ortho.IsValid() ? (ITexture *)g_tex_ShadowNull_Ortho : NULL;
}

ITexture *GetShadowColorRT_Proj( int index )
{
	Assert( index >= 0 && index < MAX_SHADOW_PROJ );
	Assert( g_tex_ShadowColor_Proj[ index ].IsValid() );
	return g_tex_ShadowColor_Proj[ index ];
}
ITexture *GetShadowDepthRT_Proj( int index )
{
	Assert( index >= 0 && index < MAX_SHADOW_PROJ );
	Assert( g_tex_ShadowDepth_Proj[ index ].IsValid() );
	return g_tex_ShadowDepth_Proj[ index ];
}

ITexture *GetShadowSampleRT_Proj( int index )
{
	return g_bShadowSampleUsesColor ? GetShadowColorRT_Proj( index ) : GetShadowDepthRT_Proj( index );
}

int GetNumShadowCacheRT_Proj()
{
	return g_nShadowCacheProj;
}

ITexture *GetShadowCacheRT_Proj( int index )
{
	Assert( index >= 0 && index < g_nShadowCacheProj );
	return g_tex_ShadowCache_Proj[ index ];
}

ITexture *GetShadowColorRT_DP( int index )
{
	Assert( index >= 0 && index < MAX_SHADOW_DP );
	Assert( g_tex_ShadowColor_DP[ index ].IsValid() );
	return g_tex_ShadowColor_DP[ index ];
}
ITexture *GetShadowDepthRT_DP( int index )
{
	Assert( index >= 0 && index < MAX_SHADOW_DP );
	Assert( g_tex_ShadowDepth_DP[ index ].IsValid() );
	return g_tex_ShadowDepth_DP[ index ];
}

ITexture *GetShadowSampleRT_DP( int index )
{
	return g_bShadowSampleUsesColor ? GetShadowColorRT_DP( index ) : GetShadowDepthRT_DP( index );
}

int GetNumShadowCacheRT_DP()
{
	return g_nShadowCacheDP;
}

ITexture *GetShadowCacheRT_DP( int index )
{
	Assert( index >= 0 && index < g_nShadowCacheDP );
	return g_tex_ShadowCache_DP[ index ];
}
ITexture *GetProjectableVguiRT( int index )
{
	Assert( index >= 0 && index < NUM_PROJECTABLE_VGUI );
	Assert( g_tex_ProjectableVGUI[ index ].IsValid() );
	return g_tex_ProjectableVGUI[ index ];
}

ITexture *GetRadiosityAlbedoRT_Ortho( int index )
{
	Assert( index >= 0 && index < MAX_SHADOW_ORTHO );
	Assert( g_tex_ShadowRad_Albedo_Ortho[ index ].IsValid() );
	return g_tex_ShadowRad_Albedo_Ortho[ index ];
}
ITexture *GetRadiosityNormalRT_Ortho( int index )
{
	Assert( index >= 0 && index < MAX_SHADOW_ORTHO );
	Assert( g_tex_ShadowRad_Normal_Ortho[ index ].IsValid() );
	return g_tex_ShadowRad_Normal_Ortho[ index ];
}
