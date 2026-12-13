
#include "deferred_includes.h"
#include "hl2rpm_pbr.h"

#include "gbuffer_vs30.inc"
#include "gbuffer_ps30.inc"
#include "gbuffer_defshading_ps30.inc"

#include "tier0/memdbgon.h"

static CCommandBufferBuilder< CFixedCommandStorageBuffer< 2048 > > tmpBuf;

// HL2RPM: see the skybox mark in DrawPassGBuffer
static ConVar r_deferred_skybox_sunshadow( "r_deferred_skybox_sunshadow", "0", 0,
	"1 = the 3D skybox looks up the sun's shadow maps like the map (they hold the map's casters, not the skybox's)" );

extern ConVar r_deferred_pbr;
extern ConVar r_deferred_pbr_specular;
extern ConVar r_deferred_pbr_cavity;
extern ConVar r_deferred_pbr_cavity_white;
extern ConVar r_deferred_glass_facades;
extern ConVar r_deferred_detail;
extern ConVar r_deferred_detail_scale;
extern ConVar r_deferred_debug_lighting_only;

void InitParmsGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params )
{
	if ( PARM_NO_DEFAULT( info.iAlphatestRef ) ||
		( PARM_VALID( info.iAlphatestRef ) && PARM_FLOAT( info.iAlphatestRef ) == 0.0f ) )
		params[ info.iAlphatestRef ]->SetFloatValue( DEFAULT_ALPHATESTREF );

	PARM_INIT_FLOAT( info.iPhongExp, DEFAULT_PHONG_EXP );
	PARM_INIT_FLOAT( info.iPhongExp2, DEFAULT_PHONG_EXP );
}

void InitPassGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params )
{
	if ( PARM_DEFINED( info.iBumpmap ) )
		pShader->LoadBumpMap( info.iBumpmap );

	if ( PARM_DEFINED( info.iBumpmap2 ) )
		pShader->LoadBumpMap( info.iBumpmap2 );

	if ( PARM_DEFINED( info.iBumpmap3 ) )
		pShader->LoadBumpMap( info.iBumpmap3 );

	if ( PARM_DEFINED( info.iBumpmap4 ) )
		pShader->LoadBumpMap( info.iBumpmap4 );

	if ( PARM_DEFINED( info.iBlendmodulate ) )
		pShader->LoadTexture( info.iBlendmodulate );

	if ( PARM_DEFINED( info.iBlendmodulate2 ) )
		pShader->LoadTexture( info.iBlendmodulate2 );

	if ( PARM_DEFINED( info.iBlendmodulate3 ) )
		pShader->LoadTexture( info.iBlendmodulate3 );

	if ( PARM_DEFINED( info.iAlbedo ) )
		pShader->LoadTexture( info.iAlbedo );

	if ( PARM_VALID( info.iAlbedoHD ) && PARM_DEFINED( info.iAlbedoHD ) )
		pShader->LoadTexture( info.iAlbedoHD );

	if ( PARM_VALID( info.iAlbedo2HD ) && PARM_DEFINED( info.iAlbedo2HD ) )
		pShader->LoadTexture( info.iAlbedo2HD );

	if ( PARM_DEFINED( info.iPomHeightmap ) )
		pShader->LoadTexture( info.iPomHeightmap );

	if ( PARM_VALID( info.iPomHeightmap2 ) && PARM_DEFINED( info.iPomHeightmap2 ) )
		pShader->LoadTexture( info.iPomHeightmap2 );

#if DEFCFG_DEFERRED_SHADING == 1
	if ( PARM_DEFINED( info.iAlbedo2 ) )
		pShader->LoadTexture( info.iAlbedo2 );

	if ( PARM_DEFINED( info.iAlbedo3 ) )
		pShader->LoadTexture( info.iAlbedo3 );

	if ( PARM_DEFINED( info.iAlbedo4 ) )
		pShader->LoadTexture( info.iAlbedo4 );

	if ( PARM_VALID( info.iMRAO ) && PARM_DEFINED( info.iMRAO ) )
		pShader->LoadTexture( info.iMRAO );

	if ( PARM_VALID( info.iDetail ) && PARM_DEFINED( info.iDetail ) )
		pShader->LoadTexture( info.iDetail );

	if ( PARM_VALID( info.iSelfIllumMask ) && PARM_DEFINED( info.iSelfIllumMask ) )
		pShader->LoadTexture( info.iSelfIllumMask );

	if ( PARM_VALID( info.iEnvmapMask ) && PARM_DEFINED( info.iEnvmapMask ) )
		pShader->LoadTexture( info.iEnvmapMask );
#endif

	if ( PARM_DEFINED( info.iPhongmap ) )
		pShader->LoadTexture( info.iPhongmap );

	if ( PARM_VALID( info.iPhongExpTex ) && PARM_DEFINED( info.iPhongExpTex ) )
		pShader->LoadTexture( info.iPhongExpTex );
}

void DrawPassGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params,
	IShaderShadow* pShaderShadow, IShaderDynamicAPI* pShaderAPI,
	VertexCompressionType_t vertexCompression, CDeferredPerMaterialContextData *pDeferredContext )
{
	const bool bDeferredShading = DEFCFG_DEFERRED_SHADING == 1;

	const bool bModel = info.bModel;
	const bool bIsDecal = IS_FLAG_SET( MATERIAL_VAR_DECAL );
	// HL2RPM: force software Stream 2 delta flexes (R_StudioFlexMeshGroup) in deferred passes,
	// matching 32-bit Source 2013 where HW vertex-texture morphing is off.
	const bool bFastVTex = false;
	const bool bNoCull = IS_FLAG_SET( MATERIAL_VAR_NOCULL );

	const bool bAlbedo = PARM_TEX( info.iAlbedo );
	const bool bAlbedo2 = bDeferredShading && !bModel && PARM_TEX( info.iAlbedo2 );
	const bool bAlbedo3 = bDeferredShading && !bModel && PARM_TEX( info.iAlbedo3 );
	const bool bAlbedo4 = bDeferredShading && !bModel && PARM_TEX( info.iAlbedo4 );
	const bool bBumpmap = PARM_TEX( info.iBumpmap );
	const bool bBumpmap2 = bBumpmap && !bModel && PARM_TEX( info.iBumpmap2 );
	const bool bBumpmap3 = bBumpmap && !bModel && PARM_TEX( info.iBumpmap3 );
	const bool bBumpmap4 = bBumpmap && !bModel && PARM_TEX( info.iBumpmap4 );
	const bool bPhongmap = PARM_TEX( info.iPhongmap );
	const bool bPhongExpTex = !bPhongmap && PARM_VALID( info.iPhongExpTex ) && PARM_TEX( info.iPhongExpTex );

	const bool bAlphatest = IS_FLAG_SET( MATERIAL_VAR_ALPHATEST ) && bAlbedo;
	const bool bSSBump = bBumpmap && PARM_SET( info.iSSBump );

	const bool bMultiBlendRaw = !bModel && PARM_SET( info.iMultiblend );
	const bool bDetailRaw = PARM_VALID( info.iDetail ) && PARM_TEX( info.iDetail )
		&& ( !PARM_VALID( info.iDetailBlendMode ) || !PARM_DEFINED( info.iDetailBlendMode ) || PARM_INT( info.iDetailBlendMode ) == 0 );

	// Enforce exact SKIP invariants of gbuffer_defshading_ps30 so runtime combo misses are impossible
	const bool bMultiBlendPass = bMultiBlendRaw && !bIsDecal && !bAlphatest && !bNoCull;
	// Require an actual second albedo texture ($basetexture2) so bare $bumpmap2 (e.g. toxicslime002a) does not suppress $selfillum
	const bool bTwoTexturePass = !bModel && bAlbedo2 && !bMultiBlendPass && !bIsDecal && !bAlphatest && !bNoCull;
	const bool bNoCullPass = bNoCull && !bMultiBlendPass && !bTwoTexturePass && !bIsDecal;
	const bool bPOMPass = !bModel && !bIsDecal && bBumpmap && !bMultiBlendPass && !bAlphatest && !bNoCullPass
		&& PARM_VALID( info.iPomHeightmap ) && PARM_TEX( info.iPomHeightmap )
		&& ( !( bTwoTexturePass && bBumpmap2 ) || ( PARM_VALID( info.iPomHeightmap2 ) && PARM_TEX( info.iPomHeightmap2 ) ) );
	const bool bMRAOPass = bDeferredShading && PARM_VALID( info.iMRAO ) && PARM_TEX( info.iMRAO ) && !bMultiBlendPass;
	const bool bPhongmapPass = ( bPhongmap || bPhongExpTex ) && !bMRAOPass && !bMultiBlendPass && !bIsDecal;
	const bool bDetailPass = bDeferredShading && bDetailRaw && !bMultiBlendPass && !bIsDecal;
	const bool bBlendmodulatePass = ( bTwoTexturePass || bMultiBlendPass ) && PARM_TEX( info.iBlendmodulate );
	const bool bBlendmodulate2 = bBlendmodulatePass && bMultiBlendPass && PARM_TEX( info.iBlendmodulate2 );
	const bool bBlendmodulate3 = bBlendmodulatePass && bMultiBlendPass && PARM_TEX( info.iBlendmodulate3 );

	const int iTreeSway = ( bModel && PARM_VALID( info.iTreeSway ) && PARM_DEFINED( info.iTreeSway ) ) ? PARM_INT( info.iTreeSway ) : 0;

	const bool bSelfIllum = bDeferredShading && !bTwoTexturePass && !bMultiBlendPass && !bIsDecal && IS_FLAG_SET( MATERIAL_VAR_SELFILLUM );
	const bool bEnvmapMaskTex = PARM_VALID( info.iEnvmapMask ) && PARM_TEX( info.iEnvmapMask );
	const bool bSelfIllumMaskInEnvmap = bSelfIllum && bEnvmapMaskTex && PARM_VALID( info.iSelfIllumMaskInEnvmapAlpha ) && PARM_SET( info.iSelfIllumMaskInEnvmapAlpha );
	const bool bSelfIllumMaskTex = bSelfIllum && !bSelfIllumMaskInEnvmap && PARM_VALID( info.iSelfIllumMask ) && PARM_TEX( info.iSelfIllumMask );

	SHADOW_STATE
	{
		pShaderShadow->SetDefaultState();
		pShaderShadow->EnableSRGBWrite( false );

		if ( bIsDecal )
		{
			// 1-Pass Alpha-Blended PBR Decal (DEFERRED_RENDER_STAGE_GBUFFER_DECALS):
			// Bound RTs are 3x RGBA8888 (RT0=Normals, RT1=Albedo, RT2=Material; NO R32F!).
			// SeparateAlpha ZERO/ONE preserves ShadingModel+Flags (RT0.a), Material AO (RT1.a), and Emissive (RT2.a)!
			pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_DECAL );
			pShaderShadow->EnableDepthTest( true );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			pShaderShadow->EnableBlendingSeparateAlpha( true );
			pShaderShadow->BlendFuncSeparateAlpha( SHADER_BLEND_ZERO, SHADER_BLEND_ONE );
			pShaderShadow->EnableAlphaWrites( false );
		}
		else
		{
			if ( info.bDepthBias )
				pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_SHADOW_BIAS );
			if ( bNoCullPass )
				pShaderShadow->EnableCulling( false );
			pShaderShadow->EnableAlphaWrites( true );
		}

		int iVFmtFlags = VERTEX_POSITION | VERTEX_NORMAL;
		int iUserDataSize = 0;

		int *pTexCoordDim;
		int iTexCoordNum;
		GetTexcoordSettings( ( bModel && bIsDecal && bFastVTex ), bMultiBlendPass,
			iTexCoordNum, &pTexCoordDim );

		if ( bModel )
		{
			iVFmtFlags |= VERTEX_FORMAT_COMPRESSED;
		}
		else
		{
			if ( bTwoTexturePass )
				iVFmtFlags |= VERTEX_COLOR;
		}

		// s0: Albedo (HW sRGB->linear decode)
		pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, bDeferredShading );

		if ( bBumpmap )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );

			if ( bModel )
				iUserDataSize = 4;
			else
				iVFmtFlags |= VERTEX_TANGENT_SPACE;
		}

		if ( bPhongmapPass )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
		}

		if ( bPOMPass )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER7, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
			if ( bTwoTexturePass )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER8, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, false );
			}
		}

		if ( bTwoTexturePass || bMultiBlendPass )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
			if ( bDeferredShading )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER9, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER9, true );
			}
			if ( bBlendmodulatePass )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
			}
		}

		if ( bMultiBlendPass )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER5, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER6, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );

			if ( bDeferredShading )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER10, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER10, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER11, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER11, true );
			}

			if ( bBlendmodulatePass )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER7, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER8, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, false );
			}
		}

		if ( bDetailPass )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER12, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER12, false );
		}

		if ( bMRAOPass )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
		}

		if ( bDeferredShading && !bIsDecal )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER14, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER14, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER15, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER15, false );
		}

		pShaderShadow->VertexShaderVertexFormat( iVFmtFlags, iTexCoordNum, pTexCoordDim, iUserDataSize );

		DECLARE_STATIC_VERTEX_SHADER( gbuffer_vs30 );
		SET_STATIC_VERTEX_SHADER_COMBO( MODEL, bModel );
		SET_STATIC_VERTEX_SHADER_COMBO( MORPHING_VTEX, bModel && bFastVTex );
		SET_STATIC_VERTEX_SHADER_COMBO( TANGENTSPACE, bBumpmap );
		SET_STATIC_VERTEX_SHADER_COMBO( BUMPMAP2, bTwoTexturePass );
		SET_STATIC_VERTEX_SHADER_COMBO( BLENDMODULATE, bBlendmodulatePass );
		SET_STATIC_VERTEX_SHADER_COMBO( MULTIBLEND, bMultiBlendPass );
		SET_STATIC_VERTEX_SHADER_COMBO( TREESWAY, iTreeSway > 0 );
		SET_STATIC_VERTEX_SHADER( gbuffer_vs30 );

