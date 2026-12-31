
#include "deferred_includes.h"
#include "deferred_local_probe.h"
#include "hl2rpm_pbr.h"

#include "defconstruct_vs30.inc"
#include "lightingpass_global_ps30.inc"

static ConVar r_csm_color( "r_csm_color", "0", FCVAR_ARCHIVE );
// HL2RPM: soft sun shadows (percentage-closer soft shadows)
static ConVar r_csm_pcss( "r_csm_pcss", "1", FCVAR_ARCHIVE, "Soft sun shadows: sharp at the caster, softer the farther they fall (PCSS)" );
// (replaces r_csm_pcss_softness, which used the tangent of the sun's whole angular size as
// the penumbra *radius* and defaulted to 1.4x the sun: penumbrae 2.7x too wide - renamed so
// the old value saved in config.cfg doesn't come back)
static ConVar r_csm_pcss_sunsize( "r_csm_pcss_sunsize", "1", FCVAR_ARCHIVE,
	"Angular size of the sun for the soft sun shadows, relative to the real sun (0.53 degrees)", true, 0.0f, true, 4.0f );
// (was r_csm_pcss_max, the radius of a per-pixel rotated disk - renamed so old configs
// with its value of 10 don't widen the fixed disk beyond what its 32 taps cover)
// HL2RPM: the shadow filter is a cubic B-spline whose scale goes from 1 (contact) to 2: the
// penumbra radius adds to it as a disk would (a radius of 2 texels and more = scale 2)
static ConVar r_csm_pcss_penumbra( "r_csm_pcss_penumbra", "2.5", FCVAR_ARCHIVE,
	"Widest penumbra of the soft sun shadows, in shadow map texels on top of the base filter", true, 0.0f, true, 3.0f );

// HL2RPM: sun shadow bias on the receiver side. The casters are drawn two-sided (nodraw-backed
// walls must cast), so lit surfaces compare against themselves: the receiver is moved along
// its geometric normal (from the depth buffer - the G-buffer normal carries the bump map) and
// gets a little depth bias of its own slope. (The caster side used a 3x slope bias from the
// rasterizer: steep walls were pushed behind the floor at their foot - a lit gap.)
static ConVar r_csm_bias_normal( "r_csm_bias_normal", "0.95", 0,
	"Sun shadows: receiver offset along its normal at grazing angles, in shadow map texels", true, 0.0f, true, 4.0f );
static ConVar r_csm_bias_slope( "r_csm_bias_slope", "0.25", 0,
	"Sun shadows: receiver depth bias per unit of tan( angle to the sun ), in shadow map texels", true, 0.0f, true, 8.0f );
// HL2RPM: the first person body is drawn with its head and arms scaled away, the shadow maps
// get the whole model: the hidden head and shoulders shadowed the visible torso and legs
// HL2RPM: the normal the sun shadow lookups use (offset, slope bias, receiver plane)
static ConVar r_csm_shadow_normal( "r_csm_shadow_normal", "2", 0,
	"Sun shadows: normal of the receiver - 0 G-buffer (bump mapped), 1 2x2 pixel derivatives of the depth, 2 the pixel's own surface from the depth (stable at creases)", true, 0.0f, true, 2.0f );
// HL2RPM: the shadow filter covers the pixel's footprint on the shadow map (far, grazing): the
// shadows of thin things smaller than a pixel don't flicker from texel to texel while walking
static ConVar r_csm_footprint( "r_csm_footprint", "0.5", 0,
	"Sun shadows: filter scale per shadow map texel a pixel covers (0 = off; the B-spline of scale s averages ~2s texels)", true, 0.0f, true, 2.0f );
// HL2RPM: contact shadows (see lightingpass_global_ps30)
// HL2RPM (PBR): what the surfaces mirror (lightingpass_global_ps30, composite_ps30)
static ConVar r_deferred_baked_gain( "r_deferred_baked_gain", "1.78", FCVAR_ARCHIVE,
	"Intensity of the map's baked lighting in hybrid deferred shading", true, 0.0f, true, 3.0f );
static ConVar r_deferred_baked_emitters( "r_deferred_baked_emitters", "0.32", 0,
	"Daytime contribution of lamps above the native sky level on low-light BSPs", true, 0.0f, true, 1.0f );
static ConVar r_deferred_baked_lamp_limit( "r_deferred_baked_lamp_limit", "1", 0,
	"Limit outdoor VRAD contribution by the local lamp attenuation and cone", true, 0.0f, true, 1.0f );
static ConVar r_deferred_model_sky( "r_deferred_model_sky", "0.78", 0,
	"Indirect sky strength on ambient cube receivers", true, 0, true, 2 );
static ConVar r_deferred_model_wrap( "r_deferred_model_wrap", "0.84", 0,
	"Match the diffuse Half-Lambert response on moving models", true, 0, true, 1 );
static ConVar r_deferred_skin_tint( "r_deferred_skin_tint", "0.24", 0,
	"Reduce excess colour cast at grazing angles on skin", true, 0, true, 1 );
static ConVar r_deferred_model_bounce( "r_deferred_model_bounce", "1.25", 0,
	"Indirect lamp lighting from valid local probes on vertex-lit models", true, 0.0f, true, 2.0f );
static ConVar r_deferred_baked_dynamic( "r_deferred_baked_dynamic", "0.80", 0,
	"Remove an occluded share of direct light from the authored daytime bake. Preserve lamp and sky bounce.", true, 0.0f, true, 1.0f );
static ConVar r_deferred_baked_probe_fill( "r_deferred_baked_probe_fill", "0.22", 0,
	"Sky probe fill on lightmapped surfaces already carrying indirect light. Does not scale dynamic props.", true, 0.0f, true, 1.0f );
