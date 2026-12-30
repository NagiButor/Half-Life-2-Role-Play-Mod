
#include "deferred_includes.h"
#include "deferred_albedo.h"
#include "hl2rpm_pbr.h"
#include "lighting_helper.h"
#include "meridian_atmosphere.h"

#include "composite_vs30.inc"
#include "composite_ps30.inc"

#include "tier0/memdbgon.h"

static CCommandBufferBuilder< CFixedCommandStorageBuffer< 2048 > > tmpBuf;

ConVar building_cubemaps( "building_cubemaps", "0" );

// HL2RPM dev: white albedo - the composite shows the lighting only (temporal stability tests:
// without the textures motion aliasing doesn't hide light flicker)
// HL2RPM: MSAA - the fragments of the triangles that don't own a pixel's center take the light
// of a neighbouring pixel of their own surface (composite_ps30). Off: MSAA doesn't work in the
// deferred view yet (mat_antialias changes nothing - one fragment per pixel, see r_deferred_fxaa),
// the lookup only cost a depth fetch per pixel.
static ConVar r_deferred_msaa_light( "r_deferred_msaa_light", "0", 0,
	"Deferred composite: with MSAA, edge fragments take the light of a neighbour pixel of their own surface (less crawling on thin geometry)" );

// HL2RPM (PBR): the mirror reflection of the opaque deferred materials (composite_ps30, hl2rpm_pbr.h)
ConVar r_deferred_pbr( "r_deferred_pbr", "1", FCVAR_ARCHIVE,
	"Physically based materials: surfaces mirror the sun, the lamps and the light around them by their roughness and metalness (0 = the matte materials of before)" );
ConVar r_deferred_pbr_specular( "r_deferred_pbr_specular", "1.0", FCVAR_ARCHIVE,
	"PBR: scale of everything the surfaces mirror", true, 0.0f, true, 4.0f );
ConVar r_deferred_pbr_cavity( "r_deferred_pbr_cavity", "0.7", 0,
	"PBR: how much the dark texels of a texture (cracks, dirt, seams) mirror less", true, 0.0f, true, 1.0f );
ConVar r_deferred_pbr_cavity_white( "r_deferred_pbr_cavity_white", "0.3", 0,
	"PBR: the albedo brightness (linear) from which a texel mirrors fully", true, 0.02f, true, 1.0f );
ConVar r_deferred_pbr_debug( "r_deferred_pbr_debug", "0", FCVAR_CHEAT, "PBR: 1 = only what the surfaces mirror, 2 = only what they scatter" );
static ConVar r_deferred_pbr_metal_diffuse( "r_deferred_pbr_metal_diffuse", "0.7", 0,
	"PBR: how much of its diffuse color a full metal loses", true, 0.0f, true, 1.0f );

// HL2RPM: $envmap without a cubemap to show (composite_ps30)
static ConVar r_deferred_envmap_fallback( "r_deferred_envmap_fallback", "0.7", FCVAR_ARCHIVE,
	"$envmap materials whose cubemap is missing (maps without built cubemaps, models) mirror the light at the pixel, this much of it (0 = the engine's default cubemap)", true, 0.0f, true, 4.0f );
// (set by the client when a map loads: 0 = the map has no cubemaps of its own)
ConVar mat_hl2rpm_map_cubemaps( "mat_hl2rpm_map_cubemaps", "1", FCVAR_HIDDEN, "Set by the client: the loaded map has built cubemaps" );

// HL2RPM: the stand-in of a missing cubemap is the light at the pixel - no more than the light of
// the open sky (in the sun the light at the pixel is many times what a mirror shows around it:
// milky "plastic" panes and sheens on brick and armor)
static ConVar r_deferred_envmap_fallback_sky( "r_deferred_envmap_fallback_sky", "1.0", 0,
	"$envmap without a cubemap: the most it mirrors, in units of the light of the open sky", true, 0.0f, true, 8.0f );

// HL2RPM: glass in the textures of facades (deferred_brush $pbr_glassmask, weather_post.cpp mirrors for it)
ConVar r_deferred_glass_facades( "r_deferred_glass_facades", "1", 0,
	"Glass in the textures (the windows of facades, panes painted into a texture): smooth, mirroring the sky and the scene around by the angle of the view" );

// HL2RPM: the detail textures of the stock materials ($detail - the grain of concrete, plaster, brick
// and metal up close; the deferred composite had none)
ConVar r_deferred_detail( "r_deferred_detail", "1", FCVAR_ARCHIVE, "Detail textures of the materials ($detail): the fine grain up close" );
ConVar r_deferred_detail_scale( "r_deferred_detail_scale", "1.0", 0, "Detail textures: scale of their strength", true, 0.0f, true, 2.0f );

// HL2RPM: the rim light of the stock character materials ($rimlight): by the light at the pixel
static ConVar r_deferred_rimlight( "r_deferred_rimlight", "0.25", 0,
	"$rimlight: how strong, of the light at the pixel times $rimlightboost (the stock shaders take the ambient light only)", true, 0.0f, true, 4.0f );

// HL2RPM: safety cap for extreme lights (in Linear FP16 HDR, AgX rolls off bright highlights naturally)
static ConVar r_deferred_light_limit( "r_deferred_light_limit", "64.0", FCVAR_ARCHIVE,
	"The most light a surface takes, in units of the daylight (soft safety cap; AgX tonemapper handles HDR roll-off)", true, 0.5f, true, 128.0f );
static ConVar r_deferred_light_limit_specular( "r_deferred_light_limit_specular", "64", 0,
	"The most a surface mirrors of the lamps and the sun (for a full mirror)", true, 1.0f, true, 1024.0f );

static ConVar r_deferred_reflect_debug( "r_deferred_reflect_debug", "0", FCVAR_CHEAT,
	"Dev: planar reflection views (water, glass) show where they find their light in the main view (red = found, green = depth mismatch, blue = on its screen)" );
