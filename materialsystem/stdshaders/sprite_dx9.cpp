//========= HL2RPM ============================================================//
//
// Purpose: Linear-HDR Sprite shader (SDK_Sprite_DX9 / SDK_Sprite / DEFERRED_SPRITE).
//
// Stock Valve Sprite_DX9 defaults to $nosrgb 1 (raw sRGB texture reads & vertex
// colors written straight into the render target). In HL2RPM's Linear FP16 HDR
// scene target (_rt_hl2rpm_scene), raw sRGB values are interpreted as linear
// radiance, blowing out low-alpha additive weapon glows (Gravity Gun prongs/core,
// Crossbow rebar glow, flares, lamp halos) into huge washed-out yellow/white
// blobs after eye adaptation and filmic tonemapping.
//
// This shader decodes sprite textures (EnableSRGBRead=true) and vertex/constant
// colors to linear space and calibrates sRGB-authored additive alpha for Linear
// FP16 HDR while preserving full compatibility with all Sprite render modes and
// 8-bit fallback/reflection targets.
//
//=============================================================================//

#include "deferred_includes.h"
#include "meridian_surface_air.h"
#include <string.h>
#include "const.h"
#include "cpp_shader_constant_register_map.h"

#include "hl2rpm_sprite_vs30.inc"
#include "hl2rpm_sprite_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// WARNING!  Change these in engine/SpriteGn.h if you change them here!
#define SPR_VP_PARALLEL_UPRIGHT		0
#define SPR_FACING_UPRIGHT			1
#define SPR_VP_PARALLEL				2
#define SPR_ORIENTED				3
#define SPR_VP_PARALLEL_ORIENTED	4

static ConVar r_deferred_sprite_hdr_gain( "r_deferred_sprite_hdr_gain", "0.58", 0,
	"HL2RPM: linear HDR intensity scale for additive Sprite glows", true, 0.05f, true, 4.0f );
static ConVar r_deferred_sprite_hdr_alpha_exp( "r_deferred_sprite_hdr_alpha_exp", "1.60", 0,
	"HL2RPM: alpha curve exponent for sRGB-authored kRenderTransAdd sprites in linear HDR", true, 1.0f, true, 3.0f );
static ConVar r_deferred_sprite_vm_bias( "r_deferred_sprite_vm_bias", "0.20", 0,
	"HL2RPM: viewmodel/hand depth-occlusion bias (units) for sprites and beams", true, -2.0f, true, 4.0f );
static ConVar r_deferred_sprite_vm_feather( "r_deferred_sprite_vm_feather", "0.45", 0,
	"HL2RPM: viewmodel/hand depth-occlusion feather width (units)", true, 0.05f, true, 4.0f );

DEFINE_FALLBACK_SHADER( SDK_Sprite, SDK_Sprite_DX9 )
DEFINE_FALLBACK_SHADER( DEFERRED_SPRITE, SDK_Sprite_DX9 )

