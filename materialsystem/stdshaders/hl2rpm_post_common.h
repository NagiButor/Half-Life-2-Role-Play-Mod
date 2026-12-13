//========= HL2RPM ============================================================//
//
// Shared helpers of the HL2RPM Linear FP16 HDR post-processing pipeline
// (hl2rpm_lum_ps30, hl2rpm_bloom_ps30, hl2rpm_postfx_ps30, hl2rpm_dof_ps30):
//   - Linear FP16 HDR decode (with transparent fallback for 8-bit LDR)
//   - Exact IEC 61966-2-1 Linear -> sRGB transfer
//   - AgX (Punchy), ACES Filmic (Stephen Hill RRT+ODT), Khronos PBR Neutral,
//     and Legacy Soft-Shoulder tonemappers
//
//=============================================================================//

#ifndef HL2RPM_POST_COMMON_H
#define HL2RPM_POST_COMMON_H

static const float3 g_vecLumWeights = float3( 0.2126, 0.7152, 0.0722 );

float3 PostToLinear( float3 c )
{
	return c * c;
}

// Safe finiteness guard (D3D9/HLSL max/clamp does not always strip NaN!)
float3 PostSanitizeHDR( float3 c, float flMaxVal )
{
	const float3 safe = ( c >= 0.0 ) ? c : float3( 0.0, 0.0, 0.0 );
	return min( safe, flMaxVal.xxx );
}

// Exact IEC 61966-2-1 sRGB -> Linear inverse transfer (exact 1:1 round-trip with PostLinearToSRGB;
// avoids 1.2x-2.8x deep-shadow crush caused by decoding with pow(2.2) then re-encoding with 12.92 toe!)
float3 PostSRGBToLinear( float3 s )
{
	s = saturate( s );
	const float3 lo = s * ( 1.0 / 12.92 );
	const float3 hi = pow( max( ( s + 0.055 ) * ( 1.0 / 1.055 ), 1e-5 ), 2.4 );
	return ( s <= 0.04045 ) ? lo : hi;
}

// Decode scene tap: linear FP16 HDR passes straight through (NaN-safe, clamped >= 0),
// legacy 8-bit gamma fallback linearizes with exact IEC sRGB->Linear (eliminates LDR DoF focus-edge dark band!)
float3 PostDecodeInput( float3 c, float flIsHDR )
{
	const float3 safe = ( c >= 0.0 ) ? c : float3( 0.0, 0.0, 0.0 );
	return ( flIsHDR > 0.5 ) ? safe : PostSRGBToLinear( safe );
}

// Exact IEC 61966-2-1 Linear -> sRGB display encoding (preserves deep shadow contrast)
float3 PostLinearToSRGB( float3 lin )
{
	lin = max( lin, 0.0 );
	const float3 lo = lin * 12.92;
	const float3 hi = 1.055 * pow( max( lin, 1e-5 ), 1.0 / 2.4 ) - 0.055;
	return saturate( ( lin <= 0.0031308 ) ? lo : hi );
}

// Eye adaptation: exposure for the adapted average (log) luminance of the frame.
// p: x key luminance (keeps exposure 1), y adaptation strength (0..1), z min, w max
float PostExposure( float flAvgLogLum, float4 p )
{
	const float flAvg = exp2( flAvgLogLum * 1.44269504 );
	return clamp( pow( p.x / max( flAvg, 1e-4 ), p.y ), p.z, p.w );
}

