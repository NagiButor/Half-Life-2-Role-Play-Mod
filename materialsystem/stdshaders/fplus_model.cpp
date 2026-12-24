//========= HL2RPM ============================================================//
//
// Purpose: FPLUS_MODEL - Unified Forward+ Studio Model Shader (VertexLitGeneric)
//          Supports BOTH prop_static (ignoring baked midday COLOR1!) AND dynamic
//          skinned/rigid models, NPCs, viewmodels, and $treesway foliage with
//          100% lighting continuity with FPLUS_BRUSH!
//          Live-switchable Full Source Phong (0) vs Lightweight Forward+ PBR (1).
//
//=============================================================================//

#include "fplus_shared.h"

#include "fplus_model_vs30.inc"
#include "fplus_model_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar r_fplus_model_diag( "r_fplus_model_diag", "0", FCVAR_CHEAT, "Log first 16 FPLUS_MODEL draw light states for diagnostics" );

BEGIN_VS_SHADER( FPLUS_MODEL, "HL2RPM Forward+ Unified Studio Model Shader" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( HDTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "High-res / delit $basetexture override (Mode 2 PBR opt-in)" )
		SHADER_PARAM( BUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "", "Tangent-space normal map" )
		SHADER_PARAM( PBRBUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "", "Auto-discovered PBR normal map (Mode 2 PBR only)" )
		SHADER_PARAM( BUMPFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( BUMPTRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "" )

		SHADER_PARAM( DETAIL, SHADER_PARAM_TYPE_TEXTURE, "", "Detail texture" )
		SHADER_PARAM( DETAILFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( DETAILTEXTURETRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "" )
		SHADER_PARAM( DETAILSCALE, SHADER_PARAM_TYPE_FLOAT, "4.0", "" )
		SHADER_PARAM( DETAILBLENDFACTOR, SHADER_PARAM_TYPE_FLOAT, "1.0", "" )
		SHADER_PARAM( DETAILBLENDMODE, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( DETAILTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "" )

		// Source Phong & Rim Lighting
		SHADER_PARAM( PHONG, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( PHONGEXPONENT, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( PHONGEXPONENTTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( PHONGBOOST, SHADER_PARAM_TYPE_FLOAT, "1.0", "" )
		SHADER_PARAM( PHONGFRESNELRANGES, SHADER_PARAM_TYPE_VEC3, "[0.04 0.5 1.0]", "" )
		SHADER_PARAM( PHONGALBEDOTINT, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( PHONGTINT, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "" )
		SHADER_PARAM( BASEMAPALPHAPHONGMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( HALFLAMBERT, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( LIGHTWARPTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "1D character diffuse warp texture" )
		SHADER_PARAM( PHONG_EXP, SHADER_PARAM_TYPE_FLOAT, "0.0", "PBR gloss output from InitParmsPBR" )

		SHADER_PARAM( RIMLIGHT, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( RIMLIGHTEXPONENT, SHADER_PARAM_TYPE_FLOAT, "4.0", "" )
		SHADER_PARAM( RIMLIGHTBOOST, SHADER_PARAM_TYPE_FLOAT, "1.0", "" )
		SHADER_PARAM( RIMLIGHTTINT, SHADER_PARAM_TYPE_VEC3, "[1 1 1]", "" )
		SHADER_PARAM( RIMMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )

		// Envmap & ToD PCC
		SHADER_PARAM( ENVMAP, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( ENVMAP_A, SHADER_PARAM_TYPE_TEXTURE, "", "ToD PCC cubemap slot A" )
		SHADER_PARAM( ENVMAP_B, SHADER_PARAM_TYPE_TEXTURE, "", "ToD PCC cubemap slot B" )
		SHADER_PARAM( ENVMAP_TOD_BLEND, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( ENVMAPMASK, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( ENVMAPMASKFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "" )
		SHADER_PARAM( ENVMAPTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "" )
		SHADER_PARAM( ENVMAPCONTRAST, SHADER_PARAM_TYPE_FLOAT, "0.0", "" )
		SHADER_PARAM( ENVMAPSATURATION, SHADER_PARAM_TYPE_FLOAT, "1.0", "" )
		SHADER_PARAM( ENVMAPFRESNEL, SHADER_PARAM_TYPE_FLOAT, "0.0", "" )
		SHADER_PARAM( NORMALMAPALPHAENVMAPMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( BASEALPHAENVMAPMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( ENVMAPPARALLAX, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( ENVMAPPARALLAXOBB1, SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( ENVMAPPARALLAXOBB2, SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( ENVMAPPARALLAXOBB3, SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( ENVMAPORIGIN, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "" )

		// Self-illum, alpha & foliage
		SHADER_PARAM( SELFILLUMTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "" )
		SHADER_PARAM( SELFILLUMMASK, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( SELFILLUM_ENVMAPMASK_ALPHA, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( ALPHATESTREFERENCE, SHADER_PARAM_TYPE_FLOAT, "0.5", "" )
		SHADER_PARAM( COLOR2, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "" )
		SHADER_PARAM( TREESWAY, SHADER_PARAM_TYPE_INTEGER, "0", "" )

		// PBR parameters (auto-populated by InitParmsPBR + materials/pbr/*_mrao.vtf)
		SHADER_PARAM( MRAOTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "Packed PBR map: R=AO, G=Roughness, B=Metalness" )
		SHADER_PARAM( PBR_ROUGHNESS, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( PBR_METALNESS, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( PBR_SPECULAR, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( PBR_GLOSSMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( PBR_SHADINGMODEL, SHADER_PARAM_TYPE_INTEGER, "-1", "" )
		SHADER_PARAM( PBR_TRANSMISSION, SHADER_PARAM_TYPE_FLOAT, "0.0", "" )
		SHADER_PARAM( SURFACEPROP, SHADER_PARAM_TYPE_STRING, "", "" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_VERTEX_LIT );
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_FLASHLIGHT );
		if ( ( params[ BUMPMAP ]->IsDefined() ) || ( params[ PBRBUMPMAP ]->IsDefined() ) )
		{
			SET_FLAGS2( MATERIAL_VAR2_NEEDS_TANGENT_SPACES );
		}

		if ( !params[ ENVMAPTINT ]->IsDefined() )
			params[ ENVMAPTINT ]->SetVecValue( 1.0f, 1.0f, 1.0f );
		if ( !params[ SELFILLUMTINT ]->IsDefined() )
			params[ SELFILLUMTINT ]->SetVecValue( 1.0f, 1.0f, 1.0f );
		if ( !params[ DETAILTINT ]->IsDefined() )
			params[ DETAILTINT ]->SetVecValue( 1.0f, 1.0f, 1.0f );
		if ( !params[ COLOR2 ]->IsDefined() )
			params[ COLOR2 ]->SetVecValue( 1.0f, 1.0f, 1.0f );
		if ( !params[ PHONGFRESNELRANGES ]->IsDefined() )
			params[ PHONGFRESNELRANGES ]->SetVecValue( 0.04f, 0.5f, 1.0f );
		if ( !params[ RIMLIGHTTINT ]->IsDefined() )
			params[ RIMLIGHTTINT ]->SetVecValue( 1.0f, 1.0f, 1.0f );
		if ( !params[ ALPHATESTREFERENCE ]->IsDefined() )
			params[ ALPHATESTREFERENCE ]->SetFloatValue( 0.5f );
		if ( !params[ ENVMAP_TOD_BLEND ]->IsDefined() )
			params[ ENVMAP_TOD_BLEND ]->SetFloatValue( -1.0f );

		// Auto-populate PBR defaults using HL2RPM's model & character heuristic table
		pbrParms_t pbr;
		pbr.bModel = true;
		pbr.iRoughness = PBR_ROUGHNESS;
		pbr.iMetalness = PBR_METALNESS;
		pbr.iSpecular = PBR_SPECULAR;
		pbr.iGlossMask = PBR_GLOSSMASK;
		pbr.iGloss = PHONG_EXP;
		pbr.iShadingModel = PBR_SHADINGMODEL;
		pbr.iTransmission = PBR_TRANSMISSION;
		pbr.iSurfaceProp = SURFACEPROP;
		pbr.iBumpmap = BUMPMAP;
		pbr.iEnvmap = ENVMAP;
		pbr.iEnvmapTint = ENVMAPTINT;
		pbr.iNormalAlphaEnvmapMask = NORMALMAPALPHAENVMAPMASK;
		pbr.iBaseAlphaEnvmapMask = BASEALPHAENVMAPMASK;
		pbr.iPhong = PHONG;
		pbr.iPhongExponent = PHONGEXPONENT;
		pbr.iPhongBoost = PHONGBOOST;
		pbr.iBaseAlphaPhongMask = BASEMAPALPHAPHONGMASK;
		pbr.iPhongAlbedoTint = PHONGALBEDOTINT;
		InitParmsPBR( pbr, params, pMaterialName );
	}

	SHADER_INIT
	{
		if ( params[ BASETEXTURE ]->IsDefined() )
			LoadTexture( BASETEXTURE, TEXTUREFLAGS_SRGB );
		if ( params[ HDTEXTURE ]->IsDefined() )
			LoadTexture( HDTEXTURE, TEXTUREFLAGS_SRGB );
		if ( params[ BUMPMAP ]->IsDefined() )
			LoadBumpMap( BUMPMAP );
		if ( params[ PBRBUMPMAP ]->IsDefined() )
			LoadBumpMap( PBRBUMPMAP );
		if ( params[ DETAIL ]->IsDefined() )
		{
			const int nDetMode = params[ DETAILBLENDMODE ]->IsDefined() ? params[ DETAILBLENDMODE ]->GetIntValue() : 0;
			LoadTexture( DETAIL, ( nDetMode != 0 ) ? TEXTUREFLAGS_SRGB : 0 );
		}
		if ( params[ PHONGEXPONENTTEXTURE ]->IsDefined() )
			LoadTexture( PHONGEXPONENTTEXTURE );
		if ( params[ ENVMAPMASK ]->IsDefined() )
			LoadTexture( ENVMAPMASK );
		if ( params[ MRAOTEXTURE ]->IsDefined() )
			LoadTexture( MRAOTEXTURE );
		if ( params[ LIGHTWARPTEXTURE ]->IsDefined() )
			LoadTexture( LIGHTWARPTEXTURE );
		if ( params[ SELFILLUMMASK ]->IsDefined() )
			LoadTexture( SELFILLUMMASK );

		const int nCubeFlags = ( g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE ) ? TEXTUREFLAGS_SRGB : 0;
		FPlus_LoadEnvmapSafe( this, params, ENVMAP, nCubeFlags );
		FPlus_LoadEnvmapSafe( this, params, ENVMAP_A, nCubeFlags );
		FPlus_LoadEnvmapSafe( this, params, ENVMAP_B, nCubeFlags );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		const bool bFlashlight = UsingFlashlight( params );
		const bool bStockBump = params[ BUMPMAP ]->IsTexture();
		const bool bPBRBump = !bStockBump && params[ PBRBUMPMAP ]->IsTexture();
		const bool bAnyBump = bStockBump || bPBRBump;
		const bool bDetail = params[ DETAIL ]->IsTexture();
		const int nDetailBlendMode = params[ DETAILBLENDMODE ]->IsDefined() ? params[ DETAILBLENDMODE ]->GetIntValue() : 0;
		const bool bPhongExpTex = params[ PHONGEXPONENTTEXTURE ]->IsTexture();
		const bool bEnvMask = params[ ENVMAPMASK ]->IsTexture();
		const bool bMRAO = params[ MRAOTEXTURE ]->IsTexture();
		const bool bLightWarp = params[ LIGHTWARPTEXTURE ]->IsTexture();
		const bool bSelfIllumMask = params[ SELFILLUMMASK ]->IsTexture();
		const bool bAlphaTest = IS_FLAG_SET( MATERIAL_VAR_ALPHATEST );
		const bool bOrigTranslucent = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT );
		const bool bAlphaMod = IsAlphaModulating();
		const bool bAdditive = IS_FLAG_SET( MATERIAL_VAR_ADDITIVE );
		const bool bTranslucent = ( bOrigTranslucent && !bAlphaTest ) || bAlphaMod || bAdditive;
		const bool bNoCull = IS_FLAG_SET( MATERIAL_VAR_NOCULL );
		const bool bIsDecal = IS_FLAG_SET( MATERIAL_VAR_DECAL );
		const int iTreeSway = ( params[ TREESWAY ]->IsDefined() && PBR_TreeSwayEnabled() ) ? params[ TREESWAY ]->GetIntValue() : 0;
		const bool bFastVTex = g_pHardwareConfig->HasFastVertexTextures() && !bIsDecal;

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableSRGBWrite( true );

			if ( bFlashlight )
			{
				pShaderShadow->EnableDepthTest( true );
				pShaderShadow->DepthFunc( SHADER_DEPTHFUNC_NEAREROREQUAL );
				pShaderShadow->EnableDepthWrites( false );
				pShaderShadow->EnableAlphaWrites( false );
				EnableAlphaBlending( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
				FogToBlack();
			}
			else
			{
				if ( bAdditive )
				{
					EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE );
					pShaderShadow->EnableDepthWrites( false );
					pShaderShadow->EnableAlphaWrites( false );
					FogToBlack();
				}
				else if ( bTranslucent )
				{
					EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
					pShaderShadow->EnableDepthWrites( false );
					pShaderShadow->EnableAlphaWrites( false );
					DefaultFog();
				}
				else
				{
					pShaderShadow->EnableDepthWrites( true );
					pShaderShadow->EnableAlphaWrites( true );
					DefaultFog();
				}
			}

			if ( bNoCull )
				pShaderShadow->EnableCulling( false );

			// Per-material samplers s0..s6 ($detail uses sRGB when blendMode != 0!)
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
			for ( int s = 1; s <= 6; ++s )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + s ), true );
				const bool bSRGB = ( s == 2 && bDetail && nDetailBlendMode != 0 );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + s ), bSRGB );
			}

			// Shared Forward+ samplers s7..s14 (s15 strictly UNUSED!)
			FPlus_SetupSharedShadowSamplers( pShaderShadow, bFlashlight );

			unsigned int vFlags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED;
			int iUserDataSize = bAnyBump ? 4 : 0;
			int *pTexCoordDim = NULL;
			int iTexCoordNum = 1;
			GetTexcoordSettings( bIsDecal && g_pHardwareConfig->HasFastVertexTextures(), false, iTexCoordNum, &pTexCoordDim );
			pShaderShadow->VertexShaderVertexFormat( vFlags, iTexCoordNum, pTexCoordDim, iUserDataSize );

			if ( bFastVTex )
				SET_FLAGS2( MATERIAL_VAR2_USES_VERTEXID );

			DECLARE_STATIC_VERTEX_SHADER( fplus_model_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( TANGENTSPACE, bAnyBump ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( MORPHING_VTEX, bFastVTex ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( TREESWAY, iTreeSway > 0 ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( DETAIL, bDetail ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER( fplus_model_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( fplus_model_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP, bAnyBump ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER_COMBO( ALPHATEST, bAlphaTest ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER_COMBO( NOCULL, bNoCull ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER_COMBO( FLASHLIGHT, bFlashlight ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER( fplus_model_ps30 );
		}
		DYNAMIC_STATE
		{
			const forwardPlusData_t &fp = GetDeferredExt()->GetForwardPlusData();
			const int iShadingMode = clamp( fp.iShadingMode, 0, 2 );
			const int iPixelFog = pShaderAPI->GetPixelFogCombo();
			const bool bSkinning = ( pShaderAPI->GetCurrentNumBones() > 0 );
			const bool bMorphing = bFastVTex && pShaderAPI->IsHWMorphingEnabled();
			const bool bUsePBRDelit = ( iShadingMode == 2 && fp.bUsePBRDelit );
			const bool bUseBumpNormal = ( bStockBump || ( bPBRBump && iShadingMode == 2 ) );

			LightState_t lightState = { 0, false, false };
			if ( !bFlashlight )
			{
				pShaderAPI->GetDX9LightState( &lightState );
			}

			if ( bMorphing )
			{
				SetHWMorphVertexShaderState( VERTEX_SHADER_SHADER_SPECIFIC_CONST_10, VERTEX_SHADER_SHADER_SPECIFIC_CONST_11, SHADER_VERTEXTEXTURE_SAMPLER0 );
			}

			if ( r_fplus_model_diag.GetInt() > 0 )
			{
				static int s_nDiagLogged = 0;
				if ( s_nDiagLogged < 24 )
				{
					++s_nDiagLogged;
					Msg( "[FPLUS_MODEL_DIAG #%d] static=%d amb=%d numL=%d ambLum=%.4f bump=%d fog=%d mode=%d skin=%d morph=%d\n",
						s_nDiagLogged,
						lightState.m_bStaticLightVertex ? 1 : 0,
						lightState.m_bAmbientLight ? 1 : 0,
						lightState.m_nNumLights,
						pShaderAPI->GetAmbientLightCubeLuminance(),
						bAnyBump ? 1 : 0,
						iPixelFog,
						iShadingMode,
						bSkinning ? 1 : 0,
						bMorphing ? 1 : 0 );
				}
			}

			DECLARE_DYNAMIC_VERTEX_SHADER( fplus_model_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, bSkinning ? 1 : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, bMorphing ? 1 : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( STATIC_LIGHT, lightState.m_bStaticLightVertex ? 1 : 0 );
			SET_DYNAMIC_VERTEX_SHADER( fplus_model_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( fplus_model_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( SHADING_MODE, iShadingMode );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, iPixelFog );
			SET_DYNAMIC_PIXEL_SHADER( fplus_model_ps30 );

			if ( bFastVTex )
			{
				bool bUnusedTexCoords[3] = { false, false, !bMorphing || !bIsDecal };
				pShaderAPI->MarkUnusedVertexFields( 0, 3, bUnusedTexCoords );
			}

			// Bind Valve 6-sided Ambient Light Cube in VS (matches VertexLitGeneric SetAmbientCubeDynamicStateVertexShader)
			if ( !bFlashlight )
			{
				SetAmbientCubeDynamicStateVertexShader();
			}

			// Bind per-material textures s0..s6 ($hdtexture & $pbrbumpmap strictly gated to Mode 2 PBR!)
			if ( bUsePBRDelit && params[ HDTEXTURE ]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, HDTEXTURE, FRAME );
			else if ( params[ BASETEXTURE ]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_GREY );

			if ( bStockBump )
				BindTexture( SHADER_SAMPLER1, BUMPMAP, BUMPFRAME );
			else if ( bPBRBump && iShadingMode == 2 )
				BindTexture( SHADER_SAMPLER1, PBRBUMPMAP );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_NORMALMAP_FLAT );

			if ( bDetail )
				BindTexture( SHADER_SAMPLER2, DETAIL, DETAILFRAME );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_GREY );

			if ( bPhongExpTex )
				BindTexture( SHADER_SAMPLER3, PHONGEXPONENTTEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );

			if ( bEnvMask )
				BindTexture( SHADER_SAMPLER4, ENVMAPMASK, ENVMAPMASKFRAME );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_WHITE );

			// s5 dynamically switches between $mraotexture (Mode 2 PBR) and $lightwarptexture (Modes 0..1)!
			if ( iShadingMode == 2 )
			{
				if ( bMRAO )
					BindTexture( SHADER_SAMPLER5, MRAOTEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_WHITE );
			}
			else
			{
				if ( bLightWarp )
					BindTexture( SHADER_SAMPLER5, LIGHTWARPTEXTURE );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_GREY );
			}

			if ( bSelfIllumMask )
				BindTexture( SHADER_SAMPLER6, SELFILLUMMASK );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER6, TEXTURE_WHITE );

			// Vertex shader texture transforms & tree sway
			SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, BASETEXTURETRANSFORM );
			if ( bDetail )
			{
				if ( params[ DETAILTEXTURETRANSFORM ]->IsDefined() )
					SetVertexShaderTextureScaledTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, DETAILTEXTURETRANSFORM, DETAILSCALE );
				else
					SetVertexShaderTextureScaledTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, BASETEXTURETRANSFORM, DETAILSCALE );
			}
			if ( bAnyBump )
			{
				if ( params[ BUMPTRANSFORM ]->IsDefined() )
					SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_4, BUMPTRANSFORM );
				else
					SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_4, BASETEXTURETRANSFORM );
			}
			if ( iTreeSway > 0 )
			{
				PBR_SetTreeSwayConstants( pShaderAPI, iTreeSway );
			}

			// Upload shared Forward+ textures & constants (s7..s14, c20..c26, c32..c177)
			// Dynamic models / NPCs / viewmodels also inject up to 4 engine static BSP local lights (POINT/SPOT)!
			const bool bInjectEngineLocalLights = ( !bFlashlight && !lightState.m_bStaticLightVertex );
			FPlus_BindAndCommitSharedState( this, pShaderAPI, params, bFlashlight, ENVMAP, ENVMAP_A, ENVMAP_B,
				bInjectEngineLocalLights, lightState.m_nNumLights );

			// c0: $color2 tint + useBaseAlpha in w (ComputeModulationColor on c14 already includes $color, $alpha & entity modulation!)
			float col2[3] = { 1.0f, 1.0f, 1.0f };
			if ( params[ COLOR2 ]->IsDefined() ) params[ COLOR2 ]->GetVecValue( col2, 3 );
			const float flUseBaseAlpha = ( bOrigTranslucent || bAlphaTest ) ? 1.0f : 0.0f;
			const float c0[4] = {
				FPlus_SRGBToLinear( col2[0] ),
				FPlus_SRGBToLinear( col2[1] ),
				FPlus_SRGBToLinear( col2[2] ),
				flUseBaseAlpha
			};
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );

			// c1: AlphaTest, SelfIllumMode (0/1/2/3), hasEnvMask, baseAlphaPhongMask
			const bool bSelfIllum = IS_FLAG_SET( MATERIAL_VAR_SELFILLUM );
			const bool bSIEnvAlpha = bSelfIllum && !bSelfIllumMask && bEnvMask && ( params[ SELFILLUM_ENVMAPMASK_ALPHA ]->GetIntValue() != 0 );
			const float flAlphaRef = params[ ALPHATESTREFERENCE ]->GetFloatValue();
			const float c1[4] = {
				( flAlphaRef > 0.0f ) ? flAlphaRef : 0.5f,
				bSIEnvAlpha ? 3.0f : ( ( bSelfIllum && bSelfIllumMask ) ? 2.0f : ( bSelfIllum ? 1.0f : 0.0f ) ),
				bEnvMask ? 1.0f : 0.0f,
				( params[ BASEMAPALPHAPHONGMASK ]->GetIntValue() != 0 ) ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );

			// c2 & c3: SelfIllumTint + Detail
			float siTint[3] = { 1.0f, 1.0f, 1.0f };
			params[ SELFILLUMTINT ]->GetVecValue( siTint, 3 );
			const float c2[4] = {
				FPlus_SRGBToLinear( siTint[0] ),
				FPlus_SRGBToLinear( siTint[1] ),
				FPlus_SRGBToLinear( siTint[2] ),
				bDetail ? params[ DETAILBLENDFACTOR ]->GetFloatValue() : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );

			float detTint[3] = { 1.0f, 1.0f, 1.0f };
			params[ DETAILTINT ]->GetVecValue( detTint, 3 );
			const float c3[4] = {
				FPlus_SRGBToLinear( detTint[0] ),
				FPlus_SRGBToLinear( detTint[1] ),
				FPlus_SRGBToLinear( detTint[2] ),
				(float)params[ DETAILBLENDMODE ]->GetIntValue()
			};
			pShaderAPI->SetPixelShaderConstant( 3, c3, 1, true );

			// c4 & c5: PBR params
			const float roughness = clamp( 1.0f - params[ PHONG_EXP ]->GetFloatValue(), 0.04f, 1.0f );
			const float metalness = clamp( params[ PBR_METALNESS ]->GetFloatValue(), 0.0f, 1.0f );
			const float specF0 = 0.04f * clamp( params[ PBR_SPECULAR ]->GetFloatValue(), 0.0f, 4.0f );
			const int iShadingModel = Max( params[ PBR_SHADINGMODEL ]->GetIntValue(), 0 );
			const float c4[4] = { roughness, metalness, specF0, (float)iShadingModel };
			pShaderAPI->SetPixelShaderConstant( 4, c4, 1, true );

			const bool bBaseAlphaEnv = IS_FLAG_SET( MATERIAL_VAR_BASEALPHAENVMAPMASK ) || ( params[ BASEALPHAENVMAPMASK ]->GetIntValue() != 0 );
			const bool bNormAlphaEnv = bStockBump && ( IS_FLAG_SET( MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK ) || ( params[ NORMALMAPALPHAENVMAPMASK ]->GetIntValue() != 0 ) );
			const float c5[4] = {
				clamp( params[ PBR_TRANSMISSION ]->GetFloatValue(), 0.0f, 1.0f ),
				( bUseBumpNormal && params[ PBR_GLOSSMASK ]->GetIntValue() != 0 ) ? 1.0f : 0.0f,
				bBaseAlphaEnv ? 1.0f : 0.0f,
				bNormAlphaEnv ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 5, c5, 1, true );

			// c6 & c7: Phong + Fresnel
			// Mode 0 (Original Valve): $phong & $rimlight ONLY when VMT authored $phong 1!
			// Mode 1 (Source Phong): authored $phong OR subtle energy-conservative Phong on stock-bumped models!
			const bool bVMTPhong = ( params[ PHONG ]->GetIntValue() != 0 );
			const bool bEnablePhong = bVMTPhong || ( iShadingMode == 1 && bStockBump );
			const float flRawExp = params[ PHONGEXPONENT ]->IsDefined() ? params[ PHONGEXPONENT ]->GetFloatValue() : -1.0f;
			const float flPhongExp = bVMTPhong
				? ( ( flRawExp > 0.0f ) ? flRawExp : ( bPhongExpTex ? -1.0f : 5.0f ) )
				: clamp( 14.0f + params[ PHONG_EXP ]->GetFloatValue() * 32.0f, 14.0f, 48.0f );
			const float flPhongBoost = bVMTPhong
				? Max( params[ PHONGBOOST ]->GetFloatValue(), 0.0f )
				: ( ( iShadingMode == 1 && bStockBump ) ? 0.24f : 0.0f );
			const float c6[4] = {
				flPhongExp,
				flPhongBoost,
				( bVMTPhong && params[ PHONGALBEDOTINT ]->GetIntValue() != 0 ) ? 1.0f : 0.0f,
				( IS_FLAG_SET( MATERIAL_VAR_HALFLAMBERT ) || params[ HALFLAMBERT ]->GetIntValue() != 0 ) ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 6, c6, 1, true );

			float fresRanges[3] = { 0.04f, 0.5f, 1.0f };
			params[ PHONGFRESNELRANGES ]->GetVecValue( fresRanges, 3 );
			const float c7[4] = { fresRanges[0], fresRanges[1], fresRanges[2], params[ ENVMAPFRESNEL ]->GetFloatValue() };
			pShaderAPI->SetPixelShaderConstant( 7, c7, 1, true );

			// c8..c13: Envmap & PCC (only true in Phong when material authored $envmap/$envmap_a; PBR always uses ToD PCC!)
			float envTint[3] = { 1.0f, 1.0f, 1.0f };
			params[ ENVMAPTINT ]->GetVecValue( envTint, 3 );
			const bool bHasEnvmap = params[ ENVMAP ]->IsTexture() || params[ ENVMAP_A ]->IsTexture();
			const float c8[4] = {
				FPlus_SRGBToLinear( envTint[0] ),
				FPlus_SRGBToLinear( envTint[1] ),
				FPlus_SRGBToLinear( envTint[2] ),
				bHasEnvmap ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 8, c8, 1, true );

			const bool bHasParallax = ( params[ ENVMAPPARALLAX ]->GetIntValue() != 0 );
			const float c9[4] = {
				params[ ENVMAPCONTRAST ]->GetFloatValue(),
				params[ ENVMAPSATURATION ]->GetFloatValue(),
				params[ ENVMAP_TOD_BLEND ]->GetFloatValue(),
				bHasParallax ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 9, c9, 1, true );

			float cmOrig[3] = { 0.0f, 0.0f, 0.0f };
			params[ ENVMAPORIGIN ]->GetVecValue( cmOrig, 3 );
			const bool bNoWet = ( iShadingModel == 2 || iTreeSway > 0 || bOrigTranslucent || bAdditive ); // Don't make human faces/leaves into glossy puddles
			const float c10[4] = { cmOrig[0], cmOrig[1], cmOrig[2], bNoWet ? 0.2f : 1.0f };
			pShaderAPI->SetPixelShaderConstant( 10, c10, 1, true );
			pShaderAPI->SetPixelShaderConstant( 11, params[ ENVMAPPARALLAXOBB1 ]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 12, params[ ENVMAPPARALLAXOBB2 ]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 13, params[ ENVMAPPARALLAXOBB3 ]->GetVecValue(), 1, true );

			// c14: Dynamic entity color/alpha modulation + $color/$alpha (linearized)
			SetModulationPixelShaderDynamicState_LinearColorSpace( 14 );

			// c15..c18: Rimlight, Phong tint & Valve Indirect Light Mode
			const bool bRim = bVMTPhong && ( params[ RIMLIGHT ]->GetIntValue() != 0 );
			const float c15[4] = {
				bRim ? Max( params[ RIMLIGHTBOOST ]->GetFloatValue(), 0.0f ) : 0.0f,
				Max( params[ RIMLIGHTEXPONENT ]->GetFloatValue(), 1.0f ),
				( params[ RIMMASK ]->GetIntValue() != 0 ) ? 1.0f : 0.0f,
				bEnablePhong ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 15, c15, 1, true );

			float pTint[3] = { 0.0f, 0.0f, 0.0f };
			if ( params[ PHONGTINT ]->IsDefined() )
				params[ PHONGTINT ]->GetVecValue( pTint, 3 );
			const bool bHasConstPhongTint = ( pTint[0] > 0.0f || pTint[1] > 0.0f || pTint[2] > 0.0f );

			float rimTint[3] = { 1.0f, 1.0f, 1.0f };
			params[ RIMLIGHTTINT ]->GetVecValue( rimTint, 3 );
			const float c16[4] = { FPlus_SRGBToLinear( rimTint[0] ), FPlus_SRGBToLinear( rimTint[1] ), FPlus_SRGBToLinear( rimTint[2] ), bHasConstPhongTint ? 1.0f : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 16, c16, 1, true );

			const float c17[4] = {
				bHasConstPhongTint ? FPlus_SRGBToLinear( pTint[0] ) : 1.0f,
				bHasConstPhongTint ? FPlus_SRGBToLinear( pTint[1] ) : 1.0f,
				bHasConstPhongTint ? FPlus_SRGBToLinear( pTint[2] ) : 1.0f,
				flUseBaseAlpha
			};
			pShaderAPI->SetPixelShaderConstant( 17, c17, 1, true );

			const float c18[4] = {
				lightState.m_bStaticLightVertex ? 1.0f : 0.0f,
				lightState.m_bAmbientLight ? 1.0f : 0.0f,
				bUseBumpNormal ? 1.0f : 0.0f,
				bVMTPhong ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 18, c18, 1, true );

			// c19: Extra dynamic texture flags
			const float c19[4] = {
				( bMRAO && iShadingMode == 2 ) ? 1.0f : 0.0f,
				bLightWarp ? 1.0f : 0.0f,
				bPhongExpTex ? 1.0f : 0.0f,
				bDetail ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 19, c19, 1, true );

			pShaderAPI->SetPixelShaderFogParams( 27 );
		}

		Draw();
	}
END_SHADER
