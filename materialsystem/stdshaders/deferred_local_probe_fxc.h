// Shared by opaque specular IBL and translucent glass.
// Premultiplied samples allow a brief spatial cross-fade even when both
// probes are individually interpolating between two time slots.
float4 LocalReflection( float3 P, float3 R, float flRough, float flSkyVis,
	samplerCUBE cube, samplerCUBE cubeB, float4 origin, float4 boxMin, float4 boxMax, float4 options,
	float exposure, float maxWeight )
{
	const float3 edge = min( P - boxMin.xyz, boxMax.xyz - P );
	// Pad by a few units for normal/displacement relief at the wall.
	const float confidence = saturate( min( min( edge.x, edge.y ), edge.z ) * (1.0f / 48.0f) + 1.0f ) * boxMax.w;
	[branch] if ( confidence <= 0.001f ) return 0.0f;
	// Intersect the reflected ray with the nearest exit plane. Avoid
	// NaNs when a component of R is zero or P is exactly on a wall.
	const float3 face = lerp( boxMin.xyz, boxMax.xyz, step( 0.0f, R ) );
	const float3 dist = abs( face - P ) / max( abs( R ), 0.0001f );
	const float t = min( min( dist.x, dist.y ), dist.z );
	const float3 corrected = P + R * t - origin.xyz;
	const float3 ray = lerp( R, corrected * rsqrt( max( dot( corrected, corrected ), 0.001f ) ), boxMin.w );
	const float4 coord = float4( dot( ray, ray ) > 0.0001f ? ray : R, flRough * options.y );
	float3 radiance = texCUBElod( cube, coord ).rgb;
	[branch] if ( origin.w > 0.001f )
		radiance = lerp( radiance, texCUBElod( cubeB, coord ).rgb, origin.w );
	radiance = max( 0.0f, min( radiance, 16.0f ) );
	radiance = lerp( radiance, radiance * saturate( radiance ), options.x );
	// Reject missing/error magenta while preserving sunset reds.
	const float valid = step( min( radiance.r, radiance.b ), radiance.g * 2.0f + 0.08f );
	const float skyMask = 1.0f - smoothstep( 0.1f, 0.6f, R.z ) * flSkyVis;
	const float weight = valid * confidence * skyMask * maxWeight;
	// Time slot cubes have already been exposed for their hour.
	radiance *= lerp( exposure, 1.0f, options.w );
	if ( options.z > 1.5f )
		return float4( 0.0f, confidence * 0.65f, weight, 1.0f );
	if ( options.z > 0.5f )
		return float4( radiance * confidence, 1.0f );
	return float4( radiance * weight, weight );
}
