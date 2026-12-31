// Surface film and standing water share a target at load and at equilibrium.
// A preset's wetness is not an additive rain rate. In particular a long
// drizzle can darken the pavement without filling every depression.
#pragma once

namespace WeatherSurface
{
	inline float Unit( float value )
	{
		return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
	}

	inline float PoolTarget( float wetness )
	{
		const float t = Unit( 2.0f * wetness - 1.0f );
		const float pools = t * t * ( 3.0f - 2.0f * t );
		return pools < Unit( wetness ) ? pools : Unit( wetness );
	}

	inline float Move( float v, float target, float step )
	{
		if ( v < target - step ) return v + step;
		if ( v > target + step ) return v - step;
		return target;
	}

	inline void Advance( float dt, float rain, float presetWetness, float sunlight, float &film, float &pools )
	{
		if ( dt <= 0.0f )
			return;
		rain = Unit( rain );
		const float target = Unit( presetWetness );
		// Damp air leaves a film. The pool reservoir fills only under
		// actual rainfall, after the film has reached saturation.
		const float evaporation = ( 0.0025f + 0.006f * Unit( sunlight ) ) * ( 1.0f - 0.7f * rain );
		const float deposition = rain > 0.02f ? 0.015f + 0.06f * rain : 0.01f;
		film = Move( film, target, dt * ( film < target ? deposition : evaporation ) );

		const float capacity = PoolTarget( target );
		if ( pools > capacity )
			pools = Move( pools, capacity, dt * 0.5f * evaporation );
		else if ( rain > 0.02f && film > 0.5f )
			pools = Move( pools, capacity, dt * 0.02f * rain );
		if ( pools > film )
			pools = film;
	}
}
