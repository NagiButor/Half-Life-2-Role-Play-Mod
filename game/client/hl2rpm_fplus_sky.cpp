//========= HL2RPM ============================================================//
//
// Purpose: Forward+ Dynamic Skybox Manager — integrates all 44 stock HL2 /
//          EP1 / EP2 / Lost Coast skyboxes from skybox_presets.h plus
//          hand-crafted fplus_* Time-of-Day skybox packs (manifest.json).
//
//          Supports two seamless modes:
//            (a) Dynamic Weather x Time-of-Day crossfade with azimuth yaw
//                alignment, sun/moon arc, fog/3D-skybox sync, stars & lightning.
//            (b) Locked Stock Skybox Preset (any of the 44 stock HL2/EP1/EP2/LC
//                or 17 fplus_* skies) aligning CSM strictly to measured sun peak.
//          Automatically disables dynamic sky & CSM on SKYPROF_STATIC_INTERIOR.
//
//=============================================================================//

#include "cbase.h"
#include "deferred/deferred_sky_art.h"
#include "hl2rpm_fplus_sky.h"
#include "hl2rpm_forwardplus.h"

#include "deferred/skybox_presets.h"
#include "deferred/deferred_shared_common.h"
#include "weather/c_weather_system.h"
#include "weather/env_weather.h"
#include "timecycle/env_timecycle.h"
#include "worldlight.h"

#include "bspfile.h"
#include "filesystem.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imesh.h"
#include "tier1/KeyValues.h"
#include "tier1/callqueue.h"
#include "view_shared.h"
#include "mathlib/mathlib.h"
#include "igamesystem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "tier0/memdbgon.h"

// ---------------------------------------------------------------------------
// Constants & helper math
// ---------------------------------------------------------------------------
static const char *s_pszFaceSuffix[6] = { "rt", "bk", "lf", "ft", "up", "dn" };

static inline float SmoothStep01( float x )
{
	x = clamp( x, 0.0f, 1.0f );
	return x * x * ( 3.0f - 2.0f * x );
}

static inline float LinearToSRGBChannel( float c )
{
	c = clamp( c, 0.0f, 1.0f );
	return ( c <= 0.0031308f ) ? ( c * 12.92f ) : ( 1.055f * powf( c, 1.0f / 2.4f ) - 0.055f );
}

static inline float SRGBToLinearChannel( float s )
{
	s = clamp( s, 0.0f, 1.0f );
	return ( s <= 0.04045f ) ? ( s / 12.92f ) : powf( ( s + 0.055f ) / 1.055f, 2.4f );
}

static inline float LuminanceLin( const Vector &c )
{
	return c.x * 0.2126f + c.y * 0.7152f + c.z * 0.0722f;
}

static inline Vector DirFromYawElevDeg( float flYawDeg, float flElevDeg )
{
	float sa, ca, sy, cy;
	SinCos( DEG2RAD( flElevDeg ), &sa, &ca );
	SinCos( DEG2RAD( flYawDeg ), &sy, &cy );
	Vector d( ca * cy, ca * sy, sa );
	VectorNormalize( d );
	return d;
}

static inline float Wrap24( float h )
{
	h = fmodf( h, 24.0f );
	if ( h < 0.0f )
		h += 24.0f;
	return h;
}

// ---------------------------------------------------------------------------
// Hand-crafted fplus_* ToD Skybox Metadata Table (defaults match prompts.json,
// dynamically overridden from manifest.json if present on disk!)
// ---------------------------------------------------------------------------
enum FPlusSkyCat_e
{
	FPLUSSKY_CAT_CLEAR = 0,
	FPLUSSKY_CAT_OVERCAST,
	FPLUSSKY_CAT_STORM,
	FPLUSSKY_CAT_FOG,
	FPLUSSKY_CAT_SNOW,
	FPLUSSKY_CAT_ASH,
	FPLUSSKY_CAT_COUNT
};

struct FPlusSkyEntry_t
{
	const char    *pszSkyName;
	const char    *pszDisplayName;
	const char    *pszStockFallback;
	FPlusSkyCat_e  eCategory;
	float          flHour;
	float          flSunYawDeg;
	float          flSunElevDeg;
	Vector         vecZenithLin;
	Vector         vecHorizonLin;
	Vector         vecFogLin;
	Vector         vecGroundLin;
	bool           bHasSharpSun;
};

static FPlusSkyEntry_t s_FPlusSkies[] =
{
	// Batch 1: Clear / Fair Cycle (7) — defaults synchronized with sky-artist measured photometrics
	{ "fplus_clear_night",    "[ToD] Clear Night (Starry)",    "sky_day01_09",   FPLUSSKY_CAT_CLEAR,    0.0f,  210.1f, 24.1f, Vector( 0.012f, 0.020f, 0.044f ), Vector( 0.024f, 0.036f, 0.062f ), Vector( 0.020f, 0.030f, 0.052f ), Vector( 0.008f, 0.011f, 0.018f ), true  },
	{ "fplus_clear_dawn",     "[ToD] Clear Pre-Dawn",          "sky_day02_01",   FPLUSSKY_CAT_CLEAR,    5.5f,   73.4f, 10.5f, Vector( 0.140f, 0.185f, 0.340f ), Vector( 0.560f, 0.340f, 0.250f ), Vector( 0.420f, 0.310f, 0.280f ), Vector( 0.090f, 0.080f, 0.095f ), true  },
	{ "fplus_clear_morning",  "[ToD] Clear Morning",           "sky_day02_02",   FPLUSSKY_CAT_CLEAR,    8.5f,  100.0f, 16.6f, Vector( 0.250f, 0.380f, 0.620f ), Vector( 0.680f, 0.720f, 0.740f ), Vector( 0.580f, 0.630f, 0.670f ), Vector( 0.180f, 0.195f, 0.205f ), true  },
	{ "fplus_clear_noon",     "[ToD] Clear Noon",              "sky_lostcoast",  FPLUSSKY_CAT_CLEAR,   12.5f,  182.1f, 51.4f, Vector( 0.240f, 0.420f, 0.760f ), Vector( 0.640f, 0.740f, 0.840f ), Vector( 0.560f, 0.660f, 0.760f ), Vector( 0.220f, 0.235f, 0.245f ), true  },
	{ "fplus_clear_golden",   "[ToD] Clear Golden Hour",       "sky_day01_06",   FPLUSSKY_CAT_CLEAR,   16.5f,  255.0f, 10.4f, Vector( 0.200f, 0.290f, 0.460f ), Vector( 0.780f, 0.560f, 0.320f ), Vector( 0.640f, 0.500f, 0.340f ), Vector( 0.160f, 0.145f, 0.120f ), true  },
	{ "fplus_clear_sunset",   "[ToD] Clear Sunset",            "sky_day01_07",   FPLUSSKY_CAT_CLEAR,   18.2f,  278.7f,  4.9f, Vector( 0.155f, 0.170f, 0.290f ), Vector( 0.720f, 0.340f, 0.160f ), Vector( 0.520f, 0.290f, 0.190f ), Vector( 0.100f, 0.080f, 0.075f ), true  },
	{ "fplus_clear_dusk",     "[ToD] Clear Deep Dusk",         "sky_day01_08",   FPLUSSKY_CAT_CLEAR,   19.8f,  284.1f, 13.4f, Vector( 0.055f, 0.068f, 0.145f ), Vector( 0.210f, 0.125f, 0.145f ), Vector( 0.145f, 0.105f, 0.135f ), Vector( 0.035f, 0.032f, 0.044f ), false },

	// Batch 2: Overcast C17 & Storm Cycle (6) — synchronized with sky-artist measured photometrics
	{ "fplus_overcast_night", "[ToD] Overcast Night",          "sky_borealis01", FPLUSSKY_CAT_OVERCAST, 23.0f, 194.3f, 30.1f, Vector( 0.054f, 0.122f, 0.171f ), Vector( 0.045f, 0.095f, 0.120f ), Vector( 0.048f, 0.098f, 0.122f ), Vector( 0.015f, 0.025f, 0.032f ), false },
	{ "fplus_overcast_dawn",  "[ToD] Overcast Dawn",           "sky_day03_01",   FPLUSSKY_CAT_OVERCAST,  6.0f,  80.2f,  6.8f, Vector( 0.340f, 0.420f, 0.515f ), Vector( 0.275f, 0.305f, 0.340f ), Vector( 0.260f, 0.280f, 0.315f ), Vector( 0.090f, 0.100f, 0.112f ), false },
	{ "fplus_overcast_day",   "[ToD] Overcast C17 Day",        "sky_day01_01",   FPLUSSKY_CAT_OVERCAST, 11.5f, 164.8f, 44.3f, Vector( 0.445f, 0.490f, 0.545f ), Vector( 0.296f, 0.328f, 0.347f ), Vector( 0.280f, 0.310f, 0.328f ), Vector( 0.130f, 0.145f, 0.155f ), false },
	{ "fplus_overcast_sunset","[ToD] Overcast Sunset Break",   "sky_day03_06",   FPLUSSKY_CAT_OVERCAST, 18.0f, 272.5f,  4.1f, Vector( 0.168f, 0.209f, 0.270f ), Vector( 0.130f, 0.102f, 0.095f ), Vector( 0.127f, 0.098f, 0.091f ), Vector( 0.055f, 0.045f, 0.042f ), true  },
	{ "fplus_storm_day",      "[ToD] Thunderstorm Day",        "sky_day03_02",   FPLUSSKY_CAT_STORM,    14.0f, 217.2f, 27.7f, Vector( 0.162f, 0.216f, 0.279f ), Vector( 0.107f, 0.144f, 0.150f ), Vector( 0.105f, 0.136f, 0.138f ), Vector( 0.045f, 0.055f, 0.060f ), false },
	{ "fplus_storm_night",    "[ToD] Thunderstorm Night",      "sky_borealis01", FPLUSSKY_CAT_STORM,     1.5f, 188.2f, 41.4f, Vector( 0.017f, 0.027f, 0.039f ), Vector( 0.024f, 0.036f, 0.050f ), Vector( 0.024f, 0.036f, 0.048f ), Vector( 0.008f, 0.012f, 0.016f ), false },

	// Batch 3: Special Atmospheric Variants (4) — synchronized with sky-artist measured photometrics
	{ "fplus_fog_night",      "[ToD] Dense Fog Night",         "sky_day01_09",   FPLUSSKY_CAT_FOG,       2.0f, 184.9f, 53.9f, Vector( 0.107f, 0.165f, 0.235f ), Vector( 0.051f, 0.084f, 0.120f ), Vector( 0.051f, 0.082f, 0.117f ), Vector( 0.024f, 0.036f, 0.050f ), false },
	{ "fplus_snow_day",       "[ToD] Winter Snow Day",         "sky_day02_05",   FPLUSSKY_CAT_SNOW,     12.0f, 176.5f, 61.0f, Vector( 0.694f, 0.745f, 0.807f ), Vector( 0.552f, 0.604f, 0.665f ), Vector( 0.584f, 0.638f, 0.687f ), Vector( 0.300f, 0.330f, 0.365f ), false },
	{ "fplus_snow_night",     "[ToD] Winter Snow Night",       "sky_borealis01", FPLUSSKY_CAT_SNOW,     23.5f, 200.3f, 60.8f, Vector( 0.165f, 0.238f, 0.356f ), Vector( 0.084f, 0.122f, 0.184f ), Vector( 0.078f, 0.117f, 0.171f ), Vector( 0.036f, 0.052f, 0.078f ), false },
	{ "fplus_ash_night",      "[ToD] Citadel Ash Night",       "sky_ep01_00",    FPLUSSKY_CAT_ASH,       0.5f, 145.6f, 65.3f, Vector( 0.045f, 0.051f, 0.060f ), Vector( 0.048f, 0.037f, 0.036f ), Vector( 0.047f, 0.038f, 0.037f ), Vector( 0.018f, 0.014f, 0.014f ), false },
};
static const int s_nFPlusSkyCount = (int)ARRAYSIZE( s_FPlusSkies );

// ---------------------------------------------------------------------------
// ConVars owned by Forward+ Sky Manager
// ---------------------------------------------------------------------------
static ConVar r_forwardplus_sky_lock_original( "r_forwardplus_sky_lock_original", "0", FCVAR_ARCHIVE,
	"Forward+ Dynamic Sky: 0 = dynamically crossfade a stock skybox across its repainted ToD/storm family, 1 = freeze on unaltered original Valve stock skybox plate" );

// ---------------------------------------------------------------------------
// Repainted Stock HL2 / LC / EP1 / EP2 Skybox Families (32 families x 5 slots)
// Loaded from materials/skybox/fplus_stock_families_manifest.json
// ---------------------------------------------------------------------------
enum StockFamilySlot_e
{
	STOCKSLOT_NIGHT = 0,  // 00:00
	STOCKSLOT_DAWN,       // 05:30
	STOCKSLOT_DAY,        // 12:00
	STOCKSLOT_SUNSET,     // 18:15
	STOCKSLOT_STORM,      // Thunderstorm / heavy rain override
	STOCKSLOT_COUNT
};

static const char *s_pszStockSlotKeys[STOCKSLOT_COUNT] =
{
	"night", "dawn", "day", "sunset", "storm"
};

struct StockFamilySlotInfo_t
{
	bool   bPresent;
	bool   bIsStockOriginal;
	char   szSkyName[64];
	float  flHour;
	float  flSunYawDeg;
	float  flSunElevDeg;
	bool   bHasPhotometrics;
	Vector vecZenithLin;
	Vector vecHorizonLin;
	Vector vecFogLin;
	Vector vecGroundLin;
};

struct StockSkyFamily_t
{
	char   szStockSky[64];
	int    iProfileIndex;
	int    iNativeSlot;
	bool   bHasRepaintedVariants;
	StockFamilySlotInfo_t slots[STOCKSLOT_COUNT];
};

static const int kMaxStockFamilies = 40;
static StockSkyFamily_t s_StockFamilies[kMaxStockFamilies];
static int s_nStockFamilyCount = 0;

// ---------------------------------------------------------------------------
// Module state
// ---------------------------------------------------------------------------
static ForwardPlus_SkyState_t s_SkyState;
static bool s_bSkyInitialized = false;
static bool s_bManifestLoaded = false;
static bool s_bMapSkyDetected = false;
static char s_szDetectedMapPath[MAX_PATH] = "";
static char s_szMapOriginalSky[128] = "";
static char s_szActiveStockFamily[64] = "";
static bool s_bMapIsStaticInterior = false;
static int  s_iMapOriginalProfile = SKYPROFILE_NONE;
static int  s_iMapStockFamilyIdx = -1;
static int  s_iOrigBaseWeatherPreset = WEATHER_FAIR;
static bool s_bHasOrigSun = false;
static Vector s_vecOrigToSunDir( 0.5f, 0.5f, 0.707f );
static Vector s_vecOrigSunColorHDR( 1.2f, 1.15f, 1.05f );
static Vector s_vecOrigSkyAmbHDR( 0.25f, 0.30f, 0.38f );
static Vector s_vecNativePaletteAmb( 0.35f, 0.42f, 0.50f );
static float  s_flOrigMapHour = 12.0f;
static float  s_flOrigSunYawDeg = 180.0f;
static float  s_flOrigSunElevDeg = 45.0f;
static float  s_flShiftAmount = 0.0f;
static bool   s_bShouldUseStockValveSky = false;
static Vector s_vecSkyAmbRatio( 1.0f, 1.0f, 1.0f );
static float  s_flEnvToDScale = 1.0f;
static Vector s_vecMapBaseSunColor( 1.2f, 1.15f, 1.05f );
static Vector s_vecMapBaseSkyAmb( 0.25f, 0.30f, 0.38f );
static Vector s_vecRawHorizonFog( 0.50f, 0.58f, 0.66f );
static float  s_flMapAzimuthOffsetDeg = 0.0f;

// Forward declarations
static bool SkyboxVTFExists( const char *pszSkyName, bool *pOutIsHDR = NULL );
static void EnsureMapOriginalSkyDetected();

// Preset catalog built once for F1 UI: [0] = "auto", [1..44] = 44 stock HL2/EP1/EP2/LC, [45..61] = 17 fplus_*
struct SkyPresetCatalogEntry_t
{
	char szId[64];
	char szDisplay[96];
	bool bIsCustomFPlus;
	int  iSkyProfileIndex;
};
static CUtlVector< SkyPresetCatalogEntry_t > s_PresetCatalog;

// Cached skybox texture sets (6 faces each) for Sky A and Sky B
struct SkyTextureSet_t
{
	char szLoadedName[64];
	ITexture *pFaces[6];
	bool bValid;
	bool bIsHDRCompressed; // true when loaded faces are Valve $hdrcompressedTexture (RGBS * 8.0)
};
static SkyTextureSet_t s_SkyTexA;
static SkyTextureSet_t s_SkyTexB;

// Cached materials: HL2RPM_FPLUS_SKY (primary crossfade shader) + UnlitGeneric fallback per face
static IMaterial *s_pMatFPlusSky = NULL;
static IMaterial *s_pMatFallbackFace[6] = { NULL, NULL, NULL, NULL, NULL, NULL };
static bool s_bSkyMaterialsCreated = false;
static bool s_bFPlusSkyShaderAvailable = false;

// Availability cache for fplus_* skyboxes on disk so we never hit filesystem every frame
static int s_FPlusAvailable[32]; // -1 = unknown, 0 = missing, 1 = exists

// ---------------------------------------------------------------------------
// Lightweight JSON manifest parser (reads manifest.json if present)
// ---------------------------------------------------------------------------
static bool ExtractJsonFloat( const char *pObjStart, const char *pObjEnd, const char *pszKey, float &outVal )
{
	char szPat[64];
	Q_snprintf( szPat, sizeof( szPat ), "\"%s\"", pszKey );
	const char *p = strstr( pObjStart, szPat );
	if ( !p || p >= pObjEnd )
		return false;
	p += Q_strlen( szPat );
	while ( p < pObjEnd && ( *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ':' ) )
		++p;
	if ( p >= pObjEnd )
		return false;
	char *pEnd = NULL;
	float v = (float)strtod( p, &pEnd );
	if ( pEnd == p )
		return false;
	outVal = v;
	return true;
}

