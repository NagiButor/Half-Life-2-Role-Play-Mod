//========= HL2RPM ============================================================//
//
// Purpose: WEATHER_CLOUDRESOLVE - temporal resolve of the screen-space clouds
//          (weather_cloudresolve_ps30).
//
//=============================================================================//

#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "weather_cloudresolve_ps30.inc"

BEGIN_VS_SHADER( WEATHER_CLOUDRESOLVE, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( CHECKER, SHADER_PARAM_TYPE_INTEGER, "0", "1 = 2x2 temporal checkerboard resolve" )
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
		const int iChecker = clamp( params[CHECKER]->GetIntValue(), 0, 2 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( weather_cloudresolve_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( CHECKER, iChecker );
			SET_STATIC_PIXEL_SHADER( weather_cloudresolve_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			ITexture *pRaw = GetDeferredExt()->GetTexture_CloudRaw();
			ITexture *pHistory = GetDeferredExt()->GetTexture_CloudHistory();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( weather_cloudresolve_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( weather_cloudresolve_ps30 );

			if ( pRaw )
				BindTexture( SHADER_SAMPLER0, pRaw );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
			if ( pHistory )
				BindTexture( SHADER_SAMPLER1, pHistory );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );

			const float flTexelX = pRaw ? 1.0f / Max( 1, pRaw->GetActualWidth() ) : 0.0f;
			const float flTexelY = pRaw ? 1.0f / Max( 1, pRaw->GetActualHeight() ) : 0.0f;
			float flResolve[4] = { flTexelX, flTexelY, w.vecScreenParams.z, w.vecCloudParams2.w };
			pShaderAPI->SetPixelShaderConstant( 0, flResolve, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, w.matPrevViewProj.Base(), 4, true );
			pShaderAPI->SetPixelShaderConstant( 5, w.vecCloudUVRect.Base(), 1, true );
			if ( iChecker == 2 )
			{
				pShaderAPI->SetPixelShaderConstant( 6, w.vecCloudCacheA.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 7, w.vecCloudCacheB.Base(), 1, true );
			}
			else if ( iChecker )
			{
				static const float s_flBayerX[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
				static const float s_flBayerY[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
				const int iPhase = ( (int)floorf( w.vecScreenParams.w + 0.5f ) ) & 3;
				const float rawW = pRaw ? (float)Max( 1, pRaw->GetActualWidth() ) : 640.0f;
				const float rawH = pRaw ? (float)Max( 1, pRaw->GetActualHeight() ) : 360.0f;
				const float wC = Max( 2.0f, floorf( rawW * w.vecCloudUVRect.x + 0.5f ) );
				const float hC = Max( 2.0f, floorf( rawH * w.vecCloudUVRect.y + 0.5f ) );
				const float wQ = Max( 1.0f, floorf( wC * 0.5f ) );
				const float hQ = Max( 1.0f, floorf( hC * 0.5f ) );
				const float c6[4] = { s_flBayerX[iPhase], s_flBayerY[iPhase], wC, hC };
				const float c7[4] = { flTexelX, flTexelY, ( wQ - 0.5f ) * flTexelX, ( hQ - 0.5f ) * flTexelY };
				pShaderAPI->SetPixelShaderConstant( 6, c6, 1, true );
				pShaderAPI->SetPixelShaderConstant( 7, c7, 1, true );
			}
		}

		Draw();
	}
END_SHADER