#if DEFCFG_DEFERRED_SHADING == 1
		DECLARE_STATIC_PIXEL_SHADER( gbuffer_defshading_ps30 );
		SET_STATIC_PIXEL_SHADER_COMBO( ALPHATEST, bAlphatest );
		SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP, bBumpmap ? ( bSSBump ? 2 : 1 ) : 0 );
		SET_STATIC_PIXEL_SHADER_COMBO( NOCULL, bNoCullPass );
		SET_STATIC_PIXEL_SHADER_COMBO( PHONGMAP, bPhongmapPass );
		SET_STATIC_PIXEL_SHADER_COMBO( TWOTEXTURE, bTwoTexturePass );
		SET_STATIC_PIXEL_SHADER_COMBO( BLENDMODULATE, bBlendmodulatePass );
		SET_STATIC_PIXEL_SHADER_COMBO( MULTIBLEND, bMultiBlendPass );
		SET_STATIC_PIXEL_SHADER_COMBO( POM, bPOMPass );
		SET_STATIC_PIXEL_SHADER_COMBO( DETAIL, bDetailPass );
		SET_STATIC_PIXEL_SHADER_COMBO( MRAO, bMRAOPass );
		SET_STATIC_PIXEL_SHADER_COMBO( DECAL, bIsDecal );
		SET_STATIC_PIXEL_SHADER( gbuffer_defshading_ps30 );