static ConVar r_deferred_leaf_diffuse( "r_deferred_leaf_diffuse", "0.78", 0,
	"Diffuse fraction of the map bake retained on vegetation as the sky changes", true, 0, true, 1.5f );
static ConVar r_deferred_baked_diffuse_sky( "r_deferred_baked_diffuse_sky", "1", 0,
	"Recover the diffuse skylight component of covered daylight BSP surfaces at night and under cloud cover", true, 0.0f, true, 2.0f );
static ConVar r_deferred_baked_sky( "r_deferred_baked_sky", "0.85", 0,
	"Preserve diffuse occlusion and colour from legacy VRAD when relighting outdoors", true, 0.0f, true, 1.0f );
static ConVar r_deferred_baked_sun_filter( "r_deferred_baked_sun_filter", "1", 0,
	"Separate bright direct sunlight from the fixed lamp term on legacy VRAD maps", true, 0.0f, true, 1.0f );
// Selecting map shadow casters must never change the G-buffer layer.
static ConVar r_deferred_skybox_sunshadow( "r_deferred_skybox_sunshadow", "0", 0,
	"1 = the 3D skybox looks up the sun's shadow maps like the map (they hold the map's casters, not the skybox's)" );
static ConVar r_deferred_window_bounce( "r_deferred_window_bounce", "1", 0,
	"Diffuse skylight scattered from emissive daylight panes", true, 0.0f, true, 2.0f );
static ConVar r_deferred_baked_debug( "r_deferred_baked_debug", "0", 0,
	"Inspect lightmaps: 1 = irradiance, 2 = sky visibility, 3 = baked surface mask, 4 = local lamp influence, 5 = time GI, 6 = lamp GI, 7 = estimated outdoor lamp irradiance, 8 = window irradiance, 9 = sun removed by CSM, 10 = vertex-lit receiver", true, 0, true, 10 );
static ConVar r_deferred_pbr_sun( "r_deferred_pbr_sun", "1.0", 0, "PBR: the sun's (moon's) mirror reflection", true, 0.0f, true, 4.0f );
static ConVar r_deferred_pbr_sun_roughness( "r_deferred_pbr_sun_roughness", "0.16", 0,
	"PBR: least roughness for the sun's reflection (a perfect mirror of the sun's disk is a few pixels of pure white)", true, 0.05f, true, 1.0f );
static ConVar r_deferred_pbr_env( "r_deferred_pbr_env", "1.0", 0, "PBR: what the surfaces mirror of the light around them", true, 0.0f, true, 4.0f );
static ConVar r_deferred_pbr_wet( "r_deferred_pbr_wet", "1.0", FCVAR_ARCHIVE, "PBR: rain makes what lies under the open sky smooth (0 = off)", true, 0.0f, true, 1.0f );
static ConVar r_deferred_pbr_wet_roughness( "r_deferred_pbr_wet_roughness", "0.3", 0, "PBR: the roughness of a wet surface", true, 0.05f, true, 1.0f );

static ConVar r_deferred_contact_shadows( "r_deferred_contact_shadows", "1", FCVAR_ARCHIVE,
	"Contact shadows: the small shadows right at the foot of things the sun cascades are too coarse for (screen space)" );
static ConVar r_deferred_contact_shadows_length( "r_deferred_contact_shadows_length", "24", 0, "Contact shadows: how far toward the sun at most (units)", true, 2.0f, true, 256.0f );
// HL2RPM: ...and no farther than the sun cascade at the point is coarse (see lightingpass_global_ps30)
static ConVar r_deferred_contact_shadows_texels( "r_deferred_contact_shadows_texels", "8", 0,
	"Contact shadows: length of the march in texels of the sun cascade at the point (a fine cascade needs none; 1000 = always the full length)", true, 0.0f, true, 1000.0f );
static ConVar r_deferred_contact_shadows_thickness( "r_deferred_contact_shadows_thickness", "12", 0, "Contact shadows: how thick an occluder is assumed (units)", true, 1.0f, true, 128.0f );
static ConVar r_deferred_contact_shadows_distance( "r_deferred_contact_shadows_distance", "1500", 0, "Contact shadows: up to this distance from the eye (units)", true, 0.0f, true, 20000.0f );
static ConVar r_deferred_contact_shadows_strength( "r_deferred_contact_shadows_strength", "0.85", 0, "Contact shadows: strength (0..1)", true, 0.0f, true, 1.0f );
static ConVar r_deferred_contact_shadows_debug( "r_deferred_contact_shadows_debug", "0", FCVAR_CHEAT, "Contact shadows debug: red = occlusion, green = strength, blue = lit (march skipped)" );
static ConVar r_deferred_contact_shadows_dither( "r_deferred_contact_shadows_dither", "1", 0,
	"Contact shadows: per pixel offset of the march - 0/1 none, 2 fixed per-pixel stipple (debug)" );

static ConVar r_csm_body_bias( "r_csm_body_bias", "36", 0,
	"Sun shadows on the local player's first person body ignore casters closer than this (units) - the body's own", true, 0.0f, true, 128.0f );
static ConVar r_csm_closeup_softness( "r_csm_closeup_softness", "1.75", FCVAR_ARCHIVE,
	"Sun shadows: minimum B-spline filter scale when close-up shadow texels are magnified on screen (1.0 = off, up to 2.0)", true, 1.0f, true, 2.0f );

