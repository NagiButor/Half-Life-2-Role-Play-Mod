//========= HL2RPM ============================================================//
//
// Purpose: Unified Physically Based Rendering math & 4-RT G-Buffer packing
//          shared across G-Buffer, Decals, Wetness, Direct Lighting (Sun/Point/Spot),
//          Sky IBL, SSR, SSGI, and Character Shading.
//
// 4x32-bit D3D9 MRT G-Buffer Layout:
//   RT0 (_rt_defAlbedo,   RGBA8): sRGB Albedo (RGB) + Material AO / Cavity (A)
//   RT1 (_rt_defProjDepth, R32F): Linear View-Forward Depth (<0.1 sky, [0.25,2.4] viewmodel)
//   RT2 (_rt_defNormals,  RGBA8): 16-bit Octahedral World Normal (RG) + Roughness (B) + Meta/Flags (A)
//   RT3 (_rt_defMaterial, RGBA8): Metalness (R) + Specular F0 (G, 0.5=4%) + Subsurface/Transmission (B) + Emissive (A)
//
//=============================================================================//
#ifndef COMMON_PBR_FXC_H
#define COMMON_PBR_FXC_H

//-----------------------------------------------------------------------------
// Shading Models & Bit Flags packed into RT2.a (0..255 / 255.0)
//-----------------------------------------------------------------------------
#define SHADINGMODEL_DEFAULT       0
#define SHADINGMODEL_FOLIAGE       1
#define SHADINGMODEL_SKIN          2
#define SHADINGMODEL_CLOTH         3
#define SHADINGMODEL_EYE           4
#define SHADINGMODEL_GLASS_FACADE  5

#define GBUF_FLAG_HALFLAMBERT      8.0f
#define GBUF_FLAG_LOCAL_BODY      16.0f
#define GBUF_FLAG_SKYBOX3D        32.0f
#define GBUF_FLAG_NO_PUDDLE       64.0f

float PackGBufferMetaEx( int iShadingModel, bool bHalfLambert, bool bLocalBody, bool bSkybox3D, bool bNoPuddle )
{
	float v = (float)iShadingModel
		+ ( bHalfLambert ? GBUF_FLAG_HALFLAMBERT : 0.0f )
		+ ( bLocalBody ? GBUF_FLAG_LOCAL_BODY : 0.0f )
		+ ( bSkybox3D ? GBUF_FLAG_SKYBOX3D : 0.0f )
		+ ( bNoPuddle ? GBUF_FLAG_NO_PUDDLE : 0.0f );
	return v * ( 1.0f / 255.0f );
}

float PackGBufferMeta( int iShadingModel, bool bHalfLambert, bool bLocalBody, bool bSkybox3D )
{
	return PackGBufferMetaEx( iShadingModel, bHalfLambert, bLocalBody, bSkybox3D, false );
}

void UnpackGBufferMeta( float encoded, out int iShadingModel, out bool bHalfLambert, out bool bLocalBody, out bool bSkybox3D )
{
	float v = floor( encoded * 255.0f + 0.5f );
	if ( v >= 64.0f ) v -= 64.0f;
	bSkybox3D = ( v >= 32.0f );
	if ( bSkybox3D ) v -= 32.0f;
	bLocalBody = ( v >= 16.0f );
	if ( bLocalBody ) v -= 16.0f;
	bHalfLambert = ( v >= 8.0f );
	if ( bHalfLambert ) v -= 8.0f;
	iShadingModel = (int)( v + 0.5f );
}

bool IsGBufferSkybox3D( float encodedMeta )
{
	float v = floor( encodedMeta * 255.0f + 0.5f );
	if ( v >= 64.0f ) v -= 64.0f;
	return ( v >= 32.0f );
}

bool IsGBufferNoPuddle( float encodedMeta )
{
	return ( floor( encodedMeta * 255.0f + 0.5f ) >= 64.0f );
}

//-----------------------------------------------------------------------------
// 16-bit Octahedral World Normal Encoding / Decoding (Cigolle et al. 2014)
// Error < 0.3 deg in RGBA8.rg, freeing .b for full 8-bit perceptual roughness.
//-----------------------------------------------------------------------------
float2 OctWrap( float2 v )
{
	return ( 1.0f - abs( v.yx ) ) * float2( ( v.x >= 0.0f ) ? 1.0f : -1.0f, ( v.y >= 0.0f ) ? 1.0f : -1.0f );
}