static bool ExtractJsonLinearRGB( const char *pObjStart, const char *pObjEnd, const char *pszColorKey, Vector &outRGB )
{
	char szPat[64];
	Q_snprintf( szPat, sizeof( szPat ), "\"%s\"", pszColorKey );
	const char *p = strstr( pObjStart, szPat );
	if ( !p || p >= pObjEnd )
		return false;
	const char *pBrace = strchr( p, '{' );
	if ( !pBrace || pBrace >= pObjEnd )
		return false;
	const char *pBraceEnd = strchr( pBrace, '}' );
	if ( !pBraceEnd || pBraceEnd > pObjEnd )
		return false;

	const char *pLin = strstr( pBrace, "\"linear\"" );
	if ( !pLin || pLin >= pBraceEnd )
		return false;
	const char *pBr = strchr( pLin, '[' );
	if ( !pBr || pBr >= pBraceEnd )
		return false;

	float r = 0.0f, g = 0.0f, b = 0.0f;
	if ( sscanf( pBr + 1, " %f , %f , %f", &r, &g, &b ) == 3 )
	{
		outRGB.Init( clamp( r, 0.0f, 4.0f ), clamp( g, 0.0f, 4.0f ), clamp( b, 0.0f, 4.0f ) );
		return true;
	}
	return false;
}

static bool ExtractJsonString( const char *pObjStart, const char *pObjEnd, const char *pszKey, char *pszOut, int nOutSize )
{
	if ( !pszOut || nOutSize <= 0 )
		return false;
	pszOut[0] = '\0';
	char szPat[64];
	Q_snprintf( szPat, sizeof( szPat ), "\"%s\"", pszKey );
	const char *p = strstr( pObjStart, szPat );
	if ( !p || p >= pObjEnd )
		return false;
	p += Q_strlen( szPat );
	while ( p < pObjEnd && ( *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ':' ) )
		++p;
	if ( p >= pObjEnd || *p != '"' )
		return false;
	++p;
	int n = 0;
	while ( p < pObjEnd && *p != '"' && n < nOutSize - 1 )
	{
		if ( *p == '\\' && ( p + 1 ) < pObjEnd )
			++p;
		pszOut[n++] = *p++;
	}
	pszOut[n] = '\0';
	return n > 0;
}

static bool ExtractJsonBool( const char *pObjStart, const char *pObjEnd, const char *pszKey, bool &outVal )
{
	char szPat[64];
	Q_snprintf( szPat, sizeof( szPat ), "\"%s\"", pszKey );
	const char *p = strstr( pObjStart, szPat );
	if ( !p || p >= pObjEnd )
		return false;
	p += Q_strlen( szPat );
	while ( p < pObjEnd && ( *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ':' ) )
		++p;
	if ( p + 4 <= pObjEnd && !Q_strncmp( p, "true", 4 ) )
	{
		outVal = true;
		return true;
	}
	if ( p + 5 <= pObjEnd && !Q_strncmp( p, "false", 5 ) )
	{
		outVal = false;
		return true;
	}
	return false;
}

// Finds matching closing delimiter ('}' for '{', ']' for '[') skipping quoted strings
static const char *FindMatchingDelim( const char *pOpen, const char *pLimit, char openCh, char closeCh )
{
	if ( !pOpen || pOpen >= pLimit || *pOpen != openCh )
		return NULL;
	int depth = 0;
	bool bInStr = false;
	for ( const char *p = pOpen; p < pLimit; ++p )
	{
		const char c = *p;
		if ( bInStr )
		{
			if ( c == '\\' && ( p + 1 ) < pLimit )
				++p;
			else if ( c == '"' )
				bInStr = false;
			continue;
		}
		if ( c == '"' )
		{
			bInStr = true;
		}
		else if ( c == openCh )
		{
			++depth;
		}
		else if ( c == closeCh )
		{
			--depth;
			if ( depth == 0 )
				return p;
		}
	}
	return NULL;
}

// Finds direct child object `"pszKey": { ... }` at top level of parent `{ pObjStart .. pObjEnd }`
static bool FindDirectChildObject( const char *pObjStart, const char *pObjEnd, const char *pszKey, const char *&outStart, const char *&outEnd )
{
	outStart = NULL;
	outEnd = NULL;
	if ( !pObjStart || pObjStart >= pObjEnd || *pObjStart != '{' )
		return false;

	const int keyLen = Q_strlen( pszKey );
	int depth = 0;
	bool bInStr = false;
	for ( const char *p = pObjStart; p < pObjEnd; ++p )
	{
		const char c = *p;
		if ( bInStr )
		{
			if ( c == '\\' && ( p + 1 ) < pObjEnd )
				++p;
			else if ( c == '"' )
				bInStr = false;
			continue;
		}
		if ( c == '{' || c == '[' )
		{
			++depth;
		}
		else if ( c == '}' || c == ']' )
		{
			--depth;
		}
		else if ( c == '"' )
		{
			if ( depth == 1 && ( p + 1 + keyLen ) < pObjEnd &&
				!Q_strncmp( p + 1, pszKey, keyLen ) && p[1 + keyLen] == '"' )
			{
				const char *q = p + 2 + keyLen;
				while ( q < pObjEnd && ( *q == ' ' || *q == '\t' || *q == '\r' || *q == '\n' || *q == ':' ) )
					++q;
				if ( q < pObjEnd && *q == '{' )
				{
					const char *qEnd = FindMatchingDelim( q, pObjEnd, '{', '}' );
					if ( qEnd )
					{
						outStart = q;
						outEnd = qEnd + 1;
						return true;
					}
				}
			}
			bInStr = true;
		}
	}
	return false;
}

static int StockSlotFromName( const char *pszSlotName )
{
	if ( !pszSlotName || !pszSlotName[0] )
		return STOCKSLOT_DAY;
	for ( int i = 0; i < STOCKSLOT_COUNT; ++i )
	{
		if ( !Q_stricmp( pszSlotName, s_pszStockSlotKeys[i] ) )
			return i;
	}
	return STOCKSLOT_DAY;
}

static void FillDefaultPhotometricsForStockSlot( StockFamilySlotInfo_t &slot, int iSlotIdx, int iProfileIdx )
{
	if ( slot.bIsStockOriginal && iProfileIdx != SKYPROFILE_NONE )
	{
		const SkyProfile_t &prof = SkyProfile_Get( iProfileIdx );
		const bool bMoonlit = ( ( prof.uFlags & SKYPROF_MOONLIT_NIGHT ) != 0 );
		const float flAmbBase = bMoonlit ? 0.045f : ( 0.28f * prof.flSkyBrightness );
		slot.vecZenithLin.Init(
			prof.flZenithTint[0] * flAmbBase,
			prof.flZenithTint[1] * flAmbBase,
			prof.flZenithTint[2] * flAmbBase );
		slot.vecHorizonLin.Init(
			prof.flHorizonTint[0] * flAmbBase * 1.45f,
			prof.flHorizonTint[1] * flAmbBase * 1.45f,
			prof.flHorizonTint[2] * flAmbBase * 1.45f );
		slot.vecFogLin.Init(
			prof.flFogTint[0] * flAmbBase * 1.35f,
			prof.flFogTint[1] * flAmbBase * 1.35f,
			prof.flFogTint[2] * flAmbBase * 1.35f );
		slot.vecGroundLin = slot.vecHorizonLin * 0.36f;
		slot.bHasPhotometrics = true;
		return;
	}

	// Fallback photometrics matching the canonical fplus_* time-of-day archetype
	static const int s_SlotRefFPlus[STOCKSLOT_COUNT] = { 0, 1, 3, 5, 11 }; // night, dawn, noon, sunset, storm_day
	const FPlusSkyEntry_t &ref = s_FPlusSkies[ s_SlotRefFPlus[ clamp( iSlotIdx, 0, STOCKSLOT_COUNT - 1 ) ] ];
	slot.vecZenithLin = ref.vecZenithLin;
	slot.vecHorizonLin = ref.vecHorizonLin;
	slot.vecFogLin = ref.vecFogLin;
	slot.vecGroundLin = ref.vecGroundLin;
	slot.bHasPhotometrics = true;
}

static void ParseStockFamiliesManifestBuffer( const char *pBuf )
{
	s_nStockFamilyCount = 0;
	if ( !pBuf || !pBuf[0] )
		return;

	const char *pBufEnd = pBuf + Q_strlen( pBuf );
	const char *pFamKey = strstr( pBuf, "\"families\"" );
	if ( !pFamKey )
		return;
	const char *pArrStart = strchr( pFamKey, '[' );
	if ( !pArrStart )
		return;
	const char *pArrEnd = FindMatchingDelim( pArrStart, pBufEnd, '[', ']' );
	if ( !pArrEnd )
		return;

	static const float s_DefaultSlotHour[STOCKSLOT_COUNT] = { 0.0f, 5.5f, 12.0f, 18.2f, 15.0f };
	int nCompleteFamilies = 0;
	int nRepaintSlotsLoaded = 0;

	const char *pCur = pArrStart + 1;
	while ( pCur < pArrEnd && s_nStockFamilyCount < kMaxStockFamilies )
	{
		while ( pCur < pArrEnd && *pCur != '{' )
			++pCur;
		if ( pCur >= pArrEnd )
			break;
		const char *pObjEnd = FindMatchingDelim( pCur, pArrEnd, '{', '}' );
		if ( !pObjEnd )
			break;

		StockSkyFamily_t &fam = s_StockFamilies[s_nStockFamilyCount];
		Q_memset( &fam, 0, sizeof( fam ) );

		if ( ExtractJsonString( pCur, pObjEnd + 1, "stockSky", fam.szStockSky, sizeof( fam.szStockSky ) ) )
		{
			float flProfIdx = 0.0f;
			if ( ExtractJsonFloat( pCur, pObjEnd + 1, "profileIndex", flProfIdx ) )
				fam.iProfileIndex = (int)( flProfIdx + 0.5f );
			else
				fam.iProfileIndex = SkyProfile_FindByName( fam.szStockSky );

			char szNative[32] = "";
			ExtractJsonString( pCur, pObjEnd + 1, "nativeSlot", szNative, sizeof( szNative ) );
			fam.iNativeSlot = StockSlotFromName( szNative );

			const char *pSlotsStart = NULL, *pSlotsEnd = NULL;
			if ( FindDirectChildObject( pCur, pObjEnd + 1, "slots", pSlotsStart, pSlotsEnd ) )
			{
				for ( int s = 0; s < STOCKSLOT_COUNT; ++s )
				{
					StockFamilySlotInfo_t &si = fam.slots[s];
					si.flHour = s_DefaultSlotHour[s];

					const char *pSlotObjS = NULL, *pSlotObjE = NULL;
					if ( FindDirectChildObject( pSlotsStart, pSlotsEnd, s_pszStockSlotKeys[s], pSlotObjS, pSlotObjE ) )
					{
						if ( ExtractJsonString( pSlotObjS, pSlotObjE, "skyname", si.szSkyName, sizeof( si.szSkyName ) ) )
						{
							ExtractJsonBool( pSlotObjS, pSlotObjE, "isStockOriginal", si.bIsStockOriginal );
							ExtractJsonFloat( pSlotObjS, pSlotObjE, "hour", si.flHour );
							ExtractJsonFloat( pSlotObjS, pSlotObjE, "sunYawDeg", si.flSunYawDeg );
							ExtractJsonFloat( pSlotObjS, pSlotObjE, "sunElevDeg", si.flSunElevDeg );

							bool bZ = ExtractJsonLinearRGB( pSlotObjS, pSlotObjE, "zenithRGB", si.vecZenithLin );
							bool bH = ExtractJsonLinearRGB( pSlotObjS, pSlotObjE, "horizonRGB", si.vecHorizonLin );
							bool bF = ExtractJsonLinearRGB( pSlotObjS, pSlotObjE, "fogRGB", si.vecFogLin );
							bool bG = ExtractJsonLinearRGB( pSlotObjS, pSlotObjE, "groundRGB", si.vecGroundLin );
							si.bHasPhotometrics = ( bZ && bH && bF );
							if ( !bG && bH )
								si.vecGroundLin = si.vecHorizonLin * 0.36f;

							if ( !g_pFullFileSystem || SkyboxVTFExists( si.szSkyName ) )
							{
								si.bPresent = true;
								if ( !si.bHasPhotometrics )
									FillDefaultPhotometricsForStockSlot( si, s, fam.iProfileIndex );
								if ( !si.bIsStockOriginal )
									++nRepaintSlotsLoaded;
							}
						}
					}

					// Opportunistic disk detection for freshly dropped fplus_<stock>_<slot> VTFs
					if ( !si.bPresent && g_pFullFileSystem )
					{
						char szCand[64];
						Q_snprintf( szCand, sizeof( szCand ), "fplus_%s_%s", fam.szStockSky, s_pszStockSlotKeys[s] );
						if ( SkyboxVTFExists( szCand ) )
						{
							Q_strncpy( si.szSkyName, szCand, sizeof( si.szSkyName ) );
							si.bIsStockOriginal = false;
							si.flHour = s_DefaultSlotHour[s];
							si.bPresent = true;
							FillDefaultPhotometricsForStockSlot( si, s, fam.iProfileIndex );
							++nRepaintSlotsLoaded;
						}
					}
				}
			}

			int nPresentCount = 0;
			int nRepaintedCount = 0;
			for ( int s = 0; s < STOCKSLOT_COUNT; ++s )
			{
				if ( fam.slots[s].bPresent )
				{
					++nPresentCount;
					if ( !fam.slots[s].bIsStockOriginal )
						++nRepaintedCount;
				}
			}
			fam.bHasRepaintedVariants = ( nPresentCount >= 2 && nRepaintedCount >= 1 );
			if ( fam.bHasRepaintedVariants )
				++nCompleteFamilies;

			++s_nStockFamilyCount;
		}

		pCur = pObjEnd + 1;
	}

	if ( s_nStockFamilyCount > 0 )
	{
		Msg( "[HL2RPM Forward+ Sky] Loaded %d stock skybox families (%d active with %d repainted ToD/storm variants on disk).\n",
			s_nStockFamilyCount, nCompleteFamilies, nRepaintSlotsLoaded );
	}
}

static void LoadStockFamiliesManifest()
{
	s_nStockFamilyCount = 0;
	bool bLoaded = false;

	// 1. Game filesystem path ("materials/skybox/fplus_stock_families_manifest.json")
	if ( g_pFullFileSystem )
	{
		FileHandle_t fh = g_pFullFileSystem->Open( "materials/skybox/fplus_stock_families_manifest.json", "rb", "GAME" );
		if ( fh )
		{
			const int nSize = g_pFullFileSystem->Size( fh );
			if ( nSize > 0 && nSize < 4 * 1024 * 1024 )
			{
				char *pBuf = new char[nSize + 1];
				g_pFullFileSystem->Read( pBuf, nSize, fh );
				pBuf[nSize] = '\0';
				ParseStockFamiliesManifestBuffer( pBuf );
				delete[] pBuf;
				bLoaded = true;
			}
			g_pFullFileSystem->Close( fh );
		}
	}

	// 2. Fallback to dev workspace manifest
	if ( !bLoaded )
	{
		FILE *fp = fopen( "e:\\SourceModding\\HL2RPMSOURCE\\fplus_skyboxes\\fplus_stock_families_manifest.json", "rb" );
		if ( fp )
		{
			fseek( fp, 0, SEEK_END );
			long nSize = ftell( fp );
			fseek( fp, 0, SEEK_SET );
			if ( nSize > 0 && nSize < 4 * 1024 * 1024 )
			{
				char *pBuf = new char[nSize + 1];
				size_t nRead = fread( pBuf, 1, (size_t)nSize, fp );
				pBuf[nRead] = '\0';
				ParseStockFamiliesManifestBuffer( pBuf );
				delete[] pBuf;
			}
			fclose( fp );
		}
	}
}

static int FindStockFamilyForSkyName( const char *pszSkyName )
{
	if ( !pszSkyName || !pszSkyName[0] || s_nStockFamilyCount <= 0 )
		return -1;

	char szClean[64];
	Q_strncpy( szClean, pszSkyName, sizeof( szClean ) );
	const int nLen = Q_strlen( szClean );
	if ( nLen > 4 && !Q_stricmp( szClean + nLen - 4, "_hdr" ) )
		szClean[nLen - 4] = '\0';

	for ( int i = 0; i < s_nStockFamilyCount; ++i )
	{
		if ( !Q_stricmp( s_StockFamilies[i].szStockSky, szClean ) )
			return i;
	}

	// Resolve alias via skybox_presets.h (e.g. sky_day01_01_background -> sky_day01_01)
	const int iProf = SkyProfile_FindByName( szClean );
	if ( iProf != SKYPROFILE_NONE )
	{
		const char *pszCanon = SkyProfile_Get( iProf ).pszCanonicalSky;
		for ( int i = 0; i < s_nStockFamilyCount; ++i )
		{
			if ( s_StockFamilies[i].iProfileIndex == iProf || !Q_stricmp( s_StockFamilies[i].szStockSky, pszCanon ) )
				return i;
		}
	}
	return -1;
}

