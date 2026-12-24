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

// The five roughness stops occupy one large tile and a 2x2 block
// of small tiles. Compute both locations from the same thresholds.
// EncodeOctNormal already divides by L1 length, so no L2 normalization.
float3 SampleSkyIBL_Spec( sampler sSkyIBL, float3 R, float perceptualRoughness )
{
	const float2 oct = saturate( EncodeOctNormal( R ) );
	const float r = saturate( perceptualRoughness );
	const float3 stops = step( float3( 0.18f, 0.44f, 0.74f ), r.xxx );
	const float4 ramps = saturate( ( r.xxxx - float4( 0.0f, 0.18f, 0.44f, 0.74f ) )
		* float4( 1.0f / 0.18f, 1.0f / 0.26f, 1.0f / 0.30f, 1.0f / 0.26f ) );
	const float t = dot( ramps, 1.0f.xxxx ) - dot( stops, 1.0f.xxx );
	const float2 u = oct * 63.0f + 0.5f;
	const float2 lo = lerp( oct * 127.0f + 0.5f, u + 64.0f * float2( 2.0f + stops.y - stops.z, stops.z ), stops.x );
	const float2 hi = u + 64.0f * float2( 2.0f + stops.x - stops.y + stops.z, stops.y );
	const float2 inv = float2( 1.0f / 256.0f, 1.0f / 128.0f );
	const float3 a = tex2Dlod( sSkyIBL, float4( lo * inv, 0, 0 ) ).rgb;
	const float3 b = tex2Dlod( sSkyIBL, float4( hi * inv, 0, 0 ) ).rgb;
	return lerp( a, b, t < 0.005f ? 0.0f : saturate( t ) );
}

float3 SampleSkyIBL_Diffuse( sampler sSkyIBL, float3 N )
{
	const float2 octUV = EncodeOctNormal( normalize( N ) );
	const float2 uv = SkyIBL_TileUV( octUV, float2( 192.0f, 64.0f ), 64.0f );
	return tex2Dlod( sSkyIBL, float4( uv, 0.0f, 0.0f ) ).rgb;
}

#endif // HL2RPM_IBL_FXC_H
