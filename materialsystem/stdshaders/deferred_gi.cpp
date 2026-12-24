//========= HL2RPM (Phase 4) ==================================================//
//
// Purpose:
//   - DEFERRED_GI_UPLOAD (deferred_gi_upload_vs30/ps30):
//     Kept for deferred_lightreach.cpp point-light reach atlas texel uploads.
//   - DEFERRED_SSGI (deferred_ssgi_ps30):
//     Quarter-Res Temporal Multi-Bounce SSGI (PASS 0..4):
//       PASS 0: Cosine-weighted Depth-Pyramid Raymarch -> _rt_hl2rpm_ssgi_raw
//       PASS 1: Temporal Reprojection + adaptive lighting response -> _rt_hl2rpm_ssgi_hist[cur]
//       PASS 2: Edge-Avoiding A-Trous Wavelet Denoise (step 1) -> _rt_hl2rpm_ssgi_raw
//       PASS 3: Edge-Avoiding A-Trous Wavelet Denoise (step 2) -> _rt_hl2rpm_ssgi_denoised
//       PASS 4: Full-Res Depth/Normal Bilateral Upsample & PBR Apply (ONE, ONE onto _rt_hl2rpm_scene)
//
//=============================================================================//

#include "deferred_includes.h"

#include "deferred_gi_upload_vs30.inc"
#include "deferred_gi_upload_ps30.inc"
#include "defconstruct_vs30.inc"
#include "deferred_ssgi_ps30.inc"

