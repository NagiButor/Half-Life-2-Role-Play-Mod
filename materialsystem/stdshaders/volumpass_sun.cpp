//========= HL2RPM ============================================================//
//
// Purpose: VOLUME_SUN - raymarched volumetric sun light shafts (volumpass_sun_ps30).
//
//=============================================================================//

#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "volumpass_sun_ps30.inc"

static ConVar r_weather_sunshafts_distance( "r_weather_sunshafts_distance", "3500", FCVAR_ARCHIVE, "How far the sun shafts are raymarched (units)" );
// HL2RPM: dust in the air under roofs (the rain map knows them): the sun through a window draws a
// visible beam in a dark room; outdoors only the weather's haze
static ConVar r_weather_sunshafts_dust( "r_weather_sunshafts_dust", "0.0015", FCVAR_ARCHIVE,
	"Sun shafts: dust in the air indoors (extinction per unit) - beams through windows", true, 0.0f, true, 0.01f );

static ConVar r_weather_sunshafts_debug( "r_weather_sunshafts_debug", "0", FCVAR_CHEAT,
	"Sun shafts debug: 1 = constant red (the buffer reaches the screen), 2 = indoor dust coverage (green), 3 = lit part of the samples (blue)" );

// the rain occlusion map's depth range (units): its depth bias is 2 texels in depth units
static float GetRainMapDepthRangeSun( const weatherData_t &w )
{
	return ( w.vecRainMapParams.x > 1e-9f ) ? ( 2.0f * w.vecRainMapParams.z / w.vecRainMapParams.x ) : 14000.0f;
}

BEGIN_VS_SHADER( VOLUME_SUN, "" )
	BEGIN_SHADER_PARAMS
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_hl2rpm_depth_mip (Quarter-Res Mip 2!)
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // CSM shadow depth
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER1 );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // weather map
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // rain map depth (indoor dust)
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER3 );
			pShaderShadow->EnableSRGBWrite( false ); // Linear FP16 into _rt_VolumAccum_0

			// adds to whatever point/spot volumetrics are already in the buffer
			EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( volumpass_sun_ps30 );
			SET_STATIC_PIXEL_SHADER( volumpass_sun_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
			ITexture *pRainDepth = GetDeferredExt()->GetTexture_RainMap();
			const bool bRainMap = w.bRainMapValid && pRainDepth != NULL;
			const bool bHasDust = bRainMap && ( r_weather_sunshafts_dust.GetFloat() > 0.0f );

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( volumpass_sun_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_DUST, bHasDust ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( volumpass_sun_ps30 );

			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepthMip = ( pDepthMip && !pDepthMip->IsError() );
			if ( bHaveDepthMip )
				BindTexture( SHADER_SAMPLER0, pDepthMip );
			else
				BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Depth() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_ShadowDepth_Ortho( 0 ) );
			if ( GetDeferredExt()->GetTexture_WeatherMap() )
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_WeatherMap() );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_GREY );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );
			CommitGlobalLightForward( pShaderAPI, 1 );
			CommitShadowProjectionConstants_Ortho_Composite( pShaderAPI, SHADOW_NUM_CASCADES, 2 );

			pShaderAPI->SetPixelShaderConstant( 58, light.diff.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 59, w.vecFogParams.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 60, w.vecCloudParams0.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 61, w.vecCloudParams1.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 62, w.vecWind.Base(), 1, true );

			static const float s_flSteps[4] = { 0.0f, 8.0f, 11.0f, 14.0f };
			static ConVarRef r_weather_sunshafts( "r_weather_sunshafts" );
			const int iQuality = r_weather_sunshafts.IsValid() ? clamp( r_weather_sunshafts.GetInt(), 0, 3 ) : 2;
			float flParams[4] = { s_flSteps[iQuality], clamp( r_weather_sunshafts_distance.GetFloat(), 500.0f, 12000.0f ),
				w.vecScreenParams.w, w.vecMoonDir.w };
			pShaderAPI->SetPixelShaderConstant( 63, flParams, 1, true );
			float flCloudSpace[4] = { w.vecCloudParams3.z, (float)pShaderAPI->CurrentTime(), 0.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 64, flCloudSpace, 1, true );
			if ( bHaveDepthMip )
			{
				pShaderAPI->SetPixelShaderConstant( 69, GetDeferredExt()->GetDepthMipAtlasInfo().Base(), 1, true );
			}
			else
			{
				float flZeroMip[4] = { 0, 0, 0, 0 };
				pShaderAPI->SetPixelShaderConstant( 69, flZeroMip, 1, true );
			}

			// HL2RPM: gentle indoor dust under roofs (rain map depth) — active smoothly even when standing
			// in a doorway or looking into an archway/window from outside, while deeper rooms get a subtle boost.
			if ( bRainMap )
				BindTexture( SHADER_SAMPLER3, pRainDepth );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );
			pShaderAPI->SetPixelShaderConstant( 65, w.matRainMap.Base(), 3, true );
			const float flCameraSky = GetDeferredExt()->GetGIData().vecParams2.x;
			const float flIndoors = clamp( ( 0.65f - flCameraSky ) / 0.55f, 0.0f, 1.0f );
			const float flDustScale = 0.18f + 0.42f * flIndoors;
			// (covered = something more than 24 units above the point, in the map's depth units)
			float flDust[4] = { 24.0f / GetRainMapDepthRangeSun( w ) + w.vecRainMapParams.x, r_weather_sunshafts_dust.GetFloat() * flDustScale,
				bRainMap ? 1.0f : 0.0f, (float)r_weather_sunshafts_debug.GetInt() };
			pShaderAPI->SetPixelShaderConstant( 68, flDust, 1, true );
		}

		Draw();
	}
END_SHADER
