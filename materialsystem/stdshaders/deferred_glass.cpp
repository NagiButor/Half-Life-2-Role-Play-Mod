//========= HL2RPM ============================================================//
//
// Purpose: DEFERRED_GLASS - panes of glass (windows, doors, the glass of vehicles and
//          lamps) as glass: what lies behind seen through it, its surroundings mirrored by
//          the angle of the view (the sky and the ground outdoors, a dim room under a roof),
//          the sun glinting on it in the shadow of the cascades, the dirt of its texture lit
//          like a surface. See deferred_glass_ps30.fxc.
//
//          The blended panes of the stock materials (LightmappedGeneric / VertexLitGeneric with
//          $translucent) used to fall back to the forward shaders: lit by the lightmap baked at
//          one time of day and mirroring the engine's default cubemap on maps without built
//          ones - half opaque grey, greenish, as bright at night as by day. The client gives
//          them this shader (materialsystem_passthru.cpp, IsGlassMaterial).
//
//=============================================================================//

#include "deferred_includes.h"
#include "deferred_local_probe.h"
#include "hl2rpm_pbr.h"
#include "meridian_surface_air.h"
#include "meridian_surface_shaft.h"

#include "deferred_decal_vs30.inc"
#include "deferred_glass_ps30.inc"
#include "meridian_window_ps30.inc"

static ConVar r_deferred_glass( "r_deferred_glass", "1", 0, "Panes of glass as glass: see-through, mirroring the sky by the angle of the view, the sun glinting on them (0 = drawn as the stock material)" );
static ConVar r_deferred_glass_reflect( "r_deferred_glass_reflect", "1", 0, "Glass: scale of what it mirrors", true, 0.0f, true, 4.0f );
static ConVar r_deferred_glass_dirt( "r_deferred_glass_dirt", "0.3", 0,
	"Glass: how much of the stock texture's opacity is dirt on the pane (the rest only made the pane visible)", true, 0.0f, true, 1.0f );
static ConVar r_deferred_glass_roughness( "r_deferred_glass_roughness", "0.05", 0, "Glass: roughness of the panes", true, 0.0f, true, 1.0f );
static ConVar r_deferred_glass_glint( "r_deferred_glass_glint", "1", 0, "Glass: scale of the sun's glint", true, 0.0f, true, 8.0f );
static ConVar r_deferred_glass_room( "r_deferred_glass_room", "0.12", 0,
	"Glass under a roof: what it mirrors, of the light of the open sky", true, 0.0f, true, 2.0f );
static ConVar r_deferred_glass_frame( "r_deferred_glass_frame", "0.85", 0,
	"Glass: the opacity of the texture from which it is a frame painted into it (stays opaque)", true, 0.2f, true, 1.0f );
static ConVar r_deferred_glass_debug( "r_deferred_glass_debug", "0", FCVAR_CHEAT, "Glass: 1 = outdoors (green) / under a roof (red), 2 = the sun on it, 3 = Fresnel, 4 = local cubemap contribution before Fresnel" );
static ConVar r_deferred_glass_ssr( "r_deferred_glass_ssr", "1", FCVAR_ARCHIVE, "Glass mirrors the scene around it (screen space reflections; the sky where the trace misses)" );
static ConVar r_deferred_glass_ssr_steps( "r_deferred_glass_ssr_steps", "16", 0, "Glass reflections: steps of the trace", true, 4.0f, true, 20.0f );
static ConVar r_deferred_glass_ssr_thickness( "r_deferred_glass_ssr_thickness", "24", 0, "Glass reflections: how thick a surface is taken to be (units)", true, 1.0f, true, 256.0f );

