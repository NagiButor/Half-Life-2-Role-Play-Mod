// Use the same water column for opaque underwater geometry and for
// refracted scenery looking out through the underside of the surface.
// Source supplies an offset in units of the material's fog range.
// Preserve the artist's visibility range while replacing the hard cutoff
// at fogEnd by a smooth tail with per-channel extinction.
#ifndef MERIDIAN_WATER_FXC_H
#define MERIDIAN_WATER_FXC_H
float3 MeridianTransmission( float depth, float3 extinction )
{
	float d = clamp( depth, 0.0f, 6.0f );
	return exp2( -d * ( 1.1f + 2.6f * d ) * lerp( 1.0f, extinction, 0.68f ) );
}

float3 MeridianScatter( float3 tint, float zenith, float glow )
{
	// Dark volume colors are authored for LDR Source. Lift the mid-water
	// scattering with a smooth shoulder. Preserve luminous toxic liquids.
	float light = 1.0f + 6.5f * saturate( 1.0f - 4.0f * max( tint.r, max( tint.g, tint.b ) ) );
	float shade = 0.84f + 0.53f * zenith;
	return tint * lerp( light * shade, max( glow, 1.0f ), saturate( glow ) );
}
#endif
