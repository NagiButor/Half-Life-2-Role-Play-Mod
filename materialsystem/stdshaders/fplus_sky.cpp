//========= HL2RPM ============================================================//
//
// Purpose: HL2RPM_FPLUS_SKY - Forward+ Dynamic 2-Skybox Crossfade Shader
//          Crossfades two 6-face skyboxes (44 stock HL2/EP1/EP2/LC or 17 fplus_*)
//          with independent azimuth Yaw rotation, HDR sun/moon disks & glow,
//          twinkling night stars, lightning flash, and horizon fog blending.
//
//=============================================================================//

#include "deferred_includes.h"
#include <math.h>

#include "fplus_sky_vs30.inc"
#include "fplus_sky_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( HL2RPM_FPLUS_SKY, "HL2RPM Forward+ Dynamic 2-Skybox Crossfade Shader" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SKY_A_RT, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky A +X (rt)" )
		SHADER_PARAM( SKY_A_BK, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky A +Y (bk)" )
		SHADER_PARAM( SKY_A_LF, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky A -X (lf)" )
		SHADER_PARAM( SKY_A_FT, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky A -Y (ft)" )
		SHADER_PARAM( SKY_A_UP, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky A +Z (up)" )
		SHADER_PARAM( SKY_A_DN, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky A -Z (dn)" )
		SHADER_PARAM( SKY_B_RT, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky B +X (rt)" )
		SHADER_PARAM( SKY_B_BK, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky B +Y (bk)" )
		SHADER_PARAM( SKY_B_LF, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky B -X (lf)" )
		SHADER_PARAM( SKY_B_FT, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky B -Y (ft)" )
		SHADER_PARAM( SKY_B_UP, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky B +Z (up)" )
		SHADER_PARAM( SKY_B_DN, SHADER_PARAM_TYPE_TEXTURE, "", "Optional override Sky B -Z (dn)" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		const int faceParams[12] = {
			SKY_A_RT, SKY_A_BK, SKY_A_LF, SKY_A_FT, SKY_A_UP, SKY_A_DN,
			SKY_B_RT, SKY_B_BK, SKY_B_LF, SKY_B_FT, SKY_B_UP, SKY_B_DN
		};
		for ( int i = 0; i < 12; ++i )
		{
			if ( params[ faceParams[i] ]->IsDefined() )
				LoadTexture( faceParams[i], TEXTUREFLAGS_SRGB );
		}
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
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableSRGBWrite( true );
			pShaderShadow->EnableCulling( false );
			pShaderShadow->FogMode( SHADER_FOGMODE_DISABLED );

			// s0..s5 Sky A, s6..s11 Sky B: linear fetch (SRGBRead=false) so PS dynamically decodes
			// Valve $hdrcompressedTexture RGBS (* 8.0), RGBA16F HDR, or exact sRGB->linear LDR seamlessly!
			for ( int s = 0; s < 12; ++s )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + s ), true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + s ), false );
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( fplus_sky_vs30 );
			SET_STATIC_VERTEX_SHADER( fplus_sky_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( fplus_sky_ps30 );
			SET_STATIC_PIXEL_SHADER( fplus_sky_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( fplus_sky_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( fplus_sky_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( fplus_sky_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( fplus_sky_ps30 );

			CDeferredExtension *pExt = GetDeferredExt();
			const forwardPlusData_t &fp = pExt->GetForwardPlusData();
			const forwardPlusSkyData_t &sky = pExt->GetForwardPlusSkyData();

			// Vertex shader camera basis for world ray reconstruction
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, fp.vecCamForward.Base(), 1 );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, fp.vecCamRightTan.Base(), 1 );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, fp.vecCamUpTan.Base(), 1 );

			// Bind Sky A (s0..s5) and Sky B (s6..s11): prefer CommitForwardPlusSkyTextures, else material params
			const int faceParamsA[6] = { SKY_A_RT, SKY_A_BK, SKY_A_LF, SKY_A_FT, SKY_A_UP, SKY_A_DN };
			const int faceParamsB[6] = { SKY_B_RT, SKY_B_BK, SKY_B_LF, SKY_B_FT, SKY_B_UP, SKY_B_DN };
			ITexture *pFirstA = NULL;
			ITexture *pFirstB = NULL;
			for ( int f = 0; f < FPLUS_SKYFACE_COUNT; ++f )
			{
				ITexture *pA = pExt->GetTexture_FPlusSkyA( f );
				if ( ( !pA || pA->IsError() ) && params[ faceParamsA[f] ]->IsTexture() )
					pA = params[ faceParamsA[f] ]->GetTextureValue();

				if ( pA && !pA->IsError() )
				{
					BindTexture( (Sampler_t)( SHADER_SAMPLER0 + f ), pA );
					if ( !pFirstA ) pFirstA = pA;
				}
				else
					pShaderAPI->BindStandardTexture( (Sampler_t)( SHADER_SAMPLER0 + f ), TEXTURE_BLACK );

				ITexture *pB = pExt->GetTexture_FPlusSkyB( f );
				if ( ( !pB || pB->IsError() ) && params[ faceParamsB[f] ]->IsTexture() )
					pB = params[ faceParamsB[f] ]->GetTextureValue();

				if ( pB && !pB->IsError() )
				{
					BindTexture( (Sampler_t)( SHADER_SAMPLER6 + f ), pB );
					if ( !pFirstB ) pFirstB = pB;
				}
				else if ( pA && !pA->IsError() )
				{
					BindTexture( (Sampler_t)( SHADER_SAMPLER6 + f ), pA );
					if ( !pFirstB ) pFirstB = pA;
				}
				else
					pShaderAPI->BindStandardTexture( (Sampler_t)( SHADER_SAMPLER6 + f ), TEXTURE_BLACK );
			}

			auto GetSkyDecodeMode = []( ITexture *pT, bool bFlagHDR ) -> float
			{
				if ( pT && !pT->IsError() )
				{
					const ImageFormat fmt = pT->GetImageFormat();
					if ( fmt == IMAGE_FORMAT_RGBA16161616F || fmt == IMAGE_FORMAT_RGBA16161616 )
						return 2.0f; // Direct linear FP16 HDR
				}
				return bFlagHDR ? 1.0f : 0.0f; // 1 = Valve RGBS (* 8.0), 0 = LDR sRGB -> linear
			};
			const float flModeA = GetSkyDecodeMode( pFirstA, sky.bSkyAIsHDR );
			const float flModeB = GetSkyDecodeMode( pFirstB, sky.bSkyBIsHDR );

			const float radA = DEG2RAD( sky.flYawRotA_Deg );
			const float radB = DEG2RAD( sky.flYawRotB_Deg );
			const float c0[4] = { sky.flBlend, cosf( radA ), sinf( radA ), sky.flExposure };
			const float c1[4] = { cosf( radB ), sinf( radB ), sky.flStarIntensity, sky.flCurTime };
			const float c10[4] = { flModeA, Max( sky.flSkyAHDRScale, 0.01f ), flModeB, Max( sky.flSkyBHDRScale, 0.01f ) };
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, sky.vecSunDir.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, sky.vecSunColor.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, sky.vecMoonDir.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 5, sky.vecMoonColor.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 6, sky.vecFlashDir.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 7, sky.vecZenithTint.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 8, sky.vecHorizonTint.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 9, sky.vecFogColor.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 10, c10, 1, true );
		}

		Draw();
	}
END_SHADER
