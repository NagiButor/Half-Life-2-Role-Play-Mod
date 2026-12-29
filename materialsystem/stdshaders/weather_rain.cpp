//========= HL2RPM ============================================================//
//
// Purpose: WEATHER_RAIN - GPU-animated rain streaks (weather_rain_vs30/ps30).
//
//=============================================================================//

#include "deferred_includes.h"

#include "weather_rain_vs30.inc"
#include "weather_rain_ps30.inc"

static ConVar r_weather_rain_box( "r_weather_rain_box", "1100", 0, "Width of the rain volume around the camera (units)" );
static ConVar r_weather_rain_alpha( "r_weather_rain_alpha", "0.40", 0, "Rain streak opacity" );

BEGIN_VS_SHADER( WEATHER_RAIN, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( RESOLVED, SHADER_PARAM_TYPE_INTEGER, "0", "Draw rain onto the resolved view" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
		SET_FLAGS( MATERIAL_VAR_NOFOG );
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
		const bool bResolved = params[RESOLVED]->GetIntValue() != 0;
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( !bResolved );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableCulling( false );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER0 );
			if ( bResolved )
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );

			int nTexCoordDims[2] = { 2, 4 };
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 2, nTexCoordDims, 0 );

			DECLARE_STATIC_VERTEX_SHADER( weather_rain_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( RESOLVED, bResolved );
			SET_STATIC_VERTEX_SHADER( weather_rain_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( weather_rain_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( RESOLVED, bResolved );
			SET_STATIC_PIXEL_SHADER( weather_rain_ps30 );

			pShaderShadow->EnableSRGBWrite( true );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();

			DECLARE_DYNAMIC_VERTEX_SHADER( weather_rain_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( weather_rain_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( weather_rain_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( weather_rain_ps30 );

			if ( GetDeferredExt()->GetTexture_RainMap() )
				BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_RainMap() );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			// vertex constants
			const float flBox = clamp( r_weather_rain_box.GetFloat(), 400.0f, 4000.0f );
			const float flFallSpeed = 360.0f;
			// Integrate wind+fall displacement incrementally so gusting wind never causes vel * curtime whipping/teleporting!
			// Match the wrapping period to the volume and the discrete per-drop
			// speeds. A fixed 16384-unit reset teleported the whole shower.
			const float period = 32.0f * flBox;
			static float s_flLastRainTime = -1.0f;
			static float s_flRainDispX = 0.0f;
			static float s_flRainDispY = 0.0f;
			static float s_flRainDispZ = 0.0f;
			const float flNow = w.vecRainParams.w;
			if ( s_flLastRainTime < 0.0f || flNow < s_flLastRainTime || ( flNow - s_flLastRainTime ) > 1.0f )
			{
				s_flLastRainTime = flNow;
			}
			else
			{
				const float dt = flNow - s_flLastRainTime;
				s_flLastRainTime = flNow;
				s_flRainDispX = fmodf( s_flRainDispX + w.vecWind.z * flFallSpeed * dt, period );
				s_flRainDispY = fmodf( s_flRainDispY + w.vecWind.w * flFallSpeed * dt, period );
				s_flRainDispZ = fmodf( s_flRainDispZ - flFallSpeed * dt, 0.75f * period );
			}

			float vCamera[4] = { w.vecCameraParams.x, w.vecCameraParams.y, w.vecCameraParams.z, flNow };
			// vecRainMapParams.w = fraction of the drops to draw (rain intensity x density setting)
			float vRain[4] = { clamp( w.vecRainMapParams.w, 0.0f, 1.0f ), flBox, flBox * 0.75f, flFallSpeed };
			float vWind[4] = { w.vecWind.z, w.vecWind.w, 0.016f, 0.46f };
			float vDisp[4] = { s_flRainDispX, s_flRainDispY, s_flRainDispZ, 0.0f };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vCamera, 1, true );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, vRain, 1, true );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, vWind, 1, true );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, vDisp, 1, true );

			if ( bResolved )
			{
				const taaData_t &taa = GetDeferredExt()->GetTAAData();
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_4, taa.matCurW2S.Base(), 4, true );
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_8, taa.vecParams1.Base(), 1, true );
				BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );
			}

			// pixel constants
			pShaderAPI->SetPixelShaderConstant( 0, w.matRainMap.Base(), 3, true );
			float flRainMap[4] = { w.vecRainMapParams.x, w.vecRainMapParams.y, w.vecRainMapParams.z, w.bRainMapValid ? 1.0f : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 3, flRainMap, 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, w.vecSkyHorizon.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 5, w.vecSkyZenith.Base(), 1, true );
			float flLight[4] = { light.diff.x, light.diff.y, light.diff.z, w.vecLightning.w };
			pShaderAPI->SetPixelShaderConstant( 6, flLight, 1, true );
			float flAlpha[4] = { clamp( r_weather_rain_alpha.GetFloat(), 0.0f, 1.0f ), 0, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 7, flAlpha, 1, true );
		}

		Draw();
	}
END_SHADER
