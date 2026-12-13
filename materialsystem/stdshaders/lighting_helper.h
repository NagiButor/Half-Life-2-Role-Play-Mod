#ifndef LIGHTING_HELPER_H
#define LIGHTING_HELPER_H

#include "deferred_includes.h"

extern ConVar r_deferred_shadow_dither_strength;

FORCEINLINE void CommitBaseDeferredConstants_Frustum( IShaderDynamicAPI* pShaderAPI,
	const int iFirstFrustumRegister, const bool bVertexShader = true )
{
	if ( bVertexShader )
		pShaderAPI->SetVertexShaderConstant( iFirstFrustumRegister, GetDeferredExt()->GetFrustumDeltaBase(), 3 );
	else
		pShaderAPI->SetPixelShaderConstant( iFirstFrustumRegister, GetDeferredExt()->GetFrustumDeltaBase(), 3 );
}

FORCEINLINE void CommitBaseDeferredConstants_Origin( IShaderDynamicAPI* pShaderAPI,
	const int iPixelShaderOriginRegister )
{
	pShaderAPI->SetPixelShaderConstant( iPixelShaderOriginRegister, GetDeferredExt()->GetOriginBase() );
}


FORCEINLINE void CommitShadowcastingConstants_Ortho( IShaderDynamicAPI *pShaderAPI, const int index,
	int iForwardRegister, int iSlopeRegister, int iOriginRegister )
{
	// HL2RPM: the rain occlusion map looks straight down with its own origin/depth range
	// (it used the sun cascade 0 data, so its depths were measured along the sun)
	if ( index == DEFERRED_SHADOW_INDEX_RAIN )
	{
		const shadowData_ortho_t &rain = GetDeferredExt()->GetShadowData_Rain();
		const float flDown[4] = { 0.0f, 0.0f, -1.0f, 0.0f };
		pShaderAPI->SetVertexShaderConstant( iForwardRegister, flDown );
		pShaderAPI->SetVertexShaderConstant( iSlopeRegister, rain.vecSlopeSettings.Base() );
		pShaderAPI->SetVertexShaderConstant( iOriginRegister, rain.vecOrigin.Base() );
		return;
	}

	Vector4D fwd = GetDeferredExt()->GetLightData_Global().vecLight;
	fwd.Negate();
	const shadowData_ortho_t &data = GetDeferredExt()->GetShadowData_Ortho( index );

	pShaderAPI->SetVertexShaderConstant( iForwardRegister, fwd.Base() );
	pShaderAPI->SetVertexShaderConstant( iSlopeRegister, data.vecSlopeSettings.Base() );
	pShaderAPI->SetVertexShaderConstant( iOriginRegister, data.vecOrigin.Base() );
}

FORCEINLINE void CommitShadowcastingConstants_Proj( IShaderDynamicAPI *pShaderAPI, const int index,
	int iForwardRegister, int iSlopeRegister, int iOriginRegister )
{
	const shadowData_proj_t &data = GetDeferredExt()->GetShadowData_Proj( index );

	pShaderAPI->SetVertexShaderConstant( iForwardRegister, data.vecForward.Base() );
	pShaderAPI->SetVertexShaderConstant( iSlopeRegister, data.vecSlopeSettings.Base() );
	pShaderAPI->SetVertexShaderConstant( iOriginRegister, data.vecOrigin.Base() );
}

FORCEINLINE void CommitGlobalLightForward( IShaderDynamicAPI *pShaderAPI,
	int iFirstRegister )
{
	const Vector4D& vecLight = GetDeferredExt()->GetLightData_Global().vecLight;
	pShaderAPI->SetPixelShaderConstant( iFirstRegister++, vecLight.Base() );
}

FORCEINLINE void MakeShadowProjectionConstants( float *pFl0, float *pFl1, int resx, int resy )
{
	pFl0[0] = 1.0f / resx;
	pFl0[1] = 1.0f / resy;
	pFl0[2] = 2.0f / resx;
	pFl0[3] = 2.0f / resy;

	pFl1[0] = resx;
	pFl1[1] = resy;
	pFl1[2] = Max( 0.0f, r_deferred_shadow_dither_strength.GetFloat() );
}

FORCEINLINE void CommitShadowProjectionConstants_Ortho_Single( IShaderDynamicAPI *pShaderAPI,
	const int index, int iFirstRegister )
{
	const shadowData_ortho_t &data = GetDeferredExt()->GetShadowData_Ortho( index );
	Vector4D fwd = GetDeferredExt()->GetLightData_Global().vecLight;
	fwd.Negate();

	pShaderAPI->SetPixelShaderConstant( iFirstRegister, data.matWorldToTexture.Base(), 3 );
	iFirstRegister += 3;
	pShaderAPI->SetPixelShaderConstant( iFirstRegister++, data.vecUVTransform.Base() );
	pShaderAPI->SetPixelShaderConstant( iFirstRegister++, data.vecSlopeSettings.Base() );
	pShaderAPI->SetPixelShaderConstant( iFirstRegister++, data.vecOrigin.Base() );
	pShaderAPI->SetPixelShaderConstant( iFirstRegister, fwd.Base() );
}

