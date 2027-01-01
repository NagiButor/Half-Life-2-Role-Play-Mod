//========= HL2RPM ============================================================//
//
// A compiler run mounts the installed game for shared art, but can build a
// different revision of a map with the same name. Only the run directory owns
// that map's generated data and any explicitly staged new game script.
//
//=============================================================================//
#ifndef HL2RPM_MAP_INPUTS_H
#define HL2RPM_MAP_INPUTS_H
#pragma once

#include "tier0/icommandline.h"

inline const char *RPMMapInputPathID()
{
	return CommandLine() && CommandLine()->FindParm( "-meridianlocalmap" ) ? "MOD" : "GAME";
}

#endif // HL2RPM_MAP_INPUTS_H
