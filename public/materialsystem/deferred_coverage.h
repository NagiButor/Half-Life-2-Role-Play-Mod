#pragma once
#include "renderparm.h"

// Queue this with the G-buffer draw. A client ConVar or a global frame
// counter can be a view or a frame ahead of a queued material draw.
// Zero = authored alpha test. Bits 0..4 = phase (1..16),
// bits 5..13 = log2(display/input) in 1/256 mip increments.
enum { INT_RENDERPARM_DEFERRED_COVERAGE = INT_RENDERPARM_HL2RPM_SSR + 1 };
static_assert( int( INT_RENDERPARM_DEFERRED_COVERAGE ) < int( MAX_INT_RENDER_PARMS ), "Deferred coverage parameter outside engine array" );

// Rigid transform from the current world position to the last displayed
// pose. Vector rendering parameters travel with the material queue.
enum {
	VECTOR_RENDERPARM_PREV_X = VECTOR_RENDERPARM_DEFERRED_CAMERA_LIGHT + 1,
	VECTOR_RENDERPARM_PREV_Y,
	VECTOR_RENDERPARM_PREV_Z,
	VECTOR_RENDERPARM_PREV_OFFSET,
	VECTOR_RENDERPARM_OBJECT_MOTION,
	// UV bounds of this view's moving opaque surfaces, used during TAA.
	VECTOR_RENDERPARM_MOTION_MIN,
	VECTOR_RENDERPARM_MOTION_MAX
};
static_assert( int( VECTOR_RENDERPARM_MOTION_MAX ) < int( MAX_VECTOR_RENDER_PARMS ), "Object motion parameters outside engine array" );
