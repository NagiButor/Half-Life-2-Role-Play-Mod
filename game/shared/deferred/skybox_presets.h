//========= HL2RPM ============================================================//
//
// Purpose: Header-only catalog mapping all 44 stock HL2 / EP1 / EP2 / Lost Coast
//          skyboxes (strip trailing "_hdr") to 36 measured 1:1 dynamic sky
//          profiles (32 outdoor palettes + 4 flat static interior skies).
//
//          Generated from measured VPK LDR/HDR skybox data (skybox_catalog.json).
//          Sky tints and 3-way color-grade triplets are unit-luminance balanced
//          (identity 1,1,1) to avoid double-darkening or global brightness lift.
//          Explicit flFogDensity / flHaze / flVolumetricDensity keep outdoor
//          non-rain skies crisp instead of inheriting thick coastal/amber fog.
//
//=============================================================================//

#ifndef SKYBOX_PRESETS_H
#define SKYBOX_PRESETS_H
#pragma once

#include "weather/weather_shared.h"
#include "tier1/strtools.h"

#define SKYPROFILE_NONE  0
#define SKYPROFILE_COUNT 37		// 0 = none (custom / procedural sky), 1..36 = archetypes
#define SKYPROFILE_BITS  6		// fits 0..63 cleanly with zero DataTable clamping

enum SkyProfileFlags_e
{
	SKYPROF_NONE             = 0,
	SKYPROF_STATIC_INTERIOR  = ( 1 << 0 ),	// keep static stock skybox (caves, citadel interior, sky_fog)
	SKYPROF_MOONLIT_NIGHT    = ( 1 << 1 ),	// night skybox with moonlit overcast arc (Ravenholm, Borealis)
	SKYPROF_INVERTED_HORIZON = ( 1 << 2 ),	// brighter zenith than moody slate horizon (EP2 outlands)
	SKYPROF_EP1_ZENITH_RED   = ( 1 << 3 ),	// EP1 dark storm overhead Citadel core glow
	SKYPROF_EP1_ZENITH_WHITE = ( 1 << 4 ),	// EP1 bright amber-smog overhead Citadel breach glow
	SKYPROF_USE_SUN_DIR      = ( 1 << 5 ),	// sharp HDR sun/moon hotspot (peak/median >= 8x)
	SKYPROF_STRONG_GODRAYS   = ( 1 << 6 ),	// dramatic broken shafts (day03_05, ep2_05)
	SKYPROF_ASH_ATMO         = ( 1 << 7 ),	// volcanic/Citadel ash tint atmosphere
};

struct SkyProfile_t
{
	const char *pszName;
	const char *pszCanonicalSky;
	int iBaseWeatherPreset;
	unsigned int uFlags;

	// Time-of-day & HDR peak sun direction (Source world yaw toward peak: 0=+X, 90=+Y)
	float flStartHour;
	float flSunElevDeg;
	float flSunYawDeg;

	// Cloud & crisp atmosphere shaping matching the stock plate
	float flCloudCoverage;
	float flCloudDensity;
	float flCloudType;
	float flCloudBase;
	float flCloudThickness;
	float flCloudDarkness;
	float flCirrus;
	float flAltocumulus;
	float flHaze;
	float flFogDensity;			// explicit height-fog extinction / 1000u (never inherits 0.26 coastal soup)
	float flVolumetricDensity;	// controlled crepuscular shaft strength
	float flMinSunIntensity;	// floor on direct sun strength so outdoor overcast stays sculpted
	float flSkyDesaturation;
	float flSkyBrightness;

	// Luminance-normalized linear chromatic tints (default identity = 1,1,1)
	float flZenithTint[3];		// sky zenith multiplier
	float flZenithGlow;			// vecSkyZenithTint.w: EP1 overhead Citadel radial glow (0..1)
	float flHorizonTint[3];		// sky horizon multiplier
	float flHorizonDarken;		// vecSkyHorizonTint.w: EP2 inverted horizon darkening (0..1)
	float flCloudLitTint[3];	// sunlit cloud billow multiplier
	float flCloudSculpt;		// vecCloudLitTint.w: cloud contrast/sculpt boost (0..1)
	float flCloudDarkTint[3];	// shaded cloud underside multiplier
	float flFogTint[3];			// aerial/horizon fog chromatic multiplier

	// Fused 3-way color grading base (unit-luminance balanced; matches hl2rpm_postfx c14/c15/c16)
	float flGradeContrast;		// linear pivot contrast (1.03..1.08; 1 = identity)
	float flGradeVibrance;		// selective vibrance (-0.08..+0.10; 0 = identity)
	float flGradeShadowLift;	// shadow lift <= 0.0 (never positive milky grey haze)
	float flGradeShadow[3];		// shadow tint RGB (unit luminance)
	float flGradeMid[3];		// midtone tint RGB (unit luminance)
	float flGradeHigh[3];		// highlight tint RGB (unit luminance)
};