static void ParseManifestBuffer( const char *pBuf )
{
	if ( !pBuf || !pBuf[0] )
		return;

	int nMatched = 0;
	for ( int i = 0; i < s_nFPlusSkyCount; ++i )
	{
		char szNeedle[96];
		Q_snprintf( szNeedle, sizeof( szNeedle ), "\"%s\"", s_FPlusSkies[i].pszSkyName );
		const char *pFound = strstr( pBuf, szNeedle );
		if ( !pFound )
			continue;

		// Walk back to enclosing '{' of this skybox entry, and forward to its matching '}'
		const char *pStart = pFound;
		int depth = 0;
		while ( pStart > pBuf )
		{
			if ( *pStart == '}' ) ++depth;
			else if ( *pStart == '{' )
			{
				if ( depth == 0 ) break;
				--depth;
			}
			--pStart;
		}
		if ( *pStart != '{' )
			continue;

		const char *pEnd = pStart + 1;
		depth = 1;
		while ( *pEnd && depth > 0 )
		{
			if ( *pEnd == '{' ) ++depth;
			else if ( *pEnd == '}' ) --depth;
			++pEnd;
		}
		if ( depth != 0 )
			continue;

		ExtractJsonFloat( pStart, pEnd, "sunYawDeg", s_FPlusSkies[i].flSunYawDeg );
		ExtractJsonFloat( pStart, pEnd, "sunElevDeg", s_FPlusSkies[i].flSunElevDeg );
		ExtractJsonFloat( pStart, pEnd, "hour", s_FPlusSkies[i].flHour );
		ExtractJsonLinearRGB( pStart, pEnd, "zenithRGB", s_FPlusSkies[i].vecZenithLin );
		ExtractJsonLinearRGB( pStart, pEnd, "horizonRGB", s_FPlusSkies[i].vecHorizonLin );
		ExtractJsonLinearRGB( pStart, pEnd, "fogRGB", s_FPlusSkies[i].vecFogLin );
		ExtractJsonLinearRGB( pStart, pEnd, "groundRGB", s_FPlusSkies[i].vecGroundLin );

		const char *pSharp = strstr( pStart, "\"hasSharpSunOrMoon\"" );
		if ( pSharp && pSharp < pEnd )
		{
			const char *pTrue = strstr( pSharp, "true" );
			const char *pFalse = strstr( pSharp, "false" );
			if ( pTrue && pTrue < pEnd && ( !pFalse || pTrue < pFalse ) )
				s_FPlusSkies[i].bHasSharpSun = true;
			else if ( pFalse && pFalse < pEnd )
				s_FPlusSkies[i].bHasSharpSun = false;
		}
		++nMatched;
	}

	if ( nMatched > 0 )
	{
		Msg( "[HL2RPM Forward+ Sky] Loaded manifest metadata for %d fplus_* skyboxes.\n", nMatched );
	}
}

void ForwardPlusSky_ReloadManifest()
{
	for ( int i = 0; i < ARRAYSIZE( s_FPlusAvailable ); ++i )
		s_FPlusAvailable[i] = -1;

	s_bManifestLoaded = false;

	// 1. Try game filesystem path first ("materials/skybox/fplus_manifest.json")
	if ( g_pFullFileSystem )
	{
		FileHandle_t fh = g_pFullFileSystem->Open( "materials/skybox/fplus_manifest.json", "rb", "GAME" );
		if ( fh )
		{
			const int nSize = g_pFullFileSystem->Size( fh );
			if ( nSize > 0 && nSize < 2 * 1024 * 1024 )
			{
				char *pBuf = new char[nSize + 1];
				g_pFullFileSystem->Read( pBuf, nSize, fh );
				pBuf[nSize] = '\0';
				ParseManifestBuffer( pBuf );
				delete[] pBuf;
				s_bManifestLoaded = true;
			}
			g_pFullFileSystem->Close( fh );
		}
	}

	// 2. Fallback to dev workspace manifest ("e:\SourceModding\HL2RPMSOURCE\fplus_skyboxes\manifest.json")
	if ( !s_bManifestLoaded )
	{
		FILE *fp = fopen( "e:\\SourceModding\\HL2RPMSOURCE\\fplus_skyboxes\\manifest.json", "rb" );
		if ( fp )
		{
			fseek( fp, 0, SEEK_END );
			long nSize = ftell( fp );
			fseek( fp, 0, SEEK_SET );
			if ( nSize > 0 && nSize < 2 * 1024 * 1024 )
			{
				char *pBuf = new char[nSize + 1];
				size_t nRead = fread( pBuf, 1, (size_t)nSize, fp );
				pBuf[nRead] = '\0';
				ParseManifestBuffer( pBuf );
				delete[] pBuf;
				s_bManifestLoaded = true;
			}
			fclose( fp );
		}
	}

	// 3. Load 32 repainted stock HL2 / LC / EP1 / EP2 skybox families manifest
	LoadStockFamiliesManifest();
	s_iMapStockFamilyIdx = FindStockFamilyForSkyName( s_szMapOriginalSky );
}

// ---------------------------------------------------------------------------
// Check skybox texture availability on disk & build catalog
// ---------------------------------------------------------------------------
static inline bool IsEngineHDRMode()
{
	return ( g_pMaterialSystemHardwareConfig != NULL )
		&& ( g_pMaterialSystemHardwareConfig->GetHDRType() != HDR_TYPE_NONE );
}

static inline bool IsFPlusRepaintName( const char *pszSkyName )
{
	return ( pszSkyName != NULL ) && !Q_strnicmp( pszSkyName, "fplus_", 6 );
}

static bool SkyboxVTFExists( const char *pszSkyName, bool *pOutIsHDR )
{
	if ( pOutIsHDR )
		*pOutIsHDR = false;
	if ( !pszSkyName || !pszSkyName[0] || !g_pFullFileSystem )
		return false;

	const int nLen = Q_strlen( pszSkyName );
	const bool bAlreadyHDRSuffix = ( nLen > 4 && !Q_stricmp( pszSkyName + nLen - 4, "_hdr" ) );
	const bool bPreferHDR = IsEngineHDRMode() && !IsFPlusRepaintName( pszSkyName ) && !bAlreadyHDRSuffix;

	char szPath[MAX_PATH];
	if ( bPreferHDR )
	{
		Q_snprintf( szPath, sizeof( szPath ), "materials/skybox/%s_hdrrt.vtf", pszSkyName );
		if ( g_pFullFileSystem->FileExists( szPath, "GAME" ) )
		{
			if ( pOutIsHDR )
				*pOutIsHDR = true;
			return true;
		}
	}

	Q_snprintf( szPath, sizeof( szPath ), "materials/skybox/%srt.vtf", pszSkyName );
	if ( g_pFullFileSystem->FileExists( szPath, "GAME" ) )
	{
		if ( pOutIsHDR )
			*pOutIsHDR = bAlreadyHDRSuffix;
		return true;
	}

	if ( !bAlreadyHDRSuffix )
	{
		Q_snprintf( szPath, sizeof( szPath ), "materials/skybox/%s_hdrrt.vtf", pszSkyName );
		if ( g_pFullFileSystem->FileExists( szPath, "GAME" ) )
		{
			if ( pOutIsHDR )
				*pOutIsHDR = true;
			return true;
		}
	}
	return false;
}

static bool IsFPlusSkyAvailable( int iIndex )
{
	if ( iIndex < 0 || iIndex >= s_nFPlusSkyCount )
		return false;
	if ( s_FPlusAvailable[iIndex] < 0 )
	{
		s_FPlusAvailable[iIndex] = SkyboxVTFExists( s_FPlusSkies[iIndex].pszSkyName ) ? 1 : 0;
	}
	return s_FPlusAvailable[iIndex] != 0;
}

static const char *ResolveEffectiveSkyName( int iFPlusIdx )
{
	if ( iFPlusIdx < 0 || iFPlusIdx >= s_nFPlusSkyCount )
		return "sky_day01_01";
	if ( IsFPlusSkyAvailable( iFPlusIdx ) )
		return s_FPlusSkies[iFPlusIdx].pszSkyName;
	return s_FPlusSkies[iFPlusIdx].pszStockFallback;
}

static void BuildPresetCatalog()
{
	s_PresetCatalog.Purge();

	// [0]: Dynamic Auto ToD x Weather
	{
		SkyPresetCatalogEntry_t item;
		Q_strncpy( item.szId, "auto", sizeof( item.szId ) );
		Q_strncpy( item.szDisplay, "Auto (Dynamic Time-of-Day x Weather)", sizeof( item.szDisplay ) );
		item.bIsCustomFPlus = false;
		item.iSkyProfileIndex = SKYPROFILE_NONE;
		s_PresetCatalog.AddToTail( item );
	}

	// [1..17]: Hand-crafted fplus_* ToD skyboxes
	for ( int i = 0; i < s_nFPlusSkyCount; ++i )
	{
		SkyPresetCatalogEntry_t item;
		Q_strncpy( item.szId, s_FPlusSkies[i].pszSkyName, sizeof( item.szId ) );
		Q_strncpy( item.szDisplay, s_FPlusSkies[i].pszDisplayName, sizeof( item.szDisplay ) );
		item.bIsCustomFPlus = true;
		item.iSkyProfileIndex = SKYPROFILE_NONE;
		s_PresetCatalog.AddToTail( item );
	}

	// [18..61]: All 44 stock HL2 / EP1 / EP2 / Lost Coast skyboxes from skybox_presets.h
	for ( int i = 0; i < (int)ARRAYSIZE( s_SkyProfileAliases ); ++i )
	{
		const SkyProfileAlias_t &alias = s_SkyProfileAliases[i];
		const SkyProfile_t &prof = SkyProfile_Get( alias.iProfile );
		SkyPresetCatalogEntry_t item;
		Q_strncpy( item.szId, alias.pszSkyBase, sizeof( item.szId ) );
		Q_snprintf( item.szDisplay, sizeof( item.szDisplay ), "[Stock] %s (%s)", alias.pszSkyBase, prof.pszName );
		item.bIsCustomFPlus = false;
		item.iSkyProfileIndex = alias.iProfile;
		s_PresetCatalog.AddToTail( item );
	}
}

// ---------------------------------------------------------------------------
// Skybox Texture Cache (6 faces per skybox)
// ---------------------------------------------------------------------------
static void ReleaseSkyTextureSet( SkyTextureSet_t &set )
{
	for ( int f = 0; f < 6; ++f )
	{
		if ( set.pFaces[f] )
		{
			set.pFaces[f]->DecrementReferenceCount();
			set.pFaces[f] = NULL;
		}
	}
	set.szLoadedName[0] = '\0';
	set.bValid = false;
	set.bIsHDRCompressed = false;
}

static bool EnsureSkyTextureSet( SkyTextureSet_t &set, const char *pszSkyName )
{
	if ( !materials || !pszSkyName || !pszSkyName[0] )
		return false;

	if ( set.bValid && !Q_stricmp( set.szLoadedName, pszSkyName ) )
		return true;

	ReleaseSkyTextureSet( set );

	bool bUseHDR = false;
	const bool bExists = SkyboxVTFExists( pszSkyName, &bUseHDR );
	const char *pszResolved = bExists ? pszSkyName : "sky_day01_01";
	if ( !bExists )
		SkyboxVTFExists( pszResolved, &bUseHDR );

	const int nResLen = Q_strlen( pszResolved );
	const bool bResolvedHasHDRSuffix = ( nResLen > 4 && !Q_stricmp( pszResolved + nResLen - 4, "_hdr" ) );
	bool bLoadedHDR = bUseHDR;
	bool bAllOk = true;
	for ( int f = 0; f < 6; ++f )
	{
		char szTexName[128];
		if ( bUseHDR && !bResolvedHasHDRSuffix )
			Q_snprintf( szTexName, sizeof( szTexName ), "skybox/%s_hdr%s", pszResolved, s_pszFaceSuffix[f] );
		else
			Q_snprintf( szTexName, sizeof( szTexName ), "skybox/%s%s", pszResolved, s_pszFaceSuffix[f] );

		ITexture *pTex = materials->FindTexture( szTexName, TEXTURE_GROUP_SKYBOX, false );
		if ( !pTex || pTex->IsError() )
		{
			// Fallback attempt without _hdr
			Q_snprintf( szTexName, sizeof( szTexName ), "skybox/%s%s", pszResolved, s_pszFaceSuffix[f] );
			pTex = materials->FindTexture( szTexName, TEXTURE_GROUP_SKYBOX, false );
			if ( bUseHDR && !bResolvedHasHDRSuffix )
				bLoadedHDR = false;
		}
		if ( pTex && !pTex->IsError() )
		{
			pTex->IncrementReferenceCount();
			set.pFaces[f] = pTex;
		}
		else
		{
			set.pFaces[f] = NULL;
			bAllOk = false;
		}
	}

	Q_strncpy( set.szLoadedName, pszSkyName, sizeof( set.szLoadedName ) );
	set.bValid = bAllOk;
	set.bIsHDRCompressed = bAllOk && bLoadedHDR;
	return bAllOk;
}

// Forward declaration for palette sky average helper used by DetectMapOriginalSky
static Vector EvaluatePaletteSkyAvg( float flHour, float flOvercast );

// ---------------------------------------------------------------------------
// Read original map worldspawn skyname & unclamped VRAD sun/ambient baseline
// ---------------------------------------------------------------------------
static void DetectMapOriginalSky()
{
	s_bMapSkyDetected = true;
	s_szDetectedMapPath[0] = '\0';
	s_szMapOriginalSky[0] = '\0';
	s_bMapIsStaticInterior = false;
	s_iMapOriginalProfile = SKYPROFILE_NONE;
	s_iMapStockFamilyIdx = -1;
	s_iOrigBaseWeatherPreset = WEATHER_FAIR;
	s_bHasOrigSun = false;
	s_vecOrigToSunDir.Init( 0.5f, 0.5f, 0.707f );
	s_vecOrigSunColorHDR.Init( 1.2f, 1.15f, 1.05f );
	s_vecOrigSkyAmbHDR.Init( 0.25f, 0.30f, 0.38f );
	s_vecNativePaletteAmb.Init( 0.35f, 0.42f, 0.50f );
	s_flOrigMapHour = 12.0f;
	s_flOrigSunYawDeg = 180.0f;
	s_flOrigSunElevDeg = 45.0f;
	s_flShiftAmount = 0.0f;
	s_bShouldUseStockValveSky = false;
	s_vecSkyAmbRatio.Init( 1.0f, 1.0f, 1.0f );
	s_flEnvToDScale = 1.0f;
	s_vecMapBaseSunColor.Init( 1.2f, 1.15f, 1.05f );
	s_vecMapBaseSkyAmb.Init( 0.25f, 0.30f, 0.38f );
	s_flMapAzimuthOffsetDeg = 0.0f;

	if ( modelinfo && g_pFullFileSystem )
	{
		const model_t *pWorld = modelinfo->GetModel( 1 );
		const char *pszMapPath = pWorld ? modelinfo->GetModelName( pWorld ) : NULL;
		if ( pszMapPath && pszMapPath[0] )
		{
			Q_strncpy( s_szDetectedMapPath, pszMapPath, sizeof( s_szDetectedMapPath ) );
			FileHandle_t fh = g_pFullFileSystem->Open( pszMapPath, "rb", "GAME" );
			if ( fh )
			{
				dheader_t hdr;
				if ( g_pFullFileSystem->Read( &hdr, sizeof( hdr ), fh ) == sizeof( hdr ) )
				{
					const lump_t &entLump = hdr.lumps[LUMP_ENTITIES];
					if ( entLump.filelen > 0 && entLump.filelen < 4 * 1024 * 1024 )
					{
						char *pEntBuf = new char[entLump.filelen + 1];
						g_pFullFileSystem->Seek( fh, entLump.fileofs, FILESYSTEM_SEEK_HEAD );
						g_pFullFileSystem->Read( pEntBuf, entLump.filelen, fh );
						pEntBuf[entLump.filelen] = '\0';
						SkyProfile_ParseWorldspawnSkyname( pEntBuf, s_szMapOriginalSky, sizeof( s_szMapOriginalSky ) );
						delete[] pEntBuf;
					}
				}
				g_pFullFileSystem->Close( fh );
			}
		}
	}

	if ( !s_szMapOriginalSky[0] )
	{
		ConVarRef svSky( "sv_skyname" );
		if ( svSky.IsValid() && svSky.GetString()[0] )
			Q_strncpy( s_szMapOriginalSky, svSky.GetString(), sizeof( s_szMapOriginalSky ) );
	}

	s_iMapOriginalProfile = SkyProfile_FindByName( s_szMapOriginalSky );
	s_bMapIsStaticInterior = SkyProfile_IsStaticInterior( s_szMapOriginalSky );
	s_iMapStockFamilyIdx = FindStockFamilyForSkyName( s_szMapOriginalSky );

	// Determine map's canonical native hour & base weather preset from skybox_presets.h / stock family manifest
	if ( s_iMapOriginalProfile != SKYPROFILE_NONE )
	{
		const SkyProfile_t &prof = SkyProfile_Get( s_iMapOriginalProfile );
		s_flOrigMapHour = Wrap24( prof.flStartHour );
		s_iOrigBaseWeatherPreset = prof.iBaseWeatherPreset;
		s_flOrigSunYawDeg = prof.flSunYawDeg;
		s_flOrigSunElevDeg = prof.flSunElevDeg;
		if ( ( prof.uFlags & SKYPROF_USE_SUN_DIR ) != 0 )
		{
			s_flMapAzimuthOffsetDeg = AngleNormalize( prof.flSunYawDeg - ( s_flOrigMapHour / 24.0f ) * 360.0f );
		}
	}
	else if ( s_iMapStockFamilyIdx >= 0 && s_iMapStockFamilyIdx < s_nStockFamilyCount )
	{
		const StockSkyFamily_t &fam = s_StockFamilies[s_iMapStockFamilyIdx];
		const int iNat = clamp( fam.iNativeSlot, 0, STOCKSLOT_COUNT - 1 );
		if ( fam.slots[iNat].bPresent )
			s_flOrigMapHour = Wrap24( fam.slots[iNat].flHour );
	}

	// Capture map's EXACT UNCLAMPED sun direction, sun HDR radiance & sky ambient from LUMP_WORLDLIGHTS(_HDR)
	// Note: CWorldLights::GetSunLight returns rawSunDir pointing FROM sun TOWARD ground (z < 0);
	//       negate to obtain unit vector TOWARD the sun (z > 0).
	if ( g_pWorldLights )
	{
		Vector rawSunDir, rawSunCol, rawSkyAmb;
		if ( g_pWorldLights->GetSunLight( rawSunDir, rawSunCol, &rawSkyAmb ) )
		{
			Vector toSun = -rawSunDir;
			if ( toSun.LengthSqr() > 1e-6f )
			{
				VectorNormalize( toSun );
				if ( toSun.z < 0.0f )
					toSun = -toSun;
				s_vecOrigToSunDir = toSun;
				s_flOrigSunYawDeg = RAD2DEG( atan2f( toSun.y, toSun.x ) );
				s_flOrigSunElevDeg = RAD2DEG( asinf( clamp( toSun.z, -1.0f, 1.0f ) ) );
				s_flMapAzimuthOffsetDeg = AngleNormalize( s_flOrigSunYawDeg - ( s_flOrigMapHour / 24.0f ) * 360.0f );
			}

			if ( LuminanceLin( rawSunCol ) > 0.005f )
			{
				s_bHasOrigSun = true;
				s_vecOrigSunColorHDR = rawSunCol;
				s_vecMapBaseSunColor = rawSunCol;
			}
			if ( LuminanceLin( rawSkyAmb ) > 0.005f )
			{
				s_vecOrigSkyAmbHDR = rawSkyAmb;
				s_vecMapBaseSkyAmb = rawSkyAmb;
			}
		}
	}

	// Precompute palette sky average at the map's native hour so vecSkyAmbRatio starts at exact (1,1,1) with zero pop
	s_vecNativePaletteAmb = EvaluatePaletteSkyAvg( s_flOrigMapHour, 0.0f );
	s_vecNativePaletteAmb.x = Max( s_vecNativePaletteAmb.x, 0.02f );
	s_vecNativePaletteAmb.y = Max( s_vecNativePaletteAmb.y, 0.02f );
	s_vecNativePaletteAmb.z = Max( s_vecNativePaletteAmb.z, 0.02f );

	Msg( "[HL2RPM Forward+ Sky] Map sky='%s' profile=%d interior=%d nativeHour=%.2f hasOrigSun=%d origSun=(%.2f,%.2f,%.2f) dir=(%.3f,%.3f,%.3f) stockFamily=%d(%s)\n",
		s_szMapOriginalSky[0] ? s_szMapOriginalSky : "(none)",
		s_iMapOriginalProfile, s_bMapIsStaticInterior ? 1 : 0,
		s_flOrigMapHour, s_bHasOrigSun ? 1 : 0,
		s_vecOrigSunColorHDR.x, s_vecOrigSunColorHDR.y, s_vecOrigSunColorHDR.z,
		s_vecOrigToSunDir.x, s_vecOrigToSunDir.y, s_vecOrigToSunDir.z,
		s_iMapStockFamilyIdx,
		( s_iMapStockFamilyIdx >= 0 && s_StockFamilies[s_iMapStockFamilyIdx].bHasRepaintedVariants )
			? s_StockFamilies[s_iMapStockFamilyIdx].szStockSky : "fallback_fplus" );
}

