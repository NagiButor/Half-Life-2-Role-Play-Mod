#ifndef SOUNDSCAPE_MAP_FILE_H
#define SOUNDSCAPE_MAP_FILE_H
#ifdef _WIN32
#pragma once
#endif

#include "filesystem.h"
#include "tier1/strtools.h"

// Both registries must append the same map script at the same index. Keep
// the chosen path alive through manifest parsing. VarArgs/UTIL_VarArgs
// reuse a single buffer, even for the probe of the optional Mapbase path.
inline const char *SoundscapeMapFile( IFileSystem *fs, const char *map, char (&path)[MAX_PATH] )
{
	if ( !map || !*map || V_strlen( map ) + sizeof( "scripts/soundscapes_.txt" ) > sizeof( path ) )
		return NULL;

#ifdef MAPBASE
	V_snprintf( path, sizeof( path ), "maps/%s_soundscapes.txt", map );
	if ( fs->FileExists( path ) )
		return path;
#endif

	V_snprintf( path, sizeof( path ), "scripts/soundscapes_%s.txt", map );
	return path;
}

#endif // SOUNDSCAPE_MAP_FILE_H
