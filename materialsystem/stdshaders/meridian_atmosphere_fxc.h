// Atmospheric transport, before source-alpha blending. Input ray and distance
// are in main-world units, also when drawing a scaled 3D sky camera.
#ifndef MERIDIAN_ATMOSPHERE_FXC_H
#define MERIDIAN_ATMOSPHERE_FXC_H
#include "meridian_layer_height_fxc.h"

float4 MeridianAtmosphere( float3 rd, float dist, float pointHeight, bool bSkybox, float outdoorMask, bool noRangeFog )
{
	float4 result = float4( 0, 0, 0, 1 );
	const float dFog = MeridianAirDistance( dist, bSkybox );
	float dzFog = bSkybox ? max( rd.z * dFog, -600.0f ) : pointHeight;

	float tauHeight = 0.0f;
	if ( g_vecFog.x > 0.0f )
	{
		float k = MeridianLayerFalloff( g_vecFog.y ) * 0.001f;
		float kdz = max( k * dzFog, -4.0f );
		float shape = ( abs( kdz ) > 1e-4f ) ? ( 1.0f - exp2( -kdz * 1.44269504f ) ) / kdz : 1.0f;
		// Smooth near-distance ramp keeps immediate foreground (0..180u) crystal clear unless dense fog
		float nearFogClear = lerp( smoothstep( 80.0f, 420.0f, dFog ), 1.0f, g_vecFogPre.y );
		tauHeight = g_vecFogPre.x * dFog * shape * nearFogClear;
	}

	float tauAerial = 0.0f;
	if ( g_vecAerialParams.x > 0.0f )
	{
		float nearT = saturate( ( dFog - g_vecAerialParams.z ) * g_vecAerialParams.w );
		float nearRamp = nearT * nearT * ( 3.0f - 2.0f * nearT );
		float dEff = dFog * nearRamp;

		float ka = max( g_vecAerialParams.y * 0.001f, 1e-6f );
		float kadz = clamp( ka * dzFog, -2.0f, 8.0f );
		float shapeA = ( abs( kadz ) > 1e-4f ) ? ( 1.0f - exp2( -kadz * 1.44269504f ) ) / kadz : 1.0f;
		tauAerial = ( g_vecAerialParams.x * 0.001f ) * dEff * shapeA;
	}

#if !CAMERA_OUTDOOR
	// Mix optical depths. Only the covered part of the ray receives
	// the indoor extinction floor and the indoor scattering colour.
	// Weighting both by the open fraction made a longer ray into a
	// doorway brighter at the entrance than at the back wall.
	float openTau = ( tauHeight + tauAerial ) * outdoorMask;
	tauHeight *= lerp( g_vecFogPre.z, 1.0f, outdoorMask );
	tauAerial *= lerp( g_vecAerialCtrl.w, 1.0f, outdoorMask );
#endif

	float tauTotal = tauHeight + tauAerial;
	float fog = ( 1.0f - exp2( -tauTotal * 1.44269504f ) ) * g_vecFogColor.a;
	if ( bSkybox )
		fog = min( fog, lerp( 0.58f, 0.90f, saturate( g_vecFog.x * 1.35f ) ) * g_vecFogColor.a );
	// A covered ray can cross the map's fog plane even when the weather
	// contribution is zero. Skip the sky lookup, not the authored layer.
	[branch] if ( fog >= 0.0015f )
	{
		float dirGate = smoothstep( 700.0f, 2800.0f, dist );

		float3 aerialColor = g_vecFogColor.rgb;
		if ( g_vecSkyAtmo0.w > 0.5f && g_vecAerialCtrl.z > 0.001f )
		{
			float2 rayH = rd.xy * rsqrt( max( dot( rd.xy, rd.xy ), 1e-6f ) );
			float cosAz = dot( rayH, g_vecSkyAtmo0.xy );
			// Relax uMin and zClamped smoothly toward 0 at far horizon so aerial perspective joins procsky_atmo seamlessly!
			float farHorizon = smoothstep( 3500.0f, 10000.0f, dist );
			float uMin = lerp( 0.14f, 0.0f, farHorizon );
			float u = max( sqrt( saturate( 0.5f - 0.5f * cosAz * dirGate ) ), uMin );
			float zClamped = clamp( rd.z, lerp( 0.02f, 0.0f, farHorizon ), 0.45f );
			// Fast cubic asin approximation on [0, 0.45] (<0.0005 rad error, skips slow transcendental asin!)
			float elev = zClamped * ( 1.0f + zClamped * zClamped * 0.175f );
			float v = 0.5f + 0.5f * sqrt( elev * ( 2.0f / 3.14159265f ) );

			float3 skyRaw = tex2Dlod( sSkyView, float4( u, v, 0, 0 ) ).rgb + g_vecSkyAtmo2.rgb;
			float hz = saturate( 1.0f - zClamped );
			float hz2 = hz * hz;
#if HAS_TWILIGHT || MERIDIAN_SURFACE_AIR
			float horizonWide = pow( max( hz, 1e-5f ), 2.2f );
			float horizonTight = hz2 * hz2 * hz;
			float dSun = dot( rayH, float2( g_vecSkyAtmo4.w, g_vecSkyAtmo5.w ) ) * dirGate;
			float rs = saturate( dSun );
			float rs2 = rs * rs;
			float sunSide = rs2 * rs2 * rs2 * rs;
			float as = saturate( -dSun );
			float as2 = as * as;
			float antiSunSide = as2 * as2 * as2 * as;
			skyRaw += horizonWide * ( g_vecSkyAtmo3.rgb + sunSide * g_vecSkyAtmo4.rgb )
			        + horizonTight * ( g_vecSkyAtmo5.rgb + sunSide * g_vecSkyAtmo6.rgb + antiSunSide * g_vecSkyAtmo7.rgb );
#endif
			skyRaw *= g_vecSkyAtmo1.rgb;

			float skyLum = dot( skyRaw, float3( 0.2126f, 0.7152f, 0.0722f ) );
			skyRaw = lerp( skyRaw, skyLum * float3( 0.93f, 0.97f, 1.03f ), g_vecSkyAtmo1.w );
			skyRaw *= g_vecSkyAtmo2.w;
			skyLum *= g_vecSkyAtmo2.w;
			skyRaw = lerp( skyRaw, max( skyRaw, skyLum * 1.15f ), g_vecSkyAtmo6.w * ( hz2 * hz2 ) );

			// Unified linear HDR compression matching procsky_atmo_ps20b & hl2rpm_sky_ibl 1:1 (zero horizon seam!)
			float3 skyScaled = skyRaw * g_vecFogPre.w;
#if MERIDIAN_SURFACE_AIR
			float3 aerialSky = g_vecSkyAtmo7.w > 0.5f
				? HL2RPM_SkyCompressHDR( skyScaled ) : HL2RPM_SkyTonemap( skyScaled );
#elif IS_HDR
			float3 aerialSky = HL2RPM_SkyCompressHDR( skyScaled );
#else
			float3 aerialSky = HL2RPM_SkyTonemap( skyScaled );
#endif
			aerialColor = lerp( g_vecFogColor.rgb, aerialSky, g_vecAerialCtrl.z );
		}

		// Physical directional Mie forward-scattering glow (warm sunlit air toward sun, cool blue-grey away)
		float cosTheta = dot( rd, g_vecLightDir.xyz );
		float gMie = 0.62f;
		float mieDen = max( 1.0f + gMie * gMie - 2.0f * gMie * cosTheta, 1e-3f );
		float phaseMie = ( 1.0f - gMie * gMie ) / ( mieDen * sqrt( mieDen ) ) * 0.20f;
		float3 mieGlow = g_vecLightColor.rgb * ( phaseMie * 0.12f * ( 1.0f - g_vecFlags.z ) * g_vecSkyHorizon.w * dirGate );
		aerialColor += mieGlow * 0.55f;

		float aerialLum = dot( aerialColor, float3( 0.2126f, 0.7152f, 0.0722f ) );
		float3 mistBase = lerp( aerialColor, aerialLum * float3( 0.95f, 0.98f, 1.03f ), 0.25f );
		float3 heightBase = lerp( g_vecFogColor.rgb, mistBase, lerp( 0.35f, 0.90f, g_vecSkyZenith.w ) );
		float3 heightColor = heightBase + mieGlow;

		float wAerial = tauAerial / max( tauTotal, 1e-6f );
		float3 fogColor = lerp( heightColor, aerialColor, wAerial );
		fogColor = g_Panorama.w > 0.0 ? g_Panorama.xyz * 1.45 : fogColor;
#if !CAMERA_OUTDOOR
		fogColor *= lerp( 0.16f, 1.0f, saturate( openTau / max( tauTotal, 1e-6f ) ) );
#endif

		result.rgb = fogColor * fog;
		result.a = 1.0f - fog;
	}
#if CAMERA_OUTDOOR
	result = noRangeFog ? result : MeridianBlendFog( result, dist, bSkybox );
#else
	// A distant wall beyond a stone tunnel is still inside the BSP
	// range controller. Exchange optical layers once along the ray.
	const float rangeMix = bSkybox ? g_MapMix.y : g_MapMix.x + g_MapMix.w * ( 1.0f - outdoorMask );
	result = noRangeFog ? result : lerp( result, MeridianRangeFog( dist, bSkybox ), rangeMix );
#endif
#if !MERIDIAN_SURFACE_AIR
	// Discard only in the fullscreen pass, after both contributions.
	clip( 0.9985f - result.a );
#endif
	return result;
}
#endif
