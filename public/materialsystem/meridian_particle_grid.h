#pragma once
#include "materialsystem/deferred_field.h"

// Current main view only, bracketed with the queued translucent draws.
// The 8 x 4 layout is shared with meridian_particle_air_fxc.h.
enum
{
	FLOAT_RENDERPARM_MERIDIAN_PARTICLE_AIR = FLOAT_RENDERPARM_DEFERRED_FIELD_RANGE + 1,
	FLOAT_RENDERPARM_MERIDIAN_SHAFT_FADE = FLOAT_RENDERPARM_MERIDIAN_PARTICLE_AIR + 1,
	MERIDIAN_AIR_COLUMNS = 40,
	MERIDIAN_AIR_ROWS = 24,
	MERIDIAN_AIR_WIDTH = 8 * MERIDIAN_AIR_COLUMNS,
	MERIDIAN_AIR_HEIGHT = 4 * MERIDIAN_AIR_ROWS
};
static_assert( FLOAT_RENDERPARM_MERIDIAN_SHAFT_FADE < MAX_FLOAT_RENDER_PARMS, "Translucent atmosphere outside engine array" );
#define MERIDIAN_AIR_TEXTURE "_rt_meridian_particle_air"
