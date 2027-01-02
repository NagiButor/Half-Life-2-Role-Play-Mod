#ifndef MERIDIAN_SURFACE_AIR_FXC_H
#define MERIDIAN_SURFACE_AIR_FXC_H
// The opaque depth texture contains the wall or sky *behind* these pixels.
// Match WEATHER_POST in world units at the actual surface, after lighting.
// Only bind in passes where the reflection table and main depth are free.
#define MERIDIAN_SURFACE_AIR 1
#include "hl2rpm_sky_fxc.h"
#ifndef MERIDIAN_SURFACE_LUT
#define MERIDIAN_SURFACE_LUT s3
#endif
sampler sSkyView : register( MERIDIAN_SURFACE_LUT );
const float4 g_AirView : register( c128 ); // x = sky scale, -1 main, 0 stock fog. y = exempt from range fog, z = additive
const float4 g_vecFog           : register( c130 );
const float4 g_vecFogColor      : register( c131 );
const float4 g_vecSkyZenith     : register( c132 );
const float4 g_vecSkyHorizon    : register( c133 );
const float4 g_vecLightDir      : register( c134 );
const float4 g_vecLightColor    : register( c135 );
const float4 g_vecFlags         : register( c140 );
const float4 g_vecFogPre        : register( c141 );
const float4 g_vecAerialParams  : register( c146 );
const float4 g_vecAerialCtrl    : register( c147 );
const float4 g_Panorama : register( c161 );
const float4 g_vecSkyAtmo0      : register( c148 );
const float4 g_vecSkyAtmo1      : register( c149 );
const float4 g_vecSkyAtmo2      : register( c150 );
const float4 g_vecSkyAtmo3      : register( c151 );
const float4 g_vecSkyAtmo4      : register( c152 );
const float4 g_vecSkyAtmo5      : register( c153 );
const float4 g_vecSkyAtmo6      : register( c154 );
const float4 g_vecSkyAtmo7      : register( c155 );
const float4 g_MapColor : register( c162 );
const float4 g_MapSky : register( c163 );
const float4 g_MapSpans : register( c164 );
const float4 g_MapMix : register( c165 );
#include "meridian_fog_fxc.h"
#include "meridian_atmosphere_fxc.h"
sampler sRoofMap : register( s11 );
const float4 g_matRainMap[3] : register( c136 );
const float4 g_Roof : register( c142 );
#include "meridian_roof_fxc.h"

float4 MeridianSurfaceLayer( float3 origin, float3 pos )
{
	bool sky = g_AirView.x > 0.0f;
	float3 toPoint = ( pos - origin ) * abs( g_AirView.x );
	float dist = length( toPoint );
	// Match the post pass when a BSP starts its range before the
	// weather near ramp. Only covered rays need the roof lookup.
	const bool range = !sky && g_AirView.y < 0.5f && g_MapMix.w > 0.0f && dist * g_MapSpans.y > g_MapSpans.x;
	[branch] if ( !range && ( ( g_vecFog.x <= 0.001f && dist <= g_vecAerialParams.z )
		|| ( g_vecFog.x <= 0.20f && dist <= min( 80.0f, g_vecAerialParams.z ) ) ) )
		return g_AirView.y > 0.5f ? float4( 0, 0, 0, 1 ) :
			MeridianBlendFog( float4( 0, 0, 0, 1 ), dist, sky );
	float mask = 1.0f;
	[branch] if ( !sky && g_vecAerialCtrl.x < 0.565f )
	{
		float cam = smoothstep( 0.04f, 0.48f, g_vecAerialCtrl.x * 0.85f );
		[branch] if ( g_Roof.w > 0.0f )
			mask = MeridianRoofVisibility( origin, toPoint, cam );
		else
			mask = max( cam, smoothstep( 0.04f, 0.48f, smoothstep( 1200.0f, 3200.0f, dist ) ) );
	}
	return MeridianAtmosphere( toPoint / max( dist, 1e-3f ), dist, toPoint.z, sky, mask, g_AirView.y > 0.5f );
}

// Projected W is linear camera depth in both the CPU particle
// manager and the normal world-space sprite draw. The jittered
// frustum follows the current view, including a 3D sky camera.
const float3 g_EffectEye : register( c166 );
const float3 g_EffectCenter : register( c167 );
const float3 g_EffectRight : register( c168 );
const float3 g_EffectUp : register( c169 );

#if MERIDIAN_SAMPLE_GRID
#include "meridian_particle_air_fxc.h"
#endif
float3 MeridianEffectAir( float3 color, float2 uv, float viewZ )
{
#if MERIDIAN_SAMPLE_GRID
	// Only use current-view samples. Above the last layer, inside a
	// sky camera, or with different material fog flags, integrate exactly.
	[branch] if ( g_ParticleAirGrid.x > 0.0f && g_AirView.x < 0.0f && viewZ < 13700.0f
		&& ( g_AirView.y < 0.5f || g_MapMix.x + g_MapMix.w <= 0.0f ) )
	{
		float4 grid = MeridianParticleLayer( uv, viewZ );
		return color * grid.a + ( g_AirView.z > 0.5f ? 0.0f : grid.rgb );
	}
#endif
	float2 clipXY = ( uv - 0.5f ) * float2( 2, -2 );
	float3 ray = g_EffectCenter + g_EffectRight * clipXY.x + g_EffectUp * clipXY.y;
	// Additive light contributes no scatter. Straight-alpha smoke
	// covers the background and needs the usual in-scattering.
	float4 layer = MeridianSurfaceLayer( g_EffectEye, g_EffectEye + ray * viewZ );
	return color * layer.a + ( g_AirView.z > 0.5f ? 0.0f : layer.rgb );
}

float3 MeridianSurfaceAir( float3 color, float3 origin, float3 pos )
{
	float4 layer = MeridianSurfaceLayer( origin, pos );
	return color * layer.a + layer.rgb;
}
#endif
