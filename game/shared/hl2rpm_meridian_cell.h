// Map geometry, physics, PVS and the network stay in local coordinates.
// This offset is only for queries and world-space procedural effects.
#ifndef HL2RPM_MERIDIAN_CELL_H
#define HL2RPM_MERIDIAN_CELL_H
#pragma once

#include "filesystem.h"
#include "tier1/KeyValues.h"
#include "hl2rpm_timetable.h"

// A one-way vehicle may use two different global endpoints. The
// destination still needs a reciprocal link for save/restore validation.
// Only the boarding map declares the fare and timetable.
struct MeridianService : public MeridianTimetable
{
	MeridianService() : offset( 0, 0 )
	{
		ticket[0] = departure[0] = 0;
	}

	bool Load( KeyValues *cell, const char *landmark )
	{
		KeyValues *table = cell->FindKey( "departures" );
		KeyValues *row = table ? table->FindKey( landmark ) : NULL;
		if ( !row || !row->FindKey( "dx" ) || !row->FindKey( "dy" ) )
			return false;
		const char *pass = row->GetString( "ticket" );
		const char *when = row->GetString( "departure" );
		const bool repeat = row->FindKey( "interval" ) != NULL;
		if ( repeat != ( row->FindKey( "first" ) != NULL ) ||
			repeat == ( row->FindKey( "departure" ) != NULL ) )
			return false;
		minutes = row->GetInt( "minutes" );
		interval = row->GetInt( "interval" );
		first = row->GetInt( "first" );
		if ( !*pass || ( repeat ? interval <= 0 : !*when ) ||
			V_strlen( pass ) >= sizeof( ticket ) || V_strlen( when ) >= sizeof( departure ) || !Valid() )
			return false;
		V_strncpy( ticket, pass, sizeof( ticket ) );
		V_strncpy( departure, when, sizeof( departure ) );
		offset.Init( float( row->GetInt( "dx" ) ), float( row->GetInt( "dy" ) ) );
		return true;
	}

	char ticket[32], departure[32];
	Vector2D offset;
};

struct MeridianCell
{
	MeridianCell() : origin( 0.0f, 0.0f ), unitsPerMeter( 1.0f ), active( false ) {}

	bool Load( const char *map, const char *landmark = NULL, const char *target = NULL, MeridianService *service = NULL )
	{
		active = false;
		if ( service ) *service = MeridianService();
		origin.Init();
		unitsPerMeter = 1.0f;
		if ( !map || !map[0] || !filesystem )
			return false;

		char bare[MAX_PATH];
		V_FileBase( map, bare, sizeof( bare ) );
		KeyValues *catalog = new KeyValues( "Meridian" );
		KeyValues::AutoDelete release( catalog );
		if ( !catalog->LoadFromFile( filesystem, "scripts/meridian_cells.txt", "GAME" )
			|| catalog->GetInt( "version" ) != 1 )
			return false;
		KeyValues *cell = catalog->FindKey( bare );
		if ( !cell || !cell->FindKey( "x" ) || !cell->FindKey( "y" ) )
			return false;
		if ( target )
		{
			KeyValues *here = cell->FindKey( "links" );
			KeyValues *there = catalog->FindKey( target );
			there = there ? there->FindKey( "links" ) : NULL;
			if ( !here || !there || !landmark || !landmark[0] ||
				Q_stricmp( here->GetString( landmark, "" ), target ) ||
				Q_stricmp( there->GetString( landmark, "" ), bare ) )
				return false;
			if ( !V_strnicmp( landmark, "rpm_d_ride_", 11 ) && ( !service || !service->Load( cell, landmark ) ) )
				return false;
		}
		const float scale = catalog->GetFloat( "hu_per_m" );
		const int x = cell->GetInt( "x" ), y = cell->GetInt( "y" );
		if ( !( scale > 0.0f && scale < 1000.0f ) || x < -8388608 || x > 8388608 || y < -8388608 || y > 8388608 )
			return false;

		origin.Init( (float)x, (float)y );
		unitsPerMeter = scale;
		active = true;
		return true;
	}

	Vector2D origin;
	float unitsPerMeter;
	bool active;
};

#endif
