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
		SHADER_PARAM( CHECKER, SHADER_PARAM_TYPE_INTEGER, "0", "0 screen, 1 checkerboard, 2 angular atlas, 3 angular volume" )
		SHADER_PARAM( VOLUMENOISE, SHADER_PARAM_TYPE_TEXTURE, "", "Optional filtered 3D shape field" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[CHECKER]->IsDefined() )
			params[CHECKER]->SetIntValue( 0 );
	}

	SHADER_INIT
	{
		if ( params[CHECKER]->GetIntValue() == 3 && params[VOLUMENOISE]->IsDefined() )
			LoadTexture( VOLUMENOISE );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		int iChecker = clamp( params[CHECKER]->GetIntValue(), 0, 3 );
		if ( iChecker == 3 )
		{
			ITexture *vol = params[VOLUMENOISE]->IsTexture() ? params[VOLUMENOISE]->GetTextureValue() : NULL;
			if ( !vol || vol->IsError() || !vol->IsVolumeTexture() || vol->GetActualDepth() < 32 )
				iChecker = 2;
		}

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
			if ( iChecker == 3 )
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );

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
			if ( iChecker == 3 )
				BindTexture( SHADER_SAMPLER4, VOLUMENOISE );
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
			if ( iChecker == 1 )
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
			const float flPresetW = w.bEnabled ? clamp( w.vecCloudDarkTint.w, 0.0f, 1.0f ) : 0.0f;
			const float flSculpt = w.bEnabled ? clamp( w.vecCloudLitTint.w, 0.0f, 1.0f ) : 0.0f;
			const float flSigma = 0.025f * w.vecCloudParams0.y;
			const float litR = 1.0f + flPresetW * ( w.vecCloudLitTint.x - 1.0f );
			const float litG = 1.0f + flPresetW * ( w.vecCloudLitTint.y - 1.0f );
			const float litB = 1.0f + flPresetW * ( w.vecCloudLitTint.z - 1.0f );
			const float darkR = 1.0f + flPresetW * ( w.vecCloudDarkTint.x - 1.0f );
			const float darkG = 1.0f + flPresetW * ( w.vecCloudDarkTint.y - 1.0f );
			const float darkB = 1.0f + flPresetW * ( w.vecCloudDarkTint.z - 1.0f );
			const float c16[4] = {
				w.vecSkyHorizon.x * 0.48f * darkR,
				w.vecSkyHorizon.y * 0.60f * darkG,
				w.vecSkyHorizon.z * 0.86f * darkB,
				flSigma * ( 3.05f + 0.75f * flSculpt ) * 1.44269504f
			};
			const float c17[4] = {
				w.vecSkyZenith.x * darkR,
				w.vecSkyZenith.y * darkG,
				w.vecSkyZenith.z * darkB,
				0.04f * ( 1.0f - clamp( w.vecSunColor.w, 0.0f, 1.0f ) )
			};
			const float flSunMask = ( w.vecCloudParams3.w > 1.5f && w.vecCloudParams3.w < 2.5f ) ? 0.0f : 1.0f;
			const float flSunScale = w.vecCloudParams2.x * 0.90f * ( 1.0f - 0.62f * w.vecCloudParams0.w ) * flSunMask;
			const float c18[4] = {
				w.vecSunColor.x * litR * flSunScale,
				w.vecSunColor.y * litG * flSunScale,
				w.vecSunColor.z * litB * flSunScale,
				flSigma
			};
			pShaderAPI->SetPixelShaderConstant( 16, c16, 1, true );
			pShaderAPI->SetPixelShaderConstant( 17, c17, 1, true );
			pShaderAPI->SetPixelShaderConstant( 18, c18, 1, true );
			// Pre-blend coverage-dependent sculpting scalars on CPU (0 hoisted GPRs in the 144-step march loop):
			// keeps crisp sculpted cumulus for coverage <= 0.50 while smoothly eliminating dark Worley pits on overcast decks >= 0.80.
			const float flOvRaw = clamp( ( w.vecCloudParams0.x - 0.50f ) * ( 1.0f / 0.30f ), 0.0f, 1.0f );
			const float flOvT = flOvRaw * flOvRaw * ( 3.0f - 2.0f * flOvRaw );
			const float c19[4] = {
				1.52f + flOvT * ( 1.14f - 1.52f ),
				1.46f + flOvT * ( 1.14f - 1.46f ),
				1.00f + flOvT * ( 0.44f - 1.00f ),
				0.42f + flOvT * ( 0.20f - 0.42f )
			};
			const float c20[4] = {
				0.68f + flOvT * ( 0.30f - 0.68f ),
				1.32f + flOvT * ( 1.10f - 1.32f ),
				0.18f + flOvT * ( 0.36f - 0.18f ),
				( 1.50f + flOvT * ( 1.12f - 1.50f ) ) * 1.44269504f
			};
			const float flAoLo = 0.56f + flOvT * ( 0.86f - 0.56f );
			const float flAoHi = 1.20f + flOvT * ( 1.06f - 1.20f );
			const float flBaseLo = 0.62f + flOvT * ( 0.86f - 0.62f );
			const float flBaseHi = 1.22f + flOvT * ( 1.10f - 1.22f );
			const float c21[4] = { flAoLo, flAoHi - flAoLo, flBaseLo, flBaseHi - flBaseLo };
			const float c22[4] = {
				0.72f + flOvT * ( 1.12f - 0.72f ),
				0.48f + flOvT * ( -0.12f - 0.48f ),
				1.0f - flOvT,
				0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 19, c19, 1, true );
			pShaderAPI->SetPixelShaderConstant( 20, c20, 1, true );
			pShaderAPI->SetPixelShaderConstant( 21, c21, 1, true );
			pShaderAPI->SetPixelShaderConstant( 22, c22, 1, true );
			if ( iChecker >= 2 )
			{
				// Constants for the full hemisphere remain fixed during
				// the sweep. Keep them out of the SM3 loop's live registers.
				const float cover = w.vecCloudParams0.x;
				const float f = clamp( ( cover - 0.69f ) / 0.27f, 0.0f, 1.0f );
				const float deck = f * f * ( 3.0f - 2.0f * f );
				const float loft = ( 1.0f - deck ) * w.vecCloudParams0.z;
				const float zSpan = 0.16f + 0.13f * w.vecCloudParams0.z;
				const float step = Min( Max( 43.0f, flThickH * 0.033f ),
					Max( 50.0f, Min( flThickH, 2300.0f ) / 36.0f ) * ( 32.0f / Max( 1.0f, w.vecCloudParams2.z ) ) );
				const float shape[] = { deck, loft, zSpan, 0.868f - 0.69f * cover + deck * 0.040f };
				const float grid[] = { step, 1.0f / step, clamp( 1.26f - 0.008f * step, 0.0f, 1.0f ), w.vecCloudParams1.w * 0.00018f };
				const float shearX = 0.18f * loft * flThickH;
				const float shearY = 0.105f * loft * flThickH;
				const float hz = Max( w.vecSkyLightDir.z, 0.0f ) / flThickH;
				const float x = w.vecSkyLightDir.x + shearX * hz;
				const float y = w.vecSkyLightDir.y + shearY * hz;
				const float local[] = { shearX, shearY, 0.0068f * w.vecCloudParams0.y, 4.12f + 3.63f * loft };
				const float lightStep[] = { ( 0.8f*x - 0.6f*y ) / 8000.0f, ( 0.6f*x + 0.8f*y ) / 8000.0f, hz * zSpan, hz };
				pShaderAPI->SetPixelShaderConstant( 23, shape, 1, true );
				pShaderAPI->SetPixelShaderConstant( 24, grid, 1, true );
				pShaderAPI->SetPixelShaderConstant( 25, local, 1, true );
				pShaderAPI->SetPixelShaderConstant( 26, lightStep, 1, true );
			}
		}

		Draw();
	}
END_SHADER