ConVar r_deferred_debug_lighting_only( "r_deferred_debug_lighting_only", "0", FCVAR_CHEAT, "Dev: draw the deferred composite with a white albedo (lighting only)" );
// HL2RPM: caustics on what lies under the water (the refraction views, composite_ps30)
ConVar r_deferred_water_caustics( "r_deferred_water_caustics", "0.9", FCVAR_ARCHIVE, "Caustics under the water: strength (0 = off)", true, 0.0f, true, 4.0f );

void InitParmsComposite( const defParms_composite &info, CBaseVSShader *pShader, IMaterialVar **params )
{
	if ( PARM_NO_DEFAULT( info.iAlphatestRef ) ||
		PARM_VALID( info.iAlphatestRef ) && PARM_FLOAT( info.iAlphatestRef ) == 0.0f )
		params[ info.iAlphatestRef ]->SetFloatValue( DEFAULT_ALPHATESTREF );

	PARM_INIT_FLOAT( info.iPhongScale, DEFAULT_PHONG_SCALE );
	PARM_INIT_INT( info.iPhongFresnel, 0 );

	PARM_INIT_FLOAT( info.iEnvmapContrast, 0.0f );
	PARM_INIT_FLOAT( info.iEnvmapSaturation, 1.0f );
	PARM_INIT_VEC3( info.iEnvmapTint, 1.0f, 1.0f, 1.0f );
	PARM_INIT_INT( info.iEnvmapFresnel, 0 );

	PARM_INIT_INT( info.iRimlightEnable, 0 );
	PARM_INIT_FLOAT( info.iRimlightExponent, 4.0f );
	PARM_INIT_FLOAT( info.iRimlightAlbedoScale, 0.0f );
	PARM_INIT_VEC3( info.iRimlightTint, 1.0f, 1.0f, 1.0f );
	PARM_INIT_INT( info.iRimlightModLight, 0 );

	PARM_INIT_VEC3( info.iSelfIllumTint, 1.0f, 1.0f, 1.0f );
	PARM_INIT_INT( info.iSelfIllumMaskInEnvmapAlpha, 0 );
	PARM_INIT_INT( info.iSelfIllumFresnelModulate, 0 );
}

void InitPassComposite( const defParms_composite &info, CBaseVSShader *pShader, IMaterialVar **params )
{
	if ( PARM_DEFINED( info.iAlbedo ) )
		pShader->LoadTexture( info.iAlbedo );
	if ( PARM_VALID( info.iSkyViewLUT ) && IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) )
	{
		params[info.iSkyViewLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		pShader->LoadTexture( info.iSkyViewLUT );
	}

	if ( PARM_VALID( info.iAlbedoHD ) && PARM_DEFINED( info.iAlbedoHD ) )
		pShader->LoadTexture( info.iAlbedoHD );

	if ( PARM_VALID( info.iAlbedo2HD ) && PARM_DEFINED( info.iAlbedo2HD ) )
		pShader->LoadTexture( info.iAlbedo2HD );

	if ( PARM_DEFINED( info.iEnvmap ) )
		pShader->LoadCubeMap( info.iEnvmap );

	if ( PARM_DEFINED( info.iEnvmapMask ) )
		pShader->LoadTexture( info.iEnvmapMask );

	if ( PARM_DEFINED( info.iAlbedo2 ) )
		pShader->LoadTexture( info.iAlbedo2 );

	if ( PARM_DEFINED( info.iAlbedo3 ) )
		pShader->LoadTexture( info.iAlbedo3 );

	if ( PARM_DEFINED( info.iAlbedo4 ) )
		pShader->LoadTexture( info.iAlbedo4 );

	if ( PARM_DEFINED( info.iBlendmodulate ) )
		pShader->LoadTexture( info.iBlendmodulate );

	if ( PARM_DEFINED( info.iBlendmodulate2 ) )
		pShader->LoadTexture( info.iBlendmodulate2 );

	if ( PARM_DEFINED( info.iBlendmodulate3 ) )
		pShader->LoadTexture( info.iBlendmodulate3 );

	if ( PARM_DEFINED( info.iSelfIllumMask ) )
		pShader->LoadTexture( info.iSelfIllumMask );

	if ( PARM_DEFINED( info.iPomHeightmap ) )
		pShader->LoadTexture( info.iPomHeightmap );

	if ( PARM_VALID( info.iPomHeightmap2 ) && PARM_DEFINED( info.iPomHeightmap2 ) )
		pShader->LoadTexture( info.iPomHeightmap2 );

	if ( PARM_DEFINED( info.iDetail ) )
		pShader->LoadTexture( info.iDetail );
}

