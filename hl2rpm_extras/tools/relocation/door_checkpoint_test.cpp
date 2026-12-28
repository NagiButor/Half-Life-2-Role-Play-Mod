// Build standalone (C++17). Exercise the version-1 reader with unaligned
// integer fields, unknown data, omitted records and partial checkpoints.
#include "../../../game/server/hl2rpm_door_checkpoint.h"
#include <assert.h>
#include <vector>

namespace
{
struct Symbols
{
	const char *GetString( unsigned int i ) const
	{
		static const char *table[] = {
			"", "CBaseEntity", "m_iName", "CBasePropDoor", "m_eDoorState",
			"m_bLocked", "CPropDoorRotating", "m_angGoal", "m_angRotationOpenBack"
		};
		return i < sizeof( table ) / sizeof( table[0] ) ? table[i] : "";
	}
};

typedef std::vector<unsigned char> Bytes;

void Add( Bytes &b, const void *data, size_t size )
{
	auto p = static_cast<const unsigned char *>( data );
	b.insert( b.end(), p, p + size );
}

void Pair( Bytes &b, uint32_t a, uint32_t c )
{
	Add( b, &a, 4 );
	Add( b, &c, 4 );
}

Bytes Record( int state, unsigned char locked, bool back )
{
	Bytes b;
	Pair( b, 1, 2 );
	Pair( b, 0, 3 );
	Add( b, "xxx", 3 );
	Pair( b, 2, 9 );
	Add( b, "ls_malin", 9 );
	Pair( b, 3, 2 );
	Pair( b, 5, 1 );
	Add( b, &locked, 1 );
	Pair( b, 4, 4 );
	Add( b, &state, 4 );
	Pair( b, 6, 2 );
	const float goal[3] = { 0, back ? 180.f : -1.f, 0 };
	const float opposite[3] = { 0, 180.f, 0 };
	Pair( b, 7, sizeof( goal ) );
	Add( b, goal, sizeof( goal ) );
	Pair( b, 8, sizeof( opposite ) );
	Add( b, opposite, sizeof( opposite ) );
	return b;
}

bool Read( const Bytes &b, RPMCheckpoint::Door &result )
{
	return RPMCheckpoint::ReadDoor( b.data(), static_cast<uint32_t>( b.size() ), Symbols(), result );
}
}

int main()
{
	RPMCheckpoint::Door d = {};
	for ( int s = 0; s < 5; ++s )
		for ( bool l : { false, true } )
			for ( bool back : { false, true } )
			{
				Bytes b = Record( s, l, back );
				assert( Read( b, d ) );
				assert( !strcmp( d.name, "ls_malin" ) );
				assert( d.state == s && d.locked == ( l != 0 ) && d.backward == back );
				for ( uint32_t n = 0; n < b.size(); ++n )
					assert( !RPMCheckpoint::ReadDoor( b.data(), n, Symbols(), d ) );
			}
	assert( !Read( Record( 0, 3, true ), d ) );
	for ( int offset : { 0, 4, 12, 19, 23, 35, 36, 40 } )
	{
		Bytes b = Record( 2, 0, true );
		memset( b.data() + offset, 0xff, 4 );
		assert( !Read( b, d ) );
	}
	return 0;
}
