//========= HL2RPM ============================================================//
//
// Purpose: Forward+ Cascaded Sun Shadows (CSM) standalone shaders:
//   - HL2RPM_CSM       : Fullscreen multiplicative dynamic sun shadow pass for
//                        static world geometry using _rt_FPlusSceneDepth (R32F)
//   - HL2RPM_CSM_MODEL : Smooth vertex-normal MSAA shadow receiver pass for
//                        dynamic studio models (props, NPCs, vehicles) & viewmodel
//
//=============================================================================//

#include "BaseVSShader.h"

#include "defconstruct_vs30.inc"
#include "hl2rpm_csm_ps30.inc"
#include "hl2rpm_csm_model_vs30.inc"
#include "hl2rpm_csm_model_ps30.inc"
#include "hl2rpm_lamp_ps30.inc"
#include "hl2rpm_lamp_model_ps30.inc"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// ============================================================================
// HL2RPM_CSM — Fullscreen multiplicative CSM pass (world + static props)
// ============================================================================
BEGIN_VS_SHADER( HL2RPM_CSM, "HL2RPM Forward+ Cascaded Sun Shadows fullscreen pass" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SCENEDEPTH,   SHADER_PARAM_TYPE_TEXTURE, "", "Linear world depth (R32F)" )
		SHADER_PARAM( WORLD0,       SHADER_PARAM_TYPE_TEXTURE, "", "Cascade 0 static world depth" )
		SHADER_PARAM( DYN0,         SHADER_PARAM_TYPE_TEXTURE, "", "Cascade 0 dynamic entity depth" )
		SHADER_PARAM( WORLD1,       SHADER_PARAM_TYPE_TEXTURE, "", "Cascade 1 static world depth" )
		SHADER_PARAM( DYN1,         SHADER_PARAM_TYPE_TEXTURE, "", "Cascade 1 dynamic entity depth" )

		SHADER_PARAM( DEBUGMODE,    SHADER_PARAM_TYPE_INTEGER, "0", "0 = normal multiply, 1 = debug cascade tint" )

		SHADER_PARAM( CAMORIGIN,    SHADER_PARAM_TYPE_VEC4, "[0 0 0 4000]",  "xyz = camOrigin, w = 4000" )
		SHADER_PARAM( CAMFORWARD,   SHADER_PARAM_TYPE_VEC4, "[1 0 0 1]",     "xyz = camForward, w = strength" )
		SHADER_PARAM( CAMRIGHT,     SHADER_PARAM_TYPE_VEC4, "[0 -1 0 0.001]", "xyz = camRight*tanX, w = invRes0" )
		SHADER_PARAM( CAMUP,        SHADER_PARAM_TYPE_VEC4, "[0 0 1 0.001]",  "xyz = camUp*tanY, w = invRes1" )
		SHADER_PARAM( SCREENTEXEL,  SHADER_PARAM_TYPE_VEC4, "[0.001 0.001 1 1]", "xy = invScreen, zw = uvScale" )
		SHADER_PARAM( TOSUN,        SHADER_PARAM_TYPE_VEC4, "[0 0 1 1600]",  "xyz = toSun, w = maxDist" )
		SHADER_PARAM( SUNCOLOR,     SHADER_PARAM_TYPE_VEC4, "[1 0.95 0.85 1]", "rgb = BSP skylight, w = gammaExp" )
		SHADER_PARAM( AMBCOLOR,     SHADER_PARAM_TYPE_VEC4, "[0.2 0.22 0.25 1.2]", "rgb = BSP ambient+bounce, w = normalBias0" )
		SHADER_PARAM( BIASPARAMS,   SHADER_PARAM_TYPE_VEC4, "[0.00025 0.0006 2.8 0]", "x=bias0 y=bias1 z=nbias1 w=staticStr" )
		SHADER_PARAM( VIEWRECT,     SHADER_PARAM_TYPE_VEC4, "[0 0 1 1]",     "xy = uvMin, zw = uvSize" )

		SHADER_PARAM( MWORLD0_0,    SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MWORLD0_1,    SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MWORLD0_2,    SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( MDYN0_0,      SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MDYN0_1,      SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MDYN0_2,      SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( MWORLD1_0,    SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MWORLD1_1,    SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MWORLD1_2,    SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( MDYN1_0,      SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MDYN1_1,      SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MDYN1_2,      SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[SCENEDEPTH]->IsDefined() ) LoadTexture( SCENEDEPTH );
		if ( params[WORLD0]->IsDefined() )     LoadTexture( WORLD0 );
		if ( params[DYN0]->IsDefined() )       LoadTexture( DYN0 );
		if ( params[WORLD1]->IsDefined() )     LoadTexture( WORLD1 );
		if ( params[DYN1]->IsDefined() )       LoadTexture( DYN1 );
	}

	SHADER_FALLBACK
	{
		return 0;
	}

	SHADER_DRAW
	{
		const int iDebug = clamp( params[DEBUGMODE]->GetIntValue(), 0, 1 );

		SHADOW_STATE
		{
			pShaderShadow->SetDefaultState();
			pShaderShadow->EnableDepthTest( false );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableCulling( false );

			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_DST_COLOR, SHADER_BLEND_ZERO );

			for ( int s = 0; s < 5; ++s )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + s ), true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + s ), false );
			}
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER1 );
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER2 );
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER3 );
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER4 );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_csm_ps30 );
			SET_STATIC_PIXEL_SHADER_COMBO( DEBUG_MODE, iDebug );
			SET_STATIC_PIXEL_SHADER( hl2rpm_csm_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_csm_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_csm_ps30 );

			if ( params[SCENEDEPTH]->IsTexture() ) BindTexture( SHADER_SAMPLER0, SCENEDEPTH );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			if ( params[WORLD0]->IsTexture() ) BindTexture( SHADER_SAMPLER1, WORLD0 );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );

			if ( params[DYN0]->IsTexture() ) BindTexture( SHADER_SAMPLER2, DYN0 );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );

			if ( params[WORLD1]->IsTexture() ) BindTexture( SHADER_SAMPLER3, WORLD1 );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );

			if ( params[DYN1]->IsTexture() ) BindTexture( SHADER_SAMPLER4, DYN1 );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER4, TEXTURE_WHITE );

			pShaderAPI->SetPixelShaderConstant( 0,  params[CAMORIGIN]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 1,  params[CAMFORWARD]->GetVecValue(),  1, true );
			pShaderAPI->SetPixelShaderConstant( 2,  params[CAMRIGHT]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 3,  params[CAMUP]->GetVecValue(),       1, true );
			pShaderAPI->SetPixelShaderConstant( 4,  params[SCREENTEXEL]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 5,  params[TOSUN]->GetVecValue(),       1, true );
			pShaderAPI->SetPixelShaderConstant( 6,  params[SUNCOLOR]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 7,  params[AMBCOLOR]->GetVecValue(),    1, true );

			pShaderAPI->SetPixelShaderConstant( 8,  params[MWORLD0_0]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 9,  params[MWORLD0_1]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 10, params[MWORLD0_2]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 11, params[MDYN0_0]->GetVecValue(),     1, true );
			pShaderAPI->SetPixelShaderConstant( 12, params[MDYN0_1]->GetVecValue(),     1, true );
			pShaderAPI->SetPixelShaderConstant( 13, params[MDYN0_2]->GetVecValue(),     1, true );
			pShaderAPI->SetPixelShaderConstant( 14, params[MWORLD1_0]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 15, params[MWORLD1_1]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 16, params[MWORLD1_2]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 17, params[MDYN1_0]->GetVecValue(),     1, true );
			pShaderAPI->SetPixelShaderConstant( 18, params[MDYN1_1]->GetVecValue(),     1, true );
			pShaderAPI->SetPixelShaderConstant( 19, params[MDYN1_2]->GetVecValue(),     1, true );
			pShaderAPI->SetPixelShaderConstant( 20, params[VIEWRECT]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 21, params[BIASPARAMS]->GetVecValue(),  1, true );
		}

		Draw();
	}
