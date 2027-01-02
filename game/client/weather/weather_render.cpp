//========= HL2RPM ============================================================//
//
// Purpose: Weather rendering passes (see weather_render.h).
//
//=============================================================================//

#include "cbase.h"
#include "clientleafsystem.h"
#include "deferred/deferred_sky_art.h"
#include "filesystem.h"
#include "weather/weather_render.h"
#include "weather/weather_glass.h"
#include "vtf/vtf.h"
#include "pixelwriter.h"
#include "materialsystem/meridian_particle_grid.h"
#include "weather/c_weather_system.h"
#include "deferred/deferred_ssao.h"
#include "deferred/deferred_gi.h"
#include "deferred/deferred_postfx.h"
#include "deferred/deferred_pom.h"
#include "deferred/deferred_rt.h"
#include "deferred/deferred_map_lighting.h"
#include "deferred/deferred_worldmesh.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_gpuprof.h"
#include "deferred/skybox_presets.h"

#include "materialsystem/itexture.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imesh.h"
#include "view_shared.h"
#include "viewrender.h"
#include "renderparm.h"
#include "tier1/KeyValues.h"
#include "tier1/callqueue.h"
#include "vstdlib/random.h"
#include "hl2rpm_crashdebug.h"
#include "hl2rpm_forwardplus.h"

#include "tier0/memdbgon.h"

// ---------------------------------------------------------------------------
// Quality settings (driven by the graphics options page)
// ---------------------------------------------------------------------------
static ConVar r_weather_clouds( "r_weather_clouds", "2", FCVAR_ARCHIVE,
	"Volumetric clouds: 0 off, 1/2/3 use 640/960/1280 texel hemispheres by default", true, 0, true, 3 );
static ConVar r_weather_cloud_cache( "r_weather_cloud_cache", "1", FCVAR_ARCHIVE,
	"Amortize volumetric cloud lighting over a direction-locked sky (0 = screen-space raymarch)" );
extern ConVar r_weather_cloud_budget;
static ConVar r_weather_cloud_cache_frames( "r_weather_cloud_cache_frames", "0", 0,
	"Frames per sky update (0 = quality preset). More frames reduce GPU time.", true, 0, true, 96 );
static ConVar r_weather_clouds_res_div( "r_weather_clouds_res_div", "0", FCVAR_ARCHIVE,
	"Volumetric cloud resolution divisor (0 = auto, 2 = half, 3 = third, 4 = quarter)", true, 0, true, 4 );
static ConVar r_weather_sunshafts( "r_weather_sunshafts", "2", FCVAR_ARCHIVE,
	"Volumetric sun light shafts: 0 = off, 1 = low, 2 = medium, 3 = high", true, 0, true, 3 );
static ConVar r_weather_rain( "r_weather_rain", "1", FCVAR_ARCHIVE,
	"Deferred rain: 0 off, 1 PCF at profile density (GPU fallback if missing), 2 original PCF, 3 GPU streaks",
	true, 0, true, 3 );
static ConVar r_weather_rain_density( "r_weather_rain_density", "1.0", FCVAR_ARCHIVE, "Rain drop count multiplier", true, 0.1f, true, 2.0f );
// Reserve a third of the mesh for High. At full rain Medium must
// still emit fewer drops than High. Draw count and VS cutoff must agree.
static float RainMeshFraction( float intensity )
{
	return clamp( intensity * r_weather_rain_density.GetFloat() * ( 2.0f / 3.0f ), 0.0f, 1.0f );
}

ConVar r_weather_puddles( "r_weather_puddles", "1", FCVAR_ARCHIVE, "Allow standing water to collect on level ground" );
static ConVar r_weather_wetness( "r_weather_wetness", "1", FCVAR_ARCHIVE, "Wet surfaces and puddles after rain" );
static ConVar r_weather_fog( "r_weather_fog", "1", FCVAR_ARCHIVE, "Weather height fog and atmospheric aerial perspective" );
static ConVar r_weather_fog_aerial( "r_weather_fog_aerial", "1.0", FCVAR_ARCHIVE,
	"Atmospheric aerial perspective strength (0 = off, 1 = realistic default)", true, 0.0f, true, 3.0f );
static ConVar r_weather_fog_aerial_start( "r_weather_fog_aerial_start", "650", 0,
	"Distance (units) where atmospheric aerial perspective begins to ramp in", true, 0.0f, true, 3000.0f );
static ConVar r_weather_fog_aerial_falloff( "r_weather_fog_aerial_falloff", "0.14", 0,
	"Height falloff (per 1000 units) of atmospheric aerial perspective", true, 0.0f, true, 2.0f );
static ConVar r_weather_fog_aerial_indoor( "r_weather_fog_aerial_indoor", "0.0", 0,
	"Fraction of atmospheric aerial perspective kept deep indoors (0..1)", true, 0.0f, true, 1.0f );
static ConVar r_weather_cloud_temporal( "r_weather_cloud_temporal", "1", FCVAR_ARCHIVE, "Crossfade completed cloud sweeps, or reproject screen-space clouds in fallback mode" );
static ConVar r_weather_cloud_volume( "r_weather_cloud_volume", "1", FCVAR_NONE,
	"Use the native 3D shape texture for cached clouds when available" );
static ConVar r_weather_clouds_checker( "r_weather_clouds_checker", "0", FCVAR_ARCHIVE,
	"2x2 temporal checkerboard reprojection for volumetric clouds: 0=off, 1=always on, 2=auto on opaque overcast (coverage >= 0.92)",
	true, 0.0f, true, 2.0f );
static ConVar r_weather_ssr_occ_cull( "r_weather_ssr_occ_cull", "1", FCVAR_ARCHIVE,
	"Skip ssr_blur and bind HAS_SSR=0 in ibl_resolve on dry frames when async occlusion query reports 0 glossy pixels in ssr_trace" );
static ConVar r_weather_cloud_brightness( "r_weather_cloud_brightness", "1.0", FCVAR_ARCHIVE, "Cloud lighting multiplier" );
static ConVar r_deferred_rainmap_movers( "r_deferred_rainmap_movers", "1", 0,
	"Refresh cover for opaque brush changes (2 = log, 0 = periodic refresh only)", true, 0, true, 2 );
static ConVar r_weather_rainmap_size( "r_weather_rainmap_size", "8192", 0, "World size (units) covered by the rain occlusion map" );
static ConVar r_weather_godrays( "r_weather_godrays", "1", FCVAR_ARCHIVE, "Crepuscular rays through the gaps in the clouds (screen space)" );
static ConVar r_weather_godrays_strength( "r_weather_godrays_strength", "1.0", FCVAR_ARCHIVE, "Strength of the crepuscular rays" );
static ConVar r_weather_debug_view( "r_weather_debug_view", "0", FCVAR_CHEAT, "Weather debug view: 1 = rain exposure (red = open sky, blue = covered)" );
static ConVar r_weather_ssr( "r_weather_ssr", "1", FCVAR_ARCHIVE,
	"Reflections of the surroundings in puddles and on wet surfaces (screen space): 0 = off, 1 = on, 2 = longer rays", true, 0, true, 2 );
static ConVar r_weather_ssr_puddles( "r_weather_ssr_puddles", "1.0", 0, "Screen space reflections: strength in puddles", true, 0.0f, true, 1.0f );
static ConVar r_weather_ssr_wet( "r_weather_ssr_wet", "0", 0, "Screen space reflections: strength on wet surfaces outside puddles (0 = only puddles: the film on rough ground reflects a blurred sky, little to see for ~1 ms)", true, 0.0f, true, 1.0f );
static ConVar r_weather_ssr_debug( "r_weather_ssr_debug", "0", 0, "Dev: print the state of the screen space reflections of the wet ground (4 times a second)" );

int WeatherRender_GetCloudQuality()
{
	return r_weather_clouds.GetInt();
}

int WeatherRender_GetSunShaftQuality()
{
	return r_weather_sunshafts.GetInt();
}

static bool UseRainMesh()
{
	// The shipped profiles (including old config.cfg files) request 1.
	// Keep one owner. GPU streaks are an explicit compatibility option or
	// a fallback if the rain definitions could not be mounted.
	const int mode = r_weather_rain.GetInt();
	return mode == 3 || ( mode == 1 && !WeatherPrecip_HasRain() );
}

bool WeatherRender_UseParticleRain()
{
	return r_weather_rain.GetInt() != 0 && !UseRainMesh();
}

float WeatherRender_ParticleRainScale()
{
	// CP3 is a survival probability. Leave room for High at peak
	// rainfall. Mode 2 retains the original unscaled particle setting.
	return r_weather_rain.GetInt() == 2 ? 1.0f : r_weather_rain_density.GetFloat() * 0.8f;
}

bool WeatherRender_WantsRain()
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	return UseRainMesh() && pSys->IsActive() && pSys->GetParams().flRain > 0.005f;
}

bool WeatherRender_NeedsDropScene()
{
	static ConVarRef refraction( "r_weather_particle_refraction", true );
	return WeatherPrecip_HasLiveTrails() && refraction.IsValid() && refraction.GetBool();
}

bool WeatherRender_WantsRainMap()
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	if ( !pSys->IsActive() )
		return false;
	// also the sky visibility of the ambient light (deferred_ssao.cpp) reads it
	return WeatherRender_WantsRain() || WeatherPrecip_HasLiveTrails() ||
		( r_weather_wetness.GetBool() && pSys->GetWetness() > 0.005f ) || DeferredSSAO_WantsSkyVisibility();
}

// ---------------------------------------------------------------------------
// Render targets
// ---------------------------------------------------------------------------
#define RAINMAP_RES 2048

static CTextureReference g_tex_Clouds[2];		// resolved clouds, ping-pong history
static CTextureReference g_tex_CloudRaw;		// this frame's raymarch
// Two completed hemispheres and a distinct build target. Never sample
// partially updated strips, including on the first frame after a teleport.
static const int CLOUD_DOME_SIZE = 1280;
static CTextureReference s_CloudDome[3];
struct CloudCacheState_t
{
	weatherData_t frame, snapshot[3];
	Vector4D lastShape;
	Vector lastObserver, lastLight;
	int resolution[3];
	bool useVolume[3];
	int previous, current, building, slice, frames, quality, lastFrame;
	int bandsPerStep;
	float partialSlice;
	float lastTime;
	bool valid;
};
static CloudCacheState_t s_CloudCache;

static CTextureReference g_tex_RainDepth;
static CTextureReference g_tex_RainDummy;
static CTextureReference s_ParticleAir;
static int s_nDenseSmokeFrame = -8;
static bool g_bCloudHistoryValid = false;
static bool g_bHavePrevViewProj = false;

static int s_nShaftFrame = -1;

void InitWeatherRTs()
{
	s_nShaftFrame = -1;
	const unsigned int cloudFlags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;

	// Allocate at divisor 2 (1/2 res) so r_weather_clouds 3 and r_weather_clouds_res_div 2/3/4
	// switch cleanly at runtime via vecCloudUVRect sub-viewport with zero reallocation stutter.
	for ( int i = 0; i < 2; i++ )
	{
		g_tex_Clouds[i].Shutdown();
		g_tex_Clouds[i].Init( CreateFrameSizedRT( VarArgs( "_rt_hl2rpm_clouds%d", i ), 2,
			IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, cloudFlags ) );
	}

	g_tex_CloudRaw.Shutdown();
	g_tex_CloudRaw.Init( CreateFrameSizedRT( "_rt_hl2rpm_clouds_raw", 2,
		IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, cloudFlags | TEXTUREFLAGS_POINTSAMPLE ) );

	s_CloudCache.valid = false;
	for ( int i = 0; i < 3; ++i )
	{
		s_CloudDome[i].Shutdown();
		s_CloudDome[i].Init( materials->CreateNamedRenderTargetTextureEx2(
			VarArgs( "_rt_hl2rpm_dome%d", i ), CLOUD_DOME_SIZE, CLOUD_DOME_SIZE,
			RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, cloudFlags, 0 ) );
	}

	// Drop temporal cloud history whenever cloud render targets are (re)allocated on mode change
	g_bCloudHistoryValid = false;
	g_bHavePrevViewProj = false;

	s_nDenseSmokeFrame = -8;
	s_ParticleAir.Shutdown();
	s_ParticleAir.Init( materials->CreateNamedRenderTargetTextureEx2(
		MERIDIAN_AIR_TEXTURE, MERIDIAN_AIR_WIDTH, MERIDIAN_AIR_HEIGHT,
		RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, cloudFlags, 0 ) );

	g_tex_RainDepth.Init( materials->CreateNamedRenderTargetTextureEx2(
		"_rt_hl2rpm_rainmap",
		RAINMAP_RES, RAINMAP_RES,
		RT_SIZE_NO_CHANGE,
		GetDeferredManager()->GetShadowDepthFormat(),
		MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET, 0 ) );

	// the color target keeps the raw depth (R32F, written by the shadow pass like the sun
	// atlas' one): the sky visibility of the ambient light is filtered from it
	// (deferred_ssao.cpp, DEFERRED_SKYVIS)
	g_tex_RainDummy.Init( materials->CreateNamedRenderTargetTextureEx2(
		"_rt_hl2rpm_rainmap_raw",
		RAINMAP_RES, RAINMAP_RES,
		RT_SIZE_NO_CHANGE,
		IMAGE_FORMAT_R32F,
		MATERIAL_RT_DEPTH_NONE,
		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET | TEXTUREFLAGS_POINTSAMPLE, 0 ) );
}

ITexture *GetWeatherRT_Clouds( int index )
{
	return g_tex_Clouds[ index & 1 ];
}

ITexture *GetWeatherRT_RainMapDepth()
{
	return g_tex_RainDepth;
}

ITexture *GetWeatherRT_RainMapDummy()
{
	return g_tex_RainDummy;
}

int GetWeatherRainMapResolution()
{
	return RAINMAP_RES;
}

// ---------------------------------------------------------------------------
// Materials
// ---------------------------------------------------------------------------
static IMaterial *g_pMatClouds = NULL;
static IMaterial *s_pCloudBake = NULL;
static IMaterial *s_pCloudVolumeBake = NULL;
static int s_iCloudVolumeDepth = 0;
static IMaterial *s_pCloudProject = NULL;
static IMaterial *g_pMatCloudsChecker = NULL;
static IMaterial *g_pMatCloudResolve = NULL;
static IMaterial *g_pMatCloudResolveChecker = NULL;
static IMaterial *g_pMatMapFog = NULL;
static ConVar r_deferred_map_fog( "r_deferred_map_fog", "1", 0,
	"Use map range fog: 0 weather only, 1 sky profile and local effects, 2 force authored fog", true, 0, true, 2 );
static ConVar r_deferred_map_fog_match( "r_deferred_map_fog_match", "0.92", 0,
	"Blend towards the BSP fog controllers near the authored weather and time", true, 0, true, 1 );
static ConVar r_deferred_panorama_twilight( "r_deferred_panorama_twilight", "0.52", 0,
	"Scattering from the lit atmosphere on distant panorama layers near sunset and sunrise", true, 0, true, 2 );
static ConVar r_deferred_panorama_mist( "r_deferred_panorama_mist", "0.85", 0,
	"Fade the translucent horizon into the same authored fog as the foreground", true, 0, true, 1 );
static ConVar r_deferred_panorama_ground( "r_deferred_panorama_ground", "0.82", 0, "Landscape distance fog", true, 0, true, 1 );
static ConVar r_deferred_panorama_sky( "r_deferred_panorama_sky", "0.75", 0, "Opaque skyline fog", true, 0, true, 1 );
static ConVar r_deferred_map_fog_gain( "r_deferred_map_fog_gain", "1", 0,
	"Linear intensity of authored fog in the deferred scene", true, 0, true, 8 );
static IMaterial *g_pMatPost = NULL;
static IMaterial *s_pParticleAir = NULL;
static IMaterial *g_pMatRain = NULL;
static IMaterial *s_pRainResolved = NULL;
static IMaterial *g_pMatSunShafts = NULL;
static IMaterial *s_ShaftColumns = NULL;
static IMaterial *s_ShaftPass[3] = {};
extern ConVar r_deferred_volumetrics_blur;
static ConVar r_weather_sunshafts_depth( "r_weather_sunshafts_depth", "1", FCVAR_NONE,
	"Integrate light in eight depth layers and resolve against the full scene before TAA." );
static IMaterial *g_pMatGodRays = NULL;
static IMaterial *g_pMatWetGBuf[4] = {};
static ConVar r_deferred_surface_debug( "r_deferred_surface_debug", "0", FCVAR_CHEAT,
	"Opaque buffer: 1 albedo, 2 world normal, 3 metal/roughness/AO, 4 exposure, "
	"5 pooled water/planar coverage, 6 contact shadows/sky, 7 reflectance/transmission/emission, "
	"8 separate baked hue, 9 baked irradiance, 10 glass/foliage/skin", true, 0, true, 10 );

// Phase 3: Depth Pyramid, Dynamic Prefiltered Sky IBL, Unified 2-Tier IBL+SSR (always available, even without weather!)
static IMaterial *g_pMatDepthMip[4] = { NULL, NULL, NULL, NULL };
static IMaterial *g_pMatSkyIBL[5] = { NULL, NULL, NULL, NULL, NULL };
static IMaterial *g_pMatEnvProbeIBL[5] = { NULL, NULL, NULL, NULL, NULL };
static IMaterial *g_pMatIBLSSR[3] = { NULL, NULL, NULL };
static IMaterial *g_pMatIBLSSR0Half = NULL;
static IMaterial *g_pMatIBLSSR2[2][2] = { { NULL, NULL }, { NULL, NULL } };	// [useSceneHalf][fuseFog]
static IMaterial *g_pMatIBLSSR2NoSSR[2] = { NULL, NULL };					// [fuseFog] ($forcessr 0)

// Zero-stall, >=2-frame-delayed async occlusion query ring for dry-scene SSR matte early-skip
static const int kNumSSROccQueries = 4;
static OcclusionQueryObjectHandle_t g_hSSROccQuery[kNumSSROccQueries] = {
	INVALID_OCCLUSION_QUERY_OBJECT_HANDLE, INVALID_OCCLUSION_QUERY_OBJECT_HANDLE,
	INVALID_OCCLUSION_QUERY_OBJECT_HANDLE, INVALID_OCCLUSION_QUERY_OBJECT_HANDLE };
static int g_iSSROccFrame[kNumSSROccQueries] = { -100, -100, -100, -100 };
static bool g_bSSROccInFlight[kNumSSROccQueries] = { false, false, false, false };
static int g_iSSRLastPixels = -1; // -1 = unknown (conservatively run full SSR)
static bool g_bPhase3MatsInit = false;
static bool g_bForceSkyIBLRebuild = true;

static void EnsurePhase3Materials()
{
	if ( g_bPhase3MatsInit )
		return;
	g_bPhase3MatsInit = true;

	// Depth Pyramid: 0 = Full->Mip1, 1 = Mip1->QuarterScratch, 2 = QuarterScratch->Mip2 (copy), 3 = QuarterScratch->Mip3
	static const int s_dmMode[4] = { 0, 0, 1, 0 };
	static const int s_dmSrc[4]  = { 0, 1, 2, 2 };
	for ( int i = 0; i < 4; i++ )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_DEPTH_MIP" );
		pKV->SetInt( "$mode", s_dmMode[i] );
		pKV->SetInt( "$src", s_dmSrc[i] );
		g_pMatDepthMip[i] = materials->CreateMaterial( VarArgs( "__hl2rpm_depth_mip_%d", i ), pKV );
		if ( g_pMatDepthMip[i] )
		{
			g_pMatDepthMip[i]->IncrementReferenceCount();
			g_pMatDepthMip[i]->Refresh();
		}
	}

	// Dynamic Prefiltered Sky IBL (Levels 0..3 GGX Specular + Level 4 Diffuse Irradiance)
	for ( int i = 0; i < 5; i++ )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_SKY_IBL" );
		pKV->SetInt( "$level", i );
		pKV->SetInt( "$probe", 0 );
		g_pMatSkyIBL[i] = materials->CreateMaterial( VarArgs( "__hl2rpm_sky_ibl_%d", i ), pKV );
		if ( g_pMatSkyIBL[i] )
		{
			g_pMatSkyIBL[i]->IncrementReferenceCount();
			g_pMatSkyIBL[i]->Refresh();
		}

		KeyValues *pKVProbe = new KeyValues( "HL2RPM_SKY_IBL" );
		pKVProbe->SetInt( "$level", i );
		pKVProbe->SetInt( "$probe", 1 );
		g_pMatEnvProbeIBL[i] = materials->CreateMaterial( VarArgs( "__hl2rpm_env_probe_ibl_%d", i ), pKVProbe );
		if ( g_pMatEnvProbeIBL[i] )
		{
			g_pMatEnvProbeIBL[i]->IncrementReferenceCount();
			g_pMatEnvProbeIBL[i]->Refresh();
		}
	}

	// Unified 2-Tier IBL + SSR (Pass 0 = Half-Res Glossy SSR, Pass 1 = Bilateral Blur, Pass 2 = Full-Res Resolve)
	// Immutable variants for $scenetex and $fusefog avoid per-frame IMaterialVar mutation under mat_queue_mode 2.
	for ( int i = 0; i < 3; i++ )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_MIRROR" );
		pKV->SetInt( "$pass", i );
		g_pMatIBLSSR[i] = materials->CreateMaterial( VarArgs( "__hl2rpm_ibl_ssr_%d", i ), pKV );
		if ( g_pMatIBLSSR[i] )
		{
			g_pMatIBLSSR[i]->IncrementReferenceCount();
			g_pMatIBLSSR[i]->Refresh();
		}
	}
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_MIRROR" );
		pKV->SetInt( "$pass", 0 );
		pKV->SetString( "$scenetex", "_rt_hl2rpm_scene_half" );
		g_pMatIBLSSR0Half = materials->CreateMaterial( "__hl2rpm_ibl_ssr_0_half", pKV );
		if ( g_pMatIBLSSR0Half )
		{
			g_pMatIBLSSR0Half->IncrementReferenceCount();
			g_pMatIBLSSR0Half->Refresh();
		}
	}
	ITexture *pSkyViewLUT = GetDefRT_SkyAtmoSkyViewLUT();
	const char *pszSkyView = ( pSkyViewLUT && !pSkyViewLUT->IsError() ) ? pSkyViewLUT->GetName() : NULL;
	for ( int h = 0; h < 2; h++ )
	{
		for ( int f = 0; f < 2; f++ )
		{
			if ( h == 0 && f == 0 )
			{
				g_pMatIBLSSR2[0][0] = g_pMatIBLSSR[2];
				if ( g_pMatIBLSSR2[0][0] )
					g_pMatIBLSSR2[0][0]->IncrementReferenceCount();
				continue;
			}
			KeyValues *pKV = new KeyValues( "HL2RPM_MIRROR" );
			pKV->SetInt( "$pass", 2 );
			pKV->SetInt( "$fusefog", f );
			if ( h )
				pKV->SetString( "$scenetex", "_rt_hl2rpm_scene_half" );
			if ( f && pszSkyView && pszSkyView[0] )
				pKV->SetString( "$skyviewlut", pszSkyView );
			g_pMatIBLSSR2[h][f] = materials->CreateMaterial( VarArgs( "__hl2rpm_ibl_ssr_2_h%d_f%d", h, f ), pKV );
			if ( g_pMatIBLSSR2[h][f] )
			{
				g_pMatIBLSSR2[h][f]->IncrementReferenceCount();
				g_pMatIBLSSR2[h][f]->Refresh();
			}
		}
	}
	for ( int f = 0; f < 2; f++ )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_MIRROR" );
		pKV->SetInt( "$pass", 2 );
		pKV->SetInt( "$fusefog", f );
		pKV->SetInt( "$forcessr", 0 );
		if ( f && pszSkyView && pszSkyView[0] )
			pKV->SetString( "$skyviewlut", pszSkyView );
		g_pMatIBLSSR2NoSSR[f] = materials->CreateMaterial( VarArgs( "__hl2rpm_ibl_ssr_2_nossr_f%d", f ), pKV );
		if ( g_pMatIBLSSR2NoSSR[f] )
		{
			g_pMatIBLSSR2NoSSR[f]->IncrementReferenceCount();
			g_pMatIBLSSR2NoSSR[f]->Refresh();
		}
	}
}

static IMaterial *CreateWeatherMaterial( const char *pszName, const char *pszShader,
	const char *option = NULL, int value = 0 )
{
	KeyValues *pKV = new KeyValues( pszShader );
	if ( option )
		pKV->SetInt( option, value );
	IMaterial *pMat = materials->CreateMaterial( pszName, pKV );
	if ( pMat )
	{
		pMat->IncrementReferenceCount();
		pMat->Refresh();
	}
	return pMat;
}

