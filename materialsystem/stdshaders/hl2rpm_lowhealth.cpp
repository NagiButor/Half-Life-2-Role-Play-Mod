//========= HL2RPM ============================================================//
//
// Purpose: Standalone HL2RPM_LOWHEALTH screen-space shader used for:
//          - Portal-2-style desaturated smooth blur behind the pause menu
//          - Low-health vitals vignette / veins / clouding effect (hl2rpm_vitals.cpp)
//
//=============================================================================//

#include "BaseVSShader.h"

#include "defconstruct_vs30.inc"
#include "hl2rpm_lowhealth_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static void SetupLowHealthShadowState( IShaderShadow *pShaderShadow, int nSamplers )
{
	pShaderShadow->SetDefaultState();
	pShaderShadow->EnableDepthTest( false );
	pShaderShadow->EnableDepthWrites( false );
	pShaderShadow->EnableAlphaWrites( false );
	pShaderShadow->EnableSRGBWrite( false );
	for ( int i = 0; i < nSamplers; i++ )
	{
		pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + i ), true );
		pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + i ), false );
	}
	pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );
}

BEGIN_VS_SHADER( HL2RPM_LOWHEALTH, "HL2RPM pause blur and low-health screen effect" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "1", "0 = the frame -> quarter size, 1 = the effect over the frame" )
		SHADER_PARAM( VEINTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "r vessels, g the order they show in, b blotches, a halo" )
		SHADER_PARAM( BLURTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "quarter size copy of the frame (pass 1)" )
		SHADER_PARAM( EFFECTPARAMS, SHADER_PARAM_TYPE_VEC4, "[0 0 0 0]", "strength, heartbeat pulse, dimming, clouding" )
		SHADER_PARAM( EFFECTPARAMS2, SHADER_PARAM_TYPE_VEC4, "[0 0 0 0]", "desaturation, swell of the frame on a beat" )
		SHADER_PARAM( VIEWRECT, SHADER_PARAM_TYPE_VEC4, "[0 0 1 1]", "the view in the frame texture: uv of its corner, its uv size" )
		SHADER_PARAM( TEXELSIZE, SHADER_PARAM_TYPE_VEC4, "[0 0 0 0]", "1 / frame texture size, 1 / quarter texture size" )
		SHADER_PARAM( BLURRECT, SHADER_PARAM_TYPE_VEC4, "[0 0 1 1]", "the view in the quarter texture: uv of its corner, its uv size" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[VEINTEXTURE]->IsDefined() )
			LoadTexture( VEINTEXTURE );
		if ( params[BLURTEXTURE]->IsDefined() )
			LoadTexture( BLURTEXTURE );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iPass = clamp( params[PASS]->GetIntValue(), 0, 1 );

		SHADOW_STATE
		{
			SetupLowHealthShadowState( pShaderShadow, ( iPass == 0 ) ? 1 : 3 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_lowhealth_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( hl2rpm_lowhealth_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_lowhealth_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_lowhealth_ps30 );

			pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
			if ( iPass == 1 )
			{
				if ( params[VEINTEXTURE]->IsTexture() )
					BindTexture( SHADER_SAMPLER1, VEINTEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
				if ( params[BLURTEXTURE]->IsTexture() )
					BindTexture( SHADER_SAMPLER2, BLURTEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );
			}

			pShaderAPI->SetPixelShaderConstant( 0, params[EFFECTPARAMS]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, params[EFFECTPARAMS2]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, params[VIEWRECT]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, params[TEXELSIZE]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, params[BLURRECT]->GetVecValue(), 1, true );
		}

		Draw();
	}
END_SHADER
