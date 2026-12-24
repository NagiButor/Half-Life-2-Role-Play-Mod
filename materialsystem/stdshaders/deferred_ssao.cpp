//========= HL2RPM ============================================================//
//
// Purpose: DEFERRED_SSAO (deferred_ssao_ps30): half resolution ambient occlusion
//          from the G-buffer, and DEFERRED_SSAOBLUR (deferred_ssaoblur_ps30):
//          its depth-aware separable blur ($direction 0 = horizontal: AO -> blur
//          target, 1 = vertical: blur target -> AO).
//          DEFERRED_SKYVIS (deferred_skyvis_ps30): the sky visibility map
//          DEFERRED_SSAO reads, made from the raw depth of the rain occlusion
//          map ($basetexture) whenever that is rendered.
//
//=============================================================================//

#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "deferred_ssao_ps30.inc"
#include "deferred_ssaoblur_ps30.inc"
#include "meridian_ground_vs30.inc"
#include "meridian_ground_ps30.inc"
#include "deferred_skyvis_ps30.inc"

// HL2RPM: sky visibility (see deferred_skyvis_ps30)
static ConVar r_deferred_skyvis_taps( "r_deferred_skyvis_taps", "0", FCVAR_ARCHIVE,
	"Sky disk samples (0 auto, 32..128 in steps of four), on the next rain map refresh", true, 0, true, 128 );
static ConVar r_deferred_skyvis_area( "r_deferred_skyvis_area", "128", 0,
	"Sky visibility: radius of the area around a point that decides how much sky it sees (units)", true, 32.0f, true, 512.0f );
static ConVar r_deferred_skyvis_cover( "r_deferred_skyvis_cover", "24", 0,
	"Sky visibility: what is less than this high above a point doesn't hide the sky (units; fully hidden 16 units higher)", true, 0.0f, true, 256.0f );
// (2.5: the foot of a wall - half of the area or a bit more covered by it and what stands
// behind it - keeps nearly all of the sky light; the shade there must look like the rest of
// the shade, only what is really under a roof darkens)
// (in the open: only nearly enclosed spots - a narrow slot between tall walls - lose sky light;
// the foot of every wall and curb darkened into a soft band that read as a second shadow)
static ConVar r_deferred_skyvis_debug( "r_deferred_skyvis_debug", "0", FCVAR_CHEAT,
	"Sky visibility: 1 = open part around points in the open, 2 = under a cover, 3 = how covered (shown by r_csm_pcss 6)", true, 0.0f, true, 3.0f );
static ConVar r_deferred_skyvis_open_outdoor( "r_deferred_skyvis_open_outdoor", "8", 0,
	"Sky visibility of points in the open: open part of the area -> sky light (scale, clamped to 1)", true, 1.0f, true, 16.0f );
static ConVar r_deferred_skyvis_open( "r_deferred_skyvis_open", "2.5", 0,
	"Sky visibility under a cover: open part of the area -> sky light (scale, clamped to 1)", true, 1.0f, true, 4.0f );

// the rain occlusion map's depth range (units): its depth bias is 2 texels in depth units
static float GetRainMapDepthRange( const weatherData_t &w )
{
	return ( w.vecRainMapParams.x > 1e-9f ) ? ( 2.0f * w.vecRainMapParams.z / w.vecRainMapParams.x ) : 14000.0f;
}

