//========= HL2RPM ============================================================//
//
// Purpose: Linear-HDR 3D Unlit FX shader (DEFERRED_UNLIT_FX).
//
// Replaces stock UnlitGeneric on 3D additive / $ignorez effect & sprite materials
// (e.g. Crossbow reload FX_ElectricSpark effects/yellowflare_noz, Stunstick
// sprites/light_glow02_add_noz, player muzzleflashes effects/muzzleflash*_noz &
// effects/combinemuzzle*_noz, effects/spark*, effects/tesla_glow_noz, etc.).
//
// Provides:
//   1. Hardware sRGB -> linear texture decoding & linear vertex/constant color
//      calibration for HL2RPM's Linear FP16 HDR scene target (_rt_hl2rpm_scene).
//   2. Universal viewmodel & hand soft depth occlusion against _rt_defProjDepth
//      using projPos.w so $ignorez flashes, sparks, halos, and muzzleflashes never
//      bleed through solid first-person hands or weapon geometry.
//
//=============================================================================//

#include "deferred_includes.h"
#include "meridian_surface_air.h"
#include "meridian_particle_history.h"
#include "cpp_shader_constant_register_map.h"

#include "hl2rpm_unlitfx_vs30.inc"
#include "hl2rpm_unlitfx_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar r_deferred_panorama_mid( "r_deferred_panorama_mid", "1", 0,
	"Amount of atmospheric light on middle distance cards", true, 0.0f, true, 2.0f );
static ConVar r_deferred_unlitfx_hdr_gain( "r_deferred_unlitfx_hdr_gain", "0.70", 0,
	"HL2RPM: linear HDR intensity scale for additive 3D UnlitGeneric effects (sparks, halos, muzzleflashes)", true, 0.05f, true, 4.0f );
static ConVar r_deferred_unlitfx_hdr_alpha_exp( "r_deferred_unlitfx_hdr_alpha_exp", "1.45", 0,
	"HL2RPM: alpha curve exponent for sRGB-authored additive UnlitGeneric effects in linear HDR", true, 1.0f, true, 3.0f );
static ConVar r_deferred_unlitfx_vm_bias( "r_deferred_unlitfx_vm_bias", "0.20", 0,
	"HL2RPM: viewmodel/hand depth-occlusion bias (units) for 3D UnlitGeneric effects", true, -2.0f, true, 4.0f );
static ConVar r_deferred_unlitfx_vm_feather( "r_deferred_unlitfx_vm_feather", "0.45", 0,
	"HL2RPM: viewmodel/hand depth-occlusion feather width (units) for 3D UnlitGeneric effects", true, 0.05f, true, 4.0f );