BEGIN_VS_SHADER( DEFERRED_GLASS, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( GLASS_ROUGHNESS, SHADER_PARAM_TYPE_FLOAT, "-1", "roughness of the pane (-1 = r_deferred_glass_roughness)" )
		SHADER_PARAM( GLASS_F0, SHADER_PARAM_TYPE_FLOAT, "0.08", "reflectance from the front (a pane: two surfaces of 4 %)" )
		SHADER_PARAM( GLASS_DIRT, SHADER_PARAM_TYPE_FLOAT, "-1", "how much of the texture's opacity is dirt on the pane (-1 = r_deferred_glass_dirt)" )
		SHADER_PARAM( GLASS_MODEL, SHADER_PARAM_TYPE_BOOL, "0", "the material of a model (its stock shader was VertexLitGeneric)" )
		SHADER_PARAM( GLASS_SHATTERED, SHADER_PARAM_TYPE_BOOL, "0", "BreakableSurface with separate edge and face UVs" )
		SHADER_PARAM( DETAIL, SHADER_PARAM_TYPE_TEXTURE, "", "Continuous cracked pane" )
		SHADER_PARAM( DETAILSCALE, SHADER_PARAM_TYPE_FLOAT, "1", "Crack texture scale" )
		SHADER_PARAM( ENVMAPMASK, SHADER_PARAM_TYPE_TEXTURE, "", "Local reflectance of cracked glass" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "the sky-view LUT of the procedural sky" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Filtered outdoor column heights" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
		SET_FLAGS( MATERIAL_VAR_NO_DEBUG_OVERRIDE );
		if ( params[ GLASS_MODEL ]->IsDefined() && params[ GLASS_MODEL ]->GetIntValue() != 0 )
		{
			SET_FLAGS( MATERIAL_VAR_MODEL );
		}
		else
		{
			SET_FLAGS2( MATERIAL_VAR2_LIGHTING_LIGHTMAP );
		}
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		if ( !params[ GLASS_ROUGHNESS ]->IsDefined() )
			params[ GLASS_ROUGHNESS ]->SetFloatValue( -1.0f );
		if ( !params[GLASS_SHATTERED]->IsDefined() )
			params[GLASS_SHATTERED]->SetIntValue( 0 );
		if ( !params[DETAILSCALE]->IsDefined() )
			params[DETAILSCALE]->SetFloatValue( 1.0f );
		if ( !params[ GLASS_F0 ]->IsDefined() )
			params[ GLASS_F0 ]->SetFloatValue( 0.08f );
		if ( !params[ GLASS_DIRT ]->IsDefined() )
			params[ GLASS_DIRT ]->SetFloatValue( -1.0f );
		// (a parameter left at its default is not "defined": nothing would load the texture)
		if ( !params[ SKYVIEWLUT ]->IsDefined() )
			params[ SKYVIEWLUT ]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
	}

	SHADER_FALLBACK
	{
		if ( !GetDeferredExt()->IsDeferredLightingEnabled() )
		{
			if ( params[GLASS_SHATTERED]->GetIntValue() )
				return "ShatteredGlass";
			return ( params[ GLASS_MODEL ]->IsDefined() && params[ GLASS_MODEL ]->GetIntValue() != 0 ) ? "VertexLitGeneric" : "LightmappedGeneric";
		}
		return 0;
	}

	SHADER_INIT
	{
		LoadTexture( BASETEXTURE );
		if ( params[GLASS_SHATTERED]->GetIntValue() )
		{
			LoadTexture( DETAIL );
			if ( params[ENVMAPMASK]->IsDefined() )
				LoadTexture( ENVMAPMASK );
		}
		if ( params[ SKYVIEWLUT ]->IsDefined() )
			LoadTexture( SKYVIEWLUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		LoadTexture( ROOFMAP );
	}

	HL2RPM_EXTENDED_DRAW
	{
		const bool broken = params[GLASS_SHATTERED]->GetIntValue() != 0;
		// only where the scene gets its colors: nothing of a pane in the G-buffer or the shadow maps
		const int iStage = pShaderAPI ? pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE )
			: DEFERRED_RENDER_STAGE_INVALID;
		if ( pShaderShadow == NULL &&
			iStage != DEFERRED_RENDER_STAGE_COMPOSITION &&
			iStage != DEFERRED_RENDER_STAGE_FORWARD_ONLY &&
			iStage != DEFERRED_RENDER_STAGE_INVALID )
		{
			Draw( false );
			Draw( false ); // reserved second snapshot, only drawn for live SSR
			return;
		}

		const bool refill = DrawPane( params, pShaderShadow, pShaderAPI, vertexCompression, broken, false );
		// Live SSR uses the same sampler as the lamp field. Its optional
		// additive draw also carries the near shaft on shattered glass.
		if ( pShaderShadow || refill )
			DrawPane( params, pShaderShadow, pShaderAPI, vertexCompression, broken, true );
		else
			Draw( false );
	}

	bool DrawPane( IMaterialVar **params, IShaderShadow *pShaderShadow, IShaderDynamicAPI *pShaderAPI,
		VertexCompressionType_t vertexCompression, bool broken, bool scatterOnly )
	{
		bool refill = false;
		const bool bVertexAlpha = !broken && IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR ) && IS_FLAG_SET( MATERIAL_VAR_VERTEXALPHA );
		const bool brush = !IS_FLAG_SET( MATERIAL_VAR_MODEL ) && !bVertexAlpha;

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthWrites( false );
			// premultiplied: the pane's color added, what is behind it kept by its alpha
			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_ONE, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( DEFCFG_USE_SRGB_CONVERSION != 0 );
			if ( IS_FLAG_SET( MATERIAL_VAR_NOCULL ) )
				pShaderShadow->EnableCulling( false );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, DEFCFG_USE_SRGB_CONVERSION != 0 );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, false );
			// Linear FP16 HDR SceneCopy: disable HW sRGB read (matches hl2rpm_mirror & defpass_composite)
			pShaderShadow->EnableTexture( SHADER_SAMPLER4, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER5, true ); // _rt_hl2rpm_sky_ibl (FP16)
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
			pShaderShadow->EnableTexture( SHADER_SAMPLER6, true ); // SSR depth pyramid or baked lamp field
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );
			EnableMeridianSurfaceAir( pShaderShadow );
			pShaderShadow->EnableTexture( SHADER_SAMPLER15, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER15, g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE );
			for ( int i = SHADER_SAMPLER7; i <= SHADER_SAMPLER10; ++i )
			{
				pShaderShadow->EnableTexture( (Sampler_t)i, true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)i, false );
			}

			if ( broken )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, DEFCFG_USE_SRGB_CONVERSION != 0 );
				pShaderShadow->EnableTexture( SHADER_SAMPLER14, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER14, false );
			}
			else
				EnableMeridianFrontShaft( pShaderShadow );

			unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL;
			if ( !broken )
				flags |= VERTEX_FORMAT_COMPRESSED;
			if ( bVertexAlpha )
				flags |= VERTEX_COLOR;
			int pTexCoordDim[3] = { 2, 2, 2 };
			pShaderShadow->VertexShaderVertexFormat( flags, broken ? 3 : ( brush ? 2 : 1 ), pTexCoordDim, 0 );

			DECLARE_STATIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, bVertexAlpha );
			SET_STATIC_VERTEX_SHADER_COMBO( BRUSH_PANE, broken ? 2 : ( brush ? 1 : 0 ) );
			SET_STATIC_VERTEX_SHADER( deferred_decal_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_glass_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( VERTEXALPHA, bVertexAlpha );
			SET_STATIC_PIXEL_SHADER_COMBO( BROKEN_PANE, broken ? ( scatterOnly ? 2 : 1 ) : 0 );
			SET_STATIC_PIXEL_SHADER( deferred_glass_ps30 );

			DefaultFog();
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, !brush && pShaderAPI->GetCurrentNumBones() > 0 ? 1 : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
			SET_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
			// (the 3D skybox: its own coordinates - no shadow maps or rain map of it)
			const bool bSkybox = GetDeferredExt()->GetZScale() > 1.5f;

			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepthMip = ( pDepthMip != NULL && !pDepthMip->IsError() );
			ITexture *pSceneCopy = GetDeferredExt()->IsHDRSceneActive() ? GetDeferredExt()->GetTexture_SceneCopy() : NULL;
			const bool bHaveSceneCopy = ( pSceneCopy != NULL && !pSceneCopy->IsError() );
			const bool bSSR = !scatterOnly && r_deferred_glass_ssr.GetBool() && bHaveDepthMip && bHaveSceneCopy && !bSkybox && !GetDeferredExt()->IsReflectionView();
			refill = broken && bSSR && !pShaderAPI->GetPixelFogCombo() && !r_deferred_glass_debug.GetBool()
				&& pShaderAPI->GetFloatRenderingParameter( FLOAT_RENDERPARM_MERIDIAN_SHAFT_FADE ) > 0.0f;

			static ConVarRef localCubemap( "r_deferred_ibl_local_cubemap" );
			const deferredLocalProbe_t &probe = GetDeferredExt()->GetLocalProbe();
			const bool bLocal = !scatterOnly && !bSkybox && !GetDeferredExt()->IsReflectionView() && localCubemap.GetBool()
				&& probe.pA && !probe.pA->IsError();

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_glass_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_LOCAL_CUBEMAP, bLocal ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_SSR, bSSR ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( deferred_glass_ps30 );

			BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			if ( brush )
				SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, BASETEXTURETRANSFORM );
			if ( broken )
			{
				SetVertexShaderTextureScale( VERTEX_SHADER_SHADER_SPECIFIC_CONST_5, DETAILSCALE );
				BindTexture( SHADER_SAMPLER13, DETAIL );
				if ( params[ENVMAPMASK]->IsTexture() )
					BindTexture( SHADER_SAMPLER14, ENVMAPMASK );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER14, TEXTURE_WHITE );
			}
			else
				BindMeridianFrontShaft( this, pShaderAPI );
			ITexture *pShadowTex = GetDeferredExt()->GetTexture_ShadowDepth_Ortho( 0 );
			if ( pShadowTex != NULL )
				BindTexture( SHADER_SAMPLER1, pShadowTex );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );
			ITexture *pRainDepth = GetDeferredExt()->GetTexture_RainMap();
			const bool bRainMap = !bSkybox && w.bEnabled && w.bRainMapValid && pRainDepth != NULL;
			if ( bRainMap )
				BindTexture( SHADER_SAMPLER2, pRainDepth );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );

			// the vertex shader of the decals: its G-buffer depth goes unused
			float vEye[4] = { 0, 0, 0, 0 };
			pShaderAPI->GetWorldSpaceCameraPosition( vEye );
			const float zScale[4] = { GetDeferredExt()->GetZScale(), 0, 0, 0 };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vEye );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, GetDeferredExt()->GetForwardBase() );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, zScale );

			// the eye of this view, the direction to the sun, its first three cascades
			pShaderAPI->SetPixelShaderConstant( 0, vEye, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, light.vecLight.Base(), 1, true );
			for ( int i = 0; i < 3; i++ )
			{
				const shadowData_ortho_t &data = GetDeferredExt()->GetShadowData_Ortho( i );
				pShaderAPI->SetPixelShaderConstant( 2 + i * 3, data.matWorldToTexture.Base(), 3, true );
				// Store cascade UV transforms in c77..c79 to avoid clobbering reserved engine c28 (cFlashlightColor)!
				pShaderAPI->SetPixelShaderConstant( 77 + i, data.vecUVTransform.Base(), 1, true );
			}

			// the sun's light; the light of the sky above, at the horizon and of the ground below
			// (in the light buffer's units, as the composite's open sky, c36)
			const float flSkyBoost = GetGISkyBoost( GetDeferredExt()->GetGIData(), w );
			const bool bShadow = !bSkybox && light.bEnabled && light.bShadow && pShadowTex != NULL;
			float c58[4] = { 0, 0, 0, bShadow ? 1.0f : 0.0f };
			float c59[4] = { 0.5f, 0.55f, 0.6f, 1.0f }, c60[4] = { 0.6f, 0.62f, 0.65f, 0.0f }, c61[4] = { 0.2f, 0.2f, 0.2f, 0.0f };
			if ( light.bEnabled )
			{
				for ( int i = 0; i < 3; i++ )
				{
					c58[i] = light.diff[i];
					c59[i] = light.ambh[i] * flSkyBoost;
					// (the horizon: brighter and paler than the zenith; the ground: what the sun and
					// the sky light, about a fifth of it mirrored back)
					c60[i] = ( light.ambh[i] * 0.6f + light.ambl[i] * 0.4f ) * flSkyBoost * 1.15f;
					c61[i] = ( light.ambl[i] * flSkyBoost + light.diff[i] * 0.35f ) * 0.22f;
				}
			}
			pShaderAPI->SetPixelShaderConstant( 58, c58, 1, true );
			pShaderAPI->SetPixelShaderConstant( 59, c59, 1, true );
			pShaderAPI->SetPixelShaderConstant( 60, c60, 1, true );
			pShaderAPI->SetPixelShaderConstant( 61, c61, 1, true );

			const float flRoughness = ( params[ GLASS_ROUGHNESS ]->GetFloatValue() >= 0.0f ) ? params[ GLASS_ROUGHNESS ]->GetFloatValue() : r_deferred_glass_roughness.GetFloat();
			const float flDirt = ( params[ GLASS_DIRT ]->GetFloatValue() >= 0.0f ) ? params[ GLASS_DIRT ]->GetFloatValue() : r_deferred_glass_dirt.GetFloat();
			const float c62[4] = { clamp( flRoughness, 0.0f, 1.0f ), params[ GLASS_F0 ]->GetFloatValue(), r_deferred_glass_reflect.GetFloat(), flDirt };
			pShaderAPI->SetPixelShaderConstant( 62, c62, 1, true );
			pShaderAPI->SetPixelShaderFogParams( 63 );
			BindMeridianSurfaceAir( this, pShaderAPI, true, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
				params[SKYVIEWLUT]->IsTexture() ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
				params[ROOFMAP]->IsTexture() ? params[ROOFMAP]->GetTextureValue() : NULL, SHADER_SAMPLER12 );

			// the rain map: is there a roof above (24 units of margin, as the motes take)
			pShaderAPI->SetPixelShaderConstant( 64, w.matRainMap.Base(), 3, true );
			// The query already starts on the viewer's side of the glass.
			// A second 24-unit vertical bias let the sky leak through the
			// top of a window even when its entire room was covered.
			const float c67[4] = { w.vecRainMapParams.x, bRainMap ? 1.0f : 0.0f, r_deferred_glass_room.GetFloat(),
				(float)r_deferred_glass_debug.GetInt() };
			pShaderAPI->SetPixelShaderConstant( 67, c67, 1, true );
			static ConVarRef baked( "mat_hl2rpm_baked_active" );
			static ConVarRef gain( "r_deferred_baked_gain" );
			const bool atlas = brush && baked.GetBool() && !bSkybox;
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER15, atlas ? TEXTURE_LIGHTMAP : TEXTURE_BLACK );
			const deferredBakeField_t &field = GetDeferredExt()->GetBakeField();
			const float sky = clamp( w.vecSkyZenith.w, 0.03f, 1.0f );
			const float daylight = w.bEnabled && field.origin.w > 0.0f ? Lerp( field.authored, sky * sqrtf( sky ), 1.0f ) : 1.0f;
			const float c68[4] = { r_deferred_glass_glint.GetFloat(), r_deferred_glass_frame.GetFloat(),
				daylight, atlas ? gain.GetFloat() * pShaderAPI->GetLightMapScaleFactor() : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 68, c68, 1, true );

			// HL2RPM (Phase 3): Unified Depth-Pyramid SSR + Dynamic Prefiltered Sky IBL
			if ( broken && !bSSR )
				BindMeridianFrontShaft( this, pShaderAPI, SHADER_SAMPLER3, SHADER_SAMPLER4 );
			else
			{
				BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_Depth() );
				if ( bSSR )
					BindTexture( SHADER_SAMPLER4, pSceneCopy );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_BLACK );
			}

			ITexture *pSkyIBL = GetDeferredExt()->GetTexture_SkyIBL();
			const bool bSkyIBL = ( pSkyIBL != NULL && !pSkyIBL->IsError() );
			if ( bSkyIBL )
				BindTexture( SHADER_SAMPLER5, pSkyIBL );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_BLACK );

			// The atlas on a fixed interior, a split bake or an authored
			// night map is already local light. Only mixed daylight maps
			// need to separate the sun from the surrounding lamps.
			const float mixed = atlas && w.bEnabled && field.origin.w > 0.0f && field.scale.w >= 0.0f
				? clamp( ( field.origin.w - 0.15f ) / 0.30f, 0.0f, 1.0f ) * ( 1.0f - field.authored ) : 0.0f;
			const bool sampleLamp = mixed > 0.0f && field.texture && !field.texture->IsError();
			if ( bSSR )
			{
				BindTexture( SHADER_SAMPLER6, pDepthMip );
				refill |= sampleLamp && !r_deferred_glass_debug.GetBool();
			}
			else if ( sampleLamp )
				BindTexture( SHADER_SAMPLER6, field.texture );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER6, TEXTURE_BLACK );
			const float c80[4] = { field.origin.x, field.origin.y, field.origin.z, mixed };
			const float c82[4] = { gain.GetFloat(), sampleLamp ? 1.0f : 0.0f,
				field.daylight ? 1.0f : 0.0f, scatterOnly ? 1.0f : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 80, c80, 1, true );
			pShaderAPI->SetPixelShaderConstant( 81, field.scale.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 82, c82, 1, true );

			pShaderAPI->SetPixelShaderConstant( 69, GetDeferredExt()->GetMainViewToScreenTexBase(), 4, true );
			const float *pFwd = GetDeferredExt()->GetForwardBase();
			const float c73[4] = { pFwd[0], pFwd[1], pFwd[2], bSSR ? 1.0f : 0.0f };
			pShaderAPI->SetPixelShaderConstant( 73, c73, 1, true );
			const float c74[4] = { (float)r_deferred_glass_ssr_steps.GetInt(), 1.0f, r_deferred_glass_ssr_thickness.GetFloat() / 24.0f, 4.0f };
			pShaderAPI->SetPixelShaderConstant( 74, c74, 1, true );

			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
			pShaderAPI->SetPixelShaderConstant( 75, atlasInfo.Base(), 1, true );
			if ( bLocal )
			{
				const deferredProbeSample_t &from = probe.previous;
				BindTexture( SHADER_SAMPLER7, probe.pA );
				BindTexture( SHADER_SAMPLER8, probe.pB ? probe.pB : probe.pA );
				BindTexture( SHADER_SAMPLER9, from.pA ? from.pA : probe.pA );
				BindTexture( SHADER_SAMPLER10, from.pB ? from.pB : probe.pA );
				CommitDeferredProbe( pShaderAPI, 48, probe, 0 );
				CommitDeferredProbe( pShaderAPI, 52, from, 0 );
			}
			const float exposure = w.bEnabled ? clamp( w.vecSkyZenith.w, 0.05f, 1.35f ) : 0.75f;
			const float c76[4] = { bSkyIBL ? 1.0f : 0.0f, bHaveDepthMip ? 1.0f : 0.0f, exposure * 0.65f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 76, c76, 1, true );
		}
		Draw();
		return refill;
	}
