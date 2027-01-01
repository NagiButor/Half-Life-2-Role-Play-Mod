// Distances are fractions of the configured maximum, in ray space.
// L(i) = L(0) * (7/4)^i and sum(L, 0..7) = 1.
static const float SHAFT_LOG_STRIDE = 0.8073549220576041;
static const float SHAFT_INV_GROWTH = 4.0 / 3.0;
static const float SHAFT_FIRST = 0.75 / ( 87.96388244628906 - 1.0 );

// Both the opaque resolve and a pane in front of it must integrate the
// same filtered column, with the same highlight response.
float3 MeridianShaftIntegral( sampler2D sNear, sampler2D sFar, float2 uv, float fraction, float3 radiance )
{
	float4 invSize = exp2( -SHAFT_LOG_STRIDE * float4( 0, 1, 2, 3 ) ) / SHAFT_FIRST;
	float distance = ( fraction + SHAFT_FIRST * SHAFT_INV_GROWTH );
	float4 a = saturate( distance * invSize - SHAFT_INV_GROWTH );
	float4 b = saturate( distance * ( invSize * exp2( -4 * SHAFT_LOG_STRIDE ) ) - SHAFT_INV_GROWTH );
	float4 nearField = tex2Dlod( sNear, float4( uv, 0, 0 ) );
	float4 farField = tex2Dlod( sFar, float4( uv, 0, 0 ) );
	float3 light = ( dot( a, nearField ) + dot( b, farField ) ) * radiance;
	float lum = dot( light, float3( 0.2126, 0.7152, 0.0722 ) );
	return light / ( 1.0 + 0.32 * lum );
}

#if MERIDIAN_SURFACE_SHAFT
#ifndef MERIDIAN_SHAFT_NEAR
#define MERIDIAN_SHAFT_NEAR s13
#define MERIDIAN_SHAFT_FAR s14
#endif
sampler sShaftNear : register( MERIDIAN_SHAFT_NEAR );
sampler sShaftFar : register( MERIDIAN_SHAFT_FAR );
const float4 g_ShaftViewport : register( c171 );
const float4 g_ShaftLight : register( c172 );

float3 MeridianFrontShaft( float2 pixel, float distance )
{
	[branch] if ( g_ShaftLight.w > 0.0f )
	{
		float2 uv = ( pixel + g_ShaftViewport.zw ) * g_ShaftViewport.xy;
		return MeridianShaftIntegral( sShaftNear, sShaftFar, uv,
			saturate( distance * g_ShaftLight.w ), g_ShaftLight.rgb );
	}
	return 0;
}
#endif
