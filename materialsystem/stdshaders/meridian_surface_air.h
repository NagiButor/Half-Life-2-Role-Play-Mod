#ifndef MERIDIAN_SURFACE_AIR_H
#define MERIDIAN_SURFACE_AIR_H
#include "lighting_helper.h"
#include "meridian_atmosphere.h"
#include "materialsystem/meridian_particle_grid.h"

static inline void SetMeridianParticleDimensions( IShaderDynamicAPI *api, bool valid )
{
	const float grid[4] = { valid ? (float)MERIDIAN_AIR_COLUMNS : 0.0f, (float)MERIDIAN_AIR_ROWS,
		1.0f / MERIDIAN_AIR_WIDTH, 1.0f / MERIDIAN_AIR_HEIGHT };
	api->SetPixelShaderConstant( 170, grid, 1, false );
}

static inline void BindMeridianParticleGrid( CBaseVSShader *shader, IShaderDynamicAPI *api, ITexture *grid )
{
	const bool active = grid && !grid->IsError()
		&& api->GetFloatRenderingParameter( FLOAT_RENDERPARM_MERIDIAN_PARTICLE_AIR ) > 0.5f;
	if ( active )
		shader->BindTexture( SHADER_SAMPLER13, grid );
	else
		api->BindStandardTexture( SHADER_SAMPLER13, TEXTURE_BLACK );
	SetMeridianParticleDimensions( api, active );
}

static inline void EnableMeridianSurfaceAir( IShaderShadow *shadow )
{
	shadow->EnableTexture( SHADER_SAMPLER11, true );
	shadow->EnableSRGBRead( SHADER_SAMPLER11, false );
	shadow->EnableTexture( SHADER_SAMPLER12, true );
	shadow->EnableSRGBRead( SHADER_SAMPLER12, false );
}

// Matches WEATHER_POST. Keep the active camera and scale explicit. In a
// mirror or submerged view Source still owns the range/height fog.
static void BindMeridianSurfaceAir( CBaseVSShader *shader, IShaderDynamicAPI *api,
	bool eligible, bool noRangeFog, ITexture *skyView, ITexture *roofMap, Sampler_t skySlot = SHADER_SAMPLER3,
	bool additive = false, bool effect = false )
{
	if ( !eligible || !GetDeferredExt() || !GetDeferredExt()->IsDeferredLightingEnabled()
		|| api->GetPixelFogCombo() != 0 || GetDeferredExt()->IsReflectionView()
		|| api->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE ) != DEFERRED_RENDER_STAGE_FORWARD_ONLY
		|| api->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_LOCAL_BODY ) == 2 )
	{
		const float off[4] = {};
		api->SetPixelShaderConstant( 128, off, 1, false );
		api->BindStandardTexture( skySlot, TEXTURE_BLACK );
		api->BindStandardTexture( SHADER_SAMPLER11, TEXTURE_BLACK );
		return;
	}
	const float scale = api->GetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SKY_SCALE );
	const weatherData_t &w = GetDeferredExt()->GetWeatherData();
	static ConVarRef useWeather( "r_deferred_translucent_weather_fog" );
	static ConVarRef mapFog( "r_deferred_map_fog" );
	const bool active = w.bEnabled && w.vecDebug.x < 0.5f
		&& ( w.vecFogParams.x > 0.0f || w.vecSkyHorizon.w > 0.0f )
		&& w.vecMapFog[3].z < 0.5f && ( !mapFog.IsValid() || mapFog.GetInt() != 2 )
		&& ( !useWeather.IsValid() || useWeather.GetBool() );
	const bool sky = scale > 0.0f;
	const float mode[4] = { active ? ( sky ? scale : -1.0f ) : 0.0f, noRangeFog ? 1.0f : 0.0f,
		additive ? 1.0f : 0.0f, 0 };
	api->SetPixelShaderConstant( 128, mode, 1, false );

	const bool lut = active && GetDeferredExt()->GetLightData_Global().bEnabled && skyView && !skyView->IsError();
	if ( lut )
		shader->BindTexture( skySlot, skyView );
	else
		api->BindStandardTexture( skySlot, TEXTURE_BLACK );

	const ssaoData_t &ao = GetDeferredExt()->GetSSAOData();
	const bool local = active && !sky && GetDeferredExt()->GetGIData().vecParams2.x < 0.565f;
	const bool roofs = local && ao.bEnabled && ao.vecApply.w > 0.0f && ao.vecApply.x > 0.5f
		&& GetDeferredExt()->GetTexture_SSAO() && w.bRainMapValid && roofMap && !roofMap->IsError();
	if ( roofs )
	{
		shader->BindTexture( SHADER_SAMPLER11, roofMap );
		api->SetPixelShaderConstant( 136, w.matRainMap.Base(), 3, false );
	}
	else
		api->BindStandardTexture( SHADER_SAMPLER11, TEXTURE_BLACK );

	if ( local )
	{
		const float range = w.vecRainMapParams.x > 1e-9f ?
			2.0f * w.vecRainMapParams.z / w.vecRainMapParams.x : 14000.0f;
		const float roof[4] = { ao.vecSkyOffset.x, ao.vecSkyOffset.y, ao.vecSkyOffset.z, roofs ? range : 0.0f };
		api->SetPixelShaderConstant( 142, roof, 1, false );
	}
	if ( active )
	{
		SetMeridianAtmosphere( api, 128, lut, false );
		// Legacy particle batches can already be in eye space, and some
		// beam batches are world-space. VPOS and clip W work in both.
		if ( effect )
		{
			api->SetPixelShaderConstant( 166, GetDeferredExt()->GetOriginBase(), 1, false );
			api->SetPixelShaderConstant( 167, GetDeferredExt()->GetFrustumDeltaBase(), 3, false );
		}
	}
}
#endif