BEGIN_VS_SHADER( DEFERRED_SSAO, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SKYVISMAP, SHADER_PARAM_TYPE_TEXTURE, "", "sky visibility map (DEFERRED_SKYVIS)" )
		SHADER_PARAM( RAINDEPTH, SHADER_PARAM_TYPE_TEXTURE, "", "raw top-down depth of the rain occlusion map" )
		SHADER_PARAM( SKYVISMAPWIDE, SHADER_PARAM_TYPE_TEXTURE, "", "sky visibility map with the wide disk (DEFERRED_SKYVIS)" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[SKYVISMAP]->IsDefined() )
			LoadTexture( SKYVISMAP );
		if ( params[RAINDEPTH]->IsDefined() )
			LoadTexture( RAINDEPTH );
		if ( params[SKYVISMAPWIDE]->IsDefined() )
			LoadTexture( SKYVISMAPWIDE );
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
			// HL2RPM: write packed depth into B/A channels so deferred_ssaoblur reads depth without full-res sDepth fetches
			pShaderShadow->EnableAlphaWrites( true );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_defProjDepth (center exact depth)
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defNormals
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // sky visibility map
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // raw top-down depth of the rain map
			pShaderShadow->EnableTexture( SHADER_SAMPLER4, true ); // sky visibility map, wide disk
			pShaderShadow->EnableTexture( SHADER_SAMPLER5, true ); // _rt_hl2rpm_depth_mip (Depth Pyramid for GTAO!)

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_ssao_ps30 );
			SET_STATIC_PIXEL_SHADER( deferred_ssao_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const ssaoData_t &data = GetDeferredExt()->GetSSAOData();
			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const bool bMaps = params[SKYVISMAP]->IsTexture() && params[RAINDEPTH]->IsTexture() && params[SKYVISMAPWIDE]->IsTexture();
			const bool bSkyVis = w.bEnabled && w.bRainMapValid && bMaps && data.vecApply.x > 0.5f;

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_ssao_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_SKYVIS, bSkyVis ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( deferred_ssao_ps30 );

			BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Depth() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Normals() );
			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepthMip = ( pDepthMip && !pDepthMip->IsError() );
			if ( bHaveDepthMip )
				BindTexture( SHADER_SAMPLER5, pDepthMip );
			else
				BindTexture( SHADER_SAMPLER5, GetDeferredExt()->GetTexture_Depth() );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			CommitBaseDeferredConstants_Origin( pShaderAPI, 2 );

			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
			pShaderAPI->SetPixelShaderConstant( 0, data.vecParams0.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, data.vecParams1.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 8, atlasInfo.Base(), 1, true );

			// c9..c14: Precomputed Depth Pyramid Mip 1/2/3 scale/bias/clamp (frees GPRs + adds L2-friendly Mip 3 for wide GTAO!)
			const bool bUseMip = bHaveDepthMip && ( atlasInfo.z > 4.0f ) && ( atlasInfo.w > 4.0f );
			if ( bUseMip )
			{
				const float wH = atlasInfo.x;
				const float hH = atlasInfo.y;
				const float invAW = 1.0f / Max( atlasInfo.z, 1.0f );
				const float invAH = 1.0f / Max( atlasInfo.w, 1.0f );
				const float wQ = Max( 1.0f, floorf( wH * 0.5f ) );
				const float hQ = Max( 1.0f, floorf( hH * 0.5f ) );
				const float wE = Max( 1.0f, floorf( wQ * 0.5f ) );
				const float hE = Max( 1.0f, floorf( hQ * 0.5f ) );
				const float mip1SB[4]  = { wH * invAW, hH * invAH, 0.0f, 0.0f };
				const float mip2SB[4]  = { wQ * invAW, hQ * invAH, wH * invAW, 0.0f };
				const float mip3SB[4]  = { wE * invAW, hE * invAH, wH * invAW, hQ * invAH };
				const float mip1Lim[4] = { 0.5f * invAW, 0.5f * invAH, ( wH - 0.5f ) * invAW, ( hH - 0.5f ) * invAH };
				const float mip2Lim[4] = { ( wH + 0.5f ) * invAW, 0.5f * invAH, ( wH + wQ - 0.5f ) * invAW, ( hQ - 0.5f ) * invAH };
				const float mip3Lim[4] = { ( wH + 0.5f ) * invAW, ( hQ + 0.5f ) * invAH, ( wH + wE - 0.5f ) * invAW, ( hQ + hE - 0.5f ) * invAH };
				pShaderAPI->SetPixelShaderConstant( 9,  mip1SB,  1, true );
				pShaderAPI->SetPixelShaderConstant( 10, mip2SB,  1, true );
				pShaderAPI->SetPixelShaderConstant( 11, mip1Lim, 1, true );
				pShaderAPI->SetPixelShaderConstant( 12, mip2Lim, 1, true );
				pShaderAPI->SetPixelShaderConstant( 13, mip3SB,  1, true );
				pShaderAPI->SetPixelShaderConstant( 14, mip3Lim, 1, true );
			}
			else
			{
				const float idSB[4]  = { 1.0f, 1.0f, 0.0f, 0.0f };
				const float idLim[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
				pShaderAPI->SetPixelShaderConstant( 9,  idSB,  1, true );
				pShaderAPI->SetPixelShaderConstant( 10, idSB,  1, true );
				pShaderAPI->SetPixelShaderConstant( 11, idLim, 1, true );
				pShaderAPI->SetPixelShaderConstant( 12, idLim, 1, true );
				pShaderAPI->SetPixelShaderConstant( 13, idSB,  1, true );
				pShaderAPI->SetPixelShaderConstant( 14, idLim, 1, true );
			}

			// HL2RPM: sky visibility (g) from the map DEFERRED_SKYVIS made out of the rain occlusion map
			if ( bSkyVis )
			{
				BindTexture( SHADER_SAMPLER2, SKYVISMAP );
				BindTexture( SHADER_SAMPLER3, RAINDEPTH );
				BindTexture( SHADER_SAMPLER4, SKYVISMAPWIDE );
			}
			else
			{
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_WHITE );
			}
			pShaderAPI->SetPixelShaderConstant( 3, w.matRainMap.Base(), 3, true );
			float flRainMap[4] = { r_deferred_skyvis_open_outdoor.GetFloat(), w.vecRainMapParams.y, w.vecRainMapParams.z, bSkyVis ? 1.0f : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 6, flRainMap, 1, true );
			float flSky[4] = { bSkyVis ? 1.0f + r_deferred_skyvis_debug.GetInt() : 0.0f, GetRainMapDepthRange( w ), 1.0f / r_deferred_skyvis_area.GetFloat(), r_deferred_skyvis_open.GetFloat() };
			pShaderAPI->SetPixelShaderConstant( 7, flSky, 1, true );
			pShaderAPI->SetPixelShaderConstant( 15, data.vecSkyOffset.Base(), 1, true );
		}

		Draw();
	}
