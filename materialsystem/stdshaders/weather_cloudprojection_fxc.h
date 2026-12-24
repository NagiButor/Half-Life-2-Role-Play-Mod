// Hemi-octahedral projection. The square contains the full upper hemisphere,
// so a camera cut or an object crossing the sky never uncovers stale pixels.
float2 ProjectSky( float3 dir, float4 cache, float2 halfTexel )
{
	dir.xy += cache.xy * dir.z;
	float2 v = dir.xy / ( abs( dir.x ) + abs( dir.y ) + dir.z );
	float2 uv = ( 0.5 + 0.5 * float2( v.x + v.y, v.x - v.y ) ) * cache.z;
	return clamp( uv, halfTexel, cache.z - halfTexel );
}
