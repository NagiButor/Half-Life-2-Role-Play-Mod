// DEFERRED_EYES uses the same studio irradiance and solar visibility as the face.
// Shadow pass: outputs depth for shadow casting.
// Composite pass: forward Sun+Sky fallback used only in planar water/glass reflection sub-views.

#include "deferred_includes.h"

#include "shadowpass_vs30.inc"
#include "shadowpass_ps30.inc"

#include "SDK_eyes_vs30.inc"
#include "deferred_eyes_gbuffer_vs30.inc"
#include "deferred_eyes_gbuffer_ps30.inc"
#include "deferred_eyes_composite_ps30.inc"

#include "tier0/memdbgon.h"

extern ConVar mat_hl2rpm_baked_active;
extern ConVar r_deferred_baked_chroma;
extern ConVar r_deferred_model_light;
static ConVar r_deferred_eye_reflection( "r_deferred_eye_reflection", "0.005", 0,
	"Corneal F0 after eyelid and socket occlusion", true, 0.0f, true, 0.08f );

BEGIN_VS_SHADER( DEFERRED_EYES, "Deferred PBR version of SDK_Eyes" )

	BEGIN_SHADER_PARAMS
		SHADER_PARAM( IRIS, SHADER_PARAM_TYPE_TEXTURE, "shadertest/BaseTexture", "iris texture" )
		SHADER_PARAM( IRISFRAME, SHADER_PARAM_TYPE_INTEGER, "0", "frame for the iris texture" )
		SHADER_PARAM( GLINT, SHADER_PARAM_TYPE_TEXTURE, "shadertest/BaseTexture", "glint texture" )
		SHADER_PARAM( EYEORIGIN, SHADER_PARAM_TYPE_VEC3, "[0 0 0]", "origin for the eyes" )
		SHADER_PARAM( EYEUP, SHADER_PARAM_TYPE_VEC3, "[0 0 1]", "up vector for the eyes" )
		SHADER_PARAM( IRISU, SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "U projection vector for the iris" )
		SHADER_PARAM( IRISV, SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "V projection vector for the iris" )
		SHADER_PARAM( GLINTU, SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "U projection vector for the glint" )
		SHADER_PARAM( GLINTV, SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "V projection vector for the glint" )
		SHADER_PARAM( DILATION, SHADER_PARAM_TYPE_FLOAT, "0", "Pupil dilation" )
		SHADER_PARAM( INTRO, SHADER_PARAM_TYPE_BOOL, "0", "is eyes in the ep1 intro" )
		SHADER_PARAM( ENTITYORIGIN, SHADER_PARAM_TYPE_VEC3, "0.0", "center of the model in world space" )
		SHADER_PARAM( WARPPARAM, SHADER_PARAM_TYPE_FLOAT, "0.0", "animation param between 0 and 1" )

		SHADER_PARAM( ALPHATESTREFERENCE, SHADER_PARAM_TYPE_FLOAT, "0.5", "" )
		SHADER_PARAM( PHONG_EXP, SHADER_PARAM_TYPE_FLOAT, "", "" )
	END_SHADER_PARAMS

	void SetupParmsShadow( defParms_shadow &p )
	{
		p.bModel = true;
		p.bDepthBias = true;
		p.iAlbedo = BASETEXTURE;
		p.iAlphatestRef = ALPHATESTREFERENCE;
	}

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
		SET_FLAGS2( MATERIAL_VAR2_LIGHTING_VERTEX_LIT );

		if ( !params[DILATION]->IsDefined() )
			params[DILATION]->SetFloatValue( 0.0f );
		if ( !params[INTRO]->IsDefined() )
			params[INTRO]->SetIntValue( 0 );

		defParms_shadow parms_shadow;
		SetupParmsShadow( parms_shadow );
		InitParmsShadowPass( parms_shadow, this, params );
	}

	SHADER_INIT
	{
		LoadTexture( BASETEXTURE, TEXTUREFLAGS_SRGB );
		LoadTexture( IRIS, TEXTUREFLAGS_SRGB );
		LoadTexture( GLINT, TEXTUREFLAGS_SRGB );

		defParms_shadow parms_shadow;
		SetupParmsShadow( parms_shadow );
		InitPassShadowPass( parms_shadow, this, params );
	}

	SHADER_FALLBACK
	{
		if ( !GetDeferredExt()->IsDeferredLightingEnabled() )
			return "SDK_Eyes";

		return 0;
	}

	SHADER_DRAW
	{
		if ( pShaderAPI != NULL && *pContextDataPtr == NULL )
			*pContextDataPtr = new CDeferredPerMaterialContextData();

		CDeferredPerMaterialContextData *pDefContext = reinterpret_cast< CDeferredPerMaterialContextData* >( *pContextDataPtr );

		const int iDeferredRenderStage = pShaderAPI ?
			pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE )
			: DEFERRED_RENDER_STAGE_INVALID;

		Assert( pShaderAPI == NULL ||
			iDeferredRenderStage != DEFERRED_RENDER_STAGE_INVALID );

		// --- Pass 1: 4-RT PBR G-Buffer ---
		if ( pShaderShadow != NULL ||
			iDeferredRenderStage == DEFERRED_RENDER_STAGE_GBUFFER )
		{
			DrawGBufferEyes( params, pShaderAPI, pShaderShadow, vertexCompression );
		}
		else
			Draw( false );

		// --- Pass 2: Shadow ---
		if ( pShaderShadow != NULL ||
			iDeferredRenderStage == DEFERRED_RENDER_STAGE_SHADOWPASS )
		{
			defParms_shadow parms_shadow;
			SetupParmsShadow( parms_shadow );
			DrawPassShadowPass( parms_shadow, this, params, pShaderShadow, pShaderAPI,
				vertexCompression, pDefContext );
		}
		else
			Draw( false );

		// --- Pass 3: Forward fallback for planar water/glass reflection sub-views ---
		if ( pShaderShadow != NULL ||
			iDeferredRenderStage == DEFERRED_RENDER_STAGE_COMPOSITION )
		{
			DrawCompositeEyes( params, pShaderAPI, pShaderShadow, vertexCompression );
		}
		else
			Draw( false );

		if ( pShaderAPI != NULL && pDefContext->m_bMaterialVarsChanged )
			pDefContext->m_bMaterialVarsChanged = false;
	}

	void DrawGBufferEyes( IMaterialVar **params,
		IShaderDynamicAPI *pShaderAPI, IShaderShadow *pShaderShadow,
		VertexCompressionType_t vertexCompression )
	{
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableDepthWrites( true );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, true );

			int flags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED;
			pShaderShadow->VertexShaderVertexFormat( flags, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( deferred_eyes_gbuffer_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( HALFLAMBERT, IS_FLAG_SET( MATERIAL_VAR_HALFLAMBERT ) );
			SET_STATIC_VERTEX_SHADER_COMBO( INTRO, params[INTRO]->GetIntValue() ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER( deferred_eyes_gbuffer_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_eyes_gbuffer_ps30 );
			SET_STATIC_PIXEL_SHADER( deferred_eyes_gbuffer_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			BindTexture( SHADER_SAMPLER1, IRIS, IRISFRAME );
			BindTexture( SHADER_SAMPLER2, GLINT );

			SetAmbientCubeDynamicStateVertexShader();
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, EYEORIGIN );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, EYEUP );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, IRISU );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, IRISV );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_4, GLINTU );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_5, GLINTV );

			DECLARE_DYNAMIC_VERTEX_SHADER( deferred_eyes_gbuffer_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, pShaderAPI->GetCurrentNumBones() > 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( DYNAMIC_LIGHT, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( STATIC_LIGHT, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER( deferred_eyes_gbuffer_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_eyes_gbuffer_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( deferred_eyes_gbuffer_ps30 );

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &g = GetDeferredExt()->GetLightData_Global();
			float flWorldLum = 1.0f;
			if ( w.bEnabled )
				flWorldLum = clamp( w.vecSkyZenith.w, 0.04f, 1.0f );
			else if ( g.bEnabled )
				flWorldLum = clamp( ( g.diff.x + g.ambh.x ) * 0.3f + ( g.diff.y + g.ambh.y ) * 0.59f + ( g.diff.z + g.ambh.z ) * 0.11f, 0.04f, 1.0f );

			float fGlintDamping = max( 0.0f, min( pShaderAPI->GetAmbientLightCubeLuminance(), 1.0f ) );
			const float fDimGlint = 0.01f;
			if ( fGlintDamping > fDimGlint )
				fGlintDamping = 1.0f;
			else
				fGlintDamping *= SimpleSplineRemapVal( fGlintDamping, 0.0f, fDimGlint, 0.0f, 1.0f );
			fGlintDamping *= flWorldLum;

			const int iLocalBody = pShaderAPI->GetIntRenderingParameter( INT_RENDERPARM_DEFERRED_LOCAL_BODY );
			const float c0[4] = {
				params[DILATION]->GetFloatValue(),
				fGlintDamping,
				( iLocalBody == 1 ) ? 1.0f : 0.0f,
				( iLocalBody == 2 ) ? 1.0f : 0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1 );

			float vCamPos[4] = { 0, 0, 0, 0 };
			pShaderAPI->GetWorldSpaceCameraPosition( vCamPos );
			pShaderAPI->SetPixelShaderConstant( 1, vCamPos, 1 );

			const float *pFwd = GetDeferredExt()->GetForwardBase();
			const float c2[4] = { pFwd[0], pFwd[1], pFwd[2], GetDeferredExt()->GetZScale() };
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1 );

			float vEyeOrig[4] = { 0, 0, 0, 0 };
			params[EYEORIGIN]->GetVecValue( vEyeOrig, 3 );
			pShaderAPI->SetPixelShaderConstant( 3, vEyeOrig, 1 );

			LightState_t lights = {};
			if ( mat_hl2rpm_baked_active.GetBool() )
				pShaderAPI->GetDX9LightState( &lights );
			const bool bLit = lights.m_bAmbientLight || lights.m_nNumLights > 0;
			const float model[4] = {
				bLit ? 1.0f : 0.0f, r_deferred_baked_chroma.GetBool() ? 1.0f : 0.0f,
				r_deferred_model_light.GetBool() && iLocalBody == 0 ? 1.0f : 0.0f,
				r_deferred_eye_reflection.GetFloat() / 0.08f
			};
			pShaderAPI->SetPixelShaderConstant( 4, model, 1 );

			if ( params[INTRO]->GetIntValue() )
			{
				float curTime = params[WARPPARAM]->GetFloatValue();
				float timeVec[4] = { 0.0f, 0.0f, 0.0f, curTime };
				if ( params[ENTITYORIGIN]->IsDefined() )
					params[ENTITYORIGIN]->GetVecValue( timeVec, 3 );
				// CONST_6 matches SDK_eyes_vs20.fxc const4 (CONST_5 is cGlintProjectionV!)
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_6, timeVec, 1 );
			}
		}

		Draw();
	}

	void DrawCompositeEyes( IMaterialVar **params,
		IShaderDynamicAPI *pShaderAPI, IShaderShadow *pShaderShadow,
		VertexCompressionType_t vertexCompression )
	{
		const bool bUseSRGB = DEFCFG_USE_SRGB_CONVERSION != 0;

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableSRGBWrite( bUseSRGB );

			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, true );
			pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, true );

			int flags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED;
			pShaderShadow->VertexShaderVertexFormat( flags, 1, NULL, 0 );

			pShaderShadow->EnableAlphaWrites( true );
			pShaderShadow->EnableDepthWrites( true );

			DefaultFog();

			DECLARE_STATIC_VERTEX_SHADER( sdk_eyes_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( HALFLAMBERT, IS_FLAG_SET( MATERIAL_VAR_HALFLAMBERT ) );
			SET_STATIC_VERTEX_SHADER_COMBO( INTRO, params[INTRO]->GetIntValue() ? 1 : 0 );
			SET_STATIC_VERTEX_SHADER( sdk_eyes_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( deferred_eyes_composite_ps30 );
			SET_STATIC_PIXEL_SHADER( deferred_eyes_composite_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			BindTexture( SHADER_SAMPLER0, BASETEXTURE, FRAME );
			BindTexture( SHADER_SAMPLER1, IRIS, IRISFRAME );
			BindTexture( SHADER_SAMPLER2, GLINT );

			SetAmbientCubeDynamicStateVertexShader();
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_0, EYEORIGIN );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_1, EYEUP );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_2, IRISU );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_3, IRISV );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_4, GLINTU );
			SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_5, GLINTV );

			DECLARE_DYNAMIC_VERTEX_SHADER( sdk_eyes_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( DOWATERFOG, pShaderAPI->GetSceneFogMode() == MATERIAL_FOG_LINEAR_BELOW_FOG_Z );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, pShaderAPI->GetCurrentNumBones() > 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( DYNAMIC_LIGHT, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( STATIC_LIGHT, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( MORPHING, 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER( sdk_eyes_vs30 );

			const weatherData_t &w = GetDeferredExt()->GetWeatherData();
			const lightData_Global_t &g = GetDeferredExt()->GetLightData_Global();
			float flWorldLum = 1.0f;
			if ( w.bEnabled )
				flWorldLum = clamp( w.vecSkyZenith.w, 0.04f, 1.0f );
			else if ( g.bEnabled )
				flWorldLum = clamp( ( g.diff.x + g.ambh.x ) * 0.3f + ( g.diff.y + g.ambh.y ) * 0.59f + ( g.diff.z + g.ambh.z ) * 0.11f, 0.04f, 1.0f );

			float fGlintDamping = max( 0.0f, min( pShaderAPI->GetAmbientLightCubeLuminance(), 1.0f ) );
			const float fDimGlint = 0.01f;
			if ( fGlintDamping > fDimGlint )
				fGlintDamping = 1.0f;
			else
				fGlintDamping *= SimpleSplineRemapVal( fGlintDamping, 0.0f, fDimGlint, 0.0f, 1.0f );
			fGlintDamping *= flWorldLum;

			float vPSConst0[4] = { params[DILATION]->GetFloatValue(), fGlintDamping, 0.0f, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 0, vPSConst0, 1 );

			const float flSkyBoost = GetGISkyBoost( GetDeferredExt()->GetGIData(), w );
			const float flSunUp = g.bEnabled ? clamp( g.vecLight.z * 3.0f, 0.0f, 1.0f ) : 0.0f;
			float c1[4] = { g.vecLight.x, g.vecLight.y, g.vecLight.z, 0.0f };
			float c2[4] = { g.bEnabled ? ( g.diff.x * flSunUp ) : 0.0f, g.bEnabled ? ( g.diff.y * flSunUp ) : 0.0f, g.bEnabled ? ( g.diff.z * flSunUp ) : 0.0f, 0.0f };
			float c3[4] = {
				g.bEnabled ? ( ( g.ambh.x * 0.6f + g.ambl.x * 0.4f ) * flSkyBoost ) : 0.25f,
				g.bEnabled ? ( ( g.ambh.y * 0.6f + g.ambl.y * 0.4f ) * flSkyBoost ) : 0.25f,
				g.bEnabled ? ( ( g.ambh.z * 0.6f + g.ambl.z * 0.4f ) * flSkyBoost ) : 0.25f,
				0.0f
			};
			pShaderAPI->SetPixelShaderConstant( 1, c1, 1 );
			pShaderAPI->SetPixelShaderConstant( 2, c2, 1 );
			pShaderAPI->SetPixelShaderConstant( 3, c3, 1 );

			pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );

			float vEyePos_SpecExponent[4];
			pShaderAPI->GetWorldSpaceCameraPosition( vEyePos_SpecExponent );
			vEyePos_SpecExponent[3] = 0.0f;
			pShaderAPI->SetPixelShaderConstant( PSREG_EYEPOS_SPEC_EXPONENT, vEyePos_SpecExponent, 1 );

			DECLARE_DYNAMIC_PIXEL_SHADER( deferred_eyes_composite_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( PIXELFOGTYPE, pShaderAPI->GetPixelFogCombo() );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( WRITE_DEPTH_TO_DESTALPHA, pShaderAPI->ShouldWriteDepthToDestAlpha() );
			SET_DYNAMIC_PIXEL_SHADER( deferred_eyes_composite_ps30 );

			if ( params[INTRO]->GetIntValue() )
			{
				float curTime = params[WARPPARAM]->GetFloatValue();
				float timeVec[4] = { 0.0f, 0.0f, 0.0f, curTime };
				if ( params[ENTITYORIGIN]->IsDefined() )
					params[ENTITYORIGIN]->GetVecValue( timeVec, 3 );
				// CONST_6 matches SDK_eyes_vs20.fxc const4 (CONST_5 is cGlintProjectionV!)
				pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_6, timeVec, 1 );
			}
		}

		Draw();
	}

END_SHADER
