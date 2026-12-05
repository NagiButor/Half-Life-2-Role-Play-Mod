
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

extern void InitTerminalScreenRT();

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

static CTextureReference g_tex_ShadowColor_Ortho[ MAX_SHADOW_ORTHO ];
static bool g_bShadowRawDepth = false;	// HL2RPM: g_tex_ShadowColor_Ortho holds the caster depth (R32F)
static CTextureReference g_tex_ShadowDepth_Ortho[ MAX_SHADOW_ORTHO ];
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
static ConVar r_deferred_shadow_cache_spots( "r_deferred_shadow_cache_spots", "12", FCVAR_NONE,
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
static ConVar r_deferred_shadow_cache_points( "r_deferred_shadow_cache_points", "0", FCVAR_NONE,
	"HL2RPM: cached 3x2 cube shadow atlases for point lamps (0 = off by default; D3D9 NV_DST16 multi-tile atlases lose depth when skipped)",
	true, 0, true, MAX_SHADOW_CACHE_DP, OnShadowCacheCountChanged );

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
static CTextureReference g_tex_SSRBlur;
static CTextureReference g_tex_PuddleRefl;
static int g_iDepthMipHalfW = 1, g_iDepthMipHalfH = 1, g_iDepthMipAtlasW = 1, g_iDepthMipAtlasH = 1;

static bool g_bRadiosityRTsFullSize = false;
bool AreRadiosityRTsAvailable() { return g_bRadiosityRTsFullSize; }

static void OnShadowOrthoDepthChanged( IConVar *var, const char *pOldValue, float flOldValue )
{
	RequestDeferredRTRefresh();
}
static ConVar r_deferred_shadow_ortho_depth24( "r_deferred_shadow_ortho_depth24", "1", 0,
	"Sun shadow cascades in a 24 bit depth map where the hardware's shadow depth format is 16 bit", OnShadowOrthoDepthChanged );
static ConVar r_deferred_shadow_proj_depth24( "r_deferred_shadow_proj_depth24", "1", 0,
	"Point and spot light shadow maps in a 24 bit depth map where the hardware's shadow depth format is 16 bit (eliminates perspective depth quantization rings on flat walls)", OnShadowOrthoDepthChanged );

static float g_flDepthScalar = 65536.0f;
static float g_flProjDepthScalar = 65536.0f;
static bool g_bDeferredRTRefreshPending = false;
static bool g_bModeChangeRTRefreshPending = false;
static ImageFormat g_fmtLastDepthOrtho = IMAGE_FORMAT_UNKNOWN;
static bool g_bLastRadiosity = false;
static bool g_bInDeferredRTInit = false;

// HL2RPM: render scale & Linear FP16 HDR scene target (see deferred_rt.h)
static void OnRenderScaleChanged( IConVar *var, const char *pOldValue, float flOldValue )
{
	RequestDeferredRTRefresh();
}
static ConVar r_hl2rpm_renderscale( "r_hl2rpm_renderscale", "0.75", FCVAR_ARCHIVE,
	"HL2RPM: the 3D view is drawn at this part of the screen resolution and stretched to the screen "
	"(1 = native). Takes effect with the render targets (outside a map / the next start)",
	true, 0.5f, true, 1.0f, OnRenderScaleChanged );
static ConVar r_hl2rpm_hdr_scene( "r_hl2rpm_hdr_scene", "1", FCVAR_ARCHIVE,
	"HL2RPM: render the 3D scene into a Linear FP16 HDR render target (RGBA16F) before filmic tonemapping (0 = legacy 8-bit LDR)",
	true, 0.0f, true, 1.0f, OnRenderScaleChanged );
static bool g_bRenderScaled = false;
static bool g_bHDRScene = false;
static bool g_bScreenRTsScaled = false;
static bool g_bScreenRTsHDR = false;
static int g_iFrameW = 0, g_iFrameH = 0;
static int g_iScreenRTsW = -2, g_iScreenRTsH = -2;	// the frame the screen-sized targets were made for
static int g_iScreenRTsBackW = -2, g_iScreenRTsBackH = -2;	// backbuffer size (for literal backbuffer-sized RTs like Bloom)
static CTextureReference g_tex_Scene;
static CTextureReference g_tex_SceneCopy;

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
	if ( ( DeferredRenderScale_IsActive() || DeferredHDRScene_IsActive() ) && g_iFrameW > 0 && g_iFrameH > 0 )
	{
		w = g_iFrameW;
		h = g_iFrameH;
		return;
	}
	materials->GetBackBufferDimensions( w, h );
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
	return ( ( g_bHDRScene || g_bRenderScaled ) && g_tex_Scene.IsValid() ) ? (ITexture *)g_tex_Scene : NULL;
}