BEGIN_VS_SHADER( DEFERRED_UNLIT_FX, "HL2RPM Linear-HDR 3D Unlit FX" )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( AEROSOL, SHADER_PARAM_TYPE_INTEGER, "0", "1 diffuse particle, 2 directional billow" )
		SHADER_PARAM( USINGPIXELSHADER, SHADER_PARAM_TYPE_BOOL, "0", "Per-pixel ParticleSphere lighting" )
		SHADER_PARAM( LIGHT_POSITION, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "ParticleSphereProxy light, eye space" )
		SHADER_PARAM( LIGHT_COLOR, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "ParticleSphereProxy colour times intensity" )
		SHADER_PARAM( DEPTHBLEND, SHADER_PARAM_TYPE_INTEGER, "0", "Fade particles intersecting world geometry" )
		SHADER_PARAM( DEPTHBLENDSCALE, SHADER_PARAM_TYPE_FLOAT, "24", "Width of the intersection fade in HU" )
		SHADER_PARAM( PANORAMAGAIN, SHADER_PARAM_TYPE_FLOAT, "0", "Mountain card HDR scale" )
		SHADER_PARAM( MIDRANGE, SHADER_PARAM_TYPE_BOOL, "0", "Foreground ridge with authored transparency" )
		SHADER_PARAM( HDRCOLORSCALE, SHADER_PARAM_TYPE_FLOAT, "1.0", "hdr color scale" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky-view LUT" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Filtered outdoor column heights" )
		SHADER_PARAM( PARTICLEGRID, SHADER_PARAM_TYPE_TEXTURE, MERIDIAN_AIR_TEXTURE, "Current-view air for dense smoke" )
	END_SHADER_PARAMS

	SHADER_FALLBACK
	{
		if ( g_pHardwareConfig->GetDXSupportLevel() < 90 )
			return "UnlitGeneric_DX8";
		return 0;
	}

	SHADER_INIT_PARAMS()
	{
		if ( !params[ALPHA]->IsDefined() )
			params[ALPHA]->SetFloatValue( 1.0f );

		if ( !params[HDRCOLORSCALE]->IsDefined() )
			params[HDRCOLORSCALE]->SetFloatValue( 1.0f );

		if ( !params[AEROSOL]->IsDefined() )
			params[AEROSOL]->SetIntValue( 0 );
		if ( !params[DEPTHBLEND]->IsDefined() )
			params[DEPTHBLEND]->SetIntValue( 0 );
		if ( !params[DEPTHBLENDSCALE]->IsDefined() )
			params[DEPTHBLENDSCALE]->SetFloatValue( 24.0f );
		if ( !params[LIGHT_POSITION]->IsDefined() )
			params[LIGHT_POSITION]->SetVecValue( 0.0f, 0.0f, 0.0f );
		if ( !params[LIGHT_COLOR]->IsDefined() )
			params[LIGHT_COLOR]->SetVecValue( 0.0f, 0.0f, 0.0f );
		SET_FLAGS( MATERIAL_VAR_NO_DEBUG_OVERRIDE );
	}

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
			LoadTexture( BASETEXTURE, params[AEROSOL]->GetIntValue() == 2 ? 0 : TEXTUREFLAGS_SRGB );
		params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
		params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
		LoadTexture( SKYVIEWLUT );
		LoadTexture( ROOFMAP );
		params[PARTICLEGRID]->SetStringValue( MERIDIAN_AIR_TEXTURE );
		LoadTexture( PARTICLEGRID );
	}

	HL2RPM_EXTENDED_DRAW
	{
		if ( pShaderAPI != NULL && pShaderShadow == NULL )
		{
			const int iStage = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE );
			if ( iStage == DEFERRED_RENDER_STAGE_GBUFFER || iStage == DEFERRED_RENDER_STAGE_SHADOWPASS )
			{
				Draw( false );
				return;
			}
		}

		const bool bAdditive = IS_FLAG_SET( MATERIAL_VAR_ADDITIVE );
		const bool bTranslucent = IS_FLAG_SET( MATERIAL_VAR_TRANSLUCENT );
		const bool bVertexColor = IS_FLAG_SET( MATERIAL_VAR_VERTEXCOLOR );
		const bool bVertexAlpha = IS_FLAG_SET( MATERIAL_VAR_VERTEXALPHA );
		const bool bUseVtxCol = bVertexColor || bVertexAlpha;
		const bool bHasAlphaBlend = bTranslucent || bVertexAlpha;
		const bool bOneOneAdditive = bAdditive && !bHasAlphaBlend;

		SHADOW_STATE
		{
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableCulling( !IS_FLAG_SET( MATERIAL_VAR_NOCULL ) );

			if ( bAdditive )
			{
				pShaderShadow->EnableBlending( true );
				if ( bHasAlphaBlend )
					pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE );
				else
					pShaderShadow->BlendFunc( SHADER_BLEND_ONE, SHADER_BLEND_ONE );
				if ( params[AEROSOL]->GetIntValue() != 0 )
					MarkParticleHistory( pShaderShadow, true );
				FogToBlack();
			}
			else if ( bTranslucent || bVertexAlpha )
			{
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
				if ( params[AEROSOL]->GetIntValue() != 0 )
					MarkParticleHistory( pShaderShadow, params[AEROSOL]->GetIntValue() == 1 );
				FogToFogColor();
			}
			else
			{
				pShaderShadow->EnableBlending( false );
				FogToFogColor();
			}

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, params[AEROSOL]->GetIntValue() != 2 );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			EnableMeridianSurfaceAir( pShaderShadow );
			pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
			pShaderShadow->EnableSRGBWrite( true );

			unsigned int flags = VERTEX_POSITION;
			if ( bUseVtxCol )
				flags |= VERTEX_COLOR;

			pShaderShadow->VertexShaderVertexFormat( flags, 1, 0, 0 );

			DECLARE_STATIC_VERTEX_SHADER( hl2rpm_unlitfx_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, bVertexColor ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( VERTEXALPHA, bVertexAlpha ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER( hl2rpm_unlitfx_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_unlitfx_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( VERTEXCOLOR, bUseVtxCol ? 1 : 0 );
			SET_STATIC_PIXEL_SHADER( hl2rpm_unlitfx_ps30 );
		}

		DYNAMIC_STATE
		{
			if ( params[BASETEXTURE]->IsTexture() )
				BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			ITexture *pDepth = GetDeferredExt() ? GetDeferredExt()->GetTexture_Depth() : NULL;
			if ( pDepth && !pDepth->IsError() )
				BindTexture( SHADER_SAMPLER1, pDepth );
			else
				pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );

			SetVertexShaderTextureTransform( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, BASETEXTURETRANSFORM );

			const MaterialFogMode_t fogType = pShaderAPI->GetSceneFogMode();
			const int fogIndex = ( fogType == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ) ? 1 : 0;

			DECLARE_DYNAMIC_VERTEX_SHADER( hl2rpm_unlitfx_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, fogIndex );
			SET_DYNAMIC_VERTEX_SHADER( hl2rpm_unlitfx_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_unlitfx_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HDRENABLED, IsHDREnabled() ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_unlitfx_ps30 );

			pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );

			float vEyePos[4];
			pShaderAPI->GetWorldSpaceCameraPosition( vEyePos );
			vEyePos[3] = 0.0f;
			pShaderAPI->SetPixelShaderConstant( PSREG_EYEPOS_SPEC_EXPONENT, vEyePos, 1 );

			// Constant modulation ($color * $color2, $alpha) in linear space
			float vCol[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			if ( params[COLOR]->IsDefined() )
			{
				const float *c = params[COLOR]->GetVecValue();
				vCol[0] *= GammaToLinear( c[0] );
				vCol[1] *= GammaToLinear( c[1] );
				vCol[2] *= GammaToLinear( c[2] );
			}
			if ( params[COLOR2]->IsDefined() )
			{
				const float *c2 = params[COLOR2]->GetVecValue();
				vCol[0] *= GammaToLinear( c2[0] );
				vCol[1] *= GammaToLinear( c2[1] );
				vCol[2] *= GammaToLinear( c2[2] );
			}
			if ( params[ALPHA]->IsDefined() )
			{
				vCol[3] = params[ALPHA]->GetFloatValue();
			}
			// ONE, ONE additive ignores output alpha, so apply $alpha directly into RGB!
			if ( bOneOneAdditive )
			{
				vCol[0] *= vCol[3];
				vCol[1] *= vCol[3];
				vCol[2] *= vCol[3];
			}
			float panorama[4] = {};
			if ( params[PANORAMAGAIN]->IsDefined() && params[PANORAMAGAIN]->GetFloatValue() > 0 && GetDeferredExt() )
			{
				const Vector4D &mist = GetDeferredExt()->GetWeatherData().vecPanorama;
				pShaderAPI->SetPixelShaderConstant( 33, GetDeferredExt()->GetWeatherData().vecCameraParams.Base(), 1, true );
				panorama[0] = mist.x;
				panorama[1] = mist.y;
				panorama[2] = mist.z;
				panorama[3] = mist.w;
				if ( mist.w > 0.0f )
				{
					// Gain converts the authored texture only. The backing
					// colour and haze are already in scene-linear radiance.
					const float scale = params[PANORAMAGAIN]->GetFloatValue();
					for ( int i = 0; i < 3; ++i )
						vCol[i] *= scale;
					if ( params[MIDRANGE]->IsDefined() && params[MIDRANGE]->GetIntValue() )
					{
						// A negative transmission distinguishes the intermediate layer.
						// It has no lower-edge gap to fill and must retain its alpha.
						panorama[3] = -mist.w;
						for ( int i = 0; i < 3; ++i )
							panorama[i] *= r_deferred_panorama_mid.GetFloat();
					}
				}
			}
			pShaderAPI->SetPixelShaderConstant( 32, panorama, 1, true );
			BindMeridianSurfaceAir( this, pShaderAPI, panorama[3] == 0.0f, IS_FLAG_SET( MATERIAL_VAR_NOFOG ),
				params[SKYVIEWLUT]->IsTexture() ? params[SKYVIEWLUT]->GetTextureValue() : NULL,
				params[ROOFMAP]->IsTexture() ? params[ROOFMAP]->GetTextureValue() : NULL, SHADER_SAMPLER12, bAdditive, true );
			BindMeridianParticleGrid( this, pShaderAPI, params[PARTICLEGRID]->IsTexture() ? params[PARTICLEGRID]->GetTextureValue() : NULL );

			pShaderAPI->SetPixelShaderConstant( 0, vCol, 1 );

			if ( IsHDREnabled() )
			{
				const float flScale = params[HDRCOLORSCALE]->GetFloatValue();
				const float vHDR[4] = { flScale, flScale, flScale, 1.0f };
				pShaderAPI->SetPixelShaderConstant( 1, vHDR, 1 );
			}

			const bool bHDRScene = GetDeferredExt() && GetDeferredExt()->IsHDRSceneActive() && !GetDeferredExt()->IsReflectionView();
			// A diffuse veil is already tinted and nearly transparent.
			// Never apply the hot spark response to its alpha or colour.
			const bool veil = bAdditive && params[AEROSOL]->GetIntValue() != 0;
			const float vFxCtrl[4] = {
				( bAdditive && bHasAlphaBlend && !veil ) ? 1.0f : 0.0f,
				bHDRScene ? 1.0f : 0.0f,
				r_deferred_unlitfx_hdr_alpha_exp.GetFloat(),
				bAdditive && !veil ? r_deferred_unlitfx_hdr_gain.GetFloat() : 1.0f
			};
			pShaderAPI->SetPixelShaderConstant( 2, vFxCtrl, 1 );

			const bool bOccludeVM = GetDeferredExt() && pDepth && !pDepth->IsError() && !GetDeferredExt()->IsReflectionView();
			const bool bOccludeWorldNoZ = bOccludeVM && IS_FLAG_SET( MATERIAL_VAR_IGNOREZ );
			const float flFeather = Max( r_deferred_unlitfx_vm_feather.GetFloat(), 0.05f );
			const float vVMDepthCtrl[4] = {
				bOccludeWorldNoZ ? 2.0f : ( bOccludeVM ? 1.0f : 0.0f ),
				r_deferred_unlitfx_vm_bias.GetFloat(),
				1.0f / flFeather,
				bOneOneAdditive ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 3, vVMDepthCtrl, 1 );

			ShaderViewport_t vp;
			int vw = 1, vh = 1;
			if ( pShaderAPI->GetViewports( &vp, 1 ) > 0 && vp.m_nWidth > 0 && vp.m_nHeight > 0 )
			{
				vw = vp.m_nWidth;
				vh = vp.m_nHeight;
			}
			else if ( pDepth && !pDepth->IsError() )
			{
				vw = Max( pDepth->GetActualWidth(), 1 );
				vh = Max( pDepth->GetActualHeight(), 1 );
			}
			const float vInvVP[4] = { 1.0f / (float)vw, 1.0f / (float)vh, 0.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 4, vInvVP, 1 );

			static ConVarRef softParticles( "r_deferred_soft_particles" );
			static ConVarRef softScale( "r_deferred_soft_particles_scale" );
			const int mode = params[AEROSOL]->GetIntValue();
			const bool soft = mode && bOccludeVM &&
				( params[DEPTHBLEND]->GetIntValue() || ( softParticles.IsValid() && softParticles.GetBool() ) );
			const float span = params[DEPTHBLEND]->GetIntValue() || !softScale.IsValid() ?
				params[DEPTHBLENDSCALE]->GetFloatValue() : softScale.GetFloat();
			const float aerosol[4] = { soft ? 1.0f / Max( span, 0.01f ) : 0.0f, mode == 2 ? 1.0f : 0.0f, 0, 0 };
			pShaderAPI->SetPixelShaderConstant( 5, aerosol, 1 );
			if ( mode == 2 )
			{
				const float *pos = params[LIGHT_POSITION]->GetVecValue();
				const float *rgb = params[LIGHT_COLOR]->GetVecValue();
				const float light[8] = { pos[0], pos[1], pos[2], 0, rgb[0], rgb[1], rgb[2], 0 };
				pShaderAPI->SetPixelShaderConstant( 6, light, 2 );
			}
		}

		Draw();
	}
END_SHADER
