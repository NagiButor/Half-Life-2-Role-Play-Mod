// Same packing as lightingpass_global_ps30. This lookup is at the
// particle's position, not the wall behind it or the emitter's origin.
sampler sPrecipField : register( s4 );
const float4 g_PrecipOrigin : register( c8 ); // w = valid
const float4 g_PrecipGrid : register( c9 );   // w = per-slice daylight layout

float PrecipLamp( float2 uv, float z )
{
	[branch] if ( g_PrecipOrigin.w == 0.0f )
		return 0.0f;
	float2 xy = ( uv - 0.5f ) * float2( 2, -2 );
	float3 wp = g_EffectEye + z * ( g_EffectCenter + g_EffectRight * xy.x + g_EffectUp * xy.y );
	float3 p = clamp( ( wp - g_PrecipOrigin.xyz ) * g_PrecipGrid.xyz, 0.0f, float3( 127, 127, 31 ) );
	float slice = floor( p.z );
	float2 tile = float2( frac( slice * 0.125f ), floor( slice * 0.125f ) * 0.25f );
	float2 texel = ( p.xy + 0.5f ) * float2( 1.0f / 1024.0f, 1.0f / 512.0f );
	float4 values = tex2Dlod( sPrecipField, float4( tile + texel, 0, 0 ) );
	float2 power = values.ba;
	[branch] if ( g_PrecipGrid.w > 0.0f )
	{
		// Window daylight occupies B on some maps. Read lamp energy
		// from G in both slices, so windows cannot light a flake at night.
		float next = min( 31.0f, slice + 1.0f );
		tile = float2( frac( next * 0.125f ), floor( next * 0.125f ) * 0.25f );
		power = float2( values.g, tex2Dlod( sPrecipField, float4( tile + texel, 0, 0 ) ).g );
	}
	float root = lerp( power.x, power.y, p.z - slice );
	float flux = 4.0f * root * root;
	return flux / ( flux + 0.36f );
}
