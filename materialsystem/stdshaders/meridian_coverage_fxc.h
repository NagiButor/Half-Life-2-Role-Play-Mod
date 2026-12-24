// In sky visibility + contact shadow mode there is no GTAO bent normal.
// The two spare UNORM8 channels carry the depth of the shading sample.
// This keeps both light resolves on the same surface at silhouettes.
#ifndef MERIDIAN_COVERAGE_FXC_H
#define MERIDIAN_COVERAGE_FXC_H

float2 MeridianEncodeDepth( float depth )
{
	// Sqrt distribution for sub-unit precision at ordinary room distances.
	// Zero denotes sky / viewmodel and is never an eligible world sample.
	float packed = sqrt( saturate( depth * ( 1.0f / 65536.0f ) ) ) * 255.0f;
	return depth >= 2.5f ? float2( floor( packed ) * ( 1.0f / 255.0f ), frac( packed ) ) : float2( 0, 0 );
}

float2 MeridianCoverage( sampler coverage, float2 uv, float z, float2 texel, float scale )
{
	// Sample texel centres only: interpolation of encoded depth across
	// geometry is invalid. The half-sized target can have padded borders.
	const float2 coord = uv / texel - 0.5f;
	const float2 f = frac( coord );
	const float2 base = ( floor( coord ) + 0.5f ) * texel;
	const float2 lo = max( base, texel * 0.5f ) * scale;
	const float2 hi = min( base + texel, 1.0f - texel * 0.5f ) * scale;
	const float4 a = tex2Dlod( coverage, float4( lo, 0, 0 ) );
	const float4 b = tex2Dlod( coverage, float4( hi.x, lo.y, 0, 0 ) );
	const float4 c = tex2Dlod( coverage, float4( lo.x, hi.y, 0, 0 ) );
	const float4 d = tex2Dlod( coverage, float4( hi, 0, 0 ) );
	const float4 root = float4( a.b, b.b, c.b, d.b ) * 256.0f +
		float4( a.a, b.a, c.a, d.a ) * ( 256.0f / 255.0f );
	const float4 depths = root * root;
	const float4 delta = abs( depths - z );
	const float4 area = float4( 1.0f - f.x, f.x, 1.0f - f.x, f.x ) *
		float4( 1.0f - f.y, 1.0f - f.y, f.y, f.y );

	// Flat core followed by a smooth depth falloff. Subtract the nearest
	// error so there is still a well-conditioned result if the foreground
	// occupies all four low-resolution texels.
	const float4 error = delta + ( 1.0f - step( 2.45f, depths ) ) * 1e7f;
	const float nearest = min( min( error.x, error.y ), min( error.z, error.w ) );
	const float4 residual = max( error - max( nearest, max( z * 0.03f, 2.2f ) ), 0.0f );
	const float4 w = area * exp2( -min( residual * ( 1.44269504f / max( z * 0.022f, 1.65f ) ), 18.0f ) );
	const float inv = rcp( dot( w, 1.0f ) );
	const float occ = dot( w, float4( a.r, b.r, c.r, d.r ) ) * inv;
	const float sky = dot( w, float4( a.g, b.g, c.g, d.g ) ) * inv;
	const float fade = saturate( ( z - dot( w, depths ) * inv - max( z * 0.08f, 5.0f ) ) / max( z * 0.12f, 6.0f ) );
	return float2( lerp( occ, 1.0f, fade ), sky );
}

#endif