static const SkyProfile_t s_SkyProfiles[SKYPROFILE_COUNT] =
{
	// [0] Identity / no stock skybox override (sky_proc_atmo_01 or custom map)
	{ "none", "", WEATHER_FAIR, SKYPROF_NONE,
		12.0f, 45.0f, 90.0f,
		0.34f, 1.18f, 0.86f, 1350.0f, 1850.0f, 0.04f, 0.30f, 0.12f, 0.82f, 0.005f, 0.34f, 0.95f, 0.00f, 1.00f,
		{ 1.0f, 1.0f, 1.0f }, 0.0f, { 1.0f, 1.0f, 1.0f }, 0.0f,
		{ 1.0f, 1.0f, 1.0f }, 0.0f, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f },
		1.0f, 0.0f, 0.0f, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
	// [1] [HL2] sky_borealis01 (Z=#162829 H=#051213 CB=#112024 CS=#040A0F)
	{ "hl2_borealis_night", "sky_borealis01", WEATHER_OVERCAST_HEAVY, SKYPROF_MOONLIT_NIGHT,
		1.0f, 17.2f, 3.1f,
		0.88f, 1.60f, 0.56f, 1000.0f, 2100.0f, 0.82f, 0.12f, 0.10f, 0.78f, 0.020f, 0.22f, 0.18f, 0.22f, 0.42f,
		{ 0.501f, 1.130f, 1.178f }, 0.00f, { 0.380f, 1.159f, 1.246f }, 0.433f,
		{ 0.506f, 1.113f, 1.334f }, 0.095f, { 0.506f, 1.084f, 1.624f }, { 0.436f, 1.145f, 1.224f },
		1.076f, -0.054f, -0.0066f, { 0.925f, 1.019f, 1.032f }, { 0.939f, 1.017f, 1.011f }, { 0.929f, 1.024f, 0.976f } },
	// [2] [HL2] sky_day01_01 (Z=#80848B H=#B4B5AB CB=#D6D6C7 CS=#60656C)
	{ "hl2_c17_morning", "sky_day01_01", WEATHER_OVERCAST_C17, SKYPROF_USE_SUN_DIR,
		9.2f, 24.7f, 344.3f,
		0.86f, 1.24f, 0.30f, 1300.0f, 1550.0f, 0.28f, 0.18f, 0.25f, 0.90f, 0.018f, 0.32f, 0.38f, 0.58f, 0.94f,
		{ 0.948f, 1.004f, 1.110f }, 0.00f, { 0.999f, 1.010f, 0.904f }, 0.000f,
		{ 1.010f, 1.010f, 0.876f }, 0.296f, { 0.920f, 1.009f, 1.145f }, { 0.999f, 1.009f, 0.913f },
		1.045f, -0.042f, -0.0035f, { 0.988f, 1.001f, 1.021f }, { 0.995f, 1.001f, 1.006f }, { 1.007f, 1.001f, 0.966f } },
	// [3] [HL2] sky_day01_04 (Z=#8F9CAD H=#DCDBCE CB=#DDDED5 CS=#818895)
	{ "hl2_canals_hazy_day", "sky_day01_04", WEATHER_OVERCAST_C17, SKYPROF_USE_SUN_DIR,
		10.5f, 30.1f, 344.7f,
		0.72f, 1.06f, 0.26f, 1500.0f, 1400.0f, 0.14f, 0.45f, 0.35f, 0.98f, 0.018f, 0.34f, 0.46f, 0.42f, 1.00f,
		{ 0.861f, 1.017f, 1.247f }, 0.00f, { 1.015f, 1.006f, 0.892f }, 0.000f,
		{ 0.999f, 1.008f, 0.929f }, 0.203f, { 0.910f, 1.006f, 1.202f }, { 1.014f, 1.006f, 0.902f },
		1.041f, -0.036f, -0.0031f, { 0.993f, 1.000f, 1.026f }, { 0.995f, 1.001f, 1.006f }, { 1.006f, 1.000f, 0.977f } },
	// [4] [HL2] sky_day01_05 (Z=#8298A5 H=#DCDAC5 CB=#E0DDC8 CS=#798284)
	{ "hl2_canals_warm_break", "sky_day01_05", WEATHER_PARTLY_CLOUDY, SKYPROF_USE_SUN_DIR,
		14.5f, 22.0f, 110.2f,
		0.68f, 1.15f, 0.45f, 1400.0f, 1650.0f, 0.18f, 0.35f, 0.30f, 1.02f, 0.016f, 0.38f, 0.72f, 0.34f, 1.02f,
		{ 0.776f, 1.044f, 1.227f }, 0.00f, { 1.028f, 1.009f, 0.828f }, 0.000f,
		{ 1.034f, 1.007f, 0.829f }, 0.285f, { 0.896f, 1.025f, 1.056f }, { 1.025f, 1.008f, 0.844f },
		1.049f, -0.024f, -0.0039f, { 0.984f, 1.003f, 1.016f }, { 1.001f, 1.001f, 0.990f }, { 1.013f, 1.002f, 0.943f } },
	// [5] [HL2] sky_day01_06 (Z=#78818A H=#DFCF9E CB=#A79983 CS=#797168)
	{ "hl2_canals_golden", "sky_day01_06", WEATHER_OVERCAST_AMBER, SKYPROF_USE_SUN_DIR,
		16.9f, 9.7f, 124.0f,
		0.78f, 1.22f, 0.32f, 1350.0f, 1550.0f, 0.28f, 0.30f, 0.30f, 1.22f, 0.022f, 0.42f, 0.66f, 0.28f, 0.94f,
		{ 0.888f, 1.017f, 1.159f }, 0.00f, { 1.154f, 0.995f, 0.599f }, 0.000f,
		{ 1.162f, 0.979f, 0.732f }, 0.182f, { 1.117f, 0.981f, 0.842f }, { 1.130f, 0.995f, 0.667f },
		1.053f, -0.020f, -0.0043f, { 0.998f, 0.998f, 1.024f }, { 1.015f, 0.998f, 0.976f }, { 1.044f, 0.997f, 0.899f } },
	// [6] [HL2] sky_day01_07 (Z=#737786 H=#C5966B CB=#897776 CS=#706062)
	{ "hl2_canals_sunset", "sky_day01_07", WEATHER_OVERCAST_AMBER, SKYPROF_USE_SUN_DIR,
		17.4f, 8.9f, 108.1f,
		0.80f, 1.28f, 0.36f, 1300.0f, 1650.0f, 0.36f, 0.25f, 0.28f, 1.32f, 0.024f, 0.46f, 0.64f, 0.18f, 0.88f,
		{ 0.933f, 0.995f, 1.250f }, 0.00f, { 1.534f, 0.892f, 0.492f }, 0.000f,
		{ 1.231f, 0.939f, 0.924f }, 0.061f, { 1.243f, 0.931f, 0.966f }, { 1.337f, 0.939f, 0.608f },
		1.060f, 0.060f, -0.0050f, { 1.007f, 0.994f, 1.040f }, { 1.032f, 0.993f, 0.976f }, { 1.097f, 0.981f, 0.899f } },
	// [7] [HL2] sky_day01_08 (Z=#504E60 H=#604E45 CB=#725755 CS=#544147)
	{ "hl2_bme_dusk", "sky_day01_08", WEATHER_OVERCAST_BROKEN, SKYPROF_USE_SUN_DIR,
		17.8f, 4.7f, 106.9f,
		0.86f, 1.42f, 0.44f, 1180.0f, 1850.0f, 0.56f, 0.15f, 0.20f, 1.24f, 0.026f, 0.46f, 0.58f, 0.18f, 0.68f,
		{ 1.002f, 0.958f, 1.407f }, 0.00f, { 1.351f, 0.921f, 0.746f }, 0.000f,
		{ 1.460f, 0.879f, 0.843f }, 0.087f, { 1.395f, 0.880f, 1.025f }, { 1.529f, 0.879f, 0.645f },
		1.068f, 0.050f, -0.0058f, { 1.011f, 0.991f, 1.058f }, { 1.035f, 0.990f, 0.990f }, { 1.123f, 0.973f, 0.903f } },
	// [8] [HL2] sky_day01_09 (Z=#2B3B46 H=#13222F CB=#2E404B CS=#1F303B)
	{ "hl2_ravenholm_night", "sky_day01_09", WEATHER_STRATOCUMULUS, SKYPROF_MOONLIT_NIGHT | SKYPROF_USE_SUN_DIR,
		23.0f, 23.7f, 176.3f,
		0.82f, 1.48f, 0.52f, 1100.0f, 1900.0f, 0.68f, 0.10f, 0.15f, 0.84f, 0.022f, 0.26f, 0.45f, 0.30f, 0.62f,
		{ 0.642f, 1.062f, 1.439f }, 0.00f, { 0.511f, 1.081f, 1.641f }, 0.328f,
		{ 0.625f, 1.069f, 1.422f }, 0.074f, { 0.563f, 1.076f, 1.532f }, { 0.794f, 1.020f, 1.404f },
		1.076f, -0.067f, -0.0066f, { 0.944f, 1.010f, 1.064f }, { 0.958f, 1.008f, 1.047f }, { 0.950f, 1.010f, 1.046f } },
	// [9] [HL2] sky_day02_01 (Z=#7686A7 H=#C0CFDB CB=#AEBBCB CS=#7181A2)
	{ "hl2_coast_dawn", "sky_day02_01", WEATHER_HIGHCLOUDS, SKYPROF_USE_SUN_DIR,
		6.4f, 2.8f, 296.2f,
		0.42f, 0.96f, 0.22f, 1800.0f, 1100.0f, 0.06f, 0.68f, 0.36f, 0.86f, 0.015f, 0.34f, 0.78f, 0.26f, 0.96f,
		{ 0.793f, 1.005f, 1.555f }, 0.00f, { 0.881f, 1.021f, 1.143f }, 0.000f,
		{ 0.883f, 1.015f, 1.196f }, 0.132f, { 0.786f, 1.005f, 1.577f }, { 0.892f, 1.019f, 1.130f },
		1.041f, -0.020f, -0.0031f, { 0.982f, 1.001f, 1.041f }, { 0.985f, 1.002f, 1.024f }, { 0.995f, 1.000f, 1.012f } },
	// [10] [HL2] sky_day02_02 (Z=#94A2BB H=#DCE4E8 CB=#DAE1E5 CS=#8E9BB3)
	{ "hl2_coast_morning", "sky_day02_02", WEATHER_HIGHCLOUDS, SKYPROF_NONE,
		8.8f, 24.1f, 235.9f,
		0.58f, 1.02f, 0.28f, 1650.0f, 1250.0f, 0.08f, 0.55f, 0.32f, 0.94f, 0.018f, 0.36f, 0.76f, 0.34f, 1.02f,
		{ 0.849f, 1.010f, 1.344f }, 0.00f, { 0.943f, 1.012f, 1.048f }, 0.000f,
		{ 0.949f, 1.010f, 1.047f }, 0.168f, { 0.854f, 1.009f, 1.343f }, { 0.955f, 1.017f, 0.966f },
		1.038f, -0.030f, -0.0028f, { 0.987f, 1.000f, 1.033f }, { 0.995f, 1.000f, 1.011f }, { 0.995f, 1.001f, 1.001f } },
	// [11] [HL2] sky_day02_03 (Z=#A2B1C0 H=#CBD5D9 CB=#D5DFDF CS=#9EAEBD)
	{ "hl2_coast_hazy_blue", "sky_day02_03", WEATHER_OVERCAST_C17, SKYPROF_NONE,
		10.2f, 39.0f, 268.0f,
		0.74f, 1.05f, 0.22f, 1550.0f, 1300.0f, 0.10f, 0.42f, 0.30f, 1.08f, 0.022f, 0.36f, 0.52f, 0.42f, 1.04f,
		{ 0.861f, 1.021f, 1.200f }, 0.00f, { 0.925f, 1.017f, 1.055f }, 0.000f,
		{ 0.930f, 1.019f, 1.019f }, 0.100f, { 0.850f, 1.024f, 1.207f }, { 0.937f, 1.016f, 1.027f },
		1.038f, -0.042f, -0.0028f, { 0.983f, 1.003f, 1.022f }, { 0.995f, 1.000f, 1.011f }, { 0.991f, 1.003f, 0.997f } },
	// [12] [HL2] sky_day02_04 (Z=#BAC9D0 H=#C3CDD0 CB=#D7DFDF CS=#B1BFC8)
	{ "hl2_coast_bright_haze", "sky_day02_04", WEATHER_OVERCAST_C17, SKYPROF_NONE,
		11.8f, 49.8f, 129.8f,
		0.92f, 1.02f, 0.14f, 1450.0f, 1200.0f, 0.08f, 0.20f, 0.15f, 1.30f, 0.032f, 0.36f, 0.38f, 0.64f, 1.08f,
		{ 0.881f, 1.025f, 1.098f }, 0.00f, { 0.923f, 1.018f, 1.048f }, 0.000f,
		{ 0.944f, 1.015f, 1.015f }, 0.035f, { 0.882f, 1.023f, 1.121f }, { 0.922f, 1.020f, 1.032f },
		1.030f, -0.060f, -0.0020f, { 0.989f, 1.002f, 1.015f }, { 0.991f, 1.002f, 1.002f }, { 0.991f, 1.003f, 1.003f } },
	// [13] [HL2] sky_day02_05 (Z=#C8D8E1 H=#C0CDD6 CB=#EBF3F1 CS=#BDCCD6)
	{ "hl2_coast_white_fog", "sky_day02_05", WEATHER_OVERCAST, SKYPROF_NONE,
		12.2f, 31.9f, 354.3f,
		0.96f, 1.00f, 0.12f, 1200.0f, 1150.0f, 0.04f, 0.10f, 0.10f, 1.48f, 0.044f, 0.34f, 0.26f, 0.72f, 1.12f,
		{ 0.881f, 1.024f, 1.111f }, 0.00f, { 0.897f, 1.020f, 1.111f }, 0.036f,
		{ 0.950f, 1.015f, 0.998f }, 0.050f, { 0.881f, 1.023f, 1.125f }, { 0.916f, 1.016f, 1.087f },
		1.030f, -0.067f, -0.0020f, { 0.989f, 1.002f, 1.015f }, { 0.995f, 1.001f, 1.006f }, { 0.995f, 1.001f, 1.001f } },
	// [14] [HL2] sky_day02_06 (Z=#A2B6C0 H=#AFBDC0 CB=#B8C6CB CS=#A0B1BB)
	{ "hl2_coast_mist_grey", "sky_day02_06", WEATHER_OVERCAST_COASTAL, SKYPROF_NONE,
		14.0f, 25.7f, 263.8f,
		0.94f, 1.16f, 0.22f, 1180.0f, 1450.0f, 0.18f, 0.10f, 0.18f, 1.35f, 0.038f, 0.34f, 0.32f, 0.56f, 0.96f,
		{ 0.827f, 1.036f, 1.152f }, 0.00f, { 0.885f, 1.028f, 1.061f }, 0.000f,
		{ 0.888f, 1.025f, 1.077f }, 0.030f, { 0.848f, 1.030f, 1.149f }, { 0.895f, 1.026f, 1.055f },
		1.034f, -0.054f, -0.0024f, { 0.984f, 1.003f, 1.016f }, { 0.987f, 1.003f, 1.009f }, { 0.990f, 1.002f, 1.008f } },
	// [15] [HL2] sky_day02_07 (Z=#8198AA H=#9CAEA7 CB=#8EA5B0 CS=#708495)
	{ "hl2_coast_late_slate", "sky_day02_07", WEATHER_OVERCAST_COASTAL, SKYPROF_USE_SUN_DIR,
		16.0f, 13.7f, 35.6f,
		0.90f, 1.34f, 0.42f, 1020.0f, 1800.0f, 0.36f, 0.10f, 0.22f, 1.05f, 0.026f, 0.36f, 0.38f, 0.42f, 0.86f,
		{ 0.763f, 1.040f, 1.298f }, 0.00f, { 0.849f, 1.048f, 0.967f }, 0.000f,
		{ 0.785f, 1.045f, 1.187f }, 0.116f, { 0.765f, 1.038f, 1.316f }, { 0.873f, 1.037f, 1.011f },
		1.045f, -0.048f, -0.0035f, { 0.977f, 1.004f, 1.030f }, { 0.986f, 1.003f, 1.014f }, { 0.991f, 1.003f, 0.991f } },
	// [16] [HL2] sky_day02_09 (Z=#455C70 H=#475863 CB=#495F70 CS=#3A4C5F)
	{ "hl2_prison_twilight", "sky_day02_09", WEATHER_OVERCAST_HEAVY, SKYPROF_USE_SUN_DIR,
		18.4f, 4.5f, 27.8f,
		0.96f, 1.56f, 0.48f, 920.0f, 2150.0f, 0.62f, 0.00f, 0.10f, 0.98f, 0.028f, 0.28f, 0.16f, 0.34f, 0.60f,
		{ 0.639f, 1.053f, 1.533f }, 0.00f, { 0.721f, 1.051f, 1.311f }, 0.029f,
		{ 0.664f, 1.055f, 1.444f }, 0.072f, { 0.660f, 1.043f, 1.580f }, { 0.750f, 1.044f, 1.301f },
		1.060f, -0.067f, -0.0050f, { 0.964f, 1.004f, 1.064f }, { 0.975f, 1.003f, 1.042f }, { 0.973f, 1.009f, 0.985f } },
	// [17] [HL2] sky_day03_01 (Z=#4B5968 H=#A0A790 CB=#86948A CS=#3C4A58)
	{ "hl2_c17_uprising_sage", "sky_day03_01", WEATHER_OVERCAST_HEAVY, SKYPROF_USE_SUN_DIR,
		8.2f, 20.1f, 126.3f,
		0.90f, 1.52f, 0.56f, 980.0f, 2200.0f, 0.54f, 0.00f, 0.14f, 0.96f, 0.024f, 0.34f, 0.24f, 0.40f, 0.78f,
		{ 0.763f, 1.032f, 1.383f }, 0.00f, { 0.953f, 1.036f, 0.781f }, 0.000f,
		{ 0.867f, 1.048f, 0.917f }, 0.255f, { 0.726f, 1.038f, 1.428f }, { 0.769f, 1.068f, 1.006f },
		1.057f, -0.048f, -0.0047f, { 0.976f, 1.003f, 1.042f }, { 0.988f, 1.004f, 0.993f }, { 0.996f, 1.008f, 0.932f } },
	// [18] [HL2] sky_day03_02 (Z=#6E787B H=#737C73 CB=#7B8384 CS=#545E63)
	{ "hl2_c17_leaden", "sky_day03_02", WEATHER_OVERCAST_HEAVY, SKYPROF_NONE,
		11.0f, 8.5f, 354.1f,
		0.94f, 1.54f, 0.54f, 960.0f, 2100.0f, 0.50f, 0.00f, 0.18f, 0.98f, 0.026f, 0.30f, 0.18f, 0.68f, 0.76f,
		{ 0.875f, 1.029f, 1.079f }, 0.00f, { 0.902f, 1.039f, 0.902f }, 0.000f,
		{ 0.908f, 1.023f, 1.038f }, 0.167f, { 0.843f, 1.033f, 1.138f }, { 0.951f, 1.026f, 0.881f },
		1.053f, -0.073f, -0.0043f, { 0.984f, 1.003f, 1.016f }, { 0.992f, 1.003f, 0.997f }, { 0.998f, 1.004f, 0.963f } },
	// [19] [HL2] sky_day03_04 (Z=#707C7E H=#848A84 CB=#929995 CS=#5A6469)
	{ "hl2_c17_ash_breaks", "sky_day03_04", WEATHER_STRATOCUMULUS, SKYPROF_USE_SUN_DIR,
		13.5f, 62.0f, 220.0f,
		0.86f, 1.44f, 0.58f, 1040.0f, 2200.0f, 0.42f, 0.05f, 0.24f, 0.92f, 0.022f, 0.38f, 0.50f, 0.68f, 0.84f,
		{ 0.856f, 1.036f, 1.068f }, 0.00f, { 0.940f, 1.024f, 0.940f }, 0.000f,
		{ 0.934f, 1.022f, 0.971f }, 0.226f, { 0.851f, 1.031f, 1.131f }, { 0.934f, 1.019f, 1.011f },
		1.053f, -0.067f, -0.0043f, { 0.984f, 1.003f, 1.016f }, { 0.991f, 1.002f, 1.002f }, { 0.997f, 1.003f, 0.985f } },
	// [20] [HL2] sky_day03_05 (Z=#606B73 H=#848A84 CB=#B2B6AD CS=#4E5862)
	{ "hl2_c17_citadel_shafts", "sky_day03_05", WEATHER_OVERCAST_BROKEN, SKYPROF_USE_SUN_DIR | SKYPROF_STRONG_GODRAYS,
		15.8f, 13.7f, 60.0f,
		0.82f, 1.62f, 0.76f, 1020.0f, 2550.0f, 0.56f, 0.06f, 0.18f, 0.96f, 0.024f, 0.50f, 0.72f, 0.60f, 0.82f,
		{ 0.843f, 1.029f, 1.179f }, 0.00f, { 0.940f, 1.024f, 0.940f }, 0.000f,
		{ 0.973f, 1.016f, 0.921f }, 0.367f, { 0.827f, 1.026f, 1.253f }, { 0.991f, 1.012f, 0.908f },
		1.064f, -0.060f, -0.0054f, { 0.982f, 1.002f, 1.035f }, { 0.991f, 1.002f, 1.002f }, { 1.008f, 1.002f, 0.961f } },
	// [21] [HL2] sky_day03_06 (Z=#292A3F H=#AD8A63 CB=#7A6C69 CS=#28242F)
	{ "hl2_citadel_finale", "sky_day03_06", WEATHER_OVERCAST_BROKEN, SKYPROF_USE_SUN_DIR,
		17.9f, 4.6f, 306.1f,
		0.90f, 1.72f, 0.74f, 960.0f, 2600.0f, 0.72f, 0.00f, 0.12f, 1.18f, 0.026f, 0.48f, 0.68f, 0.24f, 0.68f,
		{ 0.922f, 0.958f, 1.651f }, 0.00f, { 1.435f, 0.920f, 0.513f }, 0.000f,
		{ 1.198f, 0.951f, 0.903f }, 0.313f, { 1.094f, 0.929f, 1.425f }, { 1.564f, 0.885f, 0.477f },
		1.079f, 0.070f, -0.0069f, { 1.004f, 0.990f, 1.085f }, { 1.022f, 0.994f, 0.999f }, { 1.110f, 0.978f, 0.896f } },
	// [22] [HL2] sky_wasteland02 (Z=#50707E H=#A7BAB5 CB=#879FA1 CS=#527481)
	{ "hl2_wasteland_toxic", "sky_wasteland02", WEATHER_OVERCAST_AMBER, SKYPROF_NONE,
		10.0f, 24.9f, 182.3f,
		0.64f, 1.08f, 0.26f, 1500.0f, 1450.0f, 0.22f, 0.40f, 0.28f, 1.22f, 0.030f, 0.36f, 0.66f, 0.24f, 0.90f,
		{ 0.597f, 1.083f, 1.361f }, 0.00f, { 0.849f, 1.046f, 0.991f }, 0.000f,
		{ 0.776f, 1.058f, 1.084f }, 0.131f, { 0.588f, 1.088f, 1.337f }, { 0.862f, 1.042f, 0.992f },
		1.045f, -0.036f, -0.0035f, { 0.953f, 1.012f, 1.025f }, { 0.966f, 1.010f, 1.004f }, { 0.993f, 1.005f, 0.970f } },
	// [23] [LC] sky_lostcoast (Z=#6082A7 H=#A7B6BD CB=#A9BABA CS=#58769D)
	{ "lc_clear_coastal", "sky_lostcoast", WEATHER_FAIR, SKYPROF_USE_SUN_DIR,
		16.6f, 10.6f, 136.8f,
		0.30f, 1.18f, 0.82f, 1450.0f, 1850.0f, 0.06f, 0.28f, 0.14f, 0.70f, 0.006f, 0.32f, 0.95f, 0.06f, 1.04f,
		{ 0.609f, 1.052f, 1.632f }, 0.00f, { 0.870f, 1.028f, 1.108f }, 0.000f,
		{ 0.861f, 1.037f, 1.037f }, 0.320f, { 0.621f, 1.048f, 1.644f }, { 0.875f, 1.023f, 1.136f },
		1.053f, 0.065f, -0.0043f, { 0.982f, 1.002f, 1.035f }, { 0.995f, 1.001f, 1.006f }, { 1.017f, 1.000f, 0.953f } },
	// [24] [EP1] sky_ep01_00 (Z=#2B1617 H=#4B4437 CB=#8A7E55 CS=#1A1312)
	{ "ep1_citadel_ash_storm", "sky_ep01_00", WEATHER_ASH, SKYPROF_EP1_ZENITH_RED | SKYPROF_USE_SUN_DIR | SKYPROF_ASH_ATMO,
		17.4f, 7.6f, 109.1f,
		0.92f, 1.80f, 0.80f, 880.0f, 2650.0f, 0.82f, 0.00f, 0.10f, 1.50f, 0.046f, 0.44f, 0.38f, 0.22f, 0.60f,
		{ 1.752f, 0.792f, 0.842f }, 0.85f, { 1.169f, 0.981f, 0.689f }, 0.000f,
		{ 1.186f, 0.995f, 0.501f }, 0.476f, { 1.366f, 0.907f, 0.846f }, { 1.089f, 0.966f, 1.080f },
		1.080f, -0.020f, -0.0070f, { 1.027f, 0.994f, 0.980f }, { 1.021f, 0.998f, 0.954f }, { 1.035f, 1.000f, 0.894f } },
	// [25] [EP1] sky_ep01_02 (Z=#C0C1BD H=#D3B28C CB=#F3E5B5 CS=#6F503C)
	{ "ep1_c17_amber_smog", "sky_ep01_02", WEATHER_OVERCAST_AMBER, SKYPROF_EP1_ZENITH_WHITE | SKYPROF_ASH_ATMO,
		13.5f, 61.9f, 53.7f,
		0.84f, 1.38f, 0.62f, 1180.0f, 2250.0f, 0.34f, 0.12f, 0.20f, 1.70f, 0.048f, 0.46f, 0.64f, 0.12f, 1.02f,
		{ 0.995f, 1.005f, 0.965f }, 0.70f, { 1.325f, 0.943f, 0.605f }, 0.040f,
		{ 1.126f, 0.999f, 0.639f }, 0.482f, { 1.602f, 0.867f, 0.541f }, { 1.306f, 0.946f, 0.633f },
		1.057f, 0.050f, -0.0047f, { 1.033f, 0.993f, 0.973f }, { 1.030f, 0.997f, 0.942f }, { 1.044f, 0.997f, 0.898f } },
	// [26] [EP1] sky_ep01_04 (Z=#60382A H=#AF916C CB=#AC8C66 CS=#5C3C2C)
	{ "ep1_c17_burnt_copper", "sky_ep01_04", WEATHER_OVERCAST_AMBER, SKYPROF_USE_SUN_DIR | SKYPROF_ASH_ATMO,
		16.0f, 19.4f, 293.3f,
		0.88f, 1.54f, 0.58f, 1060.0f, 2250.0f, 0.54f, 0.05f, 0.18f, 1.80f, 0.052f, 0.48f, 0.62f, 0.08f, 0.82f,
		{ 1.762f, 0.820f, 0.536f }, 0.00f, { 1.359f, 0.938f, 0.554f }, 0.000f,
		{ 1.394f, 0.930f, 0.531f }, 0.304f, { 1.675f, 0.847f, 0.527f }, { 1.371f, 0.937f, 0.529f },
		1.068f, 0.070f, -0.0058f, { 1.055f, 0.988f, 0.954f }, { 1.052f, 0.991f, 0.935f }, { 1.081f, 0.986f, 0.897f } },
	// [27] [EP1] sky_ep01_citadel_int (Z=#865016 H=#865016 CB=#865016 CS=#865016)
	{ "interior_flat_citadel", "sky_ep01_citadel_int", WEATHER_CLEAR, SKYPROF_STATIC_INTERIOR,
		12.0f, 90.0f, 90.0f,
		0.00f, 0.00f, 0.00f, 1500.0f, 1000.0f, 0.00f, 0.00f, 0.00f, 1.00f, 0.000f, 0.00f, 1.00f, 0.00f, 1.00f,
		{ 1.000f, 1.000f, 1.000f }, 0.00f, { 1.000f, 1.000f, 1.000f }, 0.000f,
		{ 1.000f, 1.000f, 1.000f }, 0.000f, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f },
		1.000f, 0.000f, 0.0000f, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f } },
	// [28] [EP1] sky_fog (Z=#778698 H=#778698 CB=#778698 CS=#778698)
	{ "interior_flat_fog", "sky_fog", WEATHER_FOG, SKYPROF_STATIC_INTERIOR,
		12.0f, 90.0f, 90.0f,
		0.00f, 0.00f, 0.00f, 1500.0f, 1000.0f, 0.00f, 0.00f, 0.00f, 1.00f, 0.000f, 0.00f, 1.00f, 0.00f, 1.00f,
		{ 1.000f, 1.000f, 1.000f }, 0.00f, { 1.000f, 1.000f, 1.000f }, 0.000f,
		{ 1.000f, 1.000f, 1.000f }, 0.000f, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f },
		1.000f, 0.000f, 0.0000f, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f } },
	// [29] [EP2] sky_ep02_01 (Z=#51616A H=#8E9285 CB=#707F7F CS=#495A60)
	{ "ep2_outland_amber_slate", "sky_ep02_01", WEATHER_OVERCAST_COASTAL, SKYPROF_USE_SUN_DIR,
		9.5f, 5.5f, 325.8f,
		0.86f, 1.38f, 0.44f, 1180.0f, 1900.0f, 0.40f, 0.14f, 0.24f, 0.95f, 0.020f, 0.36f, 0.48f, 0.36f, 0.86f,
		{ 0.759f, 1.048f, 1.239f }, 0.00f, { 0.970f, 1.023f, 0.857f }, 0.000f,
		{ 0.827f, 1.047f, 1.047f }, 0.153f, { 0.732f, 1.060f, 1.196f }, { 0.902f, 1.023f, 1.057f },
		1.049f, -0.024f, -0.0039f, { 0.977f, 1.004f, 1.030f }, { 0.991f, 1.002f, 1.002f }, { 1.028f, 0.999f, 0.928f } },
	// [30] [EP2] sky_ep02_02 (Z=#8FA2AC H=#606C79 CB=#92A4AD CS=#677988)
	{ "ep2_forest_steel_blue", "sky_ep02_02", WEATHER_OVERCAST_COASTAL, SKYPROF_INVERTED_HORIZON,
		11.2f, 51.2f, 232.5f,
		0.84f, 1.34f, 0.50f, 1160.0f, 1950.0f, 0.34f, 0.18f, 0.30f, 0.86f, 0.016f, 0.32f, 0.52f, 0.32f, 0.90f,
		{ 0.817f, 1.037f, 1.167f }, 0.00f, { 0.825f, 1.024f, 1.273f }, 0.379f,
		{ 0.829f, 1.036f, 1.151f }, 0.168f, { 0.771f, 1.038f, 1.302f }, { 0.808f, 1.025f, 1.316f },
		1.049f, -0.021f, -0.0039f, { 0.972f, 1.005f, 1.037f }, { 0.981f, 1.003f, 1.020f }, { 0.996f, 1.002f, 0.990f } },
	// [31] [EP2] sky_ep02_03 (Z=#89A1AF H=#566672 CB=#879DAA CS=#5F7584)
	{ "ep2_forest_ice_break", "sky_ep02_03", WEATHER_STRATOCUMULUS, SKYPROF_INVERTED_HORIZON,
		13.0f, 19.1f, 344.8f,
		0.78f, 1.32f, 0.54f, 1220.0f, 2000.0f, 0.32f, 0.22f, 0.32f, 0.84f, 0.016f, 0.34f, 0.58f, 0.28f, 0.92f,
		{ 0.769f, 1.045f, 1.233f }, 0.00f, { 0.765f, 1.041f, 1.286f }, 0.421f,
		{ 0.783f, 1.042f, 1.220f }, 0.163f, { 0.718f, 1.051f, 1.327f }, { 0.747f, 1.042f, 1.328f },
		1.049f, -0.020f, -0.0039f, { 0.971f, 1.004f, 1.044f }, { 0.981f, 1.003f, 1.025f }, { 0.986f, 1.004f, 1.004f } },
	// [32] [EP2] sky_ep02_04 (Z=#778491 H=#8B877D CB=#849098 CS=#546574)
	{ "ep2_forest_late_afternoon", "sky_ep02_04", WEATHER_OVERCAST_COASTAL, SKYPROF_USE_SUN_DIR,
		15.6f, 20.7f, 207.2f,
		0.86f, 1.40f, 0.48f, 1120.0f, 1950.0f, 0.42f, 0.14f, 0.26f, 0.92f, 0.018f, 0.36f, 0.52f, 0.34f, 0.86f,
		{ 0.843f, 1.024f, 1.229f }, 0.00f, { 1.055f, 0.997f, 0.863f }, 0.000f,
		{ 0.869f, 1.025f, 1.139f }, 0.166f, { 0.747f, 1.039f, 1.354f }, { 0.905f, 1.018f, 1.097f },
		1.053f, -0.021f, -0.0043f, { 0.976f, 1.003f, 1.042f }, { 0.990f, 1.001f, 1.018f }, { 1.021f, 0.998f, 0.962f } },
	// [33] [EP2] sky_ep02_05 (Z=#4A5562 H=#474D55 CB=#717A7E CS=#454F5C)
	{ "ep2_whiteforest_storm", "sky_ep02_05", WEATHER_OVERCAST_BROKEN, SKYPROF_INVERTED_HORIZON | SKYPROF_USE_SUN_DIR | SKYPROF_STRONG_GODRAYS,
		16.5f, 18.3f, 82.4f,
		0.90f, 1.62f, 0.68f, 980.0f, 2400.0f, 0.58f, 0.06f, 0.20f, 0.94f, 0.022f, 0.48f, 0.68f, 0.40f, 0.74f,
		{ 0.803f, 1.025f, 1.337f }, 0.00f, { 0.879f, 1.014f, 1.214f }, 0.180f,
		{ 0.887f, 1.024f, 1.090f }, 0.230f, { 0.806f, 1.022f, 1.354f }, { 0.815f, 1.021f, 1.335f },
		1.064f, -0.036f, -0.0054f, { 0.975f, 1.002f, 1.055f }, { 0.985f, 1.002f, 1.024f }, { 1.012f, 1.000f, 0.965f } },
	// [34] [EP2] sky_ep02_06 (Z=#4E596B H=#464245 CB=#928074 CS=#2F3C4F)
	{ "ep2_launch_sunset", "sky_ep02_06", WEATHER_OVERCAST_BROKEN, SKYPROF_USE_SUN_DIR,
		17.5f, 42.7f, 291.9f,
		0.80f, 1.56f, 0.64f, 1060.0f, 2350.0f, 0.58f, 0.14f, 0.24f, 1.02f, 0.020f, 0.44f, 0.72f, 0.20f, 0.76f,
		{ 0.802f, 1.015f, 1.436f }, 0.00f, { 1.077f, 0.972f, 1.050f }, 0.178f,
		{ 1.229f, 0.953f, 0.794f }, 0.287f, { 0.691f, 1.028f, 1.627f }, { 0.903f, 1.008f, 1.208f },
		1.072f, 0.065f, -0.0062f, { 0.984f, 0.997f, 1.077f }, { 1.003f, 0.997f, 1.019f }, { 1.081f, 0.986f, 0.897f } },
	// [35] [EP2] sky_ep02_07 (Z=#D5EAF6 H=#D5EAF6 CB=#D5EAF6 CS=#D5EAF6)
	{ "interior_flat_blue", "sky_ep02_07", WEATHER_CLEAR, SKYPROF_STATIC_INTERIOR,
		12.0f, 90.0f, 90.0f,
		0.00f, 0.00f, 0.00f, 1500.0f, 1000.0f, 0.00f, 0.00f, 0.00f, 1.00f, 0.000f, 0.00f, 1.00f, 0.00f, 1.00f,
		{ 1.000f, 1.000f, 1.000f }, 0.00f, { 1.000f, 1.000f, 1.000f }, 0.000f,
		{ 1.000f, 1.000f, 1.000f }, 0.000f, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f },
		1.000f, 0.000f, 0.0000f, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f } },
	// [36] [EP2] sky_ep02_caves (Z=#6F7D8B H=#6F7D8B CB=#6F7D8B CS=#6F7D8B)
	{ "interior_flat_caves", "sky_ep02_caves", WEATHER_CLEAR, SKYPROF_STATIC_INTERIOR,
		12.0f, 90.0f, 133.8f,
		0.00f, 0.00f, 0.00f, 1500.0f, 1000.0f, 0.00f, 0.00f, 0.00f, 1.00f, 0.000f, 0.00f, 1.00f, 0.00f, 1.00f,
		{ 1.000f, 1.000f, 1.000f }, 0.00f, { 1.000f, 1.000f, 1.000f }, 0.000f,
		{ 1.000f, 1.000f, 1.000f }, 0.000f, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f },
		1.000f, 0.000f, 0.0000f, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f }, { 1.000f, 1.000f, 1.000f } },
};