static void EnsureWeatherMaterials()
{
	if ( g_pMatClouds )
		return;

	g_pMatClouds = CreateWeatherMaterial( "__hl2rpm_weather_clouds", "WEATHER_CLOUDS" );
	g_pMatCloudResolve = CreateWeatherMaterial( "__hl2rpm_weather_cloudresolve", "WEATHER_CLOUDRESOLVE" );
	{
		KeyValues *pKVC = new KeyValues( "WEATHER_CLOUDS" );
		pKVC->SetInt( "$checker", 1 );
		g_pMatCloudsChecker = materials->CreateMaterial( "__hl2rpm_weather_clouds_chk", pKVC );
		if ( g_pMatCloudsChecker ) { g_pMatCloudsChecker->IncrementReferenceCount(); g_pMatCloudsChecker->Refresh(); }

		KeyValues *pKVR = new KeyValues( "WEATHER_CLOUDRESOLVE" );
		pKVR->SetInt( "$checker", 1 );
		g_pMatCloudResolveChecker = materials->CreateMaterial( "__hl2rpm_weather_cloudresolve_chk", pKVR );
		if ( g_pMatCloudResolveChecker ) { g_pMatCloudResolveChecker->IncrementReferenceCount(); g_pMatCloudResolveChecker->Refresh(); }
	}
	{
		KeyValues *bake = new KeyValues( "WEATHER_CLOUDS" );
		bake->SetInt( "$checker", 2 );
		s_pCloudBake = materials->CreateMaterial( "__hl2rpm_weather_dome_bake", bake );
		if ( s_pCloudBake ) { s_pCloudBake->IncrementReferenceCount(); s_pCloudBake->Refresh(); }
		// Missing optional data, unsupported hardware and old installs use
		// the 2-D atlas generated on demand by weather_noise.cpp.
		const char *volumeName = "hl2rpm/weather/meridian_noise";
		if ( filesystem->FileExists( "materials/hl2rpm/weather/meridian_noise.vtf", "GAME" ) )
		{
			ITexture *tex = materials->FindTexture( volumeName, TEXTURE_GROUP_OTHER, false );
			if ( tex && !tex->IsError() && tex->IsVolumeTexture() && tex->GetActualDepth() >= 32 )
			{
				s_iCloudVolumeDepth = tex->GetActualDepth();
				KeyValues *vol = new KeyValues( "WEATHER_CLOUDS" );
				vol->SetInt( "$checker", 3 );
				vol->SetString( "$volumenoise", volumeName );
				s_pCloudVolumeBake = materials->CreateMaterial( "__hl2rpm_weather_dome_volume", vol );
				if ( s_pCloudVolumeBake ) { s_pCloudVolumeBake->IncrementReferenceCount(); s_pCloudVolumeBake->Refresh(); }
			}
		}
		KeyValues *resolve = new KeyValues( "WEATHER_CLOUDRESOLVE" );
		resolve->SetInt( "$checker", 2 );
		s_pCloudProject = materials->CreateMaterial( "__hl2rpm_weather_dome_project", resolve );
		if ( s_pCloudProject ) { s_pCloudProject->IncrementReferenceCount(); s_pCloudProject->Refresh(); }
	}
	g_pMatPost = CreateWeatherMaterial( "__hl2rpm_weather_post", "WEATHER_POST" );
	s_pParticleAir = CreateWeatherMaterial( "__meridian_particle_air", "MERIDIAN_PARTICLE_AIR" );
	g_pMatRain = CreateWeatherMaterial( "__hl2rpm_weather_rain", "WEATHER_RAIN" );
	s_pRainResolved = CreateWeatherMaterial( "__meridian_rain_resolved", "WEATHER_RAIN", "$resolved", 1 );
	g_pMatSunShafts = CreateWeatherMaterial( "__hl2rpm_volume_sun", "VOLUME_SUN" );
	s_ShaftColumns = CreateWeatherMaterial( "__meridian_volume_sun", "VOLUME_SUN", "$layered", 1 );
	for ( int i = 0; i < ARRAYSIZE( s_ShaftPass ); ++i )
		s_ShaftPass[i] = CreateWeatherMaterial( VarArgs( "__meridian_shafts_%d", i ), "MERIDIAN_SHAFT", "$shaftpass", i );
	g_pMatGodRays = CreateWeatherMaterial( "__hl2rpm_godrays", "WEATHER_GODRAYS" );

	for ( int i = 0; i < ARRAYSIZE( g_pMatWetGBuf ); ++i )
	{
		KeyValues *pKV = new KeyValues( "WEATHER_WET_GBUF" );
		pKV->SetInt( "$pass", i );
		pKV->SetString( "$scratchtex", "_rt_hl2rpm_scene" );
		g_pMatWetGBuf[i] = materials->CreateMaterial( VarArgs( "__hl2rpm_weather_wet_gbuf_%d", i ), pKV );
		if ( g_pMatWetGBuf[i] )
		{
			g_pMatWetGBuf[i]->IncrementReferenceCount();
			g_pMatWetGBuf[i]->Refresh();
		}
	}
}

// ---------------------------------------------------------------------------
// Frame state
// ---------------------------------------------------------------------------
static int g_iCloudCurrent = 0;
static int g_iLastCloudDivisor = 0;
static int g_iLastCloudFrame = -100;
static VMatrix g_matPrevViewProj;
static int g_iCloudDivisor = 2;
static bool s_bCloudUseCheckerThisFrame = false;
static float s_flPrevCloudCov = -1.0f;
static float s_flPrevCloudDark = -1.0f;
static Vector s_vecPrevCloudSun( 0, 0, 1 );
static Vector s_vecPrevCloudOrigin( 0, 0, 0 );
static bool s_bLoggedWetScratch = false;

static VMatrix g_matRainMap;
static Vector g_vecRainMapCenter( 0, 0, 0 );
static float g_flRainMapSize = 8192.0f;
static float g_flRainMapZFar = 16384.0f;
static float g_flRainMapTime = -100.0f;
static bool g_bRainMapValid = false;
static unsigned int g_nRainBrushRevision;

// where the light of sky and clouds (the sun, or the moon) is in the main view this frame
static bool s_bSunScreenValid = false;
static Vector2D s_vecSunScreen( 0.5f, 0.5f );
static Vector s_vecSunScreenDir( 0, 0, 1 );
static Vector2D s_vecSunScreenScale( 1.0f, 1.0f );

Vector2D WeatherRender_GetSunScreenScale()
{
	return s_vecSunScreenScale;
}

bool WeatherRender_GetSunScreenPos( Vector2D &vecScreen, Vector &vecDir )
{
	vecScreen = s_vecSunScreen;
	vecDir = s_vecSunScreenDir;
	return s_bSunScreenValid;
}

void WeatherRender_LevelInit();

static inline float Luminance( const Vector &v )
{
	return v.x * 0.2126f + v.y * 0.7152f + v.z * 0.0722f;
}

static inline float WeatherSmoothStep01( float x )
{
	x = clamp( x, 0.0f, 1.0f );
	return x * x * ( 3.0f - 2.0f * x );
}

float WeatherRender_GetSkyLightIlluminance()
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	CDeferredLightGlobal *pGlobal = GetGlobalLight();
	const float flBaseLum = pGlobal ? Max( Luminance( pGlobal->GetColor_Diffuse() ), 0.001f ) : 1.0f;
	if ( pSys->GetNightFactor() < 0.5f )
		return flBaseLum;
	return flBaseLum * pSys->GetMoonLightScale();
}

// Rotation-only view projection: clouds are "at infinity", so only the camera
// orientation matters when reprojecting last frame's clouds.
static void BuildRotationViewProj( const CViewSetup &view, VMatrix &out )
{
	// the engine's exact matrices for this view (a hand-built one was mirrored, which
	// made the reprojected history drift the wrong way while turning)
	VMatrix matWorldToView, matViewToProj, matWorldToProj, matWorldToPixels;
	render->GetMatricesForView( view, &matWorldToView, &matViewToProj, &matWorldToProj, &matWorldToPixels );
	matWorldToView.SetTranslation( vec3_origin );
	MatrixMultiply( matViewToProj, matWorldToView, out );
}

static Vector4D s_vecSkyLightDir( 0, 0, 1, 0 );
static Vector s_vecWeatherFogColor( 0.5f, 0.5f, 0.5f );
static bool s_bWeatherFogColorValid = false;
static float s_flMapFogWeight = 0.0f;
static DeferredMapFog_t s_MapFog = {};


bool WeatherRender_GetSkyboxFogColor( float *pColor )
{
	if ( WeatherRender_UsesMapFog() )
		return false;
	if ( !GetWeatherSystem()->IsActive() || !s_bWeatherFogColorValid )
		return false;
	// the fog color is linear scene light, the engine fog wants gamma space
	for ( int i = 0; i < 3; i++ )
		pColor[i] = powf( clamp( s_vecWeatherFogColor[i], 0.0f, 1.0f ), 1.0f / 2.2f );
	return true;
}
static Vector4D s_vecSkyLightDiff( 0, 0, 0, 0 );
static bool s_bGodRaysVisible = false;	// this frame's sun / moon is on (or near) the screen
static lightData_Global_t s_committedGlobalLight;
static bool s_bCommittedGlobalLightValid = false;
static bool s_bMainViewShaftsVisible = true;

// The height fog of the weather pass (weather_post_ps30) is exponential: along a level ray at
// the eye its optical depth is sigma * distance. The pixel fog of the stock shaders (and of the
// deferred composite) is a squared linear ramp between a start and an end distance; this one
// follows 1 - exp( -sigma * d ) within ~0.2 up to the distance where the fog is nearly opaque.
static Vector4D s_vecWeatherFogParams( 0, 0, 0, 0 );	// density /1000u, falloff /1000u, base z, -
static float s_flWeatherFogEyeZ = 0.0f;
static float s_flWeatherFogMaxDensity = 0.985f;
static float s_flWeatherAerialDensity = 0.0f;			// aerial perspective extinction /1000u

float WeatherRender_GetSkyboxFogMaxDensity()
{
	if ( !GetWeatherSystem()->IsActive() || !s_bWeatherFogColorValid )
		return 1.0f;
	// Match weather_post_ps30.fxc opaque 3D skybox fog ceiling (~0.58 clear .. 0.90 heavy fog)
	const float flFogT = clamp( s_vecWeatherFogParams.x * 1.35f, 0.0f, 1.0f );
	return Lerp( flFogT, 0.58f, 0.90f ) * s_flWeatherFogMaxDensity;
}

void WeatherRender_LightingCut()
{
	s_CloudCache.valid = false;
	s_bSunScreenValid = false;
	g_bCloudHistoryValid = false;
	g_bHavePrevViewProj = false;
	s_bCloudUseCheckerThisFrame = false;
	s_flPrevCloudCov = -1.0f;
	s_flPrevCloudDark = -1.0f;
	s_nShaftFrame = -1;
	g_bForceSkyIBLRebuild = true;
	s_bWeatherFogColorValid = false;
	s_bCommittedGlobalLightValid = false;
}

void WeatherRender_LevelInit()
{
	WeatherRender_LightingCut();
	s_bLoggedWetScratch = false;
	g_iSSRLastPixels = -1;
	for ( int q = 0; q < kNumSSROccQueries; q++ )
		g_bSSROccInFlight[q] = false;
	g_bRainMapValid = false;
	g_flRainMapTime = -100.0f;
	s_vecWeatherFogParams.Init();
	s_flWeatherAerialDensity = 0.0f;
	s_bMainViewShaftsVisible = true;
}

Vector WeatherRender_GetSkyLightDiffuse()
{
	return s_vecSkyLightDiff.AsVector3D();
}
static float s_flWeatherAerialStart = 150.0f;

bool WeatherRender_GetForwardFog( float &flStart, float &flEnd, float &flMaxDensity )
{
	if ( WeatherRender_UsesMapFog() )
		return false;
	if ( !GetWeatherSystem()->IsActive() || !s_bWeatherFogColorValid )
		return false;

	// Phase 6: Suppress outdoor forward fog on glass/water/particles when camera is deep indoors
	const float flCamSky = DeferredGI_GetCameraSky();
	if ( flCamSky < 0.08f && s_vecWeatherFogParams.x < 0.35f )
		return false;

	float flSigmaHeight = 0.0f;
	if ( s_vecWeatherFogParams.x > 0.0f )
	{
		const float flFalloff = Max( s_vecWeatherFogParams.y * 0.001f, 1e-6f );
		flSigmaHeight = s_vecWeatherFogParams.x * 0.001f * expf( -flFalloff * ( s_flWeatherFogEyeZ - s_vecWeatherFogParams.z ) );
		flSigmaHeight *= clamp( flCamSky * 2.0f, 0.0f, 1.0f );
	}

	const float flSigmaAerial = s_flWeatherAerialDensity * 0.001f * clamp( flCamSky * 2.0f, 0.0f, 1.0f );
	const float flSigmaTotal = flSigmaHeight + flSigmaAerial;
	if ( flSigmaTotal < 1e-7f )
		return false;

	const float flAerialFrac = flSigmaAerial / flSigmaTotal;
	const float flStartOffset = s_flWeatherAerialStart * flAerialFrac;
	const float flSpan = Lerp( flAerialFrac, 1.40f, 1.45f );
	// Never emit a negative fog start distance: EnableWorldFogWithWeather() takes MIN(weatherStart, mapStart)
	// and MIN(weatherEnd, mapEnd) independently, so flStart = -4350u combined with e.g. fogend = 5000u
	// applies ~48% solid fog right at the camera lens on cables, glass, and particles.
	flStart = Max( flStartOffset, 0.0f );
	flEnd = flStart + flSpan / flSigmaTotal;
	flMaxDensity = s_flWeatherFogMaxDensity;
	if ( s_flMapFogWeight > 0.0f && s_MapFog.spans[1] > 0.0f )
	{
		// Source applies one range function to glass, water and particles.
		// Match optical depth, rather than linearly blending end distances.
		const float inv = 1.0f / Max( 1.0f, flEnd - flStart );
		const float slope = Lerp( s_flMapFogWeight, inv, s_MapFog.spans[1] );
		flStart = Lerp( s_flMapFogWeight, flStart * inv, s_MapFog.spans[0] ) / slope;
		flEnd = flStart + 1.0f / slope;
		flMaxDensity = Lerp( s_flMapFogWeight, flMaxDensity, s_MapFog.color[3] );
	}
	return true;
}

static bool s_bSkyLightEnabled = false;
static bool s_bSkyLightShadow = false;

void WeatherRender_SetSkyLight( const lightData_Global_t &light )
{
	s_vecSkyLightDir = light.vecLight;
	s_vecSkyLightDiff = light.diff;
	s_bSkyLightEnabled = light.bEnabled;
	s_bSkyLightShadow = light.bShadow;
}

static void UpdateForwardMaterials( float flScale );

// A skylight transmits sun and ambient light but a closed one still
// shelters the floor. Never add these faces to the opaque rain/sky map.
// Inline BSP faces are kept local until the entity has received its pose.
namespace RainGlass
{
	struct Triangle
	{
		Vector pos[3];
		int next;
	};
	struct Pose
	{
		matrix3x4_t transform;
		int first;
	};
	static CUtlVector<Triangle> triangles;
	static CUtlVector<int> heads;
	static CUtlVector<Pose> poses, previous;
	static bool dirty = true, active;
	static int cellX, cellY;
	static float projection[4];
	static ConVar logGlass( "r_weather_glass_log", "0", FCVAR_CHEAT,
		"Report changes in the precipitation-only window height field." );

	enum { RES = 512 };
	class Field : public ITextureRegenerator
	{
	public:
		CUtlVector<float> heights;

		virtual void RegenerateTextureBits( ITexture *, IVTFTexture *vtf, Rect_t * )
		{
			// Two bytes encode half-unit steps across the whole BSP range.
			// A separate validity byte leaves even the minimum Z usable.
			if ( heights.Count() != RES * RES || vtf->Width() != RES || vtf->Height() != RES )
				return;
			CPixelWriter out;
			out.SetPixelMemory( vtf->Format(), vtf->ImageData( 0, 0, 0 ), vtf->RowSizeInBytes( 0 ) );
			for ( int y = 0; y < RES; ++y )
			{
				out.Seek( 0, y );
				const float *row = heights.Base() + y * RES;
				for ( int x = 0; x < RES; ++x )
				{
					if ( row[x] < -16384.0f )
						out.WritePixel( 0, 0, 0, 255 );
					else
					{
						const int h = Min( 65535, (int)( row[x] * 2 + 32768.5f ) );
						out.WritePixel( h >> 8, h & 255, 255, 255 );
					}
				}
			}
		}
		virtual void Release() {}
	};
	static Field field;
	static CTextureReference heightTexture;

	static bool Upload()
	{
		if ( !heightTexture.IsValid() )
		{
			ITexture *t = materials->CreateProceduralTexture( "__meridian_glass_shelter",
				TEXTURE_GROUP_OTHER, RES, RES, IMAGE_FORMAT_RGBA8888,
				TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_PROCEDURAL |
				TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_POINTSAMPLE );
			if ( !t )
				return false;
			const bool ok = !t->IsError();
			if ( ok )
			{
				t->SetTextureRegenerator( &field );
				heightTexture.Init( t );
			}
			t->DecrementReferenceCount();
			if ( !ok )
				return false;
		}
		heightTexture->Download();
		return heightTexture->GetActualWidth() == RES && heightTexture->GetActualHeight() == RES;
	}

	static void Bind( IMaterial *m )
	{
		if ( !m || m->IsErrorMaterial() )
			return;
		bool found = false;
		IMaterialVar *params = m->FindVar( "$glassprojection", &found, false );
		if ( !found )
			return;
		if ( active )
		{
			IMaterialVar *tex = m->FindVar( "$glassheight", &found, false );
			if ( found )
				tex->SetTextureValue( heightTexture );
		}
		params->SetVecValue( projection, 4 );
	}

	static bool PosesChanged()
	{
		poses.RemoveAll();
		if ( heads.Count() && heads[0] >= 0 )
		{
			Pose &base = poses[poses.AddToTail()];
			SetIdentityMatrix( base.transform );
			base.first = heads[0];
		}
		if ( heads.Count() > 1 )
		{
			const int end = cl_entitylist->GetHighestEntityIndex();
			for ( int i = 1; i <= end; ++i )
			{
				C_BaseEntity *ent = cl_entitylist->GetBaseEntity( i );
				if ( !ent || ent->IsDormant() || !ent->IsSolid() || !ent->GetModel() ||
					!ent->IsBrushModel() || ent->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) )
					continue;
				const char *name = modelinfo->GetModelName( ent->GetModel() );
				const int n = name && name[0] == '*' ? V_atoi( name + 1 ) : -1;
				if ( n <= 0 || n >= heads.Count() || heads[n] < 0 )
					continue;
				Pose &p = poses[poses.AddToTail()];
				p.first = heads[n];
				MatrixCopy( ent->RenderableToWorldTransform(), p.transform );
				if ( logGlass.GetBool() && dirty )
				{
					const matrix3x4_t &cached = p.transform;
					Msg( "[GlassOwner] *%d ent %d at %.1f %.1f %.1f cached axes %.2f %.2f %.2f head %d\n",
						n, i, p.transform[0][3], p.transform[1][3], p.transform[2][3],
						cached[0][0], cached[1][1], cached[2][2], p.first );
				}
			}
		}
		if ( previous.Count() != poses.Count() )
			return true;
		FOR_EACH_VEC( poses, i )
			if ( previous[i].first != poses[i].first ||
				memcmp( &previous[i].transform, &poses[i].transform, sizeof( matrix3x4_t ) ) )
				return true;
		return false;
	}

	static bool Raster( int x, int y )
	{
		// Pool and individual ripple detail ends at 1500 HU. Keep a
		// fixed world grid on large maps and tighten it around small
		// roofs, without drifting a fraction of a texel as the eye moves.
		static CUtlVector<Triangle> visible;
		visible.RemoveAll();
		Vector lo( FLT_MAX, FLT_MAX, FLT_MAX ), hi( -FLT_MAX, -FLT_MAX, -FLT_MAX );
		FOR_EACH_VEC( poses, i )
		{
			const Pose &p = poses[i];
			for ( int j = p.first; j >= 0; j = triangles[j].next )
			{
				Triangle surface;
				for ( int k = 0; k < 3; ++k )
					VectorTransform( triangles[j].pos[k], p.transform, surface.pos[k] );
				const Vector *v = surface.pos;
				const float area = ( v[1].x - v[0].x ) * ( v[2].y - v[0].y ) -
					( v[1].y - v[0].y ) * ( v[2].x - v[0].x );
				if ( fabsf( area ) < 0.001f )
					continue;
				Vector a = v[0], b = v[0];
				AddPointToBounds( v[1], a, b );
				AddPointToBounds( v[2], a, b );
				if ( a.x > x + 3840 || b.x < x - 3840 || a.y > y + 3840 || b.y < y - 3840 )
					continue;
				AddPointToBounds( a, lo, hi );
				AddPointToBounds( b, lo, hi );
				surface.next = -1;
				visible.AddToTail( surface );
			}
		}
		if ( !visible.Count() )
		{
			if ( logGlass.GetBool() )
				Msg( "[GlassShelter] No projected faces in cell %d %d\n", x, y );
			return false;
		}

		int step = 1;
		while ( step < 16 && Max( hi.x - lo.x, hi.y - lo.y ) + 4 * step > RES * step )
			step *= 2;
		const float inv = 1.0f / step;
		projection[0] = step == 16 ? x - 4096.0f : floorf( lo.x * inv - 1 ) * step;
		projection[1] = step == 16 ? y - 4096.0f : floorf( lo.y * inv - 1 ) * step;
		projection[2] = inv / RES;
		field.heights.SetCount( RES * RES );
		for ( int j = 0; j < RES * RES; ++j )
			field.heights[j] = -32768.0f;
		bool written = false;
		FOR_EACH_VEC( visible, i )
		{
			Vertex v[3];
			for ( int k = 0; k < 3; ++k )
			{
				const Vector &pos = visible[i].pos[k];
				v[k].x = ( pos.x - projection[0] ) * inv;
				v[k].y = ( pos.y - projection[1] ) * inv;
				v[k].z = pos.z;
			}
			written |= Rasterize( field.heights.Base(), RES, v[0], v[1], v[2] );
		}
		return written && Upload();
	}

	static void Update( const CViewSetup &view, C_WeatherSystem *weather )
	{
		if ( !WeatherRender_WantsRain() && !r_deferred_surface_debug.GetInt() && !r_weather_debug_view.GetInt() &&
			( !r_weather_wetness.GetBool() || weather->GetWetness() <= 0.005f ) )
			return;
		const int x = 256 * (int)floorf( view.origin.x / 256 + 0.5f );
		const int y = 256 * (int)floorf( view.origin.y / 256 + 0.5f );
		const bool moved = PosesChanged();
		if ( !dirty && !moved && ( !poses.Count() || ( x == cellX && y == cellY ) ) )
			return;
		active = poses.Count() && Raster( x, y );
		projection[3] = active ? 1.0f : 0.0f;
		Bind( g_pMatWetGBuf[0] );
		Bind( g_pMatWetGBuf[3] );
		Bind( g_pMatPost );
		Bind( g_pMatRain );
		Bind( s_pRainResolved );
		if ( logGlass.GetBool() )
			Msg( "[GlassShelter] %d faces %d owners, active %d, min %.1f %.1f extent %.0f\n",
				triangles.Count(), poses.Count(), (int)active, projection[0], projection[1],
				active ? 1.0f / projection[2] : 0.0f );
		cellX = x;
		cellY = y;
		dirty = false;
		poses.Swap( previous );
	}
}

void WeatherRender_ClearGlassShelters()
{
	RainGlass::triangles.Purge();
	RainGlass::heads.Purge();
	RainGlass::poses.Purge();
	RainGlass::previous.Purge();
	RainGlass::dirty = true;
}

void WeatherRender_AddGlassShelter( int model, const Vector &a, const Vector &b, const Vector &c )
{
	using namespace RainGlass;
	while ( heads.Count() <= model )
		heads.AddToTail( -1 );
	const int n = triangles.AddToTail();
	triangles[n].pos[0] = a;
	triangles[n].pos[1] = b;
	triangles[n].pos[2] = c;
	triangles[n].next = heads[model];
	heads[model] = n;
	dirty = true;
}

