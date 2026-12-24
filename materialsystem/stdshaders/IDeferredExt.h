#ifndef I_DEFERRED_EXT_H
#define I_DEFERRED_EXT_H

#ifdef CLIENT_DLL
#include "interface.h"
#include "deferred/deferred_shared_common.h"
#else
#include "tier1/interface.h"
#include "deferred_global_common.h"
#endif


struct lightData_Global_t
{
	lightData_Global_t()
	{
		bEnabled = false;
		bShadow = false;
		vecLight.Init( 0, 0, 1 );

		diff.Init();
		ambh.Init();
		ambl.Init();
	};

	Vector4D diff, ambh, ambl;
	bool bEnabled;
	bool bShadow;
	Vector4D vecLight;

	// client logic
	float flFadeTime;
	float flShadowBlend;
};

struct shadowData_ortho_t
{
	VMatrix matWorldToTexture;
#if CSM_USE_COMPOSITED_TARGET
	Vector4D vecUVTransform;
#endif

	Vector4D vecSlopeSettings;
	Vector4D vecOrigin;
	int iRes_x;
	int iRes_y;
};

struct shadowData_proj_t
{
	Vector4D vecForward;
	Vector4D vecSlopeSettings;
	Vector4D vecOrigin;
};

struct shadowData_general_t
{
	shadowData_general_t()
	{
		iDPSM_Res_x = 256;
		iDPSM_Res_y = 256;
		iPROJ_Res = 256;
		iPointShadowMode = 0;

#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
		iDPSM_Res_x_LOD1 = 128;
		iDPSM_Res_y_LOD1 = 128;
		iDPSM_Res_x_LOD2 = 64;
		iDPSM_Res_y_LOD2 = 64;
		iPROJ_Res_LOD1 = 128;
		iPROJ_Res_LOD2 = 64;
#endif
	};
	int iDPSM_Res_x;
	int iDPSM_Res_y;

	int iPROJ_Res;
	int iPointShadowMode;

#if DEFCFG_ADAPTIVE_SHADOWMAP_LOD
	int iDPSM_Res_x_LOD1;
	int iDPSM_Res_y_LOD1;
	int iDPSM_Res_x_LOD2;
	int iDPSM_Res_y_LOD2;

	int iPROJ_Res_LOD1;
	int iPROJ_Res_LOD2;
#endif
};

struct volumeData_t
{
	int iDataOffset;
	int iSamplerOffset;
	int iNumRows;

	bool bHasShadow;
	bool bHasCookie;

#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
	int iLOD;
#endif
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	int iSamples;
#endif
};

struct radiosityData_t
{
	Vector vecOrigin[2];
};

// HL2RPM: dynamic weather / sky state, committed by the client once per frame.
class ITexture;
struct weatherData_t
{
	weatherData_t()
	{
		bEnabled = false;
		bCloudTextureValid = false;
		bRainMapValid = false;
		vecCloudParams0.Init();
		vecCloudParams1.Init();
		vecCloudParams2.Init();
		vecCloudCacheA.Init();
		vecCloudCacheB.Init();
		vecWind.Init();
		vecAtmoParams.Init( 1, 0, 1, 0 );
		vecFogParams.Init();
		vecFogColor.Init();
		vecRainParams.Init();
		vecCellOrigin.Init();
		vecSunColor.Init();
		vecSkyZenith.Init();
		vecSkyHorizon.Init();
		vecMoonDir.Init( 0, 0, -1, 0 );
		vecSunDir.Init( 0, 0, 1, 90 );
		vecLightning.Init();
		vecCameraParams.Init();
		vecPanorama.Init();
		for ( int i = 0; i < 4; ++i )
			vecMapFog[i].Init();
		vecSkyArt.Init();
		skyArt[0] = skyArt[1] = skyArt[2] = NULL;
		vecScreenParams.Init();
		matPrevViewProj.Identity();
		matRainMap.Identity();
		vecRainMapParams.Init();
		vecSkyLight.Init( 1, 1, 1, 0 );
		vecDebug.Init();
		vecCloudParams3.Init();
		vecSkyLightDir.Init( 0, 0, 1, 0 );
		vecSkyLightDiff.Init();
		vecGodRays0.Init();
		vecGodRays1.Init();
		vecCloudUVRect.Init( 0.5f, 0.5f, 0.5f, 0.5f );
		vecSkyZenithTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		vecSkyHorizonTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		vecCloudLitTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		vecCloudDarkTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
	}

	bool bEnabled;
	bool bCloudTextureValid;	// screen-space cloud RT matches the view being drawn
	bool bRainMapValid;

	Vector4D vecCloudParams0;	// x coverage, y density, z type, w darkness
	Vector4D vecCloudParams1;	// x base (m), y thickness (m), z cirrus, w cloud time (s)
	Vector4D vecCloudParams2;	// x brightness, y shadow strength, z quality steps, w temporal blend
	Vector4D vecWind;			// xy cloud offset (m), zw rain slant (unit/unit)
	Vector4D vecAtmoParams;		// x haze, y sky desaturation, z sky brightness, w lightning flash
	Vector4D vecFogParams;		// x density /1000u, y falloff /1000u, z base height (units), w volumetric density
	Vector4D vecFogColor;		// rgb fog color (linear), w max opacity
	Vector4D vecCellOrigin;		// xy offset for world-space surface effects. Zero on stock maps.
	Vector4D vecRainParams;		// x rain, y wetness, z puddles, w time (s)
	Vector4D vecSunColor;		// rgb direct light color reaching the clouds, w night factor
	Vector4D vecSkyZenith;		// rgb sky ambient from above, w cubemap reflection scale (world brightness now / daylight)
	Vector4D vecSkyHorizon;		// rgb sky ambient at the horizon
	Vector4D vecMoonDir;		// xyz moon direction, w moon brightness
	Vector4D vecSunDir;			// xyz real sun direction (the global light may be the moon), w sun altitude (deg)
	Vector4D vecLightning;		// xyz flash direction, w flash intensity
	Vector4D vecCameraParams;	// xyz camera world pos, w sine of panorama base elevation
	Vector4D vecSkyArt;           // xyz = two local hours + storm, w = artist sky weight
	ITexture *skyArt[3];
	Vector4D vecMapFog[4];   // world and 3D sky scatter, range parameters, weights
	Vector4D vecPanorama;		// rgb mountain airlight, w transmission * scene light (0 without a panorama)
	Vector4D vecScreenParams;	// x 1/w, y 1/h, z cloud RT uv scale, w frame index
	VMatrix matPrevViewProj;	// rotation-only view projection of the previous frame (cloud reprojection)
	VMatrix matRainMap;			// world -> rain occlusion map texture space
	Vector4D vecRainMapParams;	// x depth bias, y map size (units), z texel size, w unused
	Vector4D vecSkyLight;		// rgb illuminance of the light the sky LUT is built for (untinted sun, or the moon)
	Vector4D vecDebug;			// x: r_weather_debug_view (1 = rain exposure map)
	Vector4D vecCloudParams3;	// x altocumulus amount, y altocumulus altitude (m), zw unused
	Vector4D vecSkyLightDir;	// xyz the sun or the moon lighting sky and clouds (the global light without a lightning flash)
	Vector4D vecSkyLightDiff;	// rgb its diffuse color (global light without the flash)
	Vector4D vecGodRays0;		// xy sun position (screen uv), z strength (0 = off), w aspect
	Vector4D vecGodRays1;		// rgb light color, w decay per step
	// World-direction cloud cache. xy = advected offset / layer height,
	// z = active fraction of the texture, w = transition weight.
	Vector4D vecCloudCacheA, vecCloudCacheB;
	Vector4D vecCloudUVRect;	// xy active cloud RT uv scale (w/texW, h/texH), zw max sample uv ((w-0.5)/texW, (h-0.5)/texH)
	Vector4D vecSkyZenithTint;	// rgb zenith tint, w = EP1 zenith radial glow (0..1), default (1,1,1,0)
	Vector4D vecSkyHorizonTint;	// rgb horizon tint, w = EP2 inverted horizon darken (0..1), default (1,1,1,0)
	Vector4D vecCloudLitTint;	// rgb sunlit cloud crest tint, w = cloud sculpt/contrast boost (0..1), default (1,1,1,0)
	Vector4D vecCloudDarkTint;	// rgb shaded cloud base tint, w = sky preset blend weight (0..1), default (1,1,1,0)
};

// HL2RPM: screen-space ambient occlusion + sky visibility of the ambient light
struct ssaoData_t
{
	ssaoData_t()
	{
		bEnabled = false;
		vecParams0.Init();
		vecParams1.Init();
		vecBlurH.Init();
		vecBlurV.Init();
		vecApply.Init( 0, 0.35f, 256.0f, 0.5f );
		vecSkyOffset.Init();
	}