struct SkyProfileAlias_t
{
	const char *pszSkyBase;		// lowercase, without trailing "_hdr"
	int iProfile;
};

static const SkyProfileAlias_t s_SkyProfileAliases[] =
{
	{ "sky_borealis01", 1 },
	{ "sky_day01_01", 2 },
	{ "sky_day01_01_background", 2 },
	{ "sky_day01_04", 3 },
	{ "sky_day01_05", 4 },
	{ "sky_day01_05_background", 4 },
	{ "sky_day01_06", 5 },
	{ "sky_day01_07", 6 },
	{ "sky_day01_08", 7 },
	{ "sky_day01_09", 8 },
	{ "sky_day02_01", 9 },
	{ "sky_day02_02", 10 },
	{ "sky_day02_03", 11 },
	{ "sky_day02_04", 12 },
	{ "sky_day02_05", 13 },
	{ "sky_day02_06", 14 },
	{ "sky_day02_07", 15 },
	{ "sky_day02_09", 16 },
	{ "sky_day02_10", 13 },
	{ "sky_day03_01", 17 },
	{ "sky_day03_02", 18 },
	{ "sky_day03_03", 18 },
	{ "sky_day03_04", 19 },
	{ "sky_day03_05", 20 },
	{ "sky_day03_06", 21 },
	{ "sky_day03_06b", 21 },
	{ "sky_wasteland02", 22 },
	{ "sky_lostcoast", 23 },
	{ "sky_day03_06c", 21 },
	{ "sky_ep01_00", 24 },
	{ "sky_ep01_01", 20 },
	{ "sky_ep01_02", 25 },
	{ "sky_ep01_04", 26 },
	{ "sky_ep01_04a", 26 },
	{ "sky_ep01_citadel_int", 27 },
	{ "sky_fog", 28 },
	{ "sky_ep02_01", 29 },
	{ "sky_ep02_02", 30 },
	{ "sky_ep02_03", 31 },
	{ "sky_ep02_04", 32 },
	{ "sky_ep02_05", 33 },
	{ "sky_ep02_06", 34 },
	{ "sky_ep02_07", 35 },
	{ "sky_ep02_caves", 36 },
};

