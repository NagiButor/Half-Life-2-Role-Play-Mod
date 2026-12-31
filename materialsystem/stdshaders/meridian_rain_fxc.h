#ifndef MERIDIAN_RAIN_FXC_H
#define MERIDIAN_RAIN_FXC_H
#include "meridian_glass_shelter_fxc.h"

// Receiver normals control the rain shadow bias. Reconstruct the
// geometric face before applying normal maps or ripple distortion.
// Supply derivatives computed outside any non-uniform branch.
float3 RainReceiver( float3 dPdx, float3 dPdy, float stepZ, float depth,
	float3 ray, float3 fallback, out bool continuous )
{
	const float3 raw = cross( dPdx, dPdy );
	const float norm2 = dot( raw, raw );
	continuous = norm2 > 1e-12f && stepZ < depth * ( 0.02f / max( abs( ray.z ), 0.07f ) );
	const float3 face = continuous ? raw * rsqrt( max( norm2, 1e-12f ) ) : fallback;
	return dot( face, -ray ) < 0.0f ? -face : face;
}

float RainExposure( float3 worldPos, float3 face, float depth )
{
	// A missing depth map is not proof of an open sky. Never expose
	// interiors when the map is reset, re-centred or out of range.
	if ( g_vecRainMap.w < 0.5f || BelowGlass( worldPos ) )
		return 0.0f;
	float4 wp = float4( worldPos + face * 0.8f, 1.0f );
	float3 uvz = float3( dot( g_matRainMap[0], wp ), dot( g_matRainMap[1], wp ), dot( g_matRainMap[2], wp ) );
	float2 edge = abs( uvz.xy * 2.0f - 1.0f );
	float2 xy = ( wp.xy - g_vecViewOrigin.xy ) / max( g_vecRainMap.y, 1.0f );
	float valid = ( 1.0f - smoothstep( 0.30f, 0.37f, length( xy ) ) )
		* saturate( ( 1.0f - max( edge.x, edge.y ) ) * 16.0f );
	[branch] if ( valid <= 0.001f || uvz.z <= 0.0f || uvz.z >= 1.0f )
		return 0.0f;

	// Near-grazing surfaces need a wider bias than a horizontal slab.
	// Symmetric taps avoid the fixed diagonal leak at the lip of a roof.
	float z = uvz.z - g_vecRainMap.x * lerp( 1.0f, 0.28f, saturate( face.z ) );
	float exposed = tex2Dlod( sRainMap, float4( uvz.xy, z, 0 ) ).x;
	[branch] if ( depth < 1150.0f )
	{
		const float2 o = float2( g_vecRainMap.z / max( g_vecRainMap.y, 1.0f ), 0.0f ) * 0.88f;
		float surrounds = tex2Dlod( sRainMap, float4( uvz.xy - o.xy, z, 0 ) ).x
			+ tex2Dlod( sRainMap, float4( uvz.xy + o.xy, z, 0 ) ).x
			+ tex2Dlod( sRainMap, float4( uvz.xy - o.yx, z, 0 ) ).x
			+ tex2Dlod( sRainMap, float4( uvz.xy + o.yx, z, 0 ) ).x;
		exposed = lerp( exposed, 0.25f * surrounds, 0.72f * ( 1.0f - smoothstep( 850.0f, 1150.0f, depth ) ) );
	}
	return valid * smoothstep( 0.24f, 0.97f, exposed );
}

#endif
