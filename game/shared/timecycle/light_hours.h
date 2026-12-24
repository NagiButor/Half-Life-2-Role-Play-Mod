#pragma once

// A single rule for classic lightstyles and their deferred conversions.
// Negative bounds are unspecified. Endpoints are half-open, including
// across midnight. Equal bounds mean a full day.
inline bool LightHoursEnabled( float hour, float from, float to )
{
	from = from < 0.0f ? 0.0f : fmodf( from, 24.0f );
	to = to < 0.0f ? 0.0f : fmodf( to, 24.0f );
	hour = fmodf( hour, 24.0f );
	if ( hour < 0.0f )
		hour += 24.0f;
	return from == to || ( from < to ? hour >= from && hour < to : hour >= from || hour < to );
}
