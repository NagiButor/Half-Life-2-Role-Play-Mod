//========= HL2RPM ============================================================//
//
// Purpose: Shared C++ constant & texture commit helpers for FPLUS_BRUSH and FPLUS_MODEL.
//          Guarantees identical c32..c207 register layout & s7..s14 sampler bindings
//          matching fplus_common_fxc.h (leaving s15 UNUSED and c29..c31 for engine!).
//
//=============================================================================//
#ifndef FPLUS_SHARED_H
#define FPLUS_SHARED_H
#ifdef _WIN32
#pragma once
#endif

#include "deferred_includes.h"
#include "hl2rpm_pbr.h"
#include "mathlib/lightdesc.h"

// Convert sRGB color [0..1] to linear for linear-light shading
FORCEINLINE float FPlus_SRGBToLinear( float c )
{
	c = clamp( c, 0.0f, 1.0f );
	return ( c <= 0.04045f ) ? ( c / 12.92f ) : powf( ( c + 0.055f ) / 1.055f, 2.4f );
}

// Safe cubemap loader: prevents missing engine/eye-reflection-cubemap-.hdr.vtf and
// strips any stale trailing ".hdr" before LoadCubeMap() so HDR hardware never looks up ".hdr.hdr.vtf"!
inline void FPlus_LoadEnvmapSafe( CBaseVSShader *pShader, IMaterialVar **params, int iVar, int nCubeFlags )
{
	if ( iVar < 0 || !params[ iVar ]->IsDefined() )
		return;
	if ( params[ iVar ]->GetType() == MATERIAL_VAR_TYPE_STRING )
	{
		const char *pszVal = params[ iVar ]->GetStringValue();
		if ( pszVal && pszVal[0] )
		{
			if ( V_stristr( pszVal, "eye-reflection-cubemap" ) )
			{
				pShader->LoadTexture( iVar, nCubeFlags );
				return;
			}
			const int len = V_strlen( pszVal );
			if ( len > 4 && V_stricmp( pszVal + len - 4, ".hdr" ) == 0 )
			{
				char szClean[ MAX_PATH ];
				V_strncpy( szClean, pszVal, MIN( (int)sizeof( szClean ), len - 3 ) );
				params[ iVar ]->SetStringValue( szClean );
			}
		}
	}
	pShader->LoadCubeMap( iVar, nCubeFlags );
}

// Configure shadow-state samplers s7..s14 (s15 strictly disabled to avoid NV_DST16 clobber!)
inline void FPlus_SetupSharedShadowSamplers( IShaderShadow *pShaderShadow, bool bFlashlight )
{
	if ( bFlashlight )
	{
		pShaderShadow->EnableTexture( SHADER_SAMPLER12, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER12, true );
		pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
		pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
		pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER13 );
		return;
	}

	// s7: _rt_FPlusCSMAtlas (4096x4096 HW PCF)
	pShaderShadow->EnableTexture( SHADER_SAMPLER7, true );
	pShaderShadow->EnableSRGBRead( SHADER_SAMPLER7, false );
	pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER7 );

	// s8: _rt_FPlusLampAtlas (2048x2048 HW PCF)
	pShaderShadow->EnableTexture( SHADER_SAMPLER8, true );
	pShaderShadow->EnableSRGBRead( SHADER_SAMPLER8, false );
	pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER8 );

	// s9: _rt_FPlusGIActive (.fpgi RGBA16F atlas)
	pShaderShadow->EnableTexture( SHADER_SAMPLER9, true );
	pShaderShadow->EnableSRGBRead( SHADER_SAMPLER9, false );

	// s10 & s11: Dual ToD PCC Cubemaps (sRGB read when LDR/integer HDR cubemaps)
	const bool bCubeSRGB = ( g_pHardwareConfig->GetHDRType() == HDR_TYPE_NONE );
	pShaderShadow->EnableTexture( SHADER_SAMPLER10, true );
	pShaderShadow->EnableSRGBRead( SHADER_SAMPLER10, bCubeSRGB );
	pShaderShadow->EnableTexture( SHADER_SAMPLER11, true );
	pShaderShadow->EnableSRGBRead( SHADER_SAMPLER11, bCubeSRGB );

	// s13: _rt_FPlusOrigSunDepth (1-time static original-sun depth map for Valve indirect stripping)
	pShaderShadow->EnableTexture( SHADER_SAMPLER13, true );
	pShaderShadow->EnableSRGBRead( SHADER_SAMPLER13, false );
	pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER13 );

	// s14: _rt_FPlusRainMap (1024x1024 HW PCF)
	pShaderShadow->EnableTexture( SHADER_SAMPLER14, true );
	pShaderShadow->EnableSRGBRead( SHADER_SAMPLER14, false );
	pShaderShadow->SetShadowDepthFiltering( SHADER_SAMPLER14 );
}