END_SHADER

BEGIN_VS_SHADER( DEFERRED_SSAOBLUR, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( DIRECTION, SHADER_PARAM_TYPE_INTEGER, "0", "0 = horizontal (AO -> blur), 1 = vertical (blur -> AO)" )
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
			// HL2RPM: write packed depth into B/A channels so deferred_ssaoblur reads depth without full-res sDepth fetches
			pShaderShadow->EnableAlphaWrites( true );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_ssaoblur_ps30 );
			SET_STATIC_PIXEL_SHADER( deferred_ssaoblur_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const ssaoData_t &data = GetDeferredExt()->GetSSAOData();
			const bool bVertical = params[DIRECTION]->GetIntValue() != 0;
			ITexture *pSource = bVertical ? GetDeferredExt()->GetTexture_SSAOBlur() : GetDeferredExt()->GetTexture_SSAO();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_ssaoblur_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( deferred_ssaoblur_ps30 );

			if ( pSource )
				BindTexture( SHADER_SAMPLER0, pSource );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );
			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepthMip = ( pDepthMip && !pDepthMip->IsError() );
			if ( bHaveDepthMip )
				BindTexture( SHADER_SAMPLER1, pDepthMip );
			else
				BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Depth() );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );

			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
			pShaderAPI->SetPixelShaderConstant( 0, bVertical ? data.vecBlurV.Base() : data.vecBlurH.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, atlasInfo.Base(), 1, true );
			if ( bHaveDepthMip && atlasInfo.z > 4.0f && atlasInfo.w > 4.0f )
			{
				const float wH = atlasInfo.x;
				const float hH = atlasInfo.y;
				const float invAW = 1.0f / Max( atlasInfo.z, 1.0f );
				const float invAH = 1.0f / Max( atlasInfo.w, 1.0f );
				const float mip1SB[4]  = { wH * invAW, hH * invAH, 0.0f, 0.0f };
				const float mip1Lim[4] = { 0.5f * invAW, 0.5f * invAH, ( wH - 0.5f ) * invAW, ( hH - 0.5f ) * invAH };
				pShaderAPI->SetPixelShaderConstant( 2, mip1SB,  1, true );
				pShaderAPI->SetPixelShaderConstant( 3, mip1Lim, 1, true );
			}
			else
			{
				const float idSB[4]  = { 1.0f, 1.0f, 0.0f, 0.0f };
				const float idLim[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
				pShaderAPI->SetPixelShaderConstant( 2, idSB,  1, true );
				pShaderAPI->SetPixelShaderConstant( 3, idLim, 1, true );
			}
		}

		Draw();
	}
