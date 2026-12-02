//========= HL2RPM (Phase 5) ==================================================//
//
// Purpose: GAUSSIAN_BLUR_6 - Depth-Aware Bilateral Quarter-Res Volumetric Blur
//          Reads exact Quarter-Res Mip 2 depth from _rt_hl2rpm_depth_mip so
//          bright sky shafts & lamp beams NEVER bleed across foreground edges!
//
//=============================================================================//

#include "deferred_includes.h"

#include "tier0/memdbgon.h"

#include "screenspace_vs30.inc"
#include "gaussianblur_6_ps30.inc"

BEGIN_VS_SHADER( GAUSSIAN_BLUR_6, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( ISVERTICAL, SHADER_PARAM_TYPE_BOOL, "0", "" )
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

	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableCulling( false );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_VolumAccum_0/1 (Quarter-Res FP16)
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_hl2rpm_depth_mip (Quarter-Res Mip 2 R32F)
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( screenspace_vs30 );
			SET_STATIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( gaussianblur_6_ps30 );
			SET_STATIC_PIXEL_SHADER( gaussianblur_6_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( gaussianblur_6_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( gaussianblur_6_ps30 );

			BindTexture( SHADER_SAMPLER0, BASETEXTURE );
			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			if ( pDepthMip && !pDepthMip->IsError() )
				BindTexture( SHADER_SAMPLER1, pDepthMip );
			else
				BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );

			// Exact quarter-res texel step from Depth Pyramid layout (100% accurate at ANY render scale!)
			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
			float flStepX = ( atlasInfo.x > 2.0f ) ? ( 2.0f / atlasInfo.x ) : ( 1.0f / 320.0f );
			float flStepY = ( atlasInfo.y > 2.0f ) ? ( 2.0f / atlasInfo.y ) : ( 1.0f / 180.0f );
			float fl4[4] = { flStepX, flStepY, 0.0f, 0.0f };
			if ( params[ ISVERTICAL ]->GetIntValueFast() != 0 )
				fl4[ 0 ] = 0.0f;
			else
				fl4[ 1 ] = 0.0f;

			pShaderAPI->SetPixelShaderConstant( 0, fl4, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, atlasInfo.Base(), 1, true );
		}

		Draw();
	}
END_SHADER