inline const SkyProfile_t &SkyProfile_Get( int iProfile )
{
	if ( iProfile < 0 || iProfile >= SKYPROFILE_COUNT )
		return s_SkyProfiles[SKYPROFILE_NONE];
	return s_SkyProfiles[iProfile];
}

inline int SkyProfile_FindByName( const char *pszSkyName )
{
	if ( !pszSkyName || !pszSkyName[0] )
		return SKYPROFILE_NONE;

	const char *pszBase = pszSkyName;
	if ( !V_strnicmp( pszBase, "materials/", 10 ) || !V_strnicmp( pszBase, "materials\\", 10 ) )
		pszBase += 10;
	if ( !V_strnicmp( pszBase, "skybox/", 7 ) || !V_strnicmp( pszBase, "skybox\\", 7 ) )
		pszBase += 7;

	char szClean[128];
	V_strncpy( szClean, pszBase, sizeof( szClean ) );
	V_StripTrailingSlash( szClean );
	const int nLen = V_strlen( szClean );
	if ( nLen > 4 && !V_stricmp( szClean + nLen - 4, "_hdr" ) )
		szClean[nLen - 4] = '\0';

	if ( !szClean[0] || !V_strnicmp( szClean, "sky_proc_", 9 ) )
		return SKYPROFILE_NONE;

	for ( int i = 0; i < (int)ARRAYSIZE( s_SkyProfileAliases ); i++ )
	{
		if ( !V_stricmp( szClean, s_SkyProfileAliases[i].pszSkyBase ) )
			return s_SkyProfileAliases[i].iProfile;
	}

	for ( int i = 1; i < SKYPROFILE_COUNT; i++ )
	{
		if ( !V_stricmp( szClean, s_SkyProfiles[i].pszName ) )
			return i;
	}

	return SKYPROFILE_NONE;
}

