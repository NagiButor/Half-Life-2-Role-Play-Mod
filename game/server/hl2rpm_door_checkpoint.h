// Version-1 datamap fields needed to identify rebuilt City 27 fixtures.
// All pointers borrow the checkpoint until the end of restore.
#ifndef HL2RPM_DOOR_CHECKPOINT_H
#define HL2RPM_DOOR_CHECKPOINT_H
#pragma once

#include <stdint.h>
#include <string.h>

namespace RPMCheckpoint
{
// Half-unit integer coordinates. Prefer exact initial placement over
// any index, including after a one-unit brush rounding adjustment.
inline int FixtureScore( int x, int y, int z, int a, int b, int c, bool sameID, bool sameOrder, bool exactOnly = false )
{
	const int64_t dx = int64_t( a ) - x, dy = int64_t( b ) - y, dz = int64_t( c ) - z;
	if ( exactOnly && ( dx || dy || dz ) )
		return -1;
	if ( dx < -2 || dx > 2 || dy < -2 || dy > 2 || dz < -2 || dz > 2 )
		return -1;
	return ( 12 - int( dx*dx + dy*dy + dz*dz ) ) * 4 + ( sameID ? 2 : 0 ) + ( sameOrder ? 1 : 0 );
}

struct Door
{
	const char *name;
	int state;
	bool locked, backward;
	float slideEnd[3];
	bool haveEnd;
};

enum class Inspect { Name, Swing, Slide };

// Never dispatch a partial datamap into a spawned prop. The original
// coordinates can be stale, and resolving EHANDLEs requires the complete
// remap table. Inspect just the identity, latch and direction here.
template <class Symbols>
bool ReadFixture( const void *bytes, uint32_t size, const Symbols &symbols, Door &result, Inspect mode )
{
	const unsigned char *p = static_cast<const unsigned char *>( bytes );
	const unsigned char *goal = nullptr, *back = nullptr;
	Door door = {};
	bool haveState = false, haveLock = false;
	while ( p && size >= 8 )
	{
		uint32_t block[2];
		memcpy( block, p, 8 );
		p += 8;
		size -= 8;
		if ( block[1] > size / 8 )
			return false;
		const char *type = symbols.GetString( block[0] );
		const bool entity = !strcmp( type, "CBaseEntity" );
		const bool slider = mode == Inspect::Slide;
		const bool latch = !strcmp( type, slider ? "CBaseDoor" : "CBasePropDoor" );
		const bool motion = slider ? !strcmp( type, "CBaseToggle" ) : latch;
		const bool leaf = mode == Inspect::Swing && !strcmp( type, "CPropDoorRotating" );
		for ( uint32_t i = 0; i < block[1]; ++i )
		{
			if ( size < 8 )
				return false;
			uint32_t field[2];
			memcpy( field, p, 8 );
			p += 8;
			size -= 8;
			const uint32_t len = field[1];
			if ( len > size )
				return false;
			const char *key = symbols.GetString( field[0] );
			if ( entity && !strcmp( key, "m_iName" ) && len > 1 && memchr( p, 0, len ) == p + len - 1 )
				door.name = reinterpret_cast<const char *>( p );
			if ( motion && !strcmp( key, slider ? "m_toggle_state" : "m_eDoorState" ) && len == sizeof( door.state ) )
			{
				memcpy( &door.state, p, len );
				haveState = true;
			}
			if ( slider && motion && !strcmp( key, "m_vecPosition2" ) && len == sizeof( door.slideEnd ) )
			{
				memcpy( door.slideEnd, p, len );
				door.haveEnd = true;
			}
			if ( latch && !strcmp( key, "m_bLocked" ) && len == 1 && *p <= 1 )
			{
				door.locked = *p != 0;
				haveLock = true;
			}
			if ( leaf && len == 3 * sizeof( float ) )
			{
				if ( !strcmp( key, "m_angGoal" ) ) goal = p;
				if ( !strcmp( key, "m_angRotationOpenBack" ) ) back = p;
			}
			p += len;
			size -= len;
		}
		if ( slider && latch )
		{
			if ( !door.name || !haveState || !haveLock )
				return false;
			result = door;
			return true;
		}
		if ( mode == Inspect::Name && entity )
		{
			result = door;
			return door.name != nullptr;
		}
		if ( leaf )
		{
			if ( !door.name || !haveState || !haveLock || !goal || !back )
				return false;
			door.backward = !memcmp( goal, back, 3 * sizeof( float ) );
			result = door;
			return true;
		}
	}
	return false;
}

template <class Symbols>
bool ReadDoor( const void *bytes, uint32_t size, const Symbols &symbols, Door &result )
{
	return ReadFixture( bytes, size, symbols, result, Inspect::Swing );
}

template <class Symbols>
bool ReadSlider( const void *bytes, uint32_t size, const Symbols &symbols, Door &result )
{
	return ReadFixture( bytes, size, symbols, result, Inspect::Slide );
}

template <class Symbols>
const char *ReadTargetName( const void *bytes, uint32_t size, const Symbols &symbols )
{
	Door fields = {};
	return ReadFixture( bytes, size, symbols, fields, Inspect::Name ) ? fields.name : nullptr;
}
} // namespace RPMCheckpoint
#endif
