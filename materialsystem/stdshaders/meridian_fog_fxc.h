// A fog layer is represented by its in-scattered radiance and the
// transmittance left for the scene. Interpolate both together so two
// overlapping fog models cannot brighten the same pixel twice.
#ifndef MERIDIAN_FOG_FXC_H
#define MERIDIAN_FOG_FXC_H
// The scale has already been applied to dist. A close sky model
// (bridge, hillside, etc.) must not inherit a 4000 HU minimum path.
float MeridianAirDistance( float dist, bool sky )
{
	return sky ? min( dist, 4000.0f ) + 14000.0f *
		( 1.0f - exp2( -max( dist - 4000.0f, 0.0f ) * ( 1.44269504f / 42000.0f ) ) ) : dist;
}

float4 MeridianRangeFog( float dist, bool sky )
{
	const float4 color = sky ? g_MapSky : g_MapColor;
	const float2 span = sky ? g_MapSpans.zw : g_MapSpans.xy;
	float f = min( color.a, saturate( dist * span.y - span.x ) );
	f *= f;
	return float4( color.rgb * f, 1.0f - f );
}

float4 MeridianBlendFog( float4 weather, float dist, bool sky )
{
	float weight = sky ? g_MapMix.y : g_MapMix.x;
	return lerp( weather, MeridianRangeFog( dist, sky ), weight );
}
#endif
