//========= HL2RPM (Phase 3) ==================================================//
//
// Purpose: HL2RPM_DEPTH_MIP - Builds the shared Half-Res Depth Pyramid atlas
//          (_rt_hl2rpm_depth_mip, R32F) for SSR, GTAO, SSGI, and Volumetrics.
//          SRC: 0 = Full-Res G-Buffer Depth, 1 = DepthMip Atlas (Mip 1), 2 = DepthQuarter scratch
//
//=============================================================================//

#include "deferred_includes.h"

#include "screenspace_vs30.inc"
#include "hl2rpm_depth_mip_ps30.inc"

BEGIN_VS_SHADER( HL2RPM_DEPTH_MIP, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( MODE, SHADER_PARAM_TYPE_INTEGER, "0", "0 = 2x2 min-non-sky downsample, 1 = point copy" )
		SHADER_PARAM( SRC, SHADER_PARAM_TYPE_INTEGER, "0", "0 = Full-Res Depth, 1 = DepthMip atlas, 2 = DepthQuarter scratch" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[MODE]->IsDefined() )
			params[MODE]->SetIntValue( 0 );
		if ( !params[SRC]->IsDefined() )
			params[SRC]->SetIntValue( 0 );
	}

	SHADER_INIT
	{
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iMode = clamp( params[MODE]->GetIntValue(), 0, 1 );
		const int iSrc = clamp( params[SRC]->GetIntValue(), 0, 2 );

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

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_depth_mip_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( MODE, iMode );
			SET_STATIC_PIXEL_SHADER( hl2rpm_depth_mip_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( screenspace_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_depth_mip_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_depth_mip_ps30 );

			ITexture *pSrc = NULL;
			if ( iSrc == 0 )
				pSrc = GetDeferredExt()->GetTexture_Depth();
			else if ( iSrc == 1 )
				pSrc = GetDeferredExt()->GetTexture_DepthMip();
			else
				pSrc = GetDeferredExt()->GetTexture_DepthQuarter();

			if ( pSrc && !pSrc->IsError() )
				BindTexture( SHADER_SAMPLER0, pSrc );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

			const int sw = ( pSrc && !pSrc->IsError() ) ? Max( pSrc->GetActualWidth(), 1 ) : 1;
			const int sh = ( pSrc && !pSrc->IsError() ) ? Max( pSrc->GetActualHeight(), 1 ) : 1;
			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();

			// Clamp max UV strictly inside active source region when 2x2-downsampling Mip 1 (left wHalf x hHalf of DepthMip atlas!).
			// MODE == 1 (point copy, e.g. SSGI quarter-res Mip 2 -> _rt_hl2rpm_ssgi_depth_prev) reads outside Mip 1's left half.
			float maxU = ( (float)sw - 0.5f ) / (float)sw;
			float maxV = ( (float)sh - 0.5f ) / (float)sh;
			if ( iMode == 0 && iSrc == 1 && atlasInfo.z > 1.0f && atlasInfo.w > 1.0f )
			{
				maxU = ( atlasInfo.x - 0.5f ) / atlasInfo.z;
				maxV = ( atlasInfo.y - 0.5f ) / atlasInfo.w;
			}
			const float c0[4] = { 1.0f / (float)sw, 1.0f / (float)sh, maxU, maxV };
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
		}
		Draw();
	}
END_SHADER