END_SHADER

// ============================================================================
// HL2RPM_CSM_MODEL — Smooth MSAA shadow receiver onto dynamic models & viewmodel
// ============================================================================
BEGIN_VS_SHADER( HL2RPM_CSM_MODEL, "HL2RPM Forward+ CSM smooth model shadow receiver pass" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( WORLD0,      SHADER_PARAM_TYPE_TEXTURE, "", "Cascade 0 static world depth" )
		SHADER_PARAM( DYN0,        SHADER_PARAM_TYPE_TEXTURE, "", "Cascade 0 dynamic entity depth" )
		SHADER_PARAM( WORLD1,      SHADER_PARAM_TYPE_TEXTURE, "", "Cascade 1 static world depth" )
		SHADER_PARAM( DYN1,        SHADER_PARAM_TYPE_TEXTURE, "", "Cascade 1 dynamic entity depth" )
		SHADER_PARAM( TOSUN,       SHADER_PARAM_TYPE_VEC4, "[0 0 1 1600]", "" )
		SHADER_PARAM( SUNCOLOR,    SHADER_PARAM_TYPE_VEC4, "[1 0.95 0.85 1]", "" )
		SHADER_PARAM( AMBCOLOR,    SHADER_PARAM_TYPE_VEC4, "[0.2 0.22 0.25 1]", "" )
		SHADER_PARAM( BIASRES,     SHADER_PARAM_TYPE_VEC4, "[0.0002 0.0005 0.001 0.001]", "" )
		SHADER_PARAM( NORMALBIAS,  SHADER_PARAM_TYPE_VEC4, "[0.9 2.2 1 0]", "" )
		SHADER_PARAM( MWORLD0_0,   SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MWORLD0_1,   SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MWORLD0_2,   SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( MDYN0_0,     SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MDYN0_1,     SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MDYN0_2,     SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( MWORLD1_0,   SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MWORLD1_1,   SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MWORLD1_2,   SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( MDYN1_0,     SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MDYN1_1,     SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MDYN1_2,     SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
	}

	SHADER_INIT
	{
		if ( params[WORLD0]->IsDefined() ) LoadTexture( WORLD0 );
		if ( params[DYN0]->IsDefined() )   LoadTexture( DYN0 );
		if ( params[WORLD1]->IsDefined() ) LoadTexture( WORLD1 );
		if ( params[DYN1]->IsDefined() )   LoadTexture( DYN1 );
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
			pShaderShadow->EnableDepthTest( true );
			pShaderShadow->DepthFunc( SHADER_DEPTHFUNC_NEAREROREQUAL );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_DECAL );

			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_DST_COLOR, SHADER_BLEND_ZERO );

			for ( int s = 0; s < 4; ++s )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + s ), true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + s ), false );
				pShaderShadow->SetShadowDepthFiltering( (Sampler_t)( SHADER_SAMPLER0 + s ) );
			}

			unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED;
			pShaderShadow->VertexShaderVertexFormat( flags, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( hl2rpm_csm_model_vs30 );
			SET_STATIC_VERTEX_SHADER( hl2rpm_csm_model_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_csm_model_ps30 );
			SET_STATIC_PIXEL_SHADER( hl2rpm_csm_model_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( hl2rpm_csm_model_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, pShaderAPI->GetCurrentNumBones() > 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER( hl2rpm_csm_model_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_csm_model_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_csm_model_ps30 );

			if ( params[WORLD0]->IsTexture() ) BindTexture( SHADER_SAMPLER0, WORLD0 );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			if ( params[DYN0]->IsTexture() ) BindTexture( SHADER_SAMPLER1, DYN0 );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );

			if ( params[WORLD1]->IsTexture() ) BindTexture( SHADER_SAMPLER2, WORLD1 );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );

			if ( params[DYN1]->IsTexture() ) BindTexture( SHADER_SAMPLER3, DYN1 );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER3, TEXTURE_WHITE );

			pShaderAPI->SetPixelShaderConstant( 0,  params[TOSUN]->GetVecValue(),      1, true );
			pShaderAPI->SetPixelShaderConstant( 1,  params[SUNCOLOR]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 2,  params[AMBCOLOR]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 3,  params[BIASRES]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 4,  params[NORMALBIAS]->GetVecValue(), 1, true );

			pShaderAPI->SetPixelShaderConstant( 5,  params[MWORLD0_0]->GetVecValue(),  1, true );
			pShaderAPI->SetPixelShaderConstant( 6,  params[MWORLD0_1]->GetVecValue(),  1, true );
			pShaderAPI->SetPixelShaderConstant( 7,  params[MWORLD0_2]->GetVecValue(),  1, true );
			pShaderAPI->SetPixelShaderConstant( 8,  params[MDYN0_0]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 9,  params[MDYN0_1]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 10, params[MDYN0_2]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 11, params[MWORLD1_0]->GetVecValue(),  1, true );
			pShaderAPI->SetPixelShaderConstant( 12, params[MWORLD1_1]->GetVecValue(),  1, true );
			pShaderAPI->SetPixelShaderConstant( 13, params[MWORLD1_2]->GetVecValue(),  1, true );
			pShaderAPI->SetPixelShaderConstant( 14, params[MDYN1_0]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 15, params[MDYN1_1]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 16, params[MDYN1_2]->GetVecValue(),    1, true );
		}

		Draw();
	}
