// Move a flake or a drop through the BSP's lamp field. The sky lighting,
// fog and material tint are handled separately by the particle shaders.
#pragma once

static inline void EnableMeridianPrecipLight( IShaderShadow *shadow )
{
	shadow->EnableTexture( SHADER_SAMPLER4, true );
	shadow->EnableSRGBRead( SHADER_SAMPLER4, false );
}

static inline void BindMeridianPrecipLight( CBaseVSShader *shader, IShaderDynamicAPI *api, bool active )
{
	static ConVarRef lamps( "r_weather_precip_lamps", true );
	if ( active && GetDeferredExt() && lamps.IsValid() && lamps.GetBool() &&
		api->GetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SKY_SCALE ) <= 0.0f &&
		api->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE ) == DEFERRED_RENDER_STAGE_FORWARD_ONLY &&
		!GetDeferredExt()->IsReflectionView() )
	{
		const deferredBakeField_t &field = GetDeferredExt()->GetBakeField();
		if ( field.texture && !field.texture->IsError() && field.scale.w >= 0.0f )
		{
			shader->BindTexture( SHADER_SAMPLER4, field.texture );
			const float grid[] = { field.origin.x, field.origin.y, field.origin.z, 1.0f,
				field.scale.x, field.scale.y, field.scale.z, field.daylight ? 1.0f : 0.0f };
			api->SetPixelShaderConstant( 8, grid, 2, false );
			// Needed even in dry atmospheric conditions with range fog disabled.
			api->SetPixelShaderConstant( 166, GetDeferredExt()->GetOriginBase(), 1, false );
			api->SetPixelShaderConstant( 167, GetDeferredExt()->GetFrustumDeltaBase(), 3, false );
			return;
		}
	}
	const float noLight[4] = {};
	api->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_BLACK );
	api->SetPixelShaderConstant( 8, noLight, 1, false );
}