void WeatherRender_CommitFrame( const CViewSetup &view, const lightData_Global_t &light )
{
	s_flMapFogWeight = 0.0f;
	C_WeatherSystem *pSys = GetWeatherSystem();
	weatherData_t data;

	if ( !pSys->IsActive() )
	{
		data.bEnabled = false;
		QUEUE_FIRE( CommitWeatherData, data );
		UpdateForwardMaterials( 1.0f );
		return;
	}

	EnsureWeatherMaterials();
	RainGlass::Update( view, pSys );
	UpdateForwardMaterials( pSys->GetEnvLightScale() );

	const WeatherParams_t &p = pSys->GetParams();
	pSys->FillRenderData( data, view );

	// --- light the clouds with the direct light *above* them (not dimmed by the weather).
	// By day that is the map's sunlight colored by the atmosphere at cloud height: the
	// clouds glow orange at sunset while the ground is already in the shade.
	CDeferredLightGlobal *pGlobal = GetGlobalLight();
	const Vector vecBaseDiff = pGlobal ? pGlobal->GetColor_Diffuse() : Vector( 1, 1, 1 );
	const bool bSunLight = pSys->GetNightFactor() < 0.5f;	// else the global light is the moon
	Vector vecDirect;
	if ( bSunLight )
	{
		// High clouds catch warm sunset/twilight afterglow well after the ground enters shadow
		const float flCloudAlt = p.flCloudBase + p.flCloudThickness * 0.75f;
		const float flSunAlt = pSys->GetSunAltitude();
		const float flDip = RAD2DEG( sqrtf( 2.0f * Max( flCloudAlt, 0.0f ) / 6371000.0f ) );
		const float flVis = clamp( ( flSunAlt + flDip + 4.5f ) / 5.0f, 0.0f, 1.0f );
		Vector col = Weather_SunlightColor( Max( flSunAlt, -0.5f ), flCloudAlt, p.flHaze );
		// Rich warm coral-amber twilight hue as sun approaches/dips below horizon
		const float flTwilightWarm = clamp( ( 6.0f - flSunAlt ) / 9.0f, 0.0f, 1.0f );
		col.x = Lerp( flTwilightWarm, col.x, Max( col.x, 1.0f ) );
		col.y = Lerp( flTwilightWarm, col.y, col.y * 0.82f + 0.16f );
		col.z = Lerp( flTwilightWarm, col.z, col.z * 0.58f + 0.08f );
		const float flColLum = Luminance( col );
		if ( flColLum > 1e-4f )
			col *= powf( flColLum, 0.55f ) / flColLum;
		vecDirect.Init( vecBaseDiff.x * col.x, vecBaseDiff.y * col.y, vecBaseDiff.z * col.z );
		vecDirect *= flVis * flVis * ( 3.0f - 2.0f * flVis );
	}
	else
	{
		vecDirect = light.diff.AsVector3D() / Max( p.flSunIntensity, 0.05f );
	}
	const float flDirectLum = Luminance( vecDirect );
	if ( flDirectLum > 6.0f )
		vecDirect *= 6.0f / flDirectLum;
	data.vecSunColor.Init( vecDirect.x, vecDirect.y, vecDirect.z, pSys->GetNightFactor() );

	// --- the sky LUT is built for the global light: the untinted sun (the atmosphere colors
	// it and casts the earth's shadow at dusk) or, once it has taken over, the moon.
	// w carries flFogSkyColor (unused by sky LUT, read by weather_post without ABI change).
	const float flSkyLight = WeatherRender_GetSkyLightIlluminance();
	data.vecSkyLight.Init( flSkyLight, flSkyLight, flSkyLight, Clamp( p.flFogSkyColor, 0.0f, 1.0f ) );
	// Pack the live-trail bit into the unused second channel of the queued view.
	data.vecDebug.Init( (float)r_weather_debug_view.GetInt(), WeatherPrecip_HasLiveTrails() ? 1.0f : 0.0f, 0.0f, 0.0f );
	data.vecSkyLightDir = s_vecSkyLightDir;
	data.vecSkyLightDiff = s_vecSkyLightDiff;

	// --- where the sun (or the moon) is on screen, for the lens flare (deferred_postfx.cpp)
	s_bSunScreenValid = false;
	{
		const Vector vecLightDir = s_vecSkyLightDir.AsVector3D().Normalized();
		Vector vecForward;
		AngleVectors( view.angles, &vecForward );
		if ( DotProduct( vecForward, vecLightDir ) > 0.05f )
		{
			VMatrix matWorldToView, matViewToProj, matWorldToProj, matWorldToPixels;
			render->GetMatricesForView( view, &matWorldToView, &matViewToProj, &matWorldToProj, &matWorldToPixels );
			Vector4D vecClip;
			matWorldToProj.V4Mul( Vector4D( view.origin.x + vecLightDir.x * 1000.0f, view.origin.y + vecLightDir.y * 1000.0f,
				view.origin.z + vecLightDir.z * 1000.0f, 1.0f ), vecClip );
			if ( vecClip.w > 0.001f )
			{
				s_vecSunScreen.Init( vecClip.x / vecClip.w * 0.5f + 0.5f, -vecClip.y / vecClip.w * 0.5f + 0.5f );
				s_vecSunScreenDir = vecLightDir;
				s_bSunScreenValid = true;
				// (the projection's x and y scales: 1 / tan of half the field of view)
				s_vecSunScreenScale.Init( 0.5f * fabsf( matViewToProj[0][0] ), 0.5f * fabsf( matViewToProj[1][1] ) );
			}
		}
	}

	// --- crepuscular rays: where the sun (or the moon) is on screen (reuses projection above)
	data.vecGodRays0.Init();
	data.vecGodRays1.Init();
	s_bGodRaysVisible = false;
	if ( s_bSunScreenValid && r_weather_godrays.GetBool() && r_weather_sunshafts.GetInt() > 0 && s_vecSunScreenDir.z > -0.03f )
	{
		const float flX = s_vecSunScreen.x;
		const float flY = s_vecSunScreen.y;
		// fade out as the sun leaves the screen and near the horizon
		const float flOff = Max( fabsf( flX - 0.5f ), fabsf( flY - 0.5f ) );
		const float flOnScreen = clamp( ( 1.1f - flOff ) / 0.5f, 0.0f, 1.0f );
		const float flHorizon = clamp( ( s_vecSunScreenDir.z + 0.03f ) / 0.08f, 0.0f, 1.0f );
		const float flNight = pSys->GetNightFactor();
		// (0.15 in clear air before: with the rays coming from around the sun now - see
		// weather_godrays_ps30 - a clear day shows them where the sun stands behind something)
		float flStrength = ( 0.22f + p.flVolumetricDensity * 0.78f ) * flOnScreen * flHorizon * r_weather_godrays_strength.GetFloat();
		// Compensate for night auto-exposure (~8x gain): keep clear-night moonlight subtle and scale up only in mist/fog!
		const float flNightGodray = 0.022f + clamp( p.flVolumetricDensity, 0.0f, 1.0f ) * 0.095f;
		flStrength *= Lerp( flNight, 1.0f, flNightGodray );
		// When volumetric clouds are disabled, attenuate by sun intensity so heavy fog/overcast never blasts noon sunbeams!
		if ( !WeatherRender_IsCloudTextureValid() )
			flStrength *= clamp( p.flSunIntensity, 0.0f, 1.0f );
		// light: the direct light above the clouds, dimmed like the sky it shines through
		Vector vecColor = vecDirect * 0.18f;
		data.vecGodRays0.Init( flX, flY, flStrength, (float)view.width / Max( view.height, 1 ) );
		data.vecGodRays1.Init( vecColor.x, vecColor.y, vecColor.z, 0.965f );
		s_bGodRaysVisible = flStrength > 0.0f;
	}

	const float flSkyW = pSys->GetEffectiveSkyProfileWeight();
	const SkyProfile_t &skyProf = SkyProfile_Get( pSys->GetSkyProfile() );

	// --- atmospheric aerial perspective density (extinction / 1000u, packed into vecSkyHorizon.w)
	float flAerialDensity = 0.0f;
	if ( r_weather_fog.GetBool() && r_weather_fog_aerial.GetFloat() > 0.001f )
	{
		const float flHazeEff = Clamp( p.flHaze, 0.5f, 2.5f );
		const float flBaseAerial = 0.030f * ( 0.45f + 0.55f * flHazeEff );
		const float flDenseTaper = 1.0f / ( 1.0f + Max( p.flFogDensity, 0.0f ) * 2.0f );
		const float flNightScale = Lerp( pSys->GetNightFactor(), 1.0f, 0.72f );
		// Keep dry stock HL2/EP1/EP2 skybox presets crisp in the near/mid valley (< 1500u)
		const float flPresetAerialScale = Lerp( flSkyW, 1.0f, 0.65f );
		flAerialDensity = flBaseAerial * flDenseTaper * flNightScale * flPresetAerialScale * r_weather_fog_aerial.GetFloat();
	}

	// --- sky light, used for cloud ambient, fog and wet reflections
	Vector vecAmbHigh = light.ambh.AsVector3D();
	Vector vecAmbLow = light.ambl.AsVector3D();
	Vector vecZenith = vecAmbHigh * p.flSkyBrightness;
	Vector vecHorizon = ( vecAmbHigh * 0.75f + vecAmbLow * 0.25f ) * ( 1.15f * p.flSkyBrightness ) + light.diff.AsVector3D() * 0.04f;
	if ( flSkyW > 0.001f )
	{
		const float flAmbTint = flSkyW * 0.50f;
		vecZenith.x *= Lerp( flAmbTint, 1.0f, skyProf.flZenithTint[0] );
		vecZenith.y *= Lerp( flAmbTint, 1.0f, skyProf.flZenithTint[1] );
		vecZenith.z *= Lerp( flAmbTint, 1.0f, skyProf.flZenithTint[2] );
		const float flHorScale = 1.0f - skyProf.flHorizonDarken * flSkyW * 0.28f;
		vecHorizon.x *= Lerp( flAmbTint, 1.0f, skyProf.flHorizonTint[0] ) * flHorScale;
		vecHorizon.y *= Lerp( flAmbTint, 1.0f, skyProf.flHorizonTint[1] ) * flHorScale;
		vecHorizon.z *= Lerp( flAmbTint, 1.0f, skyProf.flHorizonTint[2] ) * flHorScale;
	}
	data.vecSkyZenith.Init( vecZenith.x, vecZenith.y, vecZenith.z, pSys->GetEnvLightScale() );
	data.vecSkyHorizon.Init( vecHorizon.x, vecHorizon.y, vecHorizon.z, flAerialDensity );

	static ConVarRef cl_weather_debug( "cl_weather_debug" );
	if ( cl_weather_debug.IsValid() && cl_weather_debug.GetBool() )
	{
		static float s_flNextPrint = 0.0f;
		if ( gpGlobals->realtime > s_flNextPrint )
		{
			s_flNextPrint = gpGlobals->realtime + 1.0f;
			Msg( "[weather light] sun alt %.2f night %.2f | cloud sun %.3f %.3f %.3f | zenith %.4f %.4f %.4f | horizon %.4f %.4f %.4f | light dir %.2f %.2f %.2f diff %.3f %.3f %.3f | aerial %.4f\n",
				pSys->GetSunAltitude(), pSys->GetNightFactor(), vecDirect.x, vecDirect.y, vecDirect.z,
				vecZenith.x, vecZenith.y, vecZenith.z, vecHorizon.x, vecHorizon.y, vecHorizon.z,
				light.vecLight.x, light.vecLight.y, light.vecLight.z, light.diff.x, light.diff.y, light.diff.z, flAerialDensity );
		}
	}

	// fog takes the horizon color, greyed out under overcast
	const float flHorizonLum = Luminance( vecHorizon );
	const Vector vecGrey = Vector( 0.93f, 0.96f, 1.0f ) * flHorizonLum;
	Vector vecFog = Lerp( Clamp( p.flFogSkyColor, 0.0f, 1.0f ), vecGrey, vecHorizon );

	// Analytical match to procsky_atmo horizon (~90 deg azimuth, ~1 deg elev) so 3D skybox linear fog
	// and forward translucents (water, glass, particles, ropes) match weather_post's SkyView LUT.
	const float flOvercast = WeatherSmoothStep01( ( Clamp( p.flCloudCoverage, 0.0f, 1.0f ) - 0.65f ) / 0.31f );
	const float flOvercastDim = 1.0f - flOvercast * Clamp( p.flCloudDarkness, 0.0f, 1.0f ) * 0.42f;
	const float flFogSkyCol = Clamp( p.flFogSkyColor, 0.0f, 1.0f );
	const float flOpenSky = Clamp( ( 1.0f - flOvercast * 0.82f ) * ( flFogSkyCol / 0.85f ), 0.0f, 1.0f );
	const float flSkyMatch = 0.55f + flOpenSky * 0.45f;

	Vector vecAtmoHorizon = vecFog;
	{
		const float flSunAlt = pSys->GetSunAltitude();
		const float flBaseLum = Max( Luminance( vecBaseDiff ), 0.001f );
		const float flDayElev = WeatherSmoothStep01( ( flSunAlt + 2.0f ) / 18.0f );
		const float flTwil = WeatherSmoothStep01( ( flSunAlt + 8.0f ) / 8.0f )
			* ( 1.0f - WeatherSmoothStep01( ( flSunAlt - 2.0f ) / 12.0f ) );
		const float flBlue = WeatherSmoothStep01( ( -flSunAlt + 1.0f ) / 7.0f );
		const float flHazeNorm = Clamp( ( p.flHaze - 1.0f ) * 0.25f + flAerialDensity * 1.4f, 0.0f, 1.0f );
		const float flMoonScale = pSys->GetMoonLightScale();

		Vector vecAtmoDay = Lerp( flHazeNorm, Vector( 0.85f, 1.40f, 2.45f ), Vector( 1.55f, 1.85f, 2.25f ) ) * flBaseLum;
		Vector vecAtmoTwil = Vector( 0.55f, 0.40f, 0.42f ) * flBaseLum;
		Vector vecAtmoNight = Vector( 0.014f, 0.024f, 0.048f ) * ( 0.35f + 16.0f * flMoonScale ) * flBaseLum;

		Vector vecAtmoRaw = vecAtmoDay * flDayElev + vecAtmoTwil * ( flTwil * 0.75f ) + vecAtmoNight * ( 1.0f - flDayElev );
		vecAtmoRaw.x *= Lerp( flBlue * 0.55f, 1.0f, 0.62f );
		vecAtmoRaw.y *= Lerp( flBlue * 0.55f, 1.0f, 0.78f );
		vecAtmoRaw.z *= Lerp( flBlue * 0.55f, 1.0f, 1.30f );
		const float flAtmoLum = Luminance( vecAtmoRaw );
		vecAtmoRaw = Lerp( Clamp( p.flSkyDesaturation, 0.0f, 1.0f ), vecAtmoRaw, Vector( 0.93f, 0.97f, 1.03f ) * flAtmoLum );
		if ( flSkyW > 0.001f )
		{
			const float flFogTintW = flSkyW * 0.75f;
			const float flHorDark = 1.0f - skyProf.flHorizonDarken * flSkyW * 0.42f;
			vecAtmoRaw.x *= Lerp( flFogTintW, 1.0f, skyProf.flFogTint[0] ) * flHorDark;
			vecAtmoRaw.y *= Lerp( flFogTintW, 1.0f, skyProf.flFogTint[1] ) * flHorDark;
			vecAtmoRaw.z *= Lerp( flFogTintW, 1.0f, skyProf.flFogTint[2] ) * flHorDark;
		}
		vecAtmoRaw *= p.flSkyBrightness * flOvercastDim;

		const bool bHDRScene = DeferredHDRScene_IsActive();
		if ( bHDRScene )
		{
			// Unified HL2RPM_SkyCompressHDR matching procsky_atmo, weather_post, and hl2rpm_sky_ibl in Linear FP16 HDR!
			for ( int i = 0; i < 3; i++ )
			{
				const float c = Max( vecAtmoRaw[i] * 0.42f, 0.0f );
				vecAtmoHorizon[i] = ( c * ( 1.0f + c * 0.05f ) ) / ( 1.0f + c * 0.20f );
			}
		}
		else
		{
			const float flInvW2 = 1.0f / 25.0f;
			const float flAtmoL = Luminance( vecAtmoRaw );
			const float flLcScale = ( 1.0f + flAtmoL * flInvW2 ) / ( flAtmoL + 1.0f );
			for ( int i = 0; i < 3; i++ )
			{
				const float c = Max( vecAtmoRaw[i], 0.0f );
				const float tc = c * ( 1.0f + c * flInvW2 ) / ( c + 1.0f );
				const float lc = c * flLcScale;
				vecAtmoHorizon[i] = Clamp( lc + ( tc - lc ) * Clamp( tc, 0.0f, 1.0f ), 0.0f, 1.0f );
			}
		}
	}

	const float flFogLift = Clamp( ( 1.0f - p.flCloudCoverage * 0.75f ) * flFogSkyCol * 0.35f, 0.0f, 0.35f );
	const Vector vecHeightFog = Lerp( flFogLift, vecFog, vecAtmoHorizon );
	data.vecFogColor.Init( vecHeightFog.x, vecHeightFog.y, vecHeightFog.z, 0.985f );

	// 3D skybox linear fog + forward translucents match the unified shader fog color formula
	const Vector vecAerialApprox = Lerp( flSkyMatch, vecHeightFog, vecAtmoHorizon );
	const float flAerialLum = Luminance( vecAerialApprox );
	const Vector vecMistBase = Lerp( 0.25f, vecAerialApprox, Vector( 0.96f, 0.98f, 1.02f ) * flAerialLum );
	const Vector vecHeightApprox = Lerp( Lerp( flFogSkyCol, 0.35f, 0.92f ), vecHeightFog, vecMistBase );
	const float flHeightEff = r_weather_fog.GetBool() ? Max( data.vecFogParams.x, 0.0f ) : 0.0f;
	const float flAerialFrac = ( flAerialDensity > 0.0f ) ? ( flAerialDensity / ( flHeightEff + flAerialDensity ) ) : 0.0f;
	s_vecWeatherFogColor = Lerp( flAerialFrac, vecHeightApprox, vecAerialApprox );
	// A mountain panorama is an unlit translucent plate with no meaningful
	// depth. Give it the same in-scattering as the distant landscape. Also
	// pass this colour to the bottom of the sky where the plate fades out.
	static ConVarRef r_3dsky( "r_3dsky" );
	if ( DeferredMapHasMountainPanorama() && ( !r_3dsky.IsValid() || r_3dsky.GetInt() != 0 ) )
	{
		const float mist = r_weather_fog.GetBool() ? Clamp( 1.55f * flHeightEff + p.flRain * 0.52f, 0.0f, 1.0f ) : 0.0f;
		const float day = Max( 0.025f, pSys->GetEnvLightScale() );
		Vector scatter = Lerp( mist, Vector( 0.016f, 0.030f, 0.061f ), Vector( 0.37f, 0.44f, 0.56f ) ) * day;
		// The sun vanishes from the ground before the atmosphere is dark.
		// Scatter horizon light along the view path independently of the
		// mountain texture. Fade out on both sides of civil twilight.
		const float elevation = pSys->GetSunAltitude();
		const float dusk = WeatherSmoothStep01( ( elevation + 11.5f ) / 8.0f )
			* WeatherSmoothStep01( ( 14.0f - elevation ) / 12.0f );
		if ( dusk > 0.0f && r_weather_fog.GetBool() )
		{
			const float energy = Max( 0.001f, Luminance( vecAerialApprox ) );
			const Vector haze = Lerp( 0.55f, vecAerialApprox, Vector( 0.82f, 0.91f, 1.18f ) * energy );
			scatter += haze * ( ( 0.12f / ( 0.28f + energy ) ) * dusk * ( 1.0f - mist * 0.56f )
				* r_deferred_panorama_twilight.GetFloat() );
		}
		data.vecPanorama.Init( scatter.x, scatter.y, scatter.z, day * ( 1.0f - 0.94f * mist ) );
		s_vecWeatherFogColor = scatter * 1.45f;
		C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
		if ( player )
		{
			const sky3dparams_t &sky = player->m_Local.m_skybox3d;
			data.vecCameraParams.w = DeferredWorldMesh_PanoramaBase( sky.origin.Get() + view.origin / Max( (float)sky.scale, 1.0f ) );
		}
	}
	// Keep moving weather, but recover the level's authored aerial
	// perspective while the clock and preset agree with light_environment.
	// Read the active controller each view, including trigger transitions.
	// Preserve authored camera volumes and overrides for draws after WEATHER_POST.
	const bool mapOnly = WeatherRender_UsesMapFog();
	data.vecMapFog[3].z = mapOnly ? 1.0f : 0.0f;
	if ( r_deferred_map_fog.GetInt() == 1 && r_weather_fog.GetBool()
		&& !mapOnly && ReadDeferredMapFog( s_MapFog ) )
	{
		const float gain = r_deferred_map_fog_gain.GetFloat();
		// A short shared cutoff on outdoor geometry and its scaled terrain
		// would replace the entire skyline with the colour of one fog entity.
		// Keep some of the continuous atmospheric pass on both sides of the
		// seam. Long-view and indoor controllers retain their full range.
		float match = flSkyW * r_deferred_map_fog_match.GetFloat();
		if ( s_MapFog.spans[3] > 0.0f && s_MapFog.sky[3] > 0.0f && !DeferredMapHasMountainPanorama() )
		{
			const float endSky = ( 1.0f + s_MapFog.spans[2] ) / s_MapFog.spans[3];
			const float wide = WeatherSmoothStep01( ( endSky - 6000.0f ) / 8500.0f );
			match *= 1.0f - 0.61f * ( 1.0f - wide ) * s_MapFog.sky[3];
		}
		const bool panorama = data.vecPanorama.w > 0.0f;
		const float world = s_MapFog.color[3] > 0.0f ? match * ( panorama ? r_deferred_panorama_ground.GetFloat() : 1.0f ) : 0.0f;
		const float sky = s_MapFog.sky[3] > 0.0f ? match * ( panorama ? r_deferred_panorama_sky.GetFloat() : 1.0f ) : 0.0f;
		for ( int i = 0; i < 4; ++i )
		{
			data.vecMapFog[0][i] = s_MapFog.color[i] * ( i < 3 ? gain : 1.0f );
			data.vecMapFog[1][i] = s_MapFog.sky[i] * ( i < 3 ? gain : 1.0f );
			data.vecMapFog[2][i] = s_MapFog.spans[i];
		}
		// Weather replaces outdoor range fog away from the authored hour.
		// Under a roof the outdoor scattering term fades to zero, but a
		// long sightline can still cross the level's active fog volume.
		// Reserve that portion of the range layer for covered rays only.
		// Never restore a noon-coloured silhouette on a night approach.
		const float exposure = clamp( pSys->GetEnvLightScale(), 0.0f, 1.0f );
		// Keep the covered part below open-sky exposure. A 0.60 share
		// matches the curved and straight approaches on the stock coast.
		const float covered = s_MapFog.color[3] > 0.0f && s_MapFog.spans[1] > 0.0f && !panorama
			? 0.60f * r_deferred_map_fog_match.GetFloat() * exposure * ( 1.0f - pSys->GetNightFactor() ) : 0.0f;
		data.vecMapFog[3].Init( world, sky, 0, Max( covered - world, 0.0f ) );
		s_flMapFogWeight = world;
		if ( panorama )
		{
			// Translucent panorama cards do not write depth. Their scattering
			// cannot end up darker than opaque trees already at fog distance.
			const float w = match * r_deferred_panorama_mist.GetFloat();
			const Vector4D &reference = s_MapFog.sky[3] > 0 ? data.vecMapFog[1] : data.vecMapFog[0];
			for ( int i = 0; i < 3; ++i )
			{
				data.vecPanorama[i] = Lerp( w, data.vecPanorama[i], 1.27f * reference[i] );
				s_vecWeatherFogColor[i] = 1.45f * data.vecPanorama[i];
			}
			data.vecPanorama.w *= 1.0f - w * 0.37f;
		}
		for ( int i = 0; i < 3; ++i )
			s_vecWeatherFogColor[i] = Lerp( world, s_vecWeatherFogColor[i], data.vecMapFog[0][i] );
	}
	s_bWeatherFogColorValid = true;

	if ( !r_weather_fog.GetBool() )
	{
		data.vecFogParams.x = 0.0f;
		flAerialDensity = 0.0f;
		data.vecSkyHorizon.w = 0.0f;
	}
	s_vecWeatherFogParams = data.vecFogParams;
	s_flWeatherFogEyeZ = view.origin.z;
	s_flWeatherFogMaxDensity = data.vecFogColor.w;
	s_flWeatherAerialDensity = flAerialDensity;
	s_flWeatherAerialStart = r_weather_fog_aerial_start.GetFloat();
	if ( !r_weather_wetness.GetBool() )
	{
		data.vecRainParams.y = 0.0f;
		data.vecRainParams.z = 0.0f;
	}

	if ( !r_weather_puddles.GetBool() )
		data.vecRainParams.z = 0.0f;

	// --- clouds: quality / resolution / temporal (divisor 2=1/2 res, 3=1/3 res, 4=1/4 res)
	const int iQuality = r_weather_clouds.GetInt();
	const int iDivOverride = r_weather_clouds_res_div.GetInt();
	if ( iDivOverride >= 2 && iDivOverride <= 4 )
		g_iCloudDivisor = iDivOverride;
	else
		g_iCloudDivisor = r_weather_cloud_cache.GetBool() ? ( ( iQuality >= 2 ) ? 2 : 3 )
			: ( iQuality >= 3 ? 2 : ( iQuality == 2 ? 3 : 4 ) );
	static int s_iPrevSkyProfile = -1;
	static float s_flPrevSkyWeight = -1.0f;
	const int iCurSkyProfile = pSys->GetSkyProfile();
	const bool bMainSized = true;
	const bool bConsecutive = ( gpGlobals->framecount - g_iLastCloudFrame ) <= 2;
	const Vector curCloudSun = data.vecSkyLightDir.AsVector3D();
	const bool bCloudJump = ( s_flPrevCloudCov < 0.0f )
		|| ( s_iPrevSkyProfile != iCurSkyProfile )
		|| ( fabsf( flSkyW - s_flPrevSkyWeight ) > 0.15f )
		|| ( fabsf( p.flCloudCoverage - s_flPrevCloudCov ) > 0.08f )
		|| ( fabsf( p.flCloudDarkness - s_flPrevCloudDark ) > 0.12f )
		|| ( DotProduct( curCloudSun, s_vecPrevCloudSun ) < 0.998f )
		|| ( ( view.origin - s_vecPrevCloudOrigin ).LengthSqr() > ( 256.0f * 256.0f ) );
	const bool bHistory = r_weather_cloud_temporal.GetBool() && g_bCloudHistoryValid && bConsecutive
		&& g_iLastCloudDivisor == g_iCloudDivisor && bMainSized && g_bHavePrevViewProj && !bCloudJump;
	s_iPrevSkyProfile = iCurSkyProfile;
	s_flPrevSkyWeight = flSkyW;
	s_flPrevCloudCov = p.flCloudCoverage;
	s_flPrevCloudDark = p.flCloudDarkness;
	s_vecPrevCloudSun = curCloudSun;
	s_vecPrevCloudOrigin = view.origin;

	static const float s_flSteps[4] = { 0.0f, 24.0f, 32.0f, 38.0f };
	data.vecCloudParams2.Init( r_weather_cloud_brightness.GetFloat(),
		clamp( ( p.flCloudCoverage - 0.08f ) * 1.4f, 0.0f, 0.85f ),
		s_flSteps[ clamp( iQuality, 0, 3 ) ],
		bHistory ? 0.88f : 0.0f );

	data.vecScreenParams.Init( 1.0f / Max( view.width, 1 ), 1.0f / Max( view.height, 1 ),
		1.0f / g_iCloudDivisor, (float)( gpGlobals->framecount & 1023 ) );

	{
		const int texW = ( g_tex_CloudRaw.IsValid() && g_tex_CloudRaw->GetActualWidth() > 0 ) ? g_tex_CloudRaw->GetActualWidth() : Max( 2, view.width / g_iCloudDivisor );
		const int texH = ( g_tex_CloudRaw.IsValid() && g_tex_CloudRaw->GetActualHeight() > 0 ) ? g_tex_CloudRaw->GetActualHeight() : Max( 2, view.height / g_iCloudDivisor );
		// Keep active cloud dimensions even (& ~1) for exact 2x2 temporal checkerboard packing
		const int cw = Max( 2, Clamp( view.width / g_iCloudDivisor, 2, texW ) & ~1 );
		const int ch = Max( 2, Clamp( view.height / g_iCloudDivisor, 2, texH ) & ~1 );
		data.vecCloudUVRect.Init( (float)cw / texW, (float)ch / texH, ( cw - 0.5f ) / texW, ( ch - 0.5f ) / texH );
	}
	const int iCheckerMode = r_weather_clouds_checker.GetInt();
	const bool bWantChecker = ( iCheckerMode == 1 ) || ( iCheckerMode >= 2 && p.flCloudCoverage >= 0.92f );
	s_bCloudUseCheckerThisFrame = bHistory && bWantChecker;

	// last frame's main view (updated by WeatherRender_Clouds only, other views
	// such as reflections must not overwrite it)
	if ( g_bHavePrevViewProj )
		data.matPrevViewProj = g_matPrevViewProj;
	else
		BuildRotationViewProj( view, data.matPrevViewProj );

	// --- rain occlusion map
	data.bRainMapValid = g_bRainMapValid;
	data.matRainMap = g_matRainMap;
	const float flTexel = g_flRainMapSize / RAINMAP_RES;
	const float flDropFraction = RainMeshFraction( p.flRain );
	data.vecRainMapParams.Init( ( flTexel * 2.0f ) / g_flRainMapZFar, g_flRainMapSize, flTexel, flDropFraction );

	DeferredSkyArt_Update( data );
	s_CloudCache.frame = data;
	QUEUE_FIRE( CommitWeatherData, data );

	// ping-pong: this frame renders into [cur], reads history from [1-cur]
	g_iCloudCurrent = 1 - g_iCloudCurrent;
	ITexture *pCloud = g_tex_Clouds[ g_iCloudCurrent ];
	ITexture *pHistory = g_tex_Clouds[ 1 - g_iCloudCurrent ];
	ITexture *pCloudRaw = g_tex_CloudRaw;
	ITexture *pNoise = GetWeatherTexture_CloudNoise();
	ITexture *pWeatherMap = GetWeatherTexture_WeatherMap();
	ITexture *pRainMap = g_tex_RainDepth;
	QUEUE_FIRE( CommitTexture_Weather, pCloud, pHistory, pCloudRaw, pNoise, pWeatherMap, pRainMap );
}

