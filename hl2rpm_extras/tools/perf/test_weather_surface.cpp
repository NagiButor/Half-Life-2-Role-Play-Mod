// Standalone test using the public weather preset values used in City 27.
#include <cassert>
#include <cmath>
#include <initializer_list>
#include "../../../game/client/weather/weather_surface.h"

struct Film
{
	float wet = 0.0f;
	float pools = 0.0f;

	void step( int hz, int seconds, float rain, float target, float sun = 0.0f )
	{
		for ( int i = 0; i < hz * seconds; ++i )
		{
			const float a = wet, b = pools;
			WeatherSurface::Advance( 1.0f / hz, rain, target, sun, wet, pools );
			assert( 0 <= pools && pools <= wet && wet <= 1 );
			assert( std::fabs( wet - a ) <= 0.076f / hz );
			assert( std::fabs( pools - b ) <= 0.021f / hz );
		}
	}
};

int main()
{
	for ( int hz : { 20, 30, 60, 144 } )
	{
		Film f;
		f.step( hz, 600, 0.25f, 0.45f ); // drizzle
		assert( f.wet == 0.45f && f.pools == 0 );
		f.step( hz, 600, 0.75f, 0.85f );
		assert( f.wet == 0.85f && std::fabs( f.pools - 0.784f ) < 0.0001f );
		f.step( hz, 60, 1, 1 );
		assert( f.wet == 1 && f.pools == 1 );
		f.step( hz, 3, 0.25f, 0.45f );
		assert( f.pools > 0.98f && f.pools < 1 );
		Film noon = f;
		noon.step( hz, 45, 0, 0, 1 );
		f.step( hz, 45, 0, 0 );
		assert( noon.pools < f.pools && noon.wet < f.wet );
		noon.step( hz, 220, 0, 0, 1 );
		assert( noon.wet == 0 && noon.pools == 0 );
		noon.step( hz, 50, 0, 0.15f ); // fog
		assert( noon.wet == 0.15f && noon.pools == 0 );
		WeatherSurface::Advance( 0.0f, 1, 1, 1, noon.wet, noon.pools );
		assert( noon.wet == 0.15f && noon.pools == 0 );
	}
	for ( int k = 0; k <= 100; ++k )
	{
		float target = float( k ) / 100;
		assert( WeatherSurface::PoolTarget( target ) <= target );
	}
}
