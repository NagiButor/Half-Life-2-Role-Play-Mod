#ifndef HL2RPM_DEFERRED_RENDER_STAGE_H
#define HL2RPM_DEFERRED_RENDER_STAGE_H
#pragma once

#include "materialsystem/imaterialsystem.h"
#include "renderparm.h"

// The shader selects a pass when the dynamic mesh is submitted. Setting
// a rendering parameter does not submit buffered primitives. In particular
// the last overlay batch can reach Draw(false) if we leave the decal stage
// first. End the batch under its original state, without waiting on the GPU.
inline void DeferredSetRenderStage( IMatRenderContext *context, int stage )
{
	context->Flush( false );
	context->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE, stage );
}

inline void DeferredSetLocalBody( IMatRenderContext *context, int body )
{
	context->Flush( false );
	context->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_LOCAL_BODY, body );
}

#endif
