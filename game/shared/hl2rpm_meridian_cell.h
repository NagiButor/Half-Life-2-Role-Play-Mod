// Map geometry, physics, PVS and the network stay in local coordinates.
// This offset is only for queries and world-space procedural effects.
#ifndef HL2RPM_MERIDIAN_CELL_H
#define HL2RPM_MERIDIAN_CELL_H
#pragma once

#include "filesystem.h"
#include "tier1/KeyValues.h"

struct MeridianCell
{
	MeridianCell() : origin( 0.0f, 0.0f ), unitsPerMeter( 1.0f ), active( false ) {}

	bool Load( const char *map, const char *landmark = NULL, const char *target = NULL )
	{
		active = false;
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