	bool bEnabled;
	Vector4D vecParams0;	// x radius (units), y intensity, z cos bias, w projection scale (px per unit at depth 1)
	Vector4D vecParams1;	// x 1/viewport w, y 1/viewport h, z max radius (px), w frame
	Vector4D vecBlurH;		// xy step (screen uv), z depth tolerance, w AO uv scale
	Vector4D vecBlurV;
	Vector4D vecSkyOffset;	// current occlusion UVZ -> last completed pair of sky maps
	Vector4D vecApply;		// x sky visibility on, y indoor ambient, z sky visibility radius (units), w AO uv scale (0 = no AO)
};

// HL2RPM: camera sky visibility (0 closed room .. 1 open sky) for indoor sunshaft dust / dust motes
// HL2RPM (Phase 4): Temporal Multi-Bounce SSGI + camera sky visibility data.
struct giData_t
{
	giData_t()
	{
		bEnabled = false;
		vecParams0.Init( 1.25f, 0.55f, 0.85f, 6.0f );
		vecParams1.Init( 380.0f, 12.0f, 0.0f, 0.0f );
		vecParams2.Init( 1.0f, 1.0f, 0.0f, 0.12f );
		vecPrevCamPos.Init();
		vecPrevCamFwd.Init( 1.0f, 0.0f, 0.0f, 0.0f );
		matPrevViewToScreenTex.Identity();
	}

	bool bEnabled;				// true when Temporal SSGI is active
	Vector4D vecParams0;		// x intensity, y multi-bounce feedback, z sky-through-window bounce, w rays per pixel (4/6/8)
	Vector4D vecParams1;		// x max world distance, y march steps, z frameIndex (0..1023), w historyValid (0/1)
	Vector4D vecParams2;		// x camera sky visibility (0..1), y sky boost (1.0), z debug mode (0..4), w min temporal alpha
	Vector4D vecPrevCamPos;		// xyz previous frame camera origin
	Vector4D vecPrevCamFwd;		// xyz previous frame camera unit forward
	VMatrix matPrevViewToScreenTex; // previous frame world -> main view screen texture coords
};

inline float GetGISkyBoostFor( float flBoost, const giData_t &gi, const weatherData_t &w )
{
	if ( !gi.bEnabled || flBoost <= 1.0f )
		return 1.0f;
	const float flWorld = w.bEnabled ? w.vecSkyZenith.w : 1.0f;
	float flDay = ( flWorld - 0.05f ) / 0.45f;
	flDay = ( flDay < 0.0f ) ? 0.0f : ( ( flDay > 1.0f ) ? 1.0f : flDay );
	return 1.0f + ( flBoost - 1.0f ) * flDay;
}

inline float GetGISkyBoost( const giData_t &gi, const weatherData_t &w )
{
	return GetGISkyBoostFor( gi.vecParams2.y, gi, w );
}

inline Vector4D GetGISkyLight( const Vector4D &amb, const giData_t &gi, const weatherData_t &w )
{
	const float flBoost = GetGISkyBoost( gi, w );
	Vector4D out = amb;
	for ( int i = 0; i < 3; i++ )
		out[i] = amb[i] * flBoost;
	return out;
}

// HL2RPM: post-processing of the final frame (deferred_postfx.cpp in the client): eye
// adaptation, bloom on mip levels packed in two targets (level 0 = the frame), grading, lens
#define POSTFX_LEVELS 6

struct postfxData_t
{
	postfxData_t()
	{
		vecExposure.Init( 0.18f, 0.0f, 1.0f, 1.0f );
		vecAdapt.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		vecBloom.Init();
		vecGrade.Init( 0.0f, 1.0f, 0.8f, 0.0f );
		vecLens.Init();
		vecTint.Init( 1.0f, 1.0f, 1.0f, 1.0f );
		vecFlare.Init();
		vecGlare.Init();
		vecDoF.Init();
		vecLumBlocks.Init();
		vecFrameToBloom.Init();
		vecFrameTexel.Init();
		vecHDR.Init( 0.0f, 1.0f, 1.0f, 0.0f );
		for ( int i = 0; i < POSTFX_LEVELS; i++ )
		{
			vecLevelTexel[i].Init();
			vecLevelRect[i].Init();
		}
	}

	Vector4D vecExposure;		// x average luminance that keeps exposure 1, y adaptation (0..1), z min, w max exposure
	Vector4D vecAdapt;			// x rate toward a brighter scene, y toward a darker one, z reset
	Vector4D vecBloom;			// x strength, y lens dirt, z threshold, w knee
	Vector4D vecGrade;			// x contrast, y saturation, z shoulder start, w sharpening
	Vector4D vecLens;			// x vignette, y grain, z chromatic aberration (pixels), w frame
	Vector4D vecTint;			// rgb color balance, w aspect ratio
	Vector4D vecFlare;			// lens flare of the sun: xy its place on screen (uv), z strength (0 = off), w bloom brightness there it starts at
	Vector4D vecGlare;			// glare of the sun (the soft glow around it): rgb its light x how much of it is in sight x strength, w unused
	Vector4D vecDoF;			// depth of field: x circle of confusion scale (pixels x units), y 1 / focus distance, z largest radius (pixels), w debug
	Vector4D vecLumBlocks;		// xy one block of the frame (uv) / texel size of the block target, zw blocks in x / y
	Vector4D vecFrameToBloom;	// xy frame uv -> bloom uv scale, zw offset
	Vector4D vecFrameTexel;		// xy 1 / frame texture size, zw frame texture size
	Vector4D vecHDR;			// x 1 = linear FP16 HDR input, y tonemapper (0 legacy, 1 AgX, 2 ACES, 3 PBR Neutral), z exposure bias, w 1 = post-tonemap FXAA/CAS handles grain
	Vector4D vecLevelTexel[ POSTFX_LEVELS ];	// xy texel size of the level's target, z upsample radius, w weight when added
	Vector4D vecLevelRect[ POSTFX_LEVELS ];		// uv rectangle of the level in its target (xy min, zw max)
};

// HL2RPM: Linear FP16 HDR Temporal Anti-Aliasing (TAA) per-frame reprojection & filter state
struct taaData_t
{
	taaData_t()
	{
		matCurW2S.Identity();
		matPrevW2S.Identity();
		vecPrevCamPos.Init();
		vecPrevCamFwd.Init( 1.0f, 0.0f, 0.0f, 0.0f );
		vecParams0.Init( 0.08f, 1.25f, 0.0f, 1.0f );
		vecParams1.Init( 1.0f / 1280.0f, 1.0f / 720.0f, 0.04f, 0.0f );
	}

	VMatrix matCurW2S;		// Current frame UNJITTERED world -> screen tex UV
	VMatrix matPrevW2S;		// Previous frame UNJITTERED world -> screen tex UV
	Vector4D vecPrevCamPos;	// xyz previous frame camera origin
	Vector4D vecPrevCamFwd;	// xyz previous frame camera unit forward
	Vector4D vecParams0;	// x = static blend alpha (0.04..0.25), y = YCoCg variance gamma, z = history valid (0/1), w = is HDR (0/1)
	Vector4D vecParams1;	// xy = 1/w, 1/h, z = depth disocclusion rel tolerance, w = debug mode (0 off, 1 motion, 2 reject)
};

// HL2RPM: active point & spot lights forwarded to composite_ps30 REFLECTVIEW so off-screen
// lamp-lit walls never go dark in planar puddle/water/mirror reflections on camera tilt!
#define MAX_REFLECT_LIGHTS 16

struct reflectLight_t
{
	Vector4D posRadius;		// xyz = world pos, w = radius
	Vector4D diffPower;		// rgb = diffuse * fade, w = falloffPower
	Vector4D ambAux;		// rgb = ambient * fade, w = point: flReachParam, spot: spotConeOuter
	Vector4D spotDirInner;	// xyz = backDir (spot), w = spotConeInner (> -1.5 = spot, <= -1.5 = point)
};

struct reflectLightsData_t
{
	reflectLightsData_t()
	{
		iCount = 0;
		table = NULL;
		Q_memset( lights, 0, sizeof( lights ) );
	}
	int iCount;
	ITexture *table;
	reflectLight_t lights[ MAX_REFLECT_LIGHTS ];
};

// HL2RPM Forward+ Overhaul: Cross-DLL state structs (shared by client.dll & game_shader_dx9.dll)
#define FPLUS_MAX_CASCADES		4
#define FPLUS_MAX_LIGHTS		16
#define FPLUS_MAX_SHADOW_LAMPS	8

// Skybox face ordering for CommitForwardPlusSkyTextures (matches Source rt/bk/lf/ft/up/dn)
enum ForwardPlusSkyFace_t
{
	FPLUS_SKYFACE_RT = 0,
	FPLUS_SKYFACE_BK = 1,
	FPLUS_SKYFACE_LF = 2,
	FPLUS_SKYFACE_FT = 3,
	FPLUS_SKYFACE_UP = 4,
	FPLUS_SKYFACE_DN = 5,
	FPLUS_SKYFACE_COUNT = 6
};

class ITexture;