inline bool SkyProfile_IsStaticInterior( const char *pszSkyName )
{
	const int iProfile = SkyProfile_FindByName( pszSkyName );
	return ( iProfile != SKYPROFILE_NONE ) && ( ( SkyProfile_Get( iProfile ).uFlags & SKYPROF_STATIC_INTERIOR ) != 0 );
}

inline void SkyProfile_ApplyToWeatherParams( const SkyProfile_t &prof, WeatherParams_t &params )
{
	params.flCloudCoverage     = prof.flCloudCoverage;
	params.flCloudDensity      = prof.flCloudDensity;
	params.flCloudType         = prof.flCloudType;
	params.flCloudBase         = prof.flCloudBase;
	params.flCloudThickness    = prof.flCloudThickness;
	params.flCloudDarkness     = prof.flCloudDarkness;
	params.flCirrus            = prof.flCirrus;
	params.flAltocumulus       = prof.flAltocumulus;
	params.flHaze              = prof.flHaze;
	params.flFogDensity        = prof.flFogDensity;
	params.flFogHeightFalloff  = Max( params.flFogHeightFalloff, 0.72f );
	params.flVolumetricDensity = prof.flVolumetricDensity;
	params.flSunIntensity      = Max( params.flSunIntensity, prof.flMinSunIntensity );
	params.flSkyDesaturation   = prof.flSkyDesaturation;
	params.flSkyBrightness     = prof.flSkyBrightness;
	// Stock outdoor skybox states start dry until dynamic drizzle/rain begins
	params.flWetness           = 0.0f;
	if ( ( prof.uFlags & SKYPROF_ASH_ATMO ) != 0 )
		params.flFogSkyColor = Max( params.flFogSkyColor, 0.80f );
}

