//========= HL2RPM ============================================================//
//
// Purpose: WEATHER_CLOUDS - screen-space volumetric clouds (weather_clouds_ps30).
//
//=============================================================================//

#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "weather_clouds_ps30.inc"

BEGIN_VS_SHADER( WEATHER_CLOUDS, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( CHECKER, SHADER_PARAM_TYPE_INTEGER, "0", "1 = 2x2 temporal checkerboard quarter-area sub-viewport march" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[CHECKER]->IsDefined() )
			params[CHECKER]->SetIntValue( 0 );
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
		const int iChecker = ( params[CHECKER]->GetIntValue() != 0 ) ? 1 : 0;

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( weather_clouds_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( CHECKER, iChecker );
			SET_STATIC_PIXEL_SHADER( weather_clouds_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( weather_clouds_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( weather_clouds_ps30 );

			ITexture *pDepth = GetDeferredExt()->GetTexture_Depth();
			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepthMip = ( pDepthMip && !pDepthMip->IsError() );
			BindTexture( SHADER_SAMPLER0, pDepth );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_CloudNoise() );
			BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_WeatherMap() );
			BindTexture( SHADER_SAMPLER3, bHaveDepthMip ? pDepthMip : pDepth );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );

			pShaderAPI->SetPixelShaderConstant( 0, w.vecCameraParams.Base(), 1, true );
			// the sun / moon, not a lightning flash that took over the global light
			pShaderAPI->SetPixelShaderConstant( 1, w.bEnabled ? w.vecSkyLightDir.Base() : light.vecLight.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, w.vecSunColor.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, w.vecSkyZenith.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, w.vecSkyHorizon.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 5, w.vecCloudParams0.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 6, w.vecCloudParams1.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 7, w.vecCloudParams2.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 8, w.vecWind.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 9, w.vecScreenParams.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 10, w.vecCloudParams3.Base(), 1, true );
			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
			if ( bHaveDepthMip && atlasInfo.z > 4.0f && atlasInfo.w > 4.0f )
			{
				const float wH = atlasInfo.x;
				const float hH = atlasInfo.y;
				const float invAW = 1.0f / Max( atlasInfo.z, 1.0f );
				const float invAH = 1.0f / Max( atlasInfo.w, 1.0f );
				const float wQ = Max( 1.0f, floorf( wH * 0.5f ) );
				const float hQ = Max( 1.0f, floorf( hH * 0.5f ) );
				const float mip2SB[4]  = { wQ * invAW, hQ * invAH, wH * invAW, 0.0f };
				const float mip2Lim[4] = { ( wH + 0.5f ) * invAW, 0.5f * invAH, ( wH + wQ - 0.5f ) * invAW, ( hQ - 0.5f ) * invAH };
				pShaderAPI->SetPixelShaderConstant( 11, mip2SB, 1, true );
				pShaderAPI->SetPixelShaderConstant( 12, mip2Lim, 1, true );
			}
			else
			{
				const float idSB[4]  = { 1.0f, 1.0f, 0.0f, 0.0f };
				const float idLim[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
				pShaderAPI->SetPixelShaderConstant( 11, idSB, 1, true );
				pShaderAPI->SetPixelShaderConstant( 12, idLim, 1, true );
			}
			const float flThickH = Max( w.vecCloudParams1.y, 100.0f );
			const float flZSpan = clamp( flThickH * ( 1.0f / 2400.0f ), 0.45f, 0.90f );
			const float flDeck = clamp( ( w.vecCloudParams0.x - 0.88f ) * 8.3333f, 0.0f, 1.0f );
			const float flLightZ = Max( ( w.bEnabled ? w.vecSkyLightDir.z : light.vecLight.z ), 0.03f );
			const float c13[4] = { flZSpan, flDeck, flLightZ, 1.0f / flThickH };
			pShaderAPI->SetPixelShaderConstant( 13, c13, 1, true );
			pShaderAPI->SetPixelShaderConstant( 14, w.vecLightning.Base(), 1, true );
			if ( iChecker )
			{
				static const float s_flBayerX[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
				static const float s_flBayerY[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
				const int iPhase = ( (int)floorf( w.vecScreenParams.w + 0.5f ) ) & 3;
				const float px = s_flBayerX[iPhase];
				const float py = s_flBayerY[iPhase];
				ITexture *pRaw = GetDeferredExt()->GetTexture_CloudRaw();
				const float rawW = ( pRaw && pRaw->GetActualWidth() > 0 ) ? (float)pRaw->GetActualWidth() : 640.0f;
				const float rawH = ( pRaw && pRaw->GetActualHeight() > 0 ) ? (float)pRaw->GetActualHeight() : 360.0f;
				const float wC = Max( 2.0f, floorf( rawW * w.vecCloudUVRect.x + 0.5f ) );
				const float hC = Max( 2.0f, floorf( rawH * w.vecCloudUVRect.y + 0.5f ) );
				const float c15[4] = {
					( px - 0.5f ) / wC,
					( py - 0.5f ) / hC,
					( px - 0.5f ) * 0.5f,
					( py - 0.5f ) * 0.5f
				};
				pShaderAPI->SetPixelShaderConstant( 15, c15, 1, true );
			}
		}

		Draw();
	}
END_SHADER
