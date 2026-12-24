// Same sunlit caustic pattern for the full geometry and main-view refraction paths.
#ifndef MERIDIAN_CAUSTICS_FXC_H
#define MERIDIAN_CAUSTICS_FXC_H
float3 MeridianCaustics( float3 scene, float3 albedo, float3 pos, float3 vecFace, float flUnder, float3 caustic )
{
	[branch]
	if ( caustic.x > 0.0f )
	{
		const float flFade = saturate( flUnder / 6.0f ) * saturate( 1.0f - flUnder / 320.0f )
			* saturate( abs( vecFace.z ) * 2.5f - 0.75f );
		const float flRefLum = dot( scene, float3( 0.3f, 0.59f, 0.11f ) ) / max( dot( albedo, float3( 0.3f, 0.59f, 0.11f ) ), 0.15f );
		const float flSunlit = saturate( ( flRefLum - 0.25f ) * 1.5f );
		[branch]
		if ( flFade * flSunlit > 0.001f )
		{
			const float2 q = pos.xy * caustic.z;
			const float2 pA = frac( q ) * 6.2831853f;
			const float2 pB = frac( float2( q.x * 0.4364f + q.y * 0.3289f, q.y * 0.4364f - q.x * 0.3289f ) + 0.37f ) * 6.2831853f;
			float2 wA = pA;
			float2 wB = pB;
			float cA = 1.0f;
			float cB = 1.0f;
			[unroll]
			for ( int n = 0; n < 4; n++ )
			{
				const float ttA = caustic.y * ( 1.0f - 3.5f / ( n + 1.0f ) );
				wA = pA + float2( cos( ttA - wA.x ) + sin( ttA + wA.y ), sin( ttA - wA.y ) + cos( ttA + wA.x ) );
				const float sA = sin( wA.x + ttA );
				const float kA = cos( wA.y + ttA );
				cA += abs( sA * kA ) * rsqrt( sA * sA + kA * kA + 1e-6f ) * 0.8f;

				const float ttB = ( caustic.y * 0.71f + 11.3f ) * ( 1.0f - 3.5f / ( n + 1.0f ) );
				wB = pB + float2( cos( ttB - wB.x ) + sin( ttB + wB.y ), sin( ttB - wB.y ) + cos( ttB + wB.x ) );
				const float sB = sin( wB.x + ttB );
				const float kB = cos( wB.y + ttB );
				cB += abs( sB * kB ) * rsqrt( sB * sB + kB * kB + 1e-6f ) * 0.8f;
			}
			cA = 1.17f - pow( cA * 0.25f, 1.4f );
			cB = 1.17f - pow( cB * 0.25f, 1.4f );
			const float flCaustic = pow( cA, 8.0f ) * 0.6f + pow( cB, 8.0f ) * 0.4f;
			scene *= max( 1.0f + ( flCaustic * 2.0f - 0.26f ) * ( caustic.x * flFade * flSunlit ), 0.0f );
		}
	}
	return scene;
}
#endif
