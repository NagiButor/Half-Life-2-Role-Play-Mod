//========= HL2RPM (Phase 6) ==================================================//
//
// Purpose: HL2RPM_SMAA - True 3-Pass SMAA 1x High + Edge-Protected AMD CAS
//            $pass 0 = Hybrid color edge detection (discards non-edges for stencil)
//            $pass 1 = Blending weight calculation (AreaTex + SearchTex LUTs)
//            $pass 2 = Neighborhood blending + non-edge CAS + TPDF dither + grain
//
//=============================================================================//

#include "deferred_includes.h"
#include "materialsystem/deferred_coverage.h"

#include "defconstruct_vs30.inc"
#include "hl2rpm_smaa_vs30.inc"
#include "hl2rpm_smaa_ps30.inc"
#include "hl2rpm_taa_ps30.inc"

static ConVar r_deferred_smaa_threshold( "r_deferred_smaa_threshold", "0.06", FCVAR_ARCHIVE,
	"SMAA 1x color edge detection threshold (lower = more edges smoothed; 0.05 ultra, 0.06 high+, 0.08 high, 0.10 medium)", true, 0.03f, true, 0.25f );
static ConVar r_deferred_smaa_depth_threshold( "r_deferred_smaa_depth_threshold", "0.035", FCVAR_ARCHIVE,
	"SMAA 1x relative G-Buffer depth discontinuity threshold for unbroken geometric silhouettes (0 = color-only)", true, 0.0f, true, 0.25f );
static ConVar r_deferred_smaa_debug( "r_deferred_smaa_debug", "0", 0,
	"SMAA 1x debug overlay in pass 2 (0 = off, 1 = visualize blending weights RGBA)" );

