//========= HL2RPM (Phase 2) ==================================================//
//
// Purpose: DEFERRED_DECAL - 1-Pass Alpha-Blended PBR Decals (blood, bullet holes,
//          scorches) written smoothly into the 3x RGBA8888 G-Buffer targets during
//          DEFERRED_RENDER_STAGE_GBUFFER_DECALS (zero dither, full PBR lighting!).
//
//=============================================================================//

#include "deferred_includes.h"

#include "deferred_decal_vs30.inc"
#include "deferred_decal_ps30.inc"

static ConVar r_deferred_decals( "r_deferred_decals", "1", 0, "Blood and bullet holes as PBR decals in the deferred G-Buffer (0 = disabled)" );
static ConVar r_deferred_decals_spec( "r_deferred_decals_spec", "1", 0, "Decals: strength of their reflection", true, 0.0f, true, 8.0f );
static ConVar r_deferred_decals_relief( "r_deferred_decals_relief", "1", 0, "Decals: scale of the depth of their relief (parallax)", true, 0.0f, true, 4.0f );
static ConVar r_deferred_decals_bump( "r_deferred_decals_bump", "1", 0, "Decals: scale of the strength of their normal map", true, 0.0f, true, 4.0f );

BEGIN_VS_SHADER( DEFERRED_DECAL, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( DECALNORMAL, SHADER_PARAM_TYPE_TEXTURE, "", "normal map (rgb) and height (a, 1 = the surface) of the decal - made by the client" )
		SHADER_PARAM( DECAL_GLOSS, SHADER_PARAM_TYPE_FLOAT, "0.3", "0 rough .. 1 a mirror" )
		SHADER_PARAM( DECAL_F0, SHADER_PARAM_TYPE_FLOAT, "0.03", "reflectance seen from the front" )
		SHADER_PARAM( DECAL_WET, SHADER_PARAM_TYPE_FLOAT, "0", "how much it mirrors its surroundings (wet)" )
		SHADER_PARAM( DECAL_RELIEF, SHADER_PARAM_TYPE_FLOAT, "0", "depth of the parallax of its relief, in texture units" )
		SHADER_PARAM( DECAL_BUMPSCALE, SHADER_PARAM_TYPE_FLOAT, "1", "strength of the normal map" )
		SHADER_PARAM( DECAL_COVERAGE, SHADER_PARAM_TYPE_FLOAT, "1", "scale of how much of the surface it covers" )
		SHADER_PARAM( FOGEXPONENT, SHADER_PARAM_TYPE_FLOAT, "0.4", "(DecalModulate)" )
		SHADER_PARAM( FOGSCALE, SHADER_PARAM_TYPE_FLOAT, "1.0", "(DecalModulate)" )
		SHADER_PARAM( HDTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "a higher resolution $basetexture (sampled with the same coordinates)" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS( MATERIAL_VAR_NO_DEBUG_OVERRIDE );
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		if ( !params[ DECAL_GLOSS ]->IsDefined() )
			params[ DECAL_GLOSS ]->SetFloatValue( 0.3f );
		if ( !params[ DECAL_F0 ]->IsDefined() )
			params[ DECAL_F0 ]->SetFloatValue( 0.03f );
		if ( !params[ DECAL_WET ]->IsDefined() )
			params[ DECAL_WET ]->SetFloatValue( 0.0f );
		if ( !params[ DECAL_RELIEF ]->IsDefined() )
			params[ DECAL_RELIEF ]->SetFloatValue( 0.0f );
		if ( !params[ DECAL_BUMPSCALE ]->IsDefined() )
			params[ DECAL_BUMPSCALE ]->SetFloatValue( 1.0f );
		if ( !params[ DECAL_COVERAGE ]->IsDefined() )
			params[ DECAL_COVERAGE ]->SetFloatValue( 1.0f );
	}

	SHADER_FALLBACK
	{
		if ( !GetDeferredExt()->IsDeferredLightingEnabled() )
			return "DecalModulate";
		return 0;
	}

	SHADER_INIT
	{
		LoadTexture( BASETEXTURE );
		if ( params[ DECALNORMAL ]->IsDefined() )
			LoadTexture( DECALNORMAL );
		if ( params[ HDTEXTURE ]->IsDefined() )
			LoadTexture( HDTEXTURE );
	}

	// Pass 0: 1-Pass PBR Decal into 3x RGBA8888 G-Buffer (Normals, Albedo, Material)
	// Pass 1: Classic DecalModulate fallback for planar reflection/refraction sub-views
	void DrawDecalPass( int iPass, IMaterialVar **params, IShaderShadow *pShaderShadow, IShaderDynamicAPI *pShaderAPI,
		VertexCompressionType_t vertexCompression )
	{
		const bool bVertexAlpha = IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR ) && IS_FLAG_SET( MATERIAL_VAR_VERTEXALPHA );
		const bool bBump = params[ DECALNORMAL ]->IsTexture();

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( true );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_DECAL );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			if ( bBump )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			}

			if ( iPass == 0 )
			{
				// 3x RGBA8888 MRT alpha blend with SeparateAlpha ZERO/ONE protecting all .a channels!
				pShaderShadow->EnableSRGBWrite( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
				pShaderShadow->EnableBlendingSeparateAlpha( true );
				pShaderShadow->BlendFuncSeparateAlpha( SHADER_BLEND_ZERO, SHADER_BLEND_ONE );
				pShaderShadow->EnableAlphaWrites( false );
			}
			else
			{
				// Planar water/glass reflection sub-view fallback
				pShaderShadow->EnableAlphaWrites( false );
				pShaderShadow->EnableSRGBWrite( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_DST_COLOR, SHADER_BLEND_SRC_COLOR );
				pShaderShadow->DisableFogGammaCorrection( true );
				FogToGrey();
			}

			unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED;
			if ( bVertexAlpha )
				flags |= VERTEX_COLOR;
			int pTexCoordDim[3] = { 2, 0, 3 };
			pShaderShadow->VertexShaderVertexFormat( flags, 1, pTexCoordDim, 0 );

			DECLARE_STATIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, bVertexAlpha );
			SET_STATIC_VERTEX_SHADER_COMBO( BRUSH_PANE, 0 );
			SET_STATIC_VERTEX_SHADER( deferred_decal_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_decal_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP, bBump );
			SET_STATIC_PIXEL_SHADER_COMBO( VERTEXALPHA, bVertexAlpha );
			SET_STATIC_PIXEL_SHADER( deferred_decal_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, pShaderAPI->GetCurrentNumBones() > 0 ? 1 : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
			SET_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_decal_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
			SET_DYNAMIC_PIXEL_SHADER( deferred_decal_ps30 );

			if ( params[ HDTEXTURE ]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, HDTEXTURE );
			else
				BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			if ( bBump )
				BindTexture( SHADER_SAMPLER1, DECALNORMAL );

			float vPos[4] = { 0, 0, 0, 0 };
			pShaderAPI->GetWorldSpaceCameraPosition( vPos );
			const float zScale[4] = { GetDeferredExt()->GetZScale(), 0, 0, 0 };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vPos );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, GetDeferredExt()->GetForwardBase() );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, zScale );

			const float flRough = clamp( 1.0f - clamp( params[ DECAL_GLOSS ]->GetFloatValue(), 0.0f, 1.0f ), 0.04f, 1.0f );
			const float flF0Enc = clamp( ( params[ DECAL_F0 ]->GetFloatValue() * r_deferred_decals_spec.GetFloat() ) / 0.08f, 0.0f, 1.0f );
			const float c0[4] = {
				flRough,
				flF0Enc,
				params[ DECAL_WET ]->GetFloatValue(),
				GetDeferredExt()->IsReflectionView() ? 0.0f : params[ DECAL_RELIEF ]->GetFloatValue() * r_deferred_decals_relief.GetFloat()
			};
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );

			pShaderAPI->SetPixelShaderFogParams( 2 );
			pShaderAPI->SetPixelShaderConstant( 3, vPos, 1, true );

			const float c5[4] = {
				params[ DECAL_BUMPSCALE ]->GetFloatValue() * r_deferred_decals_bump.GetFloat(),
				params[ DECAL_COVERAGE ]->GetFloatValue(),
				0.0f,
				0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 5, c5, 1, true );
		}
		Draw();
	}

	SHADER_DRAW
	{
		const int iStage = pShaderAPI ? pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE )
			: DEFERRED_RENDER_STAGE_INVALID;
		const bool bOn = r_deferred_decals.GetBool();

		// Pass 0: 1-Pass PBR Decal into 3x RGBA8888 G-Buffer targets
		if ( pShaderShadow != NULL || ( iStage == DEFERRED_RENDER_STAGE_GBUFFER_DECALS && bOn ) )
			DrawDecalPass( 0, params, pShaderShadow, pShaderAPI, vertexCompression );
		else
			Draw( false );

		// Pass 1: Planar reflection/refraction sub-view fallback (and un-staged views)
		const bool bComposite = iStage == DEFERRED_RENDER_STAGE_COMPOSITION || iStage == DEFERRED_RENDER_STAGE_INVALID;
		if ( pShaderShadow != NULL || bComposite )
			DrawDecalPass( 1, params, pShaderShadow, pShaderAPI, vertexCompression );
		else
			Draw( false );
	}
END_SHADER