static bool s_bCloudTextureValidNow = false;

void WeatherRender_SetCloudTextureValid( bool bValid )
{
	s_bCloudTextureValidNow = bValid;
	QUEUE_FIRE( CommitWeatherCloudTextureValid, bValid );
}

bool WeatherRender_IsCloudTextureValid()
{
	return s_bCloudTextureValidNow;
}

namespace
{
	struct WeatherGradeMood_t
	{
		float shd[3];
		float lift;
		float mid[3];
		float vib;
		float hi[3];
		float contrast;
	};

	static FORCEINLINE void LerpGradeMood( const WeatherGradeMood_t &a, const WeatherGradeMood_t &b, float t, WeatherGradeMood_t &out )
	{
		t = Clamp( t, 0.0f, 1.0f );
		for ( int i = 0; i < 3; i++ )
		{
			out.shd[i] = Lerp( t, a.shd[i], b.shd[i] );
			out.mid[i] = Lerp( t, a.mid[i], b.mid[i] );
			out.hi[i]  = Lerp( t, a.hi[i],  b.hi[i]  );
		}
		out.lift     = Lerp( t, a.lift,     b.lift     );
		out.vib      = Lerp( t, a.vib,      b.vib      );
		out.contrast = Lerp( t, a.contrast, b.contrast );
	}
}

void Weather_GetColorGradeParams( Vector4D &outShadowLift, Vector4D &outMidVibrance, Vector4D &outHighContrast )
{
	// Bit-exact neutral identity fallback when weather is inactive
	outShadowLift.Init( 1.0f, 1.0f, 1.0f, 0.0f );
	outMidVibrance.Init( 1.0f, 1.0f, 1.0f, 0.0f );
	outHighContrast.Init( 1.0f, 1.0f, 1.0f, 1.0f );

	const C_WeatherSystem *pSys = GetWeatherSystem();
	if ( !pSys || !pSys->IsActive() )
		return;

	// Unit Rec.709 luminance tint triplets (no global brightness drift) and strictly <= 0 shadow lift
	static const WeatherGradeMood_t kClear    = { { 0.971f, 1.001f, 1.052f }, -0.002f, { 1.000f, 1.000f, 1.000f },  0.07f, { 1.028f, 1.008f, 0.949f }, 1.05f };
	static const WeatherGradeMood_t kPartly   = { { 0.980f, 1.000f, 1.041f }, -0.002f, { 1.001f, 1.000f, 1.010f },  0.04f, { 1.016f, 1.006f, 0.967f }, 1.04f };
	static const WeatherGradeMood_t kOvercast = { { 0.965f, 1.005f, 1.046f }, -0.002f, { 0.975f, 1.005f, 1.025f }, -0.05f, { 0.984f, 1.004f, 1.004f }, 1.03f };
	static const WeatherGradeMood_t kRain     = { { 0.947f, 1.008f, 1.080f }, -0.005f, { 0.964f, 1.005f, 1.055f }, -0.06f, { 0.975f, 1.005f, 1.025f }, 1.06f };
	static const WeatherGradeMood_t kStorm    = { { 0.942f, 1.005f, 1.120f }, -0.007f, { 0.954f, 1.005f, 1.077f }, -0.08f, { 0.973f, 1.003f, 1.052f }, 1.08f };
	static const WeatherGradeMood_t kSunset   = { { 0.996f, 0.986f, 1.090f }, -0.004f, { 1.038f, 0.994f, 0.954f },  0.08f, { 1.106f, 0.986f, 0.840f }, 1.06f };
	static const WeatherGradeMood_t kNight    = { { 0.931f, 1.010f, 1.114f }, -0.004f, { 0.939f, 1.011f, 1.082f }, -0.08f, { 0.955f, 1.009f, 1.068f }, 1.07f };

	const WeatherParams_t &p = pSys->GetParams();
	const float flCov = Clamp( p.flCloudCoverage, 0.0f, 1.0f );
	const float flPartlyW = WeatherSmoothStep01( ( flCov - 0.18f ) / 0.34f );
	const float flOvercastW = WeatherSmoothStep01( ( flCov - 0.58f ) / 0.32f );
	const float flRainW = WeatherSmoothStep01( p.flRain / 0.65f );
	const float flStormW = WeatherSmoothStep01( ( p.flRain - 0.60f ) / 0.35f ) * WeatherSmoothStep01( p.flLightning / 1.2f );

	const float flSunAlt = pSys->GetSunAltitude();
	const float flSunsetRise = WeatherSmoothStep01( ( flSunAlt + 4.0f ) / 6.0f );
	const float flSunsetFall = 1.0f - WeatherSmoothStep01( ( flSunAlt - 3.0f ) / 12.0f );
	const float flSunsetW = flSunsetRise * flSunsetFall * ( 1.0f - flRainW * 0.70f );
	const float flNightW = Clamp( pSys->GetNightFactor(), 0.0f, 1.0f );

	WeatherGradeMood_t mood = kClear;
	LerpGradeMood( mood, kPartly, flPartlyW, mood );
	LerpGradeMood( mood, kOvercast, flOvercastW, mood );
	LerpGradeMood( mood, kRain, flRainW, mood );
	LerpGradeMood( mood, kStorm, flStormW, mood );
	LerpGradeMood( mood, kSunset, flSunsetW, mood );
	LerpGradeMood( mood, kNight, flNightW, mood );

	// Blend toward the active stock HL2/EP1/EP2 skybox color grade while matching its preset
	const float flSkyW = pSys->GetEffectiveSkyProfileWeight();
	if ( flSkyW > 0.001f )
	{
		const SkyProfile_t &prof = SkyProfile_Get( pSys->GetSkyProfile() );
		const WeatherGradeMood_t skyMood = {
			{ prof.flGradeShadow[0], prof.flGradeShadow[1], prof.flGradeShadow[2] },
			prof.flGradeShadowLift,
			{ prof.flGradeMid[0], prof.flGradeMid[1], prof.flGradeMid[2] },
			prof.flGradeVibrance,
			{ prof.flGradeHigh[0], prof.flGradeHigh[1], prof.flGradeHigh[2] },
			prof.flGradeContrast
		};
		LerpGradeMood( mood, skyMood, flSkyW, mood );
	}

	outShadowLift.Init(
		Clamp( mood.shd[0], 0.88f, 1.15f ),
		Clamp( mood.shd[1], 0.88f, 1.15f ),
		Clamp( mood.shd[2], 0.88f, 1.15f ),
		Clamp( mood.lift, -0.012f, 0.0f ) );
	outMidVibrance.Init(
		Clamp( mood.mid[0], 0.88f, 1.15f ),
		Clamp( mood.mid[1], 0.88f, 1.15f ),
		Clamp( mood.mid[2], 0.88f, 1.15f ),
		Clamp( mood.vib, -0.10f, 0.12f ) );
	outHighContrast.Init(
		Clamp( mood.hi[0], 0.84f, 1.15f ),
		Clamp( mood.hi[1], 0.84f, 1.15f ),
		Clamp( mood.hi[2], 0.84f, 1.15f ),
		Clamp( mood.contrast, 1.00f, 1.10f ) );
}

// ---------------------------------------------------------------------------
// Volumetric clouds (screen space, reduced resolution, temporally accumulated)
// ---------------------------------------------------------------------------
static bool UseCloudVolume()
{
	return r_weather_cloud_volume.GetBool() && s_pCloudVolumeBake && !s_pCloudVolumeBake->IsErrorMaterial();
}

static void DrawDomeSlice( int slot, int slice, int count, int span = 1 )
{
	const int n = s_CloudCache.resolution[slot];
	// Freeze the camera, sun, wind and lighting for the entire sweep.
	// Queued render contexts copy this state before the next strip.
	QUEUE_FIRE( CommitWeatherData, s_CloudCache.snapshot[slot] );
	CMatRenderContextPtr ctx( materials );
	ctx->PushRenderTargetAndViewport( s_CloudDome[slot], 0, 0, n, n );
	// The long, near-horizontal rays are concentrated near the four
	// edges. Spread the work across elevations in the same GPU frame.
	IMaterial *bake = s_CloudCache.useVolume[slot] ? s_pCloudVolumeBake : s_pCloudBake;
	const int parts = count > 1 ? 3 : 1;
	for ( int part = 0; part < parts; ++part )
	{
		const int band = part * count + slice;
		const int y = n * band / ( count * parts );
		const int next = n * ( band + span ) / ( count * parts );
		ctx->DrawScreenSpaceRectangle( bake, 0, y, n, next - y,
			0, y, n - 1, next - 1, n, n );
	}
	ctx->PopRenderTargetAndViewport();
}

static Vector4D CloudProjection( int slot, float blend )
{
	const weatherData_t &frame = s_CloudCache.frame;
	const weatherData_t &baked = s_CloudCache.snapshot[slot];
	const float height = Max( baked.vecCloudParams1.x + 0.20f * baked.vecCloudParams1.y, 100.0f );
	Vector4D result( 0, 0, (float)s_CloudCache.resolution[slot] / s_CloudDome[slot]->GetActualWidth(), blend );
	for ( int a = 0; a < 2; ++a )
	{
		float delta = frame.vecWind[a] - baked.vecWind[a];
		// Wind offsets wrap at 160 km. Take the shorter difference.
		delta -= 160000.0f * floorf( delta / 160000.0f + 0.5f );
		delta += ( frame.vecCameraParams[a] - baked.vecCameraParams[a] ) * frame.vecCloudParams3.z;
		result[a] = delta / height;
	}
	return result;
}

static bool RenderCloudDome( int q, int w, int h, bool bProjectSky, int interval )
{
	if ( !r_weather_cloud_cache.GetBool() || !s_pCloudBake || !s_pCloudProject
		|| s_pCloudBake->IsErrorMaterial() || s_pCloudProject->IsErrorMaterial() )
		return false;
	for ( int i = 0; i < 3; ++i )
		if ( !s_CloudDome[i].IsValid() || s_CloudDome[i]->IsError()
			|| s_CloudDome[i]->GetActualWidth() < CLOUD_DOME_SIZE || s_CloudDome[i]->GetActualHeight() < CLOUD_DOME_SIZE )
			return false;

	CloudCacheState_t &cache = s_CloudCache;
	const weatherData_t &frame = cache.frame;
	const weatherData_t &current = cache.snapshot[cache.current];
	const float now = gpGlobals->realtime;
	// Seed an inexpensive complete panorama instead of exhibiting strips or
	// blocking the frame to march several million rays at once.
	// The current texture is a completed sweep and can be several seconds
	// behind a fast storm. Compare adjacent input frames for camera cuts
	// and instantaneous preset changes, not the accumulated sweep error.
	const bool jump = !cache.valid || q != cache.quality || now - cache.lastTime > 1.0f ||
		fabsf( frame.vecCloudParams0.x - cache.lastShape.x ) > 0.22f ||
		fabsf( frame.vecCloudParams0.w - cache.lastShape.w ) > 0.22f ||
		fabsf( frame.vecCloudParams3.w - current.vecCloudParams3.w ) > 0.5f ||
		DotProduct( frame.vecSkyLightDir.AsVector3D(), cache.lastLight ) < 0.95f ||
		frame.vecCameraParams.AsVector3D().DistToSqr( cache.lastObserver ) > 1536.0f * 1536.0f;
	cache.lastShape = frame.vecCloudParams0;
	cache.lastObserver = frame.vecCameraParams.AsVector3D();
	cache.lastLight = frame.vecSkyLightDir.AsVector3D();
	if ( jump )
	{
		cache.previous = cache.current = 0;
		cache.building = 1;
		cache.quality = q;
		cache.partialSlice = 0.0f;
		cache.slice = 0;
		cache.frames = 1;
		cache.bandsPerStep = 1;
		cache.snapshot[0] = frame;
		cache.resolution[0] = 176;
		cache.snapshot[0].vecCloudParams2.w = 1.0f / cache.resolution[0];
		cache.snapshot[0].vecCloudParams2.z = 18.0f;
		cache.useVolume[0] = UseCloudVolume();
		DrawDomeSlice( 0, 0, 1 );
		cache.valid = true;
	}
	else if ( cache.lastFrame != gpGlobals->framecount )
	{
		const int slot = cache.building;
		if ( !cache.slice )
		{
			const int resolution[] = { 0, 640, 960, CLOUD_DOME_SIZE };
			const int defaultFrames[] = { 0, 30, 44, 54 };
			const float steps[] = { 0, 24, 32, 44 };
			cache.frames = r_weather_cloud_cache_frames.GetInt();
			// Keep this partition fixed until the sweep finishes. Vary the
			// number of complete rows per draw, never the resolution or the ray.
			cache.bandsPerStep = 1;
			if ( cache.frames == 0 )
			{
				static ConVarRef baking( "building_cubemaps", true );
				if ( q <= 2 && r_weather_cloud_budget.GetInt() == 2 && ( !baking.IsValid() || !baking.GetBool() ) )
					cache.bandsPerStep = 2;
				cache.frames = defaultFrames[q] * cache.bandsPerStep;
			}
			cache.snapshot[slot] = frame;
			cache.useVolume[slot] = UseCloudVolume();
			cache.resolution[slot] = resolution[q];
			cache.snapshot[slot].vecCloudParams2.z = steps[q];
			cache.snapshot[slot].vecCloudParams2.w = 1.0f / resolution[q];
		}
		// Preserve the resolution, ray count, two complete panoramas and
		// per-frame wind reprojection. Never throttle the initial fill, an
		// explicit refresh rate, abrupt changes or high-quality capture.
		int span = cache.bandsPerStep;
		if ( q >= 3 || cache.resolution[cache.previous] == 176 ||
			r_weather_cloud_cache_frames.GetInt() || !r_weather_cloud_temporal.GetBool() ||
			fabsf( frame.vecCloudParams0.x - current.vecCloudParams0.x ) > 0.02f ||
			fabsf( frame.vecCloudParams0.w - current.vecCloudParams0.w ) > 0.025f ||
			DotProduct( frame.vecSkyLightDir.AsVector3D(), current.vecSkyLightDir.AsVector3D() ) < 0.9996f )
			interval = 1;
		else if ( span == 2 && r_weather_cloud_budget.GetInt() == 2 && interval == 1 )
		{
			// Advect both completed layers every frame. Catch up at normal
			// speed in vehicles, strong winds and fast changes in skylight.
			const Vector4D drift = CloudProjection( cache.current, 0.0f );
			const Vector change = frame.vecSkyZenith.AsVector3D() - current.vecSkyZenith.AsVector3D();
			if ( drift.x * drift.x + drift.y * drift.y < 0.045f * 0.045f &&
				change.LengthSqr() < 0.05f * 0.05f )
				span = 1;
		}
		// If a transition outruns an ordinary sweep, complete it sooner.
		// Both displayed textures remain intact until the last band.
		if ( q <= 2 && !r_weather_cloud_cache_frames.GetInt() &&
			( fabsf( frame.vecCloudParams0.x - current.vecCloudParams0.x ) > 0.085f ||
			  fabsf( frame.vecCloudParams0.w - current.vecCloudParams0.w ) > 0.085f ) )
			span *= 2;
		cache.partialSlice += (float)span / clamp( interval, 1, 4 );
		const int work = Min( cache.frames - cache.slice, (int)cache.partialSlice );
		if ( work > 0 )
		{
			cache.partialSlice -= work;
			DrawDomeSlice( slot, cache.slice, cache.frames, work );
			cache.slice += work;
			if ( cache.slice == cache.frames )
			{
				cache.partialSlice = 0.0f;
				cache.previous = cache.current;
				cache.current = slot;
				cache.building = ( slot + 1 ) % 3;
				cache.slice = 0;
			}
		}
	}
	cache.lastFrame = gpGlobals->framecount;
	cache.lastTime = now;
	weatherData_t projected = frame;
	float blend = ( cache.slice + cache.partialSlice ) / cache.frames;
	if ( !r_weather_cloud_temporal.GetBool() || cache.previous == cache.current )
		blend = 1.0f;
	else if ( cache.resolution[cache.previous] == 176 )
		blend = Min( 1.0f, blend * 4.0f );
	projected.vecCloudCacheA = CloudProjection( cache.previous, blend );
	projected.vecCloudCacheB = CloudProjection( cache.current, blend );
	QUEUE_FIRE( CommitWeatherData, projected );
	ITexture *resolved = g_tex_Clouds[g_iCloudCurrent];
	ITexture *a = s_CloudDome[cache.previous];
	ITexture *b = s_CloudDome[cache.current];
	ITexture *rain = g_tex_RainDepth;
	QUEUE_FIRE( CommitTexture_Weather, resolved, b, a, GetWeatherTexture_CloudNoise(), GetWeatherTexture_WeatherMap(), rain );
	// The main sky and reflected sky both use the angular cache.
	// Only screen-space shafts still need a projected texture.
	if ( !bProjectSky || !s_bGodRaysVisible )
		return true;
	CMatRenderContextPtr ctx( materials );
	ctx->PushRenderTargetAndViewport( resolved, 0, 0, w, h );
	ctx->DrawScreenSpaceRectangle( s_pCloudProject, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
	ctx->PopRenderTargetAndViewport();
	return true;
}

CON_COMMAND( r_weather_cloud_info, "Cloud lighting, cache dimensions and update cadence" )
{
	const CloudCacheState_t &c = s_CloudCache;
	Msg( "[cloud-noise] %s depth=%d\n", UseCloudVolume() ? "volume" : "atlas", s_iCloudVolumeDepth );
	Msg( "[cloud] cache=%d res=%d slot=%d slice=%d/%d sun=(%.3f %.3f %.3f) zenith=(%.3f %.3f %.3f) horizon=(%.3f %.3f %.3f) dirZ=%.3f wind=(%.2f %.2f) age=%.3f coverage=%.3f env=%.4f night=%.3f\n",
		c.valid, c.valid ? c.resolution[c.current] : 0, c.current, c.slice, c.frames,
		c.frame.vecSunColor.x, c.frame.vecSunColor.y, c.frame.vecSunColor.z, c.frame.vecSkyZenith.x,
		c.frame.vecSkyZenith.y, c.frame.vecSkyZenith.z, c.frame.vecSkyHorizon.x, c.frame.vecSkyHorizon.y,
		c.frame.vecSkyHorizon.z, c.frame.vecSkyLightDir.z, c.frame.vecWind.x, c.frame.vecWind.y,
		c.frame.vecCloudParams1.w, c.frame.vecCloudParams0.x, c.frame.vecSkyZenith.w, c.frame.vecSunColor.w );
}

void WeatherRender_Clouds( const CViewSetup &view, bool bProjectSky, int interval )
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	const int iQuality = r_weather_clouds.GetInt();
	if ( !pSys->IsActive() || iQuality <= 0 || !g_pMatClouds || s_CloudCache.frame.vecSkyArt.w >= 0.9999f || pSys->GetParams().flCloudCoverage < 0.005f )
	{
		g_bCloudHistoryValid = false;
		WeatherRender_SetCloudTextureValid( false );
		return;
	}

	const int cloudTexW = ( g_tex_CloudRaw.IsValid() && g_tex_CloudRaw->GetActualWidth() > 0 ) ? g_tex_CloudRaw->GetActualWidth() : Max( 2, view.width / g_iCloudDivisor );
	const int cloudTexH = ( g_tex_CloudRaw.IsValid() && g_tex_CloudRaw->GetActualHeight() > 0 ) ? g_tex_CloudRaw->GetActualHeight() : Max( 2, view.height / g_iCloudDivisor );
	const int w = Max( 2, Clamp( view.width / g_iCloudDivisor, 2, cloudTexW ) & ~1 );
	const int h = Max( 2, Clamp( view.height / g_iCloudDivisor, 2, cloudTexH ) & ~1 );
	if ( RenderCloudDome( clamp( iQuality, 1, 3 ), w, h, bProjectSky, interval ) )
	{
		g_bCloudHistoryValid = false;
		WeatherRender_SetCloudTextureValid( bProjectSky );
		return;
	}
	s_CloudCache.valid = false;
	if ( !bProjectSky )
	{
		g_bCloudHistoryValid = false;
		WeatherRender_SetCloudTextureValid( false );
		return;
	}
	const bool bChecker = s_bCloudUseCheckerThisFrame && ( w >= 4 ) && ( h >= 4 )
		&& g_pMatCloudsChecker && !g_pMatCloudsChecker->IsErrorMaterial()
		&& g_pMatCloudResolveChecker && !g_pMatCloudResolveChecker->IsErrorMaterial();
	const int rw = bChecker ? ( w >> 1 ) : w;
	const int rh = bChecker ? ( h >> 1 ) : h;

	CMatRenderContextPtr pRenderContext( materials );

	// 1. jittered raymarch of this frame (top-left W/2 x H/2 sub-viewport when 2x2 checkerboard active -> 4x fewer rays!)
	pRenderContext->PushRenderTargetAndViewport( g_tex_CloudRaw, 0, 0, rw, rh );
	pRenderContext->DrawScreenSpaceRectangle( bChecker ? g_pMatCloudsChecker : g_pMatClouds,
		0, 0, rw, rh,
		0, 0, rw - 1, rh - 1,
		rw, rh );
	pRenderContext->PopRenderTargetAndViewport();

	// 2. temporal resolve: reprojected history clamped to this frame's neighbourhood (full W x H)
	IMaterial *pMatResolve = bChecker ? g_pMatCloudResolveChecker : ( g_pMatCloudResolve ? g_pMatCloudResolve : g_pMatClouds );
	pRenderContext->PushRenderTargetAndViewport( g_tex_Clouds[ g_iCloudCurrent ], 0, 0, w, h );
	pRenderContext->DrawScreenSpaceRectangle( pMatResolve,
		0, 0, w, h,
		0, 0, w - 1, h - 1,
		w, h );
	pRenderContext->PopRenderTargetAndViewport();

	BuildRotationViewProj( view, g_matPrevViewProj );
	g_bHavePrevViewProj = true;

	g_bCloudHistoryValid = true;
	g_iLastCloudDivisor = g_iCloudDivisor;
	g_iLastCloudFrame = gpGlobals->framecount;

	WeatherRender_SetCloudTextureValid( true );
}

// ---------------------------------------------------------------------------
// Pre-lighting G-Buffer Rain Wetness & Puddles Modifier (0 extra VRAM!)
// ---------------------------------------------------------------------------
// Draw directly to the final viewport. Never read the GPU back to the
// game thread or modify the values that are being inspected.
void WeatherRender_SurfaceDebug( const CViewSetup &view )
{
	if ( r_deferred_surface_debug.GetInt() && g_pMatWetGBuf[3] && !g_pMatWetGBuf[3]->IsErrorMaterial() )
		DrawLightPassFullscreen( g_pMatWetGBuf[3], view.width, view.height );
}