// Upload shared Forward+ dynamic textures (s7..s14) and pixel shader constants (c20..c26, c32..c177)
inline void FPlus_BindAndCommitSharedState(
	CBaseVSShader *pShader,
	IShaderDynamicAPI *pShaderAPI,
	IMaterialVar **params,
	bool bFlashlight,
	int iEnvmapVar,
	int iEnvmapAVar,
	int iEnvmapBVar,
	bool bIncludeEngineLocalLights = false,
	int iEngineNumLights = 0 )
{
	CDeferredExtension *pExt = GetDeferredExt();
	const forwardPlusData_t &fp = pExt->GetForwardPlusData();

	if ( bFlashlight )
	{
		VMatrix worldToTex;
		ITexture *pFlashDepth = NULL;
		FlashlightState_t flState = pShaderAPI->GetFlashlightStateEx( worldToTex, &pFlashDepth );

		if ( pFlashDepth == NULL )
		{
			const int iIdx = ( flState.m_nShadowQuality >> 16 ) - 1;
			if ( iIdx >= 0 && iIdx <= ( INT_FLASHLIGHT_DEPTHTEXTURE_FALLBACK_LAST - INT_FLASHLIGHT_DEPTHTEXTURE_FALLBACK_FIRST ) )
			{
				pFlashDepth = (ITexture *)pShaderAPI->GetIntRenderingParameter( INT_FLASHLIGHT_DEPTHTEXTURE_FALLBACK_FIRST + iIdx );
			}
		}

		if ( flState.m_pSpotlightTexture )
			pShader->BindTexture( SHADER_SAMPLER12, flState.m_pSpotlightTexture, flState.m_nSpotlightTextureFrame );
		else
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER12, TEXTURE_WHITE );

		const bool bHasFlashShadow = ( pFlashDepth && !pFlashDepth->IsError() && g_pConfig->ShadowDepthTexture() && flState.m_bEnableShadows );
		if ( bHasFlashShadow )
			pShader->BindTexture( SHADER_SAMPLER13, pFlashDepth, 0 );
		else
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER13, TEXTURE_WHITE );

		pShaderAPI->SetPixelShaderConstant( 32, worldToTex.Base(), 4, true );

		const float cPos[4] = { flState.m_vecLightOrigin.x, flState.m_vecLightOrigin.y, flState.m_vecLightOrigin.z, flState.m_FarZ };
		const float cAtten[4] = { flState.m_fConstantAtten, flState.m_fLinearAtten, flState.m_fQuadraticAtten, bHasFlashShadow ? 1.0f : 0.0f };
		const float flColorScale = flState.m_Color[3] > 0.0f ? flState.m_Color[3] : 1.0f;
		const float cColor[4] = { flState.m_Color[0] * flColorScale, flState.m_Color[1] * flColorScale, flState.m_Color[2] * flColorScale, flState.m_flShadowAtten };
		const float cTweaks[4] = {
			( flState.m_flShadowFilterSize > 0.0f ) ? ( flState.m_flShadowFilterSize / 1024.0f ) : ( 1.5f / 1024.0f ),
			flState.m_flShadowAtten,
			0.0f, 0.0f
		};
		pShaderAPI->SetPixelShaderConstant( 36, cPos, 1, true );
		pShaderAPI->SetPixelShaderConstant( 37, cAtten, 1, true );
		pShaderAPI->SetPixelShaderConstant( 38, cColor, 1, true );
		pShaderAPI->SetPixelShaderConstant( 39, cTweaks, 1, true );

		float eyePos[4] = { 0, 0, 0, (float)pShaderAPI->CurrentTime() };
		pShaderAPI->GetWorldSpaceCameraPosition( eyePos );
		pShaderAPI->SetPixelShaderConstant( 40, eyePos, 1, true );
		return;
	}

	// s7: CSM Atlas
	ITexture *pCSM = pExt->GetTexture_FPlusCSMAtlas();
	if ( fp.bCSMValid && pCSM && !pCSM->IsError() )
		pShader->BindTexture( SHADER_SAMPLER7, pCSM );
	else
		pShaderAPI->BindStandardTexture( SHADER_SAMPLER7, TEXTURE_WHITE );

	// s8: Lamp Shadow Atlas
	ITexture *pLamp = pExt->GetTexture_FPlusLampAtlas();
	if ( pLamp && !pLamp->IsError() )
		pShader->BindTexture( SHADER_SAMPLER8, pLamp );
	else
		pShaderAPI->BindStandardTexture( SHADER_SAMPLER8, TEXTURE_WHITE );

	// s9: .fpgi Active GI Atlas
	ITexture *pGI = pExt->GetTexture_FPlusGIAtlas();
	const bool bGIValid = ( fp.bGIEnabled && pGI && !pGI->IsError() );
	if ( bGIValid )
		pShader->BindTexture( SHADER_SAMPLER9, pGI );
	else
		pShaderAPI->BindStandardTexture( SHADER_SAMPLER9, TEXTURE_BLACK );

	// s10 & s11: Cubemaps — NEVER overwrite a material's per-room stock $envmap with global camera cubemap!
	// Priority:
	//   1) Per-material baked ToD PCC ($envmap_a / $envmap_b)
	//   2) Material's own stock Valve $envmap (scaled by ENV_MAP_SCALE on HDR_TYPE_INTEGER + flEnvToDScale!)
	//   3) Global camera fallback ONLY in Mode 2 PBR when material has no $envmap
	const bool bIsIntegerHDR = ( g_pHardwareConfig->GetHDRType() == HDR_TYPE_INTEGER );
	float flEnvUseHDRScaleA = 0.0f;
	float flEnvUseHDRScaleB = 0.0f;
	float flEnvIsStock = 0.0f;
	if ( fp.bCapturingCubemap )
	{
		pShaderAPI->BindStandardTexture( SHADER_SAMPLER10, TEXTURE_BLACK );
		pShaderAPI->BindStandardTexture( SHADER_SAMPLER11, TEXTURE_BLACK );
	}
	else
	{
		const bool bMatA = ( iEnvmapAVar >= 0 && params[ iEnvmapAVar ]->IsTexture() );
		const bool bMatB = ( iEnvmapBVar >= 0 && params[ iEnvmapBVar ]->IsTexture() );
		const bool bMatStock = ( iEnvmapVar >= 0 && params[ iEnvmapVar ]->IsTexture() );
		ITexture *pGlobalA = pExt->GetTexture_FPlusCubeA();
		ITexture *pGlobalB = pExt->GetTexture_FPlusCubeB();

		auto IsTexFloat16 = []( ITexture *pT ) -> bool
		{
			if ( !pT || pT->IsError() ) return false;
			const ImageFormat fmt = pT->GetImageFormat();
			return ( fmt == IMAGE_FORMAT_RGBA16161616F || fmt == IMAGE_FORMAT_RGBA16161616 );
		};

		// At Native ToD in Mode 0 (Vanilla) / Mode 1 (Phong), prefer Valve's own stock $envmap for 1:1 fidelity!
		const bool bPreferNativeStockCube = ( fp.iShadingMode < 2 && fp.vecOrigSunColorHDR.w <= 0.001f && bMatStock );

		if ( bMatA && !bPreferNativeStockCube )
		{
			pShader->BindTexture( SHADER_SAMPLER10, iEnvmapAVar );
			ITexture *pTexA = params[ iEnvmapAVar ]->GetTextureValue();
			flEnvUseHDRScaleA = ( bIsIntegerHDR && !IsTexFloat16( pTexA ) ) ? 1.0f : 0.0f;
			if ( bMatB )
			{
				pShader->BindTexture( SHADER_SAMPLER11, iEnvmapBVar );
				ITexture *pTexB = params[ iEnvmapBVar ]->GetTextureValue();
				flEnvUseHDRScaleB = ( bIsIntegerHDR && !IsTexFloat16( pTexB ) ) ? 1.0f : 0.0f;
			}
			else
			{
				pShader->BindTexture( SHADER_SAMPLER11, iEnvmapAVar );
				flEnvUseHDRScaleB = flEnvUseHDRScaleA;
			}
			flEnvIsStock = 0.0f;
		}
		else if ( bMatStock )
		{
			pShader->BindTexture( SHADER_SAMPLER10, iEnvmapVar );
			pShader->BindTexture( SHADER_SAMPLER11, iEnvmapVar );
			ITexture *pTexS = params[ iEnvmapVar ]->GetTextureValue();
			const float flScale = ( bIsIntegerHDR && !IsTexFloat16( pTexS ) ) ? 1.0f : 0.0f;
			flEnvUseHDRScaleA = flScale;
			flEnvUseHDRScaleB = flScale;
			flEnvIsStock = 1.0f;
		}
		else if ( fp.iShadingMode >= 2 && pGlobalA && !pGlobalA->IsError() )
		{
			pShader->BindTexture( SHADER_SAMPLER10, pGlobalA );
			flEnvUseHDRScaleA = ( bIsIntegerHDR && !IsTexFloat16( pGlobalA ) ) ? 1.0f : 0.0f;
			if ( pGlobalB && !pGlobalB->IsError() )
			{
				pShader->BindTexture( SHADER_SAMPLER11, pGlobalB );
				flEnvUseHDRScaleB = ( bIsIntegerHDR && !IsTexFloat16( pGlobalB ) ) ? 1.0f : 0.0f;
			}
			else
			{
				pShader->BindTexture( SHADER_SAMPLER11, pGlobalA );
				flEnvUseHDRScaleB = flEnvUseHDRScaleA;
			}
			flEnvIsStock = 0.0f;
		}
		else
		{
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER10, TEXTURE_BLACK );
			pShaderAPI->BindStandardTexture( SHADER_SAMPLER11, TEXTURE_BLACK );
		}
	}

	// s13: 1-time static original-sun depth map (_rt_FPlusOrigSunDepth)
	const bool bOrigSunDepthValid = ( fp.vecOrigSunDir.w > 0.5f && fp.pOrigSunDepthTex && !fp.pOrigSunDepthTex->IsError() );
	if ( bOrigSunDepthValid )
		pShader->BindTexture( SHADER_SAMPLER13, fp.pOrigSunDepthTex );
	else
		pShaderAPI->BindStandardTexture( SHADER_SAMPLER13, TEXTURE_WHITE );

	// s14: Rain Occlusion Map
	ITexture *pRain = pExt->GetTexture_FPlusRainMap();
	const bool bRainValid = ( fp.bRainMapValid && pRain && !pRain->IsError() );
	if ( bRainValid )
		pShader->BindTexture( SHADER_SAMPLER14, pRain );
	else
		pShaderAPI->BindStandardTexture( SHADER_SAMPLER14, TEXTURE_WHITE );

	// Upload c32..c51: 4-Cascade CSM packed stride-5 (rows 0..2, uvRect, bias per cascade!)
	for ( int c = 0; c < FPLUS_MAX_CASCADES; ++c )
	{
		const int base = 32 + c * 5;
		pShaderAPI->SetPixelShaderConstant( base + 0, fp.matCSMWorldToTex[c].Base(), 3, true );
		pShaderAPI->SetPixelShaderConstant( base + 3, fp.vecCSMUVTransform[c].Base(), 1, true );
		pShaderAPI->SetPixelShaderConstant( base + 4, fp.vecCSMBiasParams[c].Base(), 1, true );
	}
	// c52: CSM atlas info
	pShaderAPI->SetPixelShaderConstant( 52, fp.vecCSMAtlasInfo.Base(), 1, true );

	// c53..c63: Sun, GI, PCC, Weather, Flags, Sky Ambient
	pShaderAPI->SetPixelShaderConstant( 53, fp.vecSunDir.Base(), 1, true );
	pShaderAPI->SetPixelShaderConstant( 54, fp.vecSunColor.Base(), 1, true );

	float giOrigin[4] = { fp.vecGIOrigin.x, fp.vecGIOrigin.y, fp.vecGIOrigin.z, bGIValid ? 1.0f : 0.0f };
	pShaderAPI->SetPixelShaderConstant( 55, giOrigin, 1, true );
	pShaderAPI->SetPixelShaderConstant( 56, fp.vecGIInvExtent.Base(), 1, true );
	pShaderAPI->SetPixelShaderConstant( 57, fp.vecGIDims.Base(), 1, true );
	pShaderAPI->SetPixelShaderConstant( 58, fp.vecGIAtlasInfo.Base(), 1, true );

	float pccParams[4] = {
		( fp.vecPCCParams.x >= 0.0f ) ? fp.vecPCCParams.x : pExt->GetForwardPlusCubeBlend(),
		fp.vecPCCParams.y,
		fp.vecPCCParams.z,
		fp.vecPCCParams.w
	};
	pShaderAPI->SetPixelShaderConstant( 59, pccParams, 1, true );
	pShaderAPI->SetPixelShaderConstant( 60, fp.vecWeatherParams.Base(), 1, true );

	const forwardPlusLights_t &fl = pExt->GetForwardPlusLights();
	const int iLightCount = clamp( fl.iLightCount, 0, FPLUS_MAX_LIGHTS );
	const int iAvailShadows = clamp( fl.iShadowCount, 0, FPLUS_MAX_SHADOW_LAMPS );

	// Pack up to 16 dynamic lights into c64..c127 (shadowed lights ordered FIRST: 0..nOutShadow-1!),
	// pre-baked atlas-space 4x4 matrices in c128..c159, tile clamp rects in c160..c167.
	float lightRegs[ FPLUS_MAX_LIGHTS * 16 ];
	int nOutLight = 0;
	int nOutShadow = 0;
	float flNormalOff = 1.0f;
	float flFilterRad = 1.75f / 2048.0f;
	float flShadowStr = 1.0f;

	// Pass 1: shadowed lights first
	for ( int i = 0; i < iLightCount && nOutShadow < FPLUS_MAX_SHADOW_LAMPS; ++i )
	{
		const forwardPlusLight_t &L = fl.lights[i];
		if ( L.iShadowIndex < 0 || L.iShadowIndex >= iAvailShadows )
			continue;

		float *dst = &lightRegs[ nOutLight * 16 ];
		memcpy( dst +  0, L.posRadius.Base(),    sizeof( float ) * 4 );
		memcpy( dst +  4, L.diffPower.Base(),    sizeof( float ) * 4 );
		memcpy( dst +  8, L.ambAux.Base(),       sizeof( float ) * 4 );
		memcpy( dst + 12, L.spotDirInner.Base(), sizeof( float ) * 4 );

		const forwardPlusLampShadow_t &sh = fl.lampShadows[ L.iShadowIndex ];
		const float *srcM = sh.matWorldToTex.Base();
		float bakedM[16];
		const Vector4D &rc = sh.vecAtlasRect;
		const float bias = sh.vecBiasParams.x;
		for ( int col = 0; col < 4; ++col )
		{
			const float r3 = srcM[ 12 + col ];
			bakedM[  0 + col ] = srcM[  0 + col ] * rc.z + r3 * rc.x;
			bakedM[  4 + col ] = srcM[  4 + col ] * rc.w + r3 * rc.y;
			bakedM[  8 + col ] = srcM[  8 + col ] - r3 * bias;
			bakedM[ 12 + col ] = r3;
		}
		pShaderAPI->SetPixelShaderConstant( 128 + nOutShadow * 4, bakedM, 4, true );

		const float pad = ( sh.vecBiasParams.z > 0.0f ? sh.vecBiasParams.z : ( 1.0f / 2048.0f ) ) * 1.5f;
		const float clampRect[4] = { rc.x + pad, rc.y + pad, rc.x + rc.z - pad, rc.y + rc.w - pad };
		pShaderAPI->SetPixelShaderConstant( 160 + nOutShadow, clampRect, 1, true );

		if ( nOutShadow == 0 )
		{
			flNormalOff = sh.vecBiasParams.y;
			flFilterRad = ( sh.vecBiasParams.z > 0.0f ? sh.vecBiasParams.z : ( 1.0f / 2048.0f ) ) * 1.75f;
			flShadowStr = sh.vecBiasParams.w;
		}
		nOutShadow++;
		nOutLight++;
	}

	// Pass 2: unshadowed lights (reserve tail slots 12..15 for engine static BSP local lights on dynamic models!)
	const int iMaxFPlusLights = bIncludeEngineLocalLights ? 12 : FPLUS_MAX_LIGHTS;
	for ( int i = 0; i < iLightCount && nOutLight < iMaxFPlusLights; ++i )
	{
		const forwardPlusLight_t &L = fl.lights[i];
		if ( L.iShadowIndex >= 0 && L.iShadowIndex < iAvailShadows )
			continue;

		float *dst = &lightRegs[ nOutLight * 16 ];
		memcpy( dst +  0, L.posRadius.Base(),    sizeof( float ) * 4 );
		memcpy( dst +  4, L.diffPower.Base(),    sizeof( float ) * 4 );
		memcpy( dst +  8, L.ambAux.Base(),       sizeof( float ) * 4 );
		memcpy( dst + 12, L.spotDirInner.Base(), sizeof( float ) * 4 );
		nOutLight++;
	}

	// Pass 3 (FPLUS_MODEL dynamic models / NPCs / viewmodels only):
	// Inject up to 4 engine static BSP local lights (POINT / SPOT; strictly skipping DIRECTIONAL sun!)
	// into tail slots 12..15 (c112..c127) with ZERO extra constant registers!
	float engLightRegs[ 4 * 16 ];
	int nEngLights = 0;
	if ( bIncludeEngineLocalLights && iEngineNumLights > 0 )
	{
		const int iMaxEng = MIN( iEngineNumLights, pShaderAPI->GetMaxLights() );
		for ( int i = 0; i < iMaxEng && nEngLights < 4; ++i )
		{
			const LightDesc_t &ld = pShaderAPI->GetLight( i );
			if ( ld.m_Type != MATERIAL_LIGHT_POINT && ld.m_Type != MATERIAL_LIGHT_SPOT )
				continue;
			if ( ld.m_Color.x + ld.m_Color.y + ld.m_Color.z <= 1e-4f )
				continue;

			// Deduplicate against dynamic dlights / F1 lights already uploaded in lightRegs
			bool bDup = false;
			for ( int j = 0; j < nOutLight; ++j )
			{
				const float dx = lightRegs[ j * 16 + 0 ] - ld.m_Position.x;
				const float dy = lightRegs[ j * 16 + 1 ] - ld.m_Position.y;
				const float dz = lightRegs[ j * 16 + 2 ] - ld.m_Position.z;
				if ( dx * dx + dy * dy + dz * dz < 16.0f )
				{
					bDup = true;
					break;
				}
			}
			if ( bDup )
				continue;

			float a0 = ld.m_Attenuation0;
			float a1 = ld.m_Attenuation1;
			float a2 = ld.m_Attenuation2;
			if ( a0 + a1 + a2 <= 1e-6f )
				a0 = 1.0f;

			float *dst = &engLightRegs[ nEngLights * 16 ];
			dst[ 0 ] = ld.m_Position.x;
			dst[ 1 ] = ld.m_Position.y;
			dst[ 2 ] = ld.m_Position.z;
			dst[ 3 ] = ( ld.m_Range > 1.0f ) ? ld.m_Range : 8192.0f;

			dst[ 4 ] = ld.m_Color.x;
			dst[ 5 ] = ld.m_Color.y;
			dst[ 6 ] = ld.m_Color.z;
			dst[ 7 ] = ( ld.m_Type == MATERIAL_LIGHT_SPOT ) ? Max( ld.m_Falloff, 0.01f ) : 1.0f;

			if ( ld.m_Type == MATERIAL_LIGHT_SPOT )
			{
				Vector dir = ld.m_Direction;
				const float dLen = dir.Length();
				if ( dLen > 1e-4f )
					dir /= dLen;
				else
					dir.Init( 0.0f, 0.0f, -1.0f );

				const bool bHasDerived = ( ( ld.m_Flags & LIGHTTYPE_OPTIMIZATIONFLAGS_DERIVED_VALUES_CALCED ) != 0 );
				const float cosPhi   = bHasDerived ? ld.m_PhiDot   : cosf( ld.m_Phi * 0.5f );
				const float cosTheta = bHasDerived ? ld.m_ThetaDot : cosf( ld.m_Theta * 0.5f );

				dst[  8 ] = a0;
				dst[  9 ] = a1;
				dst[ 10 ] = a2;
				dst[ 11 ] = clamp( cosPhi, -1.0f, 1.0f );

				// Store -m_Direction so dot(spotDir.xyz, L) == dot(m_Direction, -L) == flCosTheta!
				dst[ 12 ] = -dir.x;
				dst[ 13 ] = -dir.y;
				dst[ 14 ] = -dir.z;
				dst[ 15 ] = clamp( cosTheta, -1.0f, 1.0f );
			}
			else
			{
				dst[  8 ] = a0;
				dst[  9 ] = a1;
				dst[ 10 ] = a2;
				dst[ 11 ] = 0.0f;

				dst[ 12 ] = 0.0f;
				dst[ 13 ] = 0.0f;
				dst[ 14 ] = 1.0f;
				dst[ 15 ] = -2.0f; // Point light sentinel (spotDir.w < -1.5)
			}
			nEngLights++;
		}
	}

	const float cFlags[4] = {
		(float)clamp( fp.iActiveCascadeCount, 0, FPLUS_MAX_CASCADES ),
		(float)nOutLight,
		fp.bDebugCascades ? 1.0f : 0.0f,
		( fp.bCSMValid && pCSM && !pCSM->IsError() ) ? 1.0f : 0.0f
	};
	pShaderAPI->SetPixelShaderConstant( 61, cFlags, 1, true );
	pShaderAPI->SetPixelShaderConstant( 62, fp.vecSkyAmbientHigh.Base(), 1, true );
	pShaderAPI->SetPixelShaderConstant( 63, fp.vecSkyAmbientLow.Base(), 1, true );

	if ( nOutLight > 0 )
		pShaderAPI->SetPixelShaderConstant( 64, lightRegs, nOutLight * 4, true );
	if ( nEngLights > 0 )
		pShaderAPI->SetPixelShaderConstant( 64 + 12 * 4, engLightRegs, nEngLights * 4, true );

	const float cLampInfo[4] = { (float)nOutShadow, flNormalOff, flFilterRad, flShadowStr };
	pShaderAPI->SetPixelShaderConstant( 168, cLampInfo, 1, true );

	// c169..c176: Rain map, lightning, eyePos, fog
	pShaderAPI->SetPixelShaderConstant( 169, fp.matRainMap.Base(), 3, true );
	const float cRainParams[4] = {
		fp.vecRainMapParams.x,
		bRainValid ? 1.0f : 0.0f,
		fp.vecRainMapParams.z,
		fp.bCapturingCubemap ? 1.0f : 0.0f
	};
	pShaderAPI->SetPixelShaderConstant( 172, cRainParams, 1, true );
	pShaderAPI->SetPixelShaderConstant( 173, fp.vecLightning.Base(), 1, true );

	float eyePos[4] = { fp.vecEyePos.x, fp.vecEyePos.y, fp.vecEyePos.z, (float)pShaderAPI->CurrentTime() };
	pShaderAPI->GetWorldSpaceCameraPosition( eyePos );
	pShaderAPI->SetPixelShaderConstant( 174, eyePos, 1, true );

	// Wave 3 shared constants: pack OrigSun + SkyAmbRatio into free c20..c26, and CSMStyle + ValveScales
	// at c175..c176! Leaves c177..c223 (47 contiguous regs!) completely free for FXC's literal pool!
	pShaderAPI->SetPixelShaderConstant( 20, fp.matOrigSunViewProj.Base(), 3, true );
	const float cOrigSunDir[4] = {
		fp.vecOrigSunDir.x,
		fp.vecOrigSunDir.y,
		fp.vecOrigSunDir.z,
		bOrigSunDepthValid ? 1.0f : 0.0f
	};
	pShaderAPI->SetPixelShaderConstant( 23, cOrigSunDir, 1, true );
	pShaderAPI->SetPixelShaderConstant( 24, fp.vecOrigSunColorHDR.Base(), 1, true );
	pShaderAPI->SetPixelShaderConstant( 25, fp.vecOrigSunParams.Base(), 1, true );
	pShaderAPI->SetPixelShaderConstant( 26, fp.vecSkyAmbRatio.Base(), 1, true );

	pShaderAPI->SetPixelShaderConstant( 175, fp.vecCSMStyleParams.Base(), 1, true );
	const float cScaleFlags[4] = {
		pShaderAPI->GetLightMapScaleFactor(),
		flEnvUseHDRScaleA,
		flEnvUseHDRScaleB,
		flEnvIsStock
	};
	pShaderAPI->SetPixelShaderConstant( 176, cScaleFlags, 1, true );
	const float cOrigSkyAmb[4] = {
		fp.vecOrigSkyAmbHDR.x,
		fp.vecOrigSkyAmbHDR.y,
		fp.vecOrigSkyAmbHDR.z,
		(float)nEngLights
	};
	pShaderAPI->SetPixelShaderConstant( 177, cOrigSkyAmb, 1, true );
}

#endif // FPLUS_SHARED_H