BEGIN_VS_SHADER( LIGHTING_GLOBAL, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( PASS, SHADER_PARAM_TYPE_INTEGER, "3", "0=half-res CSM+cloud classify, 1=half-res 3x3 dilate, 2=flat lit/umbra PBR, 3=exact full-res PBR+PCSS, 4=stencil tagger" )
		SHADER_PARAM( MASKTEX, SHADER_PARAM_TYPE_TEXTURE, "", "Half-res shadow/cloud classifier RT for PASS 1, 2, 4" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[PASS]->IsDefined() )
			params[PASS]->SetIntValue( 3 );
	}

	SHADER_INIT
	{
		if ( params[MASKTEX]->IsDefined() )
			LoadTexture( MASKTEX );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	HL2RPM_EXTENDED_DRAW
	{
		const int iPass = clamp( params[PASS]->GetIntValue(), 0, 4 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );

			if ( iPass == 4 )
			{
				// Stencil tagger: writes stencil bit 0x02 ONLY (no color or alpha writes!)
				pShaderShadow->EnableColorWrites( false );
				pShaderShadow->EnableAlphaWrites( false );
				pShaderShadow->EnableSRGBWrite( false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			}
			else if ( iPass == 1 )
			{
				// Half-res 3x3 conservative mask dilation
				pShaderShadow->EnableAlphaWrites( true );
				pShaderShadow->EnableSRGBWrite( false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			}
			else if ( iPass == 0 )
			{
				// Half-res CSM + Cloud pre-classifier
				pShaderShadow->EnableAlphaWrites( true );
				pShaderShadow->EnableSRGBWrite( false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_defNormals
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defProjDepth
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // CSM shadow depth
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true ); // weather map
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER5, true ); // cloud noise
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER7, true ); // _rt_defMaterial (backlit trans check)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
			}
			else
			{
				pShaderShadow->EnableAlphaWrites( true );
				// Linear on RGBA16F HDR scene target; hardware sRGB on 8-bit LDR fallback
				pShaderShadow->EnableSRGBWrite( true );
				// Bind engine g_LinearFogColor.w = OO_DESTALPHA_DEPTH_RANGE (c29.w) for folded SoftParticleDepth!
				DefaultFog();

				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true ); // _rt_defNormals
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true ); // _rt_defProjDepth
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true ); // PASS 3: CSM shadow depth, PASS 2: DepthMip
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true ); // _rt_defAlbedo (HW sRGB->linear!)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, true );
				pShaderShadow->EnableTexture( SHADER_SAMPLER4, true ); // weather map
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER4, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER5, true ); // cloud noise
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER5, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER6, true ); // SSAO + SkyVisibility
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER6, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER7, true ); // _rt_defMaterial
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER8, true ); // CSM raw caster depth (PCSS)
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER9, true ); // _rt_hl2rpm_sky_ibl
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER9, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER10, true ); // PASS 3: DepthMip, PASS 2: $masktex
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER10, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER12, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER12, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER14, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER14, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER15, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER15, false );
				if ( iPass == 3 )
				{
					pShaderShadow->EnableTexture( SHADER_SAMPLER11, true ); // PASS 3 optional $masktex (.g cloud shadow)
					pShaderShadow->EnableSRGBRead( SHADER_SAMPLER11, false );
				}
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( lightingpass_global_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( PASS, iPass );
			SET_STATIC_PIXEL_SHADER( lightingpass_global_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			const lightData_Global_t& data = GetDeferredExt()->GetLightData_Global();
			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			extern ConVar r_deferred_pbr_debug;

			ITexture *pRaw = data.bShadow ? GetDeferredExt()->GetTexture_ShadowDepthRaw_Ortho( 0 ) : NULL;
			const bool bPCSSRaw = pRaw != NULL && r_csm_pcss.GetBool();
			const float flMaxDiff = Max( data.diff.x, Max( data.diff.y, data.diff.z ) );
			const bool bSunLit = data.bEnabled && ( flMaxDiff >= 0.002f ) && ( data.vecLight.z > -0.025f );
			// Dim moonlight (<0.06 linear) and opaque storm overcast (rain/thunderstorm/overcast_heavy, diff ~0.06-0.08 -> ~2.5% of ambient)
			// use crisp C2 cubic B-spline PCF without 16-tap PCSS blocker search or hard-sun contact march (lightning flashes stay PCSS+contact!).
			const float flMaxAmb = Max( data.ambh.x, Max( data.ambh.y, data.ambh.z ) );
			const bool bDimMoon = ( flMaxDiff < 0.06f );
			const bool bStormOvercast = w.bEnabled
				&& ( w.vecCloudParams0.x >= 0.90f )
				&& ( w.vecCloudParams0.w >= 0.42f )
				&& ( flMaxDiff < Max( 0.28f, flMaxAmb * 0.55f ) );
			const bool bSoftDiffuseSun = bDimMoon || bStormOvercast;
			static ConVarRef r_csm_coarse_classify( "r_csm_coarse_classify" );
			const bool bCoarseDebug = r_csm_coarse_classify.IsValid() && ( r_csm_coarse_classify.GetInt() == 2 );
			const bool bAnyDebug = r_csm_color.GetBool()
				|| ( r_csm_pcss.GetInt() >= 2 )
				|| r_deferred_contact_shadows_debug.GetBool()
				|| ( r_deferred_pbr_debug.GetInt() > 0 )
				|| ( fabsf( r_deferred_pbr_sun.GetFloat() - 1.0f ) >= 0.001f )
				|| bCoarseDebug;

			const int iShadowMode = ( data.bEnabled && data.bShadow && ( bSunLit || bAnyDebug ) )
				? ( ( bPCSSRaw && ( !bSoftDiffuseSun || bAnyDebug ) ) ? 2 : 1 )
				: 0;

			ITexture *pWeatherMap = GetDeferredExt()->GetTexture_WeatherMap();
			ITexture *pCloudNoise = GetDeferredExt()->GetTexture_CloudNoise();
			// Cached transmittance can be sampled directly along the sun ray.
			// Reuse the two legacy shadow noise samplers in this mode.
			const bool bCloudDome = w.vecCloudCacheB.z > 0.0f && w.vecCloudCacheA.z > 0.0f;
			if ( bCloudDome )
			{
				pWeatherMap = GetDeferredExt()->GetTexture_CloudRaw();
				pCloudNoise = GetDeferredExt()->GetTexture_CloudHistory();
			}
			// VRAD already captures the map's reference weather. Fade the
			// additional cloud extinction with the live share of direct light,
			// while keeping the full geometric sun shadow on both components.
			const float cloudShadow = w.vecCloudParams2.y * ( 1.0f - clamp( GetDeferredExt()->GetBakeField().authored, 0.0f, 1.0f ) );
			const bool bCloudShadows = w.bEnabled && pWeatherMap && pCloudNoise
				&& ( cloudShadow > 0.001f ) && ( w.vecCloudParams0.x > 0.01f ) && ( bSunLit || bAnyDebug );

			const bool bContact = ( iShadowMode > 0 )
				&& r_deferred_contact_shadows.GetBool()
				&& !GetDeferredExt()->IsReflectionView()
				&& ( r_deferred_contact_shadows_strength.GetFloat() > 0.01f )
				&& ( !bSoftDiffuseSun || bAnyDebug );

			// Under DEFCFG_DEFERRED_SHADING == 1, LIGHTING_GLOBAL also outputs $selfillum emissives
			// when sun/ambient are disabled (data.bEnabled == false -> zeroed diff/amb, SHADOW_MODE = 0).

			const Vector4D &atlasInfo = GetDeferredExt()->GetDepthMipAtlasInfo();
			ITexture *pDepthTex = GetDeferredExt()->GetTexture_Depth();
			const float flFullW = ( pDepthTex && pDepthTex->GetActualWidth() > 0 ) ? (float)pDepthTex->GetActualWidth() : 1920.0f;
			const float flFullH = ( pDepthTex && pDepthTex->GetActualHeight() > 0 ) ? (float)pDepthTex->GetActualHeight() : 1080.0f;
			const float flHalfW = ( atlasInfo.x > 1.0f ) ? atlasInfo.x : Max( floorf( flFullW * 0.5f ), 1.0f );
			const float flHalfH = ( atlasInfo.y > 1.0f ) ? atlasInfo.y : Max( floorf( flFullH * 0.5f ), 1.0f );
			ITexture *pMaskTex = params[MASKTEX]->IsTexture() ? params[MASKTEX]->GetTextureValue() : NULL;
			const float flMaskW = ( pMaskTex && pMaskTex->GetActualWidth() > 0 ) ? (float)pMaskTex->GetActualWidth() : flHalfW;
			const float flMaskH = ( pMaskTex && pMaskTex->GetActualHeight() > 0 ) ? (float)pMaskTex->GetActualHeight() : flHalfH;

			const float flNear = GetDeferredExt()->GetZDistNear();
			const float flFar = Max( GetDeferredExt()->GetZDistFar(), flNear + 1.0f );
			const float flProjAlpha[4] = { flFar / ( flFar - flNear ), flNear, 1.0f / flMaskW, 1.0f / flMaskH };
			const float flHalfDims[4] = { flHalfW, flHalfH, 0.5f / flFullW, 0.5f / flFullH };

			// Fast path for tiny utility passes (PASS 1 = 3x3 dilate, PASS 4 = stencil tagger)
			if ( iPass == 1 || iPass == 4 )
			{
				DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
				SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

				DECLARE_DYNAMIC_PIXEL_SHADER( lightingpass_global_ps30 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( SHADOW_MODE, 0 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_CLOUD, 0 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_CONTACT, 0 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( DEBUG_MODE, 0 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_CLOUD_MASK, 0 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( PACKED_DEPTH, 0 );
				SET_DYNAMIC_PIXEL_SHADER_COMBO( FUSED_IBL, 0 );
				SET_DYNAMIC_PIXEL_SHADER( lightingpass_global_ps30 );

				CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
				if ( pMaskTex && !pMaskTex->IsError() )
					BindTexture( SHADER_SAMPLER0, MASKTEX );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

				pShaderAPI->SetPixelShaderConstant( 85, flProjAlpha, 1, true );
				pShaderAPI->SetPixelShaderConstant( 90, flHalfDims, 1, true );
			}
			else
			{
			const ssaoData_t &ao = GetDeferredExt()->GetSSAOData();
			const int iComboShadow = ( iPass == 0 ) ? 1 : ( ( iPass == 2 ) ? ( ( iShadowMode > 0 ) ? 1 : 0 ) : iShadowMode );
			// Cloud strength already reaches zero continuously. Do not
			// compile three new sunlight shaders on the first clear frame.
			// The dome projection returns exactly one at zero strength.
			const int iComboCloud = ( w.bEnabled && bCloudDome ) ? 2 : ( bCloudShadows ? 1 : 0 );
			const int iComboContact = ( iPass == 0 ) ? 0 : ( ( bContact && iComboShadow > 0 ) ? 1 : 0 );
			const int iComboDebug = ( iPass == 0 ) ? 0 : ( bAnyDebug || r_deferred_baked_debug.GetInt() > 0 ? 1 : 0 );
			const int iComboCloudMask = ( iPass == 3 && iComboCloud && pMaskTex && !pMaskTex->IsError() ) ? 1 : 0;

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( lightingpass_global_ps30 );
			const deferredLocalProbe_t &probe = GetDeferredExt()->GetLocalProbe();
			const bool combined = ( iPass == 2 || iPass == 3 ) && probe.combinedIBL;
			SET_DYNAMIC_PIXEL_SHADER_COMBO( FUSED_IBL, combined ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( SHADOW_MODE, iComboShadow );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_CLOUD, iComboCloud );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_CONTACT, iComboContact );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( DEBUG_MODE, iComboDebug );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_CLOUD_MASK, iComboCloudMask );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PACKED_DEPTH, ( iPass == 2 || iPass == 3 ) && ao.bEnabled && ao.vecParams1.w > 0.5f ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( lightingpass_global_ps30 );

			if ( iPass == 2 || iPass == 3 )
				pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );

			BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Normals() );
			BindTexture( SHADER_SAMPLER1, pDepthTex );
			BindTexture( SHADER_SAMPLER7, GetDeferredExt()->GetTexture_Material() );

			ITexture *pDepthMip = GetDeferredExt()->GetTexture_DepthMip();
			const bool bHaveDepthMip = ( pDepthMip != NULL && !pDepthMip->IsError() );
			if ( iPass == 2 )
			{
				BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_Albedo() );
				if ( bHaveDepthMip )
					BindTexture( SHADER_SAMPLER2, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER2, pDepthTex );
				if ( pMaskTex && !pMaskTex->IsError() )
					BindTexture( SHADER_SAMPLER10, MASKTEX );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER10, TEXTURE_WHITE );
			}
			else if ( iPass == 3 )
			{
				BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_Albedo() );
				if ( bHaveDepthMip )
					BindTexture( SHADER_SAMPLER10, pDepthMip );
				else
					BindTexture( SHADER_SAMPLER10, pDepthTex );
				if ( iComboCloudMask )
					BindTexture( SHADER_SAMPLER11, MASKTEX );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER11, TEXTURE_WHITE );
			}

			if ( iPass == 0 || ( iPass == 3 && iShadowMode > 0 ) || ( iPass == 2 && iShadowMode > 0 ) )
			{
				if ( iPass != 2 )
					BindTexture( SHADER_SAMPLER2, GetDeferredExt()->GetTexture_ShadowDepth_Ortho( 0 ) );

				COMPILE_TIME_ASSERT( CSM_USE_COMPOSITED_TARGET == 1 );

				// Upload only the 4 active cascades; g_vecUVTransform moved to c86..c89 so engine c28..c31 stay intact!
				for ( int c = 0; c < 4; c++ )
				{
					const shadowData_ortho_t &sd = GetDeferredExt()->GetShadowData_Ortho( c );
					if ( iPass != 2 )
					{
						pShaderAPI->SetPixelShaderConstant( 2 + c * 3, sd.matWorldToTexture.Base(), 3 );
						pShaderAPI->SetPixelShaderConstant( 86 + c, sd.vecUVTransform.Base() );
						float fl_0[4] = { 0, 0, 0, 0 };
						float fl_1[4] = { 0, 0, 0, 0 };
						MakeShadowProjectionConstants( fl_0, fl_1, sd.iRes_x, sd.iRes_y );
						pShaderAPI->SetPixelShaderConstant( 42 + c, fl_0 );
						pShaderAPI->SetPixelShaderConstant( 50 + c, fl_1 );
					}
					pShaderAPI->SetPixelShaderConstant( 34 + c, sd.vecSlopeSettings.Base() );
				}
			}

			// HL2RPM: soft sun shadows
			{
				const bool bPCSS = ( iShadowMode == 2 ) || ( bPCSSRaw && bAnyDebug );
				if ( iPass == 3 )
				{
					if ( pRaw != NULL && bPCSS )
						BindTexture( SHADER_SAMPLER8, pRaw );
					else
						pShaderAPI->BindStandardTexture( SHADER_SAMPLER8, TEXTURE_WHITE );
				}
				// penumbra radius per unit of caster distance: tan( half the sun's angular size )
				const float flSunRadius = tanf( DEG2RAD( 0.533f * 0.5f ) ) * Max( r_csm_pcss_sunsize.GetFloat(), 0.0f );
				const float flMax = clamp( r_csm_pcss_penumbra.GetFloat(), 0.0f, 3.0f );
				// the same widest penumbra in world units for every cascade (what the first one allows)
				const float flTexel0 = 2.0f * GetDeferredExt()->GetShadowData_Ortho( 0 ).vecSlopeSettings.z;
				const float flMaxWorld = flMax * flTexel0;
				float flPCSS[4] = { flSunRadius, flMax, flMaxWorld, bPCSS ? (float)r_csm_pcss.GetInt() : 0.0f };
				pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 13, flPCSS, 1, true );

				// (w: contact shadow march dither phase; < 0 disables per-pixel offset, 2 = fixed stipple)
				const int iDither = r_deferred_contact_shadows_dither.GetInt();
				const float flDitherPhase = ( iDither == 2 ) ? 0.0f : -1.0f;
				float flShadowExtra[4] = { r_csm_body_bias.GetFloat(), (float)r_csm_shadow_normal.GetInt(), r_csm_footprint.GetFloat(), flDitherPhase };
				pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 8, flShadowExtra, 1, true );
			}

			CommitGlobalLightForward( pShaderAPI, 1 );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );
			CommitBaseDeferredConstants_Origin( pShaderAPI, 0 );

			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA, data.diff.Base(), 1, true );
			// HL2RPM: the sky light as strong as a real sky's while the GI probes occlude it
			const Vector4D ambh = GetGISkyLight( data.ambh, GetDeferredExt()->GetGIData(), GetDeferredExt()->GetWeatherData() );
			const Vector4D ambl = GetGISkyLight( data.ambl, GetDeferredExt()->GetGIData(), GetDeferredExt()->GetWeatherData() );
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 1, ambh.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 2, MakeHalfAmbient( ambl, ambh ).Base(), 1, true );

			float flCSMColorize[4] = { r_csm_color.GetBool() ? 1.0f : 0.0f,
				r_deferred_skybox_sunshadow.GetBool() ? 1.0f : 0.0f, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 3, flCSMColorize, 1, true );

			// HL2RPM: moving cloud shadows
			if ( bCloudShadows )
			{
				BindTexture( SHADER_SAMPLER4, pWeatherMap );
				BindTexture( SHADER_SAMPLER5, pCloudNoise );
			}
			else
			{
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_GREY );
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER5, TEXTURE_GREY );
			}
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 4, w.vecCloudParams0.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 5, w.vecCloudParams1.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 6, w.vecWind.Base(), 1, true );
			// (z: the contact shadow march, in texels of the cascade at the point; w: close-up softness min scale)
			float flWeatherFlags[4] = { bCloudShadows ? cloudShadow : 0.0f, w.vecCloudParams3.z, r_deferred_contact_shadows_texels.GetFloat(), r_csm_closeup_softness.GetFloat() };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 7, flWeatherFlags, 1, true );

			// HL2RPM: ambient occlusion (SSAO) and sky visibility (top-down occlusion map)
			ITexture *pSSAO = GetDeferredExt()->GetTexture_SSAO();
			const bool bAO = ao.bEnabled && pSSAO != NULL && ao.vecApply.w > 0.0f;
			if ( iPass != 0 )
			{
				if ( bAO )
					BindTexture( SHADER_SAMPLER6, pSSAO );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER6, TEXTURE_WHITE );
			}

			// (x, z: the receiver bias of the sun shadows - see r_csm_bias_normal)
			float flAmbientCtrl[4] = { r_csm_bias_normal.GetFloat(), ao.vecApply.y, r_csm_bias_slope.GetFloat(), bAO ? ao.vecApply.w : 0.0f };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 12, flAmbientCtrl, 1, true );

			// HL2RPM: contact shadows debug flag (c72.z) + coarse classify edge viz (c72.w)
			float flGIApply[4] = { GetDeferredExt()->GetBakeField().authored,
				GetDeferredExt()->GetBakeField().texture ? r_deferred_baked_lamp_limit.GetFloat() : 0.0f,
				r_deferred_contact_shadows_debug.GetBool() ? 1.0f : 0.0f, bCoarseDebug ? 1.0f : 0.0f };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 14, flGIApply, 1, true );

			// HL2RPM: contact shadows - this view's world -> screen texture coords (c73 - c76)
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 15, GetDeferredExt()->GetMainViewToScreenTexBase(), 4, true );
			float flContact[4] = { r_deferred_contact_shadows_length.GetFloat(), r_deferred_contact_shadows_thickness.GetFloat(),
				r_deferred_contact_shadows_distance.GetFloat(), bContact ? r_deferred_contact_shadows_strength.GetFloat() : 0.0f };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 19, flContact, 1, true );

			// HL2RPM (PBR): sun specular scale, ambient env bottom/top scale, min sun roughness
			const float flEnv = r_deferred_pbr_env.GetFloat();
			float flPBR[4] = { r_deferred_pbr_sun.GetFloat(), 0.45f * flEnv, 1.15f * flEnv, r_deferred_pbr_sun_roughness.GetFloat() };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 20, flPBR, 1, true );
			const float nightKey[4] = { w.bEnabled ? clamp( w.vecMoonDir.w, 0.0f, 1.0f ) : 0.0f, 0, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 118, nightKey, 1, false );

			ITexture *pSkyIBL = GetDeferredExt()->GetTexture_SkyIBL();
			const bool bSkyIBL = ( pSkyIBL != NULL && !pSkyIBL->IsError() );
			if ( iPass != 0 )
			{
				if ( bSkyIBL )
					BindTexture( SHADER_SAMPLER9, pSkyIBL );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER9, TEXTURE_BLACK );
			}

			float flPBRDebug[4] = { (float)clamp( r_deferred_pbr_debug.GetInt(), 0, 2 ), bSkyIBL ? 1.0f : 0.0f, r_deferred_baked_gain.GetFloat(), (float)r_deferred_baked_debug.GetInt() };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 21, flPBRDebug, 1, true );

			// HL2RPM: the sun through the leaves of a crown (c80)
			float flFoliage[4];
			PBR_GetFoliageLightConstants( flFoliage );
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 22, flFoliage, 1, true );

			// c81..c82: Precomputed Depth Pyramid Mip 1 (scaleXY, minXY) and (maxXY, valid, 0) for distant contact shadows
			const float invAW = ( bHaveDepthMip && atlasInfo.z > 4.0f ) ? ( 1.0f / atlasInfo.z ) : 0.0f;
			const float invAH = ( bHaveDepthMip && atlasInfo.w > 4.0f ) ? ( 1.0f / atlasInfo.w ) : 0.0f;
			const float flMip1A[4] = { atlasInfo.x * invAW, atlasInfo.y * invAH, 0.5f * invAW, 0.5f * invAH };
			const float flMip1B[4] = { ( atlasInfo.x - 0.5f ) * invAW, ( atlasInfo.y - 0.5f ) * invAH, ( invAW > 0.0f ) ? 1.0f : 0.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 23, flMip1A, 1, true );
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 24, flMip1B, 1, true );

			// c83..c84: Hoisted CloudShadow frame constants (saves rsqrt/clamp/div across 2.07M pixels!)
			const float flCloudMidH = w.vecCloudParams1.x + w.vecCloudParams1.y * 0.35f;
			const float flInvLightZ = 1.0f / Max( data.vecLight.z, 0.1f );
			const float flZSpan = clamp( Max( w.vecCloudParams1.y, 100.0f ) * ( 1.0f / 2400.0f ), 0.45f, 0.90f );
			const float flDeck = clamp( ( w.vecCloudParams0.x - 0.88f ) * 8.3333f, 0.0f, 1.0f );
			const float flWx = w.vecWind.z + 0.0001f;
			const float flWy = w.vecWind.w;
			const float flInvW = 1.0f / sqrtf( flWx * flWx + flWy * flWy );
			const float flCloudScaleXY = ( w.vecCloudParams3.z > 0.0f ) ? w.vecCloudParams3.z : 0.0254f;
			const float flCloudPre0[4] = { flCloudMidH, flInvLightZ, flZSpan, flDeck };
			const float flCloudPre1[4] = { flWx * flInvW * 420.0f, flWy * flInvW * 420.0f, flCloudScaleXY, w.vecCloudParams1.w * 0.00022f };
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 25, flCloudPre0, 1, true );
			pShaderAPI->SetPixelShaderConstant( CSM_PSREG_LIGHTDATA + 26, flCloudPre1, 1, true );
			const float height = Max( 100.0f, w.vecCloudParams1.x + 0.20f * w.vecCloudParams1.y );
			const float cloudDome[4] = { bCloudDome ? flCloudScaleXY / height : 0.0f,
				( bCloudDome && pWeatherMap ) ? 0.5f / Max( 1, pWeatherMap->GetActualWidth() ) : 0.0f,
				0.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 91, cloudDome, 1, true );
			pShaderAPI->SetPixelShaderConstant( 92, w.vecCloudCacheA.Base(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 93, w.vecCloudCacheB.Base(), 1, true );
			if ( iPass == 2 || iPass == 3 )
			{
				if ( combined )
				{
					const bool local = probe.pA && !probe.pA->IsError();
					CommitDeferredEnvironment( pShaderAPI, true, local );
					if ( local )
					{
						CommitDeferredProbe( pShaderAPI, 102, probe, 0 );
						BindTexture( SHADER_SAMPLER14, probe.pA );
						// The second sampler is shared between animation in time
						// and transitions between adjacent single-slot probes.
						CommitDeferredProbe( pShaderAPI, 106, probe.previous, 0 );
						ITexture *pair = probe.previous.pA ? probe.previous.pA : probe.pB;
						BindTexture( SHADER_SAMPLER15, pair ? pair : probe.pA );
					}
					else
					{
						pShaderAPI->BindStandardTexture( SHADER_SAMPLER14, TEXTURE_NORMALIZATION_CUBEMAP );
						pShaderAPI->BindStandardTexture( SHADER_SAMPLER15, TEXTURE_NORMALIZATION_CUBEMAP );
					}
				}
				const deferredBakeField_t &field = GetDeferredExt()->GetBakeField();
				if ( field.texture )
					BindTexture( SHADER_SAMPLER12, field.texture );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER12, TEXTURE_BLACK );
				Vector4D origin = field.origin;
				const float sky = clamp( w.vecSkyZenith.w, 0.03f, 1.0f );
				origin.w = ( w.bEnabled && origin.w > 0.0f ) ? Lerp( field.authored, sky * sqrtf( sky ), 1.0f ) : 1.0f;
				pShaderAPI->SetPixelShaderConstant( 94, origin.Base(), 1, true );
				// Night maps contain little direct sky in their VRAD bake. The
				// bright excess is local lighting, even when the player switches
				// to noon. Do not treat it as a second sun on daylight maps.
				const float dim = clamp( ( 0.45f - field.origin.w ) * 3.3333333f, 0.0f, 1.0f );
				const float emissionWeight = field.origin.w > 0 && field.scale.w >= 0 && w.bEnabled
					? dim * dim * ( 3.0f - 2.0f * dim ) * r_deferred_baked_emitters.GetFloat() : 0.0f;
				// On old BSPs the same luxel includes the sky, direct sun and lamps.
				// Split BSPs, unlit maps, native night lighting and fixed interiors
				// already have the appropriate local component.
				const float sunFilter = w.bEnabled && field.scale.w >= 0 && field.authored < 1.0f
					? ( 1.0f - dim ) * r_deferred_baked_sun_filter.GetFloat() : 0.0f;
				const float skyFloor = clamp( field.origin.w * 0.105f, 0.067f, 0.19f );
				float emission[4] = { field.origin.w * 1.50f * r_deferred_baked_gain.GetFloat(),
					emissionWeight * origin.w, sunFilter, skyFloor };
				pShaderAPI->SetPixelShaderConstant( 111, emission, 1, true );
				// Normalize by the map's compiled sky illuminance. The lightmap
				// remains useful under a moving sun as a measure of sky access.
				const float skyLevel = field.viewLobe.w;
				const float preserve = skyLevel > 0 ? r_deferred_baked_sky.GetFloat() * sunFilter : 0.0f;
				const float daylight[4] = { preserve, 0.70f - 0.48f * preserve,
					1.0f / Max( 0.045f, 1.35f * skyLevel * r_deferred_baked_gain.GetFloat() ),
					( 1.0f - 0.40f * preserve ) * r_deferred_baked_probe_fill.GetFloat() };
				pShaderAPI->SetPixelShaderConstant( 114, daylight, 1, true );

				const float direct = data.diff.x * 0.2126f + data.diff.y * 0.7152f + data.diff.z * 0.0722f;
				float nativeSun[4] = { r_deferred_baked_dynamic.GetFloat() * sunFilter,
					Max( 0.035f, skyLevel ) * r_deferred_baked_gain.GetFloat(), Max( direct, 0.0f ), r_deferred_model_bounce.GetFloat() };
				pShaderAPI->SetPixelShaderConstant( 115, nativeSun, 1, true );
				// A crown receives light from both hemispheres. Model the sun
				// reaching the many differently oriented, partly occluded cards
				// as a diffuse component. Adapt the prop's baked irradiance to
				// the current sun, skylight and weather. Never brighten a night
				// map on account of its low reference energy.
				const float liveSky = Max( 0.0f, ambh.x * 0.2126f + ambh.y * 0.7152f + ambh.z * 0.0722f );
				const float live = liveSky * 1.35f + Max( direct, 0.0f ) * 0.50f;
				const float reference = Max( 0.12f, skyLevel * r_deferred_baked_gain.GetFloat() + field.origin.w * 0.43f );
				// At grazing sun angles only the upper canopy sees the source.
				// Reduce scattering along with the map's environment lighting.
				const float daylightShare = 0.36f + 0.64f * Min( 1.0f, 2.0f * sky );
				const float leaf = sunFilter * r_deferred_leaf_diffuse.GetFloat() *
					daylightShare * Min( 1.05f, live / reference );
				float modelLight[4] = { r_deferred_model_sky.GetFloat(), r_deferred_model_wrap.GetFloat(),
					r_deferred_skin_tint.GetFloat(), leaf };
				pShaderAPI->SetPixelShaderConstant( 116, modelLight, 1, true );
				// The exterior multiplier mixes the sun and sky. At night or
				// under heavy clouds it can suppress nearly all of a shaded
				// luxel even though there is still substantial diffuse light.
				// Estimate only the missing fraction and bound it by both
				// live skylight and the original diffuse budget. Fixed maps
				// and split lightmaps keep their existing lighting model.
				float cover[4] = { 0, 0, 0, 0 };
				if ( sunFilter > 0.0f && skyLevel > 0.001f && liveSky > 0.0f && origin.w < 1.0f )
				{
					const float moon = clamp( w.vecSunColor.w, 0.0f, 1.0f );
					const float cloud = clamp( ( w.vecCloudParams0.x - 0.64f ) * ( 1.0f / 0.27f ), 0.0f, 1.0f );
					const float indirect = Max( moon, cloud * cloud * ( 3.0f - 2.0f * cloud ) );
					const float skyRef = Max( 0.065f, skyLevel * r_deferred_baked_gain.GetFloat() );
					const float available = Min( Lerp( moon, 0.40f, 0.16f ), 0.78f * sqrtf( liveSky / skyRef ) );
					const float fill = Max( 0.0f, available - origin.w ) * indirect * sunFilter *
						( 1.0f - field.authored ) * r_deferred_baked_diffuse_sky.GetFloat();
					if ( fill > 0.0001f )
					{
						cover[3] = Min( 0.14f * skyRef, 0.65f * liveSky / fill );
						for ( int k = 0; k < 3; ++k )
							cover[k] = fill * Lerp( 0.50f, 1.0f, clamp( ambh[k] / liveSky, 0.5f, 1.65f ) );
					}
				}
				pShaderAPI->SetPixelShaderConstant( 117, cover, 1, true );
				// Attenuate a daytime BSP sample when the live sky darkens.
				// Split lightmaps already carry the correct diffuse sky.
				const float daylightWeight = field.scale.w < 0 ? 1.0f :
					Lerp( dim, 0.06f + 0.94f * origin.w, 1.0f );
				float bounce[4] = { 0, 0, 0, 0 };
				for ( int k = 0; k < 3; ++k )
				{
					const float v = field.viewBounce[k] * daylightWeight;
					// Visibility of the foreground is adapted to the surfaces in
					// view. Lift deep shade smoothly, cap the reflected key.
					bounce[k] = field.viewBounce.w * ( v / ( 0.021f + v * 3.65f ) );
				}
				pShaderAPI->SetPixelShaderConstant( 112, bounce, 1, true );
				pShaderAPI->SetPixelShaderConstant( 113, field.viewLobe.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 95, field.scale.Base(), 1, true );
				float window[4] = { 0, 0, 0, -1 };
				if ( field.daylight )
				{
					// The legacy lightmap contains hard sun streaks even on
					// cloudy days. The visible area of the windows provides
					// a softer replacement. No changes to lamp-only maps.
					const float night = clamp( w.vecSunColor.w, 0.0f, 1.0f );
					const float wet = clamp( ( w.vecCloudParams0.x - 0.74f ) * 4.76f, 0.0f, 1.0f );
					const float diffuse = Max( night, wet * wet * ( 3.0f - 2.0f * wet ) );
					const float weight = w.bEnabled ? diffuse * ( 1.0f - field.authored ) : 0.0f;
					// A pane redirects the available exterior irradiance. Using
					// constant daylight under cloud cover could make a rainy wall
					// brighter than full sun. The same error lit night interiors.
					// vecSkyZenith.w normalizes sky + direct light to map daylight.
					// The darker lunar endpoints below get a softer roll-off.
					const float flux = clamp( w.vecSkyZenith.w * Lerp( night, 1.4f, 7.5f ), 0.0f, 1.0f );
					const float gain = weight * flux * r_deferred_window_bounce.GetFloat();
					window[0] = gain * Lerp( night, 0.18f, 0.055f );
					window[1] = gain * Lerp( night, 0.20f, 0.081f );
					window[2] = gain * Lerp( night, 0.24f, 0.125f );
					window[3] = weight * origin.w;
				}
				pShaderAPI->SetPixelShaderConstant( 110, window, 1, true );
				if ( field.irradiance && field.gridMax.w > 0.0f )
					BindTexture( SHADER_SAMPLER13, field.irradiance );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER13, TEXTURE_BLACK );
				pShaderAPI->SetPixelShaderConstant( 96, field.gridOrigin.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 97, field.gridScale.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 98, field.gridMax.Base(), 1, true );
				pShaderAPI->SetPixelShaderConstant( 99, field.timeSlots.Base(), 1, true );
			}

			// c85: SoftParticleDepth projection + mask inv dims; c90: half-res dims + 0.5/fullRes
			pShaderAPI->SetPixelShaderConstant( 85, flProjAlpha, 1, true );
			pShaderAPI->SetPixelShaderConstant( 90, flHalfDims, 1, true );
			}
		}

		Draw();
	}

END_SHADER
