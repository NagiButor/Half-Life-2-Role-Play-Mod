// Two cubemap samplers are available in the fused D3D9 lighting pass.
// Keep the choices and weights independent of texture loading for tests.
#ifndef HL2RPM_PCC_CYCLE_H
#define HL2RPM_PCC_CYCLE_H

#include <math.h>

namespace PCCCycle
{
	enum Slot { NIGHT, DAWN, DAY, SUNSET, CLOUDY };

	struct Pair
	{
		int a, b;
		float weight;
	};

	inline float Smooth( float x )
	{
		if ( x <= 0.0f ) return 0.0f;
		if ( x >= 1.0f ) return 1.0f;
		return x * x * ( 3.0f - 2.0f * x );
	}

	// If the second image arrives while its neighbour is on screen,
	// ramp in its contribution. Ordinary clock/weather motion and camera
	// cuts into an already resident pair must incur no extra filtering.
	struct Arrival
	{
		int a, b;
		float started, firstWeight;

		float Blend( Pair pair, bool haveA, bool haveB, float now )
		{
			if ( haveA != haveB )
			{
				a = pair.a;
				b = pair.b;
				started = now;
				firstWeight = haveB ? 1.0f : 0.0f;
				return firstWeight;
			}
			const float t = ( now - started ) / 0.12f;
			if ( haveA && a != b && pair.a == a && pair.b == b && t >= 0 && t < 1.0f )
				return firstWeight + ( pair.weight - firstWeight ) * Smooth( t );
			a = b = 0;
			return pair.weight;
		}
	};

	// Console time jumps and scripted weather changes may skip the
	// shared endpoint between consecutive pairs. Never extend the life
	// of the old sample by treating a held read as a fresh arrival.
	struct RecentPair
	{
		Pair value;
		float time;
		bool valid;

		void Remember( Pair pair, float now )
		{
			value = pair;
			time = now;
			valid = true;
		}

		bool CanHold( float now ) const
		{
			return valid && now >= time && now - time < 0.25f;
		}
	};

	inline Pair Mix( int a, int b, float t )
	{
		// Do not pull a second HDR texture into memory on a plateau.
		if ( t <= 0.0f ) return { a, a, 0.0f };
		if ( t >= 1.0f ) return { b, b, 0.0f };
		return { a, b, t };
	}

	inline Pair Select( float hour, float coverage )
	{
		hour = fmodf( hour, 24.0f );
		if ( hour < 0.0f ) hour += 24.0f;

		// The fifth capture represents an overcast noon. Transition
		// through the same day image on both sides of the weather blend.
		// This avoids snapping between two clear slots during a storm.
		const float clouds = Smooth( ( coverage - 0.35f ) / 0.50f );
		const float morning = 8.5f - 1.0f * clouds;
		const float afternoon = 16.0f + 0.75f * clouds;
		if ( hour < 5.5f )
			return Mix( NIGHT, DAWN, Smooth( ( hour - 4.0f ) / 1.5f ) );
		if ( hour < morning )
			return Mix( DAWN, DAY, Smooth( ( hour - 5.5f ) / ( morning - 5.5f ) ) );
		if ( hour < afternoon )
		{
			const float rise = Smooth( ( hour - morning ) / 1.5f );
			const float set = Smooth( ( afternoon - hour ) / 1.5f );
			return Mix( DAY, CLOUDY, clouds * rise * set );
		}
		if ( hour < 18.25f )
			return Mix( DAY, SUNSET, Smooth( ( hour - afternoon ) / ( 18.25f - afternoon ) ) );
		return Mix( SUNSET, NIGHT, Smooth( ( hour - 18.25f ) / 2.25f ) );
	}
}

#endif