END_SHADER

// ============================================================================
// HL2RPM_LAMP — Real 3D perspective indoor lamp shadow pass
// ============================================================================
BEGIN_VS_SHADER( HL2RPM_LAMP, "HL2RPM Forward+ Local Lamp Perspective Shadow pass" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( SCENEDEPTH,    SHADER_PARAM_TYPE_TEXTURE, "", "Linear world depth (R32F)" )
		SHADER_PARAM( LAMPWORLD,     SHADER_PARAM_TYPE_TEXTURE, "", "Cached static world depth from lamp" )
		SHADER_PARAM( LAMPDYN,       SHADER_PARAM_TYPE_TEXTURE, "", "Dynamic entities depth from lamp" )

		SHADER_PARAM( CAMORIGIN,     SHADER_PARAM_TYPE_VEC4, "[0 0 0 4000]",      "xyz = camOrigin, w = 4000" )
		SHADER_PARAM( CAMFORWARD,    SHADER_PARAM_TYPE_VEC4, "[1 0 0 1]",         "xyz = camForward, w = strength" )
		SHADER_PARAM( CAMRIGHT,      SHADER_PARAM_TYPE_VEC4, "[0 -1 0 0.002]",    "xyz = camRight*tanX, w = invLampRes" )
		SHADER_PARAM( CAMUP,         SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]",         "xyz = camUp*tanY" )
		SHADER_PARAM( SCREENTEXEL,   SHADER_PARAM_TYPE_VEC4, "[0.001 0.001 0 0]", "xy = invScreen" )
		SHADER_PARAM( VIEWRECT,      SHADER_PARAM_TYPE_VEC4, "[0 0 1 1]",         "xy = uvMin, zw = uvSize" )

		SHADER_PARAM( LAMPPOS,       SHADER_PARAM_TYPE_VEC4, "[0 0 0 400]",       "xyz = lampPos, w = lampRadius" )
		SHADER_PARAM( LAMPDIR,       SHADER_PARAM_TYPE_VEC4, "[0 0 -1 -1]",       "xyz = lampDir, w = outerCos" )
		SHADER_PARAM( LAMPCOLOR,     SHADER_PARAM_TYPE_VEC4, "[1 1 1 0.5]",       "rgb = lampColor, w = innerCos" )
		SHADER_PARAM( SHADOWPARAMS,  SHADER_PARAM_TYPE_VEC4, "[0.0005 0.9 0.34 0.4545]", "x=bias y=nbias z=floorLin w=gammaExp" )

		SHADER_PARAM( MLAMP0,        SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MLAMP1,        SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MLAMP2,        SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( MLAMP3,        SHADER_PARAM_TYPE_VEC4, "[0 0 0 1]", "" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
	}

	SHADER_INIT
	{
		if ( params[SCENEDEPTH]->IsDefined() ) LoadTexture( SCENEDEPTH );
		if ( params[LAMPWORLD]->IsDefined() )  LoadTexture( LAMPWORLD );
		if ( params[LAMPDYN]->IsDefined() )    LoadTexture( LAMPDYN );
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
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnableCulling( false );

			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_DST_COLOR, SHADER_BLEND_ZERO );

			for ( int s = 0; s < 3; ++s )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + s ), true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + s ), false );
			}
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER1 );
			pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER2 );

			pShaderShadow->VertexShaderVertexFormat( VERTEX_POSITION, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_STATIC_VERTEX_SHADER_COMBO( USEWORLDTRANSFORM, 0 );
			SET_STATIC_VERTEX_SHADER_COMBO( SENDWORLDPOS, 0 );
			SET_STATIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_lamp_ps30 );
			SET_STATIC_PIXEL_SHADER( hl2rpm_lamp_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );
			SET_DYNAMIC_VERTEX_SHADER( defconstruct_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_lamp_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_lamp_ps30 );

			if ( params[SCENEDEPTH]->IsTexture() ) BindTexture( SHADER_SAMPLER0, SCENEDEPTH );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			if ( params[LAMPWORLD]->IsTexture() ) BindTexture( SHADER_SAMPLER1, LAMPWORLD );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );

			if ( params[LAMPDYN]->IsTexture() ) BindTexture( SHADER_SAMPLER2, LAMPDYN );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER2, TEXTURE_WHITE );

			pShaderAPI->SetPixelShaderConstant( 0,  params[CAMORIGIN]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 1,  params[CAMFORWARD]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 2,  params[CAMRIGHT]->GetVecValue(),     1, true );
			pShaderAPI->SetPixelShaderConstant( 3,  params[CAMUP]->GetVecValue(),        1, true );
			pShaderAPI->SetPixelShaderConstant( 4,  params[SCREENTEXEL]->GetVecValue(),  1, true );
			pShaderAPI->SetPixelShaderConstant( 5,  params[VIEWRECT]->GetVecValue(),     1, true );
			pShaderAPI->SetPixelShaderConstant( 6,  params[LAMPPOS]->GetVecValue(),      1, true );
			pShaderAPI->SetPixelShaderConstant( 7,  params[LAMPDIR]->GetVecValue(),      1, true );
			pShaderAPI->SetPixelShaderConstant( 8,  params[LAMPCOLOR]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 9,  params[SHADOWPARAMS]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 10, params[MLAMP0]->GetVecValue(),       1, true );
			pShaderAPI->SetPixelShaderConstant( 11, params[MLAMP1]->GetVecValue(),       1, true );
			pShaderAPI->SetPixelShaderConstant( 12, params[MLAMP2]->GetVecValue(),       1, true );
			pShaderAPI->SetPixelShaderConstant( 13, params[MLAMP3]->GetVecValue(),       1, true );
		}

		Draw();
	}