struct forwardPlusData_t
{
	forwardPlusData_t()
	{
		bActive = false;
		iShadingMode = 0;
		bDebugCascades = false;
		bGIEnabled = false;
		bCSMValid = false;
		bRainMapValid = false;
		bCapturingCubemap = false;
		bUsePBRDelit = false;
		iActiveCascadeCount = 0;

		for ( int i = 0; i < FPLUS_MAX_CASCADES; ++i )
		{
			matCSMWorldToTex[i].Identity();
			vecCSMUVTransform[i].Init( 0.0f, 0.0f, 0.5f, 0.5f );
			vecCSMBiasParams[i].Init( 0.0003f, 0.0012f, 1.5f, 0.0005f );
		}
		vecCSMAtlasInfo.Init( 1.0f / 4096.0f, 1.0f / 4096.0f, 4000.0f, 1.0f );
		vecCSMStyleParams.Init( 0.0f, 0.0524f, 2.2f, 14.0f );

		vecSunDir.Init( 0.0f, 0.0f, 1.0f, 0.0f );
		vecSunColor.Init( 1.0f, 0.96f, 0.90f, 0.0f );
		vecSkyAmbientHigh.Init( 0.16f, 0.20f, 0.26f, 1.0f );
		vecSkyAmbientLow.Init( 0.08f, 0.08f, 0.08f, 1.0f );

		vecGIOrigin.Init( 0.0f, 0.0f, 0.0f, 0.0f );
		vecGIInvExtent.Init( 0.0f, 0.0f, 0.0f, 1.0f );
		vecGIDims.Init( 1.0f, 1.0f, 1.0f, 1.0f );
		vecGIAtlasInfo.Init( 1.0f, 1.0f, 1.0f, 1.0f );

		vecPCCParams.Init( 0.0f, 5.0f, 1.0f, 1.0f );
		vecWeatherParams.Init( 0.0f, 0.0f, 0.0f, 0.0f );
		matRainMap.Identity();
		vecRainMapParams.Init( 0.0004f, 4096.0f, 1.0f / 1024.0f, 14000.0f );
		vecLightning.Init( 0.0f, 0.0f, 1.0f, 0.0f );

		vecEyePos.Init( 0.0f, 0.0f, 0.0f, 0.0f );
		vecCamForward.Init( 1.0f, 0.0f, 0.0f, 4000.0f );
		vecCamRightTan.Init( 0.0f, -1.0f, 0.0f, 7.0f );
		vecCamUpTan.Init( 0.0f, 0.0f, 1.0f, 16384.0f );

		vecFogColor.Init( 0.5f, 0.55f, 0.6f, 0.0f );
		vecFogParams.Init( 10000.0f, 0.0f, 0.0f, 0.25f );
		vecTonemapParams.Init( 1.0f, 0.0f, 1.0f / 1280.0f, 1.0f / 720.0f );
		vecVolumParams.Init( 0.0f, 0.0f, 3500.0f, 0.0015f );
		vecViewRect.Init( 0.0f, 0.0f, 1.0f, 1.0f );

		iDynamicLightCount = 0;
		iShadowedLampCount = 0;

		matOrigSunViewProj.Identity();
		vecOrigSunDir.Init( 0.0f, 0.0f, 1.0f, 0.0f );
		vecOrigSunColorHDR.Init( 0.0f, 0.0f, 0.0f, 0.0f );
		vecOrigSunParams.Init( 1.0f / 2048.0f, 8192.0f, 1.75f, 0.0012f );
		vecSkyAmbRatio.Init( 1.0f, 1.0f, 1.0f, 1.0f );
		vecOrigSkyAmbHDR.Init( 0.12f, 0.14f, 0.16f, 0.0f );
		pOrigSunDepthTex = NULL;
	}

	bool bActive;				// true while Forward+ pipeline is active
	int iShadingMode;			// 0 = Original Valve (Vanilla), 1 = Source Phong, 2 = Forward+ PBR (GGX)
	bool bDebugCascades;		// r_forwardplus_csm_debug
	bool bGIEnabled;			// true when _rt_FPlusGIActive (.fpgi) is baked and enabled
	bool bCSMValid;				// true when _rt_FPlusCSMAtlas has valid shadows
	bool bRainMapValid;			// true when _rt_FPlusRainMap is valid
	bool bCapturingCubemap;		// true during ToD PCC cubemap capture (disables envmap reflections)
	bool bUsePBRDelit;			// true to opt-in to $hdtexture (*_delit.vtf) in Mode 2 PBR
	int iActiveCascadeCount;	// 0..FPLUS_MAX_CASCADES

	VMatrix matCSMWorldToTex[ FPLUS_MAX_CASCADES ];		// rows 0..2 = tile-local UVZ (D3D9 half-texel aligned)
	Vector4D vecCSMUVTransform[ FPLUS_MAX_CASCADES ];	// xy = atlas tile min UV, zw = atlas tile UV size
	Vector4D vecCSMBiasParams[ FPLUS_MAX_CASCADES ];	// x = constBias, y = slopeBias, z = normalOffsetWorld, w = filterRadiusAtlasUV
	Vector4D vecCSMAtlasInfo;							// x = 1/atlasW, y = 1/atlasH, z = maxShadowDist, w = shadowStrength
	Vector4D vecCSMStyleParams;							// x = style (0=Crisp, 1=Soft HL2 VRAD-like), y = tan(SunSpreadDeg), z = minLuxelBlurWorld (2.2), w = maxPenumbraWorld (14.0)

	Vector4D vecSunDir;			// xyz = unit direction TO sun/moon/lightning, w = nightFactor (0..1)
	Vector4D vecSunColor;		// rgb = linear direct radiance, w = sunEnabled (0/1)
	Vector4D vecSkyAmbientHigh;	// rgb = linear sky zenith fallback, w = skyVisRainScale / envmapWorldScale
	Vector4D vecSkyAmbientLow;	// rgb = linear ground/horizon fallback, w = exposureScale

	Vector4D vecGIOrigin;		// xyz = .fpgi grid world min, w = giEnabled (0/1)
	Vector4D vecGIInvExtent;	// xyz = 1 / (gridMax - gridMin), w = giIntensity (default 1.0)
	Vector4D vecGIDims;			// x = dimX, y = dimY, z = dimZ, w = slicesPerRow
	Vector4D vecGIAtlasInfo;	// x = 1/atlasW, y = 1/atlasH, z = atlasW, w = atlasH

	Vector4D vecPCCParams;		// x = global ToD cubemap blend (0..1), y = maxRoughnessMip (5.0), z = pccEnabled (0/1), w = envmapScale
	Vector4D vecWeatherParams;	// x = rain (0..1), y = wetness (0..1), z = puddles (0..1), w = time (s)
	VMatrix matRainMap;			// rows 0..2 = world -> rain occlusion map UVZ
	Vector4D vecRainMapParams;	// x = depthBias, y = mapSize (units), z = texelSize, w = rainDepthRange (units)
	Vector4D vecLightning;		// xyz = flash world dir, w = linear flash intensity

	Vector4D vecEyePos;			// xyz = camera world pos, w = curTime (s)
	Vector4D vecCamForward;		// xyz = camera forward, w = sceneDepthScale (4000.0f)
	Vector4D vecCamRightTan;	// xyz = camera right * tanHalfFovX, w = zNear
	Vector4D vecCamUpTan;		// xyz = camera up * tanHalfFovY, w = zFar

	Vector4D vecFogColor;		// rgb = linear fog color, w = maxOpacity (0..1)
	Vector4D vecFogParams;		// x = fogDensity (/1000u) or start, y = fogFalloff (/1000u) or invRange, z = fogBaseZ, w = volumetricStrength
	Vector4D vecTonemapParams;	// x = exposureScale, y = isLinearHDR (0/1), z = 1/screenW, w = 1/screenH
	Vector4D vecVolumParams;	// x = sunVolQuality (0..3), y = lightVolQuality (0..3), z = sunMaxDist, w = indoorDustExtinction
	Vector4D vecViewRect;		// xy = viewport UV min, zw = viewport UV size

	int iDynamicLightCount;		// 0..FPLUS_MAX_LIGHTS
	int iShadowedLampCount;		// 0..FPLUS_MAX_SHADOW_LAMPS

	// Wave 3/4: Authentic Valve Indirect GI (1-time static original-sun depth map & native ToD ratios)
	VMatrix matOrigSunViewProj;			// rows 0..2 -> PS c20..c22: ortho World -> [0..1] UVZ
	Vector4D vecOrigSunDir;				// PS c23: xyz = toOrigSunDir, w = flOrigSunValid (0/1)
	Vector4D vecOrigSunColorHDR;		// PS c24: rgb = unclamped emit_skylight HDR RGB, w = flSunShiftAmount (0..1)
	Vector4D vecOrigSunParams;			// PS c25: x = invOrigSunTexSize, y = origSunWorldSpan, z = origSunBlurTexels, w = flOrigSunBias
	Vector4D vecSkyAmbRatio;			// PS c26: rgb = clamp(LiveSkyAmb / max(OrigSkyAmb, 0.01), 0.02, 4.0), w = flEnvToDScale
	Vector4D vecOrigSkyAmbHDR;			// PS c177: rgb = native map ambient sky HDR radiance (unclamped emit_ambient), w = reserved (0)
	ITexture *pOrigSunDepthTex;			// _rt_FPlusOrigSunDepth (bound on s13 when !FLASHLIGHT)
};

