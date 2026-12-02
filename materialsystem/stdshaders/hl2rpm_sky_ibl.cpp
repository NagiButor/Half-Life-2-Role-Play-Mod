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
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Hillaire sky-view LUT" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[LEVEL]->IsDefined() )
			params[LEVEL]->SetIntValue( 0 );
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

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_sky_ibl_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( LEVEL, iLevel );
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
			}
			else
			{
				ITexture *pSrc = GetDeferredExt()->GetTexture_SkyIBLSrc();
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
			c0[3] = clamp( c0[2] * 3.0f, 0.0f, 1.0f );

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

			// Ground hemisphere bounce color: subtle grounded albedo * (sky + direct sun bounce)
			const float flTileRes = ( iLevel == 0 ) ? 128.0f : 64.0f;
			const float c4[4] = {
				Max( light.ambl.x * 0.45f + ( light.bEnabled ? light.diff.x * 0.05f : 0.0f ), 0.008f ),
				Max( light.ambl.y * 0.45f + ( light.bEnabled ? light.diff.y * 0.05f : 0.0f ), 0.008f ),
				Max( light.ambl.z * 0.45f + ( light.bEnabled ? light.diff.z * 0.05f : 0.0f ), 0.008f ),
				flTileRes
			};

			// Subtle sun aureole tint in IBL (clamped so it doesn't overpower direct sun GGX!)
			const float c5[4] = {
				light.bEnabled ? Min( light.diff.x * 0.25f, 1.5f ) : 0.0f,
				light.bEnabled ? Min( light.diff.y * 0.25f, 1.5f ) : 0.0f,
				light.bEnabled ? Min( light.diff.z * 0.25f, 1.5f ) : 0.0f,
				0.0f
			};

			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, c3, 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, c4, 1, true );
			pShaderAPI->SetPixelShaderConstant( 5, c5, 1, true );
		}
		Draw();
	}
END_SHADER
