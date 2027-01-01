//========= HL2RPM ============================================================//
//
// Purpose: post-processing of the final frame (deferred_postfx.cpp in the client):
//          HL2RPM_LUM (hl2rpm_lum_ps30): eye adaptation metering,
//            $pass 0 frame -> blocks, 1 blocks -> average, 2 adapt ($prevtexture)
//          HL2RPM_BLOOM (hl2rpm_bloom_ps30): $pass 0 the frame's bright part ->
//            level 1, 1 downsample of level $level, 2 upsample of level $level
//            added onto the level above (additive blending)
//          HL2RPM_POSTFX (hl2rpm_postfx_ps30): the final combine
//          Per frame values come from IDeferredExt::GetPostFXData().
//          HL2RPM_LOWHEALTH (hl2rpm_lowhealth_ps30): the wounded view without the
//            suit (hl2rpm_vitals.cpp in the client), its values in material vars -
//            it runs without the deferred renderer too.
//
//=============================================================================//

#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "hl2rpm_lum_ps30.inc"
#include "hl2rpm_bloom_ps30.inc"
#include "hl2rpm_postfx_ps30.inc"
#include "hl2rpm_dof_ps30.inc"
#include "hl2rpm_lowhealth_ps30.inc"
#include "hl2rpm_hdrblit_ps30.inc"

extern void HL2RPM_GetFXAAParams( float out4[4] );
static ConVar r_deferred_upscale( "r_deferred_upscale", "1", FCVAR_ARCHIVE,
	"Scaling filter before tone mapping (0 bilinear, 1 bounded Catmull-Rom, 2 soft cubic, 3 integrated directional AA for scaled HDR + FXAA)", true, 0, true, 3 );

static void SetupPostShadowState( IShaderShadow *pShaderShadow, int nSamplers )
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

BEGIN_VS_SHADER( HL2RPM_LUM, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "0", "0 = frame -> blocks, 1 = blocks -> average, 2 = adapt" )
		SHADER_PARAM( PREVTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "adapted value of the last frame (pass 2)" )
		SHADER_PARAM( SCENETEX, SHADER_PARAM_TYPE_TEXTURE, "", "optional half-res scene texture override (pass 0)" )
		SHADER_PARAM( VOLTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "optional quarter-res blurred volumetrics (pass 0)" )
		SHADER_PARAM( FUSEVOL, SHADER_PARAM_TYPE_INTEGER, "0", "1 = fuse quarter-res volumetrics in pass 0" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
			LoadTexture( BASETEXTURE );
		if ( params[PREVTEXTURE]->IsDefined() )
			LoadTexture( PREVTEXTURE );
		if ( params[SCENETEX]->IsDefined() )
			LoadTexture( SCENETEX );
		if ( params[VOLTEXTURE]->IsDefined() )
			LoadTexture( VOLTEXTURE );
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
			// pass 0 optionally reads quarter-res volumetrics on s2; pass 2 reads G-buffer depth on s2
			SetupPostShadowState( pShaderShadow, ( iPass == 0 || iPass == 2 ) ? 3 : 2 );
			// The smallest and largest highlight ranges share the block
			// target with log luminance. All four FP16 components are live.
			if ( iPass == 0 )
				pShaderShadow->EnableAlphaWrites( true );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_lum_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( hl2rpm_lum_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const postfxData_t &data = GetDeferredExt()->GetPostFXData();
			const bool bIsHDR = ( iPass == 0 && data.vecHDR.x > 0.5f );
			const bool bFuseVol = bIsHDR && ( params[FUSEVOL]->GetIntValue() != 0 ) && params[VOLTEXTURE]->IsTexture();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_lum_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( IS_HDR, bIsHDR ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_VOL_BLEND, bFuseVol ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_lum_ps30 );

			if ( iPass == 0 )
			{
				if ( params[SCENETEX]->IsTexture() )
					BindTexture( SHADER_SAMPLER0, SCENETEX );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
			}
			else if ( params[BASETEXTURE]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, BASETEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

			if ( params[PREVTEXTURE]->IsTexture() )
				BindTexture( SHADER_SAMPLER1, PREVTEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );

			float c0[4];
			if ( iPass == 0 )
			{
				if ( bFuseVol )
					BindTexture( SHADER_SAMPLER2, VOLTEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );

				// one block of the frame in uv; z = 1 when reading linear FP16 HDR
				c0[0] = data.vecLumBlocks.x;
				c0[1] = data.vecLumBlocks.y;
				c0[2] = data.vecHDR.x;
				c0[3] = 0.0f;
			}
			else if ( iPass == 1 )
			{
				c0[0] = 1.0f / Max( 1.0f, data.vecLumBlocks.z );
				c0[1] = 1.0f / Max( 1.0f, data.vecLumBlocks.w );
				c0[2] = data.vecLumBlocks.z;
				c0[3] = data.vecLumBlocks.w;
				const float meter[4] = { data.vecLevelTexel[0].z, data.vecExposure.x, data.vecExposure.y, data.vecExposure.w };
				pShaderAPI->SetPixelShaderConstant( 1, meter, 1, true );
			}
			else
			{
				c0[0] = data.vecAdapt.x;
				c0[1] = data.vecAdapt.y;
				c0[2] = data.vecAdapt.z;
				c0[3] = data.vecAdapt.w;

				// the sun: its place (uv), uv per radian around it (y; x from the aspect) - 0 = none
				ITexture *pDepth = GetDeferredExt()->GetTexture_Depth();
				if ( pDepth )
					BindTexture( SHADER_SAMPLER2, pDepth );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );
				const float c1[4] = { data.vecFlare.x, data.vecFlare.y, pDepth ? data.vecGlare.w : 0.0f, Max( data.vecTint.w, 0.1f ) };
				pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );
			}
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
		}

		Draw();
	}
