// A scheduled ride advances the existing campaign clock on arrival.
// The ticket check and the actual transfer stay in the save system.
#ifndef HL2RPM_TIMETABLE_H
#define HL2RPM_TIMETABLE_H
#pragma once

#include <limits.h>

struct MeridianTimetable
{
	MeridianTimetable() : minutes( 0 ), interval( 0 ), first( 0 ) {}

	// A single departure has a deadline in campaign state. A recurring
	// service has a phase and a period in minutes, repeated every day.
	bool Valid() const
	{
		if ( minutes < 1 || minutes > 1440 )
			return false;
		if ( interval == 0 )
			return first == 0;
		return interval > 0 && interval <= 1440 && 1440 % interval == 0 &&
			first >= 0 && first < interval;
	}

	// Use absolute campaign minutes. At the published departure time the
	// doors have closed. Zero means there is no usable departure.
	int Arrival( double now, int deadline ) const
	{
		if ( !Valid() || !( now >= 0 && now <= INT_MAX - minutes ) )
			return 0;
		int due = deadline;
		if ( interval )
		{
			const int phase = (int)now % interval;
			const int wait = first > phase ? first - phase : interval + first - phase;
			if ( (int)now > INT_MAX - minutes - wait )
				return 0;
			due = (int)now + wait;
		}
		if ( due <= now || due > now + 1440.0 || due > INT_MAX - minutes )
			return 0;
		return due + minutes;
	}

	int minutes, interval, first;
};

#endif
