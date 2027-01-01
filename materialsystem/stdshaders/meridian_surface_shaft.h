#pragma once
#include "materialsystem/meridian_particle_grid.h"

// Opaque resolve and the transparent front segment use the same radiance
// and the same world-space integration limit. The engine restores global
// light after the opaque resolve, so the front segment reapplies the fade.
void MeridianShaftRadiance( float *colour, float fade );

static inline void EnableMeridianFrontShaft( IShaderShadow *shadow )
{
	shadow->EnableTexture( SHADER_SAMPLER13, true );
	shadow->EnableSRGBRead( SHADER_SAMPLER13, false );
	shadow->EnableTexture( SHADER_SAMPLER14, true );
	shadow->EnableSRGBRead( SHADER_SAMPLER14, false );
}

static inline void BindMeridianFrontShaft( CBaseVSShader *shader, IShaderDynamicAPI *api,
	Sampler_t nearSlot = SHADER_SAMPLER13, Sampler_t farSlot = SHADER_SAMPLER14 )
{
	const float fade = api->GetFloatRenderingParameter( FLOAT_RENDERPARM_MERIDIAN_SHAFT_FADE );
	float colour[4] = {};
	if ( fade > 0.0f && !api->GetPixelFogCombo() && !GetDeferredExt()->IsReflectionView()
		&& api->GetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SKY_SCALE ) <= 0.0f )
	{
		const int slot = GetDeferredExt()->GetShaftFrame().x > 1.0f ? 4 : 0;
		ITexture *a = GetDeferredExt()->GetTexture_ShaftLayer( slot );
		ITexture *b = GetDeferredExt()->GetTexture_ShaftLayer( slot + 1 );
		if ( a && b && !a->IsError() && !b->IsError() )
		{
			shader->BindTexture( nearSlot, a );
			shader->BindTexture( farSlot, b );
			ShaderViewport_t vp;
			api->GetViewports( &vp, 1 );
			const float viewport[4] = { 1.0f / Max( vp.m_nWidth, 1 ), 1.0f / Max( vp.m_nHeight, 1 ),
				0.5f - vp.m_nTopLeftX, 0.5f - vp.m_nTopLeftY };
			api->SetPixelShaderConstant( 171, viewport, 1 );
			MeridianShaftRadiance( colour, fade );
		}
	}
	if ( colour[3] <= 0.0f )
	{
		api->BindStandardTexture( nearSlot, TEXTURE_BLACK );
		api->BindStandardTexture( farSlot, TEXTURE_BLACK );
	}
	api->SetPixelShaderConstant( 172, colour, 1 );
}