void DrawPassComposite( const defParms_composite &info, CBaseVSShader *pShader, IMaterialVar **params,
	IShaderShadow* pShaderShadow, IShaderDynamicAPI* pShaderAPI,
	VertexCompressionType_t vertexCompression, CDeferredPerMaterialContextData *pDeferredContext )
{
	const bool bModel = info.bModel;
	const bool bIsDecal = IS_FLAG_SET( MATERIAL_VAR_DECAL );
	const bool bFastVTex = false;

	const bool bAlbedo = PARM_TEX( info.iAlbedo );
	const bool bAlbedo2 = !bModel && bAlbedo && PARM_TEX( info.iAlbedo2 );
	const bool bAlbedo3 = !bModel && bAlbedo && PARM_TEX( info.iAlbedo3 );
	const bool bAlbedo4 = !bModel && bAlbedo && PARM_TEX( info.iAlbedo4 );

	const bool bAlphatest = IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) && bAlbedo;
	const bool bTranslucent = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) && bAlbedo && !bAlphatest;

	const bool bNoCull = IS_FLAG_SET( MATERIAL_VAR_NOCULL );

	const bool bUseSRGB = DEFCFG_USE_SRGB_CONVERSION != 0;
	const bool bPhongFresnel = PARM_SET( info.iPhongFresnel );

	const bool bEnvmap = PARM_TEX( info.iEnvmap );
	// HL2RPM: the envmap mask as the stock shaders take it - a mask texture, the bump map's alpha
	// ($normalmapalphaenvmapmask) or 1 - the base texture's alpha ($basealphaenvmapmask; see c35).
	// The base alpha as it was (not inverted, and for every material without a mask texture) made
	// the dull parts mirror: white Metrocops, a blue APC mirroring the light around them.
	const bool bNormalAlphaEnvmapMask = bEnvmap && !PARM_TEX( info.iEnvmapMask ) && IS_FLAG_SET( MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK )
		&& PARM_VALID( info.iBumpmap ) && PARM_TEX( info.iBumpmap );
	const bool bEnvmapMask = bEnvmap && ( PARM_TEX( info.iEnvmapMask ) || bNormalAlphaEnvmapMask );
	const bool bEnvmapMask2 = bEnvmapMask && !bNormalAlphaEnvmapMask && PARM_TEX( info.iEnvmapMask2 );
	const bool bEnvmapFresnel = bEnvmap && PARM_SET( info.iEnvmapFresnel );
	const bool bEnvmapCorrection = !info.bModel && bEnvmap && info.iEnvmapParallax != -1 && !params[info.iEnvmapParallax]->MatrixIsIdentity();

	const bool bRimLight = PARM_SET( info.iRimlightEnable );
	// HL2RPM: the rim light of the stock shaders is the light around the model (its ambient cube)
	// times $rimlightboost - here it was the tint alone, as bright in a dark room as in the sun:
	// the vortigaunts (boost 3, exponent 10) were outlined in white like chrome. Always by the light
	// at the pixel now (c8: tint x boost x r_deferred_rimlight).
	const bool bRimLightModLight = bRimLight;
	const bool bBlendmodulate = bAlbedo2 && PARM_TEX( info.iBlendmodulate );
	const bool bBlendmodulate2 = bBlendmodulate && PARM_TEX( info.iBlendmodulate2 );
	const bool bBlendmodulate3 = bBlendmodulate && PARM_TEX( info.iBlendmodulate3 );

	const bool bSelfIllum = !bAlbedo2 && IS_FLAG_SET( MATERIAL_VAR_SELFILLUM );
	const bool bSelfIllumMaskInEnvmapMask = bSelfIllum && PARM_SET( info.iSelfIllumMaskInEnvmapAlpha )
		&& ( PARM_TEX( info.iEnvmapMask ) || ( IS_FLAG_SET( MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK ) && PARM_VALID( info.iBumpmap ) && PARM_TEX( info.iBumpmap ) ) );
	const bool bSelfIllumMask = bSelfIllum && !bSelfIllumMaskInEnvmapMask && PARM_TEX( info.iSelfIllumMask );

	const bool bMultiBlend = PARM_SET( info.iMultiblend )
		&& bAlbedo && bAlbedo2 && bAlbedo3 && !bEnvmapMask && !bSelfIllumMask;

	const bool bNeedsFresnel = bPhongFresnel || bEnvmapFresnel;
	const bool bGBufferNormal = bEnvmap || bRimLight || bNeedsFresnel;
	const bool bWorldEyeVec = bGBufferNormal;
	// HL2RPM (PBR): the opaque materials that say what they are made of (hl2rpm_pbr.h)
	const bool bPBR = !bTranslucent && info.iMetalness != -1;
	// HL2RPM: the relief - the brush materials the G-buffer pass gives one (plain, bumped, with a
	// height map); the wind in a tree
	// (a blend: one for each layer - the client gives both or none)
	const bool bPOM = !bModel && !bIsDecal && !bTranslucent && !bMultiBlend
		&& PARM_VALID( info.iPomHeightmap ) && PARM_TEX( info.iPomHeightmap );
	const bool bPOM2 = bPOM && bAlbedo2 && PARM_VALID( info.iPomHeightmap2 ) && PARM_TEX( info.iPomHeightmap2 );
	const int iTreeSway = ( bModel && PARM_VALID( info.iTreeSway ) && PARM_DEFINED( info.iTreeSway ) ) ? PARM_INT( info.iTreeSway ) : 0;
	// HL2RPM: the detail texture - only its blend mode 0 ("mod2x", nearly every stock material with one)
	const bool bDetail = PARM_VALID( info.iDetail ) && PARM_TEX( info.iDetail )
		&& ( !PARM_VALID( info.iDetailBlendMode ) || !PARM_DEFINED( info.iDetailBlendMode ) || PARM_INT( info.iDetailBlendMode ) == 0 );

	AssertMsgOnce( !(bTranslucent || bAlphatest) || !bAlbedo2,
		"blended albedo not supported by gbuffer pass!" );

	AssertMsgOnce( !PARM_TEX( info.iSelfIllumMask ) || !bEnvmapMask,
		"Can't use separate selfillum mask with envmap mask - use SELFILLUM_ENVMAPMASK_ALPHA instead." );

	AssertMsgOnce( PARM_SET( info.iMultiblend ) == bMultiBlend,
		"Multiblend forced off due to invalid usage! May cause vertexformat mis-matches between passes." );

	SHADOW_STATE
	{
		pShaderShadow->SetDefaultState();
		pShaderShadow->EnableSRGBWrite( bUseSRGB );

		if ( bIsDecal )
		{
			pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_DECAL );
		}

		if ( bNoCull )
		{
			pShaderShadow->EnableCulling( false );
		}

		int iVFmtFlags = VERTEX_POSITION;
		int iUserDataSize = 0;

		int *pTexCoordDim;
		int iTexCoordNum;
		GetTexcoordSettings( ( bModel && bIsDecal && bFastVTex ), bMultiBlend, iTexCoordNum, &pTexCoordDim );

		if ( bModel )
		{
			iVFmtFlags |= VERTEX_NORMAL;
			iVFmtFlags |= VERTEX_FORMAT_COMPRESSED;
		}
		else
		{
			if ( bAlbedo2 )
				iVFmtFlags |= VERTEX_COLOR;
		}

		pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, bUseSRGB );

		if ( bGBufferNormal )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
		}

		if ( bTranslucent )
		{
			pShader->EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
		}

		pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );

		// HL2RPM: main view depth, read when drawing a planar reflection (REFLECTVIEW)
		pShaderShadow->EnableTexture( SHADER_SAMPLER11, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER11, false );

		// The deferred composite never samples a local envmap. Specular
		// IBL is evaluated before this pass. Reuse s3 for planar lights.
		pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );

		if ( bEnvmap )
		{
			if ( bEnvmapMask )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );

				if ( bAlbedo2 )
					pShaderShadow->EnableTexture( SHADER_SAMPLER7, true );
			}
		}
		else if ( bSelfIllumMask )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
		}

		if ( bAlbedo2 )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER5, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, bUseSRGB );

			if ( bBlendmodulate )
				pShaderShadow->EnableTexture( SHADER_SAMPLER6, true );
		}

		if ( bMultiBlend )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER7, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, bUseSRGB );

			if ( bAlbedo4 )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER8, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, bUseSRGB );
			}

			if ( bBlendmodulate )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER9, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER10, true );
			}
		}

		// HL2RPM: opaque surfaces write alpha like the stock shaders: 1, or in the refraction
		// view of a water the water fog amount the water shader reads back (composite_ps30)
		pShaderShadow->EnableAlphaWrites( !bTranslucent );
		pShaderShadow->EnableDepthWrites( !bTranslucent );

		pShader->DefaultFog();

		if ( bPOM )
		{
			// (the vertex shader turns the view vector into tangent space; the height map)
			iVFmtFlags |= VERTEX_NORMAL | VERTEX_TANGENT_SPACE;
			pShaderShadow->EnableTexture( SHADER_SAMPLER12, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER12, false );
		}

		// HL2RPM: s14 holds _rt_hl2rpm_lightreach in REFLECTVIEW (prevents indoor lamps leaking onto reflected exterior walls)
		pShaderShadow->EnableTexture( SHADER_SAMPLER14, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER14, false );

		// HL2RPM: s1 (enabled above, unused by composite_ps30) holds composited CSM sun shadow atlas in REFLECTVIEW
		// (moved off s15 because shaderapidx9 clobbers SAMPLER15 when NV_DST16 shadow depth maps are bound!)
		pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER1 );

		// HL2RPM: the detail texture (mod2x: read as it is stored, like the stock shaders do)
		pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );

		pShaderShadow->VertexShaderVertexFormat( iVFmtFlags, iTexCoordNum, pTexCoordDim, iUserDataSize );

		DECLARE_STATIC_VERTEX_SHADER( composite_vs30 );
		SET_STATIC_VERTEX_SHADER_COMBO( MODEL, bModel );
		SET_STATIC_VERTEX_SHADER_COMBO( MORPHING_VTEX, bModel && bFastVTex );
		SET_STATIC_VERTEX_SHADER_COMBO( DECAL, bModel && bIsDecal );
		SET_STATIC_VERTEX_SHADER_COMBO( EYEVEC, bWorldEyeVec );
		SET_STATIC_VERTEX_SHADER_COMBO( BASETEXTURE2, bAlbedo2 && !bMultiBlend );
		SET_STATIC_VERTEX_SHADER_COMBO( BLENDMODULATE, bBlendmodulate );
		SET_STATIC_VERTEX_SHADER_COMBO( MULTIBLEND, bMultiBlend );
		SET_STATIC_VERTEX_SHADER_COMBO( TREESWAY, iTreeSway > 0 );
		SET_STATIC_VERTEX_SHADER_COMBO( POM, bPOM );
		SET_STATIC_VERTEX_SHADER( composite_vs30 );

		DECLARE_STATIC_PIXEL_SHADER( composite_ps30 );
		SET_STATIC_PIXEL_SHADER_COMBO( ALPHATEST, bAlphatest );
		SET_STATIC_PIXEL_SHADER_COMBO( TRANSLUCENT, bTranslucent );
		SET_STATIC_PIXEL_SHADER_COMBO( BASETEXTURE2, bAlbedo2 && !bMultiBlend );
		SET_STATIC_PIXEL_SHADER_COMBO( BLENDMODULATE, bBlendmodulate );
		SET_STATIC_PIXEL_SHADER_COMBO( MULTIBLEND, bMultiBlend );
		SET_STATIC_PIXEL_SHADER_COMBO( SELFILLUM, bSelfIllum );
		SET_STATIC_PIXEL_SHADER( composite_ps30 );
	}
	DYNAMIC_STATE
	{
		Assert( pDeferredContext != NULL );

		if ( pDeferredContext->NeedsCommands( CDeferredPerMaterialContextData::DEFSTAGE_COMPOSITE )
			|| building_cubemaps.GetBool() )
		{
			tmpBuf.Reset();

			if ( bAlphatest )
			{
				PARM_VALIDATE( info.iAlphatestRef );
				tmpBuf.SetPixelShaderConstant1( 0, PARM_FLOAT( info.iAlphatestRef ) );
			}

			// (the higher resolution version of the texture, if the client found one: same coordinates)
			if ( bAlbedo )
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER0, DeferredAlbedoSlot( params, info.iAlbedo, info.iAlbedoHD ) );
			else
				tmpBuf.BindStandardTexture( SHADER_SAMPLER0, TEXTURE_GREY );

			if ( bEnvmap )
			{
				if ( bEnvmapMask )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER4, bNormalAlphaEnvmapMask ? info.iBumpmap : info.iEnvmapMask );

				if ( bAlbedo2 )
				{
					if ( bEnvmapMask2 )
						tmpBuf.BindTexture( pShader, SHADER_SAMPLER7, info.iEnvmapMask2 );
					else
						tmpBuf.BindStandardTexture( SHADER_SAMPLER7, TEXTURE_WHITE );
				}

				tmpBuf.SetPixelShaderConstant( 5, info.iEnvmapTint );

				float fl6[4] = { 0 };
				fl6[0] = PARM_FLOAT( info.iEnvmapSaturation );
				fl6[1] = PARM_FLOAT( info.iEnvmapContrast );
				tmpBuf.SetPixelShaderConstant( 6, fl6 );

				// HL2RPM: cache whether the envmap is missing/defaultcubemap once on material init/var change
				// instead of calling V_stristr(..., "defaultcubemap") on every draw call.
				ITexture *pEnvmapTex = ( !bModel && params[ info.iEnvmap ]->IsTexture() ) ? params[ info.iEnvmap ]->GetTextureValue() : NULL;
				const bool bEnvDefault = bModel || !pEnvmapTex || pEnvmapTex->IsError() || V_stristr( pEnvmapTex->GetName(), "defaultcubemap" ) != NULL;
				pDeferredContext->SetEnvmapIsDefault( bEnvDefault );
			}
			else
			{
				pDeferredContext->SetEnvmapIsDefault( false );
			}

			if ( bNeedsFresnel )
			{
				tmpBuf.SetPixelShaderConstant( 7, info.iFresnelRanges );
			}

			if ( bRimLight )
			{
				float fl9[4] = { 0 };
				fl9[0] = PARM_FLOAT( info.iRimlightExponent );
				fl9[1] = PARM_FLOAT( info.iRimlightAlbedoScale );
				tmpBuf.SetPixelShaderConstant( 9, fl9 );
			}

			if ( bAlbedo2 )
			{
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER5, DeferredAlbedoSlot( params, info.iAlbedo2, info.iAlbedo2HD ) );

				if ( bBlendmodulate )
				{
					tmpBuf.SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, info.iBlendmodulateTransform );
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER6, info.iBlendmodulate );
				}
			}

			if ( bMultiBlend )
			{
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER7, info.iAlbedo3 );

				if ( bAlbedo4 )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER8, info.iAlbedo4 );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER8, TEXTURE_WHITE );

				if ( bBlendmodulate )
				{
					tmpBuf.SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, info.iBlendmodulateTransform2 );
					tmpBuf.SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_5, info.iBlendmodulateTransform3 );

					if ( bBlendmodulate2 )
						tmpBuf.BindTexture( pShader, SHADER_SAMPLER9, info.iBlendmodulate2 );
					else
						tmpBuf.BindStandardTexture( SHADER_SAMPLER9, TEXTURE_BLACK );

					if ( bBlendmodulate3 )
						tmpBuf.BindTexture( pShader, SHADER_SAMPLER10, info.iBlendmodulate3 );
					else
						tmpBuf.BindStandardTexture( SHADER_SAMPLER10, TEXTURE_BLACK );
				}
			}

			if ( bSelfIllum && bSelfIllumMask )
			{
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER4, info.iSelfIllumMask );
			}

			if ( bPOM )
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER12, info.iPomHeightmap );

			if ( bDetail )
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER13, info.iDetail );
			else
				tmpBuf.BindStandardTexture( SHADER_SAMPLER13, TEXTURE_GREY );

			// HL2RPM: a blend - the second layer's height map (white: the top, when it has none) and
			// the coordinates of $basetexture2 and of that relief (c38, c40)
			if ( bAlbedo2 && !bMultiBlend )
			{
				if ( bPOM2 )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER14, info.iPomHeightmap2 );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER14, TEXTURE_WHITE );
				float flBase2[8], flLayer2[8];
				PBR_GetTextureTransformRows( params, PARM_VALID( info.iBaseTransform2 ) ? info.iBaseTransform2 : -1, flBase2 );
				const bool bLayer2Base = PARM_VALID( info.iPomTextureRelief2 ) && PARM_SET( info.iPomTextureRelief2 );
				PBR_GetTextureTransformRows( params, ( bLayer2Base && PARM_VALID( info.iBaseTransform2 ) ) ? info.iBaseTransform2 : -1, flLayer2 );
				tmpBuf.SetPixelShaderConstant( 38, flBase2, 2 );
				tmpBuf.SetPixelShaderConstant( 40, flLayer2, 2 );
			}

			tmpBuf.SetPixelShaderConstant1( 4, PARM_FLOAT( info.iPhongScale ) );

			if ( bEnvmapCorrection )
			{
				tmpBuf.SetPixelShaderConstant( 11, params[info.iEnvmapOrigin]->GetVecValue() );
				tmpBuf.SetPixelShaderConstant( 12, params[info.iEnvmapParallax]->GetMatrixValue().Base(), 4 );
			}

			tmpBuf.End();

			pDeferredContext->SetCommands( CDeferredPerMaterialContextData::DEFSTAGE_COMPOSITE, tmpBuf.Copy() );
		}

		pShaderAPI->SetDefaultState();

		if ( bModel && bFastVTex )
			pShader->SetHWMorphVertexShaderState( VERTEX_SHADER_SHADER_SPECIFIC_CONST_10, VERTEX_SHADER_SHADER_SPECIFIC_CONST_11, SHADER_VERTEXTEXTURE_SAMPLER0 );

		DECLARE_DYNAMIC_VERTEX_SHADER( composite_vs30 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (bModel && (int)vertexCompression) ? 1 : 0 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, (bModel && pShaderAPI->GetCurrentNumBones() > 0) ? 1 : 0 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
		SET_DYNAMIC_VERTEX_SHADER( composite_vs30 );

		// HL2RPM: planar reflection views (water, glass) reproject into the main view's light buffer
		const bool bReflectView = GetDeferredExt()->IsReflectionView();

		DECLARE_DYNAMIC_PIXEL_SHADER( composite_ps30 );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( REFLECTVIEW, bReflectView ? 1 : 0 );
		SET_DYNAMIC_PIXEL_SHADER( composite_ps30 );

		if ( bModel && bFastVTex )
		{
			bool bUnusedTexCoords[3] = { false, true, !pShaderAPI->IsHWMorphingEnabled() || !bIsDecal };
			pShaderAPI->MarkUnusedVertexFields( 0, 3, bUnusedTexCoords );
		}

		pShaderAPI->ExecuteCommandBuffer( pDeferredContext->GetCommands( CDeferredPerMaterialContextData::DEFSTAGE_COMPOSITE ) );

		if ( r_deferred_debug_lighting_only.GetBool() )
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

		// HL2RPM: the light buffer texel size and the fog belong to the view, not to the
		// material: they used to live in the command buffer above, which is built once per
		// material. A material first drawn in a water reflection/refraction view (1024x512
		// target) kept that texel size, and the main view then read the light buffer at
		// x1.56 / x1.76 - walls showed "mirror images" of the lighting of other objects
		// (and the water views got the main view's fog, or the other way round).
		{
			ShaderViewport_t viewport;
			pShaderAPI->GetViewports( &viewport, 1 );
			float fl1[4] = { 1.0f / Max( viewport.m_nWidth, 1 ), 1.0f / Max( viewport.m_nHeight, 1 ), 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 1, fl1, 1, false );
			pShaderAPI->SetPixelShaderFogParams( 2 );
		}

		if ( bGBufferNormal )
			pShader->BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Normals() );

		// HL2RPM (Phase 2): _rt_LightAccum is deleted; bind Linear FP16 HDR SceneCopy for
		// planar water/glass reflection & refraction reprojection (with Forward Sun+Sky fallback).
		ITexture *pSceneCopy = GetDeferredExt()->GetTexture_SceneCopy();
		if ( pSceneCopy )
			pShader->BindTexture( SHADER_SAMPLER2, pSceneCopy );
		else
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );

		// the G-buffer depth: forward and scale of WriteDepth (MSAA light lookup and the
		// reflection views); w 0 turns the MSAA lookup off
		{
			const float *pFwd = GetDeferredExt()->GetForwardBase();
			const bool bViewmodel = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_LOCAL_BODY ) == 2;
			const bool bLookup = bReflectView || ( r_deferred_msaa_light.GetBool() && !bTranslucent && !bViewmodel );
			float flFwd[4] = { pFwd[0], pFwd[1], pFwd[2], bLookup ? GetDeferredExt()->GetZScale() : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 21, flFwd, 1, false );
			pShader->BindTexture( SHADER_SAMPLER11, GetDeferredExt()->GetTexture_Depth() );
		}

		// HL2RPM (PBR): per draw - r_deferred_pbr switches it without the materials being loaded anew
		{
			const bool bPBROn = bPBR && r_deferred_pbr.GetBool();
			// (glass in the texture: its windows are its darkest texels - they keep their glint)
			const bool bGlassMask = PARM_VALID( info.iGlassMask ) && PARM_SET( info.iGlassMask );
			const float flPBR[4] = { bPBROn ? clamp( PARM_FLOAT( info.iMetalness ), 0.0f, 1.0f ) : 0.0f,
				bPBROn ? 0.04f * clamp( PARM_FLOAT( info.iSpecular ), 0.0f, 4.0f ) : 0.0f,
				bGlassMask ? 0.0f : r_deferred_pbr_cavity.GetFloat(), bPBROn ? 1.0f + clamp( r_deferred_pbr_debug.GetInt(), 0, 2 ) : 0.0f };
			// (the cubemap of $envmap: a model's is never bound; a brush's may be the engine's
			// default one - cached in pDeferredContext during DEFSTAGE_COMPOSITE command build)
			const float flEnvFallbackVal = r_deferred_envmap_fallback.GetFloat();
			const bool bEnvFallback = bEnvmap && flEnvFallbackVal > 0.0f
				&& ( !mat_hl2rpm_map_cubemaps.GetBool() || pDeferredContext->IsEnvmapDefault() );
			const float flPBR2[4] = { 1.0f / r_deferred_pbr_cavity_white.GetFloat(), r_deferred_pbr_metal_diffuse.GetFloat(),
				r_deferred_pbr_specular.GetFloat(), bEnvFallback ? flEnvFallbackVal : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 26, flPBR, 1, false );
			pShaderAPI->SetPixelShaderConstant( 27, flPBR2, 1, false );
			// c28 is engine-reserved and unused by composite_ps30.fxc (do not clobber!)
		}

		// HL2RPM: the relief of the material (the same constant as the G-buffer pass's) and the
		// light through a thin one - always: nothing else sets these registers back
		{
			float flPOM[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			if ( bPOM )
				PBR_GetReliefConstants( PARM_VALID( info.iPomScale ) ? PARM_FLOAT( info.iPomScale ) : 0.0f, bReflectView, flPOM );
			pShaderAPI->SetPixelShaderConstant( 32, flPOM, 1, false );

			float flTransmit[4], flTransmitSun[4];
			PBR_GetTransmissionConstants( ( !bTranslucent && PARM_VALID( info.iTransmission ) && PARM_DEFINED( info.iTransmission ) )
				? PARM_FLOAT( info.iTransmission ) : 0.0f, flTransmit, flTransmitSun );
			pShaderAPI->SetPixelShaderConstant( 33, flTransmit, 1, false );
			pShaderAPI->SetPixelShaderConstant( 34, flTransmitSun, 1, false );

			// where the envmap mask comes from (composite_ps30 c35): x, y scale and bias of the base
			// alpha, z the mask texture's alpha instead of its red
			float flEnvMask[4] = { 0.0f, 1.0f, bNormalAlphaEnvmapMask ? 1.0f : 0.0f, 0.0f };
			if ( !bEnvmapMask && IS_FLAG_SET( MATERIAL_VAR_BASEALPHAENVMAPMASK ) )
				flEnvMask[0] = -1.0f;
			pShaderAPI->SetPixelShaderConstant( 35, flEnvMask, 1, false );

			// the light of the open sky (c36): the most a missing cubemap's stand-in shows
			{
				const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
				const float flSkyBoost = GetGISkyBoost( GetDeferredExt()->GetGIData(), GetDeferredExt()->GetWeatherData() );
				float flSky[4] = { 1.0f, 1.0f, 1.0f, 0.0f };
				if ( light.bEnabled )
				{
					const float flScale = flSkyBoost * r_deferred_envmap_fallback_sky.GetFloat();
					for ( int i = 0; i < 3; i++ )
						flSky[i] = ( light.ambh[i] * 0.75f + light.ambl[i] * 0.25f ) * flScale;
				}
				pShaderAPI->SetPixelShaderConstant( 36, flSky, 1, false );
			}

			// the detail texture (c37): x its repeats per repeat of the base texture, y how much
			float flDetail[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
			if ( bDetail && r_deferred_detail.GetBool() && !r_deferred_debug_lighting_only.GetBool() )
			{
				flDetail[0] = ( PARM_VALID( info.iDetailScale ) && PARM_DEFINED( info.iDetailScale ) ) ? PARM_FLOAT( info.iDetailScale ) : 4.0f;
				flDetail[1] = ( ( PARM_VALID( info.iDetailBlendFactor ) && PARM_DEFINED( info.iDetailBlendFactor ) ) ? PARM_FLOAT( info.iDetailBlendFactor ) : 1.0f )
					* r_deferred_detail_scale.GetFloat();
			}
			pShaderAPI->SetPixelShaderConstant( 37, flDetail, 1, false );
		}
		if ( iTreeSway > 0 )
			PBR_SetTreeSwayConstants( pShaderAPI, iTreeSway );

		// Always commit Forward Sun+Sky fallback constants (used for off-screen pixels in planar
		// reflection/refraction views AND for $deferredtranslucent models in the main view).
		const lightData_Global_t &reflGlobalLight = GetDeferredExt()->GetLightData_Global();
		ITexture *pReflOrthoShadow = ( bReflectView && reflGlobalLight.bEnabled && reflGlobalLight.bShadow && GetDeferredExt()->GetZScale() <= 1.5f )
			? GetDeferredExt()->GetTexture_ShadowDepth_Ortho( 0 ) : NULL;
		const bool bHaveReflOrthoShadow = ( pReflOrthoShadow != NULL && !pReflOrthoShadow->IsError() );
		{
			const lightData_Global_t &light = reflGlobalLight;
			const float flSunUp = light.bEnabled ? clamp( ( light.vecLight.z + 0.02f ) / 0.08f, 0.0f, 1.0f ) : 0.0f;
			const float flSkyBoost = GetGISkyBoost( GetDeferredExt()->GetGIData(), GetDeferredExt()->GetWeatherData() );
			const float flAmbScale = bHaveReflOrthoShadow ? 0.90f : 0.78f;
			const float flSunScale = bHaveReflOrthoShadow ? 0.85f : 0.50f;
			float flFallback[4], flFallbackSun[4];
			for ( int i = 0; i < 3; i++ )
			{
				flFallback[i] = light.bEnabled ? ( ( light.ambh[i] * 0.65f + light.ambl[i] * 0.35f ) * flSkyBoost * flAmbScale ) : 0.25f;
				flFallbackSun[i] = light.bEnabled ? ( light.diff[i] * flSunScale * flSunUp ) : 0.0f;
			}
			const Vector studio = pShaderAPI->GetVectorRenderingParameter( VECTOR_RENDERPARM_DEFERRED_CAMERA_LIGHT );
			if ( studio.x > 0.0f )
			{
				for ( int i = 0; i < 3; ++i )
				{
					flFallback[i] = studio[i];
					flFallbackSun[i] = 0.0f;
				}
			}
			flFallback[3] = ( bReflectView && r_deferred_reflect_debug.GetBool() ) ? 1.0f : 0.0f;
			// Disable main-world SceneCopy reprojection during 3D skybox reflection draws (coordinate spaces differ 16x!)
			flFallbackSun[3] = ( pSceneCopy != NULL && GetDeferredExt()->GetZScale() <= 1.5f ) ? 1.0f : 0.0f;
			const float flFallbackDir[4] = { light.vecLight.x, light.vecLight.y, light.vecLight.z, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 22, flFallback, 1, false );
			pShaderAPI->SetPixelShaderConstant( 24, flFallbackDir, 1, false );
			pShaderAPI->SetPixelShaderConstant( 25, flFallbackSun, 1, false );
		}

		if ( bReflectView )
		{
			pShaderAPI->SetPixelShaderConstant( 16, GetDeferredExt()->GetMainViewToScreenTexBase(), 4, false );
			pShaderAPI->SetPixelShaderConstant( 20, GetDeferredExt()->GetOriginBase(), 1, false );

			ITexture *pReach = GetDeferredExt()->GetTexture_LightReach();
			const bool bHaveReach = ( pReach != NULL && !pReach->IsError() );
			if ( bHaveReach )
				pShader->BindTexture( SHADER_SAMPLER14, pReach );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER14, TEXTURE_BLACK );

			if ( bHaveReflOrthoShadow )
			{
				pShader->BindTexture( SHADER_SAMPLER1, pReflOrthoShadow );
				for ( int c = 0; c < 4; c++ )
				{
					const shadowData_ortho_t &sd = GetDeferredExt()->GetShadowData_Ortho( c );
					pShaderAPI->SetPixelShaderConstant( 105 + c * 3, sd.matWorldToTexture.Base(), 3, false );
					pShaderAPI->SetPixelShaderConstant( 117 + c, sd.vecUVTransform.Base(), 1, false );
					float flSlope[4] = { sd.vecSlopeSettings.x, sd.vecSlopeSettings.y, sd.vecSlopeSettings.z, 1.0f };
					pShaderAPI->SetPixelShaderConstant( 121 + c, flSlope, 1, false );
				}
			}
			else
			{
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );
				float flZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
				pShaderAPI->SetPixelShaderConstant( 121, flZero, 1, false );
			}

			const reflectLightsData_t &reflLights = GetDeferredExt()->GetReflectLights();
			const int iCount = reflLights.table ? clamp( reflLights.iCount, 0, MAX_REFLECT_LIGHTS ) : 0;
			const float flReflMeta[4] = { (float)iCount, bHaveReach ? 1.0f : 0.0f, 0.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 40, flReflMeta, 1, false );
			if ( iCount )
				pShader->BindTexture( SHADER_SAMPLER3, reflLights.table );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );
		}
		else
		{
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER14, TEXTURE_BLACK );
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );
		}

		// Sky models are drawn after the opaque weather pass. Their
		// material alpha controls coverage only, never extinction.
		if ( bTranslucent && !bReflectView )
		{
			const float scale = pShaderAPI->GetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SKY_SCALE );
			const weatherData_t &weather = GetDeferredExt()->GetWeatherData();
			static ConVarRef useWeather( "r_deferred_translucent_weather_fog" );
			static ConVarRef mapFog( "r_deferred_map_fog" );
			const bool sky = scale > 0.0f && bModel && weather.bEnabled
				&& ( !useWeather.IsValid() || useWeather.GetBool() )
				&& ( !mapFog.IsValid() || mapFog.GetInt() != 2 )
				&& ( weather.vecFogParams.x > 0.0f || weather.vecSkyHorizon.w > 0.0f );
			const float control[4] = { sky ? scale : 0.0f, IS_FLAG_SET( MATERIAL_VAR_NOFOG ) ? 1.0f : 0.0f, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 128, control, 1, false );
			if ( sky )
			{
				const bool lut = reflGlobalLight.bEnabled && PARM_VALID( info.iSkyViewLUT ) && PARM_TEX( info.iSkyViewLUT );
				if ( lut )
					pShader->BindTexture( SHADER_SAMPLER3, info.iSkyViewLUT );
				SetMeridianAtmosphere( pShaderAPI, 128, lut, false );
			}
		}

		// HL2RPM: the fog distance is measured from the camera of the view being drawn.
		float vCameraPos[4] = { 0, 0, 0, 1 };
		pShaderAPI->GetWorldSpaceCameraPosition( vCameraPos );
		vCameraPos[3] = 1.0f;
		pShaderAPI->SetPixelShaderConstant( 3, vCameraPos, 1, false );

		// HL2RPM: caustics under the water (refraction view, see composite_ps30)
		{
			const float flStrength = r_deferred_water_caustics.GetFloat();
			float flCaustics[4] = { flStrength, pShaderAPI->CurrentTime() * 0.6f, 1.0f / 48.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 23, flCaustics, 1, false );
		}

		if ( bWorldEyeVec )
		{
			vCameraPos[3] = 0.0f;
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vCameraPos );
		}

		if ( bRimLight )
		{
			const float *pTint = params[ info.iRimlightTint ]->GetVecValue();
			const float flBoost = ( ( PARM_VALID( info.iRimlightBoost ) && PARM_DEFINED( info.iRimlightBoost ) ) ? PARM_FLOAT( info.iRimlightBoost ) : 1.0f )
				* r_deferred_rimlight.GetFloat();
			const float flRim[4] = { pTint[0] * flBoost, pTint[1] * flBoost, pTint[2] * flBoost, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 8, flRim );
		}

		if ( bSelfIllum )
		{
			float flEmit[4] = { 1.0f, 1.0f, 1.0f, 0.0f };
			if ( PARM_VALID( info.iSelfIllumTint ) && PARM_DEFINED( info.iSelfIllumTint ) )
			{
				params[ info.iSelfIllumTint ]->GetVecValue( flEmit, 3 );
				for ( int c = 0; c < 3; c++ )
					flEmit[c] = ( flEmit[c] > 0.0f ) ? powf( flEmit[c], 2.2f ) : 0.0f;
			}
			flEmit[3] = bSelfIllumMaskInEnvmapMask ? 2.0f : ( bSelfIllumMask ? 1.0f : 0.0f );
			pShaderAPI->SetPixelShaderConstant( 10, flEmit );
		}

		// HL2RPM: the cubemaps are baked once (by day); scale the reflection with how bright
		// the world is now, or glass and metal keep reflecting a sunny sky at night
		if ( bEnvmap )
		{
			// (not the light at the pixel that stands in for a missing cubemap: it is the light of now)
			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const bool bLightEnv = r_deferred_envmap_fallback.GetFloat() > 0.0f && ( bModel || !mat_hl2rpm_map_cubemaps.GetBool() );
			float flEnvScale = ( w.bEnabled && !bLightEnv ) ? w.vecSkyZenith.w : 1.0f;
			// (glass in the texture: the weather pass mirrors the sky and the scene around for it)
			if ( PARM_VALID( info.iGlassMask ) && PARM_SET( info.iGlassMask ) && r_deferred_glass_facades.GetBool() )
				flEnvScale = 0.0f;
			const float *pTint = params[ info.iEnvmapTint ]->GetVecValue();
			float flTint[4] = { pTint[0] * flEnvScale, pTint[1] * flEnvScale, pTint[2] * flEnvScale, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 5, flTint, 1, false );
		}

		// FIX: Engine's cLightScale lives in pixel shader register c30
		// (PSREG_LIGHT_SCALE / TONE_MAPPING_SCALE_PSH_CONSTANT).
		// Stale data from prior draw calls can leave c30 at zero, which
		// multiplies the entire composite to black (night-darkness bug).
		// Force a neutral light-scale so LINEAR_LIGHT_SCALE is always 1.
		{
			float flNeutralLightScale[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			pShaderAPI->SetPixelShaderConstant( 30, flNeutralLightScale );
		}
	}

	pShader->Draw();
}