static void EnsureMapOriginalSkyDetected()
{
	if ( !s_bSkyInitialized )
		ForwardPlusSky_Init();

	const char *pszCurMap = NULL;
	if ( modelinfo )
	{
		const model_t *pWorld = modelinfo->GetModel( 1 );
		pszCurMap = pWorld ? modelinfo->GetModelName( pWorld ) : NULL;
	}
	if ( !s_bMapSkyDetected || ( pszCurMap && pszCurMap[0] && Q_stricmp( pszCurMap, s_szDetectedMapPath ) != 0 ) )
	{
		DetectMapOriginalSky();
	}
}

// ---------------------------------------------------------------------------
// Sun/Moon arc & physical lighting evaluation for any (flHour, flOvercast)
// ---------------------------------------------------------------------------
static void ComputeSunMoonForHour( float flHour, float flAzimuthOffsetDeg, Vector &outSunDir, float &outSunAltDeg, Vector &outMoonDir, float &outNightFactor )
{
	flHour = Wrap24( flHour );

	// Broad sunrise/sunset span (05:15..18:45) so GI/PCC ToD bake slots at Dawn (05:30)
	// and Sunset (18:15) always receive warm positive-elevation direct sun bounce;
	// live frame rendering uses the exact C_WeatherSystem/CDeferredLightGlobal sun vector.
	const float flSunrise = 5.25f;
	const float flSunset = 18.75f;

	const float flMaxAlt = 60.0f;
	const float flTwilight = 1.25f;
	const float flNightAlt = -12.0f;

	float flAltDeg = 0.0f;
	if ( flHour >= flSunrise && flHour <= flSunset )
	{
		const float day01 = clamp( ( flHour - flSunrise ) / ( flSunset - flSunrise ), 0.0f, 1.0f );
		flAltDeg = sinf( day01 * M_PI_F ) * flMaxAlt;
	}
	else
	{
		const float delta = ( flHour < flSunrise ) ? ( flSunrise - flHour ) : ( flHour - flSunset );
		const float x = SmoothStep01( delta / flTwilight );
		flAltDeg = Lerp( x, 0.0f, flNightAlt );
	}

	const float flAzimuthDeg = flAzimuthOffsetDeg + ( flHour / 24.0f ) * 360.0f;
	outSunDir = DirFromYawElevDeg( flAzimuthDeg, flAltDeg );
	outSunAltDeg = flAltDeg;
	outNightFactor = SmoothStep01( ( -flAltDeg - 2.0f ) / 6.0f );

	// Matches C_WeatherSystem::UpdateCelestial() moon arc
	float flMoonPhase = ( flHour - 18.0f ) / 12.0f;
	if ( flMoonPhase < -0.5f )
		flMoonPhase += 2.0f;
	const float flMoonAlt = sinf( flMoonPhase * M_PI_F ) * 56.0f;
	const float flMoonYaw = flAzimuthDeg + 165.0f;
	outMoonDir = DirFromYawElevDeg( flMoonYaw, flMoonAlt );
}

// Unified physical direct sun/moon radiance from ACTUAL solar elevation & moon vector
// Guarantees rich golden/crimson dawn & sunset direct light (zero twilight dead-zone!)
static void ComputeDirectSunMoonLighting(
	const Vector &sunDir,
	float flSunAltDeg,
	const Vector &moonDir,
	float flNight,
	float flOvercastForSun,
	Vector &outLightDir,
	Vector &outLightColor,
	bool &outCastsShadows )
{
	flOvercastForSun = clamp( flOvercastForSun, 0.0f, 1.0f );
	const float flOvercastSunScale = Lerp( flOvercastForSun, 1.0f, 0.24f );
	// Anchor daylight sun energy to map's unclamped VRAD HDR sun radiance so env_tonemap_controller exposure stays consistent
	const float flBaseSunLum = s_bHasOrigSun
		? Max( LuminanceLin( s_vecOrigSunColorHDR ), 0.35f )
		: Max( LuminanceLin( s_vecMapBaseSunColor ), 1.25f );
	// Cap moonlight baseline so bright daytime HDR maps (e.g. d2_coast_01 lum ~5.5) keep genuinely dark, moody nights
	const float flMoonBaseLum = clamp( flBaseSunLum, 0.40f, 1.20f );

	// Sun stays actively lit across golden hour & low horizon (elev >= -2.0 deg -> full at +6 deg)
	const float flSunVis = SmoothStep01( ( flSunAltDeg + 2.5f ) / 8.5f );
	// Moonlight hands off seamlessly as sun drops below horizon (zero dead-zone!)
	const float flMoonBlend = Max( flNight, SmoothStep01( ( -flSunAltDeg + 0.5f ) / 4.5f ) );
	const float flMoonUp = SmoothStep01( ( moonDir.z - 0.02f ) / 0.16f );

	if ( flSunVis >= 0.08f )
	{
		outLightDir = sunDir;
		if ( outLightDir.z < 0.045f )
		{
			outLightDir.z = 0.045f;
			VectorNormalize( outLightDir );
		}

		Vector sunTint = Weather_SunlightColor( Max( flSunAltDeg, 0.5f ), 0.0f, 1.0f + flOvercastForSun * 0.6f );
		// Preserve vivid golden-amber / crimson hue without collapsing luminance at grazing dawn/sunset angles
		const float flTwilightWarm = clamp( ( 10.0f - flSunAltDeg ) / 11.0f, 0.0f, 1.0f );
		sunTint.x = Lerp( flTwilightWarm, sunTint.x, Max( sunTint.x, 1.0f ) );
		sunTint.y = Lerp( flTwilightWarm, sunTint.y, clamp( sunTint.y * 0.85f + 0.26f, 0.24f, 0.72f ) );
		sunTint.z = Lerp( flTwilightWarm, sunTint.z, clamp( sunTint.z * 0.55f + 0.07f, 0.06f, 0.34f ) );
		const float flTintLum = LuminanceLin( sunTint );
		if ( flTintLum > 1e-4f )
		{
			sunTint /= flTintLum; // unit luminance chromaticity so flDirectMag matches map's exact HDR sun scale
		}
		// Desaturate slightly under heavy overcast
		const float flSunL = LuminanceLin( sunTint );
		sunTint = Lerp( flOvercastForSun * 0.45f, sunTint, Vector( flSunL, flSunL, flSunL ) );

		// Smooth altitude energy curve anchored to the map's unclamped VRAD sun radiance
		const float flAltGain = Lerp( clamp( flSunAltDeg / 40.0f, 0.0f, 1.0f ), 0.58f, 1.05f );
		const float flDirectMag = flSunVis * flOvercastSunScale * flBaseSunLum * flAltGain;
		outLightColor = sunTint * flDirectMag;
		outCastsShadows = ( LuminanceLin( outLightColor ) > 0.03f );
	}
	else if ( flMoonBlend > 0.15f && moonDir.z > 0.02f )
	{
		outLightDir = moonDir;
		if ( outLightDir.z < 0.05f )
		{
			outLightDir.z = 0.05f;
			VectorNormalize( outLightDir );
		}
		const float flMoonStrength = flMoonBlend * flMoonUp * Lerp( flOvercastForSun, 0.13f, 0.035f ) * flMoonBaseLum;
		outLightColor = Vector( 0.54f, 0.70f, 1.00f ) * flMoonStrength;
		outCastsShadows = ( LuminanceLin( outLightColor ) > 0.015f );
	}
	else
	{
		// Deep twilight fallback (both sun and moon near horizon)
		outLightDir = ( moonDir.z > sunDir.z ) ? moonDir : sunDir;
		if ( outLightDir.z < 0.06f )
		{
			outLightDir.z = 0.06f;
			VectorNormalize( outLightDir );
		}
		outLightColor = Vector( 0.45f, 0.56f, 0.85f ) * ( 0.035f * flMoonBaseLum );
		outCastsShadows = false;
	}
}

static FPlusSkyCat_e CategoryFromWeatherPreset( int iWeatherPreset, float flOvercast )
{
	switch ( iWeatherPreset )
	{
	case WEATHER_THUNDERSTORM:
		return FPLUSSKY_CAT_STORM;
	case WEATHER_FOG:
		return FPLUSSKY_CAT_FOG;
	case WEATHER_SNOW:
		return FPLUSSKY_CAT_SNOW;
	case WEATHER_ASH:
		return FPLUSSKY_CAT_ASH;
	case WEATHER_OVERCAST:
	case WEATHER_OVERCAST_C17:
	case WEATHER_OVERCAST_HEAVY:
	case WEATHER_OVERCAST_AMBER:
	case WEATHER_OVERCAST_COASTAL:
	case WEATHER_OVERCAST_BROKEN:
	case WEATHER_DRIZZLE:
	case WEATHER_RAIN:
	case WEATHER_STRATOCUMULUS:
	case WEATHER_MISTY:
		return FPLUSSKY_CAT_OVERCAST;
	default:
		return ( flOvercast >= 0.60f ) ? FPLUSSKY_CAT_OVERCAST : FPLUSSKY_CAT_CLEAR;
	}
}

// Finds circularly bracketing keyframes in s_FPlusSkies[] for the given category & hour
static void PickCategoryKeyframes( FPlusSkyCat_e eCat, float flHour, int &outIdxA, int &outIdxB, float &outBlend )
{
	flHour = Wrap24( flHour );

	int indices[16];
	int nCount = 0;
	for ( int i = 0; i < s_nFPlusSkyCount && nCount < 16; ++i )
	{
		if ( s_FPlusSkies[i].eCategory == eCat )
			indices[nCount++] = i;
	}

	// Single-keyframe categories (fog/ash) pair with overcast day during daytime
	if ( eCat == FPLUSSKY_CAT_FOG )
	{
		// Pair fplus_fog_night (02:00) with fplus_overcast_day (11:30)
		int iDay = 9; // fplus_overcast_day
		if ( nCount < 16 )
			indices[nCount++] = iDay;
	}
	else if ( eCat == FPLUSSKY_CAT_ASH )
	{
		int iDay = 10; // fplus_overcast_sunset (brooding amber break)
		if ( nCount < 16 )
			indices[nCount++] = iDay;
	}

	if ( nCount == 0 )
	{
		outIdxA = outIdxB = 3; // fplus_clear_noon
		outBlend = 0.0f;
		return;
	}
	if ( nCount == 1 )
	{
		outIdxA = outIdxB = indices[0];
		outBlend = 0.0f;
		return;
	}

	// Insertion sort indices by flHour ascending
	for ( int i = 1; i < nCount; ++i )
	{
		int key = indices[i];
		int j = i - 1;
		while ( j >= 0 && s_FPlusSkies[indices[j]].flHour > s_FPlusSkies[key].flHour )
		{
			indices[j + 1] = indices[j];
			--j;
		}
		indices[j + 1] = key;
	}

	// Find bracketing pair on 24h circle
	int iPrev = nCount - 1;
	int iNext = 0;
	for ( int i = 0; i < nCount; ++i )
	{
		const int iNextCand = ( i + 1 ) % nCount;
		const float h0 = s_FPlusSkies[indices[i]].flHour;
		const float h1 = s_FPlusSkies[indices[iNextCand]].flHour;
		if ( iNextCand > i )
		{
			if ( flHour >= h0 && flHour <= h1 )
			{
				iPrev = i;
				iNext = iNextCand;
				break;
			}
		}
		else
		{
			// Wrap across midnight
			if ( flHour >= h0 || flHour <= h1 )
			{
				iPrev = i;
				iNext = iNextCand;
				break;
			}
		}
	}

	outIdxA = indices[iPrev];
	outIdxB = indices[iNext];

	const float hA = s_FPlusSkies[outIdxA].flHour;
	float hB = s_FPlusSkies[outIdxB].flHour;
	float hQ = flHour;
	if ( hB <= hA )
	{
		hB += 24.0f;
		if ( hQ < hA )
			hQ += 24.0f;
	}
	const float span = Max( hB - hA, 0.01f );
	outBlend = SmoothStep01( ( hQ - hA ) / span );
}

// Picks bracketing slots inside a repainted StockSkyFamily_t (00:00..24:00 + storm override)
// Keeps Valve's exact cloud positions & world alignment (yawRotA = yawRotB = 0.0f!).
static bool EvaluateStockFamilyCrossfade(
	const StockSkyFamily_t &fam,
	float flHour,
	float flOvercast,
	int iWeatherPreset,
	float flNightFactor,
	int &outSlotA,
	int &outSlotB,
	float &outBlend )
{
	if ( !fam.bHasRepaintedVariants )
		return false;

	flHour = Wrap24( flHour );
	flOvercast = clamp( flOvercast, 0.0f, 1.0f );

	// Canonical quadrant-clamped anchor hours guarantee monotonic 24h circular crossfade
	// even when a stock sky's native hour sits near an adjacent quadrant (e.g. sky_ep02_01 dawn @ 9.5h).
	struct DiurnalSlot_t { int iSlot; float flAnchorHour; };
	DiurnalSlot_t diurnal[4];
	int nDiurnal = 0;

	static const float s_MinH[4] = { 0.0f,  4.2f,  7.5f, 16.0f };
	static const float s_MaxH[4] = { 1.5f,  7.2f, 15.8f, 19.6f };
	static const float s_DefH[4] = { 0.0f,  5.5f, 12.0f, 18.2f };

	for ( int s = 0; s < 4; ++s )
	{
		if ( !fam.slots[s].bPresent )
			continue;
		float h = fam.slots[s].flHour;
		if ( s == STOCKSLOT_NIGHT )
		{
			// Keep midnight anchor cleanly at 0.0h (or wrap 22..24 -> 0.0h) for monotonic wrap
			h = ( h >= 21.0f || h <= 2.5f ) ? 0.0f : s_DefH[0];
		}
		else
		{
			h = clamp( h, s_MinH[s], s_MaxH[s] );
		}
		diurnal[nDiurnal].iSlot = s;
		diurnal[nDiurnal].flAnchorHour = h;
		++nDiurnal;
	}

	if ( nDiurnal == 0 )
	{
		if ( fam.slots[STOCKSLOT_STORM].bPresent )
		{
			outSlotA = outSlotB = STOCKSLOT_STORM;
			outBlend = 0.0f;
			return true;
		}
		return false;
	}

	if ( nDiurnal == 1 )
	{
		outSlotA = outSlotB = diurnal[0].iSlot;
		outBlend = 0.0f;
	}
	else
	{
		int iPrev = nDiurnal - 1;
		int iNext = 0;
		for ( int i = 0; i < nDiurnal; ++i )
		{
			const int iNextCand = ( i + 1 ) % nDiurnal;
			const float h0 = diurnal[i].flAnchorHour;
			const float h1 = diurnal[iNextCand].flAnchorHour;
			if ( iNextCand > i )
			{
				if ( flHour >= h0 && flHour <= h1 ) { iPrev = i; iNext = iNextCand; break; }
			}
			else
			{
				if ( flHour >= h0 || flHour <= h1 ) { iPrev = i; iNext = iNextCand; break; }
			}
		}

		outSlotA = diurnal[iPrev].iSlot;
		outSlotB = diurnal[iNext].iSlot;

		const float hA = diurnal[iPrev].flAnchorHour;
		float hB = diurnal[iNext].flAnchorHour;
		float hQ = flHour;
		if ( hB <= hA )
		{
			hB += 24.0f;
			if ( hQ < hA )
				hQ += 24.0f;
		}
		outBlend = SmoothStep01( ( hQ - hA ) / Max( hB - hA, 0.01f ) );
	}

	// Crossfade smoothly into the stock family's repainted STORM slot during thunderstorms / heavy rain / heavy overcast
	if ( fam.slots[STOCKSLOT_STORM].bPresent )
	{
		float flStormWeight = 0.0f;
		if ( iWeatherPreset == WEATHER_THUNDERSTORM )
		{
			// Keep midnight thunderstorms dark & stormy by blending Night -> Storm (max 0.50 at deep night, 1.0 by day)
			flStormWeight = Lerp( flNightFactor, 1.0f, 0.45f );
		}
		else if ( iWeatherPreset == WEATHER_RAIN || iWeatherPreset == WEATHER_OVERCAST_HEAVY )
		{
			flStormWeight = Lerp( flNightFactor, 0.85f, 0.30f );
		}
		else if ( flOvercast >= 0.55f )
		{
			flStormWeight = clamp( ( flOvercast - 0.55f ) / 0.40f, 0.0f, 0.78f ) * Lerp( flNightFactor, 1.0f, 0.30f );
		}

		if ( flStormWeight > 0.04f )
		{
			const int iDom = ( outBlend < 0.5f ) ? outSlotA : outSlotB;
			if ( flStormWeight >= 0.98f )
			{
				outSlotA = outSlotB = STOCKSLOT_STORM;
				outBlend = 0.0f;
			}
			else
			{
				outSlotA = iDom;
				outSlotB = STOCKSLOT_STORM;
				outBlend = flStormWeight;
			}
		}
	}

	return true;
}

