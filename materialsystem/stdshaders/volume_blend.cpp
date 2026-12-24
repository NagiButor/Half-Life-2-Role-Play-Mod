//========= HL2RPM (Phase 5) ==================================================//
//
// Purpose: VOLUME_BLEND - Full-Res Depth-Aware 4-Tap Bilateral Volumetric Upsample
//          Upsamples Quarter-Res FP16 _rt_VolumAccum_0 onto Full-Res _rt_hl2rpm_scene
//          with exact Full-Res vs Quarter-Res Mip 2 depth edge stopping!
//
//=============================================================================//

#include "deferred_includes.h"

#include "screenspace_vs30.inc"
#include "volume_blend_ps30.inc"

BEGIN_VS_SHADER( VOLUME_BLEND, "" )
	BEGIN_SHADER_PARAMS
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		Assert( params[ BASETEXTURE ]->IsDefined() );

		if ( params[ BASETEXTURE ]->IsDefined() )
			LoadTexture( BASETEXTURE );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( true ); // Linear on FP16 _rt_hl2rpm_scene; sRGB on LDR fallback

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // Quarter-Res FP16 volumetric buffer
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // Full-Res G-Buffer depth
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // Depth Pyramid Atlas (Mip 2 = Quarter-Res)
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );

			EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( volume_blend_ps30 );
			SET_STATIC_PIXEL_SHADER( volume_blend_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( volume_blend_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( volume_blend_ps30 );

			BindTexture( SHADER_SAMPLER0, BASETEXTURE );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );
			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepthMip = ( pDepthMip && !pDepthMip->IsError() );
			if ( bHaveDepthMip )
				BindTexture( SHADER_SAMPLER2, pDepthMip );
			else
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Depth() );

			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
			const float wQ = Max( 1.0f, floorf( atlasInfo.x * 0.5f ) );
			const float hQ = Max( 1.0f, floorf( atlasInfo.y * 0.5f ) );
			const float invQW = ( bHaveDepthMip && atlasInfo.x > 2.0f ) ? ( 1.0f / wQ ) : ( 1.0f / 320.0f );
			const float invQH = ( bHaveDepthMip && atlasInfo.y > 2.0f ) ? ( 1.0f / hQ ) : ( 1.0f / 180.0f );
			const float c0[4] = { invQW, invQH, 0.0f, 0.0f };
			const float c1[4] = { bHaveDepthMip ? atlasInfo.x : 0.0f, bHaveDepthMip ? atlasInfo.y : 0.0f, bHaveDepthMip ? atlasInfo.z : 0.0f, bHaveDepthMip ? atlasInfo.w : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );

			// Neutralize GAMMA_LIGHT_SCALE (c30) just in case
			float flNeutralLightScale[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			pShaderAPI->SetPixelShaderConstant( 30, flNeutralLightScale );
		}

		Draw();
	}
END_SHADER
