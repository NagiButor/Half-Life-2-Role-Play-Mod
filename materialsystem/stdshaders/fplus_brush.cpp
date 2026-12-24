//========= HL2RPM ============================================================//
//
// Purpose: FPLUS_BRUSH - Unified Forward+ Brush / World / Displacement Shader
//          Replaces LightmappedGeneric, WorldVertexTransition, WorldTwoTextureBlend,
//          and ShatteredGlass in Forward+ mode with native MSAA, 4-Cascade CSM,
//          .fpgi Baked ToD SH GI, Dual ToD PCC, 16 Dynamic Lights / 8 Shadowed Lamps,
//          and live-switchable Full Source Phong (0) vs Lightweight Forward+ PBR (1).
//
//=============================================================================//

#include "fplus_shared.h"

#include "fplus_brush_vs30.inc"
#include "fplus_brush_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

BEGIN_VS_SHADER( FPLUS_BRUSH, "HL2RPM Forward+ Unified Brush / World / Displacement Shader" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( ALBEDO, SHADER_PARAM_TYPE_TEXTURE, "", "Base albedo alias" )
		SHADER_PARAM( BASETEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "Second texture for WorldVertexTransition" )
		SHADER_PARAM( FRAME2, SHADER_PARAM_TYPE_INTEGER, "0", "Frame for $basetexture2" )
		SHADER_PARAM( BASETEXTURETRANSFORM2, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "" )
		SHADER_PARAM( HDTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "High-res / delit $basetexture override" )
		SHADER_PARAM( HDTEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "High-res / delit $basetexture2 override" )

		SHADER_PARAM( BUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "", "Normal map or SSBump map" )
		SHADER_PARAM( BUMPFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "Frame for $bumpmap" )
		SHADER_PARAM( BUMPTRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "" )
		SHADER_PARAM( BUMPMAP2, SHADER_PARAM_TYPE_TEXTURE, "", "Second normal map for WVT" )
		SHADER_PARAM( BUMPFRAME2, SHADER_PARAM_TYPE_INTEGER, "0", "Frame for $bumpmap2" )
		SHADER_PARAM( PBRBUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "", "Auto-discovered PBR normal map (Mode 2 PBR only)" )
		SHADER_PARAM( SSBUMP, SHADER_PARAM_TYPE_BOOL, "0", "Self-shadowed bump map" )

		SHADER_PARAM( BLENDMODULATETEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "WVT blend modulation map" )
		SHADER_PARAM( BLENDMASKTRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "" )
		SHADER_PARAM( MASKEDBLENDING, SHADER_PARAM_TYPE_BOOL, "0", "WVT masked blending mode" )
		SHADER_PARAM( SEAMLESS_SCALE, SHADER_PARAM_TYPE_FLOAT, "0.0", "World-space triplanar seamless texture scale" )
		SHADER_PARAM( BASETEXTURENOENVMAP, SHADER_PARAM_TYPE_BOOL, "0", "Disable envmap on layer 1" )
		SHADER_PARAM( BASETEXTURE2NOENVMAP, SHADER_PARAM_TYPE_BOOL, "0", "Disable envmap on layer 2" )

		SHADER_PARAM( DETAIL, SHADER_PARAM_TYPE_TEXTURE, "", "Detail texture" )
		SHADER_PARAM( DETAILFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "Detail frame" )
		SHADER_PARAM( DETAILTEXTURETRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "" )
		SHADER_PARAM( DETAILSCALE, SHADER_PARAM_TYPE_FLOAT, "4.0", "Detail texture repeats" )
		SHADER_PARAM( DETAILBLENDFACTOR, SHADER_PARAM_TYPE_FLOAT, "1.0", "Detail blend weight" )
		SHADER_PARAM( DETAILBLENDMODE, SHADER_PARAM_TYPE_INTEGER, "0", "0=mod2x, 1=add, 2=alpha" )
		SHADER_PARAM( DETAILTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "Detail tint" )

		SHADER_PARAM( ENVMAP, SHADER_PARAM_TYPE_TEXTURE, "", "Stock fallback cubemap" )
		SHADER_PARAM( ENVMAP_A, SHADER_PARAM_TYPE_TEXTURE, "", "ToD PCC cubemap slot A" )
		SHADER_PARAM( ENVMAP_B, SHADER_PARAM_TYPE_TEXTURE, "", "ToD PCC cubemap slot B" )
		SHADER_PARAM( ENVMAP_TOD_BLEND, SHADER_PARAM_TYPE_FLOAT, "-1.0", "Per-material ToD cubemap blend (<0 uses global)" )
		SHADER_PARAM( ENVMAPMASK, SHADER_PARAM_TYPE_TEXTURE, "", "Envmap mask" )
		SHADER_PARAM( ENVMAPMASKFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "Envmap mask frame" )
		SHADER_PARAM( ENVMAPTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "Envmap tint" )
		SHADER_PARAM( ENVMAPCONTRAST, SHADER_PARAM_TYPE_FLOAT, "0.0", "Envmap contrast" )
		SHADER_PARAM( ENVMAPSATURATION, SHADER_PARAM_TYPE_FLOAT, "1.0", "Envmap saturation" )
		SHADER_PARAM( ENVMAPFRESNEL, SHADER_PARAM_TYPE_FLOAT, "0.0", "Envmap Fresnel scale" )
		SHADER_PARAM( FRESNELREFLECTION, SHADER_PARAM_TYPE_FLOAT, "1.0", "Fresnel reflection" )
		SHADER_PARAM( NORMALMAPALPHAENVMAPMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( BASEALPHAENVMAPMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )

		// Lagarde Parallax-Corrected Cubemap parameters (exact Mapbase / hl2rpm_forwardplus.cpp names!)
		SHADER_PARAM( ENVMAPPARALLAX, SHADER_PARAM_TYPE_BOOL, "0", "Enable OBB parallax-corrected cubemap" )
		SHADER_PARAM( ENVMAPPARALLAXOBB1, SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "OBB row 1" )
		SHADER_PARAM( ENVMAPPARALLAXOBB2, SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "OBB row 2" )
		SHADER_PARAM( ENVMAPPARALLAXOBB3, SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "OBB row 3" )
		SHADER_PARAM( ENVMAPORIGIN, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "World-space env_cubemap origin" )

		// Phong / Specular params
		SHADER_PARAM( PHONG, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( PHONGEXPONENT, SHADER_PARAM_TYPE_FLOAT, "16.0", "" )
		SHADER_PARAM( PHONGBOOST, SHADER_PARAM_TYPE_FLOAT, "0.0", "" )
		SHADER_PARAM( PHONGFRESNELRANGES, SHADER_PARAM_TYPE_VEC3, "[0.04 0.5 1.0]", "" )
		SHADER_PARAM( PHONG_EXP, SHADER_PARAM_TYPE_FLOAT, "0.0", "PBR gloss output from InitParmsPBR" )
		SHADER_PARAM( PHONG_EXP2, SHADER_PARAM_TYPE_FLOAT, "0.0", "PBR gloss 2 output from InitParmsPBR" )

		// Self-illumination & alpha
		SHADER_PARAM( SELFILLUMTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "" )
		SHADER_PARAM( SELFILLUM_ENVMAPMASK_ALPHA, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( ALPHATESTREFERENCE, SHADER_PARAM_TYPE_FLOAT, "0.5", "" )
		SHADER_PARAM( COLOR2, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "" )

		// PBR parameters (auto-populated by InitParmsPBR + materials/pbr/*_mrao.vtf auto-discovery)
		SHADER_PARAM( MRAOTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "Packed PBR map: R=AO, G=Roughness, B=Metalness" )
		SHADER_PARAM( PBR_ROUGHNESS, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( PBR_ROUGHNESS2, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( PBR_METALNESS, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( PBR_SPECULAR, SHADER_PARAM_TYPE_FLOAT, "-1.0", "" )
		SHADER_PARAM( PBR_GLOSSMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( PBR_SHADINGMODEL, SHADER_PARAM_TYPE_INTEGER, "-1", "" )
		SHADER_PARAM( PBR_TRANSMISSION, SHADER_PARAM_TYPE_FLOAT, "0.0", "" )
		SHADER_PARAM( PBR_GLASSMASK, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( SURFACEPROP, SHADER_PARAM_TYPE_STRING, "", "" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_LIGHTMAP );
		if ( params[ BUMPMAP ]->IsDefined() )
			SET_FLAGS2( MATERIAL_VAR2_LIGHTING_BUMPED_LIGHTMAP );
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_FLASHLIGHT );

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
		if ( !params[ ALPHATESTREFERENCE ]->IsDefined() )
			params[ ALPHATESTREFERENCE ]->SetFloatValue( 0.5f );
		if ( !params[ ENVMAP_TOD_BLEND ]->IsDefined() )
			params[ ENVMAP_TOD_BLEND ]->SetFloatValue( -1.0f );
		if ( !params[ FRESNELREFLECTION ]->IsDefined() )
			params[ FRESNELREFLECTION ]->SetFloatValue( 1.0f );

		// Auto-populate PBR defaults using HL2RPM's material heuristic table ($surfaceprop / path / $envmap)
		pbrParms_t pbr;
		pbr.bModel = false;
		pbr.iRoughness = PBR_ROUGHNESS;
		pbr.iRoughness2 = PBR_ROUGHNESS2;
		pbr.iMetalness = PBR_METALNESS;
		pbr.iSpecular = PBR_SPECULAR;
		pbr.iGlossMask = PBR_GLOSSMASK;
		pbr.iGloss = PHONG_EXP;
		pbr.iGloss2 = PHONG_EXP2;
		pbr.iShadingModel = PBR_SHADINGMODEL;
		pbr.iTransmission = PBR_TRANSMISSION;
		pbr.iGlassMask = PBR_GLASSMASK;
		pbr.iSurfaceProp = SURFACEPROP;
		pbr.iBaseTexture2 = BASETEXTURE2;
		pbr.iBumpmap = BUMPMAP;
		pbr.iEnvmap = ENVMAP;
		pbr.iEnvmapTint = ENVMAPTINT;
		pbr.iNormalAlphaEnvmapMask = NORMALMAPALPHAENVMAPMASK;
		pbr.iBaseAlphaEnvmapMask = BASEALPHAENVMAPMASK;
		InitParmsPBR( pbr, params, pMaterialName );
	}

	SHADER_INIT
	{
		if ( params[ BASETEXTURE ]->IsDefined() )
			LoadTexture( BASETEXTURE, TEXTUREFLAGS_SRGB );
		if ( params[ HDTEXTURE ]->IsDefined() )
			LoadTexture( HDTEXTURE, TEXTUREFLAGS_SRGB );
		if ( params[ BASETEXTURE2 ]->IsDefined() )
			LoadTexture( BASETEXTURE2, TEXTUREFLAGS_SRGB );
		if ( params[ HDTEXTURE2 ]->IsDefined() )
			LoadTexture( HDTEXTURE2, TEXTUREFLAGS_SRGB );
		if ( params[ BUMPMAP ]->IsDefined() )
			LoadBumpMap( BUMPMAP );
		if ( params[ BUMPMAP2 ]->IsDefined() )
			LoadBumpMap( BUMPMAP2 );
		if ( params[ PBRBUMPMAP ]->IsDefined() )
			LoadBumpMap( PBRBUMPMAP );
		if ( params[ BLENDMODULATETEXTURE ]->IsDefined() )
			LoadTexture( BLENDMODULATETEXTURE );
		if ( params[ DETAIL ]->IsDefined() )
		{
			const int nDetMode = params[ DETAILBLENDMODE ]->IsDefined() ? params[ DETAILBLENDMODE ]->GetIntValue() : 0;
			LoadTexture( DETAIL, ( nDetMode != 0 ) ? TEXTUREFLAGS_SRGB : 0 );
		}
		if ( params[ MRAOTEXTURE ]->IsDefined() )
			LoadTexture( MRAOTEXTURE );
		if ( params[ ENVMAPMASK ]->IsDefined() )
			LoadTexture( ENVMAPMASK );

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
		const bool bBase2 = params[ BASETEXTURE2 ]->IsTexture() || params[ HDTEXTURE2 ]->IsTexture();
		const bool bStockBump = params[ BUMPMAP ]->IsTexture();
		const bool bPBRBump = !bStockBump && params[ PBRBUMPMAP ]->IsTexture();
		const bool bAnyBump = bStockBump || bPBRBump;
		const bool bBump2 = bBase2 && params[ BUMPMAP2 ]->IsTexture();
		const bool bSSBump = bStockBump && params[ SSBUMP ]->IsDefined() && ( params[ SSBUMP ]->GetIntValue() != 0 );
		const bool bBlendMod = bBase2 && params[ BLENDMODULATETEXTURE ]->IsTexture();
		const bool bDetail = params[ DETAIL ]->IsTexture();
		const int nDetailBlendMode = params[ DETAILBLENDMODE ]->IsDefined() ? params[ DETAILBLENDMODE ]->GetIntValue() : 0;
		const bool bMRAO = params[ MRAOTEXTURE ]->IsTexture();
		const bool bEnvMask = !bBase2 && params[ ENVMAPMASK ]->IsTexture();
		const bool bHasVertexColor = bBase2 || bBump2 || IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR );
		const bool bAlphaTest = IS_FLAG_SET( MATERIAL_VAR_ALPHATEST );
		const bool bOrigTranslucent = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT );
		const bool bAlphaMod = IsAlphaModulating();
		const bool bAdditive = IS_FLAG_SET( MATERIAL_VAR_ADDITIVE );
		const bool bTranslucent = ( bOrigTranslucent && !bAlphaTest ) || bAlphaMod || bAdditive;
		const bool bNoCull = IS_FLAG_SET( MATERIAL_VAR_NOCULL );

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
				pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_DECAL );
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

			// Per-material samplers s0..s6
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );

			if ( bBase2 )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, true );
			}
			if ( bAnyBump )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
			}
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, bDetail && ( nDetailBlendMode != 0 ) );
			if ( bBlendMod )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER5, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
			}
			pShaderShadow->EnableTexture( SHADER_SAMPLER6, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );

			// Shared Forward+ samplers s7..s14 (s15 strictly UNUSED!)
			FPlus_SetupSharedShadowSamplers( pShaderShadow, bFlashlight );

			// s12: Valve HDR/LDR Lightmap (TEXTURE_LIGHTMAP_BUMPED or TEXTURE_LIGHTMAP) when !FLASHLIGHT
			if ( !bFlashlight )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER12, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER12, g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE );
			}

			unsigned int vFlags = VERTEX_POSITION | VERTEX_NORMAL;
			if ( bAnyBump )
				vFlags |= VERTEX_TANGENT_SPACE;
			if ( bHasVertexColor )
				vFlags |= VERTEX_COLOR;

			const int numTexCoords = bStockBump ? 3 : 2;
			pShaderShadow->VertexShaderVertexFormat( vFlags, numTexCoords, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( fplus_brush_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( TANGENTSPACE, bAnyBump ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( BUMPED_LM, bStockBump ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( BLENDED, bBase2 ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( BLENDMODULATE, bBlendMod ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( DETAIL, bDetail ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, bHasVertexColor ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER( fplus_brush_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( fplus_brush_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP, bAnyBump ? ( bSSBump ? 2 : 1 ) : 0 );
			SET_STATIC_PIXEL_SHADER_COMBO( BLENDED, bBase2 ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER_COMBO( BLENDMODULATE, bBlendMod ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER_COMBO( ALPHATEST, bAlphaTest ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER_COMBO( NOCULL, bNoCull ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER_COMBO( FLASHLIGHT, bFlashlight ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER( fplus_brush_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const forwardPlusData_t &fp = GetDeferredExt()->GetForwardPlusData();
			const int iShadingMode = clamp( fp.iShadingMode, 0, 2 );
			const int iPixelFog = pShaderAPI->GetPixelFogCombo();
			const bool bUsePBRDelit = ( iShadingMode == 2 && fp.bUsePBRDelit );
			const bool bUseBumpNormal = ( bStockBump || ( bPBRBump && iShadingMode == 2 ) );

			DECLARE_DYNAMIC_VERTEX_SHADER( fplus_brush_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( fplus_brush_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( fplus_brush_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( SHADING_MODE, iShadingMode );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, iPixelFog );
			SET_DYNAMIC_PIXEL_SHADER( fplus_brush_ps30 );

			// Bind per-material textures s0..s6 ($hdtexture & $pbrbumpmap strictly gated to Mode 2 PBR!)
			if ( bUsePBRDelit && params[ HDTEXTURE ]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, HDTEXTURE, FRAME );
			else if ( params[ BASETEXTURE ]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_GREY );

			if ( bBase2 )
			{
				if ( bUsePBRDelit && params[ HDTEXTURE2 ]->IsTexture() )
					BindTexture( SHADER_SAMPLER1, HDTEXTURE2, FRAME2 );
				else if ( params[ BASETEXTURE2 ]->IsTexture() )
					BindTexture( SHADER_SAMPLER1, BASETEXTURE2, FRAME2 );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_GREY );
			}
			if ( bStockBump )
				BindTexture( SHADER_SAMPLER2, BUMPMAP, BUMPFRAME );
			else if ( bPBRBump && iShadingMode == 2 )
				BindTexture( SHADER_SAMPLER2, PBRBUMPMAP );
			else if ( bAnyBump )
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_NORMALMAP_FLAT );

			if ( bBump2 )
				BindTexture( SHADER_SAMPLER3, BUMPMAP2, BUMPFRAME2 );
			else if ( bEnvMask )
				BindTexture( SHADER_SAMPLER3, ENVMAPMASK, ENVMAPMASKFRAME );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );
			if ( bDetail )
				BindTexture( SHADER_SAMPLER4, DETAIL, DETAILFRAME );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_GREY );
			if ( bBlendMod )
				BindTexture( SHADER_SAMPLER5, BLENDMODULATETEXTURE );
			if ( bMRAO && iShadingMode == 2 )
				BindTexture( SHADER_SAMPLER6, MRAOTEXTURE );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER6, TEXTURE_WHITE );

			// Bind Valve Lightmap on s12 ONLY (all 4 bump basis pages share the single atlas texture;
			// TEXTURE_LIGHTMAP_BUMPED would redundantly bind/clobber s13 & s14!)
			if ( !bFlashlight )
			{
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER12, TEXTURE_LIGHTMAP );
			}

			// Vertex shader texture transforms
			SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, BASETEXTURETRANSFORM );
			if ( bBase2 )
				SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, BASETEXTURETRANSFORM2 );
			if ( bBlendMod )
				SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_4, BLENDMASKTRANSFORM );
			if ( bDetail )
			{
				if ( params[ DETAILTEXTURETRANSFORM ]->IsDefined() )
					SetVertexShaderTextureScaledTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_6, DETAILTEXTURETRANSFORM, DETAILSCALE );
				else
					SetVertexShaderTextureScaledTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_6, BASETEXTURETRANSFORM, DETAILSCALE );
			}
			if ( bAnyBump )
			{
				if ( params[ BUMPTRANSFORM ]->IsDefined() )
					SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_8, BUMPTRANSFORM );
				else
					SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_8, BASETEXTURETRANSFORM );
			}

			// Upload shared Forward+ textures & constants (s7..s14, c32..c207)
			FPlus_BindAndCommitSharedState( this, pShaderAPI, params, bFlashlight, ENVMAP, ENVMAP_A, ENVMAP_B );

			// c0: $color2 tint (ComputeModulationColor on c14 already includes $color, $alpha & entity modulation!)
			float col2[3] = { 1.0f, 1.0f, 1.0f };
			if ( params[ COLOR2 ]->IsDefined() ) params[ COLOR2 ]->GetVecValue( col2, 3 );
			const float c0[4] = {
				FPlus_SRGBToLinear( col2[0] ),
				FPlus_SRGBToLinear( col2[1] ),
				FPlus_SRGBToLinear( col2[2] ),
				1.0f
			};
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );

			// c1: AlphaTest & SelfIllum & mask flags
			const bool bSelfIllum = IS_FLAG_SET( MATERIAL_VAR_SELFILLUM );
			const bool bSIEnvAlpha = bSelfIllum && bEnvMask && ( params[ SELFILLUM_ENVMAPMASK_ALPHA ]->GetIntValue() != 0 );
			const float flAlphaRef = params[ ALPHATESTREFERENCE ]->GetFloatValue();
			const float c1[4] = {
				( flAlphaRef > 0.0f ) ? flAlphaRef : 0.5f,
				bSIEnvAlpha ? 2.0f : ( bSelfIllum ? 1.0f : 0.0f ),
				bBump2 ? 1.0f : 0.0f,
				bEnvMask ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1, true );

			// c2: SelfIllumTint + DetailBlendFactor
			float siTint[3] = { 1.0f, 1.0f, 1.0f };
			params[ SELFILLUMTINT ]->GetVecValue( siTint, 3 );
			const float c2[4] = {
				FPlus_SRGBToLinear( siTint[0] ),
				FPlus_SRGBToLinear( siTint[1] ),
				FPlus_SRGBToLinear( siTint[2] ),
				bDetail ? params[ DETAILBLENDFACTOR ]->GetFloatValue() : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1, true );

			// c3: DetailTint (RAW LINEAR on LightmappedGeneric!) + DetailBlendMode
			float detTint[3] = { 1.0f, 1.0f, 1.0f };
			params[ DETAILTINT ]->GetVecValue( detTint, 3 );
			const float c3[4] = {
				detTint[0],
				detTint[1],
				detTint[2],
				(float)nDetailBlendMode
			};
			pShaderAPI->SetPixelShaderConstant( 3, c3, 1, true );

			// c4 & c5: PBR params (initialized by InitParmsPBR!)
			const float r1 = clamp( 1.0f - params[ PHONG_EXP ]->GetFloatValue(), 0.04f, 1.0f );
			const float r2 = bBase2 ? clamp( 1.0f - params[ PHONG_EXP2 ]->GetFloatValue(), 0.04f, 1.0f ) : r1;
			const float metal = clamp( params[ PBR_METALNESS ]->GetFloatValue(), 0.0f, 1.0f );
			const float specF0 = 0.04f * clamp( params[ PBR_SPECULAR ]->GetFloatValue(), 0.0f, 4.0f );
			const float c4[4] = { r1, r2, metal, specF0 };
			pShaderAPI->SetPixelShaderConstant( 4, c4, 1, true );

			const bool bBaseAlphaEnv = IS_FLAG_SET( MATERIAL_VAR_BASEALPHAENVMAPMASK ) || ( params[ BASEALPHAENVMAPMASK ]->GetIntValue() != 0 );
			const bool bNormAlphaEnv = bStockBump && ( IS_FLAG_SET( MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK ) || ( params[ NORMALMAPALPHAENVMAPMASK ]->GetIntValue() != 0 ) );
			const float c5[4] = {
				(float)Max( params[ PBR_SHADINGMODEL ]->GetIntValue(), 0 ),
				clamp( params[ PBR_TRANSMISSION ]->GetFloatValue(), 0.0f, 1.0f ),
				( bUseBumpNormal && !bSSBump && params[ PBR_GLOSSMASK ]->GetIntValue() != 0 ) ? 1.0f : 0.0f,
				bBaseAlphaEnv ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 5, c5, 1, true );

			// c6: Phong params — Mode 0 (Vanilla) = ZERO synthetic Phong; Mode 1 (Source Phong) = authored or subtle bumped Phong!
			const bool bVMTPhong = ( params[ PHONG ]->GetIntValue() != 0 );
			float flPhongExp = Max( params[ PHONGEXPONENT ]->GetFloatValue(), 1.0f );
			float flPhongBoost = 0.0f;
			if ( iShadingMode == 1 )
			{
				if ( bVMTPhong )
				{
					flPhongBoost = Max( params[ PHONGBOOST ]->GetFloatValue(), 0.0f );
				}
				else if ( bStockBump )
				{
					// Subtle, energy-conservative Source Blinn-Phong on bumped brushes (never chrome-plastic!)
					flPhongExp = clamp( 14.0f + params[ PHONG_EXP ]->GetFloatValue() * 32.0f, 14.0f, 48.0f );
					flPhongBoost = 0.22f;
				}
			}
			const float c6[4] = {
				flPhongExp,
				flPhongBoost,
				bNormAlphaEnv ? 1.0f : 0.0f,
				( params[ PBR_GLASSMASK ]->GetIntValue() != 0 ) ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 6, c6, 1, true );

			// c7: Fresnel ranges + exact Valve $fresnelreflection (default 1.0!)
			float fresRanges[3] = { 0.04f, 0.5f, 1.0f };
			params[ PHONGFRESNELRANGES ]->GetVecValue( fresRanges, 3 );
			const float flFresnelRefl = clamp( params[ FRESNELREFLECTION ]->GetFloatValue(), 0.0f, 1.0f );
			const float c7[4] = { fresRanges[0], fresRanges[1], fresRanges[2], flFresnelRefl };
			pShaderAPI->SetPixelShaderConstant( 7, c7, 1, true );

			// c8: Envmap tint (RAW LINEAR on LightmappedGeneric!) + hasEnvmap
			float envTint[3] = { 1.0f, 1.0f, 1.0f };
			params[ ENVMAPTINT ]->GetVecValue( envTint, 3 );
			const bool bHasEnvmap = params[ ENVMAP ]->IsTexture() || params[ ENVMAP_A ]->IsTexture();
			const float c8[4] = {
				envTint[0],
				envTint[1],
				envTint[2],
				bHasEnvmap ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 8, c8, 1, true );

			// c9: Envmap contrast/sat + per-material ToD blend + hasParallax
			const bool bHasParallax = ( params[ ENVMAPPARALLAX ]->GetIntValue() != 0 );
			const float c9[4] = {
				params[ ENVMAPCONTRAST ]->GetFloatValue(),
				params[ ENVMAPSATURATION ]->GetFloatValue(),
				params[ ENVMAP_TOD_BLEND ]->GetFloatValue(),
				bHasParallax ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 9, c9, 1, true );

			// c10..c13: PCC origin + wetnessMask + OBB rows 1..3
			float cmOrig[3] = { 0.0f, 0.0f, 0.0f };
			params[ ENVMAPORIGIN ]->GetVecValue( cmOrig, 3 );
			const float c10[4] = { cmOrig[0], cmOrig[1], cmOrig[2], ( bOrigTranslucent || bAdditive ) ? 0.0f : 1.0f };
			pShaderAPI->SetPixelShaderConstant( 10, c10, 1, true );
			pShaderAPI->SetPixelShaderConstant( 11, params[ ENVMAPPARALLAXOBB1 ]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 12, params[ ENVMAPPARALLAXOBB2 ]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 13, params[ ENVMAPPARALLAXOBB3 ]->GetVecValue(), 1, true );

			// c14: Dynamic entity color/alpha modulation + $color/$alpha (linearized)
			SetModulationPixelShaderDynamicState_LinearColorSpace( 14 );

			const float flUseBaseAlpha = ( bOrigTranslucent || bAlphaTest ) ? 1.0f : 0.0f;
			const float flSeamlessScale = Max( params[ SEAMLESS_SCALE ]->GetFloatValue(), 0.0f );
			const float c15[4] = {
				( bMRAO && iShadingMode == 2 ) ? 1.0f : 0.0f,
				flUseBaseAlpha,
				flSeamlessScale,
				bStockBump ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 15, c15, 1, true );

			const float c16[4] = {
				bUseBumpNormal ? 1.0f : 0.0f,
				( params[ BASETEXTURENOENVMAP ]->GetIntValue() != 0 ) ? 1.0f : 0.0f,
				( params[ BASETEXTURE2NOENVMAP ]->GetIntValue() != 0 ) ? 1.0f : 0.0f,
				( params[ MASKEDBLENDING ]->GetIntValue() != 0 ) ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 16, c16, 1, true );

			pShaderAPI->SetPixelShaderFogParams( 27 );
		}

		Draw();
	}
END_SHADER