ITexture *GetDefRT_SceneCopy()
{
	return ( ( g_bHDRScene || g_bRenderScaled ) && g_tex_SceneCopy.IsValid() ) ? (ITexture *)g_tex_SceneCopy : NULL;
}

ITexture *CreateFrameSizedRT( const char *pszName, int iDivisor, int iFormat, int iDepth, unsigned int nFlags )
{
	// HL2RPM: Source has no RT_SIZE_HALF_FRAME_BUFFER, so iDivisor == 2 uses an exact literal half-res RT
	// both when render-scaled and at native 1.0 resolution (rebuilt cleanly on mode changes in InitDeferredRTs).
	if ( g_bRenderScaled || ( ( iDivisor == 2 || g_bHDRScene ) && g_iFrameW > 0 && g_iFrameH > 0 && iDivisor <= 2 ) )
		return materials->CreateNamedRenderTargetTextureEx2( pszName,
			Max( 1, g_iFrameW / iDivisor ), Max( 1, g_iFrameH / iDivisor ), RT_SIZE_LITERAL,
			(ImageFormat)iFormat, (MaterialRenderTargetDepth_t)iDepth, nFlags, 0 );
	return materials->CreateNamedRenderTargetTextureEx2( pszName, 128, 128,
		( iDivisor >= 4 ) ? RT_SIZE_HDR : RT_SIZE_FULL_FRAME_BUFFER_ROUNDED_UP,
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

void RequestDeferredRTRefresh()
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

	DevMsg( 2, "[deferred] render target refresh requested\n" );
	g_bDeferredRTRefreshPending = true;
}

void ServiceDeferredRTRefresh()
{
	if ( !g_bDeferredRTRefreshPending && !g_bModeChangeRTRefreshPending )
		return;

	// Resolution/video-mode changes MUST rebuild literal screen RTs before the next 3D frame
	// even while in-game (otherwise D3D9 binds a smaller shared depth-stencil to oversized color RTs).
	if ( engine->IsInGame() && !g_bModeChangeRTRefreshPending )
		return;

	DevMsg( 2, "[deferred] render targets re-created (pending refresh, modeChange=%d)\n", g_bModeChangeRTRefreshPending ? 1 : 0 );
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

void InitDeferredRTs( bool bInitial )
{
	g_bInDeferredRTInit = true;

	// HL2RPM: the screen-sized targets are made at the first init and rebuilt whenever the
	// 3D frame size, render-scale mode, or backbuffer dimensions change (literal half-res RTs
	// such as SSAO, clouds and packed Bloom need recreation on video mode changes too).
	LatchRenderScale();
	int iBackW = 0, iBackH = 0;
	materials->GetBackBufferDimensions( iBackW, iBackH );
	const bool bScreenRTs = bInitial || g_iFrameW != g_iScreenRTsW || g_iFrameH != g_iScreenRTsH
		|| g_bRenderScaled != g_bScreenRTsScaled || g_bHDRScene != g_bScreenRTsHDR
		|| iBackW != g_iScreenRTsBackW || iBackH != g_iScreenRTsBackH;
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
	// HL2RPM (Phase 2): 4x 32-bit MRT Full Deferred PBR G-Buffer (100% D3D9 compliant bit-depths):
	// RT0 = Albedo sRGB + AO (RGBA8888), RT1 = Linear Depth (R32F),
	// RT2 = OctNormal.rg + Roughness.b + Meta.a (RGBA8888),
	// RT3 = Metalness.r + F0.g + Transmission.b + Emissive.a (RGBA8888).
	const ImageFormat fmt_gbuffer2 = IMAGE_FORMAT_RGBA8888;
	const ImageFormat fmt_gbuffer3 = IMAGE_FORMAT_RGBA8888;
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

	materials->BeginRenderTargetAllocation();

	shadowData_general_t generalShadowData;
	const bool bPointShadowLegacy = r_deferred_shadowpoint_legacy.GetBool();
	generalShadowData.iPointShadowMode = bPointShadowLegacy ? 0 : 1;

	const bool bOrthoRTs = bInitial || bScreenRTs
		|| ( fmt_depthOrtho != g_fmtLastDepthOrtho )
		|| ( r_deferred_radiosity.GetBool() != g_bLastRadiosity );

	if ( bScreenRTs )
	{
		g_iScreenRTsW = g_iFrameW;
		g_iScreenRTsH = g_iFrameH;
		g_bScreenRTsScaled = g_bRenderScaled;
		g_bScreenRTsHDR = g_bHDRScene;
		g_iScreenRTsBackW = iBackW;
		g_iScreenRTsBackH = iBackH;

		// HL2RPM: the 3D scene target & copy - Linear FP16 HDR (RGBA16F) when HDR scene is enabled
		// (both at native 1.0x and <1.0x render scale), or backbuffer format when only render-scaled.
		// Shares the backbuffer's depth-stencil surface (zero extra depth VRAM).
		if ( g_bHDRScene || g_bRenderScaled )
		{
			const ImageFormat fmtScene = g_bHDRScene ? IMAGE_FORMAT_RGBA16161616F : materials->GetBackBufferFormat();
			const unsigned int sceneFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;
			g_tex_Scene.Init( CreateFrameSizedRT( "_rt_hl2rpm_scene", 1, fmtScene, MATERIAL_RT_DEPTH_SHARED, sceneFlags ) );
			g_tex_SceneCopy.Init( CreateFrameSizedRT( "_rt_hl2rpm_scenecopy", 1, fmtScene, MATERIAL_RT_DEPTH_NONE, sceneFlags ) );
		}
		else
		{
			g_tex_Scene.Shutdown();
			g_tex_SceneCopy.Shutdown();
		}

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

		g_tex_Specular.Init( CreateFrameSizedRT( DEFRTNAME_GBUFFER3, 1,
			fmt_gbuffer3,
			MATERIAL_RT_DEPTH_NONE,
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
	}

	if ( bScreenRTs )
	{
		InitSSAORTs();
		InitGIRTs();
		InitLightReachRTs();
		InitPostFXRTs();
		InitItemPreviewRT();
		InitTerminalScreenRT();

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
		const int nCache = bShadowUseColor ? 0 : Clamp( r_deferred_shadow_cache_spots.GetInt(), 0, MAX_SHADOW_CACHE_PROJ );
		const int res = GetShadowResolution_Spot();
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
				g_tex_ShadowCache_Proj[i].Shutdown();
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

	// HL2RPM: point-light cube shadow atlas cache (hardware depth cube-atlas path only)
	{
		const int nCacheDP = ( bShadowUseColor || bPointShadowLegacy )
			? 0 : Clamp( r_deferred_shadow_cache_points.GetInt(), 0, MAX_SHADOW_CACHE_DP );
		const int res_face = GetShadowResolution_Point();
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
				g_tex_ShadowCache_DP[i].Shutdown();
		}
		g_nShadowCacheDP = nCacheDP;
		DeferredShadowCache_InvalidateAll();
	}



	materials->EndRenderTargetAllocation();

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
	GetDeferredExt()->CommitDepthMipAtlasInfo( Vector4D( (float)g_iDepthMipHalfW, (float)g_iDepthMipHalfH, (float)g_iDepthMipAtlasW, (float)g_iDepthMipAtlasH ) );
	GetDeferredExt()->CommitTexture_SkyIBL( g_tex_SkyIBLSrc, g_tex_SkyIBL );
	GetDeferredExt()->CommitTexture_SSR( g_tex_SSR, g_tex_SSRBlur );

	GetDeferredExt()->CommitShadowData_General( generalShadowData );

#if DEFCFG_ENABLE_RADIOSITY
	AssertMsg( MAX_SHADOW_ORTHO == 1, "You gotta fix the commit func now.." );
	GetDeferredExt()->CommitTexture_ShadowRadOutput_Ortho( g_tex_ShadowRad_Albedo_Ortho[0],
		g_tex_ShadowRad_Normal_Ortho[0] );
	GetDeferredExt()->CommitTexture_Radiosity( g_tex_RadiosityBuffer[0], g_tex_RadiosityBuffer[1],
		g_tex_RadiosityNormal[0], g_tex_RadiosityNormal[1] );
#endif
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

ITexture *GetDefRT_SSRBlur()
{
	return g_tex_SSRBlur.IsValid() ? (ITexture *)g_tex_SSRBlur : NULL;
}

ITexture *GetDefRT_PuddleRefl()
{
	return g_tex_PuddleRefl.IsValid() ? (ITexture *)g_tex_PuddleRefl : NULL;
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