END_SHADER

// ============================================================================
// HL2RPM_LAMP_MODEL — Smooth MSAA local lamp shadow receiver onto ragdolls/NPCs/props
// ============================================================================
BEGIN_VS_SHADER( HL2RPM_LAMP_MODEL, "HL2RPM Forward+ Local Lamp smooth model shadow receiver pass" )
	BEGIN_SHADER_PARAMS
		SHADER_PARAM( LAMPWORLD,     SHADER_PARAM_TYPE_TEXTURE, "", "Cached static world depth from lamp" )
		SHADER_PARAM( LAMPDYN,       SHADER_PARAM_TYPE_TEXTURE, "", "Dynamic entities depth from lamp" )

		SHADER_PARAM( LAMPPOS,       SHADER_PARAM_TYPE_VEC4, "[0 0 0 400]",              "xyz = lampPos, w = lampRadius" )
		SHADER_PARAM( LAMPDIR,       SHADER_PARAM_TYPE_VEC4, "[0 0 -1 -1]",              "xyz = lampDir, w = outerCos" )
		SHADER_PARAM( LAMPCOLOR,     SHADER_PARAM_TYPE_VEC4, "[1 1 1 0.5]",              "rgb = lampColor, w = innerCos" )
		SHADER_PARAM( SHADOWPARAMS,  SHADER_PARAM_TYPE_VEC4, "[0.00035 0.55 0.20 0.4545]", "x=bias y=nbias z=floorLin w=gammaExp" )
		SHADER_PARAM( MISCPARAMS,    SHADER_PARAM_TYPE_VEC4, "[0.000976 1 1 0]",         "x=invRes y=strength z=enableDyn" )

		SHADER_PARAM( MLAMP0,        SHADER_PARAM_TYPE_VEC4, "[1 0 0 0]", "" )
		SHADER_PARAM( MLAMP1,        SHADER_PARAM_TYPE_VEC4, "[0 1 0 0]", "" )
		SHADER_PARAM( MLAMP2,        SHADER_PARAM_TYPE_VEC4, "[0 0 1 0]", "" )
		SHADER_PARAM( MLAMP3,        SHADER_PARAM_TYPE_VEC4, "[0 0 0 1]", "" )
	END_SHADER_PARAMS

	SHADER_INIT_PARAMS()
	{
		SET_FLAGS2( MATERIAL_VAR2_SUPPORTS_HW_SKINNING );
	}

	SHADER_INIT
	{
		if ( params[LAMPWORLD]->IsDefined() ) LoadTexture( LAMPWORLD );
		if ( params[LAMPDYN]->IsDefined() )   LoadTexture( LAMPDYN );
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
			pShaderShadow->EnableDepthTest( true );
			pShaderShadow->DepthFunc( SHADER_DEPTHFUNC_NEAREROREQUAL );
			pShaderShadow->EnableDepthWrites( false );
			pShaderShadow->EnableAlphaWrites( false );
			pShaderShadow->EnableSRGBWrite( false );
			pShaderShadow->EnablePolyOffset( SHADER_POLYOFFSET_DECAL );

			pShaderShadow->EnableBlending( true );
			pShaderShadow->BlendFunc( SHADER_BLEND_DST_COLOR, SHADER_BLEND_ZERO );

			for ( int s = 0; s < 2; ++s )
			{
				pShaderShadow->EnableTexture( (Sampler_t)( SHADER_SAMPLER0 + s ), true );
				pShaderShadow->EnableSRGBRead( (Sampler_t)( SHADER_SAMPLER0 + s ), false );
				pShaderShadow->SetShadowDepthFiltering( (Sampler_t)( SHADER_SAMPLER0 + s ) );
			}

			unsigned int flags = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_FORMAT_COMPRESSED;
			pShaderShadow->VertexShaderVertexFormat( flags, 1, NULL, 0 );

			DECLARE_STATIC_VERTEX_SHADER( hl2rpm_csm_model_vs30 );
			SET_STATIC_VERTEX_SHADER( hl2rpm_csm_model_vs30 );

			DECLARE_STATIC_PIXEL_SHADER( hl2rpm_lamp_model_ps30 );
			SET_STATIC_PIXEL_SHADER( hl2rpm_lamp_model_ps30 );
		}
		DYNAMIC_STATE
		{
			pShaderAPI->SetDefaultState();

			DECLARE_DYNAMIC_VERTEX_SHADER( hl2rpm_csm_model_vs30 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( SKINNING, pShaderAPI->GetCurrentNumBones() > 0 );
			SET_DYNAMIC_VERTEX_SHADER_COMBO( COMPRESSED_VERTS, (int)vertexCompression );
			SET_DYNAMIC_VERTEX_SHADER( hl2rpm_csm_model_vs30 );

			DECLARE_DYNAMIC_PIXEL_SHADER( hl2rpm_lamp_model_ps30 );
			SET_DYNAMIC_PIXEL_SHADER( hl2rpm_lamp_model_ps30 );

			if ( params[LAMPWORLD]->IsTexture() ) BindTexture( SHADER_SAMPLER0, LAMPWORLD );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER0, TEXTURE_WHITE );

			if ( params[LAMPDYN]->IsTexture() ) BindTexture( SHADER_SAMPLER1, LAMPDYN );
			else pShaderAPI->BindStandardTexture( SHADER_SAMPLER1, TEXTURE_WHITE );

			pShaderAPI->SetPixelShaderConstant( 0, params[LAMPPOS]->GetVecValue(),      1, true );
			pShaderAPI->SetPixelShaderConstant( 1, params[LAMPDIR]->GetVecValue(),      1, true );
			pShaderAPI->SetPixelShaderConstant( 2, params[LAMPCOLOR]->GetVecValue(),    1, true );
			pShaderAPI->SetPixelShaderConstant( 3, params[SHADOWPARAMS]->GetVecValue(), 1, true );
			pShaderAPI->SetPixelShaderConstant( 4, params[MISCPARAMS]->GetVecValue(),   1, true );
			pShaderAPI->SetPixelShaderConstant( 5, params[MLAMP0]->GetVecValue(),       1, true );
			pShaderAPI->SetPixelShaderConstant( 6, params[MLAMP1]->GetVecValue(),       1, true );
			pShaderAPI->SetPixelShaderConstant( 7, params[MLAMP2]->GetVecValue(),       1, true );
			pShaderAPI->SetPixelShaderConstant( 8, params[MLAMP3]->GetVecValue(),       1, true );
		}

		Draw();
	}
END_SHADER