END_SHADER

// Stock dev_windowportal has no diffuse surface. At full opacity the
// portal is the last visible surface along the ray, including for fog,
// SSAO, and volumetric occlusion. The sorted pass supplies room colour.
BEGIN_VS_SHADER( DEFERRED_WINDOWPORTAL, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( ENVMAP, SHADER_PARAM_TYPE_TEXTURE, "", "BSP room cubemap" )
		SHADER_PARAM( FACADE_CENTER, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "BSP env_cubemap position" )
		SHADER_PARAM( FACADE_MIN, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "BSP probe bounds, minimum" )
		SHADER_PARAM( FACADE_MAX, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "BSP probe bounds, maximum" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky-view LUT" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Filtered outdoor column heights" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
		SET_FLAGS( MATERIAL_VAR_NO_DEBUG_OVERRIDE );
	}

	SHADER_FALLBACK
	{
		if ( !GetDeferredExt()->IsDeferredLightingEnabled() )
			return "WindowImposter";
		return 0;
	}

	SHADER_INIT
	{
		LoadCubeMap( ENVMAP );
		params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		LoadTexture( SKYVIEWLUT );
		LoadTexture( ROOFMAP );
	}

	void DrawWindow( IMaterialVar **params, IShaderShadow *pShaderShadow,
		IShaderDynamicAPI *pShaderAPI, bool depth )
	{
		if ( pShaderShadow )
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthWrites( depth );
			pShaderShadow->EnableAlphaWrites( depth );
			pShaderShadow->EnableSRGBWrite( !depth && DEFCFG_USE_SRGB_CONVERSION != 0 );
			if ( IS_FLAG_SET( MATERIAL_VAR_NOCULL ) )
				pShaderShadow->EnableCulling( false );
			if ( !depth )
			{
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				EnableMeridianSurfaceAir( pShaderShadow );
				EnableMeridianFrontShaft( pShaderShadow );
				EnableAlphaBlending( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			}
			int dims[] = { 2 };
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_NORMAL, 1, dims, 0 );
			DECLARE_STATIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( BRUSH_PANE, 0 );
			SET_STATIC_VERTEX_SHADER( deferred_decal_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_window_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( DEPTHPASS, depth );
			SET_STATIC_PIXEL_SHADER( meridian_window_ps30 );
		}
		else
		{
			pShaderAPI->SetDefaultState();
			DECLARE_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
			SET_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_window_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_window_ps30 );
			float eye[4] = {};
			pShaderAPI->GetWorldSpaceCameraPosition( eye );
			const float scale[4] = { GetDeferredExt()->GetZScale(), 0, 0, 0 };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, eye );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, GetDeferredExt()->GetForwardBase() );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, scale );
			if ( !depth )
			{
				BindTexture( SHADER_SAMPLER0, ENVMAP );
				SetModulationPixelShaderDynamicState_LinearColorSpace( 0 );
				const weatherData_t &w = GetDeferredExt()->GetWeatherData();
				float fog[4] = {};
				if ( w.bEnabled )
				{
					eye[3] = Max( w.vecFogParams.x, 0.0f ) * 0.001442695f;
					for ( int i = 0; i < 4; ++i )
						fog[i] = w.vecFogColor[i];
				}
				pShaderAPI->SetPixelShaderConstant( 1, eye, 1, true );
				pShaderAPI->SetPixelShaderConstant( 2, fog, 1, true );
				BindMeridianFrontShaft( this, pShaderAPI );
				BindMeridianSurfaceAir( this, pShaderAPI, true, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
					params[SKYVIEWLUT]->IsTexture() ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
					params[ROOFMAP]->IsTexture() ? params[ROOFMAP]->GetTextureValue() : NULL, SHADER_SAMPLER12 );

				static ConVarRef pcc( "r_deferred_pcc", true );
				float box[3][4] = {};
				for ( int i = 0; i < 3; ++i )
				{
					box[0][i] = params[FACADE_CENTER]->GetVecValue()[i];
					box[1][i] = params[FACADE_MIN]->GetVecValue()[i];
					box[2][i] = params[FACADE_MAX]->GetVecValue()[i];
				}
				box[0][3] = pcc.IsValid() && pcc.GetInt() && box[2][0] > box[1][0];
				ITexture *tex = params[ENVMAP]->GetTextureValue();
				box[1][3] = tex && tex->GetImageFormat() != IMAGE_FORMAT_RGBA16161616F &&
					tex->GetImageFormat() != IMAGE_FORMAT_RGBA16161616 && tex->GetImageFormat() != IMAGE_FORMAT_RGBA32323232F;
				box[2][3] = w.bEnabled ? clamp( w.vecSunColor.w, 0.0f, 1.0f ) : 0.0f;
				pShaderAPI->SetPixelShaderConstant( 3, box[0], 3, true );
			}
		}
		Draw();
	}

	HL2RPM_EXTENDED_DRAW
	{
		const int stage = pShaderAPI ? pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE )
			: DEFERRED_RENDER_STAGE_INVALID;
		if ( pShaderShadow || stage == DEFERRED_RENDER_STAGE_GBUFFER )
			DrawWindow( params, pShaderShadow, pShaderAPI, true );
		else
			Draw( false );
		if ( pShaderShadow || stage == DEFERRED_RENDER_STAGE_FORWARD_ONLY ||
			stage == DEFERRED_RENDER_STAGE_COMPOSITION || stage == DEFERRED_RENDER_STAGE_INVALID )
			DrawWindow( params, pShaderShadow, pShaderAPI, false );
		else
			Draw( false );
	}