END_SHADER

BEGIN_VS_SHADER( HL2RPM_BLOOM, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "0", "0 = the frame's bright part, 1 = downsample, 2 = upsample (added)" )
		SHADER_PARAM( LEVEL, SHADER_PARAM_TYPE_INTEGER, "0", "level read (pass 1, 2)" )
		SHADER_PARAM( LUMTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "adapted log luminance (pass 0)" )
		SHADER_PARAM( SCENETEX, SHADER_PARAM_TYPE_TEXTURE, "", "optional half-res scene texture override (pass 0)" )
		SHADER_PARAM( VOLTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "optional quarter-res blurred volumetrics (pass 0)" )
		SHADER_PARAM( FUSEVOL, SHADER_PARAM_TYPE_INTEGER, "0", "1 = fuse quarter-res volumetrics in pass 0" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
			LoadTexture( BASETEXTURE );
		if ( params[LUMTEXTURE]->IsDefined() )
			LoadTexture( LUMTEXTURE );
		if ( params[SCENETEX]->IsDefined() )
			LoadTexture( SCENETEX );
		if ( params[VOLTEXTURE]->IsDefined() )
			LoadTexture( VOLTEXTURE );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iPass = clamp( params[PASS]->GetIntValue(), 0, 2 );
		const int iLevel = clamp( ( iPass == 0 ) ? 0 : params[LEVEL]->GetIntValue(), 0, POSTFX_LEVELS - 1 );

		SHADOW_STATE
		{
			SetupPostShadowState( pShaderShadow, ( iPass == 0 ) ? 3 : 2 );
			if ( iPass == 2 )
			{
				EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
			}

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_bloom_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( hl2rpm_bloom_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const postfxData_t &data = GetDeferredExt()->GetPostFXData();
			const bool bIsHDR = ( iPass == 0 && data.vecHDR.x > 0.5f );
			const bool bFuseVol = bIsHDR && ( params[FUSEVOL]->GetIntValue() != 0 ) && params[VOLTEXTURE]->IsTexture();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_bloom_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( IS_HDR, bIsHDR ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_VOL_BLEND, bFuseVol ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_bloom_ps30 );

			if ( iPass == 0 )
			{
				if ( params[SCENETEX]->IsTexture() )
					BindTexture( SHADER_SAMPLER0, SCENETEX );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
			}
			else if ( params[BASETEXTURE]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, BASETEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_BLACK );

			if ( params[LUMTEXTURE]->IsTexture() )
				BindTexture( SHADER_SAMPLER1, LUMTEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );

			if ( iPass == 0 )
			{
				if ( bFuseVol )
					BindTexture( SHADER_SAMPLER2, VOLTEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );
			}

			const Vector4D &texel = data.vecLevelTexel[ iLevel ];
			const float c0[4] = { texel.x, texel.y, texel.z, data.vecHDR.z };
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, data.vecLevelRect[ iLevel ].Base(), 1, true );
			const float c2[4] = { data.vecBloom.z, data.vecBloom.w, texel.w, data.vecHDR.x };
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, data.vecExposure.Base(), 1, true );
		}

		Draw();
	}
