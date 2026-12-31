#ifndef MERIDIAN_ROOF_FXC_H
#define MERIDIAN_ROOF_FXC_H
// Visibility at a wall is a lighting term. Its eaves do not enclose
// the whole street. Measure the open fraction of the sightline instead.
// Filtered top heights avoid sampling a different thin wire every frame.
float MeridianRoofVisibility( float3 origin, float3 toPoint, float cam )
{
	float4 eye = float4( origin, 1.0f );
	float3 start = float3( dot( g_matRainMap[0], eye ), dot( g_matRainMap[1], eye ),
		dot( g_matRainMap[2], eye ) ) + g_Roof.xyz;
	float3 stepRay = float3( dot( g_matRainMap[0].xyz, toPoint ), dot( g_matRainMap[1].xyz, toPoint ),
		dot( g_matRainMap[2].xyz, toPoint ) );
	// Fade into open air at the field edge. Never wrap to an unrelated roof.
	float open = 0.0f;
	[unroll] for ( int i = 0; i < 4; ++i )
	{
		float3 p = start + stepRay * ( 0.125f + 0.25f * i );
		float2 edge = abs( p.xy - 0.5f );
		float weight = saturate( ( 0.49f - max( edge.x, edge.y ) ) * 16.0f );
		float roof = tex2Dlod( sRoofMap, float4( p.xy, 0, 0 ) ).b;
		float clear = smoothstep( -22.0f, 36.0f, ( roof - p.z ) * g_Roof.w );
		open += lerp( 1.0f, clear, weight );
	}
	// Preserve path length. A second smoothstep here would also
	// suppress a short stretch of street viewed through a passage.
	return lerp( open * 0.25f, 1.0f, cam );
}
#endif