BEGIN_VS_SHADER( HL2RPM_SMAA, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "0", "0 = edge detect, 1 = blend weights, 2 = neighborhood blend + CAS" )
		SHADER_PARAM( EDGETEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "SMAA RG edge texture" )
		SHADER_PARAM( BLENDTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "SMAA RGBA blending weight texture" )
		SHADER_PARAM( AREATEXTURE, SHADER_PARAM_TYPE_TEXTURE, "deferred/smaa_area", "SMAA 160x560 DX9 area LUT" )
		SHADER_PARAM( SEARCHTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "deferred/smaa_search", "SMAA 66x33 search LUT" )
		SHADER_PARAM( SHARPEN, SHADER_PARAM_TYPE_FLOAT, "-1.0", "Optional CAS sharpen override (< 0 uses r_hl2rpm_sharpen)" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[PASS]->IsDefined() )
			params[PASS]->SetIntValue( 0 );
		if ( !params[SHARPEN]->IsDefined() )
			params[SHARPEN]->SetFloatValue( -1.0f );
		// Do NOT set MATERIAL_VAR2_NEEDS_FULL_FRAME_BUFFER_TEXTURE: caller binds pSrc via
		// SetFrameBufferCopyTexture(pSrc, 0) (matches HL2RPM_FXAA/HL2RPM_POSTFX) and setting
		// the flag triggers spurious 1080p RT copies while cleared pEdges/pBlend are active.
	}

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
			LoadTexture( BASETEXTURE );
		if ( params[EDGETEXTURE]->IsDefined() )
			LoadTexture( EDGETEXTURE );
		if ( params[BLENDTEXTURE]->IsDefined() )
			LoadTexture( BLENDTEXTURE );
		if ( params[AREATEXTURE]->IsDefined() )
			LoadTexture( AREATEXTURE );
		if ( params[SEARCHTEXTURE]->IsDefined() )
			LoadTexture( SEARCHTEXTURE );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iPass = clamp( params[PASS]->GetIntValue(), 0, 2 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			// Pass 1 MUST write alpha (weights.a encodes right-edge blend weight); Pass 0 writes RG + alpha 1.
			pShaderShadow->EnableAlphaWrites( iPass != 2 );
			pShaderShadow->EnableSRGBWrite( false );

			const int nSamplers = ( iPass == 1 ) ? 3 : 2;
			for ( int i = 0; i < nSamplers; i++ )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + i ), true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + i ), false );
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( hl2rpm_smaa_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( PASS, iPass );
			SET_STATIC_VERTEX_SHADER( hl2rpm_smaa_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_smaa_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( hl2rpm_smaa_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( hl2rpm_smaa_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( hl2rpm_smaa_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_smaa_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_smaa_ps30 );

			int w = 1, h = 1;
			bool bUseDepthEdges = false;
			if ( iPass == 0 )
			{
				if ( params[BASETEXTURE]->IsTexture() && !params[BASETEXTURE]->GetTextureValue()->IsError() )
				{
					ITexture *pTex = params[BASETEXTURE]->GetTextureValue();
					w = Max( pTex->GetActualWidth(), 1 );
					h = Max( pTex->GetActualHeight(), 1 );
					BindTexture( SHADER_SAMPLER0, BASETEXTURE );
				}
				else
				{
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
					pShaderAPI->GetStandardTextureDimensions( &w, &h, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
				}

				ITexture *pDepth = GetDeferredExt()->GetTexture_Depth();
				if ( pDepth && !pDepth->IsError()
					&& pDepth->GetActualWidth() == w && pDepth->GetActualHeight() == h
					&& r_deferred_smaa_depth_threshold.GetFloat() > 0.0001f )
				{
					BindTexture( SHADER_SAMPLER1, pDepth );
					bUseDepthEdges = true;
				}
				else
				{
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
				}
			}
			else if ( iPass == 1 )
			{
				if ( params[EDGETEXTURE]->IsTexture() && !params[EDGETEXTURE]->GetTextureValue()->IsError() )
				{
					ITexture *pTex = params[EDGETEXTURE]->GetTextureValue();
					w = Max( pTex->GetActualWidth(), 1 );
					h = Max( pTex->GetActualHeight(), 1 );
					BindTexture( SHADER_SAMPLER0, EDGETEXTURE );
				}
				else
				{
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
					pShaderAPI->GetBackBufferDimensions( w, h );
				}

				if ( params[AREATEXTURE]->IsTexture() && !params[AREATEXTURE]->GetTextureValue()->IsError() )
					BindTexture( SHADER_SAMPLER1, AREATEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );

				if ( params[SEARCHTEXTURE]->IsTexture() && !params[SEARCHTEXTURE]->GetTextureValue()->IsError() )
					BindTexture( SHADER_SAMPLER2, SEARCHTEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );
			}
			else
			{
				if ( params[BASETEXTURE]->IsTexture() && !params[BASETEXTURE]->GetTextureValue()->IsError() )
				{
					ITexture *pTex = params[BASETEXTURE]->GetTextureValue();
					w = Max( pTex->GetActualWidth(), 1 );
					h = Max( pTex->GetActualHeight(), 1 );
					BindTexture( SHADER_SAMPLER0, BASETEXTURE );
				}
				else
				{
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
					pShaderAPI->GetStandardTextureDimensions( &w, &h, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
				}

				if ( params[BLENDTEXTURE]->IsTexture() && !params[BLENDTEXTURE]->GetTextureValue()->IsError() )
					BindTexture( SHADER_SAMPLER1, BLENDTEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
			}

			w = Max( w, 1 );
			h = Max( h, 1 );
			const float flMetrics[4] = { 1.0f / (float)w, 1.0f / (float)h, (float)w, (float)h };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, flMetrics, 1, true );
			pShaderAPI->SetPixelShaderConstant( 0, flMetrics, 1, true );

			static ConVarRef r_hl2rpm_post( "r_hl2rpm_post" );
			const bool bPostActive = !r_hl2rpm_post.IsValid() || r_hl2rpm_post.GetBool();
			const postfxData_t &post = GetDeferredExt()->GetPostFXData();
			const bool bPostValid = bPostActive && ( post.vecHDR.w > 0.5f );
			const float flSharpenParm = params[SHARPEN]->GetFloatValue();
			const float flSharpen = ( flSharpenParm >= 0.0f ) ? clamp( flSharpenParm, 0.0f, 1.0f ) : ( bPostValid ? post.vecGrade.w : 0.0f );
			const float flGrain = bPostValid ? post.vecLens.y : 0.0f;
			const float flParamX = ( iPass == 0 ) ? ( bUseDepthEdges ? r_deferred_smaa_depth_threshold.GetFloat() : 0.0f ) : flSharpen;
			const float flParamW = ( iPass == 2 ) ? ( r_deferred_smaa_debug.GetBool() ? 1.0f : 0.0f ) : r_deferred_smaa_threshold.GetFloat();
			const float flParams[4] = { flParamX, flGrain, post.vecLens.w, flParamW };
			pShaderAPI->SetPixelShaderConstant( 1, flParams, 1, true );
		}

		Draw();
	}
END_SHADER

//=============================================================================
// HL2RPM_TAA: Linear FP16 HDR Temporal Anti-Aliasing (hl2rpm_taa_ps30)
//   $pass 0 = Depth-dilated unjittered velocity + 5-tap Catmull-Rom +
//             disocclusion check + Karis-weighted YCoCg variance clipping
//   $pass 1 = Exact R32F linear depth copy for next-frame disocclusion check
//=============================================================================
BEGIN_VS_SHADER( HL2RPM_TAA, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "0", "0 = TAA resolve, 1 = depth history copy" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[PASS]->IsDefined() )
			params[PASS]->SetIntValue( 0 );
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
		const int iPass = clamp( params[PASS]->GetIntValue(), 0, 1 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableSRGBWrite( false );

			if ( iPass == 0 )
				DefaultFog(); // Same dest-alpha range as LIGHTING_GLOBAL.
			const int nSamplers = ( iPass == 0 ) ? 6 : 1;
			for ( int i = 0; i < nSamplers; i++ )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + i ), true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + i ), false );
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_taa_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( hl2rpm_taa_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_taa_ps30 );
			static ConVarRef aaMode( "r_deferred_aa", true );
			const bool alphaDepth = iPass == 0 && !GetDeferredExt()->GetTexture_TAADepthPrev();
			const bool compact = iPass == 0 && aaMode.IsValid() && aaMode.GetInt() == 4;
			int reproject = 0;
			if ( compact )
			{
				const taaData_t &data = GetDeferredExt()->GetTAAData();
				if ( !alphaDepth || data.matPrevW2S[2][0] < 0.5f )
					reproject = data.vecPrevCamFwd.w > 0.5f ? 2 : 1;
			}
			SET_DYNAMIC_PIXEL_SHADER_COMBO( COMPACT, compact );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( REPROJECT, reproject );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( DEPTH_ALPHA, alphaDepth );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_taa_ps30 );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );

			if ( iPass == 1 )
			{
				ITexture *pDepth = GetDeferredExt()->GetTexture_Depth();
				if ( pDepth && !pDepth->IsError() )
					BindTexture( SHADER_SAMPLER0, pDepth );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );
			}
			else
			{
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );

				ITexture *pHistPrev = GetDeferredExt()->GetTexture_TAAHistPrev();
				if ( pHistPrev && !pHistPrev->IsError() )
					BindTexture( SHADER_SAMPLER1, pHistPrev );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );

				ITexture *pDepth = GetDeferredExt()->GetTexture_Depth();
				if ( pDepth && !pDepth->IsError() )
					BindTexture( SHADER_SAMPLER2, pDepth );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );

				ITexture *pDepthPrev = GetDeferredExt()->GetTexture_TAADepthPrev();
				if ( pDepthPrev && !pDepthPrev->IsError() )
					BindTexture( SHADER_SAMPLER3, pDepthPrev );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );

				ITexture *pNormals = GetDeferredExt()->GetTexture_Normals();
				if ( pNormals && !pNormals->IsError() )
					BindTexture( SHADER_SAMPLER4, pNormals );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_BLACK );

				const taaData_t &taa = GetDeferredExt()->GetTAAData();
				ITexture *motion = GetDeferredExt()->GetTexture_Specular();
				if ( taa.matPrevW2S[2][0] > 0.5f && motion && !motion->IsError() )
					BindTexture( SHADER_SAMPLER5, motion );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_BLACK );
				CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );
				pShaderAPI->SetPixelShaderConstant( 1, taa.matCurW2S.Base(), 4, true );
				pShaderAPI->SetPixelShaderConstant( 5, taa.matPrevW2S.Base(), 4, true );
				pShaderAPI->SetPixelShaderConstant( 9, taa.vecPrevCamPos.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 10, taa.vecPrevCamFwd.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 11, taa.vecParams0.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 12, taa.vecParams1.Base(), 1, true );
				const float size[4] = {
					floorf( 1.0f / taa.vecParams1.x + 0.5f ), floorf( 1.0f / taa.vecParams1.y + 0.5f ),
					floorf( 1.0f / taa.matCurW2S[2][0] + 0.5f ), floorf( 1.0f / taa.matCurW2S[2][1] + 0.5f ) };
				pShaderAPI->SetPixelShaderConstant( 13, size, 1, true );
				if ( alphaDepth )
				{
					const float nearZ = GetDeferredExt()->GetZDistNear();
					const float farZ = Max( GetDeferredExt()->GetZDistFar(), nearZ + 1.0f );
					const weatherData_t &weather = GetDeferredExt()->GetWeatherData();
					const float projection[4] = { farZ / ( farZ - nearZ ), nearZ,
						weather.bEnabled ? weather.vecDebug.y : 0.0f, 0 };
					pShaderAPI->SetPixelShaderConstant( 15, projection, 1, true );
					// c12 contains the TAA sampling grid. Keep standard fog constants separate.
					pShaderAPI->SetPixelShaderFogParams( 16 );
				}
				if ( compact && reproject == 0 )
				{
					const Vector lo = pShaderAPI->GetVectorRenderingParameter( VECTOR_RENDERPARM_MOTION_MIN );
					const Vector hi = pShaderAPI->GetVectorRenderingParameter( VECTOR_RENDERPARM_MOTION_MAX );
					const float bounds[4] = { lo.x, lo.y, hi.x, hi.y };
					const float empty[4] = { 1, 1, -1, -1 };
					pShaderAPI->SetPixelShaderConstant( 14, hi.z > 0.5f ? bounds : empty, 1, true );
				}
			}
		}

		Draw();
	}
END_SHADER