float2 EncodeOctNormal( float3 n )
{
	n /= ( abs( n.x ) + abs( n.y ) + abs( n.z ) + 1e-6f );
	n.xy = ( n.z >= 0.0f ) ? n.xy : OctWrap( n.xy );
	return saturate( n.xy * 0.5f + 0.5f );
}

float3 DecodeOctNormal( float2 f )
{
	f = f * 2.0f - 1.0f;
	float3 n = float3( f.x, f.y, 1.0f - abs( f.x ) - abs( f.y ) );
	float t = saturate( -n.z );
	n.xy += float2( ( n.x >= 0.0f ) ? -t : t, ( n.y >= 0.0f ) ? -t : t );
	return normalize( n );
}

//-----------------------------------------------------------------------------
// Exact IEC 61966-2-1 sRGB encoding for G-Buffer RT0 (matches hardware D3DSAMP_SRGBTEXTURE!)
//-----------------------------------------------------------------------------
float3 LinearToGBufSRGB( float3 c )
{
	c = max( c, 0.0f );
	const float3 lo = c * 12.92f;
	const float3 hi = 1.055f * pow( max( c, 1e-5f ), 1.0f / 2.4f ) - 0.055f;
	return saturate( ( c <= 0.0031308f ) ? lo : hi );
}

//-----------------------------------------------------------------------------
// Emissive HDR intensity packing in RT3.a (0..1 -> 0..16.0 linear HDR)
//-----------------------------------------------------------------------------
float EncodeGBufferEmissive( float linearIntensity )
{
	return saturate( sqrt( max( linearIntensity, 0.0f ) * ( 1.0f / 16.0f ) ) );
}

float DecodeGBufferEmissive( float encoded )
{
	return encoded * encoded * 16.0f;
}

//-----------------------------------------------------------------------------
// Geometric Specular Anti-Aliasing (Kaplanyan & Hill 2016)
// Eliminates metallic edge and normal-map micro-shimmer without TAA.
//-----------------------------------------------------------------------------
float ApplyGeometricSpecularAA( float3 worldNormal, float perceptualRoughness )
{
	float3 dndu = ddx( worldNormal );
	float3 dndv = ddy( worldNormal );
	float variance = 0.25f * ( dot( dndu, dndu ) + dot( dndv, dndv ) );
	float kernelRoughness2 = min( 2.0f * variance, 0.18f );
	float r2 = perceptualRoughness * perceptualRoughness;
	float a2 = saturate( r2 * r2 + kernelRoughness2 );
	return clamp( sqrt( sqrt( a2 ) ), 0.04f, 1.0f );
}

//-----------------------------------------------------------------------------
// Analytical Split-Sum EnvBRDF (Karis 2014) + Lagarde Specular Occlusion (2014)
//-----------------------------------------------------------------------------
float2 EnvBRDFApprox( float NdotV, float roughness )
{
	const float4 c0 = float4( -1.0f, -0.0275f, -0.572f,  0.022f );
	const float4 c1 = float4(  1.0f,  0.0425f,  1.040f, -0.040f );
	float4 r = roughness * c0 + c1;
	float a004 = min( r.x * r.x, exp2( -9.28f * saturate( NdotV ) ) ) * r.x + r.y;
	return float2( -1.04f, 1.04f ) * a004 + r.zw;
}

float ComputeSpecularOcclusion( float NdotV, float ao, float roughness )
{
	return saturate( pow( max( NdotV + ao, 1e-4f ), exp2( -16.0f * roughness - 1.0f ) ) - 1.0f + ao );
}

