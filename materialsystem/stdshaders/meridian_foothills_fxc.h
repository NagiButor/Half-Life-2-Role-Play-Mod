// Both the sky and the translucent mountain cards must agree below
// the authored image. Use azimuth, never screen coordinates or the
// UVs of a single card. The silhouettes then meet across the seams.
#ifndef MERIDIAN_FOOTHILLS_FXC_H
#define MERIDIAN_FOOTHILLS_FXC_H

float3 MeridianValley( float3 ray, float base, float4 atmosphere )
{
	float altitude = ray.z - base;
	float2 bearing = ray.xy * rsqrt( max( dot( ray.xy, ray.xy ), 1e-5 ) );
	// Two receding foothills. Combine nonparallel ridges at different
	// scales so a turn through north never crosses a texture wrap.
	float4 wave = float4( dot( bearing, float2( 1.27, -0.39 ) ),
		dot( bearing, float2( 0.65, 3.21 ) ),
		dot( bearing, float2( 6.14, 4.77 ) ),
		dot( bearing, float2( 11.5, -20.4 ) ) );
	wave = abs( frac( wave + float4( 0.01, 0.67, 0.21, 0.74 ) ) - 0.5 ) - 0.25;
	float farZ =  0.019 + dot( wave, float4( -0.065, 0.044, 0.018, -0.007 ) );
	float nearZ = -0.013 + dot( wave, float4( 0.072, 0.031, -0.014, 0.010 ) );
	float farHaze = saturate( ( altitude - farZ ) * 155.0 + 0.5 );
	float nearHaze = saturate( ( altitude - nearZ ) * 215.0 + 0.5 );
	float3 hills = lerp( float3( 0.016, 0.030, 0.049 ), float3( 0.039, 0.064, 0.100 ), farHaze );
	hills = lerp( float3( 0.006, 0.016, 0.018 ), hills, nearHaze );
	// Preserve the overlay of rain/fog. The thinner strip below the
	// nearer ridge fades to prevent a sharp line under map geometry.
	float floorMist = saturate( -altitude * 3.1 );
	return ( atmosphere.rgb + hills * atmosphere.w ) * ( 1.0 - 0.42 * floorMist );
}
#endif