BEGIN_VS_SHADER( DEFERRED_GI_UPLOAD, "" )
	BEGIN_SHADER_PARAMS
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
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
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableCulling( false );

			int iTexCoordSize = 4;
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, &iTexCoordSize, 0 );

			DECLARE_STATIC_VERTEX_SHADER( deferred_gi_upload_vs30 );
			SET_STATIC_VERTEX_SHADER( deferred_gi_upload_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_gi_upload_ps30 );
			SET_STATIC_PIXEL_SHADER( deferred_gi_upload_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( deferred_gi_upload_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( deferred_gi_upload_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_gi_upload_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( deferred_gi_upload_ps30 );
		}

		Draw();
	}
END_SHADER

BEGIN_VS_SHADER( DEFERRED_SSGI, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "0", "0=raymarch, 1=temporal, 2=atrous1, 3=atrous2, 4=fullres apply" )
		SHADER_PARAM( SCENETEX, SHADER_PARAM_TYPE_TEXTURE, "", "Optional scene color RT override (e.g. _rt_hl2rpm_scene_half) for PASS 0" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[PASS]->IsDefined() )
			params[PASS]->SetIntValue( 0 );
	}

	SHADER_INIT
	{
		if ( params[SCENETEX]->IsDefined() )
			LoadTexture( SCENETEX );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iPass = clamp( params[PASS]->GetIntValue(), 0, 4 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );

			if ( iPass == 4 )
			{
				pShaderShadow->EnableAlphaWrites( false );
				EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
				pShaderShadow->EnableSRGBWrite( true );

				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_defNormals
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defProjDepth
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // _rt_defAlbedo (HW sRGB->linear!)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // _rt_defMaterial
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true ); // _rt_hl2rpm_ssao
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER5, true ); // _rt_hl2rpm_depth_mip
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER6, true ); // denoised Quarter-Res SSGI
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );
			}
			else
			{
				pShaderShadow->EnableAlphaWrites( true );
				pShaderShadow->EnableBlending( false );
				pShaderShadow->EnableSRGBWrite( false );

				if ( iPass == 0 )
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_defNormals
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defProjDepth
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // _rt_hl2rpm_depth_mip
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // _rt_hl2rpm_scenecopy (Linear FP16 HDR)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER4, true ); // _rt_hl2rpm_sky_ibl
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER5, true ); // _rt_hl2rpm_ssgi_hist[prev]
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER6, true ); // _rt_defAlbedo (HW sRGB->linear!)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, true );
					pShaderShadow->EnableTexture( SHADER_SAMPLER7, true ); // _rt_hl2rpm_ssao
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
				}
				else if ( iPass == 1 )
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_hl2rpm_ssgi_raw
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_hl2rpm_ssgi_hist[prev]
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // _rt_hl2rpm_depth_mip
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // _rt_hl2rpm_ssgi_depth_prev
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
				}
				else
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // SSGI input (histCur or raw)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defNormals
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
					pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // _rt_hl2rpm_depth_mip
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
				}
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_ssgi_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( deferred_ssgi_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_ssgi_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( deferred_ssgi_ps30 );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );

			const giData_t &gi = GetDeferredExt()->GetGIData();
			const ssaoData_t &ao = GetDeferredExt()->GetSSAOData();
			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();

			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			ITexture *pSSAO = GetDeferredExt()->GetTexture_SSAO();
			const bool bAO = ao.bEnabled && pSSAO && !pSSAO->IsError() && ao.vecApply.w > 0.0f;

			if ( iPass == 0 )
			{
				BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Normals() );
				BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );
				if ( pDepthMip && !pDepthMip->IsError() )
					BindTexture( SHADER_SAMPLER2, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Depth() );

				ITexture *pSceneOverride = params[SCENETEX]->IsTexture() ? params[SCENETEX]->GetTextureValue() : NULL;
				ITexture *pScene = ( pSceneOverride && !pSceneOverride->IsError() ) ? pSceneOverride : GetDeferredExt()->GetTexture_SceneCopy();
				if ( pScene && !pScene->IsError() )
					BindTexture( SHADER_SAMPLER3, pScene );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );

				ITexture *pSkyIBL = GetDeferredExt()->GetTexture_SkyIBL();
				if ( pSkyIBL && !pSkyIBL->IsError() )
					BindTexture( SHADER_SAMPLER4, pSkyIBL );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_BLACK );

				ITexture *pHistPrev = GetDeferredExt()->GetTexture_SSGIHistPrev();
				if ( pHistPrev && !pHistPrev->IsError() )
					BindTexture( SHADER_SAMPLER5, pHistPrev );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_BLACK );

				BindTexture( SHADER_SAMPLER6, GetDeferredExt()->GetTexture_Albedo() );
				if ( bAO )
					BindTexture( SHADER_SAMPLER7, pSSAO );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER7, TEXTURE_WHITE );
			}
			else if ( iPass == 1 )
			{
				ITexture *pRaw = GetDeferredExt()->GetTexture_SSGIRaw();
				ITexture *pHistPrev = GetDeferredExt()->GetTexture_SSGIHistPrev();
				ITexture *pDepthPrev = GetDeferredExt()->GetTexture_SSGIDepthPrev();
				if ( pRaw && !pRaw->IsError() )
					BindTexture( SHADER_SAMPLER0, pRaw );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
				if ( pHistPrev && !pHistPrev->IsError() )
					BindTexture( SHADER_SAMPLER1, pHistPrev );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
				if ( pDepthMip && !pDepthMip->IsError() )
					BindTexture( SHADER_SAMPLER2, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Depth() );
				if ( pDepthPrev && !pDepthPrev->IsError() )
					BindTexture( SHADER_SAMPLER3, pDepthPrev );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );
			}
			else if ( iPass == 2 || iPass == 3 )
			{
				ITexture *pIn = ( iPass == 2 ) ? GetDeferredExt()->GetTexture_SSGIHistCur() : GetDeferredExt()->GetTexture_SSGIRaw();
				if ( pIn && !pIn->IsError() )
					BindTexture( SHADER_SAMPLER0, pIn );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
				BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Normals() );
				if ( pDepthMip && !pDepthMip->IsError() )
					BindTexture( SHADER_SAMPLER2, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Depth() );
			}
			else
			{
				BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Normals() );
				BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_Albedo() );
				BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_Material() );
				if ( bAO )
					BindTexture( SHADER_SAMPLER4, pSSAO );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_WHITE );
				if ( pDepthMip && !pDepthMip->IsError() )
					BindTexture( SHADER_SAMPLER5, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER5, GetDeferredExt()->GetTexture_Depth() );
				ITexture *pDen = GetDeferredExt()->GetTexture_SSGIDenoised();
				if ( pDen && !pDen->IsError() )
					BindTexture( SHADER_SAMPLER6, pDen );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER6, TEXTURE_BLACK );
			}

			const float *pFwd = GetDeferredExt()->GetForwardBase();
			const float c1[4] = { pFwd[0], pFwd[1], pFwd[2], bAO ? ao.vecApply.w : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, atlasInfo.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, gi.vecParams0.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, gi.vecParams1.Base(), 1, true );

			const float flQW = Max( floorf( atlasInfo.x * 0.5f ), 1.0f );
			const float flQH = Max( floorf( atlasInfo.y * 0.5f ), 1.0f );
			const float invQW = ( atlasInfo.x > 1.0f ) ? ( 1.0f / flQW ) : ( 1.0f / 320.0f );
			const float invQH = ( atlasInfo.y > 1.0f ) ? ( 1.0f / flQH ) : ( 1.0f / 180.0f );
			const float c5[4] = { invQW, invQH, gi.vecParams2.z, gi.vecParams2.w };
			pShaderAPI->SetPixelShaderConstant( 5, c5, 1, true );

			pShaderAPI->SetPixelShaderConstant( 6, GetDeferredExt()->GetMainViewToScreenTexBase(), 4, true );
			pShaderAPI->SetPixelShaderConstant( 10, gi.matPrevViewToScreenTex.Base(), 4, true );
			pShaderAPI->SetPixelShaderConstant( 14, gi.vecPrevCamPos.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 15, gi.vecPrevCamFwd.Base(), 1, true );

			// c16..c21: Precomputed Depth Pyramid Mip 1/2/3 scale/bias/clamp (frees 6 vec4 GPRs in PASS 0: r30 -> ~r22!)
			const float wH = atlasInfo.x;
			const float hH = atlasInfo.y;
			const float invAW = 1.0f / Max( atlasInfo.z, 1.0f );
			const float invAH = 1.0f / Max( atlasInfo.w, 1.0f );
			const float wE = Max( floorf( flQW * 0.5f ), 1.0f );
			const float hE = Max( floorf( flQH * 0.5f ), 1.0f );
			const float mip1SB[4]  = { wH * invAW, hH * invAH, 0.0f, 0.0f };
			const float mip2SB[4]  = { flQW * invAW, flQH * invAH, wH * invAW, 0.0f };
			const float mip3SB[4]  = { wE * invAW, hE * invAH, wH * invAW, flQH * invAH };
			const float mip1Lim[4] = { 0.5f * invAW, 0.5f * invAH, ( wH - 0.5f ) * invAW, ( hH - 0.5f ) * invAH };
			const float mip2Lim[4] = { ( wH + 0.5f ) * invAW, 0.5f * invAH, ( wH + flQW - 0.5f ) * invAW, ( flQH - 0.5f ) * invAH };
			const float mip3Lim[4] = { ( wH + 0.5f ) * invAW, ( flQH + 0.5f ) * invAH, ( wH + wE - 0.5f ) * invAW, ( flQH + hE - 0.5f ) * invAH };
			pShaderAPI->SetPixelShaderConstant( 16, mip1SB,  1, true );
			pShaderAPI->SetPixelShaderConstant( 17, mip2SB,  1, true );
			pShaderAPI->SetPixelShaderConstant( 18, mip3SB,  1, true );
			pShaderAPI->SetPixelShaderConstant( 19, mip1Lim, 1, true );
			pShaderAPI->SetPixelShaderConstant( 20, mip2Lim, 1, true );
			pShaderAPI->SetPixelShaderConstant( 21, mip3Lim, 1, true );
		}

		Draw();
	}
END_SHADER
