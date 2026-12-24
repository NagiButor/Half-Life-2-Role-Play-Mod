//========= HL2RPM ============================================================//
//
// Purpose: FPLUS_VOLUMETRICS - Dedicated Forward+ Quarter-Res Volumetric Shader
//          Zero interference with Deferred volumetrics! Uses _rt_FPlusSceneDepth
//          (eyeZ/4000, 0=sky), _rt_FPlusDepthQuarter, _rt_FPlusCSMAtlas,
//          _rt_FPlusLampAtlas, _rt_FPlusRainMap, and forwardPlusData_t / Lights.
//
//   $mode 0 = Quarter-Res Sun/Moon Volumetric Shafts (additive Linear FP16)
//   $mode 1 = Quarter-Res Dynamic Point/Spot Lights (1-pass additive Linear FP16)
//   $mode 2 = Full-Res 4-Tap Depth-Aware Bilateral Upsample + Additive Blend
//   $mode 3 = 2x2 Min-Non-Sky Depth Downsample (Full -> Half -> Quarter)
//   $mode 4 = 7-Tap Separable Depth-Aware Bilateral Blur (Quarter-Res H/V)
//
//=============================================================================//

#include "deferred_includes.h"

#include "screenspace_vs30.inc"
#include "fplus_sky_vs30.inc"
#include "fplus_volumetrics_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( FPLUS_VOLUMETRICS, "HL2RPM Forward+ Quarter-Res Sun & Dynamic Light Volumetrics" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( MODE, SHADER_PARAM_TYPE_INTEGER, "0", "0=Sun, 1=DynLights, 2=BilateralUpsample, 3=DepthDownsample, 4=BilateralBlur" )
		SHADER_PARAM( BLUR_DIR, SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "xy = blur direction for MODE 4 ([1 0] H or [0 1] V)" )
		SHADER_PARAM( ADDITIVE, SHADER_PARAM_TYPE_BOOL, "1", "Additive blend for MODE 0/1 (default 1)" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[ MODE ]->IsDefined() )
			params[ MODE ]->SetIntValue( 0 );
		if ( !params[ BLUR_DIR ]->IsDefined() )
			params[ BLUR_DIR ]->SetVecValue( 1.0f, 0.0f, 0.0f, 0.0f );
		if ( !params[ ADDITIVE ]->IsDefined() )
			params[ ADDITIVE ]->SetIntValue( 1 );
	}

	SHADER_INIT
	{
		if ( params[ BASETEXTURE ]->IsDefined() )
			LoadTexture( BASETEXTURE );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		const int iMode = clamp( params[ MODE ]->GetIntValue(), 0, 4 );
		const bool bRayVS = ( iMode == 0 || iMode == 1 );
		const bool bAdditive = ( iMode == 2 ) || ( bRayVS && params[ ADDITIVE ]->GetIntValue() != 0 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( iMode == 3 );
			pShaderShadow->EnableCulling( false );
			pShaderShadow->EnableSRGBWrite( iMode == 2 ); // Only MODE 2 composites onto sRGB/HDR main framebuffer!
			pShaderShadow->FogMode( SHADER_FOGMODE_DISABLED );

			if ( bAdditive )
				EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );

			if ( iMode == 0 )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER1 );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
				pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER2 );
			}
			else if ( iMode == 1 )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER1 );
			}
			else if ( iMode == 2 )
			{
				for ( int s = 0; s < 3; ++s )
				{
					pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + s ), true );
					pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + s ), false );
				}
			}
			else if ( iMode == 3 )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			}
			else
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			if ( bRayVS )
			{
				DECLARE_STATIC_VERTEX_SHADER( fplus_sky_vs30 );
				SET_STATIC_VERTEX_SHADER( fplus_sky_vs30 );
			}
			else
			{
				DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
				SET_STATIC_VERTEX_SHADER( screenspace_vs30 );
			}

			DECLARE_STATIC_PIXEL_SHADER( fplus_volumetrics_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( MODE, iMode );
			SET_STATIC_PIXEL_SHADER( fplus_volumetrics_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			if ( bRayVS )
			{
				DECLARE_DYNAMIC_VERTEX_SHADER( fplus_sky_vs30 );
				SET_DYNAMIC_VERTEX_SHADER( fplus_sky_vs30 );
			}
			else
			{
				DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
				SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			}

			DECLARE_DYNAMIC_PIXEL_SHADER( fplus_volumetrics_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( fplus_volumetrics_ps30 );

			CDeferredExtension *pExt = GetDeferredExt();
			const forwardPlusData_t &fp = pExt->GetForwardPlusData();
			const float flDepthScale = ( fp.vecCamForward.w > 1.0f ) ? fp.vecCamForward.w : 4000.0f;

			if ( bRayVS )
			{
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, fp.vecCamForward.Base(), 1 );
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, fp.vecCamRightTan.Base(), 1 );
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, fp.vecCamUpTan.Base(), 1 );
			}

			ITexture *pSceneDepth = pExt->GetTexture_FPlusSceneDepth();
			ITexture *pDepthQ = pExt->GetTexture_FPlusDepthQuarter();
			ITexture *pVol0 = pExt->GetTexture_FPlusVolum0();

			if ( iMode == 0 )
			{
				// Quarter-Res Volumetric Sun / Moon Shafts
				ITexture *pDepthBind = ( pDepthQ && !pDepthQ->IsError() ) ? pDepthQ : pSceneDepth;
				if ( pDepthBind && !pDepthBind->IsError() ) BindTexture( SHADER_SAMPLER0, pDepthBind );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

				ITexture *pCSM = pExt->GetTexture_FPlusCSMAtlas();
				const bool bCSM = fp.bCSMValid && pCSM && !pCSM->IsError();
				if ( bCSM ) BindTexture( SHADER_SAMPLER1, pCSM );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );

				ITexture *pRain = pExt->GetTexture_FPlusRainMap();
				const bool bRain = fp.bRainMapValid && pRain && !pRain->IsError();
				if ( bRain ) BindTexture( SHADER_SAMPLER2, pRain );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );

				const float c0[4] = { fp.vecEyePos.x, fp.vecEyePos.y, fp.vecEyePos.z, flDepthScale };
				pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
				pShaderAPI->SetPixelShaderConstant( 1, fp.vecSunDir.Base(), 1, true );
				for ( int c = 0; c < FPLUS_MAX_CASCADES; ++c )
					pShaderAPI->SetPixelShaderConstant( 2 + c * 3, fp.matCSMWorldToTex[c].Base(), 3, true );
				pShaderAPI->SetPixelShaderConstant( 14, fp.vecCSMUVTransform[0].Base(), FPLUS_MAX_CASCADES, true );
				pShaderAPI->SetPixelShaderConstant( 18, fp.vecSunColor.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 19, fp.vecFogParams.Base(), 1, true );

				static const float s_flSunSteps[4] = { 0.0f, 6.0f, 10.0f, 14.0f };
				const int iSunQ = clamp( (int)( fp.vecVolumParams.x + 0.5f ), 0, 3 );
				const float c20[4] = {
					s_flSunSteps[ iSunQ ],
					( fp.vecVolumParams.z > 100.0f ) ? fp.vecVolumParams.z : 3000.0f,
					(float)pShaderAPI->CurrentTime(),
					fp.vecVolumParams.w
				};
				pShaderAPI->SetPixelShaderConstant( 20, c20, 1, true );
				pShaderAPI->SetPixelShaderConstant( 21, fp.matRainMap.Base(), 3, true );

				const float flRainRange = ( fp.vecRainMapParams.w > 100.0f ) ? fp.vecRainMapParams.w : 14000.0f;
				const float c24[4] = {
					24.0f / flRainRange + fp.vecRainMapParams.x,
					bRain ? 1.0f : 0.0f,
					(float)clamp( fp.iActiveCascadeCount, 1, FPLUS_MAX_CASCADES ),
					bCSM ? 1.0f : 0.0f
				};
				pShaderAPI->SetPixelShaderConstant( 24, c24, 1, true );
			}
			else if ( iMode == 1 )
			{
				// Quarter-Res Dynamic Point & Spot Light Volumetrics
				ITexture *pDepthBind = ( pDepthQ && !pDepthQ->IsError() ) ? pDepthQ : pSceneDepth;
				if ( pDepthBind && !pDepthBind->IsError() ) BindTexture( SHADER_SAMPLER0, pDepthBind );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

				ITexture *pLamp = pExt->GetTexture_FPlusLampAtlas();
				if ( pLamp && !pLamp->IsError() ) BindTexture( SHADER_SAMPLER1, pLamp );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );

				const forwardPlusLights_t &fl = pExt->GetForwardPlusLights();
				const int iLightCount = clamp( fl.iLightCount, 0, FPLUS_MAX_LIGHTS );
				const int iAvailShadows = clamp( fl.iShadowCount, 0, FPLUS_MAX_SHADOW_LAMPS );

				// Filter & pack ONLY volumetric lights (max 6) with shadowed lamps FIRST and
				// pre-baked atlas-space shadow matrices (eliminates ps_3_0 dynamic c-array mux overhead!)
				static const int kMaxVolLights = 6;
				float lightRegs[ kMaxVolLights * 16 ];
				int nVolLights = 0;
				int nVolShadows = 0;

				// Pass 1: shadowed volumetric lights first (slots 0..nVolShadows-1)
				for ( int i = 0; i < iLightCount && nVolLights < kMaxVolLights; ++i )
				{
					const forwardPlusLight_t &L = fl.lights[i];
					if ( L.flVolumetricStrength <= 0.001f )
						continue;
					if ( L.iShadowIndex < 0 || L.iShadowIndex >= iAvailShadows )
						continue;

					float *dst = &lightRegs[ nVolLights * 16 ];
					memcpy( dst +  0, L.posRadius.Base(),    sizeof( float ) * 4 );
					memcpy( dst +  4, L.diffPower.Base(),    sizeof( float ) * 4 );
					dst[  8 ] = L.flVolumetricStrength;
					dst[  9 ] = 1.0f;
					dst[ 10 ] = L.flSourceRadius;
					dst[ 11 ] = L.ambAux.w; // cosOuter
					memcpy( dst + 12, L.spotDirInner.Base(), sizeof( float ) * 4 );

					const forwardPlusLampShadow_t &sh = fl.lampShadows[ L.iShadowIndex ];
					const float *srcM = sh.matWorldToTex.Base();
					float bakedM[16];
					const Vector4D &rc = sh.vecAtlasRect;
					const float bias = sh.vecBiasParams.x;
					for ( int col = 0; col < 4; ++col )
					{
						const float r3 = srcM[ 12 + col ];
						bakedM[  0 + col ] = srcM[  0 + col ] * rc.z + r3 * rc.x;
						bakedM[  4 + col ] = srcM[  4 + col ] * rc.w + r3 * rc.y;
						bakedM[  8 + col ] = srcM[  8 + col ] - r3 * bias;
						bakedM[ 12 + col ] = r3;
					}
					pShaderAPI->SetPixelShaderConstant( 96 + nVolShadows * 4, bakedM, 4, true );

					const float pad = ( sh.vecBiasParams.z > 0.0f ? sh.vecBiasParams.z : ( 1.0f / 2048.0f ) ) * 1.5f;
					const float clampRect[4] = { rc.x + pad, rc.y + pad, rc.x + rc.z - pad, rc.y + rc.w - pad };
					pShaderAPI->SetPixelShaderConstant( 120 + nVolShadows, clampRect, 1, true );

					++nVolShadows;
					++nVolLights;
				}

				// Pass 2: unshadowed volumetric lights
				for ( int i = 0; i < iLightCount && nVolLights < kMaxVolLights; ++i )
				{
					const forwardPlusLight_t &L = fl.lights[i];
					if ( L.flVolumetricStrength <= 0.001f )
						continue;
					if ( L.iShadowIndex >= 0 && L.iShadowIndex < iAvailShadows )
						continue;

					float *dst = &lightRegs[ nVolLights * 16 ];
					memcpy( dst +  0, L.posRadius.Base(),    sizeof( float ) * 4 );
					memcpy( dst +  4, L.diffPower.Base(),    sizeof( float ) * 4 );
					dst[  8 ] = L.flVolumetricStrength;
					dst[  9 ] = 0.0f;
					dst[ 10 ] = L.flSourceRadius;
					dst[ 11 ] = L.ambAux.w; // cosOuter
					memcpy( dst + 12, L.spotDirInner.Base(), sizeof( float ) * 4 );
					++nVolLights;
				}

				const float c0[4] = { fp.vecEyePos.x, fp.vecEyePos.y, fp.vecEyePos.z, flDepthScale };
				pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );

				static const float s_flLightSteps[4] = { 0.0f, 8.0f, 12.0f, 16.0f };
				const int iLQ = clamp( (int)( fp.vecVolumParams.y + 0.5f ), 0, 3 );
				const float flFogBoost = 1.0f + clamp( fp.vecFogParams.x * 0.9f + fp.vecWeatherParams.x * 0.4f, 0.0f, 1.0f );
				const float c1[4] = { s_flLightSteps[ iLQ ], (float)pShaderAPI->CurrentTime(), flFogBoost, (float)nVolLights };
				const float c2[4] = { (float)nVolShadows, 0.0f, 0.0f, 0.0f };
				pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
				pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );

				if ( nVolLights > 0 )
					pShaderAPI->SetPixelShaderConstant( 64, lightRegs, nVolLights * 4, true );
			}
			else if ( iMode == 2 )
			{
				// Full-Res 4-Tap Depth-Aware Bilateral Upsample & Additive Composite
				ITexture *pVolBind = params[ BASETEXTURE ]->IsTexture() ? params[ BASETEXTURE ]->GetTextureValue() : pVol0;
				if ( pVolBind && !pVolBind->IsError() ) BindTexture( SHADER_SAMPLER0, pVolBind );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

				if ( pSceneDepth && !pSceneDepth->IsError() ) BindTexture( SHADER_SAMPLER1, pSceneDepth );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );

				ITexture *pQBind = ( pDepthQ && !pDepthQ->IsError() ) ? pDepthQ : pSceneDepth;
				if ( pQBind && !pQBind->IsError() ) BindTexture( SHADER_SAMPLER2, pQBind );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );

				const int qw = ( pQBind && !pQBind->IsError() ) ? Max( pQBind->GetActualWidth(), 1 ) : 320;
				const int qh = ( pQBind && !pQBind->IsError() ) ? Max( pQBind->GetActualHeight(), 1 ) : 180;
				const float c0[4] = { 1.0f / (float)qw, 1.0f / (float)qh, flDepthScale, 0.0f };
				pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			}
			else if ( iMode == 3 )
			{
				// 2x2 Min-Non-Sky Depth Downsample
				ITexture *pSrc = params[ BASETEXTURE ]->IsTexture() ? params[ BASETEXTURE ]->GetTextureValue() : pSceneDepth;
				if ( pSrc && !pSrc->IsError() ) BindTexture( SHADER_SAMPLER0, pSrc );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

				const int sw = ( pSrc && !pSrc->IsError() ) ? Max( pSrc->GetActualWidth(), 1 ) : 1;
				const int sh = ( pSrc && !pSrc->IsError() ) ? Max( pSrc->GetActualHeight(), 1 ) : 1;
				const float c0[4] = {
					1.0f / (float)sw,
					1.0f / (float)sh,
					( (float)sw - 0.5f ) / (float)sw,
					( (float)sh - 0.5f ) / (float)sh
				};
				pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			}
			else
			{
				// 7-Tap Separable Depth-Aware Bilateral Blur
				ITexture *pSrc = params[ BASETEXTURE ]->IsTexture() ? params[ BASETEXTURE ]->GetTextureValue() : pVol0;
				if ( pSrc && !pSrc->IsError() ) BindTexture( SHADER_SAMPLER0, pSrc );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

				ITexture *pQBind = ( pDepthQ && !pDepthQ->IsError() ) ? pDepthQ : pSceneDepth;
				if ( pQBind && !pQBind->IsError() ) BindTexture( SHADER_SAMPLER1, pQBind );
				else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );

				const int bw = ( pSrc && !pSrc->IsError() ) ? Max( pSrc->GetActualWidth(), 1 ) : 320;
				const int bh = ( pSrc && !pSrc->IsError() ) ? Max( pSrc->GetActualHeight(), 1 ) : 180;
				float dir[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
				params[ BLUR_DIR ]->GetVecValue( dir, 4 );
				const float c0[4] = { dir[0] / (float)bw, dir[1] / (float)bh, flDepthScale, 0.0f };
				pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			}
		}

		Draw();
	}
END_SHADER