END_SHADER

// Stationary model shields keep their scrolling normal and filter. Do
// not request a stock full-frame LDR copy for these mixed opaque props.
#include "materialsystem/deferred_field.h"
#include "meridian_field_ps30.inc"

BEGIN_VS_SHADER( DEFERRED_FIELD, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( NORMALMAP, SHADER_PARAM_TYPE_TEXTURE, "", "Field normal" )
		SHADER_PARAM( DUDVMAP, SHADER_PARAM_TYPE_TEXTURE, "", "Animation frames" )
		SHADER_PARAM( BUMPFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "Normal frame" )
		SHADER_PARAM( BUMPTRANSFORM, SHADER_PARAM_TYPE_MATRIX, "center .5 .5 scale 1 1 rotate 0 translate 0 0", "Field scroll" )
		SHADER_PARAM( REFRACTTINTTEXTURE, SHADER_PARAM_TYPE_TEXTURE, "", "Transmission filter" )
		SHADER_PARAM( REFRACTTINT, SHADER_PARAM_TYPE_COLOR, "[1 1 1]", "Filter gain" )
		SHADER_PARAM( REFRACTAMOUNT, SHADER_PARAM_TYPE_FLOAT, "0.05", "Refraction strength" )
		SHADER_PARAM( ENVMAPTINT, SHADER_PARAM_TYPE_COLOR, "[.3 .3 .3]", "Reflection gain" )
		SHADER_PARAM( FIELDSCENE, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_scene_half", "Fogged HDR" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky-view LUT" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Filtered outdoor column heights" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS( MATERIAL_VAR_MODEL );
		SET_FLAGS( MATERIAL_VAR_TRANSLUCENT );
		SET_FLAGS( MATERIAL_VAR_NOCULL );
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		if ( !params[FIELDSCENE]->IsDefined() )
			params[FIELDSCENE]->SetStringValue( "_rt_hl2rpm_scene_half" );
		if ( !params[REFRACTTINT]->IsDefined() )
			params[REFRACTTINT]->SetVecValue( 1, 1, 1 );
	}

	SHADER_FALLBACK
	{
		if ( !GetDeferredExt()->IsDeferredLightingEnabled() )
			return "Refract";
		return 0;
	}

	SHADER_INIT
	{
		LoadBumpMap( NORMALMAP );
		if ( params[DUDVMAP]->IsDefined() )
			LoadTexture( DUDVMAP );
		LoadTexture( REFRACTTINTTEXTURE, TEXTUREFLAGS_SRGB );
		LoadTexture( FIELDSCENE );
		params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		LoadTexture( SKYVIEWLUT );
		LoadTexture( ROOFMAP );
	}

	HL2RPM_EXTENDED_DRAW
	{
		// only where the scene gets its colors: no field in the G-buffer or the shadow maps
		const int iStage = pShaderAPI ? pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE )
			: DEFERRED_RENDER_STAGE_INVALID;
		if ( pShaderShadow == NULL &&
			iStage != DEFERRED_RENDER_STAGE_COMPOSITION &&
			iStage != DEFERRED_RENDER_STAGE_FORWARD_ONLY &&
			iStage != DEFERRED_RENDER_STAGE_INVALID )
		{
			Draw( false );
			return;
		}
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableCulling( false );
			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_ONE, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
			pShaderShadow->EnableSRGBWrite( DEFCFG_USE_SRGB_CONVERSION != 0 );
			EnableMeridianSurfaceAir( pShaderShadow );
			for ( int i = 0; i <= 10; ++i )
			{
				if ( i == 5 || i == 6 )
					continue;
				pShaderShadow->EnableTexture( (Sampler_t)i, true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)i, i == 1 );
			}
			int dim[] = { 2 };
			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED, 1, dim, 0 );
			DECLARE_STATIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( BRUSH_PANE, 0 );
			SET_STATIC_VERTEX_SHADER( deferred_decal_vs30 );
			DECLARE_STATIC_PIXEL_SHADER( meridian_field_ps30 );
			SET_STATIC_PIXEL_SHADER( meridian_field_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, pShaderAPI->GetCurrentNumBones() > 0 ? 1 : 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
			SET_DYNAMIC_VERTEX_SHADER( deferred_decal_vs30 );

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const bool bSkybox = GetDeferredExt()->GetZScale() > 1.5f;
			static ConVarRef localCubemap( "r_deferred_ibl_local_cubemap" );
			const deferredLocalProbe_t &probe = GetDeferredExt()->GetLocalProbe();
			const bool bLocal = !bSkybox && !GetDeferredExt()->IsReflectionView() && localCubemap.GetBool()
				&& probe.pA && !probe.pA->IsError();
			DECLARE_DYNAMIC_PIXEL_SHADER( meridian_field_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_LOCAL_CUBEMAP, bLocal ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( meridian_field_ps30 );

			BindTexture( SHADER_SAMPLER0, NORMALMAP, BUMPFRAME );
			BindTexture( SHADER_SAMPLER1, REFRACTTINTTEXTURE );
			const float range = pShaderAPI->GetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_FIELD_RANGE );
			ITexture *depth = GetDeferredExt()->GetTexture_Depth();
			const bool refract = range > 0 && iStage == DEFERRED_RENDER_STAGE_FORWARD_ONLY && !bSkybox &&
				!GetDeferredExt()->IsReflectionView() && depth && !depth->IsError() &&
				params[FIELDSCENE]->IsTexture() && !params[FIELDSCENE]->GetTextureValue()->IsError();
			if ( refract )
			{
				BindTexture( SHADER_SAMPLER2, FIELDSCENE );
				BindTexture( SHADER_SAMPLER3, depth );
			}
			else
			{
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_BLACK );
			}
			ITexture *pSkyIBL = GetDeferredExt()->GetTexture_SkyIBL();
			const bool bSkyIBL = ( pSkyIBL != NULL && !pSkyIBL->IsError() );
			if ( bSkyIBL )
				BindTexture( SHADER_SAMPLER4, pSkyIBL );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_BLACK );
			if ( bLocal )
			{
				const deferredProbeSample_t &from = probe.previous;
				BindTexture( SHADER_SAMPLER7, probe.pA );
				BindTexture( SHADER_SAMPLER8, probe.pB ? probe.pB : probe.pA );
				BindTexture( SHADER_SAMPLER9, from.pA ? from.pA : probe.pA );
				BindTexture( SHADER_SAMPLER10, from.pB ? from.pB : probe.pA );
				CommitDeferredProbe( pShaderAPI, 48, probe, 0 );
				CommitDeferredProbe( pShaderAPI, 52, from, 0 );
			}
			const float exposure = w.bEnabled ? clamp( w.vecSkyZenith.w, 0.05f, 1.35f ) : 0.75f;

			float vEye[4] = { 0, 0, 0, 0 };
			pShaderAPI->GetWorldSpaceCameraPosition( vEye );
			const float zScale[4] = { GetDeferredExt()->GetZScale(), 0, 0, 0 };
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, vEye );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, GetDeferredExt()->GetForwardBase() );
			pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, zScale );
			vEye[3] = w.bEnabled ? Max( 0.0f, w.vecFogParams.x + w.vecSkyHorizon.w ) * 0.001442695f : 0.0f;
			const float screen[4] = { refract ? 1.0f / depth->GetActualWidth() : 0.0f,
				refract ? 1.0f / depth->GetActualHeight() : 0.0f, refract ? range : 0.0f,
				clamp( params[REFRACTAMOUNT]->GetFloatValue(), 0.0f, 0.08f ) };
			const float night = w.bEnabled ? clamp( w.vecSunColor.w, 0.0f, 1.0f ) : 0.0f;
			const float gain[4] = { bSkyIBL ? 1.0f : 0.0f, exposure * 0.65f, night, 1.0f - night };
			pShaderAPI->SetPixelShaderConstant( 0, vEye, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, screen, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, gain, 1, true );
			BindMeridianSurfaceAir( this, pShaderAPI, true, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
				params[SKYVIEWLUT]->IsTexture() ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
				params[ROOFMAP]->IsTexture() ? params[ROOFMAP]->GetTextureValue() : NULL, SHADER_SAMPLER12 );
			pShaderAPI->SetPixelShaderConstant( 3, params[BUMPTRANSFORM]->GetMatrixValue().Base(), 2, true );
			SetPixelShaderConstant( 5, ENVMAPTINT );
			SetPixelShaderConstantGammaToLinear( 6, REFRACTTINT );
			SetModulationPixelShaderDynamicState_LinearColorSpace( 7 );
		}
		Draw();
	}
END_SHADER
