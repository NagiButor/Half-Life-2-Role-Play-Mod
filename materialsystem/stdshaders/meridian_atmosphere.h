#ifndef MERIDIAN_ATMOSPHERE_H
#define MERIDIAN_ATMOSPHERE_H

static FORCEINLINE float WPClamp01( float x )
{
	return ( x < 0.0f ) ? 0.0f : ( ( x > 1.0f ) ? 1.0f : x );
}

static FORCEINLINE float WPSmooth01( float x )
{
	x = WPClamp01( x );
	return x * x * ( 3.0f - 2.0f * x );
}

static FORCEINLINE float WPRemap01( float x, float a, float b )
{
	return WPClamp01( ( x - a ) / ( b - a ) );
}

// WEATHER_POST uses c2..c37. Surface shaders bind the same values above
// their material constants. Rain-map setup and sampler bindings stay local.
static void SetMeridianAtmosphere( IShaderDynamicAPI *pShaderAPI, int offset, bool bSkyView, bool bAO )
{
	// The weather pass runs once per view. Late sprites and cables share
	// the high register bank, so let the DX9 state cache skip repeats.
	const bool force = ( offset == 0 );
	const weatherData_t &w = GetDeferredExt()->GetWeatherData();
	const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
	const ssaoData_t &ao = GetDeferredExt()->GetSSAOData();
	const giData_t &gi = GetDeferredExt()->GetGIData();

	const float flAerialDensity = Max( w.vecSkyHorizon.w, 0.0f );
	const float flFogSkyColor = WPClamp01( w.vecSkyLight.w );
	const float flCamSky = WPClamp01( gi.vecParams2.x );

	const float flOvercast = WPSmooth01( WPRemap01( WPClamp01( w.vecCloudParams0.x ), 0.65f, 0.96f ) );
	const float flOvercastDim = 1.0f - flOvercast * WPClamp01( w.vecCloudParams0.w ) * 0.42f;
	const float flOpenSky = WPClamp01( ( 1.0f - flOvercast * 0.82f ) * ( flFogSkyColor / 0.85f ) );

	float c4[4] = { w.vecSkyZenith.x, w.vecSkyZenith.y, w.vecSkyZenith.z, flFogSkyColor };
	float c5[4] = { w.vecSkyHorizon.x, w.vecSkyHorizon.y, w.vecSkyHorizon.z, flOvercastDim };
	pShaderAPI->SetPixelShaderConstant( offset + 2, w.vecFogParams.Base(), 1, force );
	pShaderAPI->SetPixelShaderConstant( offset + 3, w.vecFogColor.Base(), 1, force );
	pShaderAPI->SetPixelShaderConstant( offset + 4, c4, 1, force );
	pShaderAPI->SetPixelShaderConstant( offset + 5, c5, 1, force );
	// Use pre-lightning sky light dir/diff so thunderstorm bolts never flash aerial Mie glow!
	pShaderAPI->SetPixelShaderConstant( offset + 6, w.bEnabled ? w.vecSkyLightDir.Base() : light.vecLight.Base(), 1, force );
	pShaderAPI->SetPixelShaderConstant( offset + 7, w.bEnabled ? w.vecSkyLightDiff.Base() : light.diff.Base(), 1, force );

	const bool bFogOn = ( w.vecFogParams.x > 0.0f ) || ( flAerialDensity > 0.0f );
	// Night factor lives in w.vecMoonDir.w (NOT w.vecSunColor.w!)
	const float flNightFactor = w.bEnabled ? WPClamp01( w.vecMoonDir.w ) : 0.0f;
	float flFlags[4] = { bFogOn ? 1.0f : 0.0f, 0.0f, flNightFactor, w.vecDebug.x };
	pShaderAPI->SetPixelShaderConstant( offset + 12, flFlags, 1, force );

	static ConVarRef r_weather_fog_aerial_start( "r_weather_fog_aerial_start" );
	static ConVarRef r_weather_fog_aerial_falloff( "r_weather_fog_aerial_falloff" );
	static ConVarRef r_weather_fog_aerial_indoor( "r_weather_fog_aerial_indoor" );
	static ConVarRef r_deferred_reflections_sky_exposure( "r_deferred_reflections_sky_exposure" );

	const float flAerialStart = r_weather_fog_aerial_start.IsValid() ? Max( r_weather_fog_aerial_start.GetFloat(), 0.0f ) : 650.0f;
	const float flAerialFalloff = r_weather_fog_aerial_falloff.IsValid() ? Max( r_weather_fog_aerial_falloff.GetFloat(), 0.0f ) : 0.14f;
	const float flIndoorFloor = r_weather_fog_aerial_indoor.IsValid() ? WPClamp01( r_weather_fog_aerial_indoor.GetFloat() ) : 0.0f;
	const float flSkyExposure = r_deferred_reflections_sky_exposure.IsValid() ? Max( r_deferred_reflections_sky_exposure.GetFloat(), 0.0f ) : 20.0f;

	float c18[4] = { flAerialDensity, flAerialFalloff, flAerialStart, 1.0f / 1500.0f };
	pShaderAPI->SetPixelShaderConstant( offset + 18, c18, 1, force );

	const float flSkyLutWeight = bSkyView ? ( 0.55f + flOpenSky * 0.45f ) : 0.0f;
	float c19[4] = { flCamSky, bAO ? ao.vecApply.w : 0.0f, flSkyLutWeight, flIndoorFloor };
	pShaderAPI->SetPixelShaderConstant( offset + 19, c19, 1, force );

	// c13: Precomputed height-fog exponential & blend factors (saves exp2 + 2x smoothstep per pixel!)
	const float *pOrigin = GetDeferredExt()->GetOriginBase();
	const float flFogD0 = w.vecFogParams.x * 0.001f;
	const float flFogK = Max( w.vecFogParams.y * 0.001f, 1e-6f );
	const float flCamH = pOrigin[2] - w.vecFogParams.z;
	const float flFogBaseDensity = flFogD0 * expf( clamp( -flFogK * flCamH, -24.0f, 12.0f ) );
	const float flNearFogBlend = WPSmooth01( WPRemap01( w.vecFogParams.x, 0.20f, 0.70f ) );
	const float flIndoorHeavyFog = WPSmooth01( WPRemap01( w.vecFogParams.x, 0.35f, 0.90f ) ) * 0.06f;
	float c13[4] = { flFogBaseDensity, flNearFogBlend, flIndoorHeavyFog, flOvercastDim * flSkyExposure };
	pShaderAPI->SetPixelShaderConstant( offset + 13, c13, 1, force );

	// Precompute frame-invariant procedural sky horizon terms matching skyatmo_proc.cpp (c20..c27, strictly below c28..c31)
	Vector vecLightDir = w.bEnabled ? w.vecSkyLightDir.AsVector3D() : light.vecLight.AsVector3D();
	if ( vecLightDir.LengthSqr() > 1e-8f )
		vecLightDir.NormalizeInPlace();
	else
		vecLightDir.Init( 0.0f, 0.0f, 1.0f );

	Vector vecSunDir = w.bEnabled ? w.vecSunDir.AsVector3D() : vecLightDir;
	if ( vecSunDir.LengthSqr() > 1e-8f )
		vecSunDir.NormalizeInPlace();
	else
		vecSunDir = vecLightDir;

	float lightHX = vecLightDir.x;
	float lightHY = vecLightDir.y;
	const float flLightHLen = sqrtf( lightHX * lightHX + lightHY * lightHY );
	if ( flLightHLen > 1e-4f )
	{
		lightHX /= flLightHLen;
		lightHY /= flLightHLen;
	}
	else
	{
		lightHX = 1.0f;
		lightHY = 0.0f;
	}

	float sunHX = vecSunDir.x + 0.0001f;
	float sunHY = vecSunDir.y;
	const float flSunHLen = sqrtf( sunHX * sunHX + sunHY * sunHY );
	if ( flSunHLen > 1e-6f )
	{
		sunHX /= flSunHLen;
		sunHY /= flSunHLen;
	}
	else
	{
		sunHX = 1.0f;
		sunHY = 0.0f;
	}

	float c20[4] = { lightHX, lightHY, flSkyExposure, bSkyView ? 1.0f : 0.0f };
	pShaderAPI->SetPixelShaderConstant( offset + 20, c20, 1, force );

	const float flSunAltDeg = RAD2DEG( asinf( clamp( vecSunDir.z, -1.0f, 1.0f ) ) );
	const float flNightVis = WPSmooth01( WPRemap01( -flSunAltDeg, 2.0f, 18.0f ) );
	const float flAmbientFactor = 0.012f + flNightVis * ( 0.00035f - 0.012f );

	const float flGolden = WPSmooth01( 1.0f - WPRemap01( flSunAltDeg, 1.0f, 10.0f ) )
		* WPSmooth01( WPRemap01( flSunAltDeg, -2.0f, 1.0f ) );
	const float flCivil = WPSmooth01( WPRemap01( flSunAltDeg, -7.0f, -2.0f ) )
		* ( 1.0f - WPSmooth01( WPRemap01( flSunAltDeg, 0.0f, 4.0f ) ) );
	const float flNautical = WPSmooth01( WPRemap01( flSunAltDeg, -8.0f, -3.0f ) )
		* ( 1.0f - WPSmooth01( WPRemap01( flSunAltDeg, -2.0f, 1.0f ) ) );
	const float flBlueHour = WPSmooth01( WPRemap01( -flSunAltDeg, 2.0f, 7.0f ) );
	const float flNight = WPSmooth01( WPRemap01( -flSunAltDeg, 8.0f, 12.0f ) );
	const float flSunriseBias = ( vecSunDir.y >= 0.0f ) ? 1.0f : 0.0f;

	const float flBlueT = WPClamp01( flBlueHour * 0.65f );
	const float flNightT = WPClamp01( flNight * 0.45f );
	const float bColR = 0.60f + flSunriseBias * ( 0.52f - 0.60f );
	const float bColG = 0.78f + flSunriseBias * ( 0.72f - 0.78f );
	const float bColB = 1.35f + flSunriseBias * ( 1.28f - 1.35f );
	float c21[4] = {
		( ( 1.0f - flBlueT ) + flBlueT * bColR ) * ( ( 1.0f - flNightT ) + flNightT * 0.25f ),
		( ( 1.0f - flBlueT ) + flBlueT * bColG ) * ( ( 1.0f - flNightT ) + flNightT * 0.34f ),
		( ( 1.0f - flBlueT ) + flBlueT * bColB ) * ( ( 1.0f - flNightT ) + flNightT * 0.42f ),
		WPClamp01( w.vecAtmoParams.y )
	};
	pShaderAPI->SetPixelShaderConstant( offset + 21, c21, 1, force );

	const Vector4D vecHalfAmb = MakeHalfAmbient( light.ambl, light.ambh );
	float c22[4] = {
		Max( 0.0f, vecHalfAmb.x ) * flAmbientFactor,
		Max( 0.0f, vecHalfAmb.y ) * flAmbientFactor,
		Max( 0.0f, vecHalfAmb.z ) * flAmbientFactor,
		w.vecAtmoParams.z
	};
	pShaderAPI->SetPixelShaderConstant( offset + 22, c22, 1, force );

	const bool bTwilightGlow = ( flGolden + flCivil + flNautical ) > 1e-4f;
	const float flAerosol = 1.15f; // matches $aerosol in sky_proc_atmo_01*.vmt
	const Vector4D &srcDiff = w.bEnabled ? w.vecSkyLightDiff : light.diff;
	const Vector vecLightCol( Max( srcDiff.x, 0.0f ), Max( srcDiff.y, 0.0f ), Max( srcDiff.z, 0.0f ) );

	const Vector vecGoldenTint(
		1.00f,
		0.76f + flSunriseBias * ( 0.88f - 0.76f ),
		0.40f + flSunriseBias * ( 0.58f - 0.40f ) );
	const Vector vecGoldenCol = vecGoldenTint * vecLightCol * ( flGolden * flAerosol );

	const Vector vecCivilTint(
		1.00f,
		0.42f + flSunriseBias * ( 0.65f - 0.42f ),
		0.18f + flSunriseBias * ( 0.40f - 0.18f ) );
	const Vector vecCivilWide = vecCivilTint * ( flCivil * flAerosol * 0.020f );
	const Vector vecCivilCol = vecCivilTint * vecLightCol * ( flCivil * flAerosol );
	const Vector vecVenusTint( 0.95f, 0.52f, 0.92f );

	// Exact same un-scaled twilight components as skyatmo_proc.cpp (evaluated per-pixel at elev)
	float c23[4] = {
		vecGoldenCol.x * 0.025f + vecCivilWide.x,
		vecGoldenCol.y * 0.025f + vecCivilWide.y,
		vecGoldenCol.z * 0.025f + vecCivilWide.z,
		bTwilightGlow ? 1.0f : 0.0f
	};
	pShaderAPI->SetPixelShaderConstant( offset + 23, c23, 1, force );

	float c24[4] = {
		vecGoldenCol.x * 0.100f,
		vecGoldenCol.y * 0.100f,
		vecGoldenCol.z * 0.100f,
		sunHX
	};
	pShaderAPI->SetPixelShaderConstant( offset + 24, c24, 1, force );

	float c25[4] = {
		vecCivilCol.x * 0.020f + vecVenusTint.x * ( flNautical * 0.002f ),
		vecCivilCol.y * 0.020f + vecVenusTint.y * ( flNautical * 0.002f ),
		vecCivilCol.z * 0.020f + vecVenusTint.z * ( flNautical * 0.002f ),
		sunHY
	};
	pShaderAPI->SetPixelShaderConstant( offset + 25, c25, 1, force );

	const float flHazeK = WPClamp01( ( w.vecAtmoParams.x - 1.0f ) * 0.25f + flAerialDensity * 1.4f );
	float c26[4] = {
		vecCivilCol.x * 0.250f,
		vecCivilCol.y * 0.250f,
		vecCivilCol.z * 0.250f,
		flHazeK
	};
	pShaderAPI->SetPixelShaderConstant( offset + 26, c26, 1, force );

	float c27[4] = {
		vecVenusTint.x * ( flNautical * 0.030f ),
		vecVenusTint.y * ( flNautical * 0.030f ),
		vecVenusTint.z * ( flNautical * 0.030f ),
		( GetDeferredExt()->IsHDRSceneActive() && !GetDeferredExt()->IsReflectionView() ) ? 1.0f : 0.0f
	};
	pShaderAPI->SetPixelShaderConstant( offset + 27, c27, 1, force );
	pShaderAPI->SetPixelShaderConstant( offset + 33, w.vecPanorama.Base(), 1, force );
	pShaderAPI->SetPixelShaderConstant( offset + 34, w.vecMapFog[0].Base(), 4, force );
}

#endif