//-----------------------------------------------------------------------------
// Multi-Scattering GGX Direct Lighting BRDF (Turquin 2019 + Height-Correlated Smith)
// Light units in HL2RPM: lightColor represents (irradiance / PI), so the 1/PI
// shared by Lambert diffuse and GGX NDF cancels cleanly on both terms.
//-----------------------------------------------------------------------------
float3 EvaluatePBRDirect( float3 albedo, float roughness, float metalness, float dielectricF0,
                          float3 N, float3 V, float3 L, float3 lightColor,
                          float NdotL, float2 dfg )
{
	float3 F0 = lerp( dielectricF0.xxx, albedo, metalness );
	float NdotV = max( dot( N, V ), 1e-3f );
	float3 Hraw = V + L;
	float3 H = Hraw * rsqrt( max( dot( Hraw, Hraw ), 1e-8f ) );
	float NdotH = saturate( dot( N, H ) );
	float VdotH = saturate( dot( V, H ) );

	float a = max( roughness * roughness, 0.0025f );
	float a2 = a * a;

	// GGX NDF (1/PI cancels with HL2RPM irradiance/PI lightColor convention)
	float denom = NdotH * NdotH * ( a2 - 1.0f ) + 1.0f;
	float D = a2 / max( denom * denom, 1e-6f );

	// Height-Correlated Smith-GGX Visibility
	float visV = NdotL * sqrt( NdotV * NdotV * ( 1.0f - a2 ) + a2 );
	float visL = NdotV * sqrt( NdotL * NdotL * ( 1.0f - a2 ) + a2 );
	float Vis = 0.5f / max( visV + visL, 1e-4f );

	// Schlick Fresnel with F90 grazing attenuation (SM3.0 NaN-safe multiplication instead of pow(0,5))
	float oneMinusVH = 1.0f - VdotH;
	float om2 = oneMinusVH * oneMinusVH;
	float fc = om2 * om2 * oneMinusVH;
	float F90 = saturate( dot( F0, float3( 16.666f, 16.666f, 16.666f ) ) );
	float3 F = F0 + ( F90 - F0 ) * fc;

	// Turquin (2019) Multi-Scattering GGX energy compensation
	float Ess = max( dfg.x + dfg.y, 1e-3f );
	float3 energyComp = 1.0f + F0 * ( ( 1.0f - Ess ) / Ess );

	float3 specular = min( D * Vis, 96.0f ) * F * energyComp;
	float3 kD = ( 1.0f - F ) * ( 1.0f - metalness );

	return ( kD * albedo + specular ) * lightColor * NdotL;
}

// Karis Sphere Area Light variant for Point & Spot lamps (eliminates pinpoint specular aliasing)
float3 EvaluatePBRPointSpot( float3 albedo, float roughness, float metalness, float dielectricF0,
                             float3 N, float3 V, float3 L, float3 lightColor,
                             float NdotL, float lightDist, float sourceRadius, float2 dfg )
{
	float3 F0 = lerp( dielectricF0.xxx, albedo, metalness );
	float NdotV = max( dot( N, V ), 1e-3f );
	float3 Hraw = V + L;
	float3 H = Hraw * rsqrt( max( dot( Hraw, Hraw ), 1e-8f ) );
	float NdotH = saturate( dot( N, H ) );
	float VdotH = saturate( dot( V, H ) );

	float a = max( roughness * roughness, 0.0025f );
	float aPrime = saturate( a + sourceRadius / ( 2.0f * max( lightDist, sourceRadius ) ) );
	float a2 = a * a;
	float aPrime2 = aPrime * aPrime;

	// Widened GGX NDF already integrates to 1.0 over the hemisphere (no duplicate * a2/aPrime2 attenuation!)
	float denom = NdotH * NdotH * ( aPrime2 - 1.0f ) + 1.0f;
	float D = aPrime2 / max( denom * denom, 1e-6f );

	// Use widened aPrime2 in Smith Vis matching D (fixes 3-4x overbright grazing lamp specular on wet asphalt/puddles/chrome!)
	float visV = NdotL * sqrt( NdotV * NdotV * ( 1.0f - aPrime2 ) + aPrime2 );
	float visL = NdotV * sqrt( NdotL * NdotL * ( 1.0f - aPrime2 ) + aPrime2 );
	float Vis = 0.5f / max( visV + visL, 1e-4f );

	float oneMinusVH = 1.0f - VdotH;
	float om2 = oneMinusVH * oneMinusVH;
	float fc = om2 * om2 * oneMinusVH;
	float F90 = saturate( dot( F0, float3( 16.666f, 16.666f, 16.666f ) ) );
	float3 F = F0 + ( F90 - F0 ) * fc;

	float Ess = max( dfg.x + dfg.y, 1e-3f );
	float3 energyComp = 1.0f + F0 * ( ( 1.0f - Ess ) / Ess );

	float3 specular = min( D * Vis, 96.0f ) * F * energyComp;
	float3 kD = ( 1.0f - F ) * ( 1.0f - metalness );

	return ( kD * albedo + specular ) * lightColor * NdotL;
}

