// View of the few version-1 datamap fields that survive a door being
// rehung. All pointers borrow the checkpoint until the end of restore.
#ifndef HL2RPM_DOOR_CHECKPOINT_H
#define HL2RPM_DOOR_CHECKPOINT_H
#pragma once

#include <stdint.h>
#include <string.h>

namespace RPMCheckpoint
{
struct Door
{
	const char *name;
	int state;
	bool locked, backward;
};

// Never dispatch a partial datamap into a spawned prop. The original
// coordinates can be stale, and resolving EHANDLEs requires the complete
// remap table. Inspect just the identity, latch and direction here.
template <class Symbols>
bool ReadDoor( const void *bytes, uint32_t size, const Symbols &symbols, Door &result )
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
		const bool latch = !strcmp( type, "CBasePropDoor" );
		const bool leaf = !strcmp( type, "CPropDoorRotating" );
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
			if ( latch && !strcmp( key, "m_eDoorState" ) && len == sizeof( door.state ) )
			{
				memcpy( &door.state, p, len );
				haveState = true;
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
} // namespace RPMCheckpoint
#endif
