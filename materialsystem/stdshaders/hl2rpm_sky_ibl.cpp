//========= HL2RPM (Phase 3) ==================================================//
//
// Purpose: HL2RPM_SKY_IBL - Generates the 256x128 RGBA16F Dynamic Prefiltered
//          Sky IBL Octahedral Atlas (Levels 0..3 GGX Specular + Level 4 Diffuse).
//
//=============================================================================//

#include "deferred_includes.h"

#include "screenspace_vs30.inc"
#include "hl2rpm_sky_ibl_ps30.inc"

extern bool HL2RPM_GetSkySeenConstants( float *pLightDir4, float *pParams4 );

BEGIN_VS_SHADER( HL2RPM_SKY_IBL, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( LEVEL, SHADER_PARAM_TYPE_INTEGER, "0", "0 = sharp sky, 1..3 = GGX prefilter, 4 = diffuse irradiance" )
		SHADER_PARAM( PROBE, SHADER_PARAM_TYPE_INTEGER, "0", "0 = procedural sky IBL, 1 = real-time 360 camera environment probe IBL" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Hillaire sky-view LUT" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[LEVEL]->IsDefined() )
			params[LEVEL]->SetIntValue( 0 );
		if ( !params[PROBE]->IsDefined() )
			params[PROBE]->SetIntValue( 0 );
		if ( !params[SKYVIEWLUT]->IsDefined() )
			params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
	}

	SHADER_INIT
	{
		if ( params[SKYVIEWLUT]->IsDefined() )
			LoadTexture( SKYVIEWLUT );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iLevel = clamp( params[LEVEL]->GetIntValue(), 0, 4 );
		const int iProbe = clamp( params[PROBE]->GetIntValue(), 0, 1 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			if ( iProbe == 1 && iLevel == 0 )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			}
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( LEVEL, iLevel );
			SET_STATIC_PIXEL_SHADER_COMBO( PROBE, iProbe );
			SET_STATIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );

			if ( iLevel == 0 )
			{
				if ( params[SKYVIEWLUT]->IsTexture() )
					BindTexture( SHADER_SAMPLER0, SKYVIEWLUT );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

				if ( iProbe == 1 )
				{
					ITexture *pFaces = GetDeferredExt()->GetTexture_EnvFaces();
					if ( pFaces && !pFaces->IsError() )
						BindTexture( SHADER_SAMPLER1, pFaces );
					else
						pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
				}
			}
			else
			{
				ITexture *pSrc = ( iProbe == 1 ) ? GetDeferredExt()->GetTexture_EnvIBLSrc() : GetDeferredExt()->GetTexture_SkyIBLSrc();
				if ( pSrc && !pSrc->IsError() )
					BindTexture( SHADER_SAMPLER0, pSrc );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
			}

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();

			float c0[4] = { 0, 0, 1, 0 };
			float c1[4] = { 20.0f, 0, 0.85f, 0 };
			HL2RPM_GetSkySeenConstants( c0, c1 );
			// Force linear HDR LUT path for FP16 IBL atlas
			if ( c1[3] > 0.5f )
				c1[3] = 2.0f;
			// True daytime factor (NOT moon elevation c0[2], which stays high at night!)
			// m_flNightFactor lives in w.vecMoonDir.w (NOT w.vecSunColor.w!)
			const float flNight = w.bEnabled ? clamp( w.vecMoonDir.w, 0.0f, 1.0f ) : 0.0f;
			const float flSunZ = w.bEnabled ? w.vecSunDir.z : c0[2];
			c0[3] = ( 1.0f - flNight ) * clamp( flSunZ * 3.0f, 0.0f, 1.0f );
			// Apply weather sky brightness & balanced night scale matching procsky_atmo (avoiding 6.7x black-void double-dimming)
			const float flSkyBright = w.bEnabled ? clamp( w.vecAtmoParams.z, 0.05f, 2.0f ) : 1.0f;
			const float flNightSkyDim = 1.0f - 0.45f * flNight;
			c1[0] *= flSkyBright * flNightSkyDim;

			const float flDarkness = w.bEnabled ? clamp( w.vecCloudParams0.w, 0.0f, 1.0f ) : 0.0f;
			const float c2[4] = {
				w.bEnabled ? w.vecSkyZenith.x : light.ambh.x,
				w.bEnabled ? w.vecSkyZenith.y : light.ambh.y,
				w.bEnabled ? w.vecSkyZenith.z : light.ambh.z,
				flDarkness
			};

			const float flFogAmt = w.bEnabled ? clamp( w.vecFogParams.x * 12.0f, 0.0f, 0.65f ) : 0.0f;
			const float c3[4] = {
				w.bEnabled ? w.vecFogColor.x : light.ambh.x * 0.85f,
				w.bEnabled ? w.vecFogColor.y : light.ambh.y * 0.85f,
				w.bEnabled ? w.vecFogColor.z : light.ambh.z * 0.85f,
				flFogAmt
			};

			// Use pre-lightning sky light diffuse so transient lightning strikes never bake into IBL for 15 frames!
			const float flDiffR = w.bEnabled ? w.vecSkyLightDiff.x : ( light.bEnabled ? light.diff.x : 0.0f );
			const float flDiffG = w.bEnabled ? w.vecSkyLightDiff.y : ( light.bEnabled ? light.diff.y : 0.0f );
			const float flDiffB = w.bEnabled ? w.vecSkyLightDiff.z : ( light.bEnabled ? light.diff.z : 0.0f );
			const float flAmbLR = w.bEnabled ? ( w.vecSkyHorizon.x * 0.55f ) : light.ambl.x;
			const float flAmbLG = w.bEnabled ? ( w.vecSkyHorizon.y * 0.55f ) : light.ambl.y;
			const float flAmbLB = w.bEnabled ? ( w.vecSkyHorizon.z * 0.55f ) : light.ambl.z;

			// Ground hemisphere bounce color: subtle grounded albedo * (sky + direct sun bounce)
			const float flTileRes = ( iLevel == 0 ) ? 128.0f : 64.0f;
			const float c4[4] = {
				Max( flAmbLR * 0.45f + flDiffR * 0.05f, 0.005f ),
				Max( flAmbLG * 0.45f + flDiffG * 0.05f, 0.005f ),
				Max( flAmbLB * 0.45f + flDiffB * 0.05f, 0.005f ),
				flTileRes
			};

			// Subtle sun aureole tint in IBL (clamped, pre-lightning, gated to daytime sun, with sky desaturation in .w)
			const float flSkyDesat = w.bEnabled ? clamp( w.vecAtmoParams.y, 0.0f, 1.0f ) : 0.0f;
			const float flAureoleScale = 0.25f * ( 1.0f - flNight );
			const float c5[4] = {
				Min( flDiffR * flAureoleScale, 1.5f ),
				Min( flDiffG * flAureoleScale, 1.5f ),
				Min( flDiffB * flAureoleScale, 1.5f ),
				flSkyDesat
			};

			// Golden-hour / twilight horizon glow matching procsky_atmo so sunset puddles & glass reflect warm sunset skies!
			const float flSunAltDeg = RAD2DEG( asinf( clamp( flSunZ, -1.0f, 1.0f ) ) );
			const float flGolden = clamp( ( 10.0f - flSunAltDeg ) / 9.0f, 0.0f, 1.0f ) * clamp( ( flSunAltDeg + 2.0f ) / 3.0f, 0.0f, 1.0f );
			const float flCivil = clamp( ( flSunAltDeg + 7.0f ) / 5.0f, 0.0f, 1.0f ) * ( 1.0f - clamp( flSunAltDeg / 4.0f, 0.0f, 1.0f ) );
			const float flTwilStr = clamp( flGolden * 0.65f + flCivil * 0.55f, 0.0f, 1.0f ) * ( 1.0f - clamp( c1[1] * 0.75f, 0.0f, 0.75f ) );
			const float c6[4] = {
				flTwilStr * ( 0.45f + flDiffR * 0.28f ),
				flTwilStr * ( 0.22f + flDiffG * 0.16f ),
				flTwilStr * ( 0.10f + flDiffB * 0.08f ),
				flNight
			};

			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, c3, 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, c4, 1, true );
			pShaderAPI->SetPixelShaderConstant( 5, c5, 1, true );
			pShaderAPI->SetPixelShaderConstant( 6, c6, 1, true );
		}
		Draw();
	}
END_SHADER
