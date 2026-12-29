#pragma once
#include "renderparm.h"

// Only the main view, between copying the fogged scene and drawing the last
// translucent, has valid HDR refraction. Carry the range with the draw queue.
enum { FLOAT_RENDERPARM_DEFERRED_FIELD_RANGE = FLOAT_RENDERPARM_DEFERRED_SKY_SCALE + 1 };
static_assert( FLOAT_RENDERPARM_DEFERRED_FIELD_RANGE < MAX_FLOAT_RENDER_PARMS, "Field parameter outside engine array" );
