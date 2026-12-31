#ifndef MERIDIAN_GLASS_SHELTER_FXC_H
#define MERIDIAN_GLASS_SHELTER_FXC_H

// Window solids transmit light. This independent, point-sampled height
// field only blocks precipitation, never the shared opaque sky depth.
sampler sGlassShelter : register( s7 );
const float4 g_GlassShelter : register( c41 ); // world min XY, 1 / extent, active

bool BelowGlass( float3 pos )
{
	[branch] if ( g_GlassShelter.w < 0.5f )
		return false;

	float2 uv = ( pos.xy - g_GlassShelter.xy ) * g_GlassShelter.z;
	[branch] if ( any( uv < 0.0f ) || any( uv >= 1.0f ) )
		return false;
	float3 pane = tex2Dlod( sGlassShelter, float4( uv, 0, 0 ) ).rgb;
	float roof = dot( pane.rg, float2( 32640.0f, 127.5f ) ) - 16384.0f;
	return pane.b > 0.5f && roof > pos.z + 0.75f;
}

#endif