struct forwardPlusLight_t
{
	Vector4D posRadius;			// xyz = world pos, w = radius
	Vector4D diffPower;			// rgb = linear diffuse * fade, w = falloffPower
	Vector4D ambAux;			// rgb = linear ambient * fade, w = point: unused/reach, spot: cosOuterCone
	Vector4D spotDirInner;		// xyz = backDir (-spotFwd), w = spot: cosInnerCone (> -1.5), point: -2.0
	int iShadowIndex;			// -1 = unshadowed, 0..FPLUS_MAX_SHADOW_LAMPS-1 = index in lampShadows[]
	float flSourceRadius;		// Karis sphere area light radius in PBR (default 6.0)
	float flVolumetricStrength;	// 0 = non-volumetric, >0 = volumetric scattering strength
	int iFlags;					// bit 0 = isSpot (optional hint; spotDirInner.w > -1.5 is authoritative)
};

struct forwardPlusLampShadow_t
{
	VMatrix matWorldToTex;		// 4x4 perspective World -> tile-local [0..1] UVZ
	Vector4D vecAtlasRect;		// xy = tile min UV in _rt_FPlusLampAtlas, zw = tile UV size
	Vector4D vecBiasParams;		// x = depthBias, y = normalOffsetWorld, z = invAtlasRes, w = shadowStrength
};

struct forwardPlusLights_t
{
	forwardPlusLights_t()
	{
		iLightCount = 0;
		iShadowCount = 0;
		Q_memset( lights, 0, sizeof( lights ) );
		for ( int i = 0; i < FPLUS_MAX_LIGHTS; ++i )
		{
			lights[i].iShadowIndex = -1;
			lights[i].flSourceRadius = 6.0f;
			lights[i].spotDirInner.w = -2.0f;
		}
		for ( int i = 0; i < FPLUS_MAX_SHADOW_LAMPS; ++i )
		{
			lampShadows[i].matWorldToTex.Identity();
			lampShadows[i].vecAtlasRect.Init( 0.0f, 0.0f, 0.25f, 0.25f );
			lampShadows[i].vecBiasParams.Init( 0.0005f, 1.0f, 1.0f / 2048.0f, 1.0f );
		}
	}

	int iLightCount;
	int iShadowCount;
	forwardPlusLight_t lights[ FPLUS_MAX_LIGHTS ];
	forwardPlusLampShadow_t lampShadows[ FPLUS_MAX_SHADOW_LAMPS ];
};

struct forwardPlusSkyData_t
{
	forwardPlusSkyData_t()
	{
		flBlend = 0.0f;
		flYawRotA_Deg = 0.0f;
		flYawRotB_Deg = 0.0f;
		flStarIntensity = 0.0f;
		flExposure = 1.0f;
		flCurTime = 0.0f;
		vecSunDir.Init( 0.0f, 0.0f, 1.0f, 0.018f );
		vecSunColor.Init( 1.0f, 0.95f, 0.85f, 1.0f );
		vecMoonDir.Init( 0.0f, 0.0f, -1.0f, 0.022f );
		vecMoonColor.Init( 0.35f, 0.45f, 0.65f, 0.5f );
		vecFlashDir.Init( 0.0f, 0.0f, 1.0f, 0.0f );
		vecZenithTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		vecHorizonTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		vecFogColor.Init( 0.5f, 0.55f, 0.6f, 0.0f );
		bSkyAIsHDR = false;
		bSkyBIsHDR = false;
		flSkyAHDRScale = 1.0f;
		flSkyBHDRScale = 1.0f;
	}

	float flBlend;				// 0..1 crossfade Sky A -> Sky B
	float flYawRotA_Deg;		// Azimuth yaw rotation (degrees) for Sky A
	float flYawRotB_Deg;		// Azimuth yaw rotation (degrees) for Sky B
	float flStarIntensity;		// 0..1 procedural twinkling starfield intensity at night
	float flExposure;			// Linear exposure multiplier
	float flCurTime;			// Time (s) for star twinkle
	Vector4D vecSunDir;			// xyz = unit dir to sun, w = disk angular radius (rad, ~0.018)
	Vector4D vecSunColor;		// rgb = linear HDR sun disk & glow color, w = glow intensity (0 = off)
	Vector4D vecMoonDir;		// xyz = unit dir to moon, w = disk angular radius (rad, ~0.022)
	Vector4D vecMoonColor;		// rgb = linear HDR moon disk & glow color, w = glow intensity (0 = off)
	Vector4D vecFlashDir;		// xyz = lightning flash world dir, w = flash intensity
	Vector4D vecZenithTint;		// rgb = zenith tint multiplier, w = overcastDesaturation (0..1)
	Vector4D vecHorizonTint;	// rgb = horizon tint multiplier, w = horizonFogHeight (0..1)
	Vector4D vecFogColor;		// rgb = linear horizon fog color, w = horizonFogBlend (0..1)
	bool bSkyAIsHDR;			// true when Sky A faces are Valve $hdrcompressedTexture (RGBS * 8.0)
	bool bSkyBIsHDR;			// true when Sky B faces are Valve $hdrcompressedTexture (RGBS * 8.0)
	float flSkyAHDRScale;		// Linear HDR multiplier for Sky A (default 1.0)
	float flSkyBHDRScale;		// Linear HDR multiplier for Sky B (default 1.0)
};

struct forwardPlusGIBlendData_t
{
	forwardPlusGIBlendData_t()
	{
		flTimeAlpha = 0.0f;
		flOvercastAlpha = 0.0f;
		flStaticLampScale = 1.0f;
		flGIScale = 1.0f;
		vecSkyTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		vecAtlasDims.Init( 1.0f, 1.0f, 1.0f, 1.0f );
	}

	float flTimeAlpha;			// 0..1 blend Slot A -> Slot B
	float flOvercastAlpha;		// 0..1 blend toward Overcast slot
	float flStaticLampScale;	// additive multiplier for optional static map lamp SH texture
	float flGIScale;			// overall indirect bounce scale
	Vector4D vecSkyTint;		// rgb = optional tint multiplier, w = hasStaticLamps (0/1)
	Vector4D vecAtlasDims;		// xy = atlasW, atlasH; zw = 1/atlasW, 1/atlasH
};

#include "tier0/memdbgon.h"

// The lamp field weights the two components of a single VRAD bake.
// Keep the texture alive on the client through the end of the level.
struct deferredBakeField_t
{
	deferredBakeField_t() : texture( NULL ), irradiance( NULL ), authored( 0.0f ), daylight( false )
	{
		origin.Init( 0, 0, 0, 0 );
		scale.Init( 0, 0, 0, 0 );
		gridOrigin.Init( 0, 0, 0, 0 );
		gridScale.Init( 0, 0, 0, 0 );
		gridMax.Init( 0, 0, 0, 0 );
		timeSlots.Init( 0, 0, 0, 0 );
		viewBounce.Init( 0, 0, 0, 0 );
		viewLobe.Init( 0, 0, 0, 0 );
	}
	ITexture *texture;
	Vector4D origin; // w = peak baked exterior light (0 for interior-only)
	Vector4D scale;  // world units to lattice coordinates
	ITexture *irradiance; // optional map-matched .fpgi, immutable while the level runs
	Vector4D gridOrigin; // w = time fraction
	Vector4D gridScale;  // w = overcast fraction
	Vector4D gridMax;    // w = probe intensity
	float authored; // blend to the map's own indoor or low-light VRAD reference
	Vector4D timeSlots;  // offsets of the two adjacent times, in pixels
	bool daylight; // RGB is coverage / power / window instead of packed neighbour pairs
	Vector4D viewBounce; // rgb = light on surrounding surfaces, w = strength
	Vector4D viewLobe;   // xyz viewmodel first moment, w legacy BSP sky luminance
};

// One render-thread snapshot for the local reflection probe. Texture
// references are held by the map or the shared time-of-day probe cache.
struct deferredProbeSample_t
{
	deferredProbeSample_t() : pA( NULL ), pB( NULL ), timed( false )
	{
		origin.Init( 0, 0, 0, 0 );
		mins.Init( 0, 0, 0, 0 );
		maxs.Init( 0, 0, 0, 0 );
	}
	ITexture *pA;
	ITexture *pB;
	Vector4D origin; // w = blend between the two time slots
	Vector4D mins;   // w = parallax correction
	Vector4D maxs;   // w = confidence
	bool timed;
};

struct deferredLocalProbe_t : public deferredProbeSample_t
{
	deferredLocalProbe_t() : combinedIBL( false ) {}
	deferredProbeSample_t previous;
	bool combinedIBL; // per-view decision, sent through the same queue as the probe
};