void WeatherRender_WetGBuffer( const CViewSetup &view )
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	if ( !pSys->IsActive() || !r_weather_wetness.GetBool() || pSys->GetWetness() <= 0.005f )
		return;

	EnsureWeatherMaterials();
	if ( !g_pMatWetGBuf[0] || !g_pMatWetGBuf[1] || !g_pMatWetGBuf[2] )
		return;

	// _rt_defNormals is 32-bit RGBA8888 (OctNormal.rg, Roughness.b, Meta.a), so prefer idle 32-bit RGBA8888
	// _rt_hl2rpm_post_ldr (with MATERIAL_RT_DEPTH_SHARED) when dimensions match _rt_hl2rpm_scene: halves scratch
	// bandwidth (-24.9 MB/frame at 1080p, exact 8-bit UNORM precision, 0 extra VRAM!).
	// Fallback to _rt_hl2rpm_scene (renderscale < 1.0) or _rt_FullFrameFB (8-bit LDR mode).
	ITexture *pScene = GetDefRT_Scene();
	ITexture *pPostLDR = GetDefRT_PostLDR();
	ITexture *pScratch = NULL;
	if ( pPostLDR && pScene && !pScene->IsError()
		&& pPostLDR->GetActualWidth() == pScene->GetActualWidth()
		&& pPostLDR->GetActualHeight() == pScene->GetActualHeight() )
	{
		pScratch = pPostLDR;
	}
	else if ( pScene && !pScene->IsError() )
	{
		pScratch = pScene;
	}
	else
	{
		pScratch = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET, false );
	}
	if ( !pScratch || pScratch->IsError() )
		return;
	if ( !s_bLoggedWetScratch )
	{
		s_bLoggedWetScratch = true;
		ITexture *pEngineFB = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET, false );
		DevMsg( "[wet_gbuf] scratch=%s fmt=%d size=%dx%d (postLDR=%d ptr=%d pFmt=%d pSize=%dx%d engineFB=%d)\n",
			pScratch->GetName(), (int)pScratch->GetImageFormat(),
			pScratch->GetActualWidth(), pScratch->GetActualHeight(),
			( pScratch == pPostLDR ) ? 1 : 0,
			pPostLDR ? 1 : 0,
			pPostLDR ? (int)pPostLDR->GetImageFormat() : -1,
			pPostLDR ? pPostLDR->GetActualWidth() : 0,
			pPostLDR ? pPostLDR->GetActualHeight() : 0,
			( pEngineFB && !pEngineFB->IsError() ) ? (int)pEngineFB->GetImageFormat() : -1 );
	}
	for ( int i = 1; i <= 2; i++ )
	{
		bool bFound = false;
		IMaterialVar *pVar = g_pMatWetGBuf[i]->FindVar( "$scratchtex", &bFound, false );
		if ( bFound && pVar )
			pVar->SetTextureValue( pScratch );
	}

	CMatRenderContextPtr pRenderContext( materials );

	// Hardware Early-Stencil rejects 100% of open sky pixels across all 3 full-res WetGBuffer passes
	// (_rt_hl2rpm_post_ldr, _rt_hl2rpm_scene, _rt_defNormals, and _rt_defAlbedo all share the main D24S8 surface).
	const bool bStencilSkySkip = ( CurrentViewID() == VIEW_MAIN && ( pScratch == pPostLDR || pScratch == pScene ) );
	if ( bStencilSkySkip )
	{
		pRenderContext->SetStencilEnable( true );
		pRenderContext->SetStencilFailOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilZFailOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilPassOperation( STENCILOPERATION_KEEP );
		pRenderContext->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
		pRenderContext->SetStencilReferenceValue( 1 );
		pRenderContext->SetStencilTestMask( 0x01 );
		pRenderContext->SetStencilWriteMask( 0x00 );
	}

	// Pass 0: compute modified (OctNormal.rg, Roughness.b, srgbAlbedoDarken.a) into scratch RT
	pRenderContext->PushRenderTargetAndViewport( pScratch, 0, 0, view.width, view.height );
	DrawLightPassFullscreen( g_pMatWetGBuf[0], view.width, view.height );
	pRenderContext->PopRenderTargetAndViewport();

	// Pass 1: copy .rgb -> _rt_defNormals.rgb (EnableAlphaWrites(false) preserves ShadingModel+Flags!)
	pRenderContext->PushRenderTargetAndViewport( GetDefRT_Normals(), 0, 0, view.width, view.height );
	DrawLightPassFullscreen( g_pMatWetGBuf[1], view.width, view.height );
	pRenderContext->PopRenderTargetAndViewport();

	// Pass 2: multiply porosity darkening into _rt_defAlbedo.rgb (preserves Material AO!)
	pRenderContext->PushRenderTargetAndViewport( GetDefRT_Albedo(), 0, 0, view.width, view.height );
	DrawLightPassFullscreen( g_pMatWetGBuf[2], view.width, view.height );
	pRenderContext->PopRenderTargetAndViewport();

	if ( bStencilSkySkip )
		pRenderContext->SetStencilEnable( false );
}

// ---------------------------------------------------------------------------
// Phase 3: Shared Half-Res Conservative Min-Non-Sky Depth Pyramid Atlas
// ---------------------------------------------------------------------------
void DeferredBuildDepthPyramid( const CViewSetup &view )
{
	EnsurePhase3Materials();

	ITexture *pDepthFull = GetDefRT_Depth();
	ITexture *pDepthMip = GetDefRT_DepthMip();
	ITexture *pDepthQ = GetDefRT_DepthQuarter();
	if ( !pDepthFull || !pDepthMip || !pDepthQ || pDepthMip->IsError() || pDepthQ->IsError() )
		return;
	if ( !g_pMatDepthMip[0] || !g_pMatDepthMip[1] || !g_pMatDepthMip[2] || !g_pMatDepthMip[3] )
		return;

	int wHalf = 0, hHalf = 0, atlasW = 0, atlasH = 0;
	GetDefRT_DepthMipLayout( wHalf, hHalf, atlasW, atlasH );
	if ( wHalf < 4 || hHalf < 4 || atlasW < 6 )
		return;

	const int wQ = Max( 1, wHalf / 2 );
	const int hQ = Max( 1, hHalf / 2 );
	const int wE = Max( 1, wQ / 2 );
	const int hE = Max( 1, hQ / 2 );
	const int fullW = Max( pDepthFull->GetActualWidth(), 1 );
	const int fullH = Max( pDepthFull->GetActualHeight(), 1 );

	CMatRenderContextPtr pRenderContext( materials );

	// Pass 0: Full-Res _rt_defProjDepth -> Mip 1 [0, 0, wHalf, hHalf]
	pRenderContext->PushRenderTargetAndViewport( pDepthMip, 0, 0, wHalf, hHalf );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatDepthMip[0],
		0, 0, wHalf, hHalf,
		0, 0, view.width - 1, view.height - 1,
		fullW, fullH );
	pRenderContext->PopRenderTargetAndViewport();

	// Pass 1: Mip 1 [0, 0, wHalf, hHalf] -> _rt_hl2rpm_depth_q [0, 0, wQ, hQ] (zero D3D9 read/write hazard)
	pRenderContext->PushRenderTargetAndViewport( pDepthQ, 0, 0, wQ, hQ );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatDepthMip[1],
		0, 0, wQ, hQ,
		0, 0, wHalf - 1, hHalf - 1,
		atlasW, atlasH );
	pRenderContext->PopRenderTargetAndViewport();

	// Pass 2: _rt_hl2rpm_depth_q -> Mip 2 [wHalf, 0, wQ, hQ]
	const int qTexW = Max( pDepthQ->GetActualWidth(), 1 );
	const int qTexH = Max( pDepthQ->GetActualHeight(), 1 );
	pRenderContext->PushRenderTargetAndViewport( pDepthMip, wHalf, 0, wQ, hQ );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatDepthMip[2],
		0, 0, wQ, hQ,
		0, 0, wQ - 1, hQ - 1,
		qTexW, qTexH );
	pRenderContext->PopRenderTargetAndViewport();

	// Pass 3: _rt_hl2rpm_depth_q -> Mip 3 [wHalf, hQ, wE, hE]
	pRenderContext->PushRenderTargetAndViewport( pDepthMip, wHalf, hQ, wE, hE );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatDepthMip[3],
		0, 0, wE, hE,
		0, 0, wQ - 1, hQ - 1,
		qTexW, qTexH );
	pRenderContext->PopRenderTargetAndViewport();
}

// ---------------------------------------------------------------------------
// Phase 3: Dynamic Prefiltered Sky IBL (256x128 RGBA16F 5-Level Octahedral Atlas)
// ---------------------------------------------------------------------------
void DeferredUpdateSkyIBL()
{
	EnsurePhase3Materials();

	ITexture *pSrc = GetDefRT_SkyIBLSrc();
	ITexture *pAtlas = GetDefRT_SkyIBL();
	if ( !pSrc || !pAtlas || pSrc->IsError() || pAtlas->IsError() )
		return;
	for ( int i = 0; i < 5; i++ )
	{
		if ( !g_pMatSkyIBL[i] )
			return;
	}

	C_WeatherSystem *pSys = GetWeatherSystem();
	const bool bWeather = pSys && pSys->IsActive();
	const float flCov = bWeather ? pSys->GetParams().flCloudCoverage : 0.0f;
	const float flDark = bWeather ? pSys->GetParams().flCloudDarkness : 0.0f;
	const float flFog = bWeather ? pSys->GetParams().flFogDensity : 0.0f;
	const float flSkyBright = bWeather ? pSys->GetParams().flSkyBrightness : 1.0f;
	const float flSkyDesat = bWeather ? pSys->GetParams().flSkyDesaturation : 0.0f;
	const float flNight = bWeather ? pSys->GetNightFactor() : 0.0f;
	const Vector curSun = s_vecSkyLightDir.AsVector3D();
	const Vector curDiff = s_vecSkyLightDiff.AsVector3D();

	static bool s_bInit = false;
	static Vector s_prevSun( 0, 0, 1 );
	static Vector s_prevDiff( 0, 0, 0 );
	static float s_prevCov = -1.0f;
	static float s_prevDark = -1.0f;
	static float s_prevFog = -1.0f;
	static float s_prevSkyBright = -1.0f;
	static float s_prevSkyDesat = -1.0f;
	static float s_prevNight = -1.0f;
	static int s_iFollowUp = 0;

	if ( g_bForceSkyIBLRebuild )
	{
		g_bForceSkyIBLRebuild = false;
		s_bInit = false;
	}

	const bool bChanged = !s_bInit
		|| DotProduct( curSun, s_prevSun ) < 0.99999f
		|| ( curDiff - s_prevDiff ).LengthSqr() > 1e-4f
		|| fabsf( flCov - s_prevCov ) > 0.005f
		|| fabsf( flDark - s_prevDark ) > 0.01f
		|| fabsf( flFog - s_prevFog ) > 0.005f
		|| fabsf( flSkyBright - s_prevSkyBright ) > 0.01f
		|| fabsf( flSkyDesat - s_prevSkyDesat ) > 0.01f
		|| fabsf( flNight - s_prevNight ) > 0.01f;

	if ( bChanged )
		s_iFollowUp = 4; // catches queued SkyView LUT & weather constant updates cleanly

	const bool bPeriodic = ( ( gpGlobals->framecount & 15 ) == 0 );
	if ( s_iFollowUp <= 0 && !bPeriodic )
		return;

	if ( s_iFollowUp > 0 )
		s_iFollowUp--;

	s_bInit = true;
	s_prevSun = curSun;
	s_prevDiff = curDiff;
	s_prevCov = flCov;
	s_prevDark = flDark;
	s_prevFog = flFog;
	s_prevSkyBright = flSkyBright;
	s_prevSkyDesat = flSkyDesat;
	s_prevNight = flNight;

	CMatRenderContextPtr pRenderContext( materials );

	// 1. Sharp octahedral Sky+Clouds+Ground -> _rt_hl2rpm_sky_ibl_src (128x128), then copy directly
	//    to Tile 0 (0, 0, 128, 128) in _rt_hl2rpm_sky_ibl instead of running g_pMatSkyIBL[0] twice!
	Rect_t rcTile0 = { 0, 0, 128, 128 };
	pRenderContext->PushRenderTargetAndViewport( pSrc, 0, 0, 128, 128 );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatSkyIBL[0], 0, 0, 128, 128, 0, 0, 127, 127, 128, 128 );
	pRenderContext->CopyRenderTargetToTextureEx( pAtlas, 0, &rcTile0, &rcTile0 );
	pRenderContext->PopRenderTargetAndViewport();

	// 3. Tiles 1..4 (GGX rough 0.25/0.50/0.75 + Diffuse Irradiance): 64x64 each
	static const int s_tileX[4] = { 128, 192, 128, 192 };
	static const int s_tileY[4] = {   0,   0,  64,  64 };
	for ( int lvl = 1; lvl <= 4; lvl++ )
	{
		pRenderContext->PushRenderTargetAndViewport( pAtlas, s_tileX[lvl - 1], s_tileY[lvl - 1], 64, 64 );
		pRenderContext->DrawScreenSpaceRectangle( g_pMatSkyIBL[lvl], 0, 0, 64, 64, 0, 0, 63, 63, 64, 64 );
		pRenderContext->PopRenderTargetAndViewport();
	}
}

// ---------------------------------------------------------------------------
// Real-Time 360° Camera Environment Probe -> 5-Level GGX Octahedral IBL Atlas
// Composites the 6 captured world faces over live Hillaire SkyView and GGX-prefilters
// all roughness levels so off-screen walls/rooms/props reflect cleanly without env_cubemap!
// ---------------------------------------------------------------------------
void DeferredUpdateEnvProbeIBL()
{
	EnsurePhase3Materials();

	ITexture *pFaces = GetDefRT_EnvFaces();
	ITexture *pSrc = GetDefRT_EnvIBLSrc();
	ITexture *pAtlas = GetDefRT_EnvIBL();
	if ( !pFaces || !pSrc || !pAtlas || pFaces->IsError() || pSrc->IsError() || pAtlas->IsError() )
		return;
	if ( !g_pMatEnvProbeIBL[0] || !g_pMatEnvProbeIBL[1] || !g_pMatEnvProbeIBL[2] || !g_pMatEnvProbeIBL[3] || !g_pMatEnvProbeIBL[4] )
		return;

	CMatRenderContextPtr pRenderContext( materials );

	// 1. Sharp octahedral composite (6 scene faces over live SkyView) -> _rt_hl2rpm_env_ibl_src (128x128),
	//    then blit directly to Tile 0 (0, 0, 128, 128) instead of evaluating g_pMatEnvProbeIBL[0] twice!
	Rect_t rcTile0 = { 0, 0, 128, 128 };
	pRenderContext->PushRenderTargetAndViewport( pSrc, 0, 0, 128, 128 );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatEnvProbeIBL[0], 0, 0, 128, 128, 0, 0, 127, 127, 128, 128 );
	pRenderContext->CopyRenderTargetToTextureEx( pAtlas, 0, &rcTile0, &rcTile0 );
	pRenderContext->PopRenderTargetAndViewport();

	// 3. Tiles 1..4 (GGX rough 0.18 / 0.44 / 0.74 + ultra-soft 1.0): 64x64 each
	static const int s_tileX[4] = { 128, 192, 128, 192 };
	static const int s_tileY[4] = {   0,   0,  64,  64 };
	for ( int lvl = 1; lvl <= 4; lvl++ )
	{
		pRenderContext->PushRenderTargetAndViewport( pAtlas, s_tileX[lvl - 1], s_tileY[lvl - 1], 64, 64 );
		pRenderContext->DrawScreenSpaceRectangle( g_pMatEnvProbeIBL[lvl], 0, 0, 64, 64, 0, 0, 63, 63, 64, 64 );
		pRenderContext->PopRenderTargetAndViewport();
	}
}

