
#include "deferred_includes.h"
#include "deferred_albedo.h"
#include "materialsystem/deferred_coverage.h"
#include "hl2rpm_pbr.h"
#include "materialsystem/deferred_pose_motion.h"

#include "gbuffer_vs30.inc"
#include "gbuffer_ps30.inc"
#include "gbuffer_defshading_ps30.inc"

#include "tier0/memdbgon.h"

class CDeferredPoseMotion : public IDeferredPoseMotion
{
public:
	void Submit( const DeferredPosePacket &packet ) OVERRIDE { data = packet; }
	DeferredPosePacket data;
};

static CDeferredPoseMotion s_PoseMotion;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CDeferredPoseMotion, IDeferredPoseMotion, DEFERRED_POSE_INTERFACE, s_PoseMotion );

static CCommandBufferBuilder< CFixedCommandStorageBuffer< 2048 > > tmpBuf;

// Set once by the client after validating the BSP lighting lumps.
ConVar mat_hl2rpm_baked_active( "mat_hl2rpm_baked_active", "0", FCVAR_HIDDEN,
	"Current level uses VRAD lightmaps and static prop lighting" );

static ConVar r_deferred_generated_metal( "r_deferred_generated_metal", "1", 0,
	"Recover legacy gloss masks and coated grates on automatically attached metallic maps", true, 0, true, 1 );
static ConVar r_deferred_generated_ao( "r_deferred_generated_ao", "0.30", 0,
	"Contrast of AO estimated from albedo on baked world surfaces (1 = original, 0 = material mean)", true, 0, true, 1 );
static ConVar r_deferred_motion_sway( "r_deferred_motion_sway", "1", 0, "Include wind deformation in TAA reprojection" );
static ConVar r_deferred_taa_coverage( "r_deferred_taa_coverage", "0.60", 0,
	"Temporal coverage for alpha-tested materials requesting alpha-to-coverage", true, 0, true, 1 );
static ConVar r_deferred_taa_texture_bias( "r_deferred_taa_texture_bias", "-0.22", 0,
	"Extra albedo LOD bias beyond display resolution in TAA", true, -1.0f, true, 1.0f );
static ConVar r_deferred_taa_mask_bias( "r_deferred_taa_mask_bias", "0.10", 0,
	"Extra texture LOD bias on cutout masks during temporal supersampling", true, -2.0f, true, 1.0f );

extern ConVar r_deferred_pbr;
extern ConVar r_deferred_pbr_specular;
extern ConVar r_deferred_pbr_cavity;
extern ConVar r_deferred_pbr_cavity_white;
extern ConVar r_deferred_glass_facades;
extern ConVar r_deferred_detail;
extern ConVar r_deferred_detail_scale;
ConVar r_deferred_baked_chroma( "r_deferred_baked_chroma", "1", 0,
	"Keep lightmap chromaticity separate from material albedo, dynamic light and reflections" );
ConVar r_deferred_model_light( "r_deferred_model_light", "1", 0,
	"Separate ambient cube and local lights from the unbaked sunlight on moving models" );
ConVar r_deferred_baked_wrap( "r_deferred_baked_wrap", "1", 0,
	"Use the material Half-Lambert flag for local BSP lights on moving models" );
static ConVar r_deferred_overlay_debug( "r_deferred_overlay_debug", "0", FCVAR_CHEAT,
	"Show decal inputs in albedo (1 alpha, 2 UV, 3 color, 4 flags)", true, 0, true, 4 );
extern ConVar r_deferred_debug_lighting_only;

void InitParmsGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params )
{
	if ( PARM_NO_DEFAULT( info.iAlphatestRef ) ||
		( PARM_VALID( info.iAlphatestRef ) && PARM_FLOAT( info.iAlphatestRef ) == 0.0f ) )
		params[ info.iAlphatestRef ]->SetFloatValue( DEFAULT_ALPHATESTREF );

	PARM_INIT_FLOAT( info.iPhongExp, DEFAULT_PHONG_EXP );
	PARM_INIT_FLOAT( info.iPhongExp2, DEFAULT_PHONG_EXP );
}

