// Project from the surface into the BSP probe volume. A little padding
// covers the gap between a window and the room sampled beside it.
float3 ProjectWindowRay( float3 P, float3 R, float3 center, float3 lo, float3 hi, out float project )
{
	float3 mn = lo - 6.0f;
	float3 mx = hi + 6.0f;
	float3 edge = min( P - mn, mx - P );
	project = saturate( 1.0f + min( min( edge.x, edge.y ), edge.z ) * ( 1.0f / 48.0f ) );
	float3 start = clamp( P, mn, mx );
	float3 d = abs( lerp( mn, mx, step( 0, R ) ) - start ) / max( abs( R ), 0.0001f );
	float t = min( d.x, min( d.y, d.z ) );
	float3 hit = start + t * R - center;
	float size2 = dot( hit, hit );
	project *= step( 0.01f, size2 );
	return lerp( R, hit * rsqrt( max( size2, 0.01f ) ), project );
}
