#ifndef MERIDIAN_PARTICLE_AIR_FXC_H
#define MERIDIAN_PARTICLE_AIR_FXC_H
// 32 logarithmic slices of the current view. Each tile holds a
// full frustum including the two endpoints, with no shared border.
const float4 g_ParticleAirGrid : register( c170 ); // tile extent, inverse atlas extent
float2 MeridianTile( float index )
{
	float row = floor( index * 0.125f );
	return float2( index - 8.0f * row, row );
}

#if MERIDIAN_SAMPLE_GRID
sampler sParticleGrid : register( s13 );
float4 MeridianParticleLayer( float2 uv, float viewZ )
{
	float layer = 4.0f * log2( 1.0f + viewZ * ( 1.0f / 64.0f ) );
	float lo = min( floor( layer ), 30.0f );
	float2 size = g_ParticleAirGrid.xy;
	// Clamp before adding the tile offset, not against the entire atlas.
	float2 p = saturate( uv ) * ( size - 1.0f ) + 0.5f;
	float2 a = ( MeridianTile( lo ) * size + p ) * g_ParticleAirGrid.zw;
	float2 b = ( MeridianTile( lo + 1.0f ) * size + p ) * g_ParticleAirGrid.zw;
	return lerp( tex2Dlod( sParticleGrid, float4( a, 0, 0 ) ),
		tex2Dlod( sParticleGrid, float4( b, 0, 0 ) ), saturate( layer - lo ) );
}
#endif
#endif