END_SHADER

BEGIN_VS_SHADER( DEFERRED_SKYVIS, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( RADIUS, SHADER_PARAM_TYPE_FLOAT, "0", "disk radius (units), 0 = r_deferred_skyvis_area" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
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
			// CRITICAL: deferred_skyvis_ps30 outputs dLow in .a, read by deferred_ssao_ps30 (vis.w) for under-cover side sky!
			pShaderShadow->EnableAlphaWrites( true );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_skyvis_ps30 );
			SET_STATIC_PIXEL_SHADER( deferred_skyvis_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			ITexture *pSource = params[BASETEXTURE]->IsTexture() ? params[BASETEXTURE]->GetTextureValue() : NULL;

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_skyvis_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( deferred_skyvis_ps30 );

			if ( pSource )
				BindTexture( SHADER_SAMPLER0, BASETEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );

			const float flRange = GetRainMapDepthRange( w );
			const float flMapSize = ( w.vecRainMapParams.y > 1.0f ) ? w.vecRainMapParams.y : 8192.0f;
			// x a quarter of the target's texel (4x4 samples per texel), y depth range, z disk
			// radius (uv), w how far below its own top the ground under a cover may be (depth units)
			ShaderViewport_t viewport;
			const int iTargetW = ( pShaderAPI->GetViewports( &viewport, 1 ) > 0 ) ? viewport.m_nWidth : 256;
			const float flRadius = ( params[RADIUS]->GetFloatValue() > 0.0f ) ? params[RADIUS]->GetFloatValue() : r_deferred_skyvis_area.GetFloat();
			float flParams[4] = { 0.25f / Max( 1, iTargetW ), flRange, flRadius / flMapSize, 512.0f / flRange };
			pShaderAPI->SetPixelShaderConstant( 0, flParams, 1, true );
			static ConVarRef scale( "r_hl2rpm_renderscale" );
			const int requested = r_deferred_skyvis_taps.GetInt();
			const int taps = requested ? clamp( requested / 4, 8, 32 ) * 4
				: ( ( scale.IsValid() && scale.GetFloat() <= 0.85f ) ? 64 : 128 );
			// Sum of squared radial weights at the midpoints of N equal strata.
			const float sum = taps / 3.0f - 1.0f / ( 12.0f * taps );
			float flLevels[4] = { 16.0f, r_deferred_skyvis_cover.GetFloat(), (float)taps, 1.0f / sum };
			pShaderAPI->SetPixelShaderConstant( 1, flLevels, 1, true );
		}

		Draw();
	}
END_SHADER

// A single dynamic mesh of projected bounds, depth tested in world
// space against the actual receivers. Never write depth or the BA pair.
BEGIN_VS_SHADER( MERIDIAN_GROUND, "" )
	BEGIN_SHADER_PARAMS
	END_SHADER_PARAMS

	SHADER_INIT {}

	SHADER_FALLBACK { return 0; }

	SHADER_DRAW
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableCulling( false );
			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_ZERO, SHADER_BLEND_SRC_COLOR );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			int dims[] = { 4, 4, 4 };
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, ARRAYSIZE( dims ), dims, 0 );
			DECLARE_STATIC_VERTEX_SHADER( meridian_ground_vs30 );
			SET_STATIC_VERTEX_SHADER( meridian_ground_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_ground_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_ground_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( meridian_ground_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( meridian_ground_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_ground_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_ground_ps30 );
			const ssaoData_t &data = GetDeferredExt()->GetSSAOData();
			const float center[] = { -data.vecParams1.x, data.vecParams1.y, 0, 0 };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, center, 1, true );
			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Depth() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Normals() );
		}
		Draw();
	}
END_SHADER