#else
		DECLARE_STATIC_PIXEL_SHADER( gbuffer_ps30 );
		SET_STATIC_PIXEL_SHADER_COMBO( ALPHATEST, bAlphatest );
		SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP, bBumpmap ? ( bSSBump ? 2 : 1 ) : 0 );
		SET_STATIC_PIXEL_SHADER_COMBO( NOCULL, bNoCullPass );
		SET_STATIC_PIXEL_SHADER_COMBO( PHONGMAP, bPhongmapPass );
		SET_STATIC_PIXEL_SHADER_COMBO( BUMPMAP2, bBumpmap2 && !bMultiBlendPass );
		SET_STATIC_PIXEL_SHADER_COMBO( BLENDMODULATE, bBlendmodulatePass );
		SET_STATIC_PIXEL_SHADER_COMBO( MULTIBLEND, bMultiBlendPass );
		SET_STATIC_PIXEL_SHADER_COMBO( POM, bPOMPass );
		SET_STATIC_PIXEL_SHADER( gbuffer_ps30 );
#endif
	}
	DYNAMIC_STATE
	{
		Assert( pDeferredContext != NULL );

		if ( pDeferredContext->NeedsCommands( CDeferredPerMaterialContextData::DEFSTAGE_GBUFFER ) )
		{
			tmpBuf.Reset();

			if ( bAlphatest )
			{
				PARM_VALIDATE( info.iAlphatestRef );
				tmpBuf.SetPixelShaderConstant1( 0, PARM_FLOAT( info.iAlphatestRef ) );
			}

			// s0: HD albedo if provided, else $basetexture
			if ( bAlbedo )
			{
				const int iAlbTex = ( PARM_VALID( info.iAlbedoHD ) && PARM_TEX( info.iAlbedoHD ) ) ? info.iAlbedoHD : info.iAlbedo;
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER0, iAlbTex );
			}
			else
			{
				tmpBuf.BindStandardTexture( SHADER_SAMPLER0, TEXTURE_GREY );
			}

			if ( bBumpmap )
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER1, info.iBumpmap );

			if ( bPhongmapPass )
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER2, bPhongmap ? info.iPhongmap : info.iPhongExpTex );

			if ( bPOMPass )
			{
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER7, info.iPomHeightmap );
				if ( bTwoTexturePass )
				{
					if ( PARM_VALID( info.iPomHeightmap2 ) && PARM_TEX( info.iPomHeightmap2 ) )
						tmpBuf.BindTexture( pShader, SHADER_SAMPLER8, info.iPomHeightmap2 );
					else
						tmpBuf.BindStandardTexture( SHADER_SAMPLER8, TEXTURE_WHITE );
				}
			}

			if ( bTwoTexturePass || bMultiBlendPass )
			{
				if ( bBumpmap2 )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER3, info.iBumpmap2 );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER3, bSSBump ? TEXTURE_WHITE : TEXTURE_NORMALMAP_FLAT );

				if ( bAlbedo2 )
				{
					const int iAlb2Tex = ( PARM_VALID( info.iAlbedo2HD ) && PARM_TEX( info.iAlbedo2HD ) ) ? info.iAlbedo2HD : info.iAlbedo2;
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER9, iAlb2Tex );
				}
				else
				{
					tmpBuf.BindStandardTexture( SHADER_SAMPLER9, TEXTURE_GREY );
				}

				if ( bTwoTexturePass )
				{
					float flAlbedo2Rows[8];
					PBR_GetTextureTransformRows( params, info.iBaseTransform2, flAlbedo2Rows );
					tmpBuf.SetPixelShaderConstant( 5, flAlbedo2Rows, 2 );

					float flBump2Rows[8];
					PBR_GetTextureTransformRows( params, info.iBaseTransform2, flBump2Rows );
					tmpBuf.SetPixelShaderConstant( 7, flBump2Rows, 2 );
				}

				if ( bBlendmodulatePass )
				{
					tmpBuf.SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, info.iBlendmodulateTransform );
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER4, info.iBlendmodulate );
				}
			}

			if ( bMultiBlendPass )
			{
				if ( bBumpmap3 )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER5, info.iBumpmap3 );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER5, bSSBump ? TEXTURE_WHITE : TEXTURE_NORMALMAP_FLAT );

				if ( bBumpmap4 )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER6, info.iBumpmap4 );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER6, bSSBump ? TEXTURE_WHITE : TEXTURE_NORMALMAP_FLAT );

				if ( bAlbedo3 )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER10, info.iAlbedo3 );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER10, TEXTURE_GREY );

				if ( bAlbedo4 )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER11, info.iAlbedo4 );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER11, TEXTURE_GREY );

				if ( bBlendmodulatePass )
				{
					tmpBuf.SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_5, info.iBlendmodulateTransform2 );
					tmpBuf.SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_7, info.iBlendmodulateTransform3 );

					if ( bBlendmodulate2 )
						tmpBuf.BindTexture( pShader, SHADER_SAMPLER7, info.iBlendmodulate2 );
					else
						tmpBuf.BindStandardTexture( SHADER_SAMPLER7, TEXTURE_BLACK );

					if ( bBlendmodulate3 )
						tmpBuf.BindTexture( pShader, SHADER_SAMPLER8, info.iBlendmodulate3 );
					else
						tmpBuf.BindStandardTexture( SHADER_SAMPLER8, TEXTURE_BLACK );
				}
			}

			if ( bDetailPass )
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER12, info.iDetail );

			if ( bMRAOPass )
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER13, info.iMRAO );

			if ( bDeferredShading && !bIsDecal )
			{
				if ( bSelfIllumMaskTex )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER14, info.iSelfIllumMask );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER14, TEXTURE_WHITE );

				if ( bSelfIllumMaskInEnvmap )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER15, info.iEnvmapMask );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER15, TEXTURE_WHITE );
			}

			// c1 is set dynamically per-draw below so r_deferred_glass_facades toggles live without material reload.

			// c2: roughParams (x=roughness1, y=roughness2, z=bumpAlphaGlossMask, w=baseAlphaRoughMask)
			{
				const float flRough1 = clamp( 1.0f - clamp( PARM_FLOAT( info.iPhongExp ), 0.0f, 1.0f ), 0.04f, 1.0f );
				float flRough2 = flRough1;
				if ( bTwoTexturePass && info.iPhongExp2 != -1 )
					flRough2 = clamp( 1.0f - clamp( PARM_FLOAT( info.iPhongExp2 ), 0.0f, 1.0f ), 0.04f, 1.0f );
				else if ( bPhongmapPass && bPhongExpTex )
					flRough2 = -1.0f; // signal gbuffer_defshading_ps30: sPhongmap is Source $phongexponenttexture (n/150)
				const float flBumpMask = ( bBumpmap && !bSSBump && info.iGlossMask != -1 && PARM_SET( info.iGlossMask ) ) ? 1.0f : 0.0f;

				// Base-alpha roughness mask (only when alpha is NOT used by selfillum/alphatest/decal)
				float flBaseAlphaMaskMode = 0.0f;
				const bool bAlphaBusy = bAlphatest || bIsDecal || ( bSelfIllum && !bSelfIllumMaskTex && !bSelfIllumMaskInEnvmap );
				if ( !bAlphaBusy && !bMRAOPass && !bPhongmapPass && flBumpMask < 0.5f )
				{
					const bool bBaseAlphaPhong = PARM_VALID( info.iBaseAlphaPhongMask ) && PARM_SET( info.iBaseAlphaPhongMask );
					const bool bBaseAlphaEnvmap = IS_FLAG_SET( MATERIAL_VAR_BASEALPHAENVMAPMASK )
						|| ( PARM_VALID( info.iBaseAlphaEnvmapMask ) && PARM_SET( info.iBaseAlphaEnvmapMask ) );
					if ( bBaseAlphaPhong )
						flBaseAlphaMaskMode = 2.0f;
					else if ( bBaseAlphaEnvmap )
						flBaseAlphaMaskMode = 1.0f;
				}
				tmpBuf.SetPixelShaderConstant4( 2, flRough1, flRough2, flBumpMask, flBaseAlphaMaskMode );
			}

			// c10: selfIllum (rgb = tint, w = mode: 0=off, 1=baseAlpha, 2=sSelfIllumMask.r, 3=sEnvmapMask.a)
			{
				float flEmit[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
				if ( bSelfIllum )
				{
					if ( PARM_VALID( info.iSelfIllumTint ) && PARM_DEFINED( info.iSelfIllumTint ) )
					{
						params[ info.iSelfIllumTint ]->GetVecValue( flEmit, 3 );
						// Convert authored sRGB $selfillumtint to linear space (preserving HDR > 1 values cleanly)
						for ( int c = 0; c < 3; c++ )
							flEmit[c] = ( flEmit[c] > 0.0f ) ? powf( flEmit[c], 2.2f ) : 0.0f;
					}
					else
						flEmit[0] = flEmit[1] = flEmit[2] = 1.0f;

					if ( bSelfIllumMaskInEnvmap )
						flEmit[3] = 3.0f;
					else if ( bSelfIllumMaskTex )
						flEmit[3] = 2.0f;
					else
						flEmit[3] = 1.0f;
				}
				tmpBuf.SetPixelShaderConstant4( 10, flEmit[0], flEmit[1], flEmit[2], flEmit[3] );
			}

			tmpBuf.End();

			pDeferredContext->SetCommands( CDeferredPerMaterialContextData::DEFSTAGE_GBUFFER, tmpBuf.Copy() );
		}

		pShaderAPI->SetDefaultState();

		if ( bModel && bFastVTex )
			pShader->SetHWMorphVertexShaderState( VERTEX_SHADER_SHADER_SPECIFIC_CONST_10, VERTEX_SHADER_SHADER_SPECIFIC_CONST_11, SHADER_VERTEXTEXTURE_SAMPLER0 );

		DECLARE_DYNAMIC_VERTEX_SHADER( gbuffer_vs30 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, ( bModel && (int)vertexCompression ) ? 1 : 0 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, ( bModel && pShaderAPI->GetCurrentNumBones() > 0 ) ? 1 : 0 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
		SET_DYNAMIC_VERTEX_SHADER( gbuffer_vs30 );

#if DEFCFG_DEFERRED_SHADING == 1
		DECLARE_DYNAMIC_PIXEL_SHADER( gbuffer_defshading_ps30 );
		SET_DYNAMIC_PIXEL_SHADER( gbuffer_defshading_ps30 );
#else
		DECLARE_DYNAMIC_PIXEL_SHADER( gbuffer_ps30 );
		SET_DYNAMIC_PIXEL_SHADER( gbuffer_ps30 );
#endif

		if ( bModel && bFastVTex )
		{
			bool bUnusedTexCoords[3] = { false, true, !pShaderAPI->IsHWMorphingEnabled() || !bIsDecal };
			pShaderAPI->MarkUnusedVertexFields( 0, 3, bUnusedTexCoords );
		}

		float vPos[4] = { 0, 0, 0, 0 };
		pShaderAPI->GetWorldSpaceCameraPosition( vPos );
		const float flZScale = GetDeferredExt()->GetZScale();
		const int iLocalBody = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_LOCAL_BODY );
		const bool bMark = flZScale > 1.5f && !r_deferred_skybox_sunshadow.GetBool();
		const bool bBody = !bMark && ( iLocalBody == 1 );
		const bool bViewmodel = !bMark && ( iLocalBody == 2 );
		float zScale[4] = { flZScale, bViewmodel ? 1.0f : 0.0f, 0, 0 };
		pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vPos );
		pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, GetDeferredExt()->GetForwardBase() );
		pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, zScale );

		// c1: surfaceFlags (x=halfLambert, y=shadingModel, z=glassMask, w=transmission)
		{
			const bool bHasGlassMask = PARM_VALID( info.iGlassMask ) && PARM_SET( info.iGlassMask );
			const bool bGlassFacadesOn = r_deferred_glass_facades.GetBool();
			const float flHalfLambert = IS_FLAG_SET( MATERIAL_VAR_HALFLAMBERT ) ? 1.0f : 0.0f;
			// When r_deferred_glass_facades 0, force SHADINGMODEL_DEFAULT (0) instead of leaving SHADINGMODEL_GLASS_FACADE (5)
			// across the entire building facade!
			const float flShadingModel = ( bHasGlassMask && !bGlassFacadesOn ) ? 0.0f
				: ( ( PARM_VALID( info.iShadingModel ) && PARM_DEFINED( info.iShadingModel ) )
					? (float)clamp( PARM_INT( info.iShadingModel ), 0, 7 ) : 0.0f );
			const float flGlassMask = ( bHasGlassMask && bGlassFacadesOn ) ? 1.0f : 0.0f;
			const float flTransmission = ( PARM_VALID( info.iTransmission ) && PARM_DEFINED( info.iTransmission ) )
				? clamp( PARM_FLOAT( info.iTransmission ), 0.0f, 1.0f ) : 0.0f;
			const float flSurfaceFlags[4] = { flHalfLambert, flShadingModel, flGlassMask, flTransmission };
			pShaderAPI->SetPixelShaderConstant( 1, flSurfaceFlags, 1, true );
		}

		// c3: passMarks (x=3D skybox, y=local first-person body, z=debug white albedo, w=decalUseAlpha [DECAL==1] or noPuddle [DECAL==0])
		{
			const bool bDecalUseAlpha = bIsDecal && ( IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) || bAlphatest );
			const bool bNoPuddle = !bIsDecal && bModel;
			const float flPassMarks[4] = {
				bMark ? 1.0f : 0.0f,
				bBody ? 1.0f : 0.0f,
				r_deferred_debug_lighting_only.GetBool() ? 1.0f : 0.0f,
				( bIsDecal ? bDecalUseAlpha : bNoPuddle ) ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 3, flPassMarks, 1, true );
		}

		// c9: PBR material params (x=metalness, y=dielectricF0Encoded [0.5=4%], z=cavityStrength, w=cavityWhite)
		{
			const bool bPBROn = r_deferred_pbr.GetBool();
			const bool bGlassMask = PARM_VALID( info.iGlassMask ) && PARM_SET( info.iGlassMask ) && r_deferred_glass_facades.GetBool();
			const float flMetal = ( bPBROn && PARM_VALID( info.iMetalness ) && PARM_DEFINED( info.iMetalness ) )
				? clamp( PARM_FLOAT( info.iMetalness ), 0.0f, 1.0f ) : 0.0f;
			const float flSpec = ( bPBROn && PARM_VALID( info.iSpecular ) && PARM_DEFINED( info.iSpecular ) )
				? clamp( PARM_FLOAT( info.iSpecular ), 0.0f, 4.0f ) : ( bPBROn ? 1.0f : 0.0f );
			const float flF0Enc = clamp( flSpec * 0.5f * r_deferred_pbr_specular.GetFloat(), 0.0f, 1.0f );
			const float flCavity = ( bPBROn && !bGlassMask ) ? r_deferred_pbr_cavity.GetFloat() : 0.0f;
			const float flCavityWhite = r_deferred_pbr_cavity_white.GetFloat();
			const float flPBRMat[4] = { flMetal, flF0Enc, flCavity, flCavityWhite };
			pShaderAPI->SetPixelShaderConstant( 9, flPBRMat, 1, true );
		}

		// c11: detail & layer2 presence flags
		{
			float flDetail[4] = { 1.0f, 0.0f, ( bTwoTexturePass && bBumpmap2 ) ? 1.0f : 0.0f, bAlbedo2 ? 1.0f : 0.0f };
			if ( bDetailPass && r_deferred_detail.GetBool() && !r_deferred_debug_lighting_only.GetBool() )
			{
				flDetail[0] = ( PARM_VALID( info.iDetailScale ) && PARM_DEFINED( info.iDetailScale ) ) ? PARM_FLOAT( info.iDetailScale ) : 4.0f;
				flDetail[1] = ( ( PARM_VALID( info.iDetailBlendFactor ) && PARM_DEFINED( info.iDetailBlendFactor ) ) ? PARM_FLOAT( info.iDetailBlendFactor ) : 1.0f )
					* r_deferred_detail_scale.GetFloat();
			}
			pShaderAPI->SetPixelShaderConstant( 11, flDetail, 1, true );
		}

		pShader->LoadViewMatrixIntoVertexShaderConstant( VERTEX_SHADER_AMBIENT_LIGHT );

		if ( bPOMPass )
		{
			float flPOM[4];
			PBR_GetReliefConstants( PARM_VALID( info.iPomScale ) ? PARM_FLOAT( info.iPomScale ) : 0.0f,
				GetDeferredExt()->IsReflectionView(), flPOM );
			pShaderAPI->SetPixelShaderConstant( 4, flPOM, 1, true );
		}
		if ( iTreeSway > 0 )
			PBR_SetTreeSwayConstants( pShaderAPI, iTreeSway );

		pShaderAPI->ExecuteCommandBuffer( pDeferredContext->GetCommands( CDeferredPerMaterialContextData::DEFSTAGE_GBUFFER ) );
	}

	pShader->Draw();
}
