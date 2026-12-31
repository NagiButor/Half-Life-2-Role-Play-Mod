
#include "deferred_includes.h"
#include "hl2rpm_pbr.h"
#include "meridian_surface_air.h"
#include "deferred_decal_vs30.inc"
#include "meridian_facade_ps30.inc"
#include "meridian_fade_vs30.inc"
#include "meridian_fade_ps30.inc"

#include "tier0/memdbgon.h"


extern ConVar r_deferred_pbr, r_deferred_glass_facades;
static ConVar r_deferred_surface_reflection( "r_deferred_surface_reflection", "1", 0,
	"Source mask and BSP reflection detail on metal brushes", true, 0, true, 3 );
static ConVar r_deferred_facade_detail( "r_deferred_facade_detail", "1", 0,
	"Opaque windows: amount of the BSP reflection assigned to that surface", true, 0, true, 6 );
static ConVar r_deferred_facade_debug( "r_deferred_facade_debug", "0", FCVAR_CHEAT,
	"Surface probe diagnostics: 1 capture, 2 box coverage, 3 reflection mask", true, 0, true, 3 );

BEGIN_VS_SHADER( DEFERRED_BRUSH, "" )
	BEGIN_SHADER_PARAMS

		SHADER_PARAM( BUMPMAP, SHADER_PARAM_TYPE_TEXTURE, "", "" )
		SHADER_PARAM( PBR_DAYLIGHT, SHADER_PARAM_TYPE_INTEGER, "0", "Sky modulation of self-illumination: 1 = all faces, 2 = overhead panels" )
		SHADER_PARAM( PBR_NOPUDDLE, SHADER_PARAM_TYPE_INTEGER, "0", "Forbid puddles: 1 = both, 2 = first, 3 = second texture layer" )
		SHADER_PARAM( SSBUMP, SHADER_PARAM_TYPE_BOOL, "", "" )

		SHADER_PARAM( LITFACE, SHADER_PARAM_TYPE_BOOL, "0", "" )
		SHADER_PARAM( PBR_GENERATED_METAL, SHADER_PARAM_TYPE_BOOL, "0", "Automatic metallic map on a legacy masked surface" )
		SHADER_PARAM( PBR_GENERATED_AO, SHADER_PARAM_TYPE_FLOAT, "0", "Mean AO of a generated diffuse-derived cavity mask, zero for authored maps" )
		SHADER_PARAM( DETAILPROP, SHADER_PARAM_TYPE_BOOL, "0", "Detail props supply baked vertex colours instead of lightmap UVs" )
		SHADER_PARAM( BATCHSWAY, SHADER_PARAM_TYPE_INTEGER, "0", "Wind for batched static shadow props" )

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
		SHADER_PARAM( BUMPMASK, SHADER_PARAM_TYPE_TEXTURE, "", "Base normal and moving normal weight" )
		SHADER_PARAM( BUMPTRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "First moving normal" )
		SHADER_PARAM( BUMPTRANSFORM2, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "Second moving normal" )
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
		SHADER_PARAM( FACADE_MASK, SHADER_PARAM_TYPE_INTEGER, "0", "Source reflection mask resolved at load" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Weather sky" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Sky access" )
		SHADER_PARAM( FACADE_CENTER, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "BSP env_cubemap position" )
		SHADER_PARAM( FACADE_MIN, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "BSP probe bounds, minimum" )
		SHADER_PARAM( FACADE_MAX, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "BSP probe bounds, maximum" )
		SHADER_PARAM( PBR_GLASSMASK, SHADER_PARAM_TYPE_INTEGER, "0", "Opaque glass: 0 off, 1 roughness, 2 inverted base alpha, 3 bump alpha, 4 envmap mask red, 5 uniform" )

		// HL2RPM: the detail texture of the stock material (composite: blend mode 0, "mod2x")
		SHADER_PARAM( DETAIL, SHADER_PARAM_TYPE_TEXTURE, "", "detail texture" )
		SHADER_PARAM( DETAILSCALE, SHADER_PARAM_TYPE_FLOAT, "4", "repeats of the detail texture per repeat of the base texture" )
		SHADER_PARAM( DETAILBLENDFACTOR, SHADER_PARAM_TYPE_FLOAT, "1", "how much of the detail texture" )
		SHADER_PARAM( DETAILBLENDMODE, SHADER_PARAM_TYPE_INTEGER, "0", "0 = mod2x (the only one done)" )

		// HL2RPM (Phase 2): packed PBR map (R=AO, G=Roughness, B=Metalness) & ShadingModel override
		SHADER_PARAM( MRAOTEXTURE2, SHADER_PARAM_TYPE_TEXTURE, "", "second layer PBR map: R=AO, G=Roughness, B=Metalness" )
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
		p.iBumpMask = BUMPMASK;
		p.iBumpTransform = BUMPTRANSFORM;
		p.iBumpTransform2 = BUMPTRANSFORM2;
		p.iBumpmap3 = BUMPMAP3;
		p.iBumpmap4 = BUMPMAP4;

		p.iPhongmap = PHONG_MAP;
		p.iMRAO = MRAOTEXTURE;
		p.iMRAO2 = MRAOTEXTURE2;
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
		p.iNoPuddle = PBR_NOPUDDLE;
		p.iDaylight = PBR_DAYLIGHT;
		p.iDetailProp = DETAILPROP;
		p.iGeneratedAO = PBR_GENERATED_AO;
		p.iGeneratedMetal = PBR_GENERATED_METAL;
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

		p.iAlphatestRef = ALPHATESTREFERENCE;
		p.iMultiblend = MULTIBLEND;
		p.iLitface = LITFACE;
		p.iTreeSway = BATCHSWAY;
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
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_LIGHTMAP );
		if ( PARM_DEFINED( BUMPMAP ) )
		{
			// The G-buffer needs a tangent basis for normal mapping but
			// samples only the base irradiance tile on TEXCOORD1. Requesting
			// a directional atlas for synthetic normals wastes three tiles
			// per face and disagrees with classic maps' SURF_BUMPLIGHT.
			SET_FLAGS2( MATERIAL_VAR2_NEEDS_TANGENT_SPACES );
#if DEFCFG_DEFERRED_SHADING != 1
			SET_FLAGS2( MATERIAL_VAR2_LIGHTING_BUMPED_LIGHTMAP );
#endif
		}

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
		const int metal = bDrawToGBuffer && !PARM_SET( PBR_GLASSMASK ) ? AuthoredMetalMask( params ) : 0;
		params[FACADE_MASK]->SetIntValue( metal );
		// In full deferred mode DrawToGBuffer() also returns true on
		// translucent materials. Key the air inputs off real coverage.
		const bool sheet = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) && !IS_FLAG_SET( MATERIAL_VAR_DECAL );
		if ( PARM_SET( PBR_GLASSMASK ) || metal || sheet )
		{
			params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
			params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
			LoadTexture( SKYVIEWLUT );
			LoadTexture( ROOFMAP );
		}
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

		// World overlays are drawn while the compact decal MRT is bound.
		// LightmappedGeneric there wrote an already-lit image into albedo.
		if ( !bTranslucent || bIsDecal )
			return 0;

		// Plain lightmapped sheets (railings, grates, distant silhouettes)
		// have fractional coverage. Their depth is absent from the G-buffer.
		// Keep the authored shader for tools, extra layers and effects.
		if ( !PARM_DEFINED( BASETEXTURE ) || PARM_DEFINED( BASETEXTURE2 ) || PARM_DEFINED( DETAIL ) ||
			PARM_DEFINED( ENVMAP ) || PARM_DEFINED( BUMPMAP ) || PARM_SET( MULTIBLEND ) ||
			PARM_SET( DETAILPROP ) || IS_FLAG_SET( MATERIAL_VAR_ADDITIVE ) ||
			IS_FLAG_SET( MATERIAL_VAR_SELFILLUM ) || IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) ||
			IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR ) || IS_FLAG_SET( MATERIAL_VAR_VERTEXALPHA ) ||
			IS_FLAG_SET( MATERIAL_VAR_MODEL ) || IS_FLAG_SET( MATERIAL_VAR_IGNOREZ ) ||
			IS_FLAG_SET( MATERIAL_VAR_NO_DRAW ) )
			return "LightmappedGeneric";
		IMaterial *mat = params[BASETEXTURE]->GetOwningMaterial();
		return mat && !V_strnicmp( mat->GetName(), "tools/", 6 ) ? "LightmappedGeneric" : 0;
	}

	// Reuse the forward world list. Only submit the surface with the
	// same depth and G-buffer material class as the opaque pass.
	// The engine can assign a different BSP capture to each face of
	// one brush. The camera's probe still supplies the broad lobe.
	// Only request an extra highlight if the original VMT supplies
	// both a mask and a reflective finish. Never infer a mask from
	// the mere presence of an alpha channel on a converted texture.
	int AuthoredMetalMask( IMaterialVar **params )
	{
		if ( !PARM_TEX( ENVMAP ) || PARM_SET( MULTIBLEND ) || PARM_SET( DETAILPROP ) ||
			PARM_TEX( BASETEXTURE2 ) || IS_FLAG_SET( MATERIAL_VAR_SELFILLUM ) ||
			!PARM_DEFINED( PBR_METALNESS ) || PARM_FLOAT( PBR_METALNESS ) < 0.10f )
			return 0;
		ITexture *env = params[ENVMAP]->GetTextureValue();
		if ( !env || !env->IsCubeMap() || env->IsError() || V_strnicmp( env->GetName(), "maps/", 5 ) )
			return 0;
		if ( PARM_TEX( ENVMAPMASK ) )
			return 1;
		if ( ( IS_FLAG_SET( MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK ) || PARM_SET( NORMALMAPALPHAENVMAPMASK ) )
			&& PARM_TEX( BUMPMAP ) )
			return 2;
		if ( ( IS_FLAG_SET( MATERIAL_VAR_BASEALPHAENVMAPMASK ) || PARM_SET( BASEALPHAENVMAPMASK ) )
			&& !IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) && PARM_TEX( BASETEXTURE ) )
			return 3;
		return 0;
	}

	void DrawFacade( IMaterialVar **params, IShaderShadow *pShaderShadow, IShaderDynamicAPI *pShaderAPI, int mask )
	{
		if ( pShaderShadow )
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->DepthFunc( SHADER_DEPTHFUNC_EQUAL );
			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_ONE, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( DEFCFG_USE_SRGB_CONVERSION != 0 );
			if ( IS_FLAG_SET( MATERIAL_VAR_NOCULL ) )
				pShaderShadow->EnableCulling( false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
			EnableMeridianSurfaceAir( pShaderShadow );
			int dims[] = { 2 };
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_NORMAL, 1, dims, 0 );
			DECLARE_STATIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, false );
			SET_STATIC_VERTEX_SHADER_COMBO( BRUSH_PANE, 0 );
			SET_STATIC_VERTEX_SHADER( deferred_decal_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_facade_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_facade_ps30 );
		}
		else
		{
			static ConVarRef enabled( "r_deferred_ibl_local_cubemap" );
			static ConVarRef corr( "r_deferred_pcc", true );
			static ConVarRef pccDebug( "r_deferred_pcc_debug" ), debug( "r_deferred_reflections_debug" );
			static ConVarRef ssr( "r_deferred_reflections" ), reflect( "r_deferred_reflections_strength" );
			static ConVarRef f0( "r_deferred_reflections_glass_f0" );
			const bool projected = corr.IsValid() && corr.GetInt() > 0;
			const bool metal = mask != 0;
			const deferredLocalProbe_t &local = GetDeferredExt()->GetLocalProbe();
			const float timed = ( local.timed ? local.maxs.w : 0.0f ) + ( local.previous.timed ? local.previous.maxs.w : 0.0f );
			const float amount = ( metal ? r_deferred_surface_reflection : r_deferred_facade_detail ).GetFloat()
				* reflect.GetFloat() * clamp( 1.0f - timed, 0.0f, 1.0f );
			ITexture *tex = PARM_TEX( ENVMAP ) ? params[ENVMAP]->GetTextureValue() : NULL;
			if ( !tex || tex->IsError() || !tex->IsCubeMap() || !r_deferred_pbr.GetBool() || ( !metal && !r_deferred_glass_facades.GetBool() )
				|| !enabled.GetBool() || amount <= 0 || pccDebug.GetBool() || debug.GetBool()
				|| GetDeferredExt()->GetZScale() > 1.5f || V_strnicmp( tex->GetName(), "maps/", 5 ) )
			{
				Draw( false );
				return;
			}
			ITexture *normals = GetDeferredExt()->GetTexture_Normals();
			if ( !normals || normals->IsError() )
			{
				Draw( false );
				return;
			}
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
			SET_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_facade_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_facade_ps30 );
			BindTexture( SHADER_SAMPLER0, ENVMAP );
			BindTexture( SHADER_SAMPLER1, normals );
			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const float exposure = w.bEnabled ? clamp( w.vecSkyZenith.w, 0.04f, 1.15f ) : 1.0f;
			const bool ldr = tex->GetImageFormat() != IMAGE_FORMAT_RGBA16161616F &&
				tex->GetImageFormat() != IMAGE_FORMAT_RGBA16161616 && tex->GetImageFormat() != IMAGE_FORMAT_RGBA32323232F;
			const float mip = clamp( logf( (float)Max( 2, tex->GetActualWidth() ) ) * 1.442695f - 1.0f, 1.0f, 8.0f );
			float c[11][4] = {};
			pShaderAPI->GetWorldSpaceCameraPosition( c[0] );
			c[0][3] = amount;
			c[1][0] = 1.0f / Max( 1, normals->GetActualWidth() );
			c[1][1] = 1.0f / Max( 1, normals->GetActualHeight() );
			c[1][2] = ldr;
			c[1][3] = mip;
			for ( int i = 0; i < 3; ++i )
			{
				c[2][i] = PARM_DEFINED( ENVMAPTINT ) ? params[ENVMAPTINT]->GetVecValue()[i] * exposure : exposure;
				c[3][i] = PARM_DEFINED( FACADE_CENTER ) ? params[FACADE_CENTER]->GetVecValue()[i] : 0.0f;
				c[4][i] = PARM_DEFINED( FACADE_MIN ) ? params[FACADE_MIN]->GetVecValue()[i] : 0.0f;
				c[5][i] = PARM_DEFINED( FACADE_MAX ) ? params[FACADE_MAX]->GetVecValue()[i] : 0.0f;
			}
			c[2][3] = w.bEnabled ? Max( w.vecFogParams.x, 0.0f ) * 0.001442695f : 0.0f;
			c[3][3] = projected && c[5][0] > c[4][0];
			c[6][0] = r_deferred_facade_debug.GetInt();
			c[6][1] = ssr.GetBool() ? 0.65f : 1.0f;
			c[6][2] = f0.GetFloat();
			c[6][3] = 5000.0f;
			c[7][0] = (float)mask;
			c[7][1] = clamp( PARM_FLOAT( ENVMAPCONTRAST ), 0.0f, 1.0f );
			c[7][2] = clamp( PARM_FLOAT( ENVMAPSATURATION ), 0.0f, 2.0f );
			c[7][3] = metal ? clamp( PARM_FLOAT( PBR_METALNESS ), 0.0f, 1.0f ) : 0.0f;
			c[8][0] = c[9][1] = 1.0f;
			if ( metal )
			{
				const int maskParam = mask == 1 ? (int)ENVMAPMASK : mask == 2 ? (int)BUMPMAP : (int)BASETEXTURE;
				BindTexture( SHADER_SAMPLER2, maskParam );
				int xf = mask == 2 ? (int)BUMPTRANSFORM : (int)BASETEXTURETRANSFORM;
				if ( !PARM_DEFINED( xf ) || params[xf]->MatrixIsIdentity() )
					xf = BASETEXTURETRANSFORM;
				if ( PARM_DEFINED( xf ) && params[xf]->GetType() == MATERIAL_VAR_TYPE_MATRIX )
					memcpy( c[8], params[xf]->GetMatrixValue().Base(), sizeof( float ) * 8 );
			}
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );
			BindMeridianSurfaceAir( this, pShaderAPI, true, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
				PARM_TEX( SKYVIEWLUT ) ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
				PARM_TEX( ROOFMAP ) ? params[ROOFMAP]->GetTextureValue() : NULL,
				SHADER_SAMPLER12, metal );
			// The broad IBL pass follows the eye. Subtract its contribution
			// only where it actually samples this surface's cubemap.
			c[10][0] = ( !local.timed && local.pA == tex ? local.maxs.w : 0.0f )
				+ ( !local.previous.timed && local.previous.pA == tex ? local.previous.maxs.w : 0.0f );
			c[10][2] = exposure;
			pShaderAPI->SetPixelShaderConstant( 0, c[0], 11, true );
		}
		Draw();
	}


	// Modulated brush models are sorted with translucent entities. They
	// need a late colour pass: a G-buffer pixel has no fractional opacity.
	void DrawFade( IMaterialVar **params, IShaderShadow *pShaderShadow, IShaderDynamicAPI *pShaderAPI )
	{
		if ( pShaderShadow )
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( DEFCFG_USE_SRGB_CONVERSION != 0 );
			EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			if ( IS_FLAG_SET( MATERIAL_VAR_NOCULL ) )
				pShaderShadow->EnableCulling( false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE );
			EnableMeridianSurfaceAir( pShaderShadow );
			if ( IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) && !IS_FLAG_SET( MATERIAL_VAR_NOFOG ) )
				FogToFogColor();
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 2, NULL, 0 );
			DECLARE_STATIC_VERTEX_SHADER( meridian_fade_vs30 );
			SET_STATIC_VERTEX_SHADER( meridian_fade_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_fade_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_fade_ps30 );
		}
		else
		{
			static ConVarRef baked( "mat_hl2rpm_baked_active" );
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( meridian_fade_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( meridian_fade_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_fade_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_fade_ps30 );
			BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, baked.GetBool() ? TEXTURE_LIGHTMAP : TEXTURE_WHITE );
			SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, BASETEXTURETRANSFORM );
			SetModulationPixelShaderDynamicState_LinearColorSpace( 0 );
			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const bool sheet = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT );
			float c[4][4] = {};
			pShaderAPI->GetWorldSpaceCameraPosition( c[0] );
			if ( !sheet && w.bEnabled )
			{
				c[0][3] = Max( w.vecFogParams.x, 0.0f ) * 0.001442695f;
				for ( int i = 0; i < 4; ++i )
					c[1][i] = w.vecFogColor[i];
			}
			c[2][0] = pShaderAPI->GetLightMapScaleFactor();
			c[2][1] = baked.GetBool() ? 1.0f : 0.0f;
			// Sheets already receive the forward time response in $color.
			c[2][2] = !sheet && w.bEnabled ? clamp( w.vecSkyZenith.w, 0.04f, 1.15f ) : 1.0f;
			if ( IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) )
				c[2][3] = PARM_DEFINED( ALPHATESTREFERENCE ) ? params[ALPHATESTREFERENCE]->GetFloatValue() : 0.5f;
			c[3][0] = sheet ? 1.0f : 0.0f;
			c[3][1] = (float)pShaderAPI->GetPixelFogCombo();
			c[3][2] = IS_FLAG_SET( MATERIAL_VAR_NOFOG ) ? 1.0f : 0.0f;
			pShaderAPI->SetPixelShaderFogParams( 5 );
			pShaderAPI->SetPixelShaderConstant( 1, c[0], 4, true );
			BindMeridianSurfaceAir( this, pShaderAPI, sheet, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
				PARM_TEX( SKYVIEWLUT ) ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
				PARM_TEX( ROOFMAP ) ? params[ROOFMAP]->GetTextureValue() : NULL,
				SHADER_SAMPLER12 );
		}
		Draw();
	}

	HL2RPM_EXTENDED_DRAW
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

		// Reuse the composition snapshot for the alpha-modulated variant.
		// The opaque variant is used only in water and glass subviews.
		const bool fade = !bIsDecal && ( bTranslucent || IsAlphaModulating() ) && PARM_TEX( BASETEXTURE )
			&& !PARM_SET( MULTIBLEND ) && !PARM_SET( DETAILPROP );
		if ( fade )
		{
			if ( pShaderShadow || iDeferredRenderStage == DEFERRED_RENDER_STAGE_FORWARD_ONLY ||
				iDeferredRenderStage == DEFERRED_RENDER_STAGE_COMPOSITION )
				DrawFade( params, pShaderShadow, pShaderAPI );
			else
				Draw( false );
		}
		else if ( pShaderShadow || iDeferredRenderStage == DEFERRED_RENDER_STAGE_COMPOSITION )
		{
			defParms_composite parms_composite;
			SetupParmsComposite( parms_composite );
			DrawPassComposite( parms_composite, this, params, pShaderShadow, pShaderAPI,
				vertexCompression, pDefContext );
		}
		else
			Draw( false );

		const bool facade = PARM_SET( PBR_GLASSMASK );
		const int metal = params[FACADE_MASK]->GetIntValue();
		if ( !fade && ( facade || metal ) && !bTranslucent && !bIsDecal )
		{
			if ( pShaderShadow || iDeferredRenderStage == DEFERRED_RENDER_STAGE_FORWARD_ONLY )
				DrawFacade( params, pShaderShadow, pShaderAPI, metal );
			else
				Draw( false );
		}

		if ( pShaderAPI != NULL && pDefContext->m_bMaterialVarsChanged )
			pDefContext->m_bMaterialVarsChanged = false;
	}

END_SHADER
