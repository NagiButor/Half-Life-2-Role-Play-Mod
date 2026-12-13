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

BEGIN_VS_SHADER( HL2RPM_DEPTHALPHA, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( DEBUGVIEW, SHADER_PARAM_TYPE_INTEGER, "0", "1 = the debug variant (color writes on)" )
		SHADER_PARAM( MODE, SHADER_PARAM_TYPE_INTEGER, "0", "0 = soft particle depth alpha, 1 = restore HW Z-buffer from G-buffer depth, 2 = underwater linear fog, 3 = restore 3D skybox HW Z/stencil" )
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
				pShaderAPI->SetPixelShaderFogParams( 1 );
			else if ( iMode == 0 )
				pShaderAPI->SetPixelShaderFogParams( PSREG_FOG_PARAMS );

			const float flNear = GetDeferredExt()->GetZDistNear();
			const float flFar = Max( GetDeferredExt()->GetZDistFar(), flNear + 1.0f );
			const float flC0Z = ( iMode == 3 )
				? Max( GetDeferredExt()->GetZScale(), 1e-4f )
				: ( params[DEBUGVIEW]->GetIntValue() ? (float)r_deferred_soft_particles_debug.GetInt() : 0.0f );
			const float flClipSky = ( params[CLIPSKY]->GetIntValue() != 0 ) ? 1.0f : 0.0f;
			const float c0[4] = { flFar / ( flFar - flNear ), flNear, flC0Z, flClipSky };
			pShaderAPI->SetPixelShaderConstant( 0, c0, 1, true );
		}

		Draw();
	}
END_SHADER
