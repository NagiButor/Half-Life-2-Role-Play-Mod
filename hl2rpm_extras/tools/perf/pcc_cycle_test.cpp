// Compile as plain C++ on the host, outside the game project.
#include "../../../game/client/hl2rpm_pcc_cycle.h"
#include <stdio.h>
#include <stdlib.h>

using namespace PCCCycle;

static void Check( bool success )
{
	if ( !success ) abort();
}

static float Weight( const Pair &p, int slot )
{
	return ( p.a == slot ? 1.0f - p.weight : 0.0f ) + ( p.b == slot ? p.weight : 0.0f );
}

int main()
{
	int tested = 0;
	float maxTime = 0.0f, maxClouds = 0.0f;
	for ( int seconds = -5; seconds <= 86405; seconds += 5 )
	{
		float t = seconds / 3600.0f;
		for ( int k = -1; k <= 101; ++k )
		{
			float clouds = k / 100.0f;
			const Pair a = Select( t, clouds );
			const Pair b = Select( t + 5.0f / 3600.0f, clouds );
			const Pair c = Select( t, clouds + 0.001f );
			Check( a.a >= NIGHT && a.b >= NIGHT && a.a <= CLOUDY && a.b <= CLOUDY );
			Check( a.weight >= 0.0f && a.weight <= 1.0f && ( a.weight > 0.0f ) == ( a.a != a.b ) );
			if ( t < 4 || t >= 20.5f ) Check( a.a == NIGHT && a.b == NIGHT );
			if ( t <= 7.5f || t >= 16.75f ) Check( Weight( a, CLOUDY ) == 0.0f );
			for ( int s = NIGHT; s <= CLOUDY; ++s )
			{
				float u = Weight( a, s );
				float dt = fabsf( u - Weight( b, s ) );
				float dw = fabsf( u - Weight( c, s ) );
				if ( dt > maxTime ) maxTime = dt;
				if ( dw > maxClouds ) maxClouds = dw;
				Check( dt < .0016f && dw < .006f );
			}
			++tested;
		}
	}
	Check( Select( 12, 1 ).a == CLOUDY && Select( 12, 0 ).a == DAY );
	Check( Select( 5.5f, 1 ).a == DAWN && Select( 18.25f, 1 ).a == SUNSET );
	printf( "%d pairs tested, maximum step in 5 seconds %.6f, per .001 coverage %.6f\n", tested, maxTime, maxClouds );
	return 0;
}
