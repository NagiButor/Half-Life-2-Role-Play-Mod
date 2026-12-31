#ifndef MERIDIAN_PARTICLE_HISTORY_H
#define MERIDIAN_PARTICLE_HISTORY_H

// In the main HDR view the engine has already copied the depth alpha
// needed by soft particles to _rt_FullFrameDepth. Preserve RGB blending.
// Subtract opacity for animated sheets and lit plumes. An emitter
// can build an opaque plume with individual sprites at 10 / 255.
// For diffuse puffs subtract opacity squared. A volume of faint level
// mist must not cost the entire background its subpixel history.
// The G-buffer and the independent depth snapshot are untouched.
static inline void MarkParticleHistory( IShaderShadow *shadow, bool diffuse )
{
	shadow->EnableAlphaWrites( true );
	shadow->EnableBlendingSeparateAlpha( true );
	shadow->BlendFuncSeparateAlpha( diffuse ? SHADER_BLEND_SRC_ALPHA : SHADER_BLEND_ONE, SHADER_BLEND_ONE );
	shadow->BlendOpSeparateAlpha( SHADER_BLEND_OP_REVSUBTRACT );
}

#endif
