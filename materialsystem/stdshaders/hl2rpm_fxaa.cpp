//========= HL2RPM ============================================================//
//
// Purpose: HL2RPM_FXAA - Post-tonemap perceptual sRGB FXAA 3.11 + Edge-Protected
//          Ring-Free AMD CAS + Film Grain (hl2rpm_fxaa_ps30).
//          Runs on the backbuffer AFTER AgX/ACES tonemapping & sRGB encoding.
//
//=============================================================================//

#include "deferred_includes.h"

#include "defconstruct_vs30.inc"
#include "hl2rpm_fxaa_ps30.inc"

static ConVar r_deferred_fxaa_subpix( "r_deferred_fxaa_subpix", "0.60", FCVAR_ARCHIVE,
	"FXAA: how much sub-pixel aliasing (one pixel thin lines, specks) is smoothed, 0..1", true, 0.0f, true, 1.0f );
static ConVar r_deferred_fxaa_edge( "r_deferred_fxaa_edge", "0.125", FCVAR_ARCHIVE,
	"FXAA: local contrast an edge needs, relative to the brightest neighbour (0.063 = more edges .. 0.333 = fewer)", true, 0.03f, true, 0.5f );
static ConVar r_deferred_fxaa_edge_min( "r_deferred_fxaa_edge_min", "0.0312", FCVAR_ARCHIVE,
	"FXAA: contrast below which dark areas are left alone", true, 0.0f, true, 0.25f );
static ConVar r_deferred_fxaa_quality( "r_deferred_fxaa_quality", "0", FCVAR_ARCHIVE,
	"FXAA quality: 0 auto, 1 short directional filter for scaled input, 2 full search, 3 bounded edge search", true, 0, true, 3 );
static ConVar r_deferred_fxaa_debug( "r_deferred_fxaa_debug", "0", 0, "FXAA: show the edges it smooths in red" );

void HL2RPM_GetFXAAParams( float out4[4] )
{
	out4[0] = r_deferred_fxaa_subpix.GetFloat();
	out4[1] = r_deferred_fxaa_edge.GetFloat();
	out4[2] = r_deferred_fxaa_edge_min.GetFloat();
	out4[3] = r_deferred_fxaa_debug.GetBool() ? 1.0f : 0.0f;
}

BEGIN_VS_SHADER( HL2RPM_FXAA, "" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( RESOLVEMODE, SHADER_PARAM_TYPE_INTEGER, "1", "0 CAS, 1 FXAA, 2 FXAA with luma in alpha" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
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
		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );

			// Tonemapped sRGB backbuffer copy (no sRGB conversion in or out)
			pShaderShadow->EnableTexture( SHADER_SAMPLER0, true );
			pShaderShadow->EnableSRGBRead( SHADER_SAMPLER0, false );
			pShaderShadow->EnableSRGBWrite( false );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_fxaa_ps30 );
			SET_STATIC_PIXEL_SHADER( hl2rpm_fxaa_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			static ConVarRef r_hl2rpm_post( "r_hl2rpm_post" );
			static ConVarRef scale( "r_hl2rpm_renderscale" );
			const bool bPostActive = !r_hl2rpm_post.IsValid() || r_hl2rpm_post.GetBool();
			const postfxData_t &post = GetDeferredExt()->GetPostFXData();
			const bool bPostValid = bPostActive && ( post.vecHDR.w > 0.5f );
			const int mode = params[RESOLVEMODE]->IsDefined() ? params[RESOLVEMODE]->GetIntValue() : 1;
			const int quality = r_deferred_fxaa_quality.GetInt();
			const bool fast = quality == 1 || ( quality == 0 && scale.IsValid() && scale.GetFloat() < 0.72f );
			// The full walk remains available at 2. At 75% and above, the
			// bounded path keeps edge direction and subpixel coverage while
			// avoiding the serial search through six dependent tap pairs.
			const int filter = fast ? 2 : ( quality == 2 ? 1 : 3 );
			// HDR scene state has already been popped. Use the format of the
			// post-tonemap image we actually received as the source.
			const bool bHasPackedLuma = mode == 2 && bPostActive;

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_fxaa_ps30 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( FXAA, mode != 0 ? filter : 0 );
			SET_DYNAMIC_PIXEL_SHADER_COMBO( HAS_PACKED_LUMA, bHasPackedLuma ? 1 : 0 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_fxaa_ps30 );

			pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );

			int w = 1, h = 1;
			pShaderAPI->GetStandardTextureDimensions( &w, &h, TEXTURE_FRAME_BUFFER_FULL_TEXTURE_0 );
			const float flSharpen = bPostValid ? post.vecGrade.w : 0.0f;
			const float flGrain = bPostValid ? post.vecLens.y : 0.0f;

			const float flC0[4] = { 1.0f / Max( w, 1 ), 1.0f / Max( h, 1 ),
				r_deferred_fxaa_subpix.GetFloat(), r_deferred_fxaa_edge.GetFloat() };
			const float flC1[4] = { r_deferred_fxaa_edge_min.GetFloat(), r_deferred_fxaa_debug.GetBool() ? 1.0f : 0.0f,
				flSharpen, flGrain };
			const float flC2[4] = { post.vecFrameTexel.z, post.vecFrameTexel.w, post.vecLens.w, 0.0f };
			pShaderAPI->SetPixelShaderConstant( 0, flC0, 1, true );
			pShaderAPI->SetPixelShaderConstant( 1, flC1, 1, true );
			pShaderAPI->SetPixelShaderConstant( 2, flC2, 1, true );
		}

		Draw();
	}

END_SHADER