// ---------------------------------------------------------------------------
// Phase 3: Unified Full-Deferred Specular IBL + Local Cubemap + 2-Tier SSR
//          (Runs on EVERY main view, independent of weather & underwater state!)
// ---------------------------------------------------------------------------
void DeferredRenderIBLSSR( const CViewSetup &view, bool bFuseFog, bool bUseSceneHalf )
{
	EnsurePhase3Materials();
	if ( !g_pMatIBLSSR[0] || !g_pMatIBLSSR[1] || !g_pMatIBLSSR[2] )
		return;

	static ConVarRef r_deferred_reflections( "r_deferred_reflections" );
	const bool bSSR = ( !r_deferred_reflections.IsValid() || r_deferred_reflections.GetBool() )
		&& r_weather_ssr.GetInt() > 0 && CurrentViewID() == VIEW_MAIN;

	ITexture *pSceneHalf = bUseSceneHalf ? GetDefRT_SceneHalf() : NULL;
	const bool bHalfOk = ( pSceneHalf != NULL && !pSceneHalf->IsError()
		&& g_pMatIBLSSR0Half && !g_pMatIBLSSR0Half->IsErrorMaterial() );

	CMatRenderContextPtr pRenderContext( materials );
	int iSSRSteps = 0;
	ITexture *pSavedCopy = NULL;
	ITexture *pFB = NULL;

	if ( bSSR )
	{
		ITexture *pCurRT = pRenderContext->GetRenderTarget();
		const bool bSceneRT = ( pCurRT == GetDefRT_Scene() );
		pFB = bSceneRT ? ( bHalfOk ? pSceneHalf : GetDefRT_SceneCopy() ) : NULL;
		if ( !pFB || pFB->IsError() )
			pFB = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET );
		if ( pFB && !pFB->IsError() )
		{
			// PerformLighting ALREADY updated _rt_hl2rpm_scene_half (or _rt_hl2rpm_scenecopy when
			// r_deferred_scene_half == 0) on VIEW_MAIN, and SSGI Apply is fused into Pass 2 below.
			static ConVarRef building_cubemaps( "building_cubemaps" );
			const bool bAlreadyCopied = bSceneRT
				&& ( pFB == pSceneHalf || pFB == GetDefRT_SceneCopy() )
				&& ( !building_cubemaps.IsValid() || !building_cubemaps.GetBool() );
			if ( !bAlreadyCopied )
			{
				Rect_t rect;
				rect.x = view.x;
				rect.y = view.y;
				rect.width = view.width;
				rect.height = view.height;
				pRenderContext->CopyRenderTargetToTextureEx( pFB, 0, &rect, &rect );
			}
			iSSRSteps = ( r_weather_ssr.GetInt() >= 2 ) ? 22 : 16;
		}
	}

	pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_HL2RPM_SSR, iSSRSteps );

	C_WeatherSystem *pWSys = GetWeatherSystem();
	const bool bDryScene = !( pWSys && pWSys->IsActive() && pWSys->GetWetness() > 0.005f );
	const bool bUseOccCull = ( iSSRSteps > 0 ) && bDryScene && r_weather_ssr_occ_cull.GetBool();
	if ( bUseOccCull )
	{
		const int iCurFrame = gpGlobals->framecount;
		for ( int q = 0; q < kNumSSROccQueries; q++ )
		{
			if ( !g_bSSROccInFlight[q] || g_hSSROccQuery[q] == INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
				continue;
			const int iAge = iCurFrame - g_iSSROccFrame[q];
			if ( iAge < 0 || iAge > 32 )
			{
				g_bSSROccInFlight[q] = false;
				g_iSSRLastPixels = -1;
				continue;
			}
			if ( iAge >= 2 )
			{
				const int nPx = pRenderContext->OcclusionQuery_GetNumPixelsRendered( g_hSSROccQuery[q] );
				if ( nPx >= 0 )
				{
					g_iSSRLastPixels = nPx;
					g_bSSROccInFlight[q] = false;
				}
			}
		}
	}
	else
	{
		g_iSSRLastPixels = -1;
	}
	const bool bSkipBlurAndResolveSSR = bUseOccCull && ( g_iSSRLastPixels == 0 );

	if ( iSSRSteps > 0 )
	{
		pSavedCopy = pRenderContext->GetFrameBufferCopyTexture( 0 );
		pRenderContext->SetFrameBufferCopyTexture( pFB, 0 );

		// Pass 0 & 1: Half-Res Glossy Depth-Pyramid SSR + Roughness/Depth/Normal Bilateral Blur.
		// Fast-clear both half-res RTs to (0,0,0,0) so hl2rpm_mirror_ps30 can clip(-1) matte pixels cleanly!
		ITexture *pSSR = GetDefRT_SSR();
		ITexture *pSSRBlur = GetDefRT_SSRBlur();
		int wHalf = 0, hHalf = 0, atlasW = 0, atlasH = 0;
		GetDefRT_DepthMipLayout( wHalf, hHalf, atlasW, atlasH );
		if ( pSSR && pSSRBlur && !pSSR->IsError() && !pSSRBlur->IsError() )
		{
			const int ssrW = Min( wHalf, Min( pSSR->GetActualWidth(), pSSRBlur->GetActualWidth() ) );
			const int ssrH = Min( hHalf, Min( pSSR->GetActualHeight(), pSSRBlur->GetActualHeight() ) );
			if ( ssrW >= 4 && ssrH >= 4 )
			{
				int iQuerySlot = -1;
				if ( bUseOccCull )
				{
					for ( int q = 0; q < kNumSSROccQueries; q++ )
					{
						if ( !g_bSSROccInFlight[q] )
						{
							if ( g_hSSROccQuery[q] == INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
								g_hSSROccQuery[q] = pRenderContext->CreateOcclusionQueryObject();
							if ( g_hSSROccQuery[q] != INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
								iQuerySlot = q;
							break;
						}
					}
				}
				{
					GPUPROF_SCOPE( "ssr_trace" );
					pRenderContext->PushRenderTargetAndViewport( pSSR, 0, 0, ssrW, ssrH );
					pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
					pRenderContext->ClearBuffers( true, false, false );
					if ( iQuerySlot >= 0 )
						pRenderContext->BeginOcclusionQueryDrawing( g_hSSROccQuery[iQuerySlot] );
					DrawLightPassFullscreen( bHalfOk ? g_pMatIBLSSR0Half : g_pMatIBLSSR[0], ssrW, ssrH );
					if ( iQuerySlot >= 0 )
					{
						pRenderContext->EndOcclusionQueryDrawing( g_hSSROccQuery[iQuerySlot] );
						g_iSSROccFrame[iQuerySlot] = gpGlobals->framecount;
						g_bSSROccInFlight[iQuerySlot] = true;
					}
					pRenderContext->PopRenderTargetAndViewport();
				}

				if ( !bSkipBlurAndResolveSSR )
				{
					GPUPROF_SCOPE( "ssr_blur" );
					pRenderContext->PushRenderTargetAndViewport( pSSRBlur, 0, 0, ssrW, ssrH );
					pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
					pRenderContext->ClearBuffers( true, false, false );
					DrawLightPassFullscreen( g_pMatIBLSSR[1], ssrW, ssrH );
					pRenderContext->PopRenderTargetAndViewport();
				}
				pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
			}
		}
	}

	// Pass 2: Full-Res Unified Specular IBL + Local Cubemap + 2-Tier SSR + Fused SSGI (+ optional Fused Weather Fog!)
	// Hardware Early-Stencil rejects 100% of open sky pixels on VIEW_MAIN!
	{
		GPUPROF_SCOPE( "ibl_resolve" );
		const int iHalfIdx = bHalfOk ? 1 : 0;
		const int iFogIdx = ( bFuseFog && WeatherRender_CanFusePostOpaque() ) ? 1 : 0;
		IMaterial *pMatResolve = ( bSkipBlurAndResolveSSR && g_pMatIBLSSR2NoSSR[iFogIdx] && !g_pMatIBLSSR2NoSSR[iFogIdx]->IsErrorMaterial() )
			? g_pMatIBLSSR2NoSSR[iFogIdx]
			: g_pMatIBLSSR2[iHalfIdx][iFogIdx];
		if ( !pMatResolve || pMatResolve->IsErrorMaterial() )
			pMatResolve = g_pMatIBLSSR[2];

		const bool bStencilSkySkip = ( CurrentViewID() == VIEW_MAIN );
		if ( bStencilSkySkip )
		{
			pRenderContext->SetStencilEnable( true );
			pRenderContext->SetStencilFailOperation( STENCILOPERATION_KEEP );
			pRenderContext->SetStencilZFailOperation( STENCILOPERATION_KEEP );
			pRenderContext->SetStencilPassOperation( STENCILOPERATION_KEEP );
			pRenderContext->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
			pRenderContext->SetStencilReferenceValue( 1 );
			pRenderContext->SetStencilTestMask( 0x01 );
			pRenderContext->SetStencilWriteMask( 0x00 );
		}
		DrawLightPassFullscreen( pMatResolve, view.width, view.height );
		if ( bStencilSkySkip )
			pRenderContext->SetStencilEnable( false );
	}

	if ( iSSRSteps > 0 )
		pRenderContext->SetFrameBufferCopyTexture( pSavedCopy, 0 );
	pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_HL2RPM_SSR, 0 );
}

bool WeatherRender_UsesMapFog()
{
	// Authored camera rooms can use black or deliberately disabled fog.
	// Outdoor atmospheric scattering would turn their black matte grey.
	if ( g_pIntroData )
		return true;
	static ConVarRef overrideFog( "fog_override" );
	if ( overrideFog.IsValid() && overrideFog.GetBool() )
		return true;
	const int mode = r_deferred_map_fog.GetInt();
	if ( mode != 1 )
		return mode == 2;
	if ( !GetWeatherSystem()->IsActive() )
		return true;

	// Maps can drive a short fog bank directly with trigger inputs. A
	// func_water_analog moves independently of the BSP water leaves. Its
	// immersion fog can also start before the player is entirely wet or
	// persist until the exit trigger fires. Obey the active fog controller,
	// not the water level. This also keeps scripted teleport effects intact.
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	const fogparams_t *fog = player ? player->GetFogParams() : NULL;
	return fog && fog->enable && fog->maxdensity > 0.0f && fog->start <= 32.0f
		&& fog->end > fog->start && fog->end <= 1024.0f;
}

// The effects of fog controllers are not part of a regular weather preset.
// In particular, sky_ep01_citadel_int shuts weather down completely.
static void RenderDeferredMapFog( const CViewSetup &view )
{
	DeferredMapFog_t fog;
	if ( !ReadDeferredMapFog( fog ) )
		return;
	if ( !g_pMatMapFog )
	{
		KeyValues *kv = new KeyValues( "WEATHER_POST" );
		kv->SetInt( "$mapfog", 1 );
		g_pMatMapFog = materials->CreateMaterial( "__hl2rpm_map_fog", kv );
		if ( g_pMatMapFog )
		{
			g_pMatMapFog->IncrementReferenceCount();
			g_pMatMapFog->Refresh();
		}
	}
	if ( !g_pMatMapFog || g_pMatMapFog->IsErrorMaterial() )
		return;
	GPUPROF_SCOPE( "map_fog" );
	const float gain = r_deferred_map_fog_gain.GetFloat();
	for ( int i = 0; i < 3; ++i )
	{
		fog.color[i] *= gain;
		fog.sky[i] *= gain;
	}
	g_pMatMapFog->FindVar( "$mapcolor", NULL )->SetVecValue( fog.color, 4 );
	g_pMatMapFog->FindVar( "$mapsky", NULL )->SetVecValue( fog.sky, 4 );
	g_pMatMapFog->FindVar( "$mapspans", NULL )->SetVecValue( fog.spans, 4 );
	DrawLightPassFullscreen( g_pMatMapFog, view.width, view.height );
}

bool WeatherRender_CanFusePostOpaque()
{
	if ( WeatherRender_UsesMapFog() )
		return false;
	// The reflection resolve has no spare sampler for a roof-height
	// field. Near doorways use the dedicated pass on the same frame.
	if ( DeferredGI_GetCameraSky() < 0.565f )
		return false;
	C_WeatherSystem *pSys = GetWeatherSystem();
	if ( !pSys || !pSys->IsActive() )
		return false;
	if ( r_weather_debug_view.GetInt() != 0 )
		return false;
	const WeatherParams_t &p = pSys->GetParams();
	return r_weather_fog.GetBool() && ( p.flFogDensity > 0.001f || s_flWeatherAerialDensity > 0.001f );
}

// ---------------------------------------------------------------------------
// Height fog & aerial perspective, applied to the lit opaque scene
// ---------------------------------------------------------------------------
// High-overdraw smoke asks for the grid for the next view. Only the
// demand signal survives a frame, never the contents of the texture.
static ConVar r_deferred_particle_air( "r_deferred_particle_air", "1", FCVAR_CHEAT,
	"Atmospheric evaluation for smoke: 0 exact per fragment, 1 adaptive, 2 force grid", true, 0, true, 2 );

void WeatherRender_NotifySmoke()
{
	s_nDenseSmokeFrame = gpGlobals->framecount;
}

bool WeatherRender_ParticleAir( const CViewSetup &view )
{
	const int age = gpGlobals->framecount - s_nDenseSmokeFrame;
	const int policy = r_deferred_particle_air.GetInt();
	if ( !policy || ( policy == 1 && ( age < 0 || age > 2 ) ) || CurrentViewID() != VIEW_MAIN
		|| view.m_bOrtho || !GetWeatherSystem()->IsActive() || !r_weather_fog.GetBool()
		|| WeatherRender_UsesMapFog() || r_weather_debug_view.GetInt()
		|| !s_pParticleAir || s_pParticleAir->IsErrorMaterial() )
		return false;
	ITexture *grid = s_ParticleAir;
	if ( !grid || grid->IsError() || grid->GetActualWidth() != MERIDIAN_AIR_WIDTH
		|| grid->GetActualHeight() != MERIDIAN_AIR_HEIGHT )
		return false;

	GPUPROF_SCOPE( "particle_air" );
	CMatRenderContextPtr rc( materials );
	rc->PushRenderTargetAndViewport( grid, 0, 0, MERIDIAN_AIR_WIDTH, MERIDIAN_AIR_HEIGHT );
	DrawLightPassFullscreen( s_pParticleAir, MERIDIAN_AIR_WIDTH, MERIDIAN_AIR_HEIGHT );
	rc->PopRenderTargetAndViewport();
	return true;
}

void WeatherRender_PostOpaque( const CViewSetup &view )
{
	if ( WeatherRender_UsesMapFog() && r_weather_debug_view.GetInt() == 0 )
	{
		RenderDeferredMapFog( view );
		return;
	}
	C_WeatherSystem *pSys = GetWeatherSystem();
	if ( !pSys->IsActive() || !g_pMatPost )
		return;

	const WeatherParams_t &p = pSys->GetParams();
	const bool bFog = r_weather_fog.GetBool() && ( p.flFogDensity > 0.001f || s_flWeatherAerialDensity > 0.001f );
	const bool bDebug = r_weather_debug_view.GetInt() != 0;
	if ( !bFog && !bDebug )
		return;

	GPUPROF_SCOPE( "weather_fog" );
	const bool bStencilSkySkip = ( CurrentViewID() == VIEW_MAIN && !bDebug );
	if ( bStencilSkySkip )
	{
		CMatRenderContextPtr pRC( materials );
		pRC->SetStencilEnable( true );
		pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
		pRC->SetStencilReferenceValue( 1 );
		pRC->SetStencilTestMask( 0x01 );
		pRC->SetStencilWriteMask( 0x00 );
	}
	DrawLightPassFullscreen( g_pMatPost, view.width, view.height );
	if ( bStencilSkySkip )
	{
		CMatRenderContextPtr pRC( materials );
		pRC->SetStencilEnable( false );
	}
}

// ---------------------------------------------------------------------------
// Rain: a static mesh of drop quads, animated entirely in the vertex shader.
// ---------------------------------------------------------------------------
#define RAIN_MAX_DROPS 16000

static IMesh *g_pRainMesh = NULL;

static void BuildRainMesh()
{
	if ( g_pRainMesh || !g_pMatRain )
		return;

	RPM_CRUMB( "weather: build rain mesh" );
	CMatRenderContextPtr pRenderContext( materials );
	const VertexFormat_t fmt = VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ) | VERTEX_TEXCOORD_SIZE( 1, 4 );
	g_pRainMesh = pRenderContext->CreateStaticMesh( fmt, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_OTHER, g_pMatRain );
	if ( !g_pRainMesh )
		return;

	CMeshBuilder meshBuilder;
	meshBuilder.Begin( g_pRainMesh, MATERIAL_QUADS, RAIN_MAX_DROPS );

	static const float s_flCorners[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
	// Isolate precipitation from gameplay RNG and keep it stable across
	// render target recreation (video settings, device reset).
	CUniformRandomStream drops;
	drops.SetSeed( 17431 );
	for ( int i = 0; i < RAIN_MAX_DROPS; i++ )
	{
		// position in the unit box, plus per-drop random values
		const Vector vecSeed( drops.RandomFloat( 0, 1 ), drops.RandomFloat( 0, 1 ), drops.RandomFloat( 0, 1 ) );
		const float flOrder = ( i + 0.5f ) / RAIN_MAX_DROPS;	// drops are enabled in order as rain increases
		const float flSize = drops.RandomFloat( 0.75f, 1.25f );
		// Multiples of 1/32 make wrapping at 32 volumes exact for every drop.
		const float flSpeed = drops.RandomInt( 27, 37 ) * ( 1.0f / 32.0f );
		const float flBright = drops.RandomFloat( 0.6f, 1.0f );

		for ( int c = 0; c < 4; c++ )
		{
			meshBuilder.Position3fv( vecSeed.Base() );
			meshBuilder.TexCoord2f( 0, s_flCorners[c][0], s_flCorners[c][1] );
			meshBuilder.TexCoord4f( 1, flOrder, flSize, flSpeed, flBright );
			meshBuilder.AdvanceVertex();
		}
	}

	meshBuilder.End();
}

static void DestroyRainMesh()
{
	if ( g_pRainMesh )
	{
		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->DestroyStaticMesh( g_pRainMesh );
		g_pRainMesh = NULL;
	}
}

// The first wet draw and the 64k-vertex upload used to stall the
// first rainstorm. Submit one clipped quad and a tiny wet pass while the
// first view is being prepared. None of the live G-buffer targets are
// modified. Weather constants and the rain projection have already arrived.
static bool s_bRainReady = false;
void WeatherRender_PrepareRain()
{
	if ( s_bRainReady || !GetWeatherSystem()->IsActive() || !g_pMatRain || !g_pMatWetGBuf[0] )
		return;
	ITexture *scratch = GetDefRT_PostLDR();
	if ( !scratch || scratch->IsError() || scratch->GetActualWidth() < 8 || scratch->GetActualHeight() < 8 )
		return;
	s_bRainReady = true;
	const bool meshRain = UseRainMesh();
	if ( meshRain )
		BuildRainMesh();
	CMatRenderContextPtr rc( materials );
	rc->PushRenderTargetAndViewport( scratch, 0, 0, 8, 8 );
	if ( r_weather_wetness.GetBool() )
		DrawLightPassFullscreen( g_pMatWetGBuf[0], 8, 8 );
	if ( meshRain && g_pRainMesh )
	{
		rc->MatrixMode( MATERIAL_MODEL );
		rc->PushMatrix();
		rc->LoadIdentity();
		rc->Bind( g_pMatRain );
		g_pRainMesh->Draw( 0, 6 );
		// Precache both the hardware-depth path and the display-size
		// pass here. A switch to TAA during a storm should not compile it.
		if ( !IsErrorMaterial( s_pRainResolved ) && GetDefRT_Depth() && !GetDefRT_Depth()->IsError() )
		{
			rc->Bind( s_pRainResolved );
			g_pRainMesh->Draw( 0, 6 );
		}
		rc->PopMatrix();
	}
	rc->PopRenderTargetAndViewport();
}

static ConVar r_weather_rain_resolved( "r_weather_rain_resolved", "1", FCVAR_CHEAT, "Keep moving drops out of temporal history" );

bool WeatherRender_DeferRain()
{
	return r_weather_rain_resolved.GetBool() && WeatherRender_WantsRain() && g_bRainMapValid &&
		!IsErrorMaterial( s_pRainResolved ) && GetDefRT_Depth() && !GetDefRT_Depth()->IsError();
}

void WeatherRender_Rain( bool resolved )
{
	if ( !WeatherRender_WantsRain() || !g_pMatRain )
		return;

	if ( !g_bRainMapValid )
		return;
	const float fraction = RainMeshFraction( GetWeatherSystem()->GetParams().flRain );
	const int dropCount = (int)( RAIN_MAX_DROPS * fraction + 0.5f );
	if ( !dropCount )
		return;

	BuildRainMesh();
	if ( !g_pRainMesh )
		return;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();
	pRenderContext->LoadIdentity();

	pRenderContext->Bind( resolved ? s_pRainResolved : g_pMatRain );
	// Sorted by flOrder. Don't submit thousands of hidden quads in drizzle.
	g_pRainMesh->Draw( 0, dropCount * 6 );

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();
}

// ---------------------------------------------------------------------------
// Lightning channel: a branching bolt drawn far away in the strike direction,
// sized so that it spans from the horizon to the cloud base as seen from the
// camera. Depth tested: buildings and terrain hide its lower part.
// ---------------------------------------------------------------------------
static IMaterial *g_pMatLightning = NULL;
static IMaterial *g_pMatLightningFPlus = NULL;

struct BoltSegment_t
{
	Vector a, b;		// in bolt space: z up (0 ground .. 1 cloud base), x sideways, y depth; units of height
	float flWidthA, flWidthB;
	float flBrightA, flBrightB;
};
static CUtlVector<BoltSegment_t> s_BoltSegments;
static int s_iBoltSeed = 0;

static void BoltPath( CUniformRandomStream &rng, const Vector &a, const Vector &b, float flRough, int nLevels, CUtlVector<Vector> &pts )
{
	pts.RemoveAll();
	pts.AddToTail( a );
	pts.AddToTail( b );
	CUtlVector<Vector> next;
	for ( int lvl = 0; lvl < nLevels; lvl++ )
	{
		next.RemoveAll();
		for ( int i = 0; i < pts.Count() - 1; i++ )
		{
			const Vector &p0 = pts[i];
			const Vector &p1 = pts[i + 1];
			const float flLen = ( p1 - p0 ).Length();
			Vector mid = ( p0 + p1 ) * 0.5f;
			mid.x += rng.RandomFloat( -1.0f, 1.0f ) * flLen * flRough;
			mid.y += rng.RandomFloat( -1.0f, 1.0f ) * flLen * flRough * 0.5f;
			mid.z += rng.RandomFloat( -0.25f, 0.25f ) * flLen * flRough;
			next.AddToTail( p0 );
			next.AddToTail( mid );
		}
		next.AddToTail( pts.Tail() );
		pts.Swap( next );
	}
}

static void BoltAddPath( const CUtlVector<Vector> &pts, float flWidth0, float flWidth1, float flBright0, float flBright1 )
{
	const int n = pts.Count() - 1;
	for ( int i = 0; i < n; i++ )
	{
		const float t0 = i / (float)n;
		const float t1 = ( i + 1 ) / (float)n;
		BoltSegment_t &seg = s_BoltSegments[ s_BoltSegments.AddToTail() ];
		seg.a = pts[i];
		seg.b = pts[i + 1];
		seg.flWidthA = Lerp( t0, flWidth0, flWidth1 );
		seg.flWidthB = Lerp( t1, flWidth0, flWidth1 );
		seg.flBrightA = Lerp( t0, flBright0, flBright1 );
		seg.flBrightB = Lerp( t1, flBright0, flBright1 );
	}
}

static void BuildBoltShape( int iSeed )
{
	if ( iSeed == s_iBoltSeed && s_BoltSegments.Count() )
		return;
	s_iBoltSeed = iSeed;
	s_BoltSegments.RemoveAll();

	CUniformRandomStream rng;
	rng.SetSeed( iSeed );

	// main channel: cloud base to the ground (a little below the horizon)
	CUtlVector<Vector> main;
	const Vector vecTop( 0.0f, 0.0f, 1.0f );
	const Vector vecGround( rng.RandomFloat( -0.25f, 0.25f ), rng.RandomFloat( -0.1f, 0.1f ), -0.04f );
	BoltPath( rng, vecTop, vecGround, 0.22f, 7, main );
	BoltAddPath( main, 1.0f, 1.0f, 1.0f, 1.0f );

	// branches leave the upper part of the channel and die out on the way down
	CUtlVector<Vector> branch, sub;
	const int nBranches = rng.RandomInt( 3, 7 );
	for ( int i = 0; i < nBranches; i++ )
	{
		const int iStart = rng.RandomInt( main.Count() / 20, main.Count() * 7 / 10 );
		const Vector &p = main[iStart];
		const float flSide = rng.RandomFloat( 0.0f, 1.0f ) < 0.5f ? -1.0f : 1.0f;
		const float flLen = rng.RandomFloat( 0.15f, 0.45f ) * Max( p.z, 0.2f );
		const Vector vecEnd = p + Vector( flSide * rng.RandomFloat( 0.3f, 0.9f ) * flLen, rng.RandomFloat( -0.3f, 0.3f ) * flLen, -flLen );
		BoltPath( rng, p, vecEnd, 0.28f, 5, branch );
		const float flBright = rng.RandomFloat( 0.35f, 0.65f );
		BoltAddPath( branch, 0.6f, 0.25f, flBright, flBright * 0.15f );

		if ( rng.RandomFloat( 0.0f, 1.0f ) < 0.5f )
		{
			const Vector &q = branch[ rng.RandomInt( branch.Count() / 4, branch.Count() * 3 / 4 ) ];
			const float flSubLen = flLen * rng.RandomFloat( 0.3f, 0.6f );
			const Vector vecSubEnd = q + Vector( -flSide * rng.RandomFloat( 0.2f, 0.7f ) * flSubLen, 0.0f, -flSubLen );
			BoltPath( rng, q, vecSubEnd, 0.3f, 4, sub );
			BoltAddPath( sub, 0.35f, 0.15f, flBright * 0.5f, 0.0f );
		}
	}
}

void WeatherRender_Lightning( const CViewSetup &view )
{
	LightningBoltInfo_t bolt;
	if ( !GetWeatherSystem()->GetLightningBolt( bolt ) )
		return;

	IMaterial *pLightningMat = NULL;
	if ( ForwardPlus_IsEnabled() )
	{
		if ( !g_pMatLightningFPlus || g_pMatLightningFPlus->IsErrorMaterial() )
		{
			if ( g_pMatLightningFPlus )
			{
				g_pMatLightningFPlus->DecrementReferenceCount();
				g_pMatLightningFPlus = NULL;
			}
			KeyValues *pVMT = new KeyValues( "UnlitGeneric" );
			pVMT->SetString( "$basetexture", "hl2rpm/weather/lightning_glow" );
			pVMT->SetInt( "$additive", 1 );
			pVMT->SetInt( "$vertexcolor", 1 );
			pVMT->SetInt( "$vertexalpha", 1 );
			pVMT->SetInt( "$nocull", 1 );
			pVMT->SetInt( "$nofog", 1 );
			pVMT->SetFloat( "$hdrcolorscale", 8.0f );
			g_pMatLightningFPlus = materials->CreateMaterial( "__fplus_lightning_bolt", pVMT );
			if ( g_pMatLightningFPlus && !g_pMatLightningFPlus->IsErrorMaterial() )
			{
				g_pMatLightningFPlus->IncrementReferenceCount();
				g_pMatLightningFPlus->Refresh();
			}
			else
				g_pMatLightningFPlus = NULL;
		}
		pLightningMat = g_pMatLightningFPlus;
	}
	else
	{
		if ( !g_pMatLightning )
		{
			g_pMatLightning = materials->FindMaterial( "hl2rpm/weather/lightning_bolt", TEXTURE_GROUP_OTHER );
			if ( !g_pMatLightning || g_pMatLightning->IsErrorMaterial() )
			{
				g_pMatLightning = NULL;
				return;
			}
			g_pMatLightning->IncrementReferenceCount();
		}
		pLightningMat = g_pMatLightning;
	}

	if ( !pLightningMat )
		return;

	BuildBoltShape( bolt.iSeed );
	if ( !s_BoltSegments.Count() )
		return;

	// place it far away (in front of the sky, behind almost everything) keeping its angular size
	const float flMaxSafeDist = Max( 256.0f, view.zFar * 0.75f );
	const float flRenderDist = clamp( view.zFar * 0.75f, Min( 3000.0f, flMaxSafeDist ), Min( 20000.0f, flMaxSafeDist ) );
	const float flHeight = flRenderDist * clamp( bolt.flCloudBase / Max( bolt.flDistance, 100.0f ), 0.03f, 1.2f );
	const Vector vecBase = view.origin + bolt.vecDir * flRenderDist;
	const Vector vecUp( 0, 0, 1 );
	Vector vecRight = CrossProduct( bolt.vecDir, vecUp );
	VectorNormalize( vecRight );

	// HL2RPM: Dramatic HDR lightning channel silhouette (3 additive layers + HDR $color2 boost in lightning_bolt.vmt)
	const float flCoreWidth = flRenderDist * clamp( 11.0f / Max( bolt.flDistance, 100.0f ), 0.0018f, 0.0075f );
	const float flBright = clamp( bolt.flBrightness * 2.2f, 0.0f, 1.0f ) * ( 0.55f + 0.45f * bolt.flVisibility );
	const Vector vecOuterColor( 0.32f, 0.42f, 1.00f );
	const Vector vecMidColor( 0.68f, 0.86f, 1.00f );
	const Vector vecCoreColor( 1.00f, 1.00f, 1.00f );

	static ConVarRef cl_weather_debug( "cl_weather_debug" );
	if ( cl_weather_debug.IsValid() && cl_weather_debug.GetBool() )
	{
		Msg( "[lightning] draw: %d segs, dist %.0f units height %.0f width %.1f bright %.2f zfar %.0f\n",
			s_BoltSegments.Count(), flRenderDist, flHeight, flCoreWidth, flBright, view.zFar );
	}

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();
	pRenderContext->LoadIdentity();

	pRenderContext->Bind( pLightningMat );
	IMesh *pMesh = pRenderContext->GetDynamicMesh( true, NULL, NULL, pLightningMat );

	const int nSegs = s_BoltSegments.Count();
	CMeshBuilder mb;
	mb.Begin( pMesh, MATERIAL_QUADS, nSegs * 3 );

	for ( int pass = 0; pass < 3; pass++ )
	{
		// pass 0: wide electric-violet corona, pass 1: mid cyan plasma sheath, pass 2: blazing HDR white core
		const float flWidthScale = ( pass == 0 ) ? 6.5f : ( ( pass == 1 ) ? 2.4f : 1.0f );
		const Vector &vecColor = ( pass == 0 ) ? vecOuterColor : ( ( pass == 1 ) ? vecMidColor : vecCoreColor );
		const float flPassBright = ( pass == 0 ) ? 0.24f : ( ( pass == 1 ) ? 0.58f : 1.0f );

		for ( int i = 0; i < nSegs; i++ )
		{
			const BoltSegment_t &seg = s_BoltSegments[i];
			const Vector a = vecBase + vecRight * ( seg.a.x * flHeight ) + bolt.vecDir * ( seg.a.y * flHeight ) + vecUp * ( seg.a.z * flHeight );
			const Vector b = vecBase + vecRight * ( seg.b.x * flHeight ) + bolt.vecDir * ( seg.b.y * flHeight ) + vecUp * ( seg.b.z * flHeight );

			Vector vecSide = CrossProduct( b - a, view.origin - ( a + b ) * 0.5f );
			if ( VectorNormalize( vecSide ) < 1e-4f )
				continue;

			// the top disappears into the cloud base
			const float flFadeA = clamp( ( 1.0f - seg.a.z ) / 0.18f, 0.0f, 1.0f );
			const float flFadeB = clamp( ( 1.0f - seg.b.z ) / 0.18f, 0.0f, 1.0f );
			const float flA = clamp( seg.flBrightA * flFadeA * flBright * flPassBright, 0.0f, 1.0f );
			const float flB = clamp( seg.flBrightB * flFadeB * flBright * flPassBright, 0.0f, 1.0f );
			const Vector vecSideA = vecSide * ( seg.flWidthA * flCoreWidth * flWidthScale );
			const Vector vecSideB = vecSide * ( seg.flWidthB * flCoreWidth * flWidthScale );

			const unsigned char rA = (unsigned char)( vecColor.x * flA * 255.0f ), gA = (unsigned char)( vecColor.y * flA * 255.0f ), bA = (unsigned char)( vecColor.z * flA * 255.0f );
			const unsigned char rB = (unsigned char)( vecColor.x * flB * 255.0f ), gB = (unsigned char)( vecColor.y * flB * 255.0f ), bB = (unsigned char)( vecColor.z * flB * 255.0f );

			mb.Position3fv( ( a - vecSideA ).Base() );
			mb.Color4ub( rA, gA, bA, 255 );
			mb.TexCoord2f( 0, 0.0f, 0.0f );
			mb.AdvanceVertex();

			mb.Position3fv( ( a + vecSideA ).Base() );
			mb.Color4ub( rA, gA, bA, 255 );
			mb.TexCoord2f( 0, 1.0f, 0.0f );
			mb.AdvanceVertex();

			mb.Position3fv( ( b + vecSideB ).Base() );
			mb.Color4ub( rB, gB, bB, 255 );
			mb.TexCoord2f( 0, 1.0f, 1.0f );
			mb.AdvanceVertex();

			mb.Position3fv( ( b - vecSideB ).Base() );
			mb.Color4ub( rB, gB, bB, 255 );
			mb.TexCoord2f( 0, 0.0f, 1.0f );
			mb.AdvanceVertex();
		}
	}

	mb.End();
	pMesh->Draw();

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();
}

// ---------------------------------------------------------------------------
// Sun shafts: raymarch the sun shadow map through the (height) fog
// ---------------------------------------------------------------------------
bool WeatherRender_IsGodRaysVisible()
{
	return s_bGodRaysVisible;
}

void WeatherRender_SetCommittedGlobalLight( const lightData_Global_t &light )
{
	s_committedGlobalLight = light;
	s_bCommittedGlobalLightValid = true;
}

void WeatherRender_SetShaftsVisible( bool bVisible )
{
	s_bMainViewShaftsVisible = bVisible;
}

bool WeatherRender_IsShaftsVisible()
{
	return s_bMainViewShaftsVisible;
}

float WeatherRender_GetSunShaftNightFade( const CViewSetup &view )
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	if ( !pSys || !pSys->IsActive() )
		return 1.0f;
	const float flNight = pSys->GetNightFactor();
	const float flFog = pSys->GetParams().flFogDensity;
	if ( flNight <= 0.3f || flFog >= 0.04f )
		return 1.0f;
	const float flDryNight = WeatherSmoothStep01( ( flNight - 0.3f ) / 0.4f )
		* ( 1.0f - WeatherSmoothStep01( flFog / 0.04f ) );
	Vector vecLightDir = s_vecSkyLightDir.AsVector3D();
	if ( vecLightDir.NormalizeInPlace() < 1e-4f )
		return 1.0f;
	Vector vecFwd;
	AngleVectors( view.angles, &vecFwd );
	const float flDot = DotProduct( vecFwd, vecLightDir );
	// Wide angular fade (dot -0.15 .. +0.30, ~27 deg) eliminates any binary pop when pitching in 3rd person on clear dry nights
	const float flMoonFacing = WeatherSmoothStep01( ( flDot + 0.15f ) / 0.45f );
	return Lerp( flDryNight, 1.0f, flMoonFacing );
}

// Filter each depth interval independently. Blending a single quarter-size
// colour by minimum depth produces dark blocks at roof gaps and power lines.
// The interval buffers store optical energy, independent of the exposure
// and light colour. Only consecutive main views may exchange that energy.
static int s_nShaftTarget = 0;
static Vector s_ShaftEye, s_ShaftSun, s_ShaftLook;
static int s_nShaftWidth = 0, s_nShaftHeight = 0;
static float s_flShaftDistance = 0.0f;
static float s_flShaftDensity = 0.0f;
static float s_flShaftFov = 0.0f;
static float s_flShaftExtinction = 0.0f;

