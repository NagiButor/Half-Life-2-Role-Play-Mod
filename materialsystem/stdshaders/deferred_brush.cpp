
#include "deferred_includes.h"
#include "hl2rpm_pbr.h"

#include "tier0/memdbgon.h"


BEGIN_VS_SHADER( DEFERRED_BRUSH, "" )
	BEGIN_SHADER_PARAMS

		SHADER_PARAM( BUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( SSBUMP, SHADER_PARAM_TYPE_BOOL, "", "" )

		SHADER_PARAM( LITFACE, SHADER_PARAM_TYPE_BOOL, "0", "" )

		SHADER_PARAM( PHONG_SCALE, SHADER_PARAM_TYPE_FLOAT, "", "" )
		SHADER_PARAM( PHONG_EXP, SHADER_PARAM_TYPE_FLOAT, "", "" )
		SHADER_PARAM( PHONG_EXP2, SHADER_PARAM_TYPE_FLOAT, "", "" )
		SHADER_PARAM( PHONG_MAP, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( PHONG_FRESNEL, SHADER_PARAM_TYPE_BOOL, "", "" )

		SHADER_PARAM( FRESNELRANGES, SHADER_PARAM_TYPE_VEC3, "", "" )
		SHADER_PARAM( ALPHATESTREFERENCE, SHADER_PARAM_TYPE_FLOAT, "", "" )

		SHADER_PARAM( ENVMAP, SHADER_PARAM_TYPE_TEXTURE, "shadertest/shadertest_env", "envmap" )
		SHADER_PARAM( ENVMAPTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "envmap tint" )
		SHADER_PARAM( ENVMAPCONTRAST, SHADER_PARAM_TYPE_FLOAT, "0.0", "contrast 0 == normal 1 == color*color" )
		SHADER_PARAM( ENVMAPSATURATION, SHADER_PARAM_TYPE_FLOAT, "1.0", "saturation 0 == greyscale 1 == normal" )
		SHADER_PARAM( ENVMAPMASK, SHADER_PARAM_TYPE_TEXTURE, "shadertest/shadertest_envmask", "envmap mask" )

		SHADER_PARAM( SELFILLUMTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "Self-illumination tint" )
		SHADER_PARAM( SELFILLUM_ENVMAPMASK_ALPHA, SHADER_PARAM_TYPE_BOOL, "0", "defines that self illum value comes from env map mask alpha" )
		SHADER_PARAM( SELFILLUMFRESNEL, SHADER_PARAM_TYPE_BOOL, "0", "Self illum fresnel" )
		SHADER_PARAM( SELFILLUMMASK, SHADER_PARAM_TYPE_TEXTURE, "shadertest/BaseTexture", "If we bind a texture here, it overrides base alpha (if any) for self illum" )

		SHADER_PARAM( BASETEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( BUMPMAP2, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( ENVMAPMASK2, SHADER_PARAM_TYPE_TEXTURE, "shadertest/shadertest_envmask", "envmap mask" )
		SHADER_PARAM( BLENDMODULATETEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "texture to use r/g channels for blend range for" )
		SHADER_PARAM( BLENDMASKTRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "$blendmodulatetexture texcoord transform" )

		SHADER_PARAM( MULTIBLEND, SHADER_PARAM_TYPE_BOOL, "", "" )
		SHADER_PARAM( BASETEXTURE3, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( BASETEXTURE4, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( BUMPMAP3, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( BUMPMAP4, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( BLENDMODULATETEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "texture to use r/g channels for blend range for" )
		SHADER_PARAM( BLENDMODULATETEXTURE3, SHADER_PARAM_TYPE_TEXTURE, "", "texture to use r/g channels for blend range for" )
		SHADER_PARAM( BLENDMASKTRANSFORM2, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "$blendmodulatetexture texcoord transform" )
		SHADER_PARAM( BLENDMASKTRANSFORM3, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "$blendmodulatetexture texcoord transform" )

		SHADER_PARAM( ENVMAPPARALLAX, SHADER_PARAM_TYPE_MATRIX, "[1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1]", "" )
		SHADER_PARAM( ENVMAPORIGIN, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "The world space position of the env_cubemap being corrected" )

		// HL2RPM (PBR, hl2rpm_pbr.h): what the material may say, and what the stock material says
		SHADER_PARAM( PBR_ROUGHNESS, SHADER_PARAM_TYPE_FLOAT, "-1", "0 (a mirror) .. 1 (matte); not set = by what the material is made of" )
		SHADER_PARAM( PBR_METALNESS, SHADER_PARAM_TYPE_FLOAT, "-1", "0 .. 1" )
		SHADER_PARAM( PBR_SPECULAR, SHADER_PARAM_TYPE_FLOAT, "-1", "the mirror reflection of the non-metal, 1 = 4 %" )
		SHADER_PARAM( PBR_GLOSSMASK, SHADER_PARAM_TYPE_BOOL, "", "the alpha of the bump map scales the gloss" )
		SHADER_PARAM( SURFACEPROP, SHADER_PARAM_TYPE_STRING, "", "" )
		SHADER_PARAM( NORMALMAPALPHAENVMAPMASK, SHADER_PARAM_TYPE_BOOL, "", "" )
		SHADER_PARAM( BASEALPHAENVMAPMASK, SHADER_PARAM_TYPE_BOOL, "", "" )
		SHADER_PARAM( PBR_ROUGHNESS2, SHADER_PARAM_TYPE_FLOAT, "-1", "$pbr_roughness of $basetexture2" )

		// HL2RPM: the relief (parallax occlusion mapping) and the light through thin things
		SHADER_PARAM( POM_HEIGHTMAP, SHADER_PARAM_TYPE_TEXTURE, "", "the height map of the relief (the client makes one of the bump map)" )
		SHADER_PARAM( POM_SCALE, SHADER_PARAM_TYPE_FLOAT, "", "the depth of the relief in repeats of the texture; not set = by what the material is" )
		SHADER_PARAM( POM_TEXTURERELIEF, SHADER_PARAM_TYPE_BOOL, "0", "the relief (and the bump map) are made of the texture itself: shallower" )
		SHADER_PARAM( POM_HEIGHTMAP2, SHADER_PARAM_TYPE_TEXTURE, "", "a blend: the height map of the relief of its second layer" )
		SHADER_PARAM( POM_TEXTURERELIEF2, SHADER_PARAM_TYPE_BOOL, "0", "a blend: the relief and $bumpmap2 are made of $basetexture2 (on its $basetexturetransform2)" )
		SHADER_PARAM( BASETEXTURETRANSFORM2, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "$basetexture2 texcoord transform" )
		// HL2RPM: the higher resolution versions of the textures (materials/hd, set by the client)
		SHADER_PARAM( HDTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "a higher resolution $basetexture (sampled with the same coordinates)" )
		SHADER_PARAM( HDTEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "a higher resolution $basetexture2" )
		SHADER_PARAM( PBR_TRANSMISSION, SHADER_PARAM_TYPE_FLOAT, "0", "0 .. 1: how much light shines through (grass, cloth)" )
		SHADER_PARAM( PBR_GLASSMASK, SHADER_PARAM_TYPE_BOOL, "0", "glass in the texture where its envmap mask is (set by the client: its gloss map, the weather pass mirrors for it)" )

		// HL2RPM: the detail texture of the stock material (composite: blend mode 0, "mod2x")
		SHADER_PARAM( DETAIL, SHADER_PARAM_TYPE_TEXTURE, "", "detail texture" )
		SHADER_PARAM( DETAILSCALE, SHADER_PARAM_TYPE_FLOAT, "4", "repeats of the detail texture per repeat of the base texture" )
		SHADER_PARAM( DETAILBLENDFACTOR, SHADER_PARAM_TYPE_FLOAT, "1", "how much of the detail texture" )
		SHADER_PARAM( DETAILBLENDMODE, SHADER_PARAM_TYPE_INTEGER, "0", "0 = mod2x (the only one done)" )

		// HL2RPM (Phase 2): packed PBR map (R=AO, G=Roughness, B=Metalness) & ShadingModel override
		SHADER_PARAM( MRAOTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "packed PBR map: R=AO, G=Roughness, B=Metalness" )
		SHADER_PARAM( PBR_SHADINGMODEL, SHADER_PARAM_TYPE_INTEGER, "-1", "G-Buffer shading model ID (-1=auto, 0=Default, 1=Foliage, 2=Skin, 3=Cloth, 4=Eye, 5=GlassFacade)" )

	END_SHADER_PARAMS

	void SetupParmsGBuffer( defParms_gBuffer &p )
	{
		p.bModel = false;

		p.iAlbedo = BASETEXTURE;
		p.iAlbedoHD = HDTEXTURE;
		p.iAlbedo2HD = HDTEXTURE2;
#if DEFCFG_DEFERRED_SHADING == 1
		p.iAlbedo2 = BASETEXTURE2;
		p.iAlbedo3 = BASETEXTURE3;
		p.iAlbedo4 = BASETEXTURE4;
#endif
		p.iBumpmap = BUMPMAP;
		p.iBumpmap2 = BUMPMAP2;
		p.iBumpmap3 = BUMPMAP3;
		p.iBumpmap4 = BUMPMAP4;

		p.iPhongmap = PHONG_MAP;
		p.iMRAO = MRAOTEXTURE;
		p.iDetail = DETAIL;
		p.iDetailScale = DETAILSCALE;
		p.iDetailBlendFactor = DETAILBLENDFACTOR;
		p.iDetailBlendMode = DETAILBLENDMODE;

		p.iMetalness = PBR_METALNESS;
		p.iSpecular = PBR_SPECULAR;
		p.iTransmission = PBR_TRANSMISSION;
		p.iGlassMask = PBR_GLASSMASK;
		p.iShadingModel = PBR_SHADINGMODEL;
		p.iBaseAlphaEnvmapMask = BASEALPHAENVMAPMASK;

		p.iSelfIllumTint = SELFILLUMTINT;
		p.iSelfIllumMask = SELFILLUMMASK;
		p.iSelfIllumMaskInEnvmapAlpha = SELFILLUM_ENVMAPMASK_ALPHA;
		p.iEnvmapMask = ENVMAPMASK;

		p.iAlphatestRef = ALPHATESTREFERENCE;
		p.iLitface = LITFACE;
		p.iPhongExp = PHONG_EXP;
		p.iPhongExp2 = PHONG_EXP2;
		p.iGlossMask = PBR_GLOSSMASK;
		p.iSSBump = SSBUMP;
		p.iPomHeightmap = POM_HEIGHTMAP;
		p.iPomScale = POM_SCALE;
		p.iPomHeightmap2 = POM_HEIGHTMAP2;
		p.iPomTextureRelief2 = POM_TEXTURERELIEF2;
		p.iBaseTransform2 = BASETEXTURETRANSFORM2;

		p.iMultiblend = MULTIBLEND;
		p.iBlendmodulate = BLENDMODULATETEXTURE;
		p.iBlendmodulate2 = BLENDMODULATETEXTURE2;
		p.iBlendmodulate3 = BLENDMODULATETEXTURE3;
		p.iBlendmodulateTransform = BLENDMASKTRANSFORM;
		p.iBlendmodulateTransform2 = BLENDMASKTRANSFORM2;
		p.iBlendmodulateTransform3 = BLENDMASKTRANSFORM3;
	}

	void SetupParmsShadow( defParms_shadow &p )
	{
		p.bModel = false;
		p.iAlbedo = BASETEXTURE;
		p.iAlbedo2 = BASETEXTURE2;
	p.iAlbedo3 = BASETEXTURE3;
	p.iAlbedo4 = BASETEXTURE4;
		p.iAlbedo3 = BASETEXTURE3;
		p.iAlbedo4 = BASETEXTURE4;

		p.iAlphatestRef = ALPHATESTREFERENCE;
		p.iMultiblend = MULTIBLEND;
		p.iLitface = LITFACE;
	}

	void SetupParmsComposite( defParms_composite &p )
	{
		p.bModel = false;
		p.iAlbedo = BASETEXTURE;
		p.iAlbedo2 = BASETEXTURE2;
		p.iAlbedoHD = HDTEXTURE;
		p.iAlbedo2HD = HDTEXTURE2;

		p.iEnvmap = ENVMAP;
		p.iEnvmapMask = ENVMAPMASK;
		p.iEnvmapMask2 = ENVMAPMASK2;
		p.iBumpmap = BUMPMAP;
		p.iEnvmapTint = ENVMAPTINT;
		p.iEnvmapContrast = ENVMAPCONTRAST;
		p.iEnvmapSaturation = ENVMAPSATURATION;

		p.iSelfIllumTint = SELFILLUMTINT;
		p.iSelfIllumMaskInEnvmapAlpha = SELFILLUM_ENVMAPMASK_ALPHA;
		p.iSelfIllumFresnelModulate = SELFILLUMFRESNEL;
		p.iSelfIllumMask = SELFILLUMMASK;

		p.iAlphatestRef = ALPHATESTREFERENCE;

		p.iPhongScale = PHONG_SCALE;
		p.iPhongFresnel = PHONG_FRESNEL;
		p.iMetalness = PBR_METALNESS;
		p.iSpecular = PBR_SPECULAR;
		p.iPomHeightmap = POM_HEIGHTMAP;
		p.iPomScale = POM_SCALE;
		p.iPomHeightmap2 = POM_HEIGHTMAP2;
		p.iPomTextureRelief2 = POM_TEXTURERELIEF2;
		p.iBaseTransform2 = BASETEXTURETRANSFORM2;
		p.iTransmission = PBR_TRANSMISSION;
		p.iGlassMask = PBR_GLASSMASK;

		p.iBlendmodulate = BLENDMODULATETEXTURE;
	p.iBlendmodulate2 = BLENDMODULATETEXTURE2;
	p.iBlendmodulate3 = BLENDMODULATETEXTURE3;
		p.iBlendmodulateTransform = BLENDMASKTRANSFORM;
	p.iBlendmodulateTransform2 = BLENDMASKTRANSFORM2;
	p.iBlendmodulateTransform3 = BLENDMASKTRANSFORM3;
	p.iMultiblend = MULTIBLEND;

		p.iFresnelRanges = FRESNELRANGES;

		p.iDetail = DETAIL;
		p.iDetailScale = DETAILSCALE;
		p.iDetailBlendFactor = DETAILBLENDFACTOR;
		p.iDetailBlendMode = DETAILBLENDMODE;

		p.iEnvmapParallax = ENVMAPPARALLAX;
		p.iEnvmapOrigin = ENVMAPORIGIN;
	}

	bool DrawToGBuffer( IMaterialVar **params )
	{
#if DEFCFG_DEFERRED_SHADING == 1
		return true;
#else
		const bool bIsDecal = IS_FLAG_SET( MATERIAL_VAR_DECAL );
		const bool bTranslucent = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT );

		return !bTranslucent && !bIsDecal;
#endif
	}

	SHADER_INIT_PARAMS()
	{
		// for fallback shaders
		// SWARMS VBSP BETTER FUCKING CALL MODINIT NOW
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_LIGHTMAP );
		if ( PARM_DEFINED( BUMPMAP ) )
			SET_FLAGS2( MATERIAL_VAR2_LIGHTING_BUMPED_LIGHTMAP );

		// HL2RPM (PBR): roughness, metalness and specular level of what the material is made of
		{
			pbrParms_t pbr;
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

		// HL2RPM: the depth of the relief, by what the material is
		if ( PARM_DEFINED( POM_HEIGHTMAP ) && !PARM_DEFINED( POM_SCALE ) )
		{
			// (a relief guessed from the texture is less sure of itself than one of a bump map: its
			// slopes are of the texture's shading, stretched they smear the texture - shallower)
			const bool bGuessed = PARM_DEFINED( POM_TEXTURERELIEF ) && params[ POM_TEXTURERELIEF ]->GetIntValue() != 0;
			params[ POM_SCALE ]->SetFloatValue( PBR_GetReliefDepth( pMaterialName ) * ( bGuessed ? 0.6f : 1.0f ) );
		}

		const bool bDrawToGBuffer = DrawToGBuffer( params );

		if ( bDrawToGBuffer )
		{
			defParms_gBuffer parms_gbuffer;
			SetupParmsGBuffer( parms_gbuffer );
			InitParmsGBuffer( parms_gbuffer, this, params );

			defParms_shadow parms_shadow;
			SetupParmsShadow( parms_shadow );
			InitParmsShadowPass( parms_shadow, this, params );
		}

		defParms_composite parms_composite;
		SetupParmsComposite( parms_composite );
		InitParmsComposite( parms_composite, this, params );
	}

	SHADER_INIT
	{
		const bool bDrawToGBuffer = DrawToGBuffer( params );

		if ( bDrawToGBuffer )
		{
			defParms_gBuffer parms_gbuffer;
			SetupParmsGBuffer( parms_gbuffer );
			InitPassGBuffer( parms_gbuffer, this, params );

			defParms_shadow parms_shadow;
			SetupParmsShadow( parms_shadow );
			InitPassShadowPass( parms_shadow, this, params );
		}

		defParms_composite parms_composite;
		SetupParmsComposite( parms_composite );
		InitPassComposite( parms_composite, this, params );
	}

	SHADER_FALLBACK
	{
		if ( !GetDeferredExt()->IsDeferredLightingEnabled() )
		{
			if ( PARM_SET( MULTIBLEND ) )
				return "MultiBlend";

			return "LightmappedGeneric";
		}

		const bool bTranslucent = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT );
		const bool bIsDecal = IS_FLAG_SET( MATERIAL_VAR_DECAL );
		const bool bVertexFadedOverlay = IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR ) && IS_FLAG_SET( MATERIAL_VAR_VERTEXALPHA );

		if ( bTranslucent && ( !bIsDecal || bVertexFadedOverlay ) )
			return "LightmappedGeneric";

		return 0;
	}

	SHADER_DRAW
	{
		if ( pShaderAPI != NULL && *pContextDataPtr == NULL )
			*pContextDataPtr = new CDeferredPerMaterialContextData();

		CDeferredPerMaterialContextData *pDefContext = reinterpret_cast< CDeferredPerMaterialContextData* >(*pContextDataPtr);

		const int iDeferredRenderStage = pShaderAPI ?
			pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE )
			: DEFERRED_RENDER_STAGE_INVALID;

		const bool bDrawToGBuffer = DrawToGBuffer( params );
		const bool bIsDecal = IS_FLAG_SET( MATERIAL_VAR_DECAL );
		const bool bTranslucent = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT );

		Assert( pShaderAPI == NULL ||
			iDeferredRenderStage != DEFERRED_RENDER_STAGE_INVALID );

		if ( bDrawToGBuffer && ( !bTranslucent || bIsDecal ) )
		{
			const int iTargetGBufStage = bIsDecal ? DEFERRED_RENDER_STAGE_GBUFFER_DECALS : DEFERRED_RENDER_STAGE_GBUFFER;
			if ( pShaderShadow != NULL ||
				iDeferredRenderStage == iTargetGBufStage )
			{
				defParms_gBuffer parms_gbuffer;
				SetupParmsGBuffer( parms_gbuffer );
				DrawPassGBuffer( parms_gbuffer, this, params, pShaderShadow, pShaderAPI,
					vertexCompression, pDefContext );
			}
			else
				Draw(false);

			if ( !bIsDecal )
			{
				if ( pShaderShadow != NULL ||
					iDeferredRenderStage == DEFERRED_RENDER_STAGE_SHADOWPASS )
				{
					defParms_shadow parms_shadow;
					SetupParmsShadow( parms_shadow );
					DrawPassShadowPass( parms_shadow, this, params, pShaderShadow, pShaderAPI,
						vertexCompression, pDefContext );
				}
				else
					Draw(false);
			}
		}

		// Kept active for planar water/glass reflection & refraction sub-views (never called for main opaque world)
		if ( pShaderShadow != NULL ||
			iDeferredRenderStage == DEFERRED_RENDER_STAGE_COMPOSITION )
		{
			defParms_composite parms_composite;
			SetupParmsComposite( parms_composite );
			DrawPassComposite( parms_composite, this, params, pShaderShadow, pShaderAPI,
				vertexCompression, pDefContext );
		}
		else
			Draw(false);

		if ( pShaderAPI != NULL && pDefContext->m_bMaterialVarsChanged )
			pDefContext->m_bMaterialVarsChanged = false;
	}

END_SHADER
