#ifndef DEFERRED_MAP_MODE_H
#define DEFERRED_MAP_MODE_H

#include "mapentities_shared.h"

// The decision must agree on both sides. Only worldspawn can opt into
// supplementary deferred fixtures on a map with conventional baked lamps.
// Existing manually lit maps continue to own the whole lighting setup.
inline bool DeferredMapOwnsLocalLighting( const char *entities )
{
	if ( !entities || ( !V_stristr( entities, "\"light_deferred\"" ) &&
		!V_stristr( entities, "\"light_deferred_spot\"" ) ) )
		return false;

	char key[MAPKEY_MAXLENGTH];
	const char *world = MapEntity_ParseToken( entities, key );
	if ( world && !Q_strcmp( key, "{" ) &&
		 MapEntity_ExtractValue( world, "classname", key ) && !Q_stricmp( key, "worldspawn" ) &&
		 MapEntity_ExtractValue( world, "_meridian_hybrid", key ) && !Q_strcmp( key, "1" ) )
		return false;
	return true;
}

#endif
