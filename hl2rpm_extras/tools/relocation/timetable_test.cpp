// Standalone regression test for the same clock used at ChangeLevel.
#include "../../../game/shared/hl2rpm_timetable.h"
#include <assert.h>
#include <limits>

int main()
{
	MeridianTimetable t;
	assert( !t.Valid() && !t.Arrival( 155.0, 160 ) );
	t.minutes = 12;
	assert( t.Valid() && t.Arrival( 59.999, 60 ) == 72 );
	assert( !t.Arrival( 60.0, 60 ) );
	assert( !t.Arrival( 60.0, 1501 ) && t.Arrival( 60.0, 1500 ) == 1512 );
	assert( !t.Arrival( -1, 99 ) && !t.Arrival( 20.0, 0 ) );
	assert( !t.Arrival( INT_MAX - 100, INT_MAX - 1 ) );
	assert( !t.Arrival( std::numeric_limits<double>::quiet_NaN(), 720 ) );

	t.interval = 120;
	t.first = 20;
	t.minutes = 17;
	assert( t.Valid() );
	assert( t.Arrival( 7 * 60 + 18.75, 0 ) == 8 * 60 + 37 );
	assert( t.Arrival( 8 * 60 + 20, 0 ) == 10 * 60 + 37 );
	assert( t.Arrival( 23 * 60 + 59.99, 0 ) == 1440 + 37 );
	assert( !t.Arrival( INT_MAX - 60, 0 ) );
	for ( int period = 1; period <= 1440; ++period )
	{
		t.interval = period;
		t.first = period / 3;
		assert( t.Valid() == ( 1440 % period == 0 ) );
		if ( !t.Valid() )
			continue;
		for ( int minute = 0; minute < 4320; ++minute )
		{
			const int start = t.Arrival( minute + 0.9375, 0 ) - t.minutes;
			assert( start > minute && start <= minute + period );
			assert( start % period == t.first );
		}
	}
	t.interval = 120;
	t.first = 120;
	assert( !t.Valid() );
	t.first = -1;
	assert( !t.Valid() );
	t.first = 1;
	t.interval = -1;
	assert( !t.Valid() );
	t.interval = 0;
	assert( !t.Valid() );
	return 0;
}