struct lightDataCommon_t
{
	lightDataCommon_t( size_t dataCount )
	{
		pFlData = new float[dataCount];
	}
	void DeleteThis()
	{
		delete[] pFlData;
		delete this;
	}

	float* pFlData;
	int numRows;
	int numShadowedCookied;
	int numShadowed;
	int numCookied;
	int numSimple;
};

#include "tier0/memdbgoff.h"

class IDeferredExtension : public IBaseInterface
{
public:
	virtual void EnableDeferredLighting() = 0;

	virtual void CommitCommonData( const Vector &origin,
								   const Vector &fwd,
								   const float &zNear, const float &zFar,
								   const VMatrix &matTFrustum
#if DEFCFG_BILATERAL_DEPTH_TEST
								,  const VMatrix &matWorldCameraDepthTex
#endif
																) = 0;

	virtual void CommitZScale( const float &zScale ) = 0;

	virtual void CommitShadowData_Ortho( const int &index, const shadowData_ortho_t &data ) = 0;
	virtual void CommitShadowData_Rain( const shadowData_ortho_t &data ) = 0;
	virtual void CommitShadowData_Proj( const int &index, const shadowData_proj_t &data ) = 0;
	virtual void CommitShadowData_General( const shadowData_general_t &data ) = 0;

	virtual void CommitVolumeData( const volumeData_t &data ) = 0;

	virtual void CommitRadiosityData( const radiosityData_t &data ) = 0;

	virtual void CommitLightData_Global( const lightData_Global_t &data ) = 0;
	virtual void CommitLightData_Common( lightDataCommon_t* pData ) = 0;

	virtual void CommitTexture_General( ITexture *pTexNormals, ITexture *pTexDepth,
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
		ITexture *pTexLightingCtrl,
#elif DEFCFG_DEFERRED_SHADING == 1
		ITexture *pTexAlbedo,
		ITexture *pTexSpecular,
#endif
		ITexture *pTexLightAccum ) = 0;
	virtual void CommitTexture_CascadedDepth( const int &index, ITexture *pTexShadowDepth ) = 0;
	virtual void CommitTexture_DualParaboloidDepth( const int &index, ITexture *pTexShadowDepth ) = 0;
	virtual void CommitTexture_ProjectedDepth( const int &index, ITexture *pTexShadowDepth ) = 0;
	virtual void CommitTexture_Cookie( const int &index, ITexture *pTexCookie ) = 0;
	virtual void CommitTexture_VolumePrePass( ITexture *pTexVolumePrePass ) = 0;
	virtual void CommitTexture_ShadowRadOutput_Ortho( ITexture *pAlbedo, ITexture *pNormal ) = 0;
	virtual void CommitTexture_Radiosity( ITexture *pTexRadBuffer0, ITexture *pTexRadBuffer1,
		ITexture *pTexRadNormal0, ITexture *pTexRadNormal1 ) = 0;

	// HL2RPM weather
	virtual void CommitWeatherData( const weatherData_t &data ) = 0;
	virtual void CommitWeatherCloudTextureValid( const bool &bValid ) = 0;
	virtual void CommitTexture_Weather( ITexture *pCloudTexture, ITexture *pCloudHistory, ITexture *pCloudRaw,
		ITexture *pCloudNoise, ITexture *pWeatherMap, ITexture *pRainMap ) = 0;

	// HL2RPM ambient occlusion
	virtual void CommitSSAOData( const ssaoData_t &data ) = 0;
	virtual void CommitTexture_SSAO( ITexture *pAO, ITexture *pBlur ) = 0;

	// HL2RPM: world -> screen texture coords of the main view (its G-buffer and light buffer),
	// and whether a planar reflection view (water, glass) is being drawn right now: the
	// composite of such a view reprojects into the main view's light buffer
	virtual void CommitMainViewToScreenTex( const VMatrix &matWorldToScreenTex ) = 0;
	virtual void CommitReflectionView( const bool &bReflection ) = 0;
	virtual void CommitMainViewSkySkip( const bool &bSkip ) = 0;

	// HL2RPM: the sun shadow atlas' caster depth as a readable R32F texture (PCSS blocker search)
	virtual void CommitTexture_CascadedDepthRaw( const int &index, ITexture *pTexDepthRaw ) = 0;

	// HL2RPM: camera sky visibility data (for indoor sunshaft dust / motes; GI removed)
	virtual void CommitGIData( const giData_t &data ) = 0;

	// HL2RPM: post-processing of the final frame
	virtual void CommitPostFXData( const postfxData_t &data ) = 0;

	// HL2RPM: what of the world each point light reaches (deferred_lightreach.cpp: traced free
	// distances, a cube of REACH_N x REACH_N per face and light) - lamps do not light through walls
	virtual void CommitTexture_LightReach( ITexture *pReach ) = 0;

	// HL2RPM: linear FP16 HDR scene pipeline state and scene-copy texture (SSR / glass / SSGI)
	virtual void CommitHDRSceneActive( const bool &bHDRScene ) = 0;
	virtual void CommitTexture_SceneCopy( ITexture *pSceneCopy ) = 0;

	// HL2RPM (Phase 3): Depth Pyramid, Dynamic Prefiltered Sky IBL, Unified 2-Tier SSR, Local Cubemap
	virtual void CommitTexture_DepthPyramid( ITexture *pDepthMip, ITexture *pDepthQuarter ) = 0;
	virtual void CommitTexture_ShaftLayer( int index, ITexture *pTexture ) = 0;
	virtual void CommitShaftFrame( const Vector4D &frame, const Vector &delta ) = 0;
	virtual void CommitDepthMipAtlasInfo( const Vector4D &vecInfo ) = 0;
	virtual void CommitTexture_SkyIBL( ITexture *pSkyIBLSrc, ITexture *pSkyIBL ) = 0;
	virtual void CommitTexture_SSR( ITexture *pSSR, ITexture *pSSRBlur ) = 0;
	virtual void CommitBakeField( const deferredBakeField_t &field ) = 0;
	virtual void CommitLocalProbe( const deferredLocalProbe_t &probe ) = 0;

	// HL2RPM (Phase 4): Half-Res Temporal Multi-Bounce SSGI render targets
	virtual void CommitTexture_SSGI( ITexture *pRaw, ITexture *pHistPrev, ITexture *pHistCur, ITexture *pDepthPrev, ITexture *pDenoised ) = 0;

	// HL2RPM: Half-Res Linear HDR Planar Puddle Reflection (world -> refl UV + plane Z/valid)
	virtual void CommitPuddlePlanarData( ITexture *pTexPuddleRefl, const VMatrix &matWorldToPuddleRefl, const Vector4D &vecPuddlePlane ) = 0;

	// HL2RPM: Active point & spot lights for off-screen planar reflection lighting (composite_ps30 REFLECTVIEW)
	virtual void CommitReflectLights( const reflectLightsData_t &data ) = 0;

	// HL2RPM: Real-time 360° dynamic camera environment probe (6-face atlas + GGX prefiltered octahedral IBL)
	virtual void CommitTexture_EnvProbe( ITexture *pEnvFaces, ITexture *pEnvIBLSrc, ITexture *pEnvIBL, bool bValid ) = 0;

	// HL2RPM: Linear FP16 HDR Temporal Anti-Aliasing (TAA)
	virtual void CommitTAAData( const taaData_t &data ) = 0;
	virtual void CommitTexture_TAA( ITexture *pHistPrev, ITexture *pDepthPrev ) = 0;

	// HL2RPM Forward+ Overhaul: Unified 4-CSM, .fpgi SH GI, Per-ToD PCC, Dynamic Lights, Dynamic Sky & Volumetrics
	virtual void CommitForwardPlusData( const forwardPlusData_t &data ) = 0;
	virtual void CommitForwardPlusLights( const forwardPlusLights_t &lights ) = 0;
	virtual void CommitForwardPlusSkyData( const forwardPlusSkyData_t &sky ) = 0;
	virtual void CommitForwardPlusGIBlendData( const forwardPlusGIBlendData_t &blend ) = 0;
	virtual void CommitForwardPlusTextures( ITexture *pCSMAtlas, ITexture *pLampAtlas, ITexture *pFPGIAtlas, ITexture *pRainMap ) = 0;
	virtual void CommitForwardPlusVolumTextures( ITexture *pSceneDepth, ITexture *pDepthQuarter, ITexture *pVolum0, ITexture *pVolum1 ) = 0;
	virtual void CommitForwardPlusCubemaps( ITexture *pCubeA, ITexture *pCubeB, float flBlend ) = 0;
	virtual void CommitForwardPlusGIBlendTextures( ITexture *pSlotA, ITexture *pSlotB, ITexture *pSlotOvercast, ITexture *pStaticLamps ) = 0;
	virtual void CommitForwardPlusSkyTextures( ITexture *const pSkyA[ FPLUS_SKYFACE_COUNT ], ITexture *const pSkyB[ FPLUS_SKYFACE_COUNT ] ) = 0;
};

