//========= HL2RPM ============================================================//
//
// Purpose: Forward+ Dynamic Skybox Manager — integrates all 44 stock HL2 /
//          EP1 / EP2 / Lost Coast skyboxes from skybox_presets.h plus
//          hand-crafted fplus_* Time-of-Day skybox sets.
//
//=============================================================================//

#ifndef HL2RPM_FPLUS_SKY_H
#define HL2RPM_FPLUS_SKY_H
#ifdef _WIN32
#pragma once
#endif

#include "mathlib/vector.h"

class CViewSetup;
class ITexture;

struct ForwardPlus_SkyState_t
{
	bool   bActive;               // true when Forward+ dynamic sky draws and suppresses stock 2D skybox
	bool   bStaticInterior;       // true on SKYPROF_STATIC_INTERIOR maps (auto-disables dynamic sky & CSM)
	bool   bLockedStockPreset;    // true when locked to a specific stock HL2/EP1/EP2/LC or fplus_* skybox
	int    iLockedProfileIndex;   // index into s_SkyProfiles (0 if dynamic/custom)

	char   szSkyA[64];            // primary skybox basename (e.g. "fplus_clear_sunset" or "sky_day01_07")
	char   szSkyB[64];            // secondary skybox basename for crossfade
	float  flSkyBlend;            // 0..1 crossfade factor A -> B
	float  flYawRotA_Deg;         // yaw rotation (deg) to align sky A sun/moon peak to live azimuth
	float  flYawRotB_Deg;         // yaw rotation (deg) to align sky B sun/moon peak to live azimuth

	float  flHourOfDay;           // 0..24
	float  flOvercast;            // 0..1 overcast blend weight (for GI & PCC)
	float  flNightFactor;         // 0..1 night weight
	float  flStarIntensity;       // 0..1 twinkling starfield intensity at night
	float  flExposure;            // linear sky exposure multiplier

	Vector vecSunDir;             // unit vector TOWARD real sun
	Vector vecMoonDir;            // unit vector TOWARD moon
	Vector vecLightDir;           // unit vector TOWARD active CSM directional light (sun / moon / close lightning)
	bool   bLightCastsShadows;    // true when CSM shadows should be active

	Vector vecSunColor;           // linear HDR RGB of active directional light
	Vector vecSkyZenith;          // linear RGB sky zenith ambient
	Vector vecSkyHorizon;         // linear RGB sky horizon ambient
	Vector vecGroundAmbient;      // linear RGB lower-hemisphere ground fill
	Vector vecSky3DTint;          // linear RGB tint for 3D skybox geometry

	Vector vecFogColor;           // linear RGB horizon/atmospheric fog color
	float  flFogDensity;          // height-fog density (/1000u)
	float  flFogStart;            // linear fog start distance
	float  flFogEnd;              // linear fog end distance
	float  flFogMaxDensity;       // linear fog max opacity (0..1)

	Vector vecFlashDir;           // unit vector TOWARD lightning flash
	float  flFlashIntensity;      // lightning sky flash strength
};

struct ForwardPlus_SkyPresetItem_t
{
	const char *pszId;            // value for r_forwardplus_sky_preset ("auto", "sky_day01_07", "fplus_clear_sunset", etc.)
	const char *pszDisplayName;   // human-readable UI label for F1 ComboBox
	bool        bIsCustomFPlus;   // true for hand-crafted fplus_* skyboxes
	int         iSkyProfileIndex; // index into s_SkyProfiles (0 if auto or fplus_*)
};

// Lifecycle & per-frame evaluation
void ForwardPlusSky_Init();
void ForwardPlusSky_Shutdown();
void ForwardPlusSky_LevelInit();
void ForwardPlusSky_LevelShutdown();

// Evaluates current timecycle/weather/preset/lightning and commits sky data to IDeferredExtension.
void ForwardPlusSky_UpdateFrame( const CViewSetup &view );

// Read-only state queries
const ForwardPlus_SkyState_t &ForwardPlusSky_GetState();
bool ForwardPlusSky_IsActive();
bool ForwardPlusSky_IsStaticInterior();

// Wave 3 Native-Map Baseline Anchoring queries (1:1 Valve HL2/EP1/EP2/LC fidelity at native ToD)
float ForwardPlusSky_GetNativeMapHour();
float ForwardPlusSky_GetShiftAmount();         // 0.0 at native hour + fair weather (or lock_original=1) -> 1.0 when shifted
bool  ForwardPlusSky_ShouldUseStockValveSky(); // true -> let stock Valve Sky_HDR_DX9 draw untouched
bool  ForwardPlusSky_GetOrigSunData( Vector &outToSunDir, Vector &outSunColorHDR, Vector *pOutSkyAmbHDR = NULL );
void  ForwardPlusSky_GetSkyAmbRatio( Vector &outSkyAmbRatio, float &outEnvToDScale );

// Renders the 6-quad HL2RPM_FPLUS_SKY skybox cube (called from viewrender.cpp before DrawWorld).
void ForwardPlus_DrawDynamicSky( const CViewSetup &view );

// Renders skybox for an arbitrary (flHour, flOvercast) target (used during ToD PCC cubemap baking).
void ForwardPlusSky_DrawForToD( const CViewSetup &view, float flHour, float flOvercast );

// Computes exact directional light & sky hemisphere colors for a given (flHour, flOvercast) slot (used by .fpgi baker).
bool ForwardPlusSky_GetLightingForToD(
	float flHour,
	float flOvercast,
	Vector &outLightDir,
	Vector &outLightColor,
	Vector &outSkyZenith,
	Vector &outSkyHorizon,
	Vector &outGround );

// Gamma-space fog RGB [0..1] for syncing world / 3D skybox fog in viewrender.cpp.
bool ForwardPlusSky_GetFogColorSRGB( float outColor[3] );

// Preset catalog & control (for F1 Timecycle / Skybox UI)
int  ForwardPlusSky_GetPresetCount();
bool ForwardPlusSky_GetPresetInfo( int iIndex, ForwardPlus_SkyPresetItem_t &outInfo );
const char *ForwardPlusSky_GetActivePresetId();
void ForwardPlusSky_SetPreset( const char *pszPresetId );
void ForwardPlusSky_ReloadManifest();

#endif // HL2RPM_FPLUS_SKY_H
