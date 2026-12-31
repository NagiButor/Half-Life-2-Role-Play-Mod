#ifndef MERIDIAN_LAYER_HEIGHT_FXC_H
#define MERIDIAN_LAYER_HEIGHT_FXC_H

// Both the surface segment and the rest of the sky use the same
// exponential layer. Distance is in 1000 HU. Integrating toward +Z
// to infinity gives 1 / (falloff * elevation). The view below the
// horizon is bounded by the map extent to avoid division by zero.
float MeridianLayerFalloff( float rate )
{
	return max( rate, 0.001f );
}

float MeridianLayerToSky( float rate, float elevation )
{
	return rcp( max( MeridianLayerFalloff( rate ) * elevation, 0.015f ) );
}
#endif