inline bool SkyProfile_ParseWorldspawnSkyname( const char *pszEntStr, char *pszOut, int nOutSize )
{
	if ( !pszOut || nOutSize <= 0 )
		return false;
	pszOut[0] = '\0';
	if ( !pszEntStr || !pszEntStr[0] )
		return false;

	const char *p = strchr( pszEntStr, '{' );
	while ( p )
	{
		const char *pEnd = strchr( p + 1, '}' );
		if ( !pEnd )
			break;

		bool bIsWorldspawn = false;
		char szSky[128];
		szSky[0] = '\0';

		const char *q = p + 1;
		while ( q < pEnd )
		{
			const char *k0 = strchr( q, '"' );
			if ( !k0 || k0 >= pEnd )
				break;
			const char *k1 = strchr( k0 + 1, '"' );
			if ( !k1 || k1 >= pEnd )
				break;
			const char *v0 = strchr( k1 + 1, '"' );
			if ( !v0 || v0 >= pEnd )
				break;
			const char *v1 = strchr( v0 + 1, '"' );
			if ( !v1 || v1 >= pEnd )
				break;

			const int kLen = (int)( k1 - ( k0 + 1 ) );
			const int vLen = (int)( v1 - ( v0 + 1 ) );
			if ( kLen == 9 && !V_strnicmp( k0 + 1, "classname", 9 ) )
			{
				bIsWorldspawn = ( vLen == 10 && !V_strnicmp( v0 + 1, "worldspawn", 10 ) );
			}
			else if ( kLen == 7 && !V_strnicmp( k0 + 1, "skyname", 7 ) && vLen > 0 )
			{
				const int nCopy = Min( vLen, (int)sizeof( szSky ) - 1 );
				V_memcpy( szSky, v0 + 1, nCopy );
				szSky[nCopy] = '\0';
			}
			q = v1 + 1;
		}

		if ( bIsWorldspawn )
		{
			if ( szSky[0] )
			{
				V_strncpy( pszOut, szSky, nOutSize );
				return true;
			}
			return false;
		}
		p = strchr( pEnd + 1, '{' );
	}
	return false;
}

#endif // SKYBOX_PRESETS_H
