// World-space additive UnlitTwoTexture sheets. Keep both animated
// textures, transforms and proxy outputs. No scene colour or depth read.
#include "deferred_includes.h"
#include "meridian_surface_air.h"
#include "cpp_shader_constant_register_map.h"
#include "meridian_dual_vs30.inc"
#include "meridian_dual_ps30.inc"
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( DEFERRED_UNLITTWOTEXTURE, "Additive two-layer world effects" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( TEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "Second layer" )
		SHADER_PARAM( FRAME2, SHADER_PARAM_TYPE_INTEGER, "0", "Second animation frame" )
		SHADER_PARAM( TEXTURE2TRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "Second UV transform" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky-view LUT" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Outdoor column heights" )
	END_SHADER_PARAMS

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		if ( !params[FRAME2]->IsDefined() )
			params[FRAME2]->SetIntValue( 0 );
	}

	SHADER_INIT
	{
		LoadTexture( BASETEXTURE, TEXTUREFLAGS_SRGB );
		LoadTexture( TEXTURE2, TEXTUREFLAGS_SRGB );
		params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		LoadTexture( SKYVIEWLUT );
		LoadTexture( ROOFMAP );
	}

	HL2RPM_EXTENDED_DRAW
	{
		if ( pShaderAPI && !pShaderShadow )
		{
			const int pass = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE );
			if ( pass == DEFERRED_RENDER_STAGE_GBUFFER || pass == DEFERRED_RENDER_STAGE_SHADOWPASS )
			{
				Draw( false );
				return;
			}
		}
		SHADOW_STATE
		{
			const bool alpha = IsAlphaModulating() || IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT )
				|| TextureIsTranslucent( BASETEXTURE, true ) || TextureIsTranslucent( TEXTURE2, true );
			EnableAlphaBlending( alpha ? SHADER_BLEND_SRC_ALPHA : SHADER_BLEND_ONE, SHADER_BLEND_ONE );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			FogToBlack();
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBWrite( true );
			EnableMeridianSurfaceAir( pShaderShadow );
			unsigned int format = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED;
			if ( IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR ) )
				format |= VERTEX_COLOR;
			pShaderShadow->VertexShaderVertexFormat( format, 1, NULL, 0 );
			DECLARE_STATIC_VERTEX_SHADER( meridian_dual_vs30 );
			SET_STATIC_VERTEX_SHADER( meridian_dual_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_dual_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_dual_ps30 );
		}

		DYNAMIC_STATE
		{
			BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			BindTexture( SHADER_SAMPLER1, TEXTURE2, FRAME2 );
			SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, BASETEXTURETRANSFORM );
			SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, TEXTURE2TRANSFORM );
			SetModulationPixelShaderDynamicState_LinearColorSpace( 1 );
			float eye[4] = {};
			pShaderAPI->GetWorldSpaceCameraPosition( eye );
			pShaderAPI->SetPixelShaderConstant( PSREG_EYEPOS_SPEC_EXPONENT, eye );
			pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );
			BindMeridianSurfaceAir( this, pShaderAPI, true, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
				params[SKYVIEWLUT]->IsTexture() ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
				params[ROOFMAP]->IsTexture() ? params[ROOFMAP]->GetTextureValue() : NULL, SHADER_SAMPLER12, true );
			DECLARE_DYNAMIC_VERTEX_SHADER( meridian_dual_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, pShaderAPI->GetCurrentNumBones() > 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER( meridian_dual_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_dual_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
			SET_DYNAMIC_PIXEL_SHADER( meridian_dual_ps30 );
		}
		Draw();
	}
END_SHADER
