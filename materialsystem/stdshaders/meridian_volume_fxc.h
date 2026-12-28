#ifndef MERIDIAN_VOLUME_FXC_H
#define MERIDIAN_VOLUME_FXC_H

// Two neighbouring ray integrals that terminate on the same piece of
// wire still measure the air in front of it. A single, poorly sampled
// longer ray through a gap must not erase that shared contribution.
// Only shorter opaque columns participate. A distant shaft can never
// be pulled towards the camera by this bound.
float4 MeridianFrontScatter( float receiver, float4 taps, float4 bilinear, float3 a, float3 b, float3 c, float3 d )
{
	float4 nearer = saturate( ( receiver - taps ) / max( 6.0f, 0.045f * receiver ) - 1.0f );
	nearer *= step( 2.5f, taps );
	float3 part = a * nearer.x + b * nearer.y + c * nearer.z + d * nearer.w;
	float support = dot( nearer, 1.0f );
	float influence = dot( nearer, bilinear ) * saturate( support - 1.0f );
	return float4( part / max( support, 2.0f ), influence );
}

float3 MeridianCombineScatter( float3 scatter, float4 front )
{
	// A sparse distant tap behind wire can be either bright or dark.
	// Transition to the common prefix as it falls out of the footprint.
	return max( front.rgb, lerp( scatter, front.rgb, front.a ) );
}

#endif