bool DeferredReadSkyFamily( int profile, float hour, DeferredSkyFamily &out )
{
	COMPILE_TIME_ASSERT( (int)ART_COUNT == (int)STOCKSLOT_COUNT );
	const int index = ( profile > SKYPROFILE_NONE && profile < SKYPROFILE_COUNT )
		? FindStockFamilyForSkyName( SkyProfile_Get( profile ).pszCanonicalSky )
		: s_iMapStockFamilyIdx;
	if ( index < 0 || index >= s_nStockFamilyCount )
		return false;
	const StockSkyFamily_t &family = s_StockFamilies[index];
	// Use the same wrapping clock as Forward+. Storm intensity comes
	// from the interpolated weather, not a discrete target preset.
	if ( !EvaluateStockFamilyCrossfade( family, hour, 0, -1, 0, out.current, out.next, out.fraction ) )
		return false;
	out.native = family.iNativeSlot;
	for ( int i = 0; i < ART_COUNT; ++i )
		out.faceBase[i] = family.slots[i].bPresent ? family.slots[i].szSkyName : NULL;
	return out.native >= 0 && out.native < ART_COUNT && out.faceBase[out.native];
}

static Vector EvaluatePaletteSkyAvg( float flHour, float flOvercast )
{
	flHour = Wrap24( flHour );
	flOvercast = clamp( flOvercast, 0.0f, 1.0f );

	Vector sunDir, moonDir;
	float flSunAltDeg = 0.0f, flNight = 0.0f;
	ComputeSunMoonForHour( flHour, s_flMapAzimuthOffsetDeg, sunDir, flSunAltDeg, moonDir, flNight );

	Vector zen( 0.25f, 0.38f, 0.60f ), hor( 0.55f, 0.62f, 0.70f );
	bool bUsedStockFamily = false;
	if ( s_iMapStockFamilyIdx >= 0 && s_iMapStockFamilyIdx < s_nStockFamilyCount &&
		 s_StockFamilies[s_iMapStockFamilyIdx].bHasRepaintedVariants )
	{
		const StockSkyFamily_t &fam = s_StockFamilies[s_iMapStockFamilyIdx];
		int sA = STOCKSLOT_DAY, sB = STOCKSLOT_DAY;
		float fB = 0.0f;
		const int iPseudoWeather = ( flOvercast >= 0.75f ) ? WEATHER_OVERCAST_HEAVY : WEATHER_FAIR;
		if ( EvaluateStockFamilyCrossfade( fam, flHour, flOvercast, iPseudoWeather, flNight, sA, sB, fB ) )
		{
			zen = Lerp( fB, fam.slots[sA].vecZenithLin,  fam.slots[sB].vecZenithLin );
			hor = Lerp( fB, fam.slots[sA].vecHorizonLin, fam.slots[sB].vecHorizonLin );
			bUsedStockFamily = true;
		}
	}

	if ( !bUsedStockFamily )
	{
		int idxCA, idxCB, idxOA, idxOB;
		float blendC = 0.0f, blendO = 0.0f;
		PickCategoryKeyframes( FPLUSSKY_CAT_CLEAR, flHour, idxCA, idxCB, blendC );
		PickCategoryKeyframes( FPLUSSKY_CAT_OVERCAST, flHour, idxOA, idxOB, blendO );
		const Vector clearZen = Lerp( blendC, s_FPlusSkies[idxCA].vecZenithLin,  s_FPlusSkies[idxCB].vecZenithLin );
		const Vector clearHor = Lerp( blendC, s_FPlusSkies[idxCA].vecHorizonLin, s_FPlusSkies[idxCB].vecHorizonLin );
		const Vector ovZen    = Lerp( blendO, s_FPlusSkies[idxOA].vecZenithLin,  s_FPlusSkies[idxOB].vecZenithLin );
		const Vector ovHor    = Lerp( blendO, s_FPlusSkies[idxOA].vecHorizonLin, s_FPlusSkies[idxOB].vecHorizonLin );
		zen = Lerp( flOvercast, clearZen, ovZen );
		hor = Lerp( flOvercast, clearHor, ovHor );
	}

	return zen * 0.45f + hor * 0.55f;
}

bool ForwardPlusSky_GetLightingForToD(
	float flHour,
	float flOvercast,
	Vector &outLightDir,
	Vector &outLightColor,
	Vector &outSkyZenith,
	Vector &outSkyHorizon,
	Vector &outGround )
{
	flHour = Wrap24( flHour );
	flOvercast = clamp( flOvercast, 0.0f, 1.0f );

	Vector sunDir, moonDir;
	float flSunAltDeg = 0.0f, flNight = 0.0f;
	ComputeSunMoonForHour( flHour, s_flMapAzimuthOffsetDeg, sunDir, flSunAltDeg, moonDir, flNight );

	// Prefer the active map's repainted stock skybox family photometrics when available & unlocked
	bool bUsedStockFamily = false;
	if ( !r_forwardplus_sky_lock_original.GetBool() &&
		 s_iMapStockFamilyIdx >= 0 && s_iMapStockFamilyIdx < s_nStockFamilyCount &&
		 s_StockFamilies[s_iMapStockFamilyIdx].bHasRepaintedVariants )
	{
		const StockSkyFamily_t &fam = s_StockFamilies[s_iMapStockFamilyIdx];
		int sA = STOCKSLOT_DAY, sB = STOCKSLOT_DAY;
		float fB = 0.0f;
		const int iPseudoWeather = ( flOvercast >= 0.75f ) ? WEATHER_OVERCAST_HEAVY : WEATHER_FAIR;
		if ( EvaluateStockFamilyCrossfade( fam, flHour, flOvercast, iPseudoWeather, flNight, sA, sB, fB ) )
		{
			outSkyZenith  = Lerp( fB, fam.slots[sA].vecZenithLin,  fam.slots[sB].vecZenithLin );
			outSkyHorizon = Lerp( fB, fam.slots[sA].vecHorizonLin, fam.slots[sB].vecHorizonLin );
			outGround     = Lerp( fB, fam.slots[sA].vecGroundLin,  fam.slots[sB].vecGroundLin );
			bUsedStockFamily = true;
		}
	}

	if ( !bUsedStockFamily )
	{
		// Fallback: evaluate 17 hand-crafted fplus_* sky palette for both clear & overcast and blend by flOvercast
		int idxCA, idxCB, idxOA, idxOB;
		float blendC = 0.0f, blendO = 0.0f;
		PickCategoryKeyframes( FPLUSSKY_CAT_CLEAR, flHour, idxCA, idxCB, blendC );
		PickCategoryKeyframes( FPLUSSKY_CAT_OVERCAST, flHour, idxOA, idxOB, blendO );

		const Vector clearZen = Lerp( blendC, s_FPlusSkies[idxCA].vecZenithLin, s_FPlusSkies[idxCB].vecZenithLin );
		const Vector clearHor = Lerp( blendC, s_FPlusSkies[idxCA].vecHorizonLin, s_FPlusSkies[idxCB].vecHorizonLin );
		const Vector clearGnd = Lerp( blendC, s_FPlusSkies[idxCA].vecGroundLin, s_FPlusSkies[idxCB].vecGroundLin );

		const Vector ovZen = Lerp( blendO, s_FPlusSkies[idxOA].vecZenithLin, s_FPlusSkies[idxOB].vecZenithLin );
		const Vector ovHor = Lerp( blendO, s_FPlusSkies[idxOA].vecHorizonLin, s_FPlusSkies[idxOB].vecHorizonLin );
		const Vector ovGnd = Lerp( blendO, s_FPlusSkies[idxOA].vecGroundLin, s_FPlusSkies[idxOB].vecGroundLin );

		outSkyZenith  = Lerp( flOvercast, clearZen, ovZen );
		outSkyHorizon = Lerp( flOvercast, clearHor, ovHor );
		outGround     = Lerp( flOvercast, clearGnd, ovGnd );
	}

	// Direct sunlight vs moonlight via unified elevation-driven helper
	bool bDummyShadows = true;
	ComputeDirectSunMoonLighting( sunDir, flSunAltDeg, moonDir, flNight, flOvercast, outLightDir, outLightColor, bDummyShadows );

	// Ensure readable ambient fill floor on dusk/overcast without lifting starry night skies
	const float flMinAmb = Lerp( flNight, 0.14f, 0.008f );
	if ( LuminanceLin( outSkyZenith ) < flMinAmb )
	{
		const float scale = flMinAmb / Max( LuminanceLin( outSkyZenith ), 0.001f );
		outSkyZenith *= Min( scale, 3.0f );
	}
	if ( LuminanceLin( outSkyHorizon ) < flMinAmb * 0.9f )
	{
		const float scale = ( flMinAmb * 0.9f ) / Max( LuminanceLin( outSkyHorizon ), 0.001f );
		outSkyHorizon *= Min( scale, 3.0f );
	}

	return true;
}

// ---------------------------------------------------------------------------
// Preset Lookup Helper
// ---------------------------------------------------------------------------
static int FindFPlusSkyByName( const char *pszName )
{
	if ( !pszName || !pszName[0] )
		return -1;
	for ( int i = 0; i < s_nFPlusSkyCount; ++i )
	{
		if ( !Q_stricmp( pszName, s_FPlusSkies[i].pszSkyName ) )
			return i;
	}
	return -1;
}

static bool ResolvePresetString( const char *pszPreset, bool &outIsAuto, bool &outIsFPlus, int &outFPlusIdx, int &outStockProfile, char *pszOutStockName, int nStockNameSize )
{
	outIsAuto = true;
	outIsFPlus = false;
	outFPlusIdx = -1;
	outStockProfile = SKYPROFILE_NONE;
	pszOutStockName[0] = '\0';

	if ( !pszPreset || !pszPreset[0] || !Q_stricmp( pszPreset, "auto" ) || !Q_stricmp( pszPreset, "0" ) )
		return true;

	// Numeric catalog index shortcut
	if ( pszPreset[0] >= '1' && pszPreset[0] <= '9' )
	{
		char *pEnd = NULL;
		long idx = strtol( pszPreset, &pEnd, 10 );
		if ( pEnd && *pEnd == '\0' && idx >= 1 && idx < s_PresetCatalog.Count() )
		{
			pszPreset = s_PresetCatalog[(int)idx].szId;
		}
	}

	// "map" locks to the map's original BSP worldspawn skybox
	if ( !Q_stricmp( pszPreset, "map" ) && s_szMapOriginalSky[0] )
	{
		pszPreset = s_szMapOriginalSky;
	}

	// Check hand-crafted fplus_* skies
	const int iFP = FindFPlusSkyByName( pszPreset );
	if ( iFP >= 0 )
	{
		outIsAuto = false;
		outIsFPlus = true;
		outFPlusIdx = iFP;
		return true;
	}

	// Check all 44 stock HL2/EP1/EP2/Lost Coast aliases
	const int iProf = SkyProfile_FindByName( pszPreset );
	if ( iProf != SKYPROFILE_NONE )
	{
		outIsAuto = false;
		outIsFPlus = false;
		outStockProfile = iProf;
		// Normalize to base stock name (strip trailing _hdr); EnsureSkyTextureSet automatically
		// prefers *_hdr RGBS faces in HDR mode and sRGB faces in LDR mode.
		char szBase[64];
		Q_strncpy( szBase, pszPreset, sizeof( szBase ) );
		const int nLen = Q_strlen( szBase );
		if ( nLen > 4 && !Q_stricmp( szBase + nLen - 4, "_hdr" ) )
			szBase[nLen - 4] = '\0';

		if ( SkyboxVTFExists( szBase ) )
			Q_strncpy( pszOutStockName, szBase, nStockNameSize );
		else if ( SkyboxVTFExists( pszPreset ) )
			Q_strncpy( pszOutStockName, pszPreset, nStockNameSize );
		else
			Q_strncpy( pszOutStockName, SkyProfile_Get( iProf ).pszCanonicalSky, nStockNameSize );
		return true;
	}

	// Arbitrary custom skybox name on disk
	if ( SkyboxVTFExists( pszPreset ) )
	{
		outIsAuto = false;
		outIsFPlus = false;
		outStockProfile = SKYPROFILE_NONE;
		Q_strncpy( pszOutStockName, pszPreset, nStockNameSize );
		return true;
	}

	return false;
}

// ---------------------------------------------------------------------------
// Material setup & 6-Quad Skybox Cube Renderer
// ---------------------------------------------------------------------------
static void EnsureSkyMaterials()
{
	if ( s_bSkyMaterialsCreated || !materials )
		return;
	s_bSkyMaterialsCreated = true;

	// Primary Forward+ 2-skybox crossfade shader (implemented by @shader-dev as HL2RPM_FPLUS_SKY)
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_FPLUS_SKY" );
		pKV->SetInt( "$nofog", 1 );
		pKV->SetInt( "$ignorez", 1 );
		pKV->SetInt( "$nocull", 1 );
		s_pMatFPlusSky = materials->CreateMaterial( "__hl2rpm_fplus_sky", pKV );
		if ( s_pMatFPlusSky )
		{
			s_pMatFPlusSky->IncrementReferenceCount();
			s_pMatFPlusSky->Refresh();
			s_bFPlusSkyShaderAvailable = !s_pMatFPlusSky->IsErrorMaterial();
		}
	}

	// Fallback UnlitGeneric per-face material (renders cleanly even if HL2RPM_FPLUS_SKY is unavailable)
	for ( int f = 0; f < 6; ++f )
	{
		KeyValues *pKV = new KeyValues( "UnlitGeneric" );
		pKV->SetString( "$basetexture", "skybox/sky_day01_01rt" );
		pKV->SetInt( "$nofog", 1 );
		pKV->SetInt( "$ignorez", 1 );
		pKV->SetInt( "$nocull", 1 );
		s_pMatFallbackFace[f] = materials->CreateMaterial( VarArgs( "__hl2rpm_fplus_sky_fb_%d", f ), pKV );
		if ( s_pMatFallbackFace[f] )
		{
			s_pMatFallbackFace[f]->IncrementReferenceCount();
			s_pMatFallbackFace[f]->Refresh();
		}
	}
}

static void ShutdownSkyMaterials()
{
	if ( s_pMatFPlusSky )
	{
		s_pMatFPlusSky->DecrementReferenceCount();
		s_pMatFPlusSky = NULL;
	}
	for ( int f = 0; f < 6; ++f )
	{
		if ( s_pMatFallbackFace[f] )
		{
			s_pMatFallbackFace[f]->DecrementReferenceCount();
			s_pMatFallbackFace[f] = NULL;
		}
	}
	s_bSkyMaterialsCreated = false;
	s_bFPlusSkyShaderAvailable = false;
}

// Source Engine verified 6-face skybox cube geometry (matches engine/gl_warp.cpp & skybox_pipeline.py):
//   rt (+X): (+1, -s, +t),  bk (+Y): (+s, +1, +t),  lf (-X): (-1, +s, +t),
//   ft (-Y): (-s, -1, +t),  up (+Z): (-t, -s, +1),  dn (-Z): (+t, -s, -1)
// where u in [0,1] -> s = 2u-1, v in [0,1] -> t = 1-2v.
struct SkyFaceCorners_t
{
	Vector v[4]; // (u=0,v=0), (u=1,v=0), (u=1,v=1), (u=0,v=1)
};

static const SkyFaceCorners_t s_SkyCubeFaces[6] =
{
	// 0: rt (+X)
	{ { Vector(  1,  1,  1 ), Vector(  1, -1,  1 ), Vector(  1, -1, -1 ), Vector(  1,  1, -1 ) } },
	// 1: bk (+Y)
	{ { Vector( -1,  1,  1 ), Vector(  1,  1,  1 ), Vector(  1,  1, -1 ), Vector( -1,  1, -1 ) } },
	// 2: lf (-X)
	{ { Vector( -1, -1,  1 ), Vector( -1,  1,  1 ), Vector( -1,  1, -1 ), Vector( -1, -1, -1 ) } },
	// 3: ft (-Y)
	{ { Vector(  1, -1,  1 ), Vector( -1, -1,  1 ), Vector( -1, -1, -1 ), Vector(  1, -1, -1 ) } },
	// 4: up (+Z)
	{ { Vector( -1,  1,  1 ), Vector( -1, -1,  1 ), Vector(  1, -1,  1 ), Vector(  1,  1,  1 ) } },
	// 5: dn (-Z)
	{ { Vector(  1,  1, -1 ), Vector(  1, -1, -1 ), Vector( -1, -1, -1 ), Vector( -1,  1, -1 ) } },
};

static void SetMatTextureVar( IMaterial *pMat, const char *pszVar, ITexture *pTex )
{
	if ( !pMat || !pTex )
		return;
	bool bFound = false;
	IMaterialVar *pVar = pMat->FindVar( pszVar, &bFound, false );
	if ( bFound && pVar )
		pVar->SetTextureValue( pTex );
}

// 4-slot persistent texture-pointer ring so QUEUE_FIRE(CommitForwardPlusSkyTextures)
// never passes a dangling stack array under mat_queue_mode 2.
static ITexture *s_SkyTexRingA[4][FPLUS_SKYFACE_COUNT];
static ITexture *s_SkyTexRingB[4][FPLUS_SKYFACE_COUNT];
static int s_iSkyTexRingIdx = 0;