FORCEINLINE void CommitShadowProjectionConstants_Ortho_Composite( IShaderDynamicAPI *pShaderAPI,
	const int numCascades, int iFirstRegister )
{
	const int iMatBase = iFirstRegister;
	const int iUVBase = iMatBase + numCascades * 3;
	const int iSlopeBase = iUVBase + numCascades;
	const int iFilterABase = iSlopeBase + numCascades;
	const int iFilterBBase = iFilterABase + numCascades;

	for ( int i = 0; i < numCascades; i++ )
	{
		const shadowData_ortho_t &data = GetDeferredExt()->GetShadowData_Ortho( i );

		pShaderAPI->SetPixelShaderConstant( iMatBase + i * 3, data.matWorldToTexture.Base(), 3 );
		pShaderAPI->SetPixelShaderConstant( iUVBase + i, data.vecUVTransform.Base() );
		pShaderAPI->SetPixelShaderConstant( iSlopeBase + i, data.vecSlopeSettings.Base() );

		float fl_0[4] = { 0, 0, 0, 0 };
		float fl_1[4] = { 0, 0, 0, 0 };
		MakeShadowProjectionConstants( fl_0, fl_1, data.iRes_x, data.iRes_y );
		pShaderAPI->SetPixelShaderConstant( iFilterABase + i, fl_0 );
		pShaderAPI->SetPixelShaderConstant( iFilterBBase + i, fl_1 );
	}
}

FORCEINLINE void CommitShadowProjectionConstants_DPSM( IShaderDynamicAPI *pShaderAPI,
	int iFirstRegister )
{
	const shadowData_general_t& data = GetDeferredExt()->GetShadowData_General();

	float fl_0[4] = { 0, 0, 0, 0 };
	float fl_1[4] = { 0, 0, 0, 0 };

	MakeShadowProjectionConstants( fl_0, fl_1, data.iDPSM_Res_x, data.iDPSM_Res_y );

	pShaderAPI->SetPixelShaderConstant( iFirstRegister++, fl_0 );
	pShaderAPI->SetPixelShaderConstant( iFirstRegister, fl_1 );
}

FORCEINLINE void CommitShadowProjectionConstants_Proj( IShaderDynamicAPI *pShaderAPI,
	int iFirstRegister )
{
	const shadowData_general_t& data = GetDeferredExt()->GetShadowData_General();

	float fl_0[4] = { 0, 0, 0, 0 };
	float fl_1[4] = { 0, 0, 0, 0 };

	MakeShadowProjectionConstants( fl_0, fl_1, data.iPROJ_Res, data.iPROJ_Res );

	pShaderAPI->SetPixelShaderConstant( iFirstRegister++, fl_0 );
	pShaderAPI->SetPixelShaderConstant( iFirstRegister, fl_1 );
}

FORCEINLINE void CommitViewVertexShader( IShaderDynamicAPI *pShaderAPI,
	int iRegView )
{
	VMatrix v;
	v.Identity();
	pShaderAPI->GetMatrix( MATERIAL_VIEW, v.Base() );
	pShaderAPI->SetVertexShaderConstant( iRegView, v.Transpose().Base(), 3 );
}

FORCEINLINE Vector4D MakeHalfAmbient( const Vector4D& ambient_low, const Vector4D& ambient_high )
{
	Vector4D lowDelta( ambient_low );
	lowDelta -= ambient_high;
	lowDelta *= 0.5f;
	Vector4D result( ambient_high );
	result += lowDelta;
	for (int i = 0; i < 3; i++)
		result[i] = Max(0.f, result[i]);
	return result;
}

FORCEINLINE void CommitFullScreenTexel( IShaderDynamicAPI *pShaderAPI,
	int iConstantRegister, float flScale = 1.0f )
{
	int w = 1, t = 1;
	ShaderViewport_t vp;
	if ( pShaderAPI->GetViewports( &vp, 1 ) > 0 && vp.m_nWidth > 0 && vp.m_nHeight > 0 )
	{
		w = vp.m_nWidth;
		t = vp.m_nHeight;
	}
	else
	{
		pShaderAPI->GetBackBufferDimensions( w, t );
	}
	float fl4[4] = { flScale / Max( w, 1 ), flScale / Max( t, 1 ), 0, 0 };
	pShaderAPI->SetPixelShaderConstant( iConstantRegister, fl4 );
}

FORCEINLINE void CommitHalfScreenTexel( IShaderDynamicAPI *pShaderAPI,
	int iConstantRegister, float flScale = 1.0f )
{
	CommitFullScreenTexel( pShaderAPI, iConstantRegister, flScale * 0.5f );
}

#endif
