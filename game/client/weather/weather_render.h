//========= HL2RPM ============================================================//
//
// Purpose: Weather rendering passes for the deferred renderer.
//
// Frame order (see CDeferredViewRender):
//   G-buffer -> [rain occlusion map] -> shadows + lighting -> WeatherRender_CommitFrame
//   -> WeatherRender_Clouds (screen-space volumetric clouds, temporal)
//   -> composite (sky shader draws atmosphere + clouds + moon/stars;
//                 WeatherRender_PostOpaque: wet surfaces, puddles, height fog)
//   -> translucents -> WeatherRender_Rain (after resolve for TAA)
//   -> volumetrics (WeatherRender_SunShafts: shadow-map raymarched sun rays)
//
//=============================================================================//

#ifndef WEATHER_RENDER_H
#define WEATHER_RENDER_H
#pragma once

class CViewSetup;
class ITexture;
class VMatrix;
class Vector4D;
struct lightData_Global_t;

// procedural noise (weather_noise.cpp)
ITexture *GetWeatherTexture_CloudNoise();
ITexture *GetWeatherTexture_WeatherMap();
void ShutdownWeatherTextures();

// render targets, created from InitDeferredRTs()
void InitWeatherRTs();
ITexture *GetWeatherRT_Clouds( int index );
ITexture *GetWeatherRT_RainMapDepth();
ITexture *GetWeatherRT_RainMapDummy();
int GetWeatherRainMapResolution();

// quality (driven by the graphics settings)
int WeatherRender_GetCloudQuality();	// 0 off .. 3 high
int WeatherRender_GetSunShaftQuality();	// 0 off .. 3 high
// Top surfaces of world and inline model window brushes, in model space.
void WeatherRender_ClearGlassShelters();
void WeatherRender_AddGlassShelter( int model, const Vector &a, const Vector &b, const Vector &c );

bool WeatherRender_UseParticleRain();
float WeatherRender_ParticleRainScale();
void WeatherRender_RelightSmoke( const Vector &pos, Vector &color );
float WeatherRender_TunnelGlow();
void WeatherRender_SetBrushPlateLighting( bool entities );
bool WeatherRender_WantsRain();
bool WeatherRender_WantsRainMap();
bool WeatherRender_NeedsDropScene();
// illuminance of the light the sky LUT is built for (untinted sun, or the moon at night)
float WeatherRender_GetSkyLightIlluminance();

// per frame
// the global light before a lightning flash takes it over (sky and clouds keep the sun / moon)
void WeatherRender_SetSkyLight( const lightData_Global_t &light );
Vector WeatherRender_GetSkyLightDiffuse();
void WeatherRender_CommitFrame( const CViewSetup &view, const lightData_Global_t &light );
void WeatherRender_PrepareRain();
void WeatherRender_WetGBuffer( const CViewSetup &view );
void WeatherRender_SurfaceDebug( const CViewSetup &view );
void DeferredBuildDepthPyramid( const CViewSetup &view );
void DeferredUpdateSkyIBL();
void DeferredUpdateEnvProbeIBL();
void DeferredRenderIBLSSR( const CViewSetup &view, bool bFuseFog = false, bool bUseSceneHalf = false );
void WeatherRender_Clouds( const CViewSetup &view, bool bProjectSky = true, int interval = 1 );
void WeatherRender_SetCloudTextureValid( bool bValid );
bool WeatherRender_IsCloudTextureValid();
// Uses the same transitions, direction blend and fog_override values as Forward.
struct DeferredMapFog_t
{
	float color[4], sky[4], spans[4];
};
bool ReadDeferredMapFog( DeferredMapFog_t &out );
bool WeatherRender_UsesMapFog();
bool WeatherRender_CanFusePostOpaque();
void WeatherRender_PostOpaque( const CViewSetup &view );
void WeatherRender_NotifySmoke();
bool WeatherRender_ParticleAir( const CViewSetup &view );
bool WeatherRender_DeferRain();
void WeatherRender_Rain( bool resolved );
// where the sun (or the moon) is in the main view this frame (screen uv, y down) and its
// direction; false when it is behind the camera or there is no weather
bool WeatherRender_GetSunScreenPos( Vector2D &vecScreen, Vector &vecDir );
// HL2RPM: how far one radian of angle moves on screen there (uv, x and y) - the sky around the sun
// is looked up in the depth buffer (deferred_postfx.cpp)
Vector2D WeatherRender_GetSunScreenScale();
void WeatherRender_Lightning( const CViewSetup &view );	// visible channel of a strike
// True if the shared RGB volume buffer received light and still needs blending.
// A valid depth integral can coexist with an empty legacy volume buffer.
bool WeatherRender_SunShafts( const CViewSetup &view, ITexture *pTarget, bool clearTarget, float &shaftFade );
bool WeatherRender_IsGodRaysVisible();
float WeatherRender_GetSunShaftNightFade( const CViewSetup &view );
void WeatherRender_SetCommittedGlobalLight( const lightData_Global_t &light );
void WeatherRender_SetShaftsVisible( bool bVisible );
bool WeatherRender_IsShaftsVisible();

// rain occlusion map (top-down depth), rendered by CDeferredViewRender
bool WeatherRender_RainProjection( Vector4D &translationAndSize );
void WeatherRender_InvalidateRainMap();
bool WeatherRender_ShouldUpdateRainMap( const CViewSetup &view, Vector &vecCenter, float &flSize );
void WeatherRender_OnRainMapRendered( const VMatrix &matWorldToTexture, const Vector &vecCenter, float flSize, float flZFar );

void WeatherRender_LevelInit();
void WeatherRender_LightingCut();

// the map's 3D skybox fog color is for its static daylight: replaced by the weather
// fog (gamma space) when the dynamic weather runs; false otherwise
bool WeatherRender_GetSkyboxFogColor( float *pColor );
float WeatherRender_GetSkyboxFogMaxDensity();

// The weather's height fog as the engine's linear fog (start / end / max density) for what is
// drawn after the weather pass - water, particles, glass, translucent models. false = no fog.
bool WeatherRender_GetForwardFog( float &flStart, float &flEnd, float &flMaxDensity );

// Weather + active HL2/EP1/EP2 skybox 3-way color grading parameters for hl2rpm_postfx:
//   outShadowLift:   rgb = shadow tint (1 = identity), w = shadow lift (0 = identity)
//   outMidVibrance:  rgb = midtone tint (1 = identity), w = selective vibrance (0 = identity)
//   outHighContrast: rgb = highlight tint (1 = identity), w = linear pivot contrast (1 = identity)
void Weather_GetColorGradeParams( Vector4D &outShadowLift, Vector4D &outMidVibrance, Vector4D &outHighContrast );

#endif // WEATHER_RENDER_H
