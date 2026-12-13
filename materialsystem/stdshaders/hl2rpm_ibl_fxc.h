//========= HL2RPM (Phase 3) ==================================================//
//
// Dynamic Prefiltered Sky IBL (256x128 RGBA16F Octahedral Atlas, 5 Roughness Levels):
//   Tile 0 (rough 0.00, 128x128 @ (  0,  0)): Sharp Hillaire Sky + Clouds + Ground
//   Tile 1 (rough 0.25,  64x64  @ (128,  0)): GGX Prefiltered Glossy
//   Tile 2 (rough 0.50,  64x64  @ (192,  0)): GGX Prefiltered Satin
//   Tile 3 (rough 0.75,  64x64  @ (128, 64)): GGX Prefiltered Rough
//   Tile 4 (rough 1.00,  64x64  @ (192, 64)): Cosine-Convolved Diffuse Irradiance
//
//=============================================================================//

#ifndef HL2RPM_IBL_FXC_H
#define HL2RPM_IBL_FXC_H

#include "common_pbr_fxc.h"

// Maps octahedral UV in [0,1]^2 into a pixel-inset tile inside the 256x128 atlas (zero edge bleed!)
float2 SkyIBL_TileUV( float2 octUV, float2 tileOriginPx, float tileSizePx )
{
	const float2 px = tileOriginPx + 0.5f + saturate( octUV ) * ( tileSizePx - 1.0f );
	return px * float2( 1.0f / 256.0f, 1.0f / 128.0f );
}

float3 SkyIBL_SampleLevel( sampler sSkyIBL, float2 octUV, int level )
{
	float2 uv;
	if ( level <= 0 )
		uv = SkyIBL_TileUV( octUV, float2( 0.0f, 0.0f ), 128.0f );
	else if ( level == 1 )
		uv = SkyIBL_TileUV( octUV, float2( 128.0f, 0.0f ), 64.0f );
	else if ( level == 2 )
		uv = SkyIBL_TileUV( octUV, float2( 192.0f, 0.0f ), 64.0f );
	else if ( level == 3 )
		uv = SkyIBL_TileUV( octUV, float2( 128.0f, 64.0f ), 64.0f );
	else
		uv = SkyIBL_TileUV( octUV, float2( 192.0f, 64.0f ), 64.0f );

	return tex2Dlod( sSkyIBL, float4( uv, 0.0f, 0.0f ) ).rgb;
}

// Trilinear roughness-convolved specular IBL lookup from the 256x128 FP16 octahedral atlas
float3 SampleSkyIBL_Spec( sampler sSkyIBL, float3 R, float perceptualRoughness )
{
	const float2 octUV = EncodeOctNormal( normalize( R ) );
	// Exact piecewise-linear mapping to the 5 GGX prefilter levels (0.00, 0.18, 0.44, 0.74, 1.00)
	// so satin/brushed metals (rough 0.25..0.40) keep crisp environment contrast instead of over-blurring!
	const float r = saturate( perceptualRoughness );
	float flMip;
	if ( r <= 0.18f )
		flMip = r * ( 1.0f / 0.18f );
	else if ( r <= 0.44f )
		flMip = 1.0f + ( r - 0.18f ) * ( 1.0f / 0.26f );
	else if ( r <= 0.74f )
		flMip = 2.0f + ( r - 0.44f ) * ( 1.0f / 0.30f );
	else
		flMip = 3.0f + ( r - 0.74f ) * ( 1.0f / 0.26f );
	flMip = clamp( flMip, 0.0f, 4.0f );
	const int iLo = (int)floor( flMip );
	const int iHi = min( iLo + 1, 4 );
	const float flFrac = frac( flMip );

	const float3 cLo = SkyIBL_SampleLevel( sSkyIBL, octUV, iLo );
	if ( flFrac < 0.005f || iLo == iHi )
		return cLo;
	const float3 cHi = SkyIBL_SampleLevel( sSkyIBL, octUV, iHi );
	return lerp( cLo, cHi, flFrac );
}

// Cosine-weighted hemisphere diffuse sky+ground irradiance lookup (Tile 4, 64x64 @ (192, 64))
float3 SampleSkyIBL_Diffuse( sampler sSkyIBL, float3 N )
{
	const float2 octUV = EncodeOctNormal( normalize( N ) );
	const float2 uv = SkyIBL_TileUV( octUV, float2( 192.0f, 64.0f ), 64.0f );
	return tex2Dlod( sSkyIBL, float4( uv, 0.0f, 0.0f ) ).rgb;
}

#endif // HL2RPM_IBL_FXC_H