static bool DrawShaftLayers( IMatRenderContext *rc, const CViewSetup &view, int w, int h )
{
	static ConVarRef debug( "r_weather_sunshafts_debug", true );
	if ( !r_weather_sunshafts_depth.GetBool() || ( debug.IsValid() && debug.GetBool() )
		|| !s_ShaftColumns || s_ShaftColumns->IsErrorMaterial() || view.m_bOrtho || view.width <= 0 || view.height <= 0 )
		return false;
	for ( IMaterial *pass : s_ShaftPass )
		if ( !pass || pass->IsErrorMaterial() ) return false;
	ITexture *layers[6];
	for ( int i = 0; i < ARRAYSIZE( layers ); ++i )
	{
		ITexture *tex = GetDefRT_ShaftLayer( i );
		if ( !tex || tex->IsError() || tex->GetActualWidth() != w || tex->GetActualHeight() != h )
			return false;
		layers[i] = tex;
	}

	// The layers always store linear fp16, including on an LDR main view.
	// The additive resolve uses the same sRGB write state as volume_blend.
	auto write = [&]( IMaterial *material, int dst )
	{
		rc->PushRenderTargetAndViewport( layers[dst] );
		rc->SetRenderTargetEx( 1, layers[dst + 1] );
		rc->DrawScreenSpaceRectangle( material, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
		rc->PopRenderTargetAndViewport();
	};
	static ConVarRef distance( "r_weather_sunshafts_distance", true );
	const float range = distance.IsValid() ? distance.GetFloat() : 3500.0f;
	static ConVarRef medium( "r_weather_sunshafts_dust", true );
	const float extinction = medium.IsValid() ? medium.GetFloat() : 0.0f;
	const float density = GetWeatherSystem()->GetParams().flVolumetricDensity;
	const bool blur = r_deferred_volumetrics_blur.GetBool();
	const Vector sun = s_vecSkyLightDir.AsVector3D();
	Vector forward;
	AngleVectors( view.angles, &forward );
	const bool consecutive = s_nShaftFrame > 0 && gpGlobals->framecount == s_nShaftFrame + 1;
	const Vector delta = consecutive ? view.origin - s_ShaftEye : vec3_origin;
	const bool compatible = consecutive && blur && view.width == s_nShaftWidth && view.height == s_nShaftHeight
		&& fabsf( view.fov - s_flShaftFov ) < 6.0f && extinction == s_flShaftExtinction
		&& fabsf( range - s_flShaftDistance ) < 0.01f
		&& DotProduct( s_ShaftLook, forward ) > 0.92f && delta.LengthSqr() < 48.0f * 48.0f;
	float confidence = 0.0f;
	if ( compatible )
	{
		// The depth interval projection handles camera motion. Sun and
		// weather jumps instead move the actual luminous volume.
		confidence = clamp( 1.0f - 55.0f * ( sun - s_ShaftSun ).Length()
			- 5.0f * fabsf( density - s_flShaftDensity ), 0.0f, 1.0f );
	}
	s_nShaftFrame = blur ? gpGlobals->framecount : -1;
	s_nShaftWidth = view.width;
	s_nShaftHeight = view.height;
	s_flShaftDistance = range;
	s_flShaftDensity = density;
	s_flShaftFov = view.fov;
	s_flShaftExtinction = extinction;
	s_ShaftEye = view.origin;
	s_ShaftLook = forward;
	s_ShaftSun = sun;
	s_nShaftTarget = 4 - s_nShaftTarget;
	// D3D9 raster centres lie on integer coordinates. Reprojecting quarter
	// resolution rays through the scene matrix needs its half texel removed.
	const Vector4D frame( (float)s_nShaftTarget, confidence,
		0.5f / w - 0.5f / view.width, 0.5f / h - 0.5f / view.height );
	QUEUE_FIRE( CommitShaftFrame, frame, delta );
	write( s_ShaftColumns, s_nShaftTarget );
	if ( blur )
	{
		write( s_ShaftPass[0], 2 );
		write( s_ShaftPass[1], s_nShaftTarget );
	}
	rc->DrawScreenSpaceRectangle( s_ShaftPass[2], view.x, view.y, view.width, view.height,
		0, 0, view.width - 1, view.height - 1, view.width, view.height );
	return true;
}

bool WeatherRender_SunShafts( const CViewSetup &view, ITexture *pTarget, bool clearTarget, float &shaftFade )
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	if ( !pSys->IsActive() || r_weather_sunshafts.GetInt() <= 0 || !g_pMatSunShafts || !pTarget )
		return false;
	if ( !s_bMainViewShaftsVisible )
		return false;

	const WeatherParams_t &wp = pSys->GetParams();
	if ( wp.flVolumetricDensity <= 0.001f )
		return false;
	const float flNightFade = WeatherRender_GetSunShaftNightFade( view );
	if ( flNightFade <= 0.001f )
		return false;
	// Opaque heavy rain/storm overcast decks (direct sun <=0.08 behind 95%+ dark clouds): skip invisible raymarch
	static ConVarRef r_weather_sunshafts_overcast_cull_ref( "r_weather_sunshafts_overcast_cull" );
	if ( ( !r_weather_sunshafts_overcast_cull_ref.IsValid() || r_weather_sunshafts_overcast_cull_ref.GetBool() )
		&& wp.flCloudCoverage >= 0.93f && wp.flCloudDarkness >= 0.45f
		&& ( wp.flSunIntensity * wp.flVolumetricDensity ) < 0.025f )
		return false;

	const int w = pTarget->GetActualWidth();
	const int h = pTarget->GetActualHeight();

	static ConVarRef cl_weather_debug( "cl_weather_debug" );
	if ( cl_weather_debug.IsValid() && cl_weather_debug.GetBool() )
	{
		static float s_flNext = 0.0f;
		if ( gpGlobals->realtime > s_flNext )
		{
			s_flNext = gpGlobals->realtime + 1.0f;
			Msg( "[sunshafts] draw %dx%d into %s (material %s error %d, shader %s)\n", w, h, pTarget->GetName(),
				g_pMatSunShafts->GetName(), g_pMatSunShafts->IsErrorMaterial() ? 1 : 0, g_pMatSunShafts->GetShaderName() );
		}
	}

	const bool bScaleGlobalLight = ( flNightFade < 0.999f && s_bCommittedGlobalLightValid );
	if ( bScaleGlobalLight )
	{
		lightData_Global_t scaledLight = s_committedGlobalLight;
		scaledLight.diff.x *= flNightFade;
		scaledLight.diff.y *= flNightFade;
		scaledLight.diff.z *= flNightFade;
		QUEUE_FIRE( CommitLightData_Global, scaledLight );
	}
	CMatRenderContextPtr pRenderContext( materials );
	const bool layered = DrawShaftLayers( pRenderContext, view, w, h );
	// The columns contain unit radiance. Translucents sample them after
	// restoring the global light, so keep its per-view fade with the draw.
	if ( layered )
		shaftFade = bScaleGlobalLight ? flNightFade : 1.0f;
	const bool rays = s_bGodRaysVisible && r_weather_godrays.GetBool() && g_pMatGodRays && !g_pMatGodRays->IsErrorMaterial();
	if ( !layered || rays )
	{
		pRenderContext->PushRenderTargetAndViewport( pTarget );
		// The common layered path never reads this texture. Preserve
		// local fog when present and avoid a redundant RT switch/clear.
		if ( clearTarget )
		{
			pRenderContext->ClearColor3ub( 0, 0, 0 );
			pRenderContext->ClearBuffers( true, false );
		}
	}
	if ( !layered )
		pRenderContext->DrawScreenSpaceRectangle( g_pMatSunShafts, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
	if ( bScaleGlobalLight )
	{
		QUEUE_FIRE( CommitLightData_Global, s_committedGlobalLight );
	}
	// Crepuscular rays are a separate screen-space contribution.
	if ( rays )
		pRenderContext->DrawScreenSpaceRectangle( g_pMatGodRays, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
	if ( !layered || rays )
		pRenderContext->PopRenderTargetAndViewport();
	return !layered || rays;
}

// ---------------------------------------------------------------------------
// Rain occlusion map scheduling
// ---------------------------------------------------------------------------
bool WeatherRender_RainProjection( Vector4D &translationAndSize )
{
	if ( !g_bRainMapValid )
		return false;
	translationAndSize.Init( g_matRainMap[0][3], g_matRainMap[1][3], g_matRainMap[2][3], g_flRainMapSize );
	return true;
}

void WeatherRender_InvalidateRainMap()
{
	g_bRainMapValid = false;
}

bool WeatherRender_ShouldUpdateRainMap( const CViewSetup &view, Vector &vecCenter, float &flSize )
{
	if ( !WeatherRender_WantsRainMap() )
		return false;

	flSize = Clamp( r_weather_rainmap_size.GetFloat(), 1024.0f, 16384.0f );
	const float flTexel = flSize / RAINMAP_RES;

	// Snap strictly to the SkyVis texel grid (RAINMAP_RES / SKYVIS_RES raw texels) so every
	// texel of both the raw rainmap and the filtered sky visibility map lands on the exact same
	// world coordinates after every re-center (no half-texel shift on roof edges/walls/ceilings).
	const int iSkyRes = DeferredSSAO_GetSkyVisResolution();
	const int iSnapTexels = ( iSkyRes > 0 && ( RAINMAP_RES % iSkyRes ) == 0 ) ? ( RAINMAP_RES / iSkyRes ) : 8;
	const float flSnap = flTexel * (float)iSnapTexels;
	vecCenter.x = floorf( view.origin.x / flSnap + 0.5f ) * flSnap;
	vecCenter.y = floorf( view.origin.y / flSnap + 0.5f ) * flSnap;
	vecCenter.z = floorf( view.origin.z / 64.0f + 0.5f ) * 64.0f;

	if ( !g_bRainMapValid || fabsf( g_flRainMapSize - flSize ) > 1.0f )
		return true;

	// Re-center before the camera drifts more than 12% of map size from g_vecRainMapCenter to reduce
	// full-map (bNoVis=true) 2048^2 + SkyVis rebuilds while driving; radial fade stays comfortably inside.
	const float flMoved = ( view.origin.AsVector2D() - g_vecRainMapCenter.AsVector2D() ).Length();
	if ( flMoved > flSize * 0.12f || fabsf( vecCenter.z - g_vecRainMapCenter.z ) > 512.0f )
		return true;

	const C_WeatherSystem *pSys = GetWeatherSystem();
	const bool bWetOrRain = pSys && pSys->IsActive() && ( pSys->GetParams().flRain > 0.01f || pSys->GetWetness() > 0.01f );
	// Moving doors, roofs and scripted visibility changes affect both wet
	// surfaces and indoor skylight. Coalesce updates while a brush moves,
	// retaining the last one even if motion stops before the delay expires.
	if ( r_deferred_rainmap_movers.GetBool() && g_nRainBrushRevision != ClientOpaqueBrushRevision() &&
		gpGlobals->curtime - g_flRainMapTime >= ( bWetOrRain ? 0.095f : 0.32f ) )
		return true;
	const float flRefreshInterval = bWetOrRain ? 8.0f : 15.0f;
	return ( gpGlobals->curtime - g_flRainMapTime ) > flRefreshInterval || gpGlobals->curtime < g_flRainMapTime;
}

void WeatherRender_OnRainMapRendered( const VMatrix &matWorldToTexture, const Vector &vecCenter, float flSize, float flZFar )
{
	g_matRainMap = matWorldToTexture;
	g_vecRainMapCenter = vecCenter;
	g_flRainMapSize = flSize;
	g_flRainMapZFar = flZFar;
	g_flRainMapTime = gpGlobals->curtime;
	if ( r_deferred_rainmap_movers.GetInt() > 1 )
		Msg( "[rain-cover] %.3f revision %u -> %u\n", g_flRainMapTime, g_nRainBrushRevision, ClientOpaqueBrushRevision() );
	g_nRainBrushRevision = ClientOpaqueBrushRevision();
	g_bRainMapValid = true;
}

// ---------------------------------------------------------------------------
// Forward materials under the time of day.
// Water, glass and other alpha-blended materials are not drawn by the deferred
// pipeline: the stock shaders light them with the baked lightmaps / static prop
// lighting and reflect the baked cubemaps - all made for the map's daylight, so at
// night they glowed. Their colors are scaled with the world's brightness now.
// ---------------------------------------------------------------------------
// The material is referenced and the variable looked up by name every time: the
// IMaterialVar pointers used to be kept, but the deferred material passthru rebuilds
// a material's variables when it replaces its shader (SetShaderAndParams, often long
// after this scan, when a model first uses it) and materials are freed on map changes -
// the next update wrote into freed memory (heap corruption: crashes on map change, in
// mat_reloadallmaterials, in GameUI...).
// Preserve material animation, entity alpha and secondary UVs. A force
// field generates light; a smoke sheet scatters light from the environment.
// Both are forward draws into the same linear HDR target as the opaque world.
enum ForwardLight_t
{
	FORWARD_BAKED,
	FORWARD_AEROSOL,
	FORWARD_FIELD,
	FORWARD_BARRIER,
	FORWARD_PROJECTION,
	FORWARD_BACKDROP,
	FORWARD_SKY_PLATE,
	FORWARD_WORLD_SKY_PLATE,
	FORWARD_BRUSH_SKY_PLATE,
};

static const char *const s_ForwardLightNames[] = { "baked", "scatter", "field", "perimeter", "projection", "backdrop", "sky_plate", "sky_plate_world", "sky_plate_brush" };
static ForwardLight_t ClassifyForwardLight( IMaterial *mat, const char *shader )
{
	const char *name = mat->GetName();
	if ( !name || !name[0] )
		return FORWARD_BAKED;
	if ( !V_stricmp( shader, "DEFERRED_UNLIT_FX" ) && !V_strnicmp( name, "nature/", 7 )
		&& V_stristr( name, "skybox" ) && mat->GetMaterialVarFlag( MATERIAL_VAR_IGNOREZ )
		&& !mat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE ) )
		return FORWARD_BACKDROP;
	// Legacy set dressing can be a flat plate embedded in the BSP, not
	// part of the skybox. Some plates even have $selfillum to mimic a
	// daytime opening. Restrict this to scenery; the adjacent blue_light,
	// portal vortex and the Citadel's effects are real light sources.
	if ( V_stristr( shader, "UnlitGeneric" ) && !mat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE ) )
	{
		if ( !mat->IsTranslucent() && !mat->HasProxy() && !mat->GetMaterialVarFlag( MATERIAL_VAR_MODEL )
			&& !mat->GetMaterialVarFlag( MATERIAL_VAR_DECAL ) )
		{
			const int panes = DeferredDaylightPlateMask( name );
			if ( panes == ( DEFERRED_PLATE_WORLD | DEFERRED_PLATE_BRUSH ) )
				return FORWARD_SKY_PLATE;
			if ( panes == DEFERRED_PLATE_WORLD )
				return FORWARD_WORLD_SKY_PLATE;
			if ( panes == DEFERRED_PLATE_BRUSH )
				return FORWARD_BRUSH_SKY_PLATE;
		}
		static const char *const scenery[] = {
			"nature/clifftrees_cardboard05a",
			"nature/tree_card_clump", "nature/forest_fog01",
			"effects/rubble_card01", "effects/building_card01", "effects/building_card02",
			"models/props_combine/citadelcard"
		};
		const char *key = name;
		if ( !V_strnicmp( key, "maps/", 5 ) )
		{
			const char *end = V_strstr( key + 5, "/" );
			if ( end )
				key = end + 1;
		}
		// The same white card is used for both exterior openings and
		// powered Citadel machinery. The BSP owns its meaning, even
		// if the player changes the sky or weather preset at runtime.
		if ( !V_stricmp( key, "skybox/sky_fake_white" ) )
		{
			const char *level = engine->GetLevelName();
			if ( level && *level )
			{
				char map[MAX_PATH];
				V_FileBase( level, map, sizeof( map ) );
				if ( !V_stricmp( map, "d2_prison_06" ) )
					return FORWARD_SKY_PLATE;
				// The four window faces belong to the world, but the shaft
				// light above the pod is a separate func_illusionary.
				if ( !V_stricmp( map, "d2_prison_08" ) )
					return FORWARD_WORLD_SKY_PLATE;
			}
		}
		if ( !V_stricmp( key, "nature/blue_sky01" ) || !V_stricmp( key, "nature/blue_sky02" )
			|| !V_strnicmp( key, "meridian/sky_plate/", 19 ) )
			return FORWARD_SKY_PLATE;
		if ( !V_strnicmp( key, "meridian/backdrop/", 18 ) )
			return FORWARD_BACKDROP;
		for ( int i = 0; i < ARRAYSIZE( scenery ); ++i )
		{
			const int len = V_strlen( scenery[i] );
			if ( !V_strnicmp( key, scenery[i], len ) && ( !key[len] || key[len] == '_' ) )
				return FORWARD_BACKDROP;
		}
	}
	if ( V_stristr( shader, "UnlitTwoTexture" ) )
	{
		// The long perimeter fence fades to a sparse secondary texture
		// over terrain. Preserve enough light to see its collision plane.
		if ( V_stristr( name, "effects/combineshield/comshieldwall3" ) )
			return FORWARD_BARRIER;
		if ( V_stristr( name, "effects/combineshield/" ) || V_stristr( name, "effects/com_shield" )
			|| V_stristr( name, "/combine_fenceglow" ) )
			return FORWARD_FIELD;
		if ( V_stristr( name, "effects/fogcards/" ) || V_stristr( name, "nature/cloud" ) )
			return FORWARD_AEROSOL;
		if ( V_stristr( name, "dev/dev_combinemonitor" ) || V_stristr( name, "effects/combinedisplay" ) )
			return FORWARD_PROJECTION;
		return FORWARD_BAKED;
	}
	if ( !V_stricmp( shader, "DEFERRED_MODEL" ) && mat->GetMaterialVarFlag( MATERIAL_VAR_SELFILLUM )
		&& V_stristr( name, "models/props_combine/combine_fence01" ) )
		return FORWARD_PROJECTION;
	// C_SteamJet, C_FuncSmokeVolume and C_SmokeStack can already
	// colour these particles on the CPU, including lights under a roof.
	if ( !V_strnicmp( name, "particle/particle_smokegrenade", 30 )
		|| !V_strnicmp( name, "particle/smokestack", 19 ) )
		return FORWARD_BAKED;
	if ( !V_stricmp( shader, "DEFERRED_UNLIT_FX" ) && !V_strnicmp( name, "particle/smokesprites_", 22 ) )
		return FORWARD_AEROSOL;
	// The ice sheet has its own sky and local-light response in
	// meridian_smokecard. Its texture lives in the smoke directory.
	// A second aerosol scale would also attenuate nearby lamps.
	if ( !V_stricmp( shader, "DEFERRED_SPRITECARD" ) )
	{
		bool found = false;
		IMaterialVar *flake = mat->FindVar( "$weatherflake", &found, false );
		if ( found && flake && flake->GetIntValue() )
			return FORWARD_BAKED;
	}
	if ( !V_stristr( shader, "SpriteCard" ) && !V_stristr( shader, "UnlitGeneric" )
		&& !V_stristr( shader, "SDK_Sprite" ) )
		return FORWARD_BAKED;
	if ( !V_stristr( name, "particle/" ) && !V_stristr( name, "particles/" )
		&& !V_stristr( name, "sprites/" ) && !V_stristr( name, "effects/" ) )
		return FORWARD_BAKED;
	if ( mat->GetMaterialVarFlag( MATERIAL_VAR_SELFILLUM )
		|| mat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE )
		|| V_stristr( name, "glow" ) || V_stristr( name, "flare" )
		|| V_stristr( name, "spark" ) || V_stristr( name, "heatwave" )
		|| V_stristr( name, "muzzle" ) || V_stristr( name, "flame" )
		|| V_stristr( name, "_add" ) || V_stristr( name, "fireball" ) )
		return FORWARD_BAKED;
	// Smoke grenades, exhaust, ambient haze, debris and PCF billboards.
	// Keep UI sprites, beams and explicitly emissive particle cards intact.
	static const char *const diffuse[] = { "smoke", "steam", "dust", "mist", "plume",
		"exhaust", "ashfleck", "concrete_fleck", "fleck_", "snowflake", "water_splash",
		"watersplash", "waterfall", "water_spray", "splashwake", "waterspray", "seaspray" };
	for ( int i = 0; i < ARRAYSIZE( diffuse ); ++i )
		if ( V_stristr( name, diffuse[i] ) )
			return FORWARD_AEROSOL;
	return FORWARD_BAKED;
}

struct ForwardMatVar_t
{
	ForwardLight_t response;
	bool scalar; // gain acts on RGB in linear space, never on alpha
	IMaterial *pMat;
	const char *pszVar;		// a string literal
	Vector vecOrig;
	float flHorizonAlpha; // negative for ordinary materials
	bool bAllowDeferred;	// true for translucent DEFERRED_BRUSH cards falling back to forward LightmappedGeneric
};
static CUtlVector< ForwardMatVar_t > s_ForwardVars;
static int s_nForwardMatCount = -1;
static int s_nForwardPrecached = -1;
static float s_flForwardScale = 1.0f;
static Vector s_vSmokeTint( 1, 1, 1 );
static CUtlVectorFixedGrowable<int, 8> s_SplitPlates;
static Vector s_vPlateGain( 1, 1, 1 );
static float s_flTunnelGlow = 1.0f;

float WeatherRender_TunnelGlow()
{
	return s_flTunnelGlow;
}

void WeatherRender_RelightSmoke( const Vector &pos, Vector &color )
{
	if ( s_vSmokeTint.x == 1.0f )
		return;

	// The same texture also draws CPU-lit jets and volumes. Apply the
	// daylight response to the old unlit emitter's RGB only. In the
	// footprint of a powered light keep its authored colour.
	const float lamp = DeferredLampCoverage( pos );
	color *= Lerp( lamp, s_vSmokeTint, Vector( 1, 1, 1 ) );
}

static bool s_bForwardForceRescan = false;
static float s_flForwardLateScanTime = -1.0f;

// How many materials are loaded right now. Asking a material for its shader, a variable or
// whether it is translucent *loads* it - and the material system keeps every material it has
// ever seen: the ones of the maps played before stay in its list, unloaded. Their files were
// in those maps (the cubemap patches vbsp writes into the .bsp: water, the Combine's shield
// panes): "CMaterial::PrecacheVars: error loading vmt file for maps/<old map>/..." twice per
// material on every scan, and every other material of every map played came back into memory
// with its textures. Only what is loaded is looked at; this count tells when that changed.
static int CountPrecachedMaterials()
{
	int nCount = 0;
	for ( MaterialHandle_t h = materials->FirstMaterial(); h != materials->InvalidMaterial(); h = materials->NextMaterial( h ) )
	{
		IMaterial *pMat = materials->GetMaterial( h );
		if ( pMat && pMat->IsPrecached() )
			nCount++;
	}
	return nCount;
}

static bool ScalarLightVar( const char *name )
{
	return !V_strcmp( name, "$overbrightfactor" ) || !V_strcmp( name, "$hdrcolorscale" );
}

static void WriteLightVar( IMaterialVar *var, const ForwardMatVar_t &v, const Vector &gain )
{
	if ( v.scalar )
		var->SetFloatValue( v.vecOrig.x * gain.y );
	else
		var->SetVecValue( v.vecOrig.x * gain.x, v.vecOrig.y * gain.y, v.vecOrig.z * gain.z );
}

static IMaterialVar *FindForwardVar( IMaterial *pMat, const char *pszVar )
{
	bool bFound = false;
	IMaterialVar *pVar = pMat->FindVar( pszVar, &bFound, false );
	if ( !bFound || !pVar )
		return NULL;
	if ( ScalarLightVar( pszVar ) )
		return ( pVar->GetType() == MATERIAL_VAR_TYPE_FLOAT || pVar->GetType() == MATERIAL_VAR_TYPE_INT ) ? pVar : NULL;
	if ( pVar->GetType() != MATERIAL_VAR_TYPE_VECTOR )
		return NULL;
	return pVar;
}

// pKnown: what was tracked before this scan - its originals are taken from there, not from the
// variables. With the queued material system (mat_queue_mode 2) a SetVecValue takes effect
// when the render thread gets to it: the variable read right after "putting the original back"
// still held the scaled color, which then became the original. Every rescan (a material
// loaded, a shader replaced by the passthru) while the light was not 1 - the weather blending in
// after a map load, an evening - multiplied the colors once more: the water's own color went
// to black, "all the water is just transparent".
static void AddForwardVar( IMaterial *pMat, const char *pszVar, const CUtlVector< ForwardMatVar_t > *pKnown = NULL, bool bAllowDeferred = false, ForwardLight_t response = FORWARD_BAKED )
{
	IMaterialVar *pVar = FindForwardVar( pMat, pszVar );
	if ( !pVar )
		return;

	float flVec[3] = { 1.0f, 1.0f, 1.0f };
	const bool scalar = ScalarLightVar( pszVar );
	if ( scalar )
		flVec[0] = flVec[1] = flVec[2] = pVar->GetFloatValue();
	else
		pVar->GetVecValue( flVec, 3 );
	// A photographed fog gradient in the coastal 3D sky was authored
	// against one fixed sky. Leave the landscape geometry intact and
	// allow the procedural atmosphere behind that gradient to show.
	const bool coastFog = V_stristr( pMat->GetName(), "effects/fog_d2_coast_" ) != NULL;
	float horizonAlpha = coastFog ? pMat->GetAlphaModulation() : -1.0f;
	if ( pKnown )
	{
		for ( int i = 0; i < pKnown->Count(); i++ )
		{
			const ForwardMatVar_t &k = pKnown->Element( i );
			if ( k.pMat == pMat && !V_strcmp( k.pszVar, pszVar ) )
			{
				flVec[0] = k.vecOrig.x;
				flVec[1] = k.vecOrig.y;
				flVec[2] = k.vecOrig.z;
				horizonAlpha = k.flHorizonAlpha;
				break;
			}
		}
	}
	pMat->IncrementReferenceCount();
	ForwardMatVar_t &v = s_ForwardVars[ s_ForwardVars.AddToTail() ];
	v.pMat = pMat;
	v.pszVar = pszVar;
	v.vecOrig.Init( flVec[0], flVec[1], flVec[2] );
	v.bAllowDeferred = bAllowDeferred;
	v.scalar = scalar;
	v.response = response;
	v.flHorizonAlpha = horizonAlpha;
}