#define DEFERRED_EXTENSION_VERSION "DeferredExtensionVersion044"

#ifdef STDSHADER_DX9_DLL_EXPORT

class CDeferredExtension : public IDeferredExtension
{
public:
	CDeferredExtension();
	~CDeferredExtension();

	virtual void EnableDeferredLighting();
	bool IsDeferredLightingEnabled() const;
	bool IsRadiosityEnabled() const;

	void CommitCommonData( const Vector &origin,
						   const Vector &fwd,
						   const float &zNear, const float &zFar,
						   const VMatrix &matTFrustum
#if DEFCFG_BILATERAL_DEPTH_TEST
						   , const VMatrix &matWorldCameraDepthTex
#endif
														);

	virtual void CommitZScale( const float &zScale );

	virtual void CommitShadowData_Ortho( const int &index, const shadowData_ortho_t &data );
	virtual void CommitShadowData_Rain( const shadowData_ortho_t &data );
	virtual void CommitShadowData_Proj( const int &index, const shadowData_proj_t &data );
	virtual void CommitShadowData_General( const shadowData_general_t &data );

	virtual void CommitVolumeData( const volumeData_t &data );
	virtual void CommitRadiosityData( const radiosityData_t &data );

	virtual void CommitLightData_Global( const lightData_Global_t &data );
	virtual void CommitLightData_Common( lightDataCommon_t* pData );

	virtual void CommitTexture_General( ITexture *pTexNormals, ITexture *pTexDepth,
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
		ITexture *pTexLightingCtrl,
#elif DEFCFG_DEFERRED_SHADING == 1
		ITexture *pTexAlbedo,
		ITexture *pTexSpecular,
#endif
		ITexture *pTexLightAccum );
	virtual void CommitTexture_CascadedDepth( const int &index, ITexture *pTexShadowDepth );
	virtual void CommitTexture_DualParaboloidDepth( const int &index, ITexture *pTexShadowDepth );
	virtual void CommitTexture_ProjectedDepth( const int &index, ITexture *pTexShadowDepth );
	virtual void CommitTexture_Cookie( const int &index, ITexture *pTexCookie );
	virtual void CommitTexture_VolumePrePass( ITexture *pTexVolumePrePass );
	virtual void CommitTexture_ShadowRadOutput_Ortho( ITexture *pAlbedo, ITexture *pNormal );
	virtual void CommitTexture_Radiosity( ITexture *pTexRadBuffer0, ITexture *pTexRadBuffer1,
		ITexture *pTexRadNormal0, ITexture *pTexRadNormal1 );

	virtual void CommitWeatherData( const weatherData_t &data );
	virtual void CommitWeatherCloudTextureValid( const bool &bValid );
	virtual void CommitTexture_Weather( ITexture *pCloudTexture, ITexture *pCloudHistory, ITexture *pCloudRaw,
		ITexture *pCloudNoise, ITexture *pWeatherMap, ITexture *pRainMap );

	virtual void CommitSSAOData( const ssaoData_t &data );
	virtual void CommitTexture_SSAO( ITexture *pAO, ITexture *pBlur );
	inline const ssaoData_t &GetSSAOData() { return m_dataSSAO; }

	virtual void CommitMainViewToScreenTex( const VMatrix &matWorldToScreenTex );
	virtual void CommitReflectionView( const bool &bReflection );
	virtual void CommitMainViewSkySkip( const bool &bSkip );
	inline float *GetMainViewToScreenTexBase() { return m_matMainViewToScreenTex.Base(); }
	inline bool IsReflectionView() const { return m_bReflectionView; }
	inline bool IsHDRReflection() const { return m_bReflectionHDR; }
	inline bool IsMainViewSkySkip() const { return m_bMainViewSkySkip; }

	virtual void CommitTexture_CascadedDepthRaw( const int &index, ITexture *pTexDepthRaw );

	virtual void CommitGIData( const giData_t &data );
	inline const giData_t &GetGIData() { return m_dataGI; }

	virtual void CommitPostFXData( const postfxData_t &data );
	inline const postfxData_t &GetPostFXData() { return m_dataPostFX; }

	virtual void CommitTexture_LightReach( ITexture *pReach );
	inline ITexture *GetTexture_LightReach() { return m_pTexLightReach; }

	virtual void CommitHDRSceneActive( const bool &bHDRScene );
	inline bool IsHDRSceneActive() const { return m_bHDRSceneActive; }

	virtual void CommitTexture_SceneCopy( ITexture *pSceneCopy );
	inline ITexture *GetTexture_SceneCopy() { return m_pTexSceneCopy; }

	virtual void CommitTexture_DepthPyramid( ITexture *pDepthMip, ITexture *pDepthQuarter );
	virtual void CommitTexture_ShaftLayer( int index, ITexture *pTexture );
	virtual void CommitShaftFrame( const Vector4D &frame, const Vector &delta );
	inline const Vector4D &GetShaftFrame() const { return m_vecShaftFrame; }
	inline const VMatrix &GetPreviousShaftMatrix() const { return m_matPreviousShaft; }
	virtual void CommitDepthMipAtlasInfo( const Vector4D &vecInfo );
	virtual void CommitTexture_SkyIBL( ITexture *pSkyIBLSrc, ITexture *pSkyIBL );
	virtual void CommitTexture_SSR( ITexture *pSSR, ITexture *pSSRBlur );
	virtual void CommitBakeField( const deferredBakeField_t &field );
	virtual void CommitLocalProbe( const deferredLocalProbe_t &probe );
	virtual void CommitTexture_SSGI( ITexture *pRaw, ITexture *pHistPrev, ITexture *pHistCur, ITexture *pDepthPrev, ITexture *pDenoised );
	virtual void CommitPuddlePlanarData( ITexture *pTexPuddleRefl, const VMatrix &matWorldToPuddleRefl, const Vector4D &vecPuddlePlane );
	virtual void CommitReflectLights( const reflectLightsData_t &data );
	virtual void CommitTexture_EnvProbe( ITexture *pEnvFaces, ITexture *pEnvIBLSrc, ITexture *pEnvIBL, bool bValid );
	virtual void CommitTAAData( const taaData_t &data );
	virtual void CommitTexture_TAA( ITexture *pHistPrev, ITexture *pDepthPrev );

	virtual void CommitForwardPlusData( const forwardPlusData_t &data );
	virtual void CommitForwardPlusLights( const forwardPlusLights_t &lights );
	virtual void CommitForwardPlusSkyData( const forwardPlusSkyData_t &sky );
	virtual void CommitForwardPlusGIBlendData( const forwardPlusGIBlendData_t &blend );
	virtual void CommitForwardPlusTextures( ITexture *pCSMAtlas, ITexture *pLampAtlas, ITexture *pFPGIAtlas, ITexture *pRainMap );
	virtual void CommitForwardPlusVolumTextures( ITexture *pSceneDepth, ITexture *pDepthQuarter, ITexture *pVolum0, ITexture *pVolum1 );
	virtual void CommitForwardPlusCubemaps( ITexture *pCubeA, ITexture *pCubeB, float flBlend );
	virtual void CommitForwardPlusGIBlendTextures( ITexture *pSlotA, ITexture *pSlotB, ITexture *pSlotOvercast, ITexture *pStaticLamps );
	virtual void CommitForwardPlusSkyTextures( ITexture *const pSkyA[ FPLUS_SKYFACE_COUNT ], ITexture *const pSkyB[ FPLUS_SKYFACE_COUNT ] );

	inline const forwardPlusData_t &GetForwardPlusData() const { return m_dataFPlus; }
	inline const forwardPlusLights_t &GetForwardPlusLights() const { return m_dataFPlusLights; }
	inline const forwardPlusSkyData_t &GetForwardPlusSkyData() const { return m_dataFPlusSky; }
	inline const forwardPlusGIBlendData_t &GetForwardPlusGIBlendData() const { return m_dataFPlusGIBlend; }
	inline ITexture *GetTexture_FPlusCSMAtlas() { return m_pTexFPlusCSMAtlas; }
	inline ITexture *GetTexture_FPlusLampAtlas() { return m_pTexFPlusLampAtlas; }
	inline ITexture *GetTexture_FPlusGIAtlas() { return m_pTexFPlusGIAtlas; }
	inline ITexture *GetTexture_FPlusRainMap() { return m_pTexFPlusRainMap; }
	inline ITexture *GetTexture_FPlusSceneDepth() { return m_pTexFPlusSceneDepth; }
	inline ITexture *GetTexture_FPlusDepthQuarter() { return m_pTexFPlusDepthQuarter; }
	inline ITexture *GetTexture_FPlusVolum0() { return m_pTexFPlusVolum0; }
	inline ITexture *GetTexture_FPlusVolum1() { return m_pTexFPlusVolum1; }
	inline ITexture *GetTexture_FPlusCubeA() { return m_pTexFPlusCubeA; }
	inline ITexture *GetTexture_FPlusCubeB() { return m_pTexFPlusCubeB; }
	inline float GetForwardPlusCubeBlend() const { return m_flFPlusCubeBlend; }
	inline ITexture *GetTexture_FPlusGISlotA() { return m_pTexFPlusGISlotA; }
	inline ITexture *GetTexture_FPlusGISlotB() { return m_pTexFPlusGISlotB; }
	inline ITexture *GetTexture_FPlusGIOvercast() { return m_pTexFPlusGIOvercast; }
	inline ITexture *GetTexture_FPlusGIStaticLamps() { return m_pTexFPlusGIStaticLamps; }
	inline ITexture *GetTexture_FPlusSkyA( int iFace ) { return ( iFace >= 0 && iFace < FPLUS_SKYFACE_COUNT ) ? m_pTexFPlusSkyA[ iFace ] : NULL; }
	inline ITexture *GetTexture_FPlusSkyB( int iFace ) { return ( iFace >= 0 && iFace < FPLUS_SKYFACE_COUNT ) ? m_pTexFPlusSkyB[ iFace ] : NULL; }