// $hdtexture can be an automatically generated, calibrated copy. The
// converter caps its size to fit a low-memory card. Retain the authored
// albedo when that cap costs detail or drops animation frames. The normal
// and MRAO maps can still be used at their lower resolution.
static void LoadAlternateAlbedo( CBaseVSShader *pShader, IMaterialVar **params, int base, int alternate )
{
	if ( !PARM_DEFINED( alternate ) )
		return;

	pShader->LoadTexture( alternate );
	if ( !PARM_TEX( alternate ) || !PARM_TEX( base ) )
		return;

	ITexture *src = params[base]->GetTextureValue();
	ITexture *alt = params[alternate]->GetTextureValue();
	if ( !src || src->IsError() )
		return;
	if ( !alt || alt->IsError() )
	{
		params[alternate]->SetUndefined();
		return;
	}

	const char *name = alt->GetName();
	if ( name && ( !V_strnicmp( name, "pbr/", 4 ) || !V_strnicmp( name, "pbr\\", 4 ) ) && V_stristr( name, "_delit" ) &&
		( alt->GetActualWidth() < src->GetActualWidth() || alt->GetActualHeight() < src->GetActualHeight() ||
		  alt->GetNumAnimationFrames() != src->GetNumAnimationFrames() ) )
		params[alternate]->SetUndefined();
}

void InitPassGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params )
{
	if ( PARM_DEFINED( info.iBumpmap ) )
		pShader->LoadBumpMap( info.iBumpmap );

	if ( PARM_DEFINED( info.iBumpmap2 ) )
		pShader->LoadBumpMap( info.iBumpmap2 );

	if ( PARM_VALID( info.iBumpMask ) && PARM_DEFINED( info.iBumpMask ) )
		pShader->LoadBumpMap( info.iBumpMask );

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

	if ( PARM_DEFINED( info.iPomHeightmap ) )
		pShader->LoadTexture( info.iPomHeightmap );

	if ( PARM_VALID( info.iPomHeightmap2 ) && PARM_DEFINED( info.iPomHeightmap2 ) )
		pShader->LoadTexture( info.iPomHeightmap2 );

#if DEFCFG_DEFERRED_SHADING == 1
	if ( PARM_DEFINED( info.iAlbedo2 ) )
		pShader->LoadTexture( info.iAlbedo2 );

	LoadAlternateAlbedo( pShader, params, info.iAlbedo, info.iAlbedoHD );
	LoadAlternateAlbedo( pShader, params, info.iAlbedo2, info.iAlbedo2HD );

	if ( PARM_DEFINED( info.iAlbedo3 ) )
		pShader->LoadTexture( info.iAlbedo3 );

	if ( PARM_DEFINED( info.iAlbedo4 ) )
		pShader->LoadTexture( info.iAlbedo4 );

	if ( PARM_VALID( info.iMRAO ) && PARM_DEFINED( info.iMRAO ) )
		pShader->LoadTexture( info.iMRAO );
	// pbr_convert writes a 16x16 linear thumbnail with a mean of the
	// original texture in each texel. Estimate its DC component once
	// during material load, without reopening the VTF or reading the GPU.
	if ( PARM_VALID( info.iGeneratedAO ) && PARM_FLOAT( info.iGeneratedAO ) > 0.0f &&
		PARM_VALID( info.iMRAO ) && PARM_TEX( info.iMRAO ) )
	{
		ITexture *tex = params[info.iMRAO]->GetTextureValue();
		float sum = 0;
		if ( tex && !tex->IsError() )
		{
			for ( int y = 0; y < 4; ++y )
				for ( int x = 0; x < 4; ++x )
				{
					float rgb[3] = {};
					tex->GetLowResColorSample( ( x + 0.5f ) * 0.25f, ( y + 0.5f ) * 0.25f, rgb );
					sum += rgb[0];
				}
		}
		const float mean = sum * ( 1.0f / 16.0f );
		params[info.iGeneratedAO]->SetFloatValue( mean > 0.2f && mean <= 1.001f ? mean : 0.90f );
	}
	if ( PARM_VALID( info.iMRAO2 ) && PARM_DEFINED( info.iMRAO2 ) )
		pShader->LoadTexture( info.iMRAO2 );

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

// The pixel shader starts with transformed primary UVs (including POM).
// A second layer has its own transform in the original mesh coordinates.
// Build M2 * inverse(M1) once per material so the first transform isn't
// applied a second time to roads, terrain and their normal maps.
static void RelativeLayerUV( IMaterialVar **params, int iSecond, float *rows )
{
	PBR_GetTextureTransformRows( params, iSecond, rows );
	float m[8];
	PBR_GetTextureTransformRows( params, BASETEXTURETRANSFORM, m );
	const float det = m[0] * m[5] - m[1] * m[4];
	if ( fabsf( det ) < 1e-8f )
		return;
	for ( int r = 0; r < 8; r += 4 )
	{
		const float a = rows[r], b = rows[r + 1];
		rows[r] = ( a * m[5] - b * m[4] ) / det;
		rows[r + 1] = ( b * m[0] - a * m[1] ) / det;
		rows[r + 3] -= rows[r] * m[3] + rows[r + 1] * m[7];
	}
}

void DrawPassGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params,
	IShaderShadow* pShaderShadow, IShaderDynamicAPI* pShaderAPI,
	VertexCompressionType_t vertexCompression, CDeferredPerMaterialContextData *pDeferredContext )
{
	const bool bDeferredShading = DEFCFG_DEFERRED_SHADING == 1;

	const bool bModel = info.bModel;
	const bool bIsDecal = IS_FLAG_SET( MATERIAL_VAR_DECAL );
	const bool bOverlay = bIsDecal && !bModel && IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR )
		&& IS_FLAG_SET( MATERIAL_VAR_VERTEXALPHA );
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
	// Detail prop quads have no lightmap allocation. Reading TEXCOORD1
	// sampled the current brush page (often the white fallback).
	const bool bDetailProp = !bModel && !bIsDecal && !bMultiBlendPass && !bAlbedo2 &&
		PARM_VALID( info.iDetailProp ) && PARM_SET( info.iDetailProp );
	// LightmappedGeneric can use two independent normal layers on top
	// of one base texture. Only two albedos need vertex blend weights.
	const bool bTwoTexturePass = !bModel && bAlbedo2 && !bMultiBlendPass && !bIsDecal && !bAlphatest && !bNoCull;
	const bool bNoCullPass = bNoCull && !bMultiBlendPass && !bTwoTexturePass && !bIsDecal;
	const bool bPOMPass = !bModel && !bIsDecal && bBumpmap && !bMultiBlendPass && !bAlphatest && !bNoCullPass
		&& PARM_VALID( info.iPomHeightmap ) && PARM_TEX( info.iPomHeightmap )
		&& ( !( bTwoTexturePass && bBumpmap2 ) || ( PARM_VALID( info.iPomHeightmap2 ) && PARM_TEX( info.iPomHeightmap2 ) ) );
	const bool bDualNormal = bDeferredShading && bBumpmap2 && !bSSBump && !bAlphatest && !bNoCullPass
		&& !bTwoTexturePass && !bMultiBlendPass && !bPOMPass && !bIsDecal
		&& PARM_VALID( info.iBumpMask ) && PARM_TEX( info.iBumpMask );
	const bool bMRAO1 = bDeferredShading && PARM_VALID( info.iMRAO ) && PARM_TEX( info.iMRAO ) && !bMultiBlendPass;
	const bool bMRAO2 = bTwoTexturePass && PARM_VALID( info.iMRAO2 ) && PARM_TEX( info.iMRAO2 );
	const bool bMRAOPass = bMRAO1 || bMRAO2;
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
	const bool bDaylight = bSelfIllum && PARM_VALID( info.iDaylight ) && PARM_SET( info.iDaylight );
	auto fillSelfIllum = [&]( float *flEmit )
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
	};

	SHADOW_STATE
	{
		pShaderShadow->SetDefaultState();
		pShaderShadow->EnableSRGBWrite( false );

		if ( bIsDecal )
		{
			// 1-Pass Alpha-Blended PBR Decal (DEFERRED_RENDER_STAGE_GBUFFER_DECALS):
			// Bound RTs are 3x RGBA8888 (RT0=Albedo, RT1=Normals, RT2=Material; NO R32F!).
			// SeparateAlpha ZERO/ONE preserves Material AO (RT0.a), ShadingModel+Flags (RT1.a), and baked light or emission (RT2.a)!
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
			if ( !bMultiBlendPass && !bIsDecal )
			{
				// Lightmap UVs are on TEXCOORD1, even on unbumped surfaces.
				iTexCoordNum = 2;
				pTexCoordDim = NULL;
			}
			if ( bTwoTexturePass || bOverlay || bDetailProp )
				iVFmtFlags |= VERTEX_COLOR;
		}

		if ( bDeferredShading && !bIsDecal && !bMultiBlendPass )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER5, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE );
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

		if ( bDualNormal )
		{
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
		}

		// s2 belongs to Phong only on non-MRAO permutations.
		if ( bPhongmapPass || ( bMRAOPass && bTwoTexturePass ) )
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
		SET_STATIC_VERTEX_SHADER_COMBO( DECALMODE, bOverlay ? 2 : ( bIsDecal ? 1 : 0 ) );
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
		SET_STATIC_PIXEL_SHADER_COMBO( DUALNORMAL, bDualNormal );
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
			tmpBuf.SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_13, BASETEXTURETRANSFORM );

			// s0: HD albedo if provided, else $basetexture
			if ( bAlbedo )
			{
				const int iAlbTex = DeferredAlbedoSlot( params, info.iAlbedo, info.iAlbedoHD );
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER0, iAlbTex );
			}
			else
			{
				tmpBuf.BindStandardTexture( SHADER_SAMPLER0, TEXTURE_GREY );
			}

			if ( bBumpmap )
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER1, info.iBumpmap );

			if ( bDualNormal )
			{
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER3, info.iBumpmap2 );
				tmpBuf.BindTexture( pShader, SHADER_SAMPLER4, info.iBumpMask );
			}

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
					const int iAlb2Tex = DeferredAlbedoSlot( params, info.iAlbedo2, info.iAlbedo2HD );
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER9, iAlb2Tex );
				}
				else
				{
					tmpBuf.BindStandardTexture( SHADER_SAMPLER9, TEXTURE_GREY );
				}

				if ( bTwoTexturePass )
				{
					float secondLayer[8];
					RelativeLayerUV( params, info.iBaseTransform2, secondLayer );
					tmpBuf.SetPixelShaderConstant( 5, secondLayer, 2 );
					tmpBuf.SetPixelShaderConstant( 7, secondLayer, 2 );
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
			{
				if ( bMRAO1 )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER13, info.iMRAO );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER13, TEXTURE_WHITE );
				if ( bTwoTexturePass )
				{
					if ( bMRAO2 )
						tmpBuf.BindTexture( pShader, SHADER_SAMPLER2, info.iMRAO2 );
					else
						tmpBuf.BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );
					tmpBuf.SetPixelShaderConstant4( 14, bMRAO1 ? 1.0f : 0.0f, bMRAO2 ? 1.0f : 0.0f, 0.0f, 0.0f );
				}
			}

			if ( bDeferredShading && !bIsDecal )
			{
				if ( bSelfIllumMaskTex )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER14, info.iSelfIllumMask );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER14, TEXTURE_WHITE );

				if ( bEnvmapMaskTex )
					tmpBuf.BindTexture( pShader, SHADER_SAMPLER15, info.iEnvmapMask );
				else
					tmpBuf.BindStandardTexture( SHADER_SAMPLER15, TEXTURE_WHITE );
			}

			// c1 is set dynamically per-draw below so r_deferred_glass_facades toggles live without material reload.

			// c2: roughParams (x=roughness1, y=roughness2, z=bumpAlphaGlossMask, w=baseAlphaRoughMask or paint weight for single-layer MRAO)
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
				// A packed map replaces the base alpha workflow, so c2.w is
				// free here. Keep authored layers and non-model surfaces intact.
				if ( bModel && bMRAOPass && PARM_VALID( info.iAgedPaint ) )
					flBaseAlphaMaskMode = clamp( PARM_FLOAT( info.iAgedPaint ), 0.0f, 1.0f ) * 0.34f;
				// The source gloss map indicates polish, not raw metalness.
				// Mixing at half strength prevents black chips where it is white.
				tmpBuf.SetPixelShaderConstant4( 2, flRough1, flRough2,
					bMRAOPass ? 0.5f * flBumpMask : flBumpMask, flBaseAlphaMaskMode );
			}

			// c10: selfIllum (rgb = tint, w = mode: 0=off, 1=baseAlpha, 2=sSelfIllumMask.r, 3=sEnvmapMask.a)
			{
				if ( !bDaylight )
				{
					float flEmit[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
					if ( bSelfIllum )
						fillSelfIllum( flEmit );
					tmpBuf.SetPixelShaderConstant4( 10, flEmit[0], flEmit[1], flEmit[2], flEmit[3] );
				}
			}

			tmpBuf.End();

			pDeferredContext->SetCommands( CDeferredPerMaterialContextData::DEFSTAGE_GBUFFER, tmpBuf.Copy() );
		}

		pShaderAPI->SetDefaultState();

		if ( bModel && bFastVTex )
			pShader->SetHWMorphVertexShaderState( VERTEX_SHADER_SHADER_SPECIFIC_CONST_10, VERTEX_SHADER_SHADER_SPECIFIC_CONST_11, SHADER_VERTEXTEXTURE_SAMPLER0 );

		const bool bBaked = mat_hl2rpm_baked_active.GetBool() && bDeferredShading && !bMultiBlendPass && !bIsDecal;
		LightState_t lightState = { 0, false, false };
		if ( bBaked && bModel )
			pShaderAPI->GetDX9LightState( &lightState );

		DECLARE_DYNAMIC_VERTEX_SHADER( gbuffer_vs30 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, ( bModel && (int)vertexCompression ) ? 1 : 0 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, ( bModel && pShaderAPI->GetCurrentNumBones() > 0 ) ? 1 : 0 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( STATIC_LIGHT, ( lightState.m_bStaticLightVertex || ( bBaked && bDetailProp ) ) ? 1 : 0 );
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
		vPos[3] = 0.0f;
		const float flZScale = GetDeferredExt()->GetZScale();
		const int iLocalBody = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_LOCAL_BODY );
		const bool bMark = flZScale > 1.5f ||
			pShaderAPI->GetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SKY_SCALE ) > 0.0f;
		const bool bBody = !bMark && ( iLocalBody == 1 );
		const bool bViewmodel = !bMark && ( iLocalBody == 2 );
		const bool wrap = bModel && IS_FLAG_SET( MATERIAL_VAR_HALFLAMBERT ) && r_deferred_baked_wrap.GetBool();
		float zScale[4] = { flZScale, bViewmodel ? 1.0f : 0.0f, bBaked ? 1.0f : 0.0f, wrap ? 1.0f : 0.0f };
		const bool motionEligible = bDeferredShading && bModel && !bIsDecal && !bMultiBlendPass &&
			iLocalBody == 0 && !bMark && !iTreeSway;
		const DeferredPosePacket &packet = s_PoseMotion.data;
		// The token is part of the draw, so a queued draw can never use the
		// preceding model's bones. Skip the extra constants on rigid meshes.
		const bool poseMotion = motionEligible && packet.token && pShaderAPI->GetCurrentNumBones() > 0 &&
			pShaderAPI->GetVectorRenderingParameter( VECTOR_RENDERPARM_OBJECT_MOTION ).y == float( packet.token ) &&
			g_pHardwareConfig->NumVertexShaderConstants() >= 253;
		if ( poseMotion )
		{
			vPos[3] = 1.0f;
			pShaderAPI->SetVertexShaderConstant( 219, packet.centres[0], DeferredPosePacket::COUNT );
			pShaderAPI->SetVertexShaderConstant( 236, packet.steps[0], DeferredPosePacket::COUNT );
		}
		pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vPos );
		pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, GetDeferredExt()->GetForwardBase() );
		pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, zScale );
		if ( bDeferredShading )
			pShader->SetModulationPixelShaderDynamicState_LinearColorSpace( 13 );

		// c1: surfaceFlags (x=halfLambert, y=shadingModel, z=glassMask, w=transmission)
		{
			const bool bHasGlassMask = PARM_VALID( info.iGlassMask ) && PARM_SET( info.iGlassMask );
			const bool bGlassFacadesOn = r_deferred_glass_facades.GetBool() && r_deferred_pbr.GetBool();
			const float flHalfLambert = IS_FLAG_SET( MATERIAL_VAR_HALFLAMBERT ) ? 1.0f : 0.0f;
			// When r_deferred_glass_facades 0, force SHADINGMODEL_DEFAULT (0) instead of leaving SHADINGMODEL_GLASS_FACADE (5)
			// across the entire building facade!
			int glass = ( bHasGlassMask && bGlassFacadesOn ) ? clamp( PARM_INT( info.iGlassMask ), 0, 5 ) : 0;
			if ( ( glass == 3 && !bBumpmap ) || ( glass == 4 && !bEnvmapMaskTex ) )
				glass = 0;
			const float flShadingModel = ( bHasGlassMask && !glass ) ? 0.0f
				: ( ( PARM_VALID( info.iShadingModel ) && PARM_DEFINED( info.iShadingModel ) )
					? (float)clamp( PARM_INT( info.iShadingModel ), 0, 7 ) : 0.0f );
			const float flGlassMask = (float)glass;
			const float flTransmission = ( PARM_VALID( info.iTransmission ) && PARM_DEFINED( info.iTransmission ) )
				? clamp( PARM_FLOAT( info.iTransmission ), 0.0f, 1.0f ) : 0.0f;
			const float flSurfaceFlags[4] = { flHalfLambert, flShadingModel, flGlassMask, flTransmission };
			pShaderAPI->SetPixelShaderConstant( 1, flSurfaceFlags, 1, true );
		}

		// c3: passMarks (x=3D skybox, y=local first-person body, z=debug white albedo, w=decalUseAlpha [DECAL==1] or noPuddle [DECAL==0])
		{
			const bool bDecalUseAlpha = bIsDecal && ( IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT ) || bAlphatest );
			const int noPuddle = bModel ? 1 :
				( PARM_VALID( info.iNoPuddle ) && PARM_DEFINED( info.iNoPuddle )
					? clamp( PARM_INT( info.iNoPuddle ), 0, 3 ) : 0 );
			const float flPassMarks[4] = {
				bMark ? 1.0f : 0.0f,
				bBody ? 1.0f : 0.0f,
				( bIsDecal && r_deferred_overlay_debug.GetInt() ) ? (float)( r_deferred_overlay_debug.GetInt() + 1 ) :
					( r_deferred_debug_lighting_only.GetBool() ? 1.0f : 0.0f ),
				// Roofs in the 3D sky cannot collect water. On that layer the
				// coverage bit records exemption from the authored range fog.
				bIsDecal ? (float)bDecalUseAlpha : bMark ?
					( IS_FLAG_SET( MATERIAL_VAR_NOFOG ) ? 1.0f : 0.0f ) : (float)noPuddle
			};
			pShaderAPI->SetPixelShaderConstant( 3, flPassMarks, 1, true );
		}

		// c9: PBR material params (x=metalness, y=dielectricF0Encoded [0.5=4%], z=cavityStrength, w=cavityWhite)
		{
			const bool bPBROn = r_deferred_pbr.GetBool();
			const bool bGlassMask = PARM_VALID( info.iGlassMask ) && PARM_SET( info.iGlassMask ) && r_deferred_glass_facades.GetBool();
			float flMetal = ( bPBROn && PARM_VALID( info.iMetalness ) && PARM_DEFINED( info.iMetalness ) )
				? clamp( PARM_FLOAT( info.iMetalness ), 0.0f, 1.0f ) : 0.0f;
			const float flSpec = ( bPBROn && PARM_VALID( info.iSpecular ) && PARM_DEFINED( info.iSpecular ) )
				? clamp( PARM_FLOAT( info.iSpecular ), 0.0f, 4.0f ) : ( bPBROn ? 1.0f : 0.0f );
			const float flF0Enc = clamp( flSpec * 0.5f * r_deferred_pbr_specular.GetFloat(), 0.0f, 1.0f );
			float flCavity = ( bPBROn && !bGlassMask ) ? r_deferred_pbr_cavity.GetFloat() : 0.0f;
			float flCavityWhite = r_deferred_pbr_cavity_white.GetFloat();
			// c9.zw drive the albedo-derived fallback only without an MRAO.
			// Packed RGB needs just one multiply-add and no extra fetch.
			if ( bMRAOPass && !bTwoTexturePass && !bIsDecal )
			{
				const float mean = bBaked && !bModel && PARM_VALID( info.iGeneratedAO )
					? PARM_FLOAT( info.iGeneratedAO ) : 0.0f;
				flCavity = mean > 0.0f ? r_deferred_generated_ao.GetFloat() : 1.0f;
				flCavityWhite = ( 1.0f - flCavity ) * clamp( mean, 0.0f, 1.0f );
				// On a single packed layer metalness comes from the texture.
				// Reuse c9.x as the amount of exposed coating. c2.z still
				// indicates the original normal map's gloss mask.
				const bool generated = !bGlassMask && !bModel && PARM_VALID( info.iGeneratedMetal ) && PARM_SET( info.iGeneratedMetal );
				const bool masked = bBumpmap && !bSSBump && PARM_VALID( info.iGlossMask ) && PARM_SET( info.iGlossMask );
				flMetal = generated ? ( masked ? 0.5f : 0.30f ) * r_deferred_generated_metal.GetFloat() : 0.0f;
			}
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

		if ( bDeferredShading && ( bMultiBlendPass || bIsDecal ) )
		{
			const float baked[4] = { 0.0f, 1.0f, r_deferred_pbr.GetBool() ? 1.0f : 0.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 12, baked, 1, true );
		}
		if ( bDeferredShading && !bMultiBlendPass && !bIsDecal )
		{
			// Atlas page and ambient cube change per draw, even when the VMT is unchanged.
			// Viewmodels use a short depth range, but Source still supplies
			// a lighting origin and an ambient cube for the player's hands.
			// Retain it in hybrid maps just as for other moving models.
			const bool bUseVertex = lightState.m_bStaticLightVertex || lightState.m_bAmbientLight || lightState.m_nNumLights > 0;
			// Unlike a static prop, a model lit by the engine's ambient cube
			// has no sun in vBaked (see gbuffer_vs30). Mark it in normal.a.
			const bool moving = bModel && !lightState.m_bStaticLightVertex && !bViewmodel
				&& r_deferred_model_light.GetBool();
			const float source = moving ? 3.0f : ( bModel || bDetailProp ) ? 2.0f : 1.0f;
			const float baked[4] = {
				bBaked && !bMark && ( !bModel || bUseVertex ) ? source : 0.0f,
				pShaderAPI->GetLightMapScaleFactor(), r_deferred_pbr.GetBool() ? 1.0f : 0.0f, r_deferred_baked_chroma.GetBool() ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 12, baked, 1, true );
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, bBaked && !bModel && !bDetailProp ? TEXTURE_LIGHTMAP : TEXTURE_WHITE );
			if ( bBaked && bModel && !lightState.m_bStaticLightVertex )
				pShader->SetAmbientCubeDynamicStateVertexShader();
		}

		if ( bDualNormal )
		{
			// TextureScroll proxies update both matrices on bind. Avoid
			// caching their offsets in a material command buffer.
			float waves[16];
			RelativeLayerUV( params, info.iBumpTransform, waves );
			RelativeLayerUV( params, info.iBumpTransform2, waves + 8 );
			pShaderAPI->SetPixelShaderConstant( 5, waves, 4, true );
		}

		if ( bPOMPass )
		{
			float flPOM[4];
			PBR_GetReliefConstants( PARM_VALID( info.iPomScale ) ? PARM_FLOAT( info.iPomScale ) : 0.0f,
				GetDeferredExt()->IsReflectionView(), flPOM );
			pShaderAPI->SetPixelShaderConstant( 4, flPOM, 1, true );
		}
		float wind[4];
		if ( iTreeSway > 0 )
			PBR_SetTreeSwayConstants( pShaderAPI, iTreeSway, wind );

		pShaderAPI->ExecuteCommandBuffer( pDeferredContext->GetCommands( CDeferredPerMaterialContextData::DEFSTAGE_GBUFFER ) );

		if ( bDeferredShading || bAlphatest )
		{
			const int state = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_COVERAGE );
			const int phase = state & 31;
			const bool temporal = bDeferredShading && phase > 0 && phase <= 16 && iLocalBody == 0
				&& !GetDeferredExt()->IsReflectionView() && !bIsDecal;
			const float bias = temporal ? r_deferred_taa_texture_bias.GetFloat() - ( state >> 5 ) / 256.0f : 0.0f;
			float mask[4] = { 0.5f, bias, 0.0f, 0.0f };
			if ( bAlphatest )
			{
				PARM_VALIDATE( info.iAlphatestRef );
				mask[0] = PARM_FLOAT( info.iAlphatestRef );
				if ( temporal )
				{
					mask[1] += r_deferred_taa_mask_bias.GetFloat();
					if ( IS_FLAG_SET( MATERIAL_VAR_ALLOWALPHATOCOVERAGE ) )
					{
						// The sub-pixel jitter samples the cutout. A second screen-space
						// dither breaks up fine strands. Keep authored extreme clip points.
						if ( mask[0] >= 0.20f && mask[0] <= 0.80f )
						{
							const float weight = r_deferred_taa_coverage.GetFloat();
							mask[0] += weight * ( clamp( mask[0], 0.42f, 0.58f ) - mask[0] );
						}
					}
				}
			}
			if ( poseMotion )
			{
				// The vertex shader has supplied an approximate joint delta.
				// Tag it separately from rigid and wind motion so resolving
				// a moving limb does not change coverage on moving wire.
				const float identity[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
				pShaderAPI->SetPixelShaderConstant( 16, identity, 3, true );
				mask[3] = 2.0f;
			}
			else if ( bDeferredShading && !bIsDecal && !bMultiBlendPass && iLocalBody == 0 &&
				pShaderAPI->GetVectorRenderingParameter( VECTOR_RENDERPARM_OBJECT_MOTION ).x > 0.5f )
			{
				const Vector shift = pShaderAPI->GetVectorRenderingParameter( VECTOR_RENDERPARM_PREV_OFFSET );
				Vector4D delta[3];
				for ( int i = 0; i < 3; ++i )
				{
					const Vector row = pShaderAPI->GetVectorRenderingParameter( VECTOR_RENDERPARM_PREV_X + i );
					delta[i].Init( row.x, row.y, row.z, shift[i] );
				}
				pShaderAPI->SetPixelShaderConstant( 16, delta[0].Base(), 3, true );
				mask[3] = 1.0f;
			}
			if ( iTreeSway > 0 )
			{
				// Model-space wind is evaluated per vertex. TEXCOORD6 can carry
				// its world displacement when no rigid transform was submitted.
				float previous[4] = { 0, 0, 0, 0 };
#if DEFCFG_DEFERRED_SHADING == 1 && DEFCFG_LIGHTCTRL_PACKING
				ITexture *target = GetDeferredExt()->GetTexture_Specular();
				if ( temporal && !bMark && mask[3] == 0 && pShaderAPI->GetCurrentNumBones() <= 1 &&
					r_deferred_motion_sway.GetBool() && PBR_TreeSwayEnabled() &&
					target && target->GetImageFormat() == IMAGE_FORMAT_RGBA16161616 &&
					GetDeferredExt()->PrepareTreeMotion( wind, previous ) )
				{
					const float identity[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
					pShaderAPI->SetPixelShaderConstant( 16, identity, 3, true );
					mask[3] = 1.0f;
				}
#endif
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, previous, 1, true );
			}
			pShaderAPI->SetPixelShaderConstant( 0, mask, 1, true );
		}

		if ( bDaylight )
		{
			const weatherData_t &sky = GetDeferredExt()->GetWeatherData();
			float emit[4];
			fillSelfIllum( emit );
			if ( sky.bEnabled )
			{
				const float factor = clamp( sky.vecSkyZenith.w, 0.03f, 1.0f );
				const float night = clamp( sky.vecSunColor.w, 0.0f, 1.0f );
				const float brightness = factor * ( 1.0f - 0.64f * night );
				// The stock roof panel uses base alpha on every face, including
				// the artificial lights on the walls. Select by geometric normal.
				if ( PARM_INT( info.iDaylight ) == 2 && emit[3] == 1.0f )
					emit[3] = 5.0f + brightness;
				else
				{
					emit[0] *= brightness * ( 1.0f - 0.36f * night );
					emit[1] *= brightness * ( 1.0f - 0.15f * night );
					emit[2] *= brightness;
				}
			}
			pShaderAPI->SetPixelShaderConstant( 10, emit, 1, true );
		}
	}

	pShader->Draw();
}
