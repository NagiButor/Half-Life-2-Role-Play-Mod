// Three moving, alpha-blended cloud layers in the Source 3D skybox.
// Reuse the original UVs, texture sampling and animation clock. The opaque
// depth buffer only sees the scenery behind the cloud model.
#include "deferred_includes.h"
#include "meridian_surface_air.h"
#include "cpp_shader_constant_register_map.h"
#include "meridian_shell_vs30.inc"
#include "meridian_shell_ps30.inc"
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( DEFERRED_SHELL, "Translucent VolumeClouds with atmospheric scattering" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( BASETEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "Middle cloud layer" )
		SHADER_PARAM( BASETEXTURE3, SHADER_PARAM_TYPE_TEXTURE, "", "Outer cloud layer" )
		SHADER_PARAM( TIME, SHADER_PARAM_TYPE_FLOAT, "0", "CurrentTime proxy" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky radiance" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Outdoor heights" )
	END_SHADER_PARAMS

	SHADER_FALLBACK
	{
		if ( !g_pHardwareConfig->SupportsShaderModel_3_0() )
			return "VolumeClouds";
		return 0;
	}

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		SET_FLAGS2( MATERIAL_VAR2_NEEDS_TANGENT_SPACES );
		SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
		if ( !params[TIME]->IsDefined() )
			params[TIME]->SetFloatValue( 0.0f );
	}

	SHADER_INIT
	{
		LoadTexture( BASETEXTURE, TEXTUREFLAGS_SRGB );
		LoadTexture( BASETEXTURE2, TEXTUREFLAGS_SRGB );
		LoadTexture( BASETEXTURE3, TEXTUREFLAGS_SRGB );
		params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		LoadTexture( SKYVIEWLUT );
		LoadTexture( ROOFMAP );
	}

	HL2RPM_EXTENDED_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED, 1, NULL, 0 );
			DECLARE_STATIC_VERTEX_SHADER( meridian_shell_vs30 );
			SET_STATIC_VERTEX_SHADER( meridian_shell_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_shell_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_shell_ps30 );
			for ( int i = 0; i < 3; ++i )
			{
				pShaderShadow->EnableTexture( (Sampler_t)i, true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)i, true );
			}
			EnableMeridianSurfaceAir( pShaderShadow );
			pShaderShadow->EnableSRGBWrite( true );
			pShaderShadow->EnableCulling( !IS_FLAG_SET( MATERIAL_VAR_NOCULL ) );
			EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
		}

		DYNAMIC_STATE
		{
			DECLARE_DYNAMIC_VERTEX_SHADER( meridian_shell_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, pShaderAPI->GetCurrentNumBones() > 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER( meridian_shell_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_shell_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_shell_ps30 );

			const float proxyTime = params[TIME]->GetFloatValue();
			const float angle = ( proxyTime > 0.0f ? proxyTime : pShaderAPI->CurrentTime() ) * 0.065f;
			float phases[4] = { fmodf( angle, 2.0f * M_PI_F ), fmodf( angle * 2.0f, 2.0f * M_PI_F ),
				fmodf( angle * 4.0f, 2.0f * M_PI_F ), 0 };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, phases );
			BindTexture( SHADER_SAMPLER0, BASETEXTURE );
			BindTexture( SHADER_SAMPLER1, BASETEXTURE2 );
			BindTexture( SHADER_SAMPLER2, BASETEXTURE3 );

			ShaderViewport_t viewport;
			const bool valid = pShaderAPI->GetViewports( &viewport, 1 ) > 0
				&& viewport.m_nWidth > 0 && viewport.m_nHeight > 0;
			if ( valid )
			{
				const float screen[4] = { 1.0f / viewport.m_nWidth, 1.0f / viewport.m_nHeight,
					(float)viewport.m_nTopLeftX, (float)viewport.m_nTopLeftY };
				pShaderAPI->SetPixelShaderConstant( 32, screen, 1, true );
			}
			BindMeridianSurfaceAir( this, pShaderAPI, valid, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
				params[SKYVIEWLUT]->IsTexture() ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
				params[ROOFMAP]->IsTexture() ? params[ROOFMAP]->GetTextureValue() : NULL,
				SHADER_SAMPLER12, false, true );
		}
		Draw();
	}
END_SHADER