static void CommitSkyDataToShaderBridge( const ForwardPlus_SkyState_t &state, const Vector &rawHorizonFog, bool bCommitTextures, bool bHaveB )
{
	IDeferredExtension *pExt = GetDeferredExt();
	if ( !pExt )
		return;

	const bool bHDRMode = IsEngineHDRMode();
	// LDR sRGB repaints (fplus_*) peak at 1.0 linear; give daytime repaints gentle HDR headroom under HDR mode
	// so crossfades between Valve *_hdr plates (RGBS * 8.0) and fplus_* repaints stay seamless with zero exposure pop.
	const float flLDRDayHeadroom = bHDRMode
		? Lerp( state.flNightFactor, Lerp( state.flOvercast, 1.35f, 1.05f ), 1.00f )
		: 1.00f;

	forwardPlusSkyData_t sky;
	sky.flBlend = bHaveB ? clamp( state.flSkyBlend, 0.0f, 1.0f ) : 0.0f;
	sky.flYawRotA_Deg = state.flYawRotA_Deg;
	sky.flYawRotB_Deg = state.flYawRotB_Deg;
	sky.flStarIntensity = clamp( state.flStarIntensity, 0.0f, 1.0f );
	sky.flExposure = clamp( state.flExposure, 0.25f, 1.50f );
	sky.flCurTime = gpGlobals ? gpGlobals->curtime : 0.0f;
	sky.bSkyAIsHDR = s_SkyTexA.bValid && s_SkyTexA.bIsHDRCompressed;
	sky.bSkyBIsHDR = bHaveB ? ( s_SkyTexB.bValid && s_SkyTexB.bIsHDRCompressed ) : sky.bSkyAIsHDR;
	sky.flSkyAHDRScale = sky.bSkyAIsHDR ? 1.0f : flLDRDayHeadroom;
	sky.flSkyBHDRScale = sky.bSkyBIsHDR ? 1.0f : flLDRDayHeadroom;

	// Sun disk & glow: strictly disabled on locked stock/fplus presets or near-native shift (plates have authored painted suns!)
	// and kept compact & controlled (0.009 rad ~ 1 deg diameter) when shifted so it never bloats bloom.
	sky.vecSunDir.Init( state.vecSunDir.x, state.vecSunDir.y, state.vecSunDir.z, 0.009f );
	sky.vecMoonDir.Init( state.vecMoonDir.x, state.vecMoonDir.y, state.vecMoonDir.z, 0.012f );

	if ( state.bLockedStockPreset || s_flShiftAmount <= 0.05f )
	{
		sky.vecSunColor.Init( 0.0f, 0.0f, 0.0f, 0.0f );
		sky.vecMoonColor.Init( 0.0f, 0.0f, 0.0f, 0.0f );
	}
	else
	{
		const float flDiskShift = SmoothStep01( ( s_flShiftAmount - 0.05f ) / 0.45f );
		const float flSunVis = ( 1.0f - clamp( state.flOvercast * 1.25f, 0.0f, 1.0f ) )
			* SmoothStep01( ( state.vecSunDir.z + 0.015f ) / 0.10f )
			* 0.65f * flDiskShift;
		Vector vecSkySun = state.vecSunColor;
		const float flSunLum = LuminanceLin( vecSkySun );
		if ( flSunLum > 0.95f )
			vecSkySun *= ( 0.95f / flSunLum );
		sky.vecSunColor.Init( vecSkySun.x, vecSkySun.y, vecSkySun.z, flSunVis );

		const float flMoonVis = state.flNightFactor
			* ( 1.0f - clamp( state.flOvercast * 0.95f, 0.0f, 1.0f ) )
			* SmoothStep01( ( state.vecMoonDir.z + 0.01f ) / 0.14f )
			* 0.50f * flDiskShift;
		sky.vecMoonColor.Init( 0.55f, 0.68f, 0.95f, flMoonVis );
	}

	// Lightning cloud flash
	sky.vecFlashDir.Init( state.vecFlashDir.x, state.vecFlashDir.y, state.vecFlashDir.z, state.flFlashIntensity );

	// Atmospheric tints & horizon fog integration (fplus_sky_ps30 outputs through Valve FinalOutput TONEMAP_SCALE_LINEAR)
	sky.vecZenithTint.Init( 1.0f, 1.0f, 1.0f, clamp( state.flOvercast * 0.35f, 0.0f, 0.65f ) );
	const float flMinHorizFog = Lerp( state.flNightFactor, 0.06f, 0.28f );
	const float flHorizonFogBlend = clamp( state.flFogDensity * 8.0f, flMinHorizFog, 0.85f );
	sky.vecHorizonTint.Init( 1.0f, 1.0f, 1.0f, 0.15f );
	sky.vecFogColor.Init( rawHorizonFog.x, rawHorizonFog.y, rawHorizonFog.z, flHorizonFogBlend );

	QUEUE_FIRE( CommitForwardPlusSkyData, sky );

	if ( bCommitTextures && s_SkyTexA.bValid )
	{
		const int iSlot = ( s_iSkyTexRingIdx++ ) & 3;
		for ( int f = 0; f < FPLUS_SKYFACE_COUNT; ++f )
		{
			s_SkyTexRingA[iSlot][f] = s_SkyTexA.pFaces[f];
			s_SkyTexRingB[iSlot][f] = bHaveB ? s_SkyTexB.pFaces[f] : s_SkyTexA.pFaces[f];
		}
		ITexture *const *ppA = s_SkyTexRingA[iSlot];
		ITexture *const *ppB = s_SkyTexRingB[iSlot];
		CMatRenderContextPtr pRenderContext( materials );
		ICallQueue *pCallQueue = pRenderContext->GetCallQueue();
		if ( pCallQueue )
			pCallQueue->QueueCall( pExt, &IDeferredExtension::CommitForwardPlusSkyTextures, ppA, ppB );
		else
			pExt->CommitForwardPlusSkyTextures( ppA, ppB );
	}
}