BEGIN_VS_SHADER( SDK_Sprite_DX9, "HL2RPM Linear-HDR Sprite_DX9" )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SPRITEORIGIN, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "sprite origin" )
		SHADER_PARAM( SPRITEORIENTATION, SHADER_PARAM_TYPE_INTEGER, "0", "sprite orientation" )
		SHADER_PARAM( SPRITERENDERMODE, SHADER_PARAM_TYPE_INTEGER, "0", "sprite rendermode" )
		SHADER_PARAM( IGNOREVERTEXCOLORS, SHADER_PARAM_TYPE_BOOL, "1", "ignore vertex colors" )
		SHADER_PARAM( NOSRGB, SHADER_PARAM_TYPE_BOOL, "0", "do not operate in srgb space" )
		SHADER_PARAM( HDRCOLORSCALE, SHADER_PARAM_TYPE_FLOAT, "1.0", "hdr color scale" )
		SHADER_PARAM( SKYVIEWLUT, SHADER_PARAM_TYPE_TEXTURE, DEFRTNAME_SKY_SKYVIEW_LUT, "Sky-view LUT" )
		SHADER_PARAM( ROOFMAP, SHADER_PARAM_TYPE_TEXTURE, "_rt_hl2rpm_skyvis", "Filtered outdoor column heights" )
	END_SHADER_PARAMS

	SHADER_FALLBACK
	{
		if ( g_pHardwareConfig->GetDXSupportLevel() < 90 )
			return "Sprite_DX8";
		return 0;
	}

	SHADER_INIT_PARAMS()
	{
		if ( !params[ALPHA]->IsDefined() )
			params[ALPHA]->SetFloatValue( 1.0f );

		if ( !params[HDRCOLORSCALE]->IsDefined() )
			params[HDRCOLORSCALE]->SetFloatValue( 1.0f );

		if ( !params[NOSRGB]->IsDefined() )
			params[NOSRGB]->SetIntValue( 0 );

		SET_FLAGS( MATERIAL_VAR_NO_DEBUG_OVERRIDE );
		SET_FLAGS( MATERIAL_VAR_VERTEXCOLOR );
		SET_FLAGS( MATERIAL_VAR_VERTEXALPHA );

		if ( params[SPRITEORIENTATION]->IsDefined() )
		{
			const char *orientationString = params[SPRITEORIENTATION]->GetStringValue();
			if ( orientationString && orientationString[0] >= '0' && orientationString[0] <= '4' && orientationString[1] == '\0' )
			{
				params[SPRITEORIENTATION]->SetIntValue( atoi( orientationString ) );
			}
			else if ( stricmp( orientationString, "parallel_upright" ) == 0 )
			{
				params[SPRITEORIENTATION]->SetIntValue( SPR_VP_PARALLEL_UPRIGHT );
			}
			else if ( stricmp( orientationString, "facing_upright" ) == 0 )
			{
				params[SPRITEORIENTATION]->SetIntValue( SPR_FACING_UPRIGHT );
			}
			else if ( stricmp( orientationString, "vp_parallel" ) == 0 )
			{
				params[SPRITEORIENTATION]->SetIntValue( SPR_VP_PARALLEL );
			}
			else if ( stricmp( orientationString, "oriented" ) == 0 )
			{
				params[SPRITEORIENTATION]->SetIntValue( SPR_ORIENTED );
			}
			else if ( stricmp( orientationString, "vp_parallel_oriented" ) == 0 )
			{
				params[SPRITEORIENTATION]->SetIntValue( SPR_VP_PARALLEL_ORIENTED );
			}
			else
			{
				Warning( "error with $spriteOrientation\n" );
				params[SPRITEORIENTATION]->SetIntValue( SPR_VP_PARALLEL_UPRIGHT );
			}
		}
		else
		{
			params[SPRITEORIENTATION]->SetIntValue( SPR_VP_PARALLEL_UPRIGHT );
		}
	}

	SHADER_INIT
	{
		if ( params[BASETEXTURE]->IsDefined() )
			LoadTexture( BASETEXTURE, TEXTUREFLAGS_SRGB );
		if ( GetDeferredExt() && GetDeferredExt()->IsDeferredLightingEnabled() )
		{
			params[SKYVIEWLUT]->SetStringValue( DEFRTNAME_SKY_SKYVIEW_LUT );
			params[ROOFMAP]->SetStringValue( "_rt_hl2rpm_skyvis" );
			LoadTexture( SKYVIEWLUT );
			LoadTexture( ROOFMAP );
		}
	}

