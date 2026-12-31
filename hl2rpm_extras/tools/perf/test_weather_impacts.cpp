// Build as an ordinary C++ console test. No Source SDK libraries required.
#include <cassert>
#include <cmath>
#include "../../../game/client/weather/weather_impacts.h"

int main()
{
	CWeatherImpacts<int, 4> q;
	int drop = -1;
	float age = -1;
	assert( q.Schedule( 1.0f, 1 ) );
	assert( q.Schedule( 0.2f, 2 ) );
	assert( q.Schedule( 0.4f, 3 ) );
	assert( q.Schedule( 0.0f, 4 ) );
	assert( !q.Schedule( 0.5f, 5 ) );
	assert( q.Take( 0.0f, 0.02f, drop, age ) && drop == 4 && age == 0.0f );
	for ( int i = 0; i < 20; ++i )
		assert( !q.Take( 0.19f, 0.02f, drop, age ) );
	assert( q.Take( 0.21f, 0.02f, drop, age ) && drop == 2 && std::fabs( age - 0.01f ) < 0.0001f );
	assert( !q.Take( 0.55f, 0.02f, drop, age ) );
	assert( q.Take( 1.0f, 0.02f, drop, age ) && drop == 1 );
	assert( !q.Take( 1.0f, 0.02f, drop, age ) );
	assert( q.Schedule( 10.0f, 9 ) );
	q.Clear();
	assert( !q.Take( 10.0f, 0.02f, drop, age ) );

	// Storm with 7500 emissions/sec, splash children consuming 3200/sec.
	// Half a second without rendering must not replay obsolete contacts.
	static CWeatherImpacts<float, 8192> storm;
	int splashes = 0;
	for ( int frame = 0; frame < 900; ++frame )
	{
		float now = frame / 60.0f;
		for ( int j = 0; j < 125; ++j )
		{
			float when = now + ( ( frame * 29 + j * 293 ) % 1001 ) / 1000.0f;
			assert( storm.Schedule( when, when ) );
		}
		if ( frame >= 501 && frame < 531 )
			continue;
		float hit;
		for ( int j = 0; j < 53 && storm.Take( now, 0.02f, hit, age ); ++j )
		{
			assert( hit <= now && now - hit <= 0.02f );
			++splashes;
		}
	}
	assert( splashes > 42000 );

	// Captured on a retractable glass panel at 60 Hz. A new snowflake
	// first appeared just above z=204 but inside Source's trace skin.
	const float skin = 1.0f / 32.0f, roof = 204.0f + skin;
	assert( PrecipBirthCovered( 204.00453f, roof ) );
	assert( PrecipBirthCovered( 203.12320f, roof ) );
	assert( !PrecipBirthCovered( 204.1f, roof ) );
	assert( PrecipStrikesCover( 204.00453f, 203.12320f, roof, skin ) );
	assert( PrecipStrikesCover( 204.0f, 203.0f, roof, skin ) );
	assert( PrecipStrikesCover( 252.0f, 195.0f, roof, skin ) );
	assert( !PrecipStrikesCover( 203.99f, 202.0f, roof, skin ) );
	assert( !PrecipStrikesCover( 204.0f, 204.01f, roof, skin ) );
	assert( !PrecipStrikesCover( 214.0f, 205.0f, roof, skin ) );
	return 0;
}