// Jimenez 2016 Multi-Bounce Albedo AO: restores colored inter-reflection inside crevices
// (prevents dirty black corners on warm brick, wood, and skin!)
float3 MultiBounceAO( float visibility, float3 albedo )
{
	float3 a =  2.0404f * albedo - 0.3324f;
	float3 b = -4.7951f * albedo + 0.6417f;
	float3 c =  2.7552f * albedo + 0.6903f;
	return max( visibility.xxx, ( ( visibility * a + b ) * visibility + c ) * visibility );
}

//-----------------------------------------------------------------------------
// Phase 7: Analytical Penner (2011) Pre-Integrated Skin Diffuse + Dual-Lobe
// Human Skin Specular (Sebum/Pore Lobe + Broad Dry Epidermis Sheen, IOR 1.40)
//-----------------------------------------------------------------------------
float EstimateSkinCurvature( float3 N, float3 worldPos )
{
	float dN = length( fwidth( N ) );
	float dP = max( length( fwidth( worldPos ) ), 0.015f );
	return clamp( ( dN / dP ) * 4.2f, 0.20f, 0.85f );
}

float3 EvaluateSkinDiffuse( float rawNdotL, float curvature )
{
	// Smooth, artifact-free Penner (2011) Pre-Integrated RGB dermal wrap:
	// Red scatters ~3x further past the terminator than Blue, warming shadows naturally
	// without any artificial red contour stripes on grazing cheeks or limbs!
	const float curv = lerp( 0.65f, 1.15f, saturate( curvature ) );
	const float3 w = float3( 0.24f, 0.10f, 0.04f ) * curv;
	const float3 wrapped = saturate( ( rawNdotL + w ) / ( 1.0f + w ) );
	return pow( wrapped, float3( 1.05f, 1.18f, 1.32f ) );
}

float EvaluateGGXLobe( float NdotH, float NdotV, float NdotL, float roughness, float lightDist, float sourceRadius )
{
	float a = max( roughness * roughness, 0.0025f );
	float aPrime = ( sourceRadius > 0.0f )
		? saturate( a + sourceRadius / ( 2.0f * max( lightDist, max( sourceRadius, 1e-4f ) ) ) )
		: a;
	float a2 = a * a;
	float aPrime2 = aPrime * aPrime;

	float denom = NdotH * NdotH * ( aPrime2 - 1.0f ) + 1.0f;
	float D = aPrime2 / max( denom * denom, 1e-6f );

	float visV = NdotL * sqrt( NdotV * NdotV * ( 1.0f - aPrime2 ) + aPrime2 );
	float visL = NdotV * sqrt( NdotL * NdotL * ( 1.0f - aPrime2 ) + aPrime2 );
	float Vis = 0.5f / max( visV + visL, 1e-4f );
	return min( D * Vis, 64.0f );
}

float3 EvaluateSkinDualLobeSpec( float roughness, float3 N, float3 V, float3 L,
                                 float NdotL, float lightDist, float sourceRadius )
{
	const float NdotV = max( dot( N, V ), 1e-3f );
	const float3 Hraw = V + L;
	const float3 H = Hraw * rsqrt( max( dot( Hraw, Hraw ), 1e-8f ) );
	const float NdotH = saturate( dot( N, H ) );
	const float VdotH = saturate( dot( V, H ) );

	// Human skin dielectric F0 = 0.028 (IOR 1.40, NOT glossy 0.04 plastic!)
	const float F0 = 0.028f;
	const float oneMinusVH = 1.0f - VdotH;
	const float om2 = oneMinusVH * oneMinusVH;
	const float fc = om2 * om2 * oneMinusVH;
	const float F = F0 + ( 0.85f - F0 ) * fc;

	// Dual-lobe: 72% tighter sebum/oil pore lobe + 28% broad dry epidermis sheen
	const float rOil   = clamp( roughness * 0.64f, 0.30f, 0.46f );
	const float rSheen = clamp( roughness * 1.48f, 0.70f, 0.90f );
	const float l1 = EvaluateGGXLobe( NdotH, NdotV, NdotL, rOil,   lightDist, sourceRadius );
	const float l2 = EvaluateGGXLobe( NdotH, NdotV, NdotL, rSheen, lightDist, sourceRadius );
	return ( ( 0.72f * l1 + 0.28f * l2 ) * F * NdotL ).xxx;
}

#endif // COMMON_PBR_FXC_H