	inline const taaData_t &GetTAAData() const { return m_dataTAA; }
	bool PrepareTreeMotion( const float *pWind, float *pPrevious );
	inline ITexture *GetTexture_TAAHistPrev() { return m_pTexTAAHistPrev; }
	inline ITexture *GetTexture_TAADepthPrev() { return m_pTexTAADepthPrev; }

	inline ITexture *GetTexture_DepthMip() { return m_pTexDepthMip; }
	inline ITexture *GetTexture_ShaftLayer( int index ) { return m_pTexShaftLayers[index]; }
	inline ITexture *GetTexture_DepthQuarter() { return m_pTexDepthQuarter; }
	inline const Vector4D &GetDepthMipAtlasInfo() const { return m_vecDepthMipAtlasInfo; }
	inline ITexture *GetTexture_SkyIBLSrc() { return m_pTexSkyIBLSrc; }
	inline ITexture *GetTexture_SkyIBL() { return m_pTexSkyIBL; }
	inline ITexture *GetTexture_SSR() { return m_pTexSSR; }
	inline ITexture *GetTexture_SSRBlur() { return m_pTexSSRBlur; }
	inline const deferredBakeField_t &GetBakeField() const { return m_BakeField; }
	inline const deferredLocalProbe_t &GetLocalProbe() const { return m_LocalProbe; }
	inline ITexture *GetTexture_SSGIRaw() { return m_pTexSSGIRaw; }
	inline ITexture *GetTexture_SSGIHistPrev() { return m_pTexSSGIHistPrev; }
	inline ITexture *GetTexture_SSGIHistCur() { return m_pTexSSGIHistCur; }
	inline ITexture *GetTexture_SSGIDepthPrev() { return m_pTexSSGIDepthPrev; }
	inline ITexture *GetTexture_SSGIDenoised() { return m_pTexSSGIDenoised; }
	inline ITexture *GetTexture_PuddleRefl() { return m_pTexPuddleRefl; }
	inline float *GetPuddleReflWorldToTexBase() { return m_matWorldToPuddleRefl.Base(); }
	inline const Vector4D &GetPuddlePlanarParams() const { return m_vecPuddlePlane; }
	inline const reflectLightsData_t &GetReflectLights() const { return m_dataReflectLights; }
	inline ITexture *GetTexture_EnvFaces() { return m_pTexEnvFaces; }
	inline ITexture *GetTexture_EnvIBLSrc() { return m_pTexEnvIBLSrc; }
	inline ITexture *GetTexture_EnvIBL() { return m_pTexEnvIBL; }
	inline bool IsEnvProbeValid() const { return m_bEnvProbeValid; }

	inline ITexture *GetTexture_ShadowDepthRaw_Ortho( const int &index ) { return m_pTexShadowDepthRaw_Ortho[ index ]; }
	inline ITexture *GetTexture_SSAO() { return m_pTexSSAO; }
	inline ITexture *GetTexture_SSAOBlur() { return m_pTexSSAOBlur; }

	inline const weatherData_t &GetWeatherData() { return m_dataWeather; }
	inline ITexture *GetTexture_Clouds() { return m_pTexClouds; }
	inline ITexture *GetTexture_CloudHistory() { return m_pTexCloudHistory; }
	inline ITexture *GetTexture_CloudRaw() { return m_pTexCloudRaw; }
	inline ITexture *GetTexture_CloudNoise() { return m_pTexCloudNoise; }
	inline ITexture *GetTexture_WeatherMap() { return m_pTexWeatherMap; }
	inline ITexture *GetTexture_RainMap() { return m_pTexRainMap; }

	inline float *GetOriginBase();
	inline float *GetForwardBase();
	inline const float &GetZDistNear();
	inline const float &GetZDistFar();
	inline float GetZScale();
	inline float *GetFrustumDeltaBase();
#if DEFCFG_BILATERAL_DEPTH_TEST
	inline float *GetWorldToCameraDepthTexBase();
#endif

	inline int GetNumActiveLights_ShadowedCookied();
	inline int GetNumActiveLights_Shadowed();
	inline int GetNumActiveLights_Cookied();
	inline int GetNumActiveLights_Simple();
	inline float *GetActiveLightData();
	inline int GetActiveLights_NumRows();

	inline const shadowData_ortho_t &GetShadowData_Ortho( const int &index );
	inline const shadowData_ortho_t &GetShadowData_Rain() { return m_dataRainShadow; }
	inline const shadowData_proj_t &GetShadowData_Proj( const int &index );
	inline const shadowData_general_t &GetShadowData_General();

	inline const volumeData_t &GetVolumeData();
	inline const radiosityData_t &GetRadiosityData();

	inline const lightData_Global_t &GetLightData_Global();

	inline ITexture *GetTexture_Normals();
	inline ITexture *GetTexture_Depth();
	inline ITexture *GetTexture_LightAccum();
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
	inline ITexture *GetTexture_LightCtrl();
#elif DEFCFG_DEFERRED_SHADING == 1
	inline ITexture *GetTexture_Albedo();
	inline ITexture *GetTexture_Specular();
	inline ITexture *GetTexture_Material() { return m_pTexSpecular; }
#endif
	inline ITexture *GetTexture_ShadowDepth_Ortho( const int &index );
	inline ITexture *GetTexture_ShadowDepth_DP( const int &index );
	inline ITexture *GetTexture_ShadowDepth_Proj( const int &index );
	inline ITexture *GetTexture_Cookie( const int &index );
	inline ITexture *GetTexture_VolumePrePass();
	inline ITexture *GetTexture_ShadowRad_Ortho_Albedo();
	inline ITexture *GetTexture_ShadowRad_Ortho_Normal();
	inline ITexture *GetTexture_RadBuffer( const int &index );
	inline ITexture *GetTexture_RadNormal( const int &index );

private:
	bool m_bDefLightingEnabled;

	Vector4D m_vecOrigin;
	Vector4D m_vecForward;
	float m_flZDists[3];
	VMatrix m_matTFrustumD;
	VMatrix m_matMainViewToScreenTex;
	bool m_bReflectionView;
	bool m_bReflectionHDR;
	bool m_bMainViewSkySkip;
#if DEFCFG_BILATERAL_DEPTH_TEST
	VMatrix m_matWorldCameraDepthTex;
#endif

	shadowData_ortho_t m_dataOrtho[ SHADOW_NUM_CASCADES ];
	shadowData_ortho_t m_dataRainShadow;
	shadowData_proj_t m_dataProj[ MAX_SHADOW_PROJ ];
	shadowData_general_t m_dataGeneral;

	volumeData_t m_dataVolume;
	radiosityData_t m_dataRadiosity;

	lightData_Global_t m_globalLight;
	lightDataCommon_t *m_pflCommonLightData;
	int m_iCommon_NumRows;
	int m_iNumCommon_ShadowedCookied;
	int m_iNumCommon_Shadowed;
	int m_iNumCommon_Cookied;
	int m_iNumCommon_Simple;

	ITexture *m_pTexNormals;
	ITexture *m_pTexDepth;
	ITexture *m_pTexLightAccum;
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
	ITexture *m_pTexLightCtrl;
#elif DEFCFG_DEFERRED_SHADING == 1
	ITexture *m_pTexAlbedo;
	ITexture *m_pTexSpecular;
#endif
	ITexture *m_pTexShadowDepth_Ortho[ MAX_SHADOW_ORTHO ];
	ITexture *m_pTexShadowDepthRaw_Ortho[ MAX_SHADOW_ORTHO ];
	ITexture *m_pTexShadowDepth_DP[ MAX_SHADOW_DP ];
	ITexture *m_pTexShadowDepth_Proj[ MAX_SHADOW_PROJ ];
	ITexture *m_pTexCookie[ NUM_COOKIE_SLOTS ];
	ITexture *m_pTexVolumePrePass;
	ITexture *m_pTexShadowRad_Ortho[ 2 ];
	ITexture *m_pTexRadBuffer[ 2 ];
	ITexture *m_pTexRadNormal[ 2 ];