static bool s_bForwardVarsDirtyQueued = false;

// A white backing and an artificial light may share one material.
// Queue the gain only around the list that contains the openings.
void WeatherRender_SetBrushPlateLighting( bool entities )
{
	for ( int i = 0; i < s_SplitPlates.Count(); ++i )
	{
		const ForwardMatVar_t &v = s_ForwardVars[s_SplitPlates[i]];
		if ( IMaterialVar *var = FindForwardVar( v.pMat, v.pszVar ) )
		{
			const bool pane = entities == ( v.response == FORWARD_BRUSH_SKY_PLATE );
			WriteLightVar( var, v, pane ? s_vPlateGain : Vector( 1, 1, 1 ) );
			s_bForwardVarsDirtyQueued = true;
		}
	}
}

static void RestoreForwardMaterials()
{
	if ( ( s_ForwardVars.Count() > 0 || s_bForwardVarsDirtyQueued ) && materials )
	{
		// Flush queued material calls and enter non-queued mode before restoring variables and
		// releasing references so mat_queue_mode 2 cannot leave raw CMaterialVar* SetVecValue
		// functors pending past UncacheUnusedMaterials() during map unload or engine shutdown.
		const MaterialLock_t hLock = materials->Lock();
		for ( int i = 0; i < s_ForwardVars.Count(); i++ )
		{
			const ForwardMatVar_t &v = s_ForwardVars[i];
			IMaterialVar *pVar = FindForwardVar( v.pMat, v.pszVar );
			if ( pVar )
				WriteLightVar( pVar, v, Vector( 1, 1, 1 ) );
			if ( v.flHorizonAlpha >= 0.0f )
				v.pMat->AlphaModulate( v.flHorizonAlpha );
			v.pMat->DecrementReferenceCount();
		}
		s_bForwardVarsDirtyQueued = false;
		materials->Unlock( hLock );
	}
	s_SplitPlates.RemoveAll();
	s_ForwardVars.RemoveAll();
	s_nForwardMatCount = -1;
	s_nForwardPrecached = -1;
	s_flForwardScale = 1.0f;
	s_vSmokeTint.Init( 1, 1, 1 );
	s_flTunnelGlow = 1.0f;
}

static void ScanForwardMaterials()
{
	// (the old list keeps its references until the new one holds its own)
	CUtlVector< ForwardMatVar_t > known;
	known.AddVectorToTail( s_ForwardVars );
	for ( int i = 0; i < known.Count(); i++ )
	{
		IMaterialVar *pVar = FindForwardVar( known[i].pMat, known[i].pszVar );
		if ( pVar )
		{
			WriteLightVar( pVar, known[i], Vector( 1, 1, 1 ) );
			s_bForwardVarsDirtyQueued = true;
		}
	}
	s_SplitPlates.RemoveAll();
	s_ForwardVars.RemoveAll();

	int nPrecached = 0;
	for ( MaterialHandle_t h = materials->FirstMaterial(); h != materials->InvalidMaterial(); h = materials->NextMaterial( h ) )
	{
		IMaterial *pMat = materials->GetMaterial( h );
		// (only the loaded ones - see CountPrecachedMaterials)
		if ( !pMat || !pMat->IsPrecached() )
			continue;
		nPrecached++;
		if ( pMat->IsErrorMaterial() )
			continue;
		const char *pszShader = pMat->GetShaderName();
		if ( !pszShader )
			continue;

		const ForwardLight_t response = ClassifyForwardLight( pMat, pszShader );
		if ( response != FORWARD_BAKED )
		{
			// SpriteCard reads its overbright factor after dual-frame sampling.
			// Models set $color on every draw. $color2 preserves that modulation.
			const bool deferredModel = !V_stricmp( pszShader, "DEFERRED_MODEL" );
			const char *var = deferredModel ? "$selfillumtint" :
				V_stristr( pszShader, "SpriteCard" ) ? "$overbrightfactor" :
				V_stristr( pszShader, "SDK_Sprite" ) ? "$hdrcolorscale" :
				pMat->GetMaterialVarFlag( MATERIAL_VAR_MODEL ) ? "$color2" : "$color";
			AddForwardVar( pMat, var, &known, deferredModel ||
				!V_stricmp( pszShader, "DEFERRED_UNLIT_FX" ) || !V_stricmp( pszShader, "DEFERRED_SPRITECARD" ), response );
		}
		else if ( V_stristr( pszShader, "Water" ) )
		{
			// the water's own color (not of a glowing one - radioactive: its light is its own)
			bool bGlowFound = false;
			IMaterialVar *pGlow = pMat->FindVar( "$water_glow", &bGlowFound, false );
			if ( !bGlowFound || !pGlow || pGlow->GetFloatValue() <= 0.0f )
				AddForwardVar( pMat, "$fogcolor", &known );
			// real-time reflections are lit right (REFLECTVIEW); the cubemap one isn't
			bool bFound = false;
			IMaterialVar *pReflect = pMat->FindVar( "$reflecttexture", &bFound, false );
			if ( !bFound || !pReflect || !pReflect->IsDefined() || !pReflect->IsTexture() )
				AddForwardVar( pMat, "$reflecttint", &known );
		}
		else if ( V_stristr( pszShader, "Refract" ) )
		{
			// the Combine's shield panes & co: the frame behind them, bent, plus a cubemap
			AddForwardVar( pMat, "$envmaptint", &known );
		}
		else if ( pMat->IsTranslucent() && ( V_stristr( pszShader, "LightmappedGeneric" ) || V_stristr( pszShader, "VertexLitGeneric" ) ) )
		{
			// glass & co: baked lighting and a baked cubemap
			AddForwardVar( pMat, "$envmaptint", &known );
			// (models: studiorender overwrites $color with the entity's color modulation on
			// every draw - the scaled value never showed, the translucent shell of the skybox
			// Citadel shone blue at night. Their static tint is $color2, which the base
			// shader multiplies in.)
			AddForwardVar( pMat, V_stristr( pszShader, "VertexLitGeneric" ) ? "$color2" : "$color", &known );
		}
		else if ( pMat->IsTranslucent() && V_stricmp( pszShader, "DEFERRED_BRUSH" ) == 0 )
		{
			// Blended brushes get their air in the material pass. Scale their
			// baked lighting once, with the other forward translucent surfaces.
			const char *pszName = pMat->GetName();
			const bool bIsDecal = pMat->GetMaterialVarFlag( MATERIAL_VAR_DECAL );
			const bool bIsSkyboxCard = pszName && ( V_stristr( pszName, "citadel_destroyed_card" )
				|| V_stristr( pszName, "skybox" )
				|| V_stristr( pszName, "nature/mountain" ) );
			const bool bEmissiveOrAdd = pMat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE )
				|| pMat->GetMaterialVarFlag( MATERIAL_VAR_SELFILLUM )
				|| ( pszName && ( V_stristr( pszName, "light" )
					|| V_stristr( pszName, "glow" )
					|| V_stristr( pszName, "beacon" )
					|| V_stristr( pszName, "portal" )
					|| V_stristr( pszName, "sign" )
					|| V_stristr( pszName, "screen" )
					|| V_stristr( pszName, "monitor" )
					|| V_stristr( pszName, "citadel_core" ) ) );
			if ( ( !bIsDecal || bIsSkyboxCard ) && !bEmissiveOrAdd )
			{
				AddForwardVar( pMat, "$envmaptint", &known, true );
				AddForwardVar( pMat, "$color", &known, true );
			}
		}
		else if ( V_stristr( pszShader, "UnlitGeneric" ) )
		{
			// Dim passive 3D skybox mountain, horizon, distant Citadel, and cloud backdrop cards during
			// rain, overcast, thunderstorm, and night without attenuating emissive/additive FX or UI.
			const char *pszName = pMat->GetName();
			if ( pszName
				&& !pMat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE )
				&& !V_stristr( pszName, "light" )
				&& !V_stristr( pszName, "glow" )
				&& !V_stristr( pszName, "beacon" )
				&& !V_stristr( pszName, "portal" )
				&& !V_stristr( pszName, "citadel_core" )
				&& ( V_stristr( pszName, "mountains_skybox" )
					|| V_stristr( pszName, "mountainrange_" )
					|| V_stristr( pszName, "groundplane_" )
					|| V_stristr( pszName, "nature/mountain" )
					|| V_stristr( pszName, "citadel_destroyed_card" )
					|| V_stristr( pszName, "effects/fake_fog" )
					|| V_stristr( pszName, "effects/fog_" )
					|| V_stristr( pszName, "cit_cloud" )
					|| V_stristr( pszName, "skybox_card" )
					|| V_stristr( pszName, "sky_card" )
					|| V_stristr( pszName, "horizon_card" )
					|| ( V_stristr( pszName, "nature/" ) && V_stristr( pszName, "skybox" ) )
					|| V_stristr( pszName, "models/props_skybox/" ) ) )
			{
				AddForwardVar( pMat, V_stristr( pszName, "models/" ) ? "$color2" : "$color", &known );
			}
		}
	}

	for ( int i = 0; i < known.Count(); i++ )
		known[i].pMat->DecrementReferenceCount();

	s_nForwardMatCount = materials->GetNumMaterials();
	s_nForwardPrecached = nPrecached;
	s_flForwardScale = -1.0f;	// apply on the next update
}

// mat_reloadallmaterials & co / device reset: RTs come back empty and variables are as files say again
void WeatherRender_OnMaterialsRestored()
{
	RainGlass::dirty = true;
	s_nShaftFrame = -1;
	s_bRainReady = false;
	s_CloudCache.valid = false;
	s_flForwardScale = -1.0f;
	s_bForwardForceRescan = true;
	g_bRainMapValid = false;
	g_bCloudHistoryValid = false;
	g_bHavePrevViewProj = false;
	s_bCloudUseCheckerThisFrame = false;
	s_flPrevCloudCov = -1.0f;
	s_flPrevCloudDark = -1.0f;
	s_bLoggedWetScratch = false;
	g_iSSRLastPixels = -1;
	for ( int q = 0; q < kNumSSROccQueries; q++ )
		g_bSSROccInFlight[q] = false;
	g_bForceSkyIBLRebuild = true;
}

static bool IsDeferredShaderMaterial( IMaterial *pMat )
{
	const char *pszShader = pMat->GetShaderName();
	return pszShader && V_strnicmp( pszShader, "DEFERRED_", 9 ) == 0;
}

CON_COMMAND( r_deferred_light_response, "List material light response and current modulation, optionally filter by name" )
{
	const char *filter = args.ArgC() > 1 ? args[1] : "";
	for ( int i = 0; i < s_ForwardVars.Count(); ++i )
	{
		const ForwardMatVar_t &v = s_ForwardVars[i];
		if ( *filter && !V_stristr( v.pMat->GetName(), filter ) )
			continue;
		IMaterialVar *var = FindForwardVar( v.pMat, v.pszVar );
		if ( !var )
			continue;
		const float gain = v.scalar ? var->GetFloatValue() : var->GetVecValue()[1];
		Msg( "[response] %s %s %s %s %.4f -> %.4f\n", v.pMat->GetName(),
			v.pMat->GetShaderName(), s_ForwardLightNames[v.response], v.pszVar, v.vecOrig.y, gain );
	}
}

static void UpdateForwardMaterials( float flScale )
{
	// a scanned material the passthru has since replaced by a deferred shader (it copied
	// our scaled values): put the original values back, it isn't a forward one any more
	bool bReplaced = false;
	for ( int i = 0; i < s_ForwardVars.Count() && !bReplaced; i++ )
		bReplaced = !s_ForwardVars[i].bAllowDeferred && IsDeferredShaderMaterial( s_ForwardVars[i].pMat );

	bool bRescan = s_bForwardForceRescan || bReplaced || materials->GetNumMaterials() != s_nForwardMatCount;
	s_bForwardForceRescan = false;

	// One-shot delayed check shortly after level load catches materials that were in the engine
	// table before load and only precached on their first draw, without scanning 2000-5000 engine
	// materials every second during gameplay (eliminates 1 Hz CPU spikes).
	if ( s_flForwardLateScanTime >= 0.0f && gpGlobals->realtime >= s_flForwardLateScanTime )
	{
		s_flForwardLateScanTime = -1.0f;
		if ( !bRescan && CountPrecachedMaterials() != s_nForwardPrecached )
			bRescan = true;
	}

	if ( bRescan )
		ScanForwardMaterials();

	static bool wasActive = false;
	const bool active = GetWeatherSystem()->IsActive();
	if ( wasActive != active )
	{
		wasActive = active;
		s_flForwardScale = -1.0f;
	}
	// (relative: the scale is a few % at night - a step of 0.01 was a third of it)
	const float night = active ? clamp( GetWeatherSystem()->GetNightFactor(), 0.0f, 1.0f ) : 0.0f;
	static float lastNight = -1.0f;
	if ( fabsf( night - lastNight ) >= 0.01f )
	{
		lastNight = night;
		s_flForwardScale = -1.0f;
	}
	if ( fabsf( flScale - s_flForwardScale ) < 0.01f * Max( flScale, 0.05f ) )
		return;
	s_flForwardScale = flScale;

	// Translucents go to the linear HDR target before exposure. Unlit colour
	// parameters are sRGB, but SpriteCard and SDK_Sprite have linear gains.
	const float day = active ? clamp( flScale, 0.0f, 1.0f ) : 1.0f;
	const float aerosol = 0.082f + 0.918f * day;
	const float mist = powf( aerosol, 1.0f / 2.2f );
	const Vector scatter( mist * ( 1.0f - 0.20f * night ), mist * ( 1.0f - 0.09f * night ), mist );
	s_vSmokeTint = scatter;
	const Vector particle( aerosol, aerosol, aerosol );
	// A powered field remains luminous in shadow. Retain a fixed emission
	// floor and let the brighter frosted edge respond to the ambient light.
	const float wall = powf( 0.21f + 0.79f * day, 1.0f / 2.2f );
	const float perimeter = powf( 0.43f + 0.57f * day, 1.0f / 2.2f );
	const float screen = 0.43f + 0.57f * sqrtf( day );

	// The variables are colors in gamma space - the shaders turn them into linear ones (or work
	// in gamma space altogether: cheap water without HDR): scaled so that the light they stand
	// for is scaled by flScale. Multiplied by the scale itself they went with its power of 2.2:
	// at 0.6 of the daylight the water's own color was a third of itself, and at night black.
	const float flGamma = powf( Max( flScale, 0.0f ), 1.0f / 2.2f );
	// The reference exposure in a dark tunnel can be several times the
	// exterior exposure. Account for that even at the 3% ambient floor.
	const float plate = Min( flGamma, 1.0f );
	// Additive sprites are drawn after opacity. Keep a dim adaptation
	// halo at a moonlit exit, using the same daylight as the sky plate.
	s_flTunnelGlow = active ? plate * ( 1.0f - 0.82f * night ) : 1.0f;
	const Vector skyPlate( plate * ( 1.0f - 0.63f * night ),
		plate * ( 1.0f - 0.52f * night ), plate * ( 1.0f - 0.32f * night ) );
	// Diffuse plates already have their own albedo. Preserve detail in the
	// shadows by using the ambient level of the adjacent distant geometry.
	const Vector backdrop( plate * ( 1.0f - 0.22f * night ),
		plate * ( 1.0f - 0.09f * night ), plate );
	// (a map without cubemaps of its own: what these materials mirror is the engine's default
	// cubemap - a greenish blur that has nothing to do with the place. Much less of it.)
	static ConVarRef mat_hl2rpm_map_cubemaps( "mat_hl2rpm_map_cubemaps" );
	const float flGammaEnv = ( mat_hl2rpm_map_cubemaps.IsValid() && !mat_hl2rpm_map_cubemaps.GetBool() )
		? flGamma * powf( 0.2f, 1.0f / 2.2f ) : flGamma;
	s_SplitPlates.RemoveAll();
	s_vPlateGain = skyPlate;
	for ( int i = 0; i < s_ForwardVars.Count(); i++ )
	{
		const ForwardMatVar_t &v = s_ForwardVars[i];
		IMaterialVar *pVar = FindForwardVar( v.pMat, v.pszVar );
		if ( !pVar )
			continue;
		if ( v.response != FORWARD_BAKED )
		{
			const float value = v.response == FORWARD_FIELD ? wall :
				v.response == FORWARD_BARRIER ? perimeter : screen;
			if ( v.response == FORWARD_WORLD_SKY_PLATE || v.response == FORWARD_BRUSH_SKY_PLATE )
			{
				if ( active )
					s_SplitPlates.AddToTail( i );
				WriteLightVar( pVar, v, v.response == FORWARD_WORLD_SKY_PLATE ? skyPlate : Vector( 1, 1, 1 ) );
			}
			else if ( v.response == FORWARD_SKY_PLATE || v.response == FORWARD_BACKDROP )
				WriteLightVar( pVar, v, v.response == FORWARD_SKY_PLATE ? skyPlate : backdrop );
			else if ( v.response == FORWARD_AEROSOL )
				WriteLightVar( pVar, v, v.scalar ? particle : scatter );
			else
				WriteLightVar( pVar, v, Vector( value, value, value ) );
			s_bForwardVarsDirtyQueued = true;
			continue;
		}
		const float f = !V_strcmp( v.pszVar, "$envmaptint" ) ? flGammaEnv : flGamma;
		if ( v.flHorizonAlpha >= 0.0f )
		{
			v.pMat->AlphaModulate( active ? 0.0f : v.flHorizonAlpha );
			s_bForwardVarsDirtyQueued = true;
			continue;
		}
		// Authors used translucent, unlit horizon strips in the 3D skybox.
		// They are a second fog layer, so keep the texture's gradient, but
		// follow the current light level instead of painting white at night.
		if ( V_stristr( v.pMat->GetName(), "effects/fog_" ) )
		{
			const float day = clamp( flScale, 0.0f, 1.0f );
			const float scatter = 0.008f + 0.72f * day;
			pVar->SetVecValue( v.vecOrig.x * scatter * ( 0.55f + 0.45f * day ),
				v.vecOrig.y * scatter * ( 0.75f + 0.25f * day ), v.vecOrig.z * scatter );
			s_bForwardVarsDirtyQueued = true;
			continue;
		}
		pVar->SetVecValue( v.vecOrig.x * f, v.vecOrig.y * f, v.vecOrig.z * f );
		s_bForwardVarsDirtyQueued = true;
	}
}

// ---------------------------------------------------------------------------
class CWeatherRenderSystem : public CAutoGameSystem
{
public:
	CWeatherRenderSystem() : CAutoGameSystem( "CWeatherRenderSystem" ) {}

	virtual void LevelInitPostEntity()
	{
		s_nShaftFrame = -1;
		WeatherRender_LevelInit();
		ScanForwardMaterials();
		s_flForwardLateScanTime = gpGlobals->realtime + 2.5f;
	}

	virtual void LevelShutdownPreEntity()
	{
		DeferredSkyArt_Shutdown();
		// the materials outlive the map: leave them as they were loaded
		RestoreForwardMaterials();
		s_flForwardLateScanTime = -1.0f;
		s_bForwardForceRescan = false;
	}

	virtual void Shutdown()
	{
		RestoreForwardMaterials();
		DeferredSkyArt_Shutdown();
		DestroyRainMesh();
		WeatherRender_ClearGlassShelters();
		if ( RainGlass::heightTexture.IsValid() )
		{
			RainGlass::heightTexture->SetTextureRegenerator( NULL );
			RainGlass::heightTexture.Shutdown();
		}
		RainGlass::field.heights.Purge();
		s_bRainReady = false;
		if ( g_pMatClouds ) { g_pMatClouds->DecrementReferenceCount(); g_pMatClouds = NULL; }
		if ( s_pCloudBake ) { s_pCloudBake->DecrementReferenceCount(); s_pCloudBake = NULL; }
		if ( s_pCloudVolumeBake ) { s_pCloudVolumeBake->DecrementReferenceCount(); s_pCloudVolumeBake = NULL; }
		s_iCloudVolumeDepth = 0;
		if ( s_pCloudProject ) { s_pCloudProject->DecrementReferenceCount(); s_pCloudProject = NULL; }
		if ( g_pMatCloudsChecker ) { g_pMatCloudsChecker->DecrementReferenceCount(); g_pMatCloudsChecker = NULL; }
		if ( g_pMatCloudResolve ) { g_pMatCloudResolve->DecrementReferenceCount(); g_pMatCloudResolve = NULL; }
		if ( g_pMatCloudResolveChecker ) { g_pMatCloudResolveChecker->DecrementReferenceCount(); g_pMatCloudResolveChecker = NULL; }
		if ( g_pMatMapFog ) { g_pMatMapFog->DecrementReferenceCount(); g_pMatMapFog = NULL; }
		if ( g_pMatPost ) { g_pMatPost->DecrementReferenceCount(); g_pMatPost = NULL; }
		if ( s_pParticleAir ) { s_pParticleAir->DecrementReferenceCount(); s_pParticleAir = NULL; }
		s_nDenseSmokeFrame = -8;
		for ( int i = 0; i < ARRAYSIZE( g_pMatWetGBuf ); ++i )
		{
			if ( g_pMatWetGBuf[i] ) { g_pMatWetGBuf[i]->DecrementReferenceCount(); g_pMatWetGBuf[i] = NULL; }
		}
		for ( int i = 0; i < ARRAYSIZE( g_pMatIBLSSR ); ++i )
		{
			if ( g_pMatIBLSSR[i] ) { g_pMatIBLSSR[i]->DecrementReferenceCount(); g_pMatIBLSSR[i] = NULL; }
		}
		if ( g_pMatIBLSSR0Half ) { g_pMatIBLSSR0Half->DecrementReferenceCount(); g_pMatIBLSSR0Half = NULL; }
		for ( int h = 0; h < 2; h++ )
		{
			for ( int f = 0; f < 2; f++ )
			{
				if ( g_pMatIBLSSR2[h][f] ) { g_pMatIBLSSR2[h][f]->DecrementReferenceCount(); g_pMatIBLSSR2[h][f] = NULL; }
			}
			if ( g_pMatIBLSSR2NoSSR[h] ) { g_pMatIBLSSR2NoSSR[h]->DecrementReferenceCount(); g_pMatIBLSSR2NoSSR[h] = NULL; }
		}
		{
			CMatRenderContextPtr pRC( materials );
			for ( int q = 0; q < kNumSSROccQueries; q++ )
			{
				if ( g_hSSROccQuery[q] != INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
				{
					pRC->DestroyOcclusionQueryObject( g_hSSROccQuery[q] );
					g_hSSROccQuery[q] = INVALID_OCCLUSION_QUERY_OBJECT_HANDLE;
				}
				g_bSSROccInFlight[q] = false;
			}
			g_iSSRLastPixels = -1;
		}
		for ( int i = 0; i < 4; i++ )
		{
			if ( g_pMatDepthMip[i] ) { g_pMatDepthMip[i]->DecrementReferenceCount(); g_pMatDepthMip[i] = NULL; }
		}
		for ( int i = 0; i < 5; i++ )
		{
			if ( g_pMatSkyIBL[i] ) { g_pMatSkyIBL[i]->DecrementReferenceCount(); g_pMatSkyIBL[i] = NULL; }
		}
		g_bPhase3MatsInit = false;
		if ( g_pMatRain ) { g_pMatRain->DecrementReferenceCount(); g_pMatRain = NULL; }
		if ( s_pRainResolved ) { s_pRainResolved->DecrementReferenceCount(); s_pRainResolved = NULL; }
		if ( g_pMatSunShafts ) { g_pMatSunShafts->DecrementReferenceCount(); g_pMatSunShafts = NULL; }
		if ( s_ShaftColumns ) { s_ShaftColumns->DecrementReferenceCount(); s_ShaftColumns = NULL; }
		for ( IMaterial *&pass : s_ShaftPass )
		{
			if ( pass ) pass->DecrementReferenceCount();
			pass = NULL;
		}
		if ( g_pMatGodRays ) { g_pMatGodRays->DecrementReferenceCount(); g_pMatGodRays = NULL; }
		if ( g_pMatLightning ) { g_pMatLightning->DecrementReferenceCount(); g_pMatLightning = NULL; }
		if ( g_pMatLightningFPlus ) { g_pMatLightningFPlus->DecrementReferenceCount(); g_pMatLightningFPlus = NULL; }
		ShutdownSSAO();
		ShutdownGI();
		DeferredPostFX_Shutdown();
		DeferredPOM_Shutdown();
		ShutdownWeatherTextures();
		for ( int i = 0; i < 3; ++i )
			s_CloudDome[i].Shutdown();
		s_CloudCache.valid = false;
		g_tex_Clouds[0].Shutdown();
		g_tex_Clouds[1].Shutdown();
		g_tex_CloudRaw.Shutdown();
		g_tex_RainDepth.Shutdown();
		g_tex_RainDummy.Shutdown();
		s_ParticleAir.Shutdown();
	}
};
static CWeatherRenderSystem g_WeatherRenderSystem;