#define SHADER_USE_VERTEX_COLOR		1
#define SHADER_USE_CONSTANT_COLOR	2

	void SetSpriteCommonShadowState( unsigned int shaderFlags )
	{
		IShaderShadow *pShaderShadow = s_pShaderShadow;
		IMaterialVar **params = s_ppParams;
		pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
		pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
		EnableMeridianSurfaceAir( pShaderShadow );
		// On RGBA16F (_rt_hl2rpm_scene), D3D9 ignores SRGBWRITEENABLE so writes stay linear.
		// On 8-bit targets (reflections / LDR fallback), D3D9 encodes linear -> sRGB.
		pShaderShadow->EnableSRGBWrite( true );

		unsigned int flags = VERTEX_POSITION;
		if ( shaderFlags & SHADER_USE_VERTEX_COLOR )
			flags |= VERTEX_COLOR;

		pShaderShadow->VertexShaderVertexFormat( flags, 1, 0, 0 );

		DECLARE_STATIC_VERTEX_SHADER( hl2rpm_sprite_vs30 );
		SET_STATIC_VERTEX_SHADER_COMBO( VERTEXCOLOR, ( shaderFlags & SHADER_USE_VERTEX_COLOR ) ? 1 : 0 );
		SET_STATIC_VERTEX_SHADER( hl2rpm_sprite_vs30 );

		DECLARE_STATIC_PIXEL_SHADER( hl2rpm_sprite_ps30 );
		SET_STATIC_PIXEL_SHADER_COMBO( VERTEXCOLOR, ( shaderFlags & SHADER_USE_VERTEX_COLOR ) ? 1 : 0 );
		SET_STATIC_PIXEL_SHADER_COMBO( CONSTANTCOLOR, ( shaderFlags & SHADER_USE_CONSTANT_COLOR ) ? 1 : 0 );
		SET_STATIC_PIXEL_SHADER( hl2rpm_sprite_ps30 );
	}

	void SetSpriteViewModelDepthState( IShaderDynamicAPI *pShaderAPI, bool bAttenuateRGB = false )
	{
		ITexture *pDepth = GetDeferredExt() ? GetDeferredExt()->GetTexture_Depth() : NULL;
		if ( pDepth && !pDepth->IsError() )
			BindTexture( SHADER_SAMPLER1, pDepth );
		else
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );

		// Occlude ALL 3D sprites & beams (Gravity Gun core/prongs/RMB lightning, Crossbow reload flash,
		// Stunstick beams, world lamp halos behind hands) against opaque viewmodel/hand pixels in _rt_defProjDepth.
		// For $ignorez non-glow sprites (weapon cores, beams, flashes), also occlude against solid world /
		// third-person character bodies (sceneDepth >= 2.5) so they never shine through walls or the player's back.
		const bool bOccludeVM = GetDeferredExt() && pDepth && !pDepth->IsError() && !GetDeferredExt()->IsReflectionView();
		const int nRenderMode = s_ppParams[SPRITERENDERMODE]->GetIntValue();
		const bool bIsWorldGlowHalo = ( nRenderMode == kRenderGlow || nRenderMode == kRenderWorldGlow );
		const bool additive = bIsWorldGlowHalo || bAttenuateRGB ||
			nRenderMode == kRenderTransAdd || nRenderMode == kRenderTransAddFrameBlend;
		BindMeridianSurfaceAir( this, pShaderAPI, true, ( s_ppParams[FLAGS]->GetIntValue() & MATERIAL_VAR_NOFOG ) != 0,
			s_ppParams[SKYVIEWLUT]->IsTexture() ? s_ppParams[SKYVIEWLUT]->GetTextureValue() : NULL,
			s_ppParams[ROOFMAP]->IsTexture() ? s_ppParams[ROOFMAP]->GetTextureValue() : NULL, SHADER_SAMPLER12, additive, true );
		const bool bOccludeWorldNoZ = bOccludeVM && !bIsWorldGlowHalo && ( ( s_ppParams[FLAGS]->GetIntValue() & MATERIAL_VAR_IGNOREZ ) != 0 );
		const float flFeather = Max( r_deferred_sprite_vm_feather.GetFloat(), 0.05f );
		const float vVMDepthCtrl[4] = {
			bOccludeWorldNoZ ? 2.0f : ( bOccludeVM ? 1.0f : 0.0f ),
			r_deferred_sprite_vm_bias.GetFloat(),
			1.0f / flFeather,
			bAttenuateRGB ? 1.0f : 0.0f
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
	}

	void SetSpriteCommonDynamicState( unsigned int shaderFlags, bool bAdditiveAlphaCurve, float flHDRGain, bool bAttenuateRGB = false )
	{
		IShaderDynamicAPI *pShaderAPI = s_pShaderAPI;

		BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
		SetSpriteViewModelDepthState( pShaderAPI, bAttenuateRGB );

		const MaterialFogMode_t fogType = pShaderAPI->GetSceneFogMode();
		const int fogIndex = ( fogType == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ) ? 1 : 0;

		DECLARE_DYNAMIC_VERTEX_SHADER( hl2rpm_sprite_vs30 );
		SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, fogIndex );
		SET_DYNAMIC_VERTEX_SHADER( hl2rpm_sprite_vs30 );

		DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_sprite_ps30 );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( HDRENABLED, IsHDREnabled() ? 1 : 0 );
		SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
		SET_DYNAMIC_PIXEL_SHADER( hl2rpm_sprite_ps30 );

		pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );

		float vEyePos_SpecExponent[4];
		pShaderAPI->GetWorldSpaceCameraPosition( vEyePos_SpecExponent );
		vEyePos_SpecExponent[3] = 0.0f;
		pShaderAPI->SetPixelShaderConstant( PSREG_EYEPOS_SPEC_EXPONENT, vEyePos_SpecExponent, 1 );

		if ( shaderFlags & SHADER_USE_CONSTANT_COLOR )
		{
			SetPixelShaderConstantGammaToLinear( 0, COLOR, ALPHA );
		}

		if ( IsHDREnabled() )
		{
			const float flScale = s_ppParams[HDRCOLORSCALE]->GetFloatValue();
			const float vHDR[4] = { flScale, flScale, flScale, 1.0f };
			pShaderAPI->SetPixelShaderConstant( 1, vHDR, 1 );
		}

		const bool bHDRScene = GetDeferredExt() && GetDeferredExt()->IsHDRSceneActive() && !GetDeferredExt()->IsReflectionView();
		const float vCtrl[4] = {
			bAdditiveAlphaCurve ? 1.0f : 0.0f,
			bHDRScene ? 1.0f : 0.0f,
			r_deferred_sprite_hdr_alpha_exp.GetFloat(),
			flHDRGain
		};
		pShaderAPI->SetPixelShaderConstant( 2, vCtrl, 1 );
	}

	SHADER_DRAW
	{
		// Skip opaque G-buffer / decal / shadow passes so kRenderNormal sprites never corrupt MRTs or cast shadow quads
		if ( pShaderAPI != NULL && pShaderShadow == NULL && GetDeferredExt() && GetDeferredExt()->IsDeferredLightingEnabled() )
		{
			const int iStage = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE );
			if ( iStage == DEFERRED_RENDER_STAGE_GBUFFER || iStage == DEFERRED_RENDER_STAGE_GBUFFER_DECALS || iStage == DEFERRED_RENDER_STAGE_SHADOWPASS )
			{
				const int iMode = params[SPRITERENDERMODE]->GetIntValue();
				const int nPasses = ( iMode == kRenderTransAlphaAdd || iMode == kRenderTransAddFrameBlend ) ? 2 : 1;
				for ( int p = 0; p < nPasses; p++ )
					Draw( false );
				return;
			}
		}

		SHADOW_STATE
		{
			pShaderShadow->EnableCulling( false );
		}

		const float flGain = r_deferred_sprite_hdr_gain.GetFloat();

		switch ( params[SPRITERENDERMODE]->GetIntValue() )
		{
		case kRenderNormal:
			SHADOW_STATE
			{
				FogToFogColor();
				SetSpriteCommonShadowState( 0 );
			}
			DYNAMIC_STATE
			{
				SetSpriteCommonDynamicState( 0, false, 1.0f );
			}
			Draw();
			break;

		case kRenderTransColor:
		case kRenderTransTexture:
			SHADOW_STATE
			{
				pShaderShadow->EnableDepthWrites( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
				FogToFogColor();
				SetSpriteCommonShadowState( SHADER_USE_VERTEX_COLOR );
			}
			DYNAMIC_STATE
			{
				SetSpriteCommonDynamicState( SHADER_USE_VERTEX_COLOR, false, 1.0f );
			}
			Draw();
			break;

		case kRenderGlow:
		case kRenderWorldGlow:
			SHADOW_STATE
			{
				pShaderShadow->EnableDepthWrites( false );
				pShaderShadow->EnableDepthTest( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE );
				FogToBlack();
				SetSpriteCommonShadowState( SHADER_USE_VERTEX_COLOR );
			}
			DYNAMIC_STATE
			{
				SetSpriteCommonDynamicState( SHADER_USE_VERTEX_COLOR, false, flGain );
			}
			Draw();
			break;

		case kRenderTransAlpha:
			SHADOW_STATE
			{
				pShaderShadow->EnableDepthWrites( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
				FogToFogColor();
				SetSpriteCommonShadowState( SHADER_USE_VERTEX_COLOR );
			}
			DYNAMIC_STATE
			{
				SetSpriteCommonDynamicState( SHADER_USE_VERTEX_COLOR, false, 1.0f );
			}
			Draw();
			break;

		case kRenderTransAlphaAdd:
			SHADOW_STATE
			{
				pShaderShadow->EnableDepthWrites( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
				FogToFogColor();
				SetSpriteCommonShadowState( SHADER_USE_VERTEX_COLOR );
			}
			DYNAMIC_STATE
			{
				SetSpriteCommonDynamicState( SHADER_USE_VERTEX_COLOR, false, 1.0f );
			}
			Draw();

			SHADOW_STATE
			{
				SetInitialShadowState();
				pShaderShadow->EnableCulling( false );
				pShaderShadow->EnableDepthWrites( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_ONE_MINUS_SRC_ALPHA, SHADER_BLEND_ONE );
				FogToBlack();
				SetSpriteCommonShadowState( SHADER_USE_VERTEX_COLOR );
			}
			DYNAMIC_STATE
			{
				SetSpriteCommonDynamicState( SHADER_USE_VERTEX_COLOR, false, flGain, true );
			}
			Draw();
			break;

		case kRenderTransAdd:
			{
				unsigned int flags = SHADER_USE_CONSTANT_COLOR;
				if ( !params[IGNOREVERTEXCOLORS]->GetIntValue() )
					flags |= SHADER_USE_VERTEX_COLOR;

				SHADOW_STATE
				{
					pShaderShadow->EnableDepthWrites( false );
					pShaderShadow->EnableBlending( true );
					pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE );
					FogToBlack();
					SetSpriteCommonShadowState( flags );
				}
				DYNAMIC_STATE
				{
					SetSpriteCommonDynamicState( flags, true, flGain );
				}
			}
			Draw();
			break;

		case kRenderTransAddFrameBlend:
			{
				const float flFrame = params[FRAME]->GetFloatValue();
				const float flFade = params[ALPHA]->GetFloatValue();
				unsigned int flags = SHADER_USE_CONSTANT_COLOR;
				if ( !params[IGNOREVERTEXCOLORS]->GetIntValue() )
					flags |= SHADER_USE_VERTEX_COLOR;

				SHADOW_STATE
				{
					pShaderShadow->EnableDepthWrites( false );
					pShaderShadow->EnableBlending( true );
					pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE );
					FogToBlack();
					SetSpriteCommonShadowState( flags );
				}
				DYNAMIC_STATE
				{
					const float frameBlendAlpha = 1.0f - ( flFrame - (int)flFrame );
					ITexture *pTexture = params[BASETEXTURE]->GetTextureValue();
					BindTexture( SHADER_SAMPLER0, pTexture, (int)flFrame );
					SetSpriteViewModelDepthState( pShaderAPI );

					const MaterialFogMode_t fogType = pShaderAPI->GetSceneFogMode();
					const int fogIndex = ( fogType == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ) ? 1 : 0;
					DECLARE_DYNAMIC_VERTEX_SHADER( hl2rpm_sprite_vs30 );
					SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, fogIndex );
					SET_DYNAMIC_VERTEX_SHADER( hl2rpm_sprite_vs30 );

					DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_sprite_ps30 );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( HDRENABLED, IsHDREnabled() ? 1 : 0 );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
					SET_DYNAMIC_PIXEL_SHADER( hl2rpm_sprite_ps30 );

					pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );

					float vEyePos_SpecExponent[4];
					pShaderAPI->GetWorldSpaceCameraPosition( vEyePos_SpecExponent );
					vEyePos_SpecExponent[3] = 0.0f;
					pShaderAPI->SetPixelShaderConstant( PSREG_EYEPOS_SPEC_EXPONENT, vEyePos_SpecExponent, 1 );

					const bool bHDRScene = GetDeferredExt() && GetDeferredExt()->IsHDRSceneActive() && !GetDeferredExt()->IsReflectionView();
					const float flAlphaLin = powf( clamp( flFade, 0.0f, 1.0f ),
						bHDRScene ? r_deferred_sprite_hdr_alpha_exp.GetFloat() : 2.2f ) * clamp( frameBlendAlpha, 0.0f, 1.0f );
					float tint[3] = { 1.0f, 1.0f, 1.0f };
					if ( params[COLOR]->IsDefined() )
						params[COLOR]->GetVecValue( tint, 3 );
					const float color[4] = {
						GammaToLinear( tint[0] ) * flAlphaLin,
						GammaToLinear( tint[1] ) * flAlphaLin,
						GammaToLinear( tint[2] ) * flAlphaLin,
						1.0f
					};
					pShaderAPI->SetPixelShaderConstant( 0, color, 1 );

					if ( IsHDREnabled() )
					{
						const float flScale = params[HDRCOLORSCALE]->GetFloatValue();
						const float vHDR[4] = { flScale, flScale, flScale, 1.0f };
						pShaderAPI->SetPixelShaderConstant( 1, vHDR, 1 );
					}
					const float vCtrl[4] = { 0.0f, bHDRScene ? 1.0f : 0.0f, 1.0f, flGain };
					pShaderAPI->SetPixelShaderConstant( 2, vCtrl, 1 );
				}
				Draw();

				SHADOW_STATE
				{
					FogToBlack();
					SetSpriteCommonShadowState( flags );
				}
				DYNAMIC_STATE
				{
					const float frameBlendAlpha = flFrame - (int)flFrame;
					ITexture *pTexture = params[BASETEXTURE]->GetTextureValue();
					const int numAnimationFrames = pTexture ? Max( 1, pTexture->GetNumAnimationFrames() ) : 1;
					BindTexture( SHADER_SAMPLER0, pTexture, ( (int)flFrame + 1 ) % numAnimationFrames );
					SetSpriteViewModelDepthState( pShaderAPI );

					const MaterialFogMode_t fogType = pShaderAPI->GetSceneFogMode();
					const int fogIndex = ( fogType == MATERIAL_FOG_LINEAR_BELOW_FOG_Z ) ? 1 : 0;
					DECLARE_DYNAMIC_VERTEX_SHADER( hl2rpm_sprite_vs30 );
					SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, fogIndex );
					SET_DYNAMIC_VERTEX_SHADER( hl2rpm_sprite_vs30 );

					DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_sprite_ps30 );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( HDRENABLED, IsHDREnabled() ? 1 : 0 );
					SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
					SET_DYNAMIC_PIXEL_SHADER( hl2rpm_sprite_ps30 );

					pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );

					float vEyePos_SpecExponent[4];
					pShaderAPI->GetWorldSpaceCameraPosition( vEyePos_SpecExponent );
					vEyePos_SpecExponent[3] = 0.0f;
					pShaderAPI->SetPixelShaderConstant( PSREG_EYEPOS_SPEC_EXPONENT, vEyePos_SpecExponent, 1 );

					const bool bHDRScene = GetDeferredExt() && GetDeferredExt()->IsHDRSceneActive() && !GetDeferredExt()->IsReflectionView();
					const float flAlphaLin = powf( clamp( flFade, 0.0f, 1.0f ),
						bHDRScene ? r_deferred_sprite_hdr_alpha_exp.GetFloat() : 2.2f ) * clamp( frameBlendAlpha, 0.0f, 1.0f );
					float tint[3] = { 1.0f, 1.0f, 1.0f };
					if ( params[COLOR]->IsDefined() )
						params[COLOR]->GetVecValue( tint, 3 );
					const float color[4] = {
						GammaToLinear( tint[0] ) * flAlphaLin,
						GammaToLinear( tint[1] ) * flAlphaLin,
						GammaToLinear( tint[2] ) * flAlphaLin,
						1.0f
					};
					pShaderAPI->SetPixelShaderConstant( 0, color, 1 );

					if ( IsHDREnabled() )
					{
						const float flScale = params[HDRCOLORSCALE]->GetFloatValue();
						const float vHDR[4] = { flScale, flScale, flScale, 1.0f };
						pShaderAPI->SetPixelShaderConstant( 1, vHDR, 1 );
					}
					const float vCtrl[4] = { 0.0f, bHDRScene ? 1.0f : 0.0f, 1.0f, flGain };
					pShaderAPI->SetPixelShaderConstant( 2, vCtrl, 1 );
				}
				Draw();
			}
			break;

		default:
			ShaderWarning( "shader Sprite: Unknown sprite render mode\n" );
			break;
		}
	}
END_SHADER