	weatherData_t m_dataWeather;
	ITexture *m_pTexClouds;
	ITexture *m_pTexCloudHistory;
	ITexture *m_pTexCloudRaw;
	ITexture *m_pTexCloudNoise;
	ITexture *m_pTexWeatherMap;
	ITexture *m_pTexRainMap;

	ssaoData_t m_dataSSAO;
	ITexture *m_pTexSSAO;
	ITexture *m_pTexSSAOBlur;

	giData_t m_dataGI;

	postfxData_t m_dataPostFX;

	ITexture *m_pTexLightReach;

	bool m_bHDRSceneActive;
	ITexture *m_pTexSceneCopy;

	ITexture *m_pTexDepthMip;
	ITexture *m_pTexShaftLayers[6]; // two interval pairs plus one scratch pair
	Vector4D m_vecShaftFrame; // destination, temporal confidence, quarter-to-full texel offset
	VMatrix m_matPreviousShaft, m_matCurrentShaft;
	ITexture *m_pTexDepthQuarter;
	Vector4D m_vecDepthMipAtlasInfo;
	ITexture *m_pTexSkyIBLSrc;
	ITexture *m_pTexSkyIBL;
	ITexture *m_pTexSSR;
	ITexture *m_pTexSSRBlur;
	deferredBakeField_t m_BakeField;
	deferredLocalProbe_t m_LocalProbe;
	ITexture *m_pTexSSGIRaw;
	ITexture *m_pTexSSGIHistPrev;
	ITexture *m_pTexSSGIHistCur;
	ITexture *m_pTexSSGIDepthPrev;
	ITexture *m_pTexSSGIDenoised;
	ITexture *m_pTexPuddleRefl;
	VMatrix m_matWorldToPuddleRefl;
	Vector4D m_vecPuddlePlane;
	reflectLightsData_t m_dataReflectLights;
	ITexture *m_pTexEnvFaces;
	ITexture *m_pTexEnvIBLSrc;
	ITexture *m_pTexEnvIBL;
	bool m_bEnvProbeValid;
	taaData_t m_dataTAA;
	// XY wind, Z animation clock. W = 0 absent, 1 first sample, 2 with motion.
	Vector4D m_vecSwayPrevious, m_vecSwayCurrent;
	ITexture *m_pTexTAAHistPrev;
	ITexture *m_pTexTAADepthPrev;

	forwardPlusData_t m_dataFPlus;
	forwardPlusLights_t m_dataFPlusLights;
	forwardPlusSkyData_t m_dataFPlusSky;
	forwardPlusGIBlendData_t m_dataFPlusGIBlend;
	ITexture *m_pTexFPlusCSMAtlas;
	ITexture *m_pTexFPlusLampAtlas;
	ITexture *m_pTexFPlusGIAtlas;
	ITexture *m_pTexFPlusRainMap;
	ITexture *m_pTexFPlusSceneDepth;
	ITexture *m_pTexFPlusDepthQuarter;
	ITexture *m_pTexFPlusVolum0;
	ITexture *m_pTexFPlusVolum1;
	ITexture *m_pTexFPlusCubeA;
	ITexture *m_pTexFPlusCubeB;
	float m_flFPlusCubeBlend;
	ITexture *m_pTexFPlusGISlotA;
	ITexture *m_pTexFPlusGISlotB;
	ITexture *m_pTexFPlusGIOvercast;
	ITexture *m_pTexFPlusGIStaticLamps;
	ITexture *m_pTexFPlusSkyA[ FPLUS_SKYFACE_COUNT ];
	ITexture *m_pTexFPlusSkyB[ FPLUS_SKYFACE_COUNT ];
};

float *CDeferredExtension::GetOriginBase()
{
	return m_vecOrigin.Base();
}
float *CDeferredExtension::GetForwardBase()
{
	return m_vecForward.Base();
}
const float &CDeferredExtension::GetZDistNear()
{
	return m_flZDists[0];
}
const float &CDeferredExtension::GetZDistFar()
{
	return m_flZDists[1];
}
float CDeferredExtension::GetZScale()
{
	return m_flZDists[2];
}
float *CDeferredExtension::GetFrustumDeltaBase()
{
	return m_matTFrustumD.Base();
}

#if DEFCFG_BILATERAL_DEPTH_TEST
float *CDeferredExtension::GetWorldToCameraDepthTexBase()
{
	return m_matWorldCameraDepthTex.Base();
}
#endif
const shadowData_ortho_t &CDeferredExtension::GetShadowData_Ortho( const int &index )
{
	Assert( index >= 0 && index < SHADOW_NUM_CASCADES );
	return m_dataOrtho[ index ];
}
const shadowData_proj_t &CDeferredExtension::GetShadowData_Proj( const int &index )
{
	Assert( index >= 0 && index < MAX_SHADOW_PROJ );
	return m_dataProj[ index ];
}
const shadowData_general_t &CDeferredExtension::GetShadowData_General()
{
	return m_dataGeneral;
}

const lightData_Global_t &CDeferredExtension::GetLightData_Global()
{
	return m_globalLight;
}

const volumeData_t &CDeferredExtension::GetVolumeData()
{
	return m_dataVolume;
}

const radiosityData_t &CDeferredExtension::GetRadiosityData()
{
	return m_dataRadiosity;
}

int CDeferredExtension::GetNumActiveLights_ShadowedCookied()
{
	return m_iNumCommon_ShadowedCookied;
}
int CDeferredExtension::GetNumActiveLights_Shadowed()
{
	return m_iNumCommon_Shadowed;
}
int CDeferredExtension::GetNumActiveLights_Cookied()
{
	return m_iNumCommon_Cookied;
}
int CDeferredExtension::GetNumActiveLights_Simple()
{
	return m_iNumCommon_Simple;
}
float *CDeferredExtension::GetActiveLightData()
{
	if ( m_pflCommonLightData )
		return m_pflCommonLightData->pFlData;
	return NULL;
}
int CDeferredExtension::GetActiveLights_NumRows()
{
	return m_iCommon_NumRows;
}
ITexture *CDeferredExtension::GetTexture_Normals()
{
	return m_pTexNormals;
}
ITexture *CDeferredExtension::GetTexture_Depth()
{
	return m_pTexDepth;
}
ITexture *CDeferredExtension::GetTexture_LightAccum()
{
	return m_pTexLightAccum;
}
#if ( DEFCFG_LIGHTCTRL_PACKING == 0 )
ITexture *CDeferredExtension::GetTexture_LightCtrl()
{
	return m_pTexLightCtrl;
}
#elif DEFCFG_DEFERRED_SHADING == 1
ITexture *CDeferredExtension::GetTexture_Albedo()
{
	return m_pTexAlbedo;
}
ITexture *CDeferredExtension::GetTexture_Specular()
{
	return m_pTexSpecular;
}
#endif
ITexture *CDeferredExtension::GetTexture_ShadowDepth_Ortho( const int &index )
{
	Assert( index >= 0 && index < MAX_SHADOW_ORTHO );
	return m_pTexShadowDepth_Ortho[index];
}
ITexture *CDeferredExtension::GetTexture_ShadowDepth_DP( const int &index )
{
	Assert( index >= 0 && index < MAX_SHADOW_DP );
	return m_pTexShadowDepth_DP[index];
}
ITexture *CDeferredExtension::GetTexture_ShadowDepth_Proj( const int &index )
{
	Assert( index >= 0 && index < MAX_SHADOW_PROJ );
	return m_pTexShadowDepth_Proj[index];
}
ITexture *CDeferredExtension::GetTexture_Cookie( const int &index )
{
	Assert( index >= 0 && index < NUM_COOKIE_SLOTS );
	return m_pTexCookie[index];
}
ITexture *CDeferredExtension::GetTexture_VolumePrePass()
{
	return m_pTexVolumePrePass;
}
ITexture *CDeferredExtension::GetTexture_ShadowRad_Ortho_Albedo()
{
	return m_pTexShadowRad_Ortho[0];
}
ITexture *CDeferredExtension::GetTexture_ShadowRad_Ortho_Normal()
{
	return m_pTexShadowRad_Ortho[1];
}
ITexture *CDeferredExtension::GetTexture_RadBuffer( const int &index )
{
	Assert( index >= 0 && index < 2 );
	return m_pTexRadBuffer[index];
}
ITexture *CDeferredExtension::GetTexture_RadNormal( const int &index )
{
	Assert( index >= 0 && index < 2 );
	return m_pTexRadNormal[index];
}
#endif

#ifdef CLIENT_DLL
bool ConnectDeferredExt();
void ShutdownDeferredExt();

extern IDeferredExtension *GetDeferredExt();
#else
extern CDeferredExtension __g_defExt;
FORCEINLINE CDeferredExtension *GetDeferredExt()
{
	return &__g_defExt;
}
#endif

#endif