END_SHADER

BEGIN_VS_SHADER( HL2RPM_POSTFX, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( BLOOMTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "bloom (level 1)" )
		SHADER_PARAM( LUMTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "adapted log luminance" )
		SHADER_PARAM( DIRTTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "lens dirt" )
		SHADER_PARAM( VOLTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "optional quarter-res blurred volumetrics" )
		SHADER_PARAM( FUSEVOL, SHADER_PARAM_TYPE_INTEGER, "0", "1 = fused bilateral upsample, 2 = depth in alpha" )
		SHADER_PARAM( GRADE_SHADOW, SHADER_PARAM_TYPE_VEC4, "[1 1 1 0]", "3-way weather/skybox shadow RGB tint, W lift" )
		SHADER_PARAM( GRADE_MID, SHADER_PARAM_TYPE_VEC4, "[1 1 1 0]", "3-way weather/skybox midtone RGB tint, W selective vibrance" )
		SHADER_PARAM( GRADE_HIGH, SHADER_PARAM_TYPE_VEC4, "[1 1 1 1]", "3-way weather/skybox highlight RGB tint, W linear pivot contrast" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[BLOOMTEXTURE]->IsDefined() )
			LoadTexture( BLOOMTEXTURE );
		if ( params[LUMTEXTURE]->IsDefined() )
			LoadTexture( LUMTEXTURE );
		if ( params[DIRTTEXTURE]->IsDefined() )
			LoadTexture( DIRTTEXTURE );
		if ( params[VOLTEXTURE]->IsDefined() )
			LoadTexture( VOLTEXTURE );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		SHADOW_STATE
		{
			SetupPostShadowState( pShaderShadow, 11 );
			// Pack perceptual Rec.601 sRGB luma into alpha for post-tonemap FXAA 3.11
			pShaderShadow->EnableAlphaWrites( true );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_postfx_ps30 );
			SET_STATIC_PIXEL_SHADER( hl2rpm_postfx_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const postfxData_t &data = GetDeferredExt()->GetPostFXData();

			// Optional screen-space dermal scatter (off by default: lighting passes already run
			// pre-albedo Penner skin SSS without blurring facial pores, eyebrows, stubble, or eyes).
			static ConVar r_deferred_skin_sss( "r_deferred_skin_sss", "0.0", FCVAR_NONE,
				"Optional extra post-albedo screen-space skin softening (0 = off / sharp Penner SSS default)", true, 0.0f, true, 2.0f );
			ITexture *pDepth = GetDeferredExt()->GetTexture_Depth();
			ITexture *pNormals = GetDeferredExt()->GetTexture_Normals();
			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepth = ( pDepth && !pDepth->IsError() );
			const bool bHaveDepthMip = ( pDepthMip && !pDepthMip->IsError() );
			const bool bSkinSSS = ( bHaveDepth && pNormals && !pNormals->IsError() && r_deferred_skin_sss.GetFloat() > 0.001f );
			const int iTonemapMode = clamp( (int)( data.vecHDR.y + 0.5f ), 0, 4 );
			const bool bOpticalFX = ( data.vecLens.z > 0.0001f ) || ( data.vecFlare.z > 0.0001f )
				|| ( ( data.vecGlare.x + data.vecGlare.y + data.vecGlare.z ) > 0.0005f );
			const bool bIsHDR = ( data.vecHDR.x > 0.5f );
			const bool bFuseVol = bIsHDR && bHaveDepth && ( params[FUSEVOL]->GetIntValue() != 0 ) && params[VOLTEXTURE]->IsTexture();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			// Read the queued color state on the render thread, just as
			// engine_post does. No main-thread copy of animated LUT weights.
			ShaderColorCorrectionInfo_t cc = {};
			if ( bIsHDR )
				pShaderAPI->GetCurrentColorCorrection( &cc );
			const int maps = cc.m_bIsEnabled ? clamp( cc.m_nLookupCount, 0, 3 ) : 0;
			if ( maps )
			{
				const float weights[4] = { cc.m_flDefaultWeight, cc.m_pLookupWeights[0],
					cc.m_pLookupWeights[1], cc.m_pLookupWeights[2] };
				pShaderAPI->SetPixelShaderConstant( 18, weights, 1, true );
				for ( int i = 0; i < maps; ++i )
					pShaderAPI->BindStandardTexture( (Sampler_t)( SHADER_SAMPLER8 + i ),
						(StandardTextureId_t)( TEXTURE_COLOR_CORRECTION_VOLUME_0 + i ) );
			}
			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_postfx_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( TONEMAP_MODE, iTonemapMode );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( SKIN_SSS, bSkinSSS ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( OPTICAL_FX, bOpticalFX ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( IS_HDR, bIsHDR ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_VOL_BLEND, bFuseVol ? ( bHaveDepthMip && params[FUSEVOL]->GetIntValue() == 2 ? 2 : 1 ) : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( MAP_LOOKUPS, maps );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_postfx_ps30 );

			pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
			if ( params[BLOOMTEXTURE]->IsTexture() && data.vecBloom.x + data.vecBloom.y > 0.0f )
				BindTexture( SHADER_SAMPLER1, BLOOMTEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_BLACK );
			if ( params[LUMTEXTURE]->IsTexture() )
				BindTexture( SHADER_SAMPLER2, LUMTEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );
			if ( params[DIRTTEXTURE]->IsTexture() )
				BindTexture( SHADER_SAMPLER3, DIRTTEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );

			if ( bSkinSSS || bFuseVol )
				BindTexture( SHADER_SAMPLER4, pDepth );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_BLACK );

			if ( bSkinSSS )
				BindTexture( SHADER_SAMPLER5, pNormals );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_BLACK );

			if ( bFuseVol )
			{
				BindTexture( SHADER_SAMPLER6, VOLTEXTURE );
				BindTexture( SHADER_SAMPLER7, bHaveDepthMip ? pDepthMip : pDepth );
			}
			else
			{
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER6, TEXTURE_BLACK );
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER7, TEXTURE_BLACK );
			}

			const float c0[4] = { data.vecFrameTexel.x, data.vecFrameTexel.y, data.vecFrameToBloom.x, data.vecFrameToBloom.y };
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, data.vecExposure.Base(), 1, true );
			const float c2[4] = { data.vecBloom.x, data.vecBloom.y, data.vecLevelRect[1].z, data.vecLevelRect[1].w };
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, data.vecGrade.Base(), 1, true );
			// Defer film grain to the post-tonemap FXAA/CAS pass when it will run (data.vecHDR.w > 0.5)
			const float c4[4] = { data.vecLens.x, ( data.vecHDR.w > 0.5f ) ? 0.0f : data.vecLens.y, data.vecLens.z, data.vecLens.w };
			pShaderAPI->SetPixelShaderConstant( 4, c4, 1, true );
			pShaderAPI->SetPixelShaderConstant( 5, data.vecTint.Base(), 1, true );
			const float c6[4] = { data.vecFrameToBloom.z, data.vecFrameToBloom.w, data.vecFrameTexel.z, data.vecFrameTexel.w };
			pShaderAPI->SetPixelShaderConstant( 6, c6, 1, true );
			pShaderAPI->SetPixelShaderConstant( 7, data.vecFlare.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 8, data.vecGlare.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 9, data.vecHDR.Base(), 1, true );
			const float flInvAspect = 1.0f / Max( data.vecTint.w, 0.25f );
			const bool bUpscale = bIsHDR && data.vecFrameTexel.z * data.vecFrameTexel.x > 1.001f
				&& data.vecFrameTexel.w * data.vecFrameTexel.y > 1.001f;
			const float c10[4] = { bSkinSSS ? r_deferred_skin_sss.GetFloat() : 0.0f, flInvAspect,
				( data.vecHDR.w < -0.5f && data.vecHDR.w > -1.5f ) ? 3.0f :
					( bUpscale ? ( r_deferred_upscale.GetInt() == 3 ? 1.0f : (float)r_deferred_upscale.GetInt() ) : 0.0f ), data.vecLevelTexel[1].w };
			pShaderAPI->SetPixelShaderConstant( 10, c10, 1, true );

			if ( bFuseVol )
			{
				const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
				const bool bUseMip = bHaveDepthMip && ( atlasInfo.z > 4.0f ) && ( atlasInfo.x > 2.0f ) && ( atlasInfo.y > 2.0f );
				const float wH = atlasInfo.x;
				const float hH = atlasInfo.y;
				const float wQ = bUseMip ? Max( 1.0f, floorf( wH * 0.5f ) ) : 320.0f;
				const float hQ = bUseMip ? Max( 1.0f, floorf( hH * 0.5f ) ) : 180.0f;
				const float c11[4] = { 1.0f / wQ, 1.0f / hQ, wQ, hQ };
				pShaderAPI->SetPixelShaderConstant( 11, c11, 1, true );
				if ( bUseMip )
				{
					const float invAW = 1.0f / Max( atlasInfo.z, 1.0f );
					const float invAH = 1.0f / Max( atlasInfo.w, 1.0f );
					const float c12[4] = { wQ * invAW, hQ * invAH, wH * invAW, 0.0f };
					const float c13[4] = { ( wH + 0.5f ) * invAW, 0.5f * invAH, ( wH + wQ - 0.5f ) * invAW, ( hQ - 0.5f ) * invAH };
					pShaderAPI->SetPixelShaderConstant( 12, c12, 1, true );
					pShaderAPI->SetPixelShaderConstant( 13, c13, 1, true );
				}
				else
				{
					const float c12[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
					const float c13[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
					pShaderAPI->SetPixelShaderConstant( 12, c12, 1, true );
					pShaderAPI->SetPixelShaderConstant( 13, c13, 1, true );
				}
			}

			float c14[4] = { 1.0f, 1.0f, 1.0f, 0.0f };
			float c15[4] = { 1.0f, 1.0f, 1.0f, 0.0f };
			float c16[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			if ( params[GRADE_SHADOW]->IsDefined() )
				params[GRADE_SHADOW]->GetVecValue( c14, 4 );
			if ( params[GRADE_MID]->IsDefined() )
				params[GRADE_MID]->GetVecValue( c15, 4 );
			if ( params[GRADE_HIGH]->IsDefined() )
				params[GRADE_HIGH]->GetVecValue( c16, 4 );
			pShaderAPI->SetPixelShaderConstant( 14, c14, 1, true );
			pShaderAPI->SetPixelShaderConstant( 15, c15, 1, true );
			pShaderAPI->SetPixelShaderConstant( 16, c16, 1, true );
			if ( data.vecHDR.w < -0.5f && data.vecHDR.w > -1.5f )
			{
				float resolve[4];
				HL2RPM_GetFXAAParams( resolve );
				pShaderAPI->SetPixelShaderConstant( 17, resolve, 1, true );
			}
		}

		Draw();
	}
END_SHADER

BEGIN_VS_SHADER( HL2RPM_DOF, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "0", "0 = single, 1 = prefilter, 2 = disk, 3 = resolve" )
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
		const int iPass = params[PASS]->GetIntValue();
		SHADOW_STATE
		{
			SetupPostShadowState( pShaderShadow, iPass == 3 ? 3 : 2 );
			pShaderShadow->EnableAlphaWrites( iPass == 1 || iPass == 2 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_dof_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( hl2rpm_dof_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const postfxData_t &data = GetDeferredExt()->GetPostFXData();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_dof_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_dof_ps30 );

			pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );
			if ( iPass == 3 )
				BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_SSRBlur() );

			const float c0[4] = { data.vecFrameTexel.x, data.vecFrameTexel.y, data.vecFrameTexel.z, data.vecFrameTexel.w };
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, data.vecDoF.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, data.vecLens.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 3, data.vecLevelTexel[0].Base(), 1, true );
		}

		Draw();
	}
END_SHADER

BEGIN_VS_SHADER( HL2RPM_LOWHEALTH, "" )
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
			SetupPostShadowState( pShaderShadow, ( iPass == 0 ) ? 1 : 3 );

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

BEGIN_VS_SHADER( HL2RPM_HDRBLIT, "" )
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
			pShaderShadow->EnableSRGBWrite( true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_hdrblit_ps30 );
			SET_STATIC_PIXEL_SHADER( hl2rpm_hdrblit_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_hdrblit_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_hdrblit_ps30 );

			pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
		}

		Draw();
	}
END_SHADER