static void DrawSkyCubeInternal( const CViewSetup &view, const ForwardPlus_SkyState_t &state, const Vector &rawHorizonFog )
{
	if ( !materials )
		return;

	EnsureSkyMaterials();

	const bool bHaveA = EnsureSkyTextureSet( s_SkyTexA, state.szSkyA );
	const bool bHaveB = ( state.flSkyBlend > 0.001f && Q_stricmp( state.szSkyA, state.szSkyB ) != 0 )
		? EnsureSkyTextureSet( s_SkyTexB, state.szSkyB )
		: false;

	if ( !bHaveA )
		return;

	CommitSkyDataToShaderBridge( state, rawHorizonFog, true, bHaveB );

	CMatRenderContextPtr pRenderContext( materials );

	if ( s_bFPlusSkyShaderAvailable && s_pMatFPlusSky )
	{
		// HL2RPM_FPLUS_SKY: single fullscreen quad pass (depth test/write disabled by shader,
		// draws before DrawWorld; samples s0..s5 SkyA & s6..s11 SkyB with independent yaw rotation).
		int rtW = view.width, rtH = view.height;
		pRenderContext->GetRenderTargetDimensions( rtW, rtH );
		if ( rtW <= 0 ) rtW = view.width;
		if ( rtH <= 0 ) rtH = view.height;

		pRenderContext->DrawScreenSpaceRectangle(
			s_pMatFPlusSky,
			view.x, view.y, view.width, view.height,
			(float)view.x, (float)view.y,
			(float)( view.x + view.width - 1 ), (float)( view.y + view.height - 1 ),
			rtW, rtH );
		return;
	}

	// Fallback: 6-quad skybox cube with UnlitGeneric when HL2RPM_FPLUS_SKY is unavailable
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();
	pRenderContext->LoadIdentity();

	const float flRadius = clamp( view.zFar * 0.5f, 512.0f, 4096.0f );
	const float uv0 = 0.5f / 1024.0f;
	const float uv1 = 1.0f - uv0;
	static const float s_uv[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };

	float sY, cY;
	SinCos( DEG2RAD( state.flYawRotA_Deg ), &sY, &cY );

	for ( int f = 0; f < 6; ++f )
	{
		IMaterial *pMat = s_pMatFallbackFace[f];
		if ( !pMat || !s_SkyTexA.pFaces[f] )
			continue;
		SetMatTextureVar( pMat, "$basetexture", s_SkyTexA.pFaces[f] );
		pRenderContext->Bind( pMat );

		IMesh *pMesh = pRenderContext->GetDynamicMesh( true );
		CMeshBuilder mb;
		mb.Begin( pMesh, MATERIAL_QUADS, 1 );
		for ( int c = 0; c < 4; ++c )
		{
			const Vector &d = s_SkyCubeFaces[f].v[c];
			Vector rot( d.x * cY - d.y * sY, d.x * sY + d.y * cY, d.z );
			const Vector pos = view.origin + rot * flRadius;
			const float u = ( s_uv[c][0] > 0.5f ) ? uv1 : uv0;
			const float v = ( s_uv[c][1] > 0.5f ) ? uv1 : uv0;
			mb.Position3fv( pos.Base() );
			mb.TexCoord2f( 0, u, v );
			mb.AdvanceVertex();
		}
		mb.End();
		pMesh->Draw();
	}

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void ForwardPlusSky_Init()
{
	if ( s_bSkyInitialized )
		return;
	s_bSkyInitialized = true;

	Q_memset( &s_SkyState, 0, sizeof( s_SkyState ) );
	Q_memset( &s_SkyTexA, 0, sizeof( s_SkyTexA ) );
	Q_memset( &s_SkyTexB, 0, sizeof( s_SkyTexB ) );
	s_SkyState.flExposure = 1.0f;
	s_SkyState.vecSunDir.Init( 0.0f, 0.0f, 1.0f );
	s_SkyState.vecMoonDir.Init( 0.0f, 0.0f, -1.0f );
	s_SkyState.vecLightDir.Init( 0.0f, 0.0f, 1.0f );
	s_SkyState.vecSunColor.Init( 1.0f, 0.95f, 0.88f );
	s_SkyState.vecSkyZenith.Init( 0.25f, 0.40f, 0.70f );
	s_SkyState.vecSkyHorizon.Init( 0.55f, 0.65f, 0.76f );
	s_SkyState.vecGroundAmbient.Init( 0.16f, 0.16f, 0.16f );
	s_SkyState.vecSky3DTint.Init( 1.0f, 1.0f, 1.0f );
	s_SkyState.vecFogColor.Init( 0.50f, 0.58f, 0.66f );
	s_SkyState.flFogStart = 1200.0f;
	s_SkyState.flFogEnd = 14000.0f;
	s_SkyState.flFogMaxDensity = 0.85f;

	ForwardPlusSky_ReloadManifest();
	BuildPresetCatalog();
}

void ForwardPlusSky_Shutdown()
{
	ReleaseSkyTextureSet( s_SkyTexA );
	ReleaseSkyTextureSet( s_SkyTexB );
	ShutdownSkyMaterials();
	s_PresetCatalog.Purge();
	s_bSkyInitialized = false;
}

void ForwardPlusSky_LevelInit()
{
	if ( !s_bSkyInitialized )
		ForwardPlusSky_Init();
	else
		LoadStockFamiliesManifest(); // pick up any newly published stock skybox families automatically
	DetectMapOriginalSky();
}

void ForwardPlusSky_LevelShutdown()
{
	ReleaseSkyTextureSet( s_SkyTexA );
	ReleaseSkyTextureSet( s_SkyTexB );
	s_SkyState.bActive = false;
	s_bMapSkyDetected = false;
	s_szDetectedMapPath[0] = '\0';
	s_bMapIsStaticInterior = false;
	s_szMapOriginalSky[0] = '\0';
	s_szActiveStockFamily[0] = '\0';
	s_iMapStockFamilyIdx = -1;
	s_iOrigBaseWeatherPreset = WEATHER_FAIR;
	s_bHasOrigSun = false;
	s_flShiftAmount = 0.0f;
	s_bShouldUseStockValveSky = false;
	s_vecSkyAmbRatio.Init( 1.0f, 1.0f, 1.0f );
	s_flEnvToDScale = 1.0f;
}

void ForwardPlusSky_UpdateFrame( const CViewSetup &view )
{
	NOTE_UNUSED( view );
	EnsureMapOriginalSkyDetected();

	if ( !ForwardPlus_IsEnabled() )
	{
		s_SkyState.bActive = false;
		s_flShiftAmount = 0.0f;
		s_bShouldUseStockValveSky = true;
		s_vecSkyAmbRatio.Init( 1.0f, 1.0f, 1.0f );
		s_flEnvToDScale = 1.0f;
		return;
	}

	ConVarRef presetVar( "r_forwardplus_sky_preset" );
	const char *pszPreset = ( presetVar.IsValid() && presetVar.GetString()[0] ) ? presetVar.GetString() : "auto";

	bool bIsAuto = true;
	bool bIsFPlus = false;
	int  iFPlusIdx = -1;
	int  iStockProfile = SKYPROFILE_NONE;
	char szStockSky[64] = "";
	ResolvePresetString( pszPreset, bIsAuto, bIsFPlus, iFPlusIdx, iStockProfile, szStockSky, sizeof( szStockSky ) );

	// Auto-disable dynamic sky & CSM on pure interior maps (unless user explicitly locks an outdoor preset)
	s_SkyState.bStaticInterior = s_bMapIsStaticInterior;
	if ( s_bMapIsStaticInterior && bIsAuto )
	{
		s_SkyState.bActive = false;
		s_SkyState.bLockedStockPreset = false;
		s_SkyState.bLightCastsShadows = false;
		s_SkyState.flFlashIntensity = 0.0f;
		s_flShiftAmount = 0.0f;
		s_bShouldUseStockValveSky = true;
		s_vecSkyAmbRatio.Init( 1.0f, 1.0f, 1.0f );
		s_flEnvToDScale = 1.0f;
		return;
	}

	C_WeatherSystem *pWeather = GetWeatherSystem();
	CEnvTimecycle *pTC = GetTimecycle();
	const bool bWeatherActive = ( pWeather != NULL && pWeather->IsActive() );

	// Determine active hour of day & weather overcast
	float flHour = s_flOrigMapHour;
	if ( pTC )
		flHour = Wrap24( pTC->GetTimeOfDayHours() );

	float flOvercast = 0.0f;
	int iWeatherPreset = s_iOrigBaseWeatherPreset;
	float flWeatherFogDensity = 0.008f;
	float flWeatherSunMult = 1.0f;
	float flWeatherSkyBright = 1.0f;
	float flSkyProfWeight = 1.0f;
	bool bPrecipActive = false;
	if ( bWeatherActive )
	{
		const WeatherParams_t &wp = pWeather->GetParams();
		iWeatherPreset = pWeather->GetTargetPreset();
		flOvercast = clamp( ( wp.flCloudCoverage - 0.35f ) / 0.55f, 0.0f, 1.0f );
		flWeatherFogDensity = wp.flFogDensity;
		flWeatherSunMult = clamp( wp.flSunIntensity, 0.05f, 1.5f );
		flWeatherSkyBright = clamp( wp.flSkyBrightness, 0.35f, 1.4f );
		flSkyProfWeight = clamp( pWeather->GetEffectiveSkyProfileWeight(), 0.0f, 1.0f );
		bPrecipActive = ( wp.flRain > 0.01f || wp.flSnow > 0.01f || wp.flAsh > 0.01f || wp.flLightning > 0.01f );
	}

	s_SkyState.bActive = true;
	s_SkyState.flHourOfDay = flHour;
	s_SkyState.flOvercast = flOvercast;
	s_szActiveStockFamily[0] = '\0';

	// Determine whether we should dynamically crossfade a repainted Stock HL2/LC/EP1/EP2 Skybox Family:
	//  - Active in "auto" mode when the map's original BSP skybox has a repainted family (except Snow/Fog/Ash).
	//  - Active when the user selects any of the 32 stock skyboxes in F1 (unless r_forwardplus_sky_lock_original 1!).
	const bool bLockOriginalPlate = r_forwardplus_sky_lock_original.GetBool();
	const bool bSpecialAtmosWeather = ( iWeatherPreset == WEATHER_SNOW || iWeatherPreset == WEATHER_FOG || iWeatherPreset == WEATHER_ASH );

	// Wave 3 Native-Map Baseline Shift Amount (wShift in [0..1]):
	//   0.0 when within +-0.25h of s_flOrigMapHour & native/fair weather (or lock_original=1)
	//   -> 100% authentic stock Valve sky, sun, fog, lightmap indirect & exposure!
	//   Smoothly ramps 0 -> 1 as time shifts away from native hour, weather changes, or a non-native preset is chosen.
	float flHourDiff = fabsf( flHour - s_flOrigMapHour );
	if ( flHourDiff > 12.0f )
		flHourDiff = 24.0f - flHourDiff;
	const float flTimeShift = SmoothStep01( ( flHourDiff - 0.25f ) / 1.25f );

	const bool bIsNativeWeather = !bWeatherActive ||
		( !bPrecipActive && ( flSkyProfWeight >= 0.90f || iWeatherPreset == s_iOrigBaseWeatherPreset || iWeatherPreset == WEATHER_FAIR ) );
	const float flWeatherShift = bIsNativeWeather
		? 0.0f
		: clamp( Max( 1.0f - flSkyProfWeight, 0.25f ), 0.0f, 1.0f );

	if ( bLockOriginalPlate )
	{
		s_flShiftAmount = 0.0f;
	}
	else if ( bIsAuto )
	{
		s_flShiftAmount = clamp( Max( flTimeShift, flWeatherShift ), 0.0f, 1.0f );
	}
	else
	{
		const bool bPickedNativeStock = ( !bIsFPlus && iStockProfile != SKYPROFILE_NONE && iStockProfile == s_iMapOriginalProfile );
		s_flShiftAmount = bPickedNativeStock ? clamp( Max( flTimeShift, flWeatherShift ), 0.0f, 1.0f ) : 1.0f;
	}

	int iDynamicStockFamily = -1;
	bool bFreezeMapOriginalStock = false;
	if ( bIsAuto )
	{
		if ( !bSpecialAtmosWeather && s_iMapStockFamilyIdx >= 0 && s_iMapStockFamilyIdx < s_nStockFamilyCount )
		{
			if ( bLockOriginalPlate )
			{
				bFreezeMapOriginalStock = true;
				iStockProfile = s_iMapOriginalProfile;
				Q_strncpy( szStockSky, s_StockFamilies[s_iMapStockFamilyIdx].szStockSky, sizeof( szStockSky ) );
			}
			else if ( s_StockFamilies[s_iMapStockFamilyIdx].bHasRepaintedVariants )
			{
				iDynamicStockFamily = s_iMapStockFamilyIdx;
			}
		}
		else if ( bLockOriginalPlate && s_iMapOriginalProfile != SKYPROFILE_NONE )
		{
			bFreezeMapOriginalStock = true;
			iStockProfile = s_iMapOriginalProfile;
			Q_strncpy( szStockSky, SkyProfile_Get( iStockProfile ).pszCanonicalSky, sizeof( szStockSky ) );
		}
	}
	else if ( !bIsFPlus && !bLockOriginalPlate )
	{
		const int iSelFam = FindStockFamilyForSkyName( szStockSky );
		if ( iSelFam >= 0 && iSelFam < s_nStockFamilyCount && s_StockFamilies[iSelFam].bHasRepaintedVariants )
		{
			iDynamicStockFamily = iSelFam;
		}
	}

	const bool bUseLockedModeB = ( !bIsAuto && iDynamicStockFamily < 0 ) || bFreezeMapOriginalStock;

	if ( bUseLockedModeB )
	{
		// -----------------------------------------------------------------
		// MODE B: Locked Unaltered Stock HL2/EP1/EP2/LC or specific fplus_* Skybox
		// -----------------------------------------------------------------
		s_SkyState.bLockedStockPreset = true;
		s_SkyState.iLockedProfileIndex = iStockProfile;
		s_SkyState.flSkyBlend = 0.0f;
		s_SkyState.flYawRotA_Deg = 0.0f;
		s_SkyState.flYawRotB_Deg = 0.0f;

		if ( bIsFPlus && iFPlusIdx >= 0 && iFPlusIdx < s_nFPlusSkyCount )
		{
			const FPlusSkyEntry_t &e = s_FPlusSkies[iFPlusIdx];
			const char *pszRes = ResolveEffectiveSkyName( iFPlusIdx );
			Q_strncpy( s_SkyState.szSkyA, pszRes, sizeof( s_SkyState.szSkyA ) );
			Q_strncpy( s_SkyState.szSkyB, pszRes, sizeof( s_SkyState.szSkyB ) );

			const Vector peakDir = DirFromYawElevDeg( e.flSunYawDeg, e.flSunElevDeg );
			const bool bIsNightSky = ( e.flHour < 5.0f || e.flHour >= 20.5f );
			s_SkyState.flNightFactor = bIsNightSky ? 1.0f : 0.0f;
			s_SkyState.flStarIntensity = ( bIsNightSky && e.eCategory == FPLUSSKY_CAT_CLEAR ) ? 0.85f : 0.0f;
			s_SkyState.vecSunDir = peakDir;
			s_SkyState.vecMoonDir = peakDir;
			s_SkyState.vecLightDir = peakDir;
			s_SkyState.bLightCastsShadows = ( peakDir.z > 0.04f );

			s_SkyState.vecSkyZenith = e.vecZenithLin;
			s_SkyState.vecSkyHorizon = e.vecHorizonLin;
			s_SkyState.vecFogColor = e.vecFogLin;
			s_SkyState.vecGroundAmbient = e.vecGroundLin;
			s_SkyState.flExposure = ( e.eCategory == FPLUSSKY_CAT_SNOW && !bIsNightSky ) ? 0.88f : 1.0f;

			if ( bIsNightSky )
			{
				s_SkyState.vecSunColor = Vector( 0.58f, 0.72f, 1.00f ) * ( e.bHasSharpSun ? 0.28f : 0.14f );
			}
			else
			{
				const Vector sunTint = Weather_SunlightColor( Max( e.flSunElevDeg, 2.0f ), 0.0f, 1.1f );
				const float flStrength = ( e.eCategory == FPLUSSKY_CAT_CLEAR ) ? 1.45f : ( ( e.eCategory == FPLUSSKY_CAT_STORM ) ? 0.35f : 0.72f );
				s_SkyState.vecSunColor = sunTint * flStrength;
			}
			s_SkyState.flFogDensity = ( e.eCategory == FPLUSSKY_CAT_FOG ) ? 0.065f : ( ( e.eCategory == FPLUSSKY_CAT_OVERCAST ) ? 0.020f : 0.008f );
		}
		else
		{
			// Locked Stock HL2 / EP1 / EP2 / Lost Coast Skybox from skybox_presets.h
			const SkyProfile_t &prof = SkyProfile_Get( iStockProfile );
			const bool bStockInterior = ( ( prof.uFlags & SKYPROF_STATIC_INTERIOR ) != 0 );
			Q_strncpy( s_SkyState.szSkyA, szStockSky[0] ? szStockSky : prof.pszCanonicalSky, sizeof( s_SkyState.szSkyA ) );
			Q_strncpy( s_SkyState.szSkyB, s_SkyState.szSkyA, sizeof( s_SkyState.szSkyB ) );

			// Align CSM sun direction STRICTLY to measured (flSunYawDeg, flSunElevDeg) from skybox_presets.h!
			const Vector peakDir = DirFromYawElevDeg( prof.flSunYawDeg, clamp( prof.flSunElevDeg, 3.0f, 85.0f ) );
			const bool bMoonlit = ( ( prof.uFlags & SKYPROF_MOONLIT_NIGHT ) != 0 );
			s_SkyState.flNightFactor = bMoonlit ? 1.0f : 0.0f;
			s_SkyState.flStarIntensity = 0.0f; // stock skybox already has authored texture
			s_SkyState.vecSunDir = peakDir;
			s_SkyState.vecMoonDir = peakDir;
			s_SkyState.vecLightDir = peakDir;
			s_SkyState.bLightCastsShadows = !bStockInterior;
			s_SkyState.flExposure = clamp( prof.flSkyBrightness, 0.55f, 1.00f );

			// Derive physical sky/sun/fog colors directly from profile's measured luminance & tints
			const float flAmbBase = bMoonlit ? 0.045f : ( 0.28f * prof.flSkyBrightness );
			s_SkyState.vecSkyZenith.Init(
				prof.flZenithTint[0] * flAmbBase,
				prof.flZenithTint[1] * flAmbBase,
				prof.flZenithTint[2] * flAmbBase );
			s_SkyState.vecSkyHorizon.Init(
				prof.flHorizonTint[0] * flAmbBase * 1.45f,
				prof.flHorizonTint[1] * flAmbBase * 1.45f,
				prof.flHorizonTint[2] * flAmbBase * 1.45f );
			s_SkyState.vecFogColor.Init(
				prof.flFogTint[0] * flAmbBase * 1.35f,
				prof.flFogTint[1] * flAmbBase * 1.35f,
				prof.flFogTint[2] * flAmbBase * 1.35f );
			s_SkyState.vecGroundAmbient = s_SkyState.vecSkyHorizon * 0.36f;

			if ( bMoonlit )
			{
				s_SkyState.vecSunColor = Vector( 0.55f, 0.72f, 1.0f ) * ( 0.35f * Max( prof.flMinSunIntensity, 0.25f ) );
			}
			else
			{
				Vector sunTint = Weather_SunlightColor( Max( prof.flSunElevDeg, 3.0f ), 0.0f, prof.flHaze );
				sunTint.x *= prof.flCloudLitTint[0];
				sunTint.y *= prof.flCloudLitTint[1];
				sunTint.z *= prof.flCloudLitTint[2];
				const float flDirect = Max( prof.flMinSunIntensity, 0.35f ) * 1.35f;
				s_SkyState.vecSunColor = sunTint * flDirect;
			}
			s_SkyState.flFogDensity = Max( prof.flFogDensity, 0.004f );
		}
	}
	else
	{
		// -----------------------------------------------------------------
		// MODE A: Dynamic Weather x Time-of-Day Crossfade
		//   (A1) Stock Skybox Family (32 Valve skies x 5 repainted ToD/storm states,
		//        pixel-locked 1:1 to Valve's original clouds & world axes!), OR
		//   (A2) 17 standalone fplus_* ToD skyboxes (snow/fog/ash or unmapped skies).
		// -----------------------------------------------------------------
		s_SkyState.bLockedStockPreset = false;
		s_SkyState.iLockedProfileIndex = ( iDynamicStockFamily >= 0 ) ? s_StockFamilies[iDynamicStockFamily].iProfileIndex : SKYPROFILE_NONE;

		Vector sunDir, moonDir;
		float flSunAltDeg = 0.0f, flNight = 0.0f;
		if ( bWeatherActive )
		{
			sunDir = pWeather->GetSunDir();
			moonDir = pWeather->GetMoonDir();
			flSunAltDeg = pWeather->GetSunAltitude();
			flNight = pWeather->GetNightFactor();
		}
		else
		{
			ComputeSunMoonForHour( flHour, s_flMapAzimuthOffsetDeg, sunDir, flSunAltDeg, moonDir, flNight );
		}

		bool bAppliedStockFamily = false;
		if ( iDynamicStockFamily >= 0 && iDynamicStockFamily < s_nStockFamilyCount )
		{
			const StockSkyFamily_t &fam = s_StockFamilies[iDynamicStockFamily];
			int sA = STOCKSLOT_DAY, sB = STOCKSLOT_DAY;
			float flBlend = 0.0f;
			if ( EvaluateStockFamilyCrossfade( fam, flHour, flOvercast, iWeatherPreset, flNight, sA, sB, flBlend ) )
			{
				Q_strncpy( s_szActiveStockFamily, fam.szStockSky, sizeof( s_szActiveStockFamily ) );
				Q_strncpy( s_SkyState.szSkyA, fam.slots[sA].szSkyName, sizeof( s_SkyState.szSkyA ) );
				Q_strncpy( s_SkyState.szSkyB, fam.slots[sB].szSkyName, sizeof( s_SkyState.szSkyB ) );
				s_SkyState.flSkyBlend = flBlend;

				// Pixel-locked to Valve's original world axes: zero yaw drift so clouds never ghost during crossfade!
				s_SkyState.flYawRotA_Deg = 0.0f;
				s_SkyState.flYawRotB_Deg = 0.0f;

				s_SkyState.vecSunDir = sunDir;
				s_SkyState.vecMoonDir = moonDir;
				s_SkyState.flNightFactor = flNight;
				s_SkyState.flStarIntensity = flNight * ( 1.0f - clamp( flOvercast * 1.15f, 0.0f, 1.0f ) ) * 0.65f;
				s_SkyState.flExposure = clamp( flWeatherSkyBright, 0.55f, 1.00f );

				s_SkyState.vecSkyZenith     = Lerp( flBlend, fam.slots[sA].vecZenithLin,  fam.slots[sB].vecZenithLin );
				s_SkyState.vecSkyHorizon    = Lerp( flBlend, fam.slots[sA].vecHorizonLin, fam.slots[sB].vecHorizonLin );
				s_SkyState.vecGroundAmbient = Lerp( flBlend, fam.slots[sA].vecGroundLin,  fam.slots[sB].vecGroundLin );

				const float flMinAmb = Lerp( flNight, 0.14f, 0.008f );
				if ( LuminanceLin( s_SkyState.vecSkyZenith ) < flMinAmb )
				{
					const float scale = flMinAmb / Max( LuminanceLin( s_SkyState.vecSkyZenith ), 0.001f );
					s_SkyState.vecSkyZenith *= Min( scale, 3.0f );
				}
				if ( LuminanceLin( s_SkyState.vecSkyHorizon ) < flMinAmb * 0.9f )
				{
					const float scale = ( flMinAmb * 0.9f ) / Max( LuminanceLin( s_SkyState.vecSkyHorizon ), 0.001f );
					s_SkyState.vecSkyHorizon *= Min( scale, 3.0f );
				}

				ComputeDirectSunMoonLighting(
					sunDir, flSunAltDeg, moonDir, flNight,
					bWeatherActive ? 0.0f : flOvercast,
					s_SkyState.vecLightDir,
					s_SkyState.vecSunColor,
					s_SkyState.bLightCastsShadows );
				s_SkyState.vecSunColor *= flWeatherSunMult;
				s_SkyState.bLightCastsShadows = s_SkyState.bLightCastsShadows && ( LuminanceLin( s_SkyState.vecSunColor ) > 0.015f );

				const Vector fogA = fam.slots[sA].vecFogLin;
				const Vector fogB = fam.slots[sB].vecFogLin;
				s_SkyState.vecFogColor = Lerp( flBlend, fogA, fogB ) * clamp( flWeatherSkyBright, 0.55f, 1.05f );
				s_SkyState.flFogDensity = Max( flWeatherFogDensity, 0.004f );
				bAppliedStockFamily = true;
			}
		}

		if ( !bAppliedStockFamily )
		{
			// Pick bracketing standalone fplus_* skyboxes for current weather category & hour
			const FPlusSkyCat_e eCat = CategoryFromWeatherPreset( iWeatherPreset, flOvercast );
			int idxA = 3, idxB = 3;
			float flBlend = 0.0f;
			PickCategoryKeyframes( eCat, flHour, idxA, idxB, flBlend );

			Q_strncpy( s_SkyState.szSkyA, ResolveEffectiveSkyName( idxA ), sizeof( s_SkyState.szSkyA ) );
			Q_strncpy( s_SkyState.szSkyB, ResolveEffectiveSkyName( idxB ), sizeof( s_SkyState.szSkyB ) );
			s_SkyState.flSkyBlend = flBlend;

			// Align skybox Yaw smoothly to live sun azimuth (or moon azimuth at night)
			const Vector &vecCelestial = ( flNight > 0.5f ) ? moonDir : sunDir;
			const float flLiveAzimuthDeg = RAD2DEG( atan2f( vecCelestial.y, vecCelestial.x ) );
			s_SkyState.flYawRotA_Deg = AngleNormalize( flLiveAzimuthDeg - s_FPlusSkies[idxA].flSunYawDeg );
			s_SkyState.flYawRotB_Deg = AngleNormalize( flLiveAzimuthDeg - s_FPlusSkies[idxB].flSunYawDeg );

			s_SkyState.vecSunDir = sunDir;
			s_SkyState.vecMoonDir = moonDir;
			s_SkyState.flNightFactor = flNight;
			s_SkyState.flStarIntensity = flNight * ( 1.0f - clamp( flOvercast * 1.15f, 0.0f, 1.0f ) );
			const float flMaxSkyExp = ( eCat == FPLUSSKY_CAT_SNOW && flNight < 0.5f ) ? 0.88f : 1.00f;
			s_SkyState.flExposure = clamp( flWeatherSkyBright, 0.55f, flMaxSkyExp );

			// Compute unified sky hemisphere colors from ToD x Overcast palette
			Vector vecFallbackDir, vecFallbackSun;
			ForwardPlusSky_GetLightingForToD(
				flHour, flOvercast,
				vecFallbackDir,
				vecFallbackSun,
				s_SkyState.vecSkyZenith,
				s_SkyState.vecSkyHorizon,
				s_SkyState.vecGroundAmbient );

			// Compute direct sun/moon color directly from the ACTUAL live sun/moon altitude
			// (fixes zero SunCol at dawn 05:30 / sunset 18:15 when map sunrise/sunset differs from 6:00/18:00!)
			ComputeDirectSunMoonLighting(
				sunDir, flSunAltDeg, moonDir, flNight,
				bWeatherActive ? 0.0f : flOvercast,
				s_SkyState.vecLightDir,
				s_SkyState.vecSunColor,
				s_SkyState.bLightCastsShadows );

			// Scale direct sunlight by weather sun intensity (cloud deck attenuation)
			s_SkyState.vecSunColor *= flWeatherSunMult;
			s_SkyState.bLightCastsShadows = s_SkyState.bLightCastsShadows && ( LuminanceLin( s_SkyState.vecSunColor ) > 0.015f );

			// Horizon fog from bracketing sky keyframes + weather density
			const Vector fogA = s_FPlusSkies[idxA].vecFogLin;
			const Vector fogB = s_FPlusSkies[idxB].vecFogLin;
			s_SkyState.vecFogColor = Lerp( flBlend, fogA, fogB ) * clamp( flWeatherSkyBright, 0.55f, 1.05f );
			s_SkyState.flFogDensity = Max( flWeatherFogDensity, 0.004f );
		}
	}

	// -----------------------------------------------------------------
	// Wave 3 Native-Map Baseline Anchoring & Stock Valve Sky Passthrough
	// -----------------------------------------------------------------
	s_bShouldUseStockValveSky = !s_bMapIsStaticInterior &&
		( ( bIsAuto && s_flShiftAmount <= 0.001f && s_szMapOriginalSky[0] != '\0' ) || bFreezeMapOriginalStock );

	// At wShift == 0 (native hour + native weather, or lock_original=1), anchor directional sun
	// strictly to the map's EXACT unclamped BSP LUMP_WORLDLIGHTS(_HDR) sun direction & radiance,
	// smoothly transitioning along the diurnal arc as wShift ramps 0 -> 1.
	if ( s_bHasOrigSun && s_flShiftAmount < 0.999f )
	{
		const float w = clamp( s_flShiftAmount, 0.0f, 1.0f );
		if ( w <= 0.001f )
		{
			s_SkyState.vecLightDir = s_vecOrigToSunDir;
			s_SkyState.vecSunColor = s_vecOrigSunColorHDR;
			s_SkyState.bLightCastsShadows = ( s_vecOrigToSunDir.z > 0.02f && LuminanceLin( s_vecOrigSunColorHDR ) > 0.01f );
		}
		else
		{
			Vector vecBlendedDir = Lerp( w, s_vecOrigToSunDir, s_SkyState.vecLightDir );
			if ( vecBlendedDir.LengthSqr() > 1e-6f )
			{
				VectorNormalize( vecBlendedDir );
				s_SkyState.vecLightDir = vecBlendedDir;
			}
			s_SkyState.vecSunColor = Lerp( w, s_vecOrigSunColorHDR, s_SkyState.vecSunColor );
			s_SkyState.bLightCastsShadows = ( LuminanceLin( s_SkyState.vecSunColor ) > 0.02f );
		}
	}

	// Calibrated ToD sky-ambient ratio & envmap scale for modulating high-res Valve per-luxel indirect lightmaps:
	//   Exact (1,1,1) / 1.0 at wShift == 0, smoothly shifting to livePaletteAvg / nativePaletteAvg as wShift -> 1.
	if ( s_flShiftAmount <= 0.001f )
	{
		s_vecSkyAmbRatio.Init( 1.0f, 1.0f, 1.0f );
		s_flEnvToDScale = 1.0f;
	}
	else
	{
		const Vector liveSkyAvg = s_SkyState.vecSkyZenith * 0.45f + s_SkyState.vecSkyHorizon * 0.55f;
		Vector rawRatio(
			clamp( liveSkyAvg.x / Max( s_vecNativePaletteAmb.x, 0.01f ), 0.015f, 4.0f ),
			clamp( liveSkyAvg.y / Max( s_vecNativePaletteAmb.y, 0.01f ), 0.015f, 4.0f ),
			clamp( liveSkyAvg.z / Max( s_vecNativePaletteAmb.z, 0.01f ), 0.015f, 4.0f ) );
		// Keep midnight genuinely dark & cool blue-slate (~0.04..0.075x daytime sky ambient) even on
		// brighter night skybox repaints, while keeping Native ToD (wShift == 0) bit-exact (1,1,1).
		const float flNightMask = clamp( s_SkyState.flNightFactor, 0.0f, 1.0f );
		if ( flNightMask > 0.01f )
		{
			const float flMaxNightRatioLum = Lerp( flNightMask, 4.0f, 0.075f );
			const float flCurLum = LuminanceLin( rawRatio );
			if ( flCurLum > flMaxNightRatioLum )
				rawRatio *= ( flMaxNightRatioLum / Max( flCurLum, 1e-4f ) );
		}
		s_vecSkyAmbRatio = Lerp( s_flShiftAmount, Vector( 1.0f, 1.0f, 1.0f ), rawRatio );
		const float flRatioLum = clamp( LuminanceLin( s_vecSkyAmbRatio ), 0.035f, 1.60f );
		s_flEnvToDScale = Lerp( s_flShiftAmount, 1.0f, flRatioLum );
	}

	// -----------------------------------------------------------------
	// Lightning sky flash & close-strike CSM directional override
	// -----------------------------------------------------------------
	s_SkyState.vecFlashDir.Init( 0.0f, 0.0f, 1.0f );
	s_SkyState.flFlashIntensity = 0.0f;
	if ( bWeatherActive )
	{
		const float flFlash = pWeather->GetLightningFlash();
		if ( flFlash > 0.002f )
		{
			s_SkyState.flFlashIntensity = flFlash;
			s_SkyState.vecFlashDir = pWeather->GetLightningFlashDir();
			const Vector vecFlashCol( 0.72f, 0.86f, 1.00f );
			s_SkyState.vecSkyZenith  += vecFlashCol * ( flFlash * 0.45f );
			s_SkyState.vecSkyHorizon += vecFlashCol * ( flFlash * 0.35f );
			s_SkyState.vecFogColor   += vecFlashCol * ( flFlash * 0.25f );

			// Close lightning strike temporarily hijacks CSM light direction & intensity!
			if ( pWeather->IsCloseLightningStrike() )
			{
				const float flBoltLight = pWeather->GetLightningFlashLight();
				s_SkyState.vecLightDir = pWeather->GetBoltLightDir();
				s_SkyState.vecSunColor += vecFlashCol * ( flBoltLight * 2.4f );
				s_SkyState.bLightCastsShadows = true;
			}
		}
	}

	// -----------------------------------------------------------------
	// Scene-linear fog color (fplus_sky_ps30 now uses Valve FinalOutput TONEMAP_SCALE_LINEAR)
	// -----------------------------------------------------------------
	s_vecRawHorizonFog = s_SkyState.vecFogColor;
	s_SkyState.vecFogColor.Init(
		clamp( s_vecRawHorizonFog.x, 0.0f, 2.0f ),
		clamp( s_vecRawHorizonFog.y, 0.0f, 2.0f ),
		clamp( s_vecRawHorizonFog.z, 0.0f, 2.0f ) );

	// -----------------------------------------------------------------
	// Linear fog start/end & 3D skybox tint (matches world atmosphere)
	// -----------------------------------------------------------------
	const float flDens = clamp( s_SkyState.flFogDensity, 0.002f, 0.20f );
	s_SkyState.flFogStart = clamp( 120.0f / flDens, 200.0f, 3600.0f );
	s_SkyState.flFogEnd   = clamp( 3.2f * 1000.0f / flDens, 1400.0f, 24000.0f );
	s_SkyState.flFogMaxDensity = clamp( 0.35f + flDens * 12.0f, 0.35f, 0.96f );

	// 3D skybox tint tracks outdoor illumination level so distant 3D skybox buildings match night/sunset/overcast
	const float flSkyLum = LuminanceLin( s_SkyState.vecSkyHorizon ) + LuminanceLin( s_SkyState.vecSunColor ) * 0.45f;
	const float flTintScale = clamp( flSkyLum * 0.85f, 0.06f, 1.25f );
	const Vector vecNormHor = s_SkyState.vecSkyHorizon / Max( LuminanceLin( s_SkyState.vecSkyHorizon ), 0.01f );
	s_SkyState.vecSky3DTint = Lerp( 0.45f, Vector( 1.0f, 1.0f, 1.0f ), vecNormHor ) * flTintScale;

	CommitSkyDataToShaderBridge( s_SkyState, s_vecRawHorizonFog, false, false );
}

const ForwardPlus_SkyState_t &ForwardPlusSky_GetState()
{
	return s_SkyState;
}

bool ForwardPlusSky_IsActive()
{
	return ForwardPlus_IsEnabled() && s_SkyState.bActive && !s_SkyState.bStaticInterior;
}

bool ForwardPlusSky_IsStaticInterior()
{
	return s_bMapIsStaticInterior;
}

float ForwardPlusSky_GetNativeMapHour()
{
	EnsureMapOriginalSkyDetected();
	return s_flOrigMapHour;
}

float ForwardPlusSky_GetShiftAmount()
{
	return s_flShiftAmount;
}

bool ForwardPlusSky_ShouldUseStockValveSky()
{
	if ( !ForwardPlusSky_IsActive() )
		return true;
	return s_bShouldUseStockValveSky;
}

bool ForwardPlusSky_GetOrigSunData( Vector &outToSunDir, Vector &outSunColorHDR, Vector *pOutSkyAmbHDR )
{
	EnsureMapOriginalSkyDetected();
	outToSunDir = s_vecOrigToSunDir;
	outSunColorHDR = s_vecOrigSunColorHDR;
	if ( pOutSkyAmbHDR )
		*pOutSkyAmbHDR = s_vecOrigSkyAmbHDR;
	return s_bHasOrigSun;
}

void ForwardPlusSky_GetSkyAmbRatio( Vector &outSkyAmbRatio, float &outEnvToDScale )
{
	outSkyAmbRatio = s_vecSkyAmbRatio;
	outEnvToDScale = s_flEnvToDScale;
}

void ForwardPlus_DrawDynamicSky( const CViewSetup &view )
{
	if ( !ForwardPlusSky_IsActive() || ForwardPlusSky_ShouldUseStockValveSky() )
		return;
	DrawSkyCubeInternal( view, s_SkyState, s_vecRawHorizonFog );
}

void ForwardPlusSky_DrawForToD( const CViewSetup &view, float flHour, float flOvercast )
{
	ForwardPlus_SkyState_t todState = s_SkyState;
	todState.bActive = true;
	todState.bStaticInterior = false;
	todState.flHourOfDay = Wrap24( flHour );
	todState.flOvercast = clamp( flOvercast, 0.0f, 1.0f );
	todState.flFlashIntensity = 0.0f;

	Vector sunDir, moonDir;
	float flAlt = 0.0f, flNight = 0.0f;
	ComputeSunMoonForHour( todState.flHourOfDay, s_flMapAzimuthOffsetDeg, sunDir, flAlt, moonDir, flNight );

	Vector vecTodRawFog( 0.4f, 0.45f, 0.52f );
	bool bUsedStockFam = false;
	if ( !r_forwardplus_sky_lock_original.GetBool() &&
		 s_iMapStockFamilyIdx >= 0 && s_iMapStockFamilyIdx < s_nStockFamilyCount &&
		 s_StockFamilies[s_iMapStockFamilyIdx].bHasRepaintedVariants )
	{
		const StockSkyFamily_t &fam = s_StockFamilies[s_iMapStockFamilyIdx];
		int sA = STOCKSLOT_DAY, sB = STOCKSLOT_DAY;
		float fB = 0.0f;
		const int iPseudoW = ( todState.flOvercast >= 0.70f ) ? WEATHER_OVERCAST_HEAVY : WEATHER_FAIR;
		if ( EvaluateStockFamilyCrossfade( fam, todState.flHourOfDay, todState.flOvercast, iPseudoW, flNight, sA, sB, fB ) )
		{
			Q_strncpy( todState.szSkyA, fam.slots[sA].szSkyName, sizeof( todState.szSkyA ) );
			Q_strncpy( todState.szSkyB, fam.slots[sB].szSkyName, sizeof( todState.szSkyB ) );
			todState.flSkyBlend = fB;
			todState.flYawRotA_Deg = 0.0f;
			todState.flYawRotB_Deg = 0.0f;
			vecTodRawFog = Lerp( fB, fam.slots[sA].vecFogLin, fam.slots[sB].vecFogLin );
			bUsedStockFam = true;
		}
	}

	if ( !bUsedStockFam )
	{
		const FPlusSkyCat_e eCat = ( todState.flOvercast >= 0.60f ) ? FPLUSSKY_CAT_OVERCAST : FPLUSSKY_CAT_CLEAR;
		int idxA = 3, idxB = 3;
		float flBlend = 0.0f;
		PickCategoryKeyframes( eCat, todState.flHourOfDay, idxA, idxB, flBlend );

		Q_strncpy( todState.szSkyA, ResolveEffectiveSkyName( idxA ), sizeof( todState.szSkyA ) );
		Q_strncpy( todState.szSkyB, ResolveEffectiveSkyName( idxB ), sizeof( todState.szSkyB ) );
		todState.flSkyBlend = flBlend;

		const Vector &cel = ( flNight > 0.5f ) ? moonDir : sunDir;
		const float flAz = RAD2DEG( atan2f( cel.y, cel.x ) );
		todState.flYawRotA_Deg = AngleNormalize( flAz - s_FPlusSkies[idxA].flSunYawDeg );
		todState.flYawRotB_Deg = AngleNormalize( flAz - s_FPlusSkies[idxB].flSunYawDeg );
		vecTodRawFog = Lerp( flBlend, s_FPlusSkies[idxA].vecFogLin, s_FPlusSkies[idxB].vecFogLin );
	}
	todState.flNightFactor = flNight;
	todState.flStarIntensity = flNight * ( 1.0f - todState.flOvercast );
	todState.flExposure = 1.0f;
	todState.bLockedStockPreset = true; // Painted skybox already contains sun/moon; avoid HDR disk fireflies in 128x128 cubemap bake!

	ForwardPlusSky_GetLightingForToD(
		todState.flHourOfDay, todState.flOvercast,
		todState.vecLightDir, todState.vecSunColor,
		todState.vecSkyZenith, todState.vecSkyHorizon, todState.vecGroundAmbient );
	todState.vecSunDir = sunDir;
	todState.vecMoonDir = moonDir;

	DrawSkyCubeInternal( view, todState, vecTodRawFog );

	// Restore live sky constants after ToD bake draw
	const bool bLiveB = ( s_SkyState.flSkyBlend > 0.001f && Q_stricmp( s_SkyState.szSkyA, s_SkyState.szSkyB ) != 0 );
	EnsureSkyTextureSet( s_SkyTexA, s_SkyState.szSkyA );
	if ( bLiveB )
		EnsureSkyTextureSet( s_SkyTexB, s_SkyState.szSkyB );
	CommitSkyDataToShaderBridge( s_SkyState, s_vecRawHorizonFog, true, bLiveB );
}

bool ForwardPlusSky_GetFogColorSRGB( float outColor[3] )
{
	if ( !ForwardPlusSky_IsActive() || !outColor )
		return false;

	outColor[0] = LinearToSRGBChannel( s_SkyState.vecFogColor.x );
	outColor[1] = LinearToSRGBChannel( s_SkyState.vecFogColor.y );
	outColor[2] = LinearToSRGBChannel( s_SkyState.vecFogColor.z );
	return true;
}

int ForwardPlusSky_GetPresetCount()
{
	if ( s_PresetCatalog.Count() == 0 )
		BuildPresetCatalog();
	return s_PresetCatalog.Count();
}

bool ForwardPlusSky_GetPresetInfo( int iIndex, ForwardPlus_SkyPresetItem_t &outInfo )
{
	if ( s_PresetCatalog.Count() == 0 )
		BuildPresetCatalog();
	if ( iIndex < 0 || iIndex >= s_PresetCatalog.Count() )
		return false;

	const SkyPresetCatalogEntry_t &e = s_PresetCatalog[iIndex];
	outInfo.pszId = e.szId;
	outInfo.pszDisplayName = e.szDisplay;
	outInfo.bIsCustomFPlus = e.bIsCustomFPlus;
	outInfo.iSkyProfileIndex = e.iSkyProfileIndex;
	return true;
}

const char *ForwardPlusSky_GetActivePresetId()
{
	ConVarRef presetVar( "r_forwardplus_sky_preset" );
	if ( presetVar.IsValid() && presetVar.GetString()[0] )
		return presetVar.GetString();
	return "auto";
}

void ForwardPlusSky_SetPreset( const char *pszPresetId )
{
	ConVarRef presetVar( "r_forwardplus_sky_preset" );
	if ( presetVar.IsValid() )
	{
		presetVar.SetValue( ( pszPresetId && pszPresetId[0] ) ? pszPresetId : "auto" );
	}
}

// ---------------------------------------------------------------------------
// Console diagnostics & commands
// ---------------------------------------------------------------------------
CON_COMMAND( fplus_sky_info, "Forward+: print active dynamic skybox, ToD crossfade, sun/moon and fog state" )
{
	Msg( "[HL2RPM Forward+ Sky] active=%d interior=%d useStock=%d wShift=%.2f origHour=%.2f locked=%d lock_orig=%d preset='%s' family='%s' (loaded=%d)\n",
		s_SkyState.bActive ? 1 : 0,
		s_SkyState.bStaticInterior ? 1 : 0,
		s_bShouldUseStockValveSky ? 1 : 0,
		s_flShiftAmount,
		s_flOrigMapHour,
		s_SkyState.bLockedStockPreset ? 1 : 0,
		r_forwardplus_sky_lock_original.GetInt(),
		ForwardPlusSky_GetActivePresetId(),
		s_szActiveStockFamily[0] ? s_szActiveStockFamily : "(fplus_generic)",
		s_nStockFamilyCount );
	Msg( "  SkyA='%s'(hdr=%d) (yaw %.1f)  SkyB='%s'(hdr=%d) (yaw %.1f)  blend=%.2f  hour=%.2f  overcast=%.2f\n",
		s_SkyState.szSkyA, ( s_SkyTexA.bValid && s_SkyTexA.bIsHDRCompressed ) ? 1 : 0, s_SkyState.flYawRotA_Deg,
		s_SkyState.szSkyB, ( s_SkyTexB.bValid && s_SkyTexB.bIsHDRCompressed ) ? 1 : 0, s_SkyState.flYawRotB_Deg,
		s_SkyState.flSkyBlend, s_SkyState.flHourOfDay, s_SkyState.flOvercast );
	Msg( "  LightDir=(%.3f,%.3f,%.3f) SunCol=(%.2f,%.2f,%.2f) SkyAmbRatio=(%.2f,%.2f,%.2f) EnvScale=%.2f\n",
		s_SkyState.vecLightDir.x, s_SkyState.vecLightDir.y, s_SkyState.vecLightDir.z,
		s_SkyState.vecSunColor.x, s_SkyState.vecSunColor.y, s_SkyState.vecSunColor.z,
		s_vecSkyAmbRatio.x, s_vecSkyAmbRatio.y, s_vecSkyAmbRatio.z, s_flEnvToDScale );
	Msg( "  Zenith=(%.2f,%.2f,%.2f) Horizon=(%.2f,%.2f,%.2f) Fog=(%.2f,%.2f,%.2f)\n",
		s_SkyState.vecSkyZenith.x, s_SkyState.vecSkyZenith.y, s_SkyState.vecSkyZenith.z,
		s_SkyState.vecSkyHorizon.x, s_SkyState.vecSkyHorizon.y, s_SkyState.vecSkyHorizon.z,
		s_SkyState.vecFogColor.x, s_SkyState.vecFogColor.y, s_SkyState.vecFogColor.z );
}

CON_COMMAND( fplus_sky_reload_manifest, "Forward+: reload fplus_skyboxes/manifest.json metadata" )
{
	ForwardPlusSky_ReloadManifest();
}

// ---------------------------------------------------------------------------
// Auto-lifecycle GameSystem (safe even if caller also invokes ForwardPlusSky_LevelInit)
// ---------------------------------------------------------------------------
class CForwardPlusSkyGameSystem : public CAutoGameSystem
{
public:
	CForwardPlusSkyGameSystem() : CAutoGameSystem( "CForwardPlusSkyGameSystem" ) {}
	virtual bool Init() { ForwardPlusSky_Init(); return true; }
	virtual void Shutdown() { ForwardPlusSky_Shutdown(); }
	virtual void LevelInitPostEntity() { ForwardPlusSky_LevelInit(); }
	virtual void LevelShutdownPreEntity() { ForwardPlusSky_LevelShutdown(); }
};
static CForwardPlusSkyGameSystem g_ForwardPlusSkyGameSystem;
