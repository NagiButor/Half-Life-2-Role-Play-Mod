#include "../../../game/client/weather/weather_edge.h"
#include <cassert>

int main()
{
	using namespace PrecipEdge;
	// The side view at (-1845,-386) expired in the sky cache but
	// remained a valid fine height in the impact cache.
	assert( Fresh( 1639, 8.01f, 8.0f ) );
	for ( unsigned int i = 0; i < 16384; ++i )
	{
		assert( !Fresh( i, -0.01f, 8.0f ) );
		assert( Fresh( i, 5.99f, 8.0f ) );
		assert( !Fresh( i, 10.0f, 8.0f ) );
	}
	assert( !Boundary( 0, 0 ) && !Boundary( -4, 12 ) );
	assert( Boundary( -4, 152 ) && Boundary( 152, -4 ) );
	assert( Boundary( 1e9f, 2 ) && !Boundary( 1e9f, 1e9f ) );
	for ( int cx = -17; cx <= 17; ++cx )
		for ( int cy = -17; cy <= 17; ++cy )
		{
			unsigned mask = 0;
			for ( int x = 0; x < WIDTH; ++x )
				for ( int y = 0; y < WIDTH; ++y )
				{
					const float px = (float)( cx * WIDTH + x );
					const float py = (float)( cy * WIDTH + y );
					const int q = Subcell( px, py );
					assert( q >= 0 && q < COUNT );
					mask |= 1u << q;
					assert( q == x / STEP + SIDE * ( y / STEP ) );
					assert( fabsf( Centre( cx, q % SIDE ) - px ) <= STEP * 0.5f );
					assert( fabsf( Centre( cy, q / SIDE ) - py ) <= STEP * 0.5f );
				}
			assert( mask == ( 1u << COUNT ) - 1u );
		}

	// Real gate on the station approach. Both probes used to sample
	// exactly the same 16 HU column, on the sheltered side.
	for ( int y = -400; y < -384; ++y )
	{
		const int q = Subcell( -1856, (float)y );
		assert( ( Centre( -25, q / SIDE ) < -392 ) == ( y < -392 ) );
	}
}
