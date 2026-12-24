//========= HL2RPM ============================================================//
//
// Purpose: soft particles for the deferred renderer (hl2rpm_depthalpha_ps30): writes
//          the G-buffer depth into the frame's alpha in the stock dest alpha format,
//          after the opaque composite of the main view (viewrender_deferred.cpp).
//
//=============================================================================//

#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "hl2rpm_depthalpha_ps30.inc"

static ConVar r_deferred_soft_particles_debug( "r_deferred_soft_particles_debug", "0", FCVAR_CHEAT,
	"Soft particles debug: 1 show the scene depth written for them, 2 the linear fog color constant (top) and its dest alpha depth scale (bottom)" );

extern ConVar r_deferred_water_types;
extern ConVar r_deferred_water_density;
extern ConVar r_deferred_water_caustics;

BEGIN_VS_SHADER( HL2RPM_DEPTHALPHA, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( DEBUGVIEW, SHADER_PARAM_TYPE_INTEGER, "0", "1 = the debug variant (color writes on)" )
		SHADER_PARAM( MODE, SHADER_PARAM_TYPE_INTEGER, "0", "0 = soft particle depth alpha, 1 = restore HW Z-buffer from G-buffer depth, 2 = underwater linear fog, 3 = restore 3D skybox HW Z/stencil" )
		SHADER_PARAM( SUBMERGED, SHADER_PARAM_TYPE_FLOAT, "0", "Distance from camera to water plane along world Z (MODE 2)" )
		SHADER_PARAM( LIQUIDEXTINCTION, SHADER_PARAM_TYPE_VEC4, "[1 1 1 1]", "Material extinction coefficients" )
		SHADER_PARAM( LIQUIDGLOW, SHADER_PARAM_TYPE_FLOAT, "0", "Liquid emission" )
		SHADER_PARAM( CLIPSKY, SHADER_PARAM_TYPE_INTEGER, "0", "1 = clip sky and 3D skybox pixels in MODE 1" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		if ( !params[MODE]->IsDefined() )
			params[MODE]->SetIntValue( 0 );
		if ( !params[CLIPSKY]->IsDefined() )
			params[CLIPSKY]->SetIntValue( 0 );
	}

	SHADER_INIT
	{
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iMode = clamp( params[MODE]->GetIntValue(), 0, 3 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();

			if ( iMode == 1 || iMode == 3 )
			{
				// Restore main HW Z-buffer from G-buffer _rt_defProjDepth (after planar water/glass views)
				pShaderShadow->EnableDepthTest( true );
				pShaderShadow->DepthFunc( SHADER_DEPTHFUNC_ALWAYS );
				pShaderShadow->EnableDepthWrites( true );
				pShaderShadow->EnableColorWrites( false );
				pShaderShadow->EnableAlphaWrites( false );
				pShaderShadow->EnableSRGBWrite( false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
			}
			else if ( iMode == 2 )
			{
				// Full-deferred linear underwater fog blend onto _rt_hl2rpm_scene
				pShaderShadow->EnableDepthTest( false );
				pShaderShadow->EnableDepthWrites( false );
				pShaderShadow->EnableColorWrites( true );
				pShaderShadow->EnableAlphaWrites( false );
				pShaderShadow->EnableBlending( true );
				pShaderShadow->BlendFunc( SHADER_BLEND_SRC_ALPHA, SHADER_BLEND_ONE_MINUS_SRC_ALPHA );
				pShaderShadow->EnableSRGBWrite( DEFCFG_USE_SRGB_CONVERSION != 0 );
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER2, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER2, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER3, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER3, DEFCFG_USE_SRGB_CONVERSION != 0 );
				DefaultFog();
			}
			else
			{
				pShaderShadow->EnableDepthTest( false );
				pShaderShadow->EnableDepthWrites( false );
				pShaderShadow->EnableColorWrites( params[DEBUGVIEW]->GetIntValue() != 0 );
				pShaderShadow->EnableAlphaWrites( true );
				pShaderShadow->EnableSRGBWrite( false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
				pShaderShadow->EnableTexture( SHADER_SAMPLER1, true );
				pShaderShadow->EnableSRGBRead( SHADER_SAMPLER1, false );
				// (the fog state brings the linear fog color constant, whose w is the dest alpha
				// depth scale SoftParticleDepth uses - the same the particles get)
				DefaultFog();
			}

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_depthalpha_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( MODE, iMode );
			SET_STATIC_PIXEL_SHADER( hl2rpm_depthalpha_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_depthalpha_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_depthalpha_ps30 );

			BindTexture( SHADER_SAMPLER0, GetDeferredExt()->GetTexture_Depth() );
			BindTexture( SHADER_SAMPLER1, GetDeferredExt()->GetTexture_Normals() );

			CommitBaseDeferredConstants_Frustum( pShaderAPI, VERTEX_SHADER_SHADER_SPECIFIC_CONST_0 );

			if ( iMode == 2 )
			{
				pShaderAPI->SetPixelShaderFogParams( 1 );
				ITexture *copy = GetDeferredExt()->GetTexture_SceneCopy();
				const bool hasScene = GetDeferredExt()->IsHDRSceneActive() && copy && !copy->IsError();
				if ( hasScene )
					BindTexture( SHADER_SAMPLER2, copy );
				else
					pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_BLACK );
				BindTexture( SHADER_SAMPLER3, GetDeferredExt()->GetTexture_Albedo() );

				const float *eye = GetDeferredExt()->GetOriginBase();
				const bool byMaterial = r_deferred_water_types.GetBool();
				const float glow = byMaterial ? Max( params[LIQUIDGLOW]->GetFloatValue(), 0.0f ) : 0.0f;
				float absorption[4] = { 1, 1, 1, 1 };
				if ( byMaterial )
					params[LIQUIDEXTINCTION]->GetVecValue( absorption, 4 );
				absorption[3] *= r_deferred_water_density.GetFloat();
				const float view[4] = { eye[0], eye[1], eye[2], glow };

				const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
				const Vector4D &dir = light.vecLight;
				const float daylight = light.bEnabled ? clamp( dir.z * 3.0f, 0.0f, 1.0f ) *
					clamp( light.diff.x * 0.3f + light.diff.y * 0.59f + light.diff.z * 0.11f, 0.0f, 1.0f ) : 0.0f;
				const float sun[4] = { dir.x, dir.y, dir.z, daylight };
				const float pattern[4] = { r_deferred_water_caustics.GetFloat() * daylight,
					pShaderAPI->CurrentTime() * 0.6f, 1.0f / 48.0f, hasScene ? 1.0f : 0.0f };
				pShaderAPI->SetPixelShaderConstant( 2, absorption, 1, true );
				pShaderAPI->SetPixelShaderConstant( 3, view, 1, true );
				pShaderAPI->SetPixelShaderConstant( 4, sun, 1, true );
				pShaderAPI->SetPixelShaderConstant( 5, pattern, 1, true );
			}
			else if ( iMode == 0 )
				pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );

			const float flNear = GetDeferredExt()->GetZDistNear();
			const float flFar = Max( GetDeferredExt()->GetZDistFar(), flNear + 1.0f );
			float flC0Z = params[DEBUGVIEW]->GetIntValue() ? (float)r_deferred_soft_particles_debug.GetInt() : 0.0f;
			if ( iMode == 3 )
				flC0Z = Max( GetDeferredExt()->GetZScale(), 1e-4f );
			else if ( iMode == 2 )
				flC0Z = Max( params[SUBMERGED]->GetFloatValue(), 0.0f );
			const float flClipSky = ( params[CLIPSKY]->GetIntValue() != 0 ) ? 1.0f : 0.0f;
			const float c0[4] = { flFar / ( flFar - flNear ), flNear, flC0Z, flClipSky };
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
		}

		Draw();
	}
END_SHADER