//-----------------------------------------------------------------------------
// AgX (Troy Sobotka / Blender 4.x, minimal analytical 6th-order fit)
// PostTonemapAgX_SRGB returns display-encoded sRGB in [0, 1] directly (avoids
// lossless sRGB->Linear->sRGB pow() round-trip when saturation == 1.0).
// PostTonemapAgX returns display-referred LINEAR RGB in [0, 1] with Punchy look.
//-----------------------------------------------------------------------------
float3 PostTonemapAgX_SRGB( float3 lin )
{
	lin = max( lin, 0.0 );

	// Inset matrix (Rec.709 Linear -> AgX working space; row sums == 1.0)
	float3 v;
	v.r = dot( lin, float3( 0.842479062253094,  0.0784335999999992, 0.0792237451477643 ) );
	v.g = dot( lin, float3( 0.0423282422610123, 0.878468636469772,  0.0791661274605434 ) );
	v.b = dot( lin, float3( 0.0423756549057051, 0.0784336,          0.879142973793104  ) );

	// Log2 encoding over [-12.47393, +4.026069] EV (16.5 stops)
	const float minEv = -12.47393;
	const float invEvSpan = 1.0 / 16.5;
	v = saturate( ( log2( max( v, 1e-6 ) ) - minEv ) * invEvSpan );

	// 6th-order polynomial sigmoid contrast curve (display-gamma space)
	const float3 x2 = v * v;
	const float3 x4 = x2 * x2;
	v = + 15.5    * x4 * x2
	    - 40.14   * x4 * v
	    + 31.96   * x4
	    - 6.868   * x2 * v
	    + 0.4298  * x2
	    + 0.1191  * v
	    - 0.00232;

	// Outset matrix FIRST (exact inverse of Inset; returns to Rec.709 display-encoded space before applying Punchy look!)
	v = saturate( v );
	float3 outVal;
	outVal.r = dot( v, float3(  1.19687900512017,  -0.0980208811401368, -0.0990297440797205 ) );
	outVal.g = dot( v, float3( -0.0528968517574562, 1.15190312990417,   -0.0989611768448433 ) );
	outVal.b = dot( v, float3( -0.0529716355144438,-0.0980434501171241,  1.15107367264116   ) );
	outVal = saturate( outVal );

	// Refined AgX Punchy look in Rec.709 space (clean modern contrast & saturation without inset-space gamut clipping!)
	outVal = pow( max( outVal, 1e-5 ), 1.08 );
	const float luma = dot( outVal, g_vecLumWeights );
	return saturate( luma + 1.08 * ( outVal - luma ) );
}

float3 PostTonemapAgX( float3 lin )
{
	// Exact IEC sRGB->Linear decode (lossless 1:1 round-trip with PostLinearToSRGB; fixes 1.2-2.8x deep-shadow black crush!)
	return PostSRGBToLinear( PostTonemapAgX_SRGB( lin ) );
}

//-----------------------------------------------------------------------------
// ACES Filmic (Stephen Hill RRT + ODT fit), mid-grey aligned with AgX
//-----------------------------------------------------------------------------
float3 PostTonemapACES( float3 lin )
{
	lin = max( lin, 0.0 ) * 1.35;

	float3 v;
	v.r = dot( lin, float3( 0.59719, 0.35458, 0.04823 ) );
	v.g = dot( lin, float3( 0.07600, 0.90834, 0.01566 ) );
	v.b = dot( lin, float3( 0.02840, 0.13383, 0.83777 ) );

	const float3 a = v * ( v + 0.0245786 ) - 0.000090537;
	const float3 b = v * ( 0.983729 * v + 0.4329510 ) + 0.238081;
	v = a / b;

	float3 outVal;
	outVal.r = dot( v, float3(  1.60475, -0.53108, -0.07367 ) );
	outVal.g = dot( v, float3( -0.10208,  1.10813, -0.00605 ) );
	outVal.b = dot( v, float3( -0.00327, -0.07276,  1.07602 ) );
	return saturate( outVal );
}

//-----------------------------------------------------------------------------
// Khronos PBR Neutral (2024): exact 1:1 hue/saturation fidelity below 0.76
//-----------------------------------------------------------------------------
float3 PostTonemapPBRNeutral( float3 color )
{
	color = max( color, 0.0 );
	const float startCompression = 0.76;
	const float desaturation = 0.15;

	const float x = min( color.r, min( color.g, color.b ) );
	const float offset = ( x < 0.08 ) ? ( x - 6.25 * x * x ) : 0.04;
	color -= offset;

	const float peak = max( color.r, max( color.g, color.b ) );
	if ( peak < startCompression )
		return saturate( color );

	const float d = 1.0 - startCompression;
	const float newPeak = 1.0 - d * d / ( peak + d - startCompression );
	color *= newPeak / max( peak, 1e-5 );

	const float g = 1.0 - 1.0 / ( desaturation * ( peak - newPeak ) + 1.0 );
	return saturate( lerp( color, newPeak.xxx, g ) );
}

//-----------------------------------------------------------------------------
// Legacy HL2RPM soft shoulder (r_hl2rpm_tonemap 0, for A/B comparison)
// Works smoothly on Linear FP16 HDR even when exposure <= 1.0 (no flat white clip!)
//-----------------------------------------------------------------------------
float3 PostTonemapLegacy( float3 lin, float s0, float exposure )
{
	lin = max( lin, 0.0 );
	const float shoulder = clamp( s0, 0.25, 0.88 );
	const float head = max( 1.0 - shoulder, 1e-3 );
	const float3 over = max( lin - shoulder, 0.0 );
	const float3 compressed = shoulder + head * ( over / ( over + head ) );
	return saturate( ( lin > shoulder ) ? compressed : lin );
}

#endif // HL2RPM_POST_COMMON_H
