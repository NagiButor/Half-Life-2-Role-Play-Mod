//========= HL2RPM ============================================================//
//
// Purpose: Client weather system (see c_weather_system.h).
//
//=============================================================================//

#include "cbase.h"
#include "weather/c_weather_system.h"
#include "weather/weather_render.h"
#include "weather/weather_surface.h"
#include "deferred/deferred_map_lighting.h"
#include "deferred/deferred_rt.h"
#include "weather/env_weather.h"
#include "timecycle/env_timecycle.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/skybox_presets.h"
#include "hl2rpm_forwardplus.h"
#include "hl2rpm_fplus_sky.h"
#include "hl2rpm_meridian_cell.h"

#include "engine/IEngineSound.h"
#include "soundflags.h"
#include "view.h"
#include "view_shared.h"

#include "tier0/memdbgon.h"

static C_WeatherSystem g_WeatherSystem;

// Level changes reset curtime and reload network entities. The simulator
// survives, including m_From, the advected wind and cloud evolution phase.
static MeridianCell s_WeatherCell;
static bool s_bFixedSlant;
static Vector2D s_FixedSlant;

// Compare temporal filters at the same projected streak angle. Never
// change the server's direction or the saved weather for this test.
CON_COMMAND_F( cl_weather_precip_slant, "Pin the local fall direction for captures (x y or auto)", FCVAR_CHEAT )
{
	if ( args.ArgC() == 2 && !V_stricmp( args[1], "auto" ) )
	{
		s_bFixedSlant = false;
		return;
	}
	float x, y;
	char tail;
	if ( args.ArgC() != 3 || sscanf( args[1], "%f%c", &x, &tail ) != 1 ||
		sscanf( args[2], "%f%c", &y, &tail ) != 1 || !IsFinite( x ) || !IsFinite( y ) || x*x + y*y > 0.25f )
	{
		Msg( "cl_weather_precip_slant auto | x y (maximum length 0.5)\n" );
		return;
	}
	s_FixedSlant.Init( x, y );
	s_bFixedSlant = true;
}
static struct
{
	bool valid;
	int preset, profile;
	float wet, puddles, duration, elapsed, skyWeightFrom;
} s_Arrival;


CON_COMMAND_F( cl_weather_set_wetness, "Dev: set the ground's wetness and puddles now: cl_weather_set_wetness <0..1> [puddles 0..1]", FCVAR_CHEAT )
{
	if ( args.ArgC() < 2 )
	{
		Msg( "wetness %.2f puddles %.2f\n", g_WeatherSystem.GetWetness(), g_WeatherSystem.GetPuddles() );
		return;
	}
	const float flWet = atof( args[1] );
	g_WeatherSystem.SetWetness( flWet, ( args.ArgC() > 2 ) ? atof( args[2] ) : flWet );
}
C_WeatherSystem *GetWeatherSystem()
{
	return &g_WeatherSystem;
}

static ConVar cl_weather( "cl_weather", "1", FCVAR_ARCHIVE, "Enable dynamic weather visuals" );
static void OnWeatherTimeConVarChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	ConVarRef var( pVar );
	const float flHour = var.GetFloat();
	const bool bIsDeferred = ( GetDeferredManager() != NULL && GetDeferredManager()->IsDeferredRenderingEnabled() );
	if ( flHour >= 0.0f && engine && engine->IsInGame() && ForwardPlus_IsEnabled() && !bIsDeferred )
	{
		float flWrapped = fmodf( flHour, 24.0f );
		if ( flWrapped < 0.0f )
			flWrapped += 24.0f;
		engine->ClientCmd_Unrestricted( VarArgs( "sv_timecycle_set_time %.2f\n", flWrapped ) );
	}
}
static ConVar r_weather_time( "r_weather_time", "-1", 0,
	"Initial time-of-day hour in Forward+ (-1 = auto native map hour, 0..24 = explicit hour)",
	true, -1.0f, true, 24.0f, OnWeatherTimeConVarChanged );
static ConVar cl_weather_volume( "cl_weather_volume", "1.0", FCVAR_ARCHIVE, "Rain / wind / thunder volume" );
static ConVar cl_weather_debug( "cl_weather_debug", "0", 0, "Show weather state on screen" );
static ConVar cl_weather_moonlight( "cl_weather_moonlight", "0.045", FCVAR_ARCHIVE, "Moonlight strength relative to the map's sunlight" );
static ConVar cl_weather_night_ambient( "cl_weather_night_ambient", "0.16", FCVAR_ARCHIVE, "Night sky light relative to the map's day ambient" );
// HL2RPM: a map is a few hundred meters wide and real clouds are 1-2 km up: walking
// across it they would not move at all. The clouds live in a scaled space instead
// (walking moves you 'parallax' times further under them) and drift faster.
static ConVar r_weather_cloud_parallax( "r_weather_cloud_parallax", "10", FCVAR_ARCHIVE, "How much faster the clouds pass over a walking player than real clouds would (cloud space scale)", true, 1.0f, true, 60.0f );
static ConVar r_weather_cloud_wind_scale( "r_weather_cloud_wind_scale", "2.5", FCVAR_ARCHIVE, "Cloud drift speed multiplier", true, 0.0f, true, 10.0f );
static ConVar r_weather_altocumulus( "r_weather_altocumulus", "1", 0, "Scale of the altocumulus layer (the small cloudlets high above the cumulus)", true, 0.0f, true, 2.0f );
static ConVar r_weather_cloud_debug( "r_weather_cloud_debug", "0", FCVAR_CHEAT, "Cloud lighting debug: 1 = sun light only, 2 = sky light only, 3 = opacity" );

#define WEATHER_SOUND_RAIN_OUT	"hl2rpm/weather/rain_loop.wav"
#define WEATHER_SOUND_RAIN_IN	"hl2rpm/weather/rain_roof_loop.wav"
#define WEATHER_SOUND_WIND		"hl2rpm/weather/wind_loop.wav"

// Thunder by distance (hl2rpm/weather/thunder, made from the user's recordings).
// Long rolls stream from disk ('*').
static const char *s_pszThunderClose[] =
{
	"hl2rpm/weather/thunder/close_01.wav",	// short single strike
	"hl2rpm/weather/thunder/close_02.wav",	// clean strike
	"hl2rpm/weather/thunder/close_03.wav",	// summer lightning crash
	"hl2rpm/weather/thunder/close_04.wav",	// crack after a strong flash
	"*hl2rpm/weather/thunder/close_05.wav",	// flash + long roll
	"*hl2rpm/weather/thunder/close_06.wav",	// strong discharge + roll
};
static const char *s_pszThunderMid[] =
{
	"*hl2rpm/weather/thunder/mid_02.wav",
	"*hl2rpm/weather/thunder/mid_03.wav",
	"*hl2rpm/weather/thunder/mid_04.wav",
	"*hl2rpm/weather/thunder/mid_05.wav",
	"*hl2rpm/weather/thunder/mid_06.wav",
	"ambient/atmosphere/thunder1.wav",
	"ambient/atmosphere/thunder3.wav",
};
static const char *s_pszThunderFar[] =
{
	"*hl2rpm/weather/thunder/far_01.wav",
	"*hl2rpm/weather/thunder/far_02.wav",
	"*hl2rpm/weather/thunder/far_03.wav",
	"*hl2rpm/weather/thunder/far_04.wav",
	"*hl2rpm/weather/thunder/far_05.wav",
	"ambient/outro/thunder01.wav",
	"ambient/outro/thunder03.wav",
	"ambient/outro/thunder05.wav",
	"ambient/outro/thunder07.wav",
};
// the first thunder of a storm: a long roll that announces it
#define THUNDER_FIRST_OF_STORM "*hl2rpm/weather/thunder/mid_01.wav"

static const char **s_ppszThunderSets[] = { s_pszThunderClose, s_pszThunderMid, s_pszThunderFar };
static const int s_nThunderSets[] = { ARRAYSIZE( s_pszThunderClose ), ARRAYSIZE( s_pszThunderMid ), ARRAYSIZE( s_pszThunderFar ) };

static ConVar cl_weather_lightning_bolts( "cl_weather_lightning_bolts", "1", FCVAR_ARCHIVE, "Visible lightning channels in the sky" );
static ConVar cl_weather_lightning_yaw( "cl_weather_lightning_yaw", "-1", FCVAR_CHEAT, "Debug: direction (yaw) of the next strikes, -1 = random" );
static ConVar cl_weather_lightning_light( "cl_weather_lightning_light", "1", FCVAR_ARCHIVE, "Close lightning lights the scene from the bolt (with shadows)" );

static inline float SmoothStep01( float x )
{
	x = clamp( x, 0.0f, 1.0f );
	return x * x * ( 3.0f - 2.0f * x );
}

static inline float Luminance( const Vector &v )
{
	return v.x * 0.2126f + v.y * 0.7152f + v.z * 0.0722f;
}

C_WeatherSystem::C_WeatherSystem() : CAutoGameSystemPerFrame( "C_WeatherSystem" )
{
	m_bActive = false;
	m_bPendingInitialTimeSync = false;
	m_Current = GetWeatherPresetInfo( WEATHER_FAIR ).params;
	m_From = m_To = m_Current;
	m_iTargetPreset = WEATHER_FAIR;
	m_iSkyProfile = SKYPROFILE_NONE;
	m_bSkyPresetLocked = false;
	m_flSkyWeightFrom = 0.0f;
	m_flSkyWeightTo = 0.0f;
	m_flSkyWeightCurrent = 0.0f;
	m_iLastSerial = -1;
	m_flBlendStart = 0.0f;
	m_flBlendDuration = 0.0f;
	m_flBlend = 1.0f;

	m_vecSunDir.Init( 0, 0, 1 );
	m_vecLastViewSun.Init();
	m_flSunAltitude = 90.0f;
	m_vecMoonDir.Init( 0, 0, -1 );
	m_flNightFactor = 0.0f;

	m_vecWindDir.Init( 1, 0 );
	m_flWindYaw = 0.0f;
	m_vecCloudOffset.Init();
	m_flCloudTime = 0.0f;
	m_flGust = 0.0f;

	m_flWetness = 0.0f;
	m_flPuddles = 0.0f;

	m_flNextLightning = 0.0f;
	m_flFlash = 0.0f;
	m_flFlashLight = 0.0f;
	m_vecFlashDir.Init( 1, 0, 0.3f );
	m_vecBoltLightDir.Init( 1, 0, 0.3f );
	m_nPulses = 0;
	m_flStrikeTime = -1000.0f;
	m_flStrikeDistance = 5000.0f;
	m_flStrikeCloudBase = 1000.0f;
	m_flStrikeFade = 1.0f;
	m_iStrikeClass = STRIKE_FAR;
	m_iStrikeSeed = 0;
	m_bStrikeChannel = false;
	m_bLightningWasActive = false;
	m_bFirstStrike = false;
	m_flBaseSunLum = 1.0f;
	m_flBaseSkyLum = 0.3f;

	m_flSkyExposure = 1.0f;
	m_flOuterExposure = 1.0f;
	m_vecPrecipFocus.Init();
	m_flParticleLightScale = 1.0f;
	m_vecParticleSkyColor.Init( 1, 1, 1 );
	m_flEnvLightScale = 1.0f;
	m_flNextExposureTrace = 0.0f;
	m_flRainVolumeOut = m_flRainVolumeIn = m_flWindVolume = 0.0f;
	m_bRainOutPlaying = m_bRainInPlaying = m_bWindPlaying = false;
}

bool C_WeatherSystem::Init()
{
	return true;
}

void C_WeatherSystem::LevelInitPreEntity()
{
	enginesound->PrecacheSound( WEATHER_SOUND_RAIN_OUT, true );
	enginesound->PrecacheSound( WEATHER_SOUND_RAIN_IN, true );
	enginesound->PrecacheSound( WEATHER_SOUND_WIND, true );
	for ( int iSet = 0; iSet < ARRAYSIZE( s_ppszThunderSets ); iSet++ )
	{
		for ( int i = 0; i < s_nThunderSets[iSet]; i++ )
			enginesound->PrecacheSound( s_ppszThunderSets[iSet][i], true );
	}
	enginesound->PrecacheSound( THUNDER_FIRST_OF_STORM, true );
}

void C_WeatherSystem::LevelInitPostEntity()
{
	s_bFixedSlant = false;
	s_WeatherCell.Load( engine->GetLevelName() );
	m_vecLastViewSun.Init();
	m_iLastSerial = -1;
	m_iSkyProfile = SKYPROFILE_NONE;
	m_bSkyPresetLocked = false;
	m_flSkyWeightFrom = 0.0f;
	m_flSkyWeightTo = 0.0f;
	m_flSkyWeightCurrent = 0.0f;
	m_flWetness = 0.0f;
	m_flPuddles = 0.0f;
	m_Thunder.RemoveAll();
	m_nPulses = 0;
	m_flFlash = 0.0f;
	m_flFlashLight = 0.0f;
	m_flStrikeTime = -1000.0f;
	m_bLightningWasActive = false;
	m_bFirstStrike = false;
	m_flNextLightning = gpGlobals->curtime + 10.0f;
	// the engine stopped every sound on level change
	m_bRainOutPlaying = m_bRainInPlaying = m_bWindPlaying = false;
	m_flRainVolumeOut = m_flRainVolumeIn = m_flWindVolume = 0.0f;
	m_flNextExposureTrace = 0.0f;
	m_Precip.LevelInit();
	m_bPendingInitialTimeSync = true;
}

void C_WeatherSystem::LevelShutdownPreEntity()
{
	s_Arrival.valid = s_WeatherCell.active && m_iLastSerial >= 0;
	s_Arrival.preset = m_iTargetPreset;
	s_Arrival.profile = m_iSkyProfile;
	s_Arrival.wet = m_flWetness;
	s_Arrival.puddles = m_flPuddles;
	s_Arrival.duration = m_flBlendDuration;
	s_Arrival.elapsed = m_flBlendDuration * m_flBlend;
	s_Arrival.skyWeightFrom = m_flSkyWeightFrom;
	StopAudio();
	m_bActive = false;
	m_bPendingInitialTimeSync = false;
	m_Precip.LevelShutdown();
}

void C_WeatherSystem::Shutdown()
{
	m_Precip.LevelShutdown();
}

void C_WeatherSystem::SyncInitialTimeOfDay()
{
	if ( !m_bPendingInitialTimeSync )
		return;

	const bool bIsDeferred = ( GetDeferredManager() != NULL && GetDeferredManager()->IsDeferredRenderingEnabled() );
	if ( !ForwardPlus_IsEnabled() || bIsDeferred )
	{
		m_bPendingInitialTimeSync = false;
		return;
	}

	if ( !engine || !engine->IsInGame() )
		return;

	// Wait briefly for server env_timecycle replication on the first client tick after LevelInitPostEntity
	// (also ensures CForwardPlusSkySystem::LevelInitPostEntity has populated ForwardPlusSky_GetNativeMapHour).
	CEnvTimecycle *pTC = GetTimecycle();
	if ( !pTC )
	{
		if ( gpGlobals->curtime > 2.0f || ForwardPlusSky_IsStaticInterior() )
			m_bPendingInitialTimeSync = false;
		return;
	}

	m_bPendingInitialTimeSync = false;

	if ( ForwardPlusSky_IsStaticInterior() )
		return;

	const float flExplicitHour = r_weather_time.GetFloat();
	if ( flExplicitHour >= 0.0f )
	{
		float flTarget = fmodf( flExplicitHour, 24.0f );
		if ( flTarget < 0.0f )
			flTarget += 24.0f;
		engine->ClientCmd_Unrestricted( VarArgs( "sv_timecycle_set_time %.2f\n", flTarget ) );
		return;
	}

	// r_weather_time < 0 (auto): initialize fresh maps to the map's authentic Valve native hour
	// without overwriting a mid-playthrough savegame's restored clock (where curtime >> 2.5s).
	if ( gpGlobals->curtime > 2.5f )
		return;

	float flNativeHour = ForwardPlusSky_GetNativeMapHour();
	flNativeHour = fmodf( flNativeHour, 24.0f );
	if ( flNativeHour < 0.0f )
		flNativeHour += 24.0f;

	float flDiff = fabsf( pTC->GetTimeOfDayHours() - flNativeHour );
	if ( flDiff > 12.0f )
		flDiff = 24.0f - flDiff;

	if ( flDiff > 0.05f )
		engine->ClientCmd_Unrestricted( VarArgs( "sv_timecycle_set_time %.2f\n", flNativeHour ) );
}

void C_WeatherSystem::Update( float frametime )
{
	SyncInitialTimeOfDay();

	CEnvWeather *pWeather = GetWeatherEntity();
	const bool bStaticInteriorSky = pWeather != NULL
		&& ( SkyProfile_Get( pWeather->GetSkyProfile() ).uFlags & SKYPROF_STATIC_INTERIOR ) != 0;
	const bool bRendererSupportsWeather =
		( GetDeferredManager() != NULL && GetDeferredManager()->IsDeferredRenderingEnabled() )
		|| ForwardPlus_IsEnabled();
	const bool bWasActive = m_bActive;
	m_bActive = pWeather != NULL && !bStaticInteriorSky && cl_weather.GetBool() && bRendererSupportsWeather;

	if ( !m_bActive )
	{
		m_flParticleLightScale = 1.0f;
		m_vecParticleSkyColor.Init( 1, 1, 1 );
		m_flEnvLightScale = 1.0f;
		if ( bWasActive )
		{
			StopAudio();
			m_flFlash = 0.0f;
			m_flFlashLight = 0.0f;
			WeatherPrecipInput_t none;
			V_memset( &none, 0, sizeof( none ) );
			m_Precip.Update( false, none );
		}
		return;
	}

	// don't simulate while paused, but keep the blend consistent
	const float dt = ( engine->IsPaused() ) ? 0.0f : Clamp( gpGlobals->frametime, 0.0f, 0.1f );

	UpdateTargetFromEntity();
	UpdateBlend();
	UpdateCelestial();
	UpdateWind( dt );
	UpdateWetness( dt );
	UpdateLightning( dt );
	if ( ForwardPlus_IsEnabled() && !( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() ) )
	{
		// Keep rain/snow particle lighting and unbaked envmap scale darkened properly at dusk/night
		// in Forward+ even if CDeferredLightGlobal::GetState() is not polled each frame.
		const float flDay = SmoothStep01( ( m_flSunAltitude + 2.0f ) / 12.0f );
		const float flSunTerm = flDay * Clamp( m_Current.flSunIntensity, 0.0f, 1.5f ) * Max( m_vecSunDir.z, 0.0f );
		const float flAmbTerm = Lerp( m_flNightFactor, 0.35f, cl_weather_night_ambient.GetFloat() * 0.35f ) * Clamp( m_Current.flAmbientIntensity, 0.1f, 2.0f );
		const float flMoonTerm = GetMoonLightScale() * Max( m_vecMoonDir.z, 0.0f );
		const float flNow = flSunTerm + flAmbTerm + flMoonTerm + m_flFlash * 0.35f;
		const float flRatio = flNow / 0.85f;
		m_flParticleLightScale = powf( Clamp( flRatio, 0.015f, 1.5f ), 0.85f );
		m_flEnvLightScale = Clamp( flRatio, 0.03f, 1.2f );
	}
	UpdateSkyExposure( dt );
	UpdateAudio( dt );
	UpdatePrecipitation();

	if ( cl_weather_debug.GetBool() )
	{
		engine->Con_NPrintf( 4, "weather: %s -> %s  blend %.2f  auto %d", GetWeatherPresetInfo( m_iTargetPreset ).pszName,
			GetWeatherPresetInfo( m_iTargetPreset ).pszName, m_flBlend, pWeather->IsAutomatic() ? 1 : 0 );
		engine->Con_NPrintf( 5, "clouds cov %.2f dens %.2f type %.2f | rain %.2f wet %.2f puddles %.2f | fog %.2f | sun %.2f",
			m_Current.flCloudCoverage, m_Current.flCloudDensity, m_Current.flCloudType,
			m_Current.flRain, m_flWetness, m_flPuddles, m_Current.flFogDensity, m_Current.flSunIntensity );
		engine->Con_NPrintf( 6, "sun alt %.1f  night %.2f  exposure %.2f  flash %.2f  wind %.0f deg",
			m_flSunAltitude, m_flNightFactor, m_flSkyExposure, m_flFlash, m_flWindYaw );
	}
}

// ---------------------------------------------------------------------------
// Blending
// ---------------------------------------------------------------------------
void C_WeatherSystem::UpdateTargetFromEntity()
{
	CEnvWeather *pWeather = GetWeatherEntity();
	if ( !pWeather )
		return;

	const int iSerial = pWeather->GetTransitionSerial();
	const int iProfile = clamp( pWeather->GetSkyProfile(), 0, SKYPROFILE_COUNT - 1 );
	const bool bLocked = sv_weather_match_skybox.GetBool()
		&& pWeather->IsSkyPresetLocked()
		&& iProfile != SKYPROFILE_NONE
		&& ( SkyProfile_Get( iProfile ).uFlags & SKYPROF_STATIC_INTERIOR ) == 0;
	if ( iSerial == m_iLastSerial && iProfile == m_iSkyProfile && bLocked == m_bSkyPresetLocked )
		return;

	const bool bFirst = ( m_iLastSerial == -1 );
	m_iLastSerial = iSerial;
	m_iSkyProfile = iProfile;
	m_bSkyPresetLocked = bLocked;
	m_iTargetPreset = clamp( pWeather->GetTargetPreset(), 0, WEATHER_PRESET_COUNT - 1 );

	m_To = GetWeatherPresetInfo( m_iTargetPreset ).params;
	if ( bLocked )
	{
		SkyProfile_ApplyToWeatherParams( SkyProfile_Get( iProfile ), m_To );
		m_flSkyWeightTo = 1.0f;
	}
	else
	{
		m_flSkyWeightTo = 0.0f;
	}
	m_flBlendStart = pWeather->GetTransitionStartTime();
	m_flBlendDuration = pWeather->GetTransitionDuration();

	if ( bFirst )
	{
		const bool resume = s_Arrival.valid && s_WeatherCell.active && pWeather->IsCellArrival()
			&& s_Arrival.preset == m_iTargetPreset && s_Arrival.profile == iProfile;
		s_Arrival.valid = false;
		if ( resume )
		{
			m_flBlendDuration = s_Arrival.duration;
			m_flBlendStart = gpGlobals->curtime - s_Arrival.elapsed;
			m_flSkyWeightFrom = s_Arrival.skyWeightFrom;
			m_flWetness = s_Arrival.wet;
			m_flPuddles = s_Arrival.puddles;
			Msg( "[meridian] weather wet=%.3f puddles=%.3f blend=%.2f/%.2f cloud_offset=%.1f,%.1f wind_yaw=%.1f\n",
				m_flWetness, m_flPuddles, s_Arrival.elapsed, m_flBlendDuration,
				m_vecCloudOffset.x, m_vecCloudOffset.y, m_flWindYaw );
			return;
		}
		if ( s_WeatherCell.active )
		{
			m_vecCloudOffset.Init();
			m_flCloudTime = 0.0f;
		}
	}

	if ( bFirst || m_flBlendDuration <= 0.0f )
	{
		// level start / load / instant change: snap weather & surface wetness/puddles immediately
		m_From = m_Current = m_To;
		m_flSkyWeightFrom = m_flSkyWeightCurrent = m_flSkyWeightTo;
		m_flBlendDuration = 0.0f;
		m_flWetness = m_To.flWetness;
		m_flPuddles = WeatherSurface::PoolTarget( m_To.flWetness );
		if ( bFirst )
		{
			m_flWindYaw = pWeather->GetWindYaw();
			float s, c;
			SinCos( DEG2RAD( m_flWindYaw ), &s, &c );
			m_vecWindDir.Init( c, s );
		}
	}
	else
	{
		// blend from whatever is on screen right now, even mid-transition
		m_From = m_Current;
		m_flSkyWeightFrom = m_flSkyWeightCurrent;
	}
}

void C_WeatherSystem::UpdateBlend()
{
	if ( m_flBlendDuration <= 0.0f )
	{
		m_flBlend = 1.0f;
		m_Current = m_To;
		m_flSkyWeightCurrent = m_flSkyWeightTo;
		return;
	}

	const float t = clamp( ( gpGlobals->curtime - m_flBlendStart ) / m_flBlendDuration, 0.0f, 1.0f );
	const float s = SmoothStep01( t );
	m_flBlend = t;
	WeatherParams_Lerp( m_From, m_To, s, m_Current );
	m_flSkyWeightCurrent = Lerp( s, m_flSkyWeightFrom, m_flSkyWeightTo );
}

float C_WeatherSystem::GetEffectiveSkyProfileWeight() const
{
	if ( !m_bActive || !sv_weather_match_skybox.GetBool() || m_iSkyProfile <= SKYPROFILE_NONE || m_iSkyProfile >= SKYPROFILE_COUNT )
		return 0.0f;

	const SkyProfile_t &prof = SkyProfile_Get( m_iSkyProfile );
	if ( ( prof.uFlags & SKYPROF_STATIC_INTERIOR ) != 0 )
		return 0.0f;

	float flWeight = Clamp( m_flSkyWeightCurrent, 0.0f, 1.0f );
	if ( flWeight <= 0.001f )
		return 0.0f;

	// Smoothly relax the authored stock sky palette as time of day drifts away from its original hour
	if ( CEnvTimecycle *pTC = GetTimecycle() )
	{
		float flDiff = fabsf( pTC->GetTimeOfDayHours() - prof.flStartHour );
		if ( flDiff > 12.0f )
			flDiff = 24.0f - flDiff;
		const float flTimeWeight = 1.0f - SmoothStep01( ( flDiff - 1.5f ) / 3.0f );
		flWeight *= flTimeWeight;
	}

	return flWeight;
}

// ---------------------------------------------------------------------------
// Sun & moon
// ---------------------------------------------------------------------------
// Clock updates and the networked sun can arrive one frame apart. Cut
// history on the actual direction change used by GetState(), once, even
// if the clock wrapped through midnight. Use the sun before substitution
// of the moon so ordinary dusk and dawn keep their smooth transition.
bool C_WeatherSystem::SyncSunForMainView()
{
	CDeferredLightGlobal *global = GetGlobalLight();
	if ( !m_bActive || !global )
	{
		const bool hadSun = !m_vecLastViewSun.IsZero();
		m_vecLastViewSun.Init();
		return hadSun;
	}

	Vector forward;
	AngleVectors( global->GetAbsAngles(), &forward );
	const Vector sun = -forward;
	const float cosine = DotProduct( sun, m_vecLastViewSun );
	m_vecLastViewSun = sun;
	if ( cosine >= 0.999f ) // Less than ~2.6 degrees in one rendered frame.
		return false;

	// Update the moon, tint and night factor from exactly the angles that
	// the lighting pass will use, regardless of client simulation order.
	UpdateCelestial();
	DevMsg( "[lighting-cut] frame=%d cosine=%.6f altitude=%.3f night=%.3f\n",
		gpGlobals->framecount, cosine, m_flSunAltitude, m_flNightFactor );
	return true;
}

void C_WeatherSystem::UpdateCelestial()
{
	CDeferredLightGlobal *pGlobal = GetGlobalLight();
	if ( pGlobal )
	{
		Vector fwd;
		AngleVectors( pGlobal->GetAbsAngles(), &fwd );
		m_vecSunDir = -fwd;
		VectorNormalize( m_vecSunDir );
	}

	m_flSunAltitude = RAD2DEG( asinf( clamp( m_vecSunDir.z, -1.0f, 1.0f ) ) );
	m_flNightFactor = SmoothStep01( ( -m_flSunAltitude - 3.0f ) / 6.0f );

	// The moon rises around sunset on the opposite side of the sky and follows
	// an arc through the night.
	float flHour = ForwardPlus_IsEnabled() ? ForwardPlusSky_GetNativeMapHour() : 12.0f;
	if ( GetTimecycle() )
		flHour = GetTimecycle()->GetTimeOfDayHours();

	// Smooth continuous moon arc: rises from -20 deg to +56 deg and sets smoothly without a 24-deg jump at 18:00/06:00
	float flMoonPhase = ( flHour - 18.0f ) / 12.0f;
	if ( flMoonPhase < -0.5f )
		flMoonPhase += 2.0f;
	const float flMoonAlt = sinf( flMoonPhase * M_PI_F ) * 56.0f;

	float flSunYaw = RAD2DEG( atan2f( m_vecSunDir.y, m_vecSunDir.x ) );
	const float flMoonYaw = DEG2RAD( flSunYaw + 165.0f );
	float sa, ca;
	SinCos( DEG2RAD( flMoonAlt ), &sa, &ca );
	m_vecMoonDir.Init( ca * cosf( flMoonYaw ), ca * sinf( flMoonYaw ), sa );
	VectorNormalize( m_vecMoonDir );
}

float C_WeatherSystem::GetMoonLightScale() const
{
	if ( m_flNightFactor <= 0.0f || m_vecMoonDir.z <= -0.05f )
		return 0.0f;
	const float flMoonUp = SmoothStep01( ( m_vecMoonDir.z + 0.02f ) / 0.15f );
	return cl_weather_moonlight.GetFloat() * m_flNightFactor * flMoonUp;
}

void C_WeatherSystem::ModifyGlobalLight( lightData_Global_t &data, const Vector &vecBaseDiffuse, const Vector &vecBaseAmbHigh ) const
{
	if ( !m_bActive )
		return;

	const WeatherParams_t &p = m_Current;
	const float flBaseLum = Max( Luminance( vecBaseDiffuse ), 0.001f );
	const float flDay = SmoothStep01( ( m_flSunAltitude + 2.0f ) / 12.0f );

	Vector diff = data.diff.AsVector3D();
	Vector ambH = data.ambh.AsVector3D();
	Vector ambL = data.ambl.AsVector3D();

	// --- Moon: once the sun is well below the horizon the global light becomes the moon.
	if ( m_flNightFactor > 0.0f && m_vecMoonDir.z > -0.05f )
	{
		const Vector vecMoonColor( 0.62f, 0.74f, 1.0f );
		const Vector moon = vecMoonColor * ( flBaseLum * GetMoonLightScale() );
		diff += moon;

		if ( m_flNightFactor > 0.5f )
		{
			data.vecLight.Init( m_vecMoonDir.x, m_vecMoonDir.y, m_vecMoonDir.z, 0.0f );
			data.bShadow = data.bShadow || ( data.bEnabled && m_vecMoonDir.z > 0.08f );
		}

		// moonlit night sky
		const float flNightAmb = cl_weather_night_ambient.GetFloat() * m_flNightFactor;
		ambH += Vector( 0.35f, 0.50f, 0.85f ) * ( Luminance( vecBaseAmbHigh ) * flNightAmb );
		ambL += Vector( 0.25f, 0.35f, 0.60f ) * ( Luminance( vecBaseAmbHigh ) * flNightAmb * 0.6f );
	}

	// --- The dusk never darker than a moonlit night (the moon some 50 degrees up): after sunset the
	// sky light fades before the moon is high - at 18:36 the street of map_v11 was three times darker
	// than at midnight. Filled up with the soft blue light of the twilight sky, before the weather
	// dims it all; only while the sun goes down (gone at -12 degrees, the timecycle's night: a fill
	// all night would brighten the rooms - the GI's least sky light indoors - whenever the moon is low).
	const float flDuskFill = SmoothStep01( ( m_flSunAltitude + 12.0f ) / 3.0f );
	if ( flDuskFill > 0.0f )
	{
		const float flFloor = cl_weather_moonlight.GetFloat() * flBaseLum * 0.75f * flDuskFill;
		const float flLightUp = Max( data.vecLight.z, 0.0f );
		const float flGround = Luminance( ambH ) * 0.6f + Luminance( ambL ) * 0.4f + Luminance( diff ) * flLightUp;
		if ( flGround < flFloor )
		{
			// (ambient high + 0.6 of it low make 0.84 of it on the ground; the color has luminance 1)
			const float flAdd = ( flFloor - flGround ) / 0.84f;
			const Vector vecNightSky( 0.80f, 1.02f, 1.45f );
			ambH += vecNightSky * flAdd;
			ambL += vecNightSky * ( flAdd * 0.6f );
		}
	}

	// --- Weather: clouds block the direct light and turn the sky into one big soft light.
	const float flSun = Clamp( p.flSunIntensity, 0.0f, 2.0f );
	diff *= flSun;

	const float flBlocked = ( 1.0f - Min( flSun, 1.0f ) ) * flDay;
	const Vector vecOvercastSky( 0.92f, 0.96f, 1.0f );
	ambH += vecOvercastSky * ( flBaseLum * flBlocked * 0.12f );
	ambL += vecOvercastSky * ( flBaseLum * flBlocked * 0.07f );

	// Subtle cool sky-glow fill on overcast/rainy nights so silhouettes stay readable without crushing contrast
	const float flNightOvercast = ( 1.0f - Min( flSun, 1.0f ) ) * m_flNightFactor;
	if ( flNightOvercast > 0.01f )
	{
		const float flNightRef = Max( Luminance( vecBaseAmbHigh ), flBaseLum * 0.25f );
		const Vector vecNightOvercast( 0.58f, 0.74f, 1.0f );
		ambH += vecNightOvercast * ( flNightRef * flNightOvercast * 0.032f );
		ambL += vecNightOvercast * ( flNightRef * flNightOvercast * 0.020f );
	}

	ambH *= p.flAmbientIntensity;
	ambL *= p.flAmbientIntensity;

	// Physical clear-sky atmospheric hemisphere fill floor during daytime:
	// Maps converted from legacy light_environment often have near-zero _ambient, causing airless pitch-black
	// outdoor shadows under a bright blue sky. Indoors, SkyVisibility (aoSky.y) attenuates ambient cleanly!
	if ( flDay > 0.01f )
	{
		const float flMinDaySky = flBaseLum * 0.135f * flDay * p.flAmbientIntensity;
		const float flCurAmbH = Luminance( ambH );
		if ( flCurAmbH < flMinDaySky )
		{
			const float flNeed = flMinDaySky - flCurAmbH;
			// Unit-luminance cool clear-sky blue + subtle warm ground bounce
			const Vector vecRayleighSky( 0.80f, 0.98f, 1.32f );
			const Vector vecGroundFill( 0.96f, 0.96f, 1.00f );
			ambH += vecRayleighSky * flNeed;
			ambL += vecGroundFill * ( flNeed * 0.44f );
		}
	}

	// overcast light is grey and comes evenly from everywhere
	const float flDesat = Clamp( p.flAmbientDesaturation, 0.0f, 1.0f );
	ambH = Lerp( flDesat, ambH, Vector( 1, 1, 1 ) * Luminance( ambH ) );
	ambL = Lerp( flDesat, ambL, Vector( 1, 1, 1 ) * Luminance( ambL ) );
	ambL = Lerp( flDesat * 0.5f, ambL, ambH * 0.85f );
	diff = Lerp( flDesat * 0.35f, diff, Vector( 1, 1, 1 ) * Luminance( diff ) );

	// the lightning flash is added after the time smoothing of the global light (ApplyLightningFlash)
	m_flBaseSunLum = flBaseLum;
	m_flBaseSkyLum = Max( Luminance( vecBaseAmbHigh ), 0.001f );

	data.diff.Init( diff.x, diff.y, diff.z, data.diff.w );
	data.ambh.Init( ambH.x, ambH.y, ambH.z, data.ambh.w );
	data.ambl.Init( ambL.x, ambL.y, ambL.z, data.ambl.w );

	// Particles are lit from the lightmaps, baked for the map's daylight: how bright
	// is a horizontal surface outdoors now compared to that (sky light + direct light)
	const float flLightUp = Max( data.vecLight.z, 0.0f );
	const float flNow = Luminance( ambH ) * 0.6f + Luminance( ambL ) * 0.4f + Luminance( diff ) * flLightUp;
	const float flBase = Luminance( vecBaseAmbHigh ) + flBaseLum * 0.8f;
	// softened: splashes and drops also catch the sky, without turning glowing white at night
	m_flParticleLightScale = powf( Clamp( flNow / Max( flBase, 0.001f ), 0.005f, 1.8f ), 0.85f );
	// Convert the chromaticity of the live sky to vertex colour once per view.
	// The energy is handled separately by the baked particle scale.
	const Vector incident = ambH * 0.6f + ambL * 0.4f + diff * flLightUp;
	for ( int channel = 0; channel < 3; ++channel )
		m_vecParticleSkyColor[channel] = sqrtf( clamp( incident[channel] / Max( flNow, 0.001f ), 0.40f, 2.56f ) );
	// cubemap reflections: linear, a reflection at night is really dark (but never quite black)
	m_flEnvLightScale = Clamp( flNow / Max( flBase, 0.001f ), 0.03f, 1.2f );
}

static float SampleParticleLight( const Vector &vecPos, Vector *baked )
{
	const C_WeatherSystem *pSys = GetWeatherSystem();
	if ( !pSys->IsActive() )
		return 1.0f;
	const float flScale = pSys->GetParticleLightScale();
	if ( fabsf( flScale - 1.0f ) < 0.01f )
		return 1.0f;
	float fixed;
	if ( DeferredBakedParticleCoverage( vecPos, fixed ) )
	{
		// Legacy particle colours go to the mesh in display space. Zero
		// direct sunlight still leaves the diffuse sky to light a plume.
		const float sky = sqrtf( 0.025f + 0.975f * clamp( flScale, 0.0f, 1.0f ) );
		const float scale = Lerp( fixed, sky, 1.0f );
		if ( baked && pSys->GetNightFactor() > 0.0f )
		{
			// Recolour only the sky contribution. A warm lamp stays warm
			// and a coloured jet gets its material tint after this step.
			const float blend = ( 1.0f - fixed ) * sky * pSys->GetNightFactor() / scale;
			*baked = Lerp( blend, *baked, pSys->GetParticleSkyColor() * Luminance( *baked ) );
		}
		return scale;
	}

	// Maps with no lamp field still use the weather sky test.
	if ( !WeatherPrecip_IsOpenSky( vecPos + Vector( 0, 0, 16 ) ) )
		return 1.0f;
	return flScale;
}

float WeatherPrecip_GetParticleLightScale( const Vector &vecPos )
{
	return SampleParticleLight( vecPos, NULL );
}

void WeatherPrecip_EncodeParticleLight( Vector &light )
{
	if ( !GetDeferredManager() || !GetDeferredManager()->IsDeferredRenderingEnabled() )
		return;

	// hl2rpm_unlitfx_vs30 decodes RGB using pow(v, 2.2). GetLightForPoint
	// already returned linear values. Encode only when building the ramp,
	// ahead of the weather gain and the map author's display-space tint.
	for ( int i = 0; i < 3; ++i )
		light[i] = powf( Max( light[i], 0.0f ), 1.0f / 2.2f );
}

void WeatherPrecip_RelightParticle( const Vector &vecPos, Vector &light )
{
	const float scale = SampleParticleLight( vecPos, &light );
	light *= clamp( scale, 0.0f, 1.0f );
}

void CWeatherPlumeRamp::Update( const Vector &origin, const Vector &path, const Vector &tint,
	float dt, int entity, Lighting mode )
{
	const bool emissive = mode == PLUME_EMISSIVE;
	const bool diffuse = mode == PLUME_STEAM || mode == PLUME_SPHERE;
	const bool stationary = m_bReady && VectorsAreEqual( origin, m_Origin, 0.1f )
		&& VectorsAreEqual( path, m_Path, 0.1f ) && tint == m_Tint
		&& m_Lighting == mode;
	const bool updateSun = !emissive && diffuse && DeferredMapUsesLightmaps();
	const float now = gpGlobals->curtime;
	if ( !stationary || ( updateSun && ( now >= m_flNextSample || now < m_flNextSample - 0.25f ) ) )
	{
		m_bReady = true;
		m_Origin = origin;
		m_Path = path;
		m_Tint = tint;
		m_Lighting = mode;
		// Spread the visibility traces of neighbouring emitters across ticks.
		m_flNextSample = now + 0.18f + ( entity & 7 ) * 0.009f;
		for ( int i = 0; i < COUNT; ++i )
		{
			const Vector point = origin + path * ( (float)i / ( COUNT - 1 ) );
			if ( !stationary )
				m_Bake[i] = engine->GetLightForPoint( point, false );
			Vector light = m_Bake[i];
			if ( emissive )
			{
				for ( int channel = 0; channel < 3; ++channel )
					light[channel] = clamp( light[channel] + tint[channel], 0.0f, 1.0f );
			}
			else
			{
				if ( updateSun )
					DeferredUpdatePlumeLight( point, light );
				// ParticleSphere uses rendercolor as the ambient colour of
				// a scattering medium. A single dark, orange BSP sample must
				// not tint a pale authored plume twice. Recover its ambient
				// colour under a fixed lamp. No light means no fill, and
				// the air in open shade still follows the current sun.
				float fixed;
				if ( mode == PLUME_SPHERE && DeferredBakedParticleCoverage( point, fixed ) && fixed > 0 )
				{
					const float key = Max( 0.0f, Max( light.x, Max( light.y, light.z ) ) );
					// Half fill at middle grey. The stacks were authored for
					// gamma-space blending. A low-alpha stack against near-black
					// walls has much higher contrast in the linear target.
					const float fill = fixed * ( key / ( key + 0.18f ) ) * Max( 1.0f - key, 0.0f );
					light += Vector( fill, fill, fill );
				}
				// Preserve the stock peak normalization, but keep incident
				// irradiance separate from the artist's display-space tint.
				const Vector colored = light * tint;
				const float peak = Max( colored.x, Max( colored.y, colored.z ) );
				if ( peak > 1.0f )
					light /= peak;
				if ( diffuse )
					WeatherPrecip_EncodeParticleLight( light );
			}
			m_Target[i] = light;
			if ( !stationary )
				m_Color[i] = light;
		}
	}
	if ( stationary && updateSun )
	{
		const float mix = 1.0f - expf( -9.0f * Max( 0.0f, dt ) );
		for ( int i = 0; i < COUNT; ++i )
			m_Color[i] = Lerp( mix, m_Color[i], m_Target[i] );
	}
}

Vector CWeatherPlumeRamp::Color( float life, const Vector &pos ) const
{
	if ( !m_bReady )
		return vec3_origin;
	const float t = clamp( life, 0.0f, 1.0f ) * ( COUNT - 1 );
	const int i = Min( (int)t, COUNT - 2 );
	Vector result = Lerp( t - i, m_Color[i], m_Color[i+1] );
	if ( m_Lighting != PLUME_EMISSIVE )
	{
		if ( m_Lighting == PLUME_STEAM || m_Lighting == PLUME_SPHERE )
			WeatherPrecip_RelightParticle( pos, result );
		result *= m_Tint;
	}
	return result;
}

CON_COMMAND_F( cl_weather_particle_light, "Inspect baked particle lighting at x y z.", FCVAR_CHEAT )
{
	if ( args.ArgC() != 4 )
	{
		Msg( "cl_weather_particle_light x y z\n" );
		return;
	}
	Vector p( atof( args[1] ), atof( args[2] ), atof( args[3] ) );
	if ( !p.IsValid() || fabsf( p.x ) > 32768 || fabsf( p.y ) > 32768 || fabsf( p.z ) > 32768 )
		return;
	float fixed = -1.0f;
	const bool field = DeferredBakedParticleCoverage( p, fixed );
	const Vector baked = engine->GetLightForPoint( p, false );
	const Vector ambient = engine->GetLightForPointFast( p, false );
	Vector lit = baked;
	DeferredUpdatePlumeLight( p, lit );
	const Vector retargeted = lit;
	WeatherPrecip_EncodeParticleLight( lit );
	WeatherPrecip_RelightParticle( p, lit );
	Msg( "[particle-light] xyz=%.1f,%.1f,%.1f sky=%d field=%d fixed=%.3f outdoor=%.3f gain=%.3f "
		"point=%.3f,%.3f,%.3f fast=%.3f,%.3f,%.3f key=%.3f,%.3f,%.3f vertex=%.3f,%.3f,%.3f\n",
		XYZ( p ), (int)WeatherPrecip_IsOpenSky( p + Vector( 0, 0, 16 ) ), (int)field,
		fixed, GetWeatherSystem()->GetParticleLightScale(), WeatherPrecip_GetParticleLightScale( p ),
		XYZ( baked ), XYZ( ambient ), XYZ( retargeted ), XYZ( lit ) );
}

// ---------------------------------------------------------------------------
// Wind
// ---------------------------------------------------------------------------
// Reproduce a cloud bank independently of the time spent loading the map.
// Set r_weather_cloud_wind_scale 0 to inspect a stationary phase.
void C_WeatherSystem::SetCloudPhase( float x, float y, float age )
{
	if ( !IsFinite( x ) || !IsFinite( y ) || !IsFinite( age ) ||
		fabsf( x ) > 160000.f || fabsf( y ) > 160000.f || age < 0 || age > 86400.f )
	{
		Warning( "Invalid cloud phase (wind +/-160000 m, age 0..86400 seconds)\n" );
		return;
	}
	m_vecCloudOffset.Init( x, y );
	m_flCloudTime = age;
}

CON_COMMAND_F( cl_weather_cloud_phase, "Set the local cloud offset (x y in metres) and age in seconds", FCVAR_CHEAT )
{
	float x, y, age;
	if ( args.ArgC() != 4 || !GetWeatherSystem() ||
		sscanf( args[1], "%f", &x ) != 1 || sscanf( args[2], "%f", &y ) != 1 || sscanf( args[3], "%f", &age ) != 1 )
	{
		Msg( "cl_weather_cloud_phase x y age\n" );
		return;
	}
	GetWeatherSystem()->SetCloudPhase( x, y, age );
}

void C_WeatherSystem::UpdateWind( float dt )
{
	CEnvWeather *pWeather = GetWeatherEntity();
	const float flTargetYaw = pWeather ? pWeather->GetWindYaw() : 45.0f;
	m_flWindYaw = ApproachAngle( flTargetYaw, m_flWindYaw, dt * 0.5f );

	float s, c;
	SinCos( DEG2RAD( m_flWindYaw ), &s, &c );
	m_vecWindDir.Init( c, s );

	// gusts: slow noise on top of the base wind
	const float t = gpGlobals->curtime;
	m_flGust = 0.5f + 0.5f * sinf( t * 0.37f ) * sinf( t * 0.11f + 1.3f );

	const float flCloudSpeed = m_Current.flCloudSpeed * ( 0.85f + 0.3f * m_flGust ) * r_weather_cloud_wind_scale.GetFloat();
	m_vecCloudOffset += m_vecWindDir * ( flCloudSpeed * dt );
	// keep the offset bounded; all cloud noise tiles with this period
	const float flPeriod = 160000.0f;
	m_vecCloudOffset.x = fmodf( m_vecCloudOffset.x, flPeriod );
	m_vecCloudOffset.y = fmodf( m_vecCloudOffset.y, flPeriod );

	// clouds slowly change shape
	// A stopped wind is also useful when authoring a still lighting rig.
	m_flCloudTime += dt * ( 0.5f + m_Current.flWind ) * Min( 1.0f, r_weather_cloud_wind_scale.GetFloat() );
}

// ---------------------------------------------------------------------------
// Wetness: surfaces get wet while it rains and dry out slowly afterwards.
// ---------------------------------------------------------------------------
void C_WeatherSystem::UpdateWetness( float dt )
{
	// Evaporation follows the actual sun. A clear night dries slowly.
	const float daylight = SmoothStep01( ( m_flSunAltitude + 2.0f ) / 12.0f );
	WeatherSurface::Advance( dt, m_Current.flRain, m_Current.flWetness,
		m_Current.flSunIntensity * daylight, m_flWetness, m_flPuddles );
}

// ---------------------------------------------------------------------------
// Lightning & thunder
// ---------------------------------------------------------------------------
void C_WeatherSystem::TriggerLightning( int iForceClass )
{
	// how far: most strikes are distant, a few are right overhead
	int iClass = iForceClass;
	if ( iClass < 0 || iClass >= STRIKE_CLASS_COUNT )
	{
		const float r = RandomFloat( 0.0f, 1.0f );
		iClass = ( r < 0.2f ) ? STRIKE_CLOSE : ( ( r < 0.6f ) ? STRIKE_MID : STRIKE_FAR );
	}
	const bool bForced = ( iForceClass >= 0 );
	if ( m_bFirstStrike && !bForced )
		iClass = STRIKE_MID;

	static const float s_flDistMin[STRIKE_CLASS_COUNT] = { 250.0f, 1200.0f, 4000.0f };
	static const float s_flDistMax[STRIKE_CLASS_COUNT] = { 1200.0f, 4000.0f, 12000.0f };
	const float flDist = RandomFloat( s_flDistMin[iClass], s_flDistMax[iClass] );	// meters
	const float flCloseness = 1.0f - clamp( ( flDist - 250.0f ) / 11750.0f, 0.0f, 1.0f );

	m_iStrikeClass = iClass;
	m_flStrikeDistance = flDist;
	m_flStrikeTime = gpGlobals->curtime;
	m_iStrikeSeed = RandomInt( 1, 0x7fffffff );
	// cloud-to-ground strikes show their channel, the rest light the clouds from inside
	m_bStrikeChannel = ( iClass == STRIKE_CLOSE ) ? RandomFloat() < 0.85f : ( iClass == STRIKE_MID ? RandomFloat() < 0.6f : RandomFloat() < 0.25f );
	if ( bForced )
		m_bStrikeChannel = true;	// cl_weather_lightning, map inputs: show it
	m_flStrikeCloudBase = clamp( m_Current.flCloudBase, 400.0f, 3000.0f );

	// rain and haze swallow distant strikes
	const float flVisibilityM = Lerp( clamp( m_Current.flRain, 0.0f, 1.0f ), 14000.0f, 5000.0f ) / Max( 1.0f, m_Current.flHaze * 0.5f );
	m_flStrikeFade = expf( -flDist / flVisibilityM );

	// direction: explicit debug yaw if set; forced strikes (F1 / cl_weather_lightning) spawn ahead of camera so the bolt is visible;
	// natural storm strikes spawn anywhere 360 deg around.
	float flYawDeg;
	if ( cl_weather_lightning_yaw.GetFloat() >= 0.0f )
		flYawDeg = cl_weather_lightning_yaw.GetFloat();
	else if ( bForced )
		flYawDeg = AngleNormalize( MainViewAngles().y + RandomFloat( -22.0f, 22.0f ) );
	else
		flYawDeg = RandomFloat( 0.0f, 360.0f );
	const float flYaw = DEG2RAD( flYawDeg );
	const float flGlowElev = atanf( m_flStrikeCloudBase / flDist ) * 0.7f + DEG2RAD( 3.0f );
	m_vecFlashDir.Init( cosf( flYaw ) * cosf( flGlowElev ), sinf( flYaw ) * cosf( flGlowElev ), sinf( flGlowElev ) );
	// the scene is lit from the middle of the channel
	// (not lower than 30 degrees: at grazing angles the bolt's split-second shadows were
	// endless streaks and self-shadowing acne - read as a lighting glitch)
	const float flLightElev = clamp( atanf( 0.5f * m_flStrikeCloudBase / flDist ), DEG2RAD( 30.0f ), DEG2RAD( 60.0f ) );
	m_vecBoltLightDir.Init( cosf( flYaw ) * cosf( flLightElev ), sinf( flYaw ) * cosf( flLightElev ), sinf( flLightElev ) );

	// a strike is a few return strokes 40-120 ms apart along the same channel
	m_nPulses = RandomInt( 2, 5 );
	float flStart = gpGlobals->curtime;
	for ( int i = 0; i < m_nPulses; i++ )
	{
		m_Pulses[i].flStart = flStart;
		m_Pulses[i].flDecay = RandomFloat( 0.035f, 0.09f );
		m_Pulses[i].flAmp = ( i == 0 ? 1.0f : RandomFloat( 0.45f, 0.9f ) ) * ( 0.3f + 0.7f * flCloseness ) * ( 0.35f + 0.65f * m_flStrikeFade );
		flStart += RandomFloat( 0.04f, 0.12f );
	}

	// thunder: speed of sound, but nobody waits half a minute for it
	Thunder_t thunder;
	thunder.flTime = gpGlobals->curtime + Min( flDist / 343.0f, 14.0f );
	static const float s_flVolume[STRIKE_CLASS_COUNT] = { 1.0f, 0.75f, 0.5f };
	thunder.flVolume = s_flVolume[iClass] * RandomFloat( 0.85f, 1.0f );
	thunder.iClass = iClass;
	thunder.bFirst = m_bFirstStrike && !bForced;
	m_Thunder.AddToTail( thunder );

	if ( cl_weather_debug.GetBool() )
	{
		Msg( "[lightning] class %d dist %.0f m channel %d fade %.2f cloudbase %.0f pulses %d first %d yaw %.0f\n",
			iClass, flDist, m_bStrikeChannel ? 1 : 0, m_flStrikeFade, m_flStrikeCloudBase, m_nPulses, m_bFirstStrike ? 1 : 0, RAD2DEG( flYaw ) );
	}

	if ( !bForced )
		m_bFirstStrike = false;
}

void C_WeatherSystem::ForceLightning( int iClass )
{
	TriggerLightning( clamp( iClass, 0, STRIKE_CLASS_COUNT - 1 ) );
}

// brightness of the current strike at a time (sum of the return strokes);
// the channel keeps a dim afterglow between strokes
float C_WeatherSystem::GetStrikeEnvelope( float flTime, bool bChannel ) const
{
	float flSum = 0.0f;
	for ( int i = 0; i < m_nPulses; i++ )
	{
		const float t = flTime - m_Pulses[i].flStart;
		if ( t < 0.0f || t > 1.5f )
			continue;
		const float flRise = Min( t / 0.008f, 1.0f );
		float e = expf( -t / m_Pulses[i].flDecay );
		if ( bChannel )
		{
			// the eye holds the channel much longer than the light lasts
			e = expf( -t / Max( m_Pulses[i].flDecay * 2.0f, 0.1f ) ) * 0.75f + expf( -t / 0.3f ) * 0.25f;
		}
		flSum += m_Pulses[i].flAmp * flRise * e;
	}
	return Min( flSum, 1.5f );
}

void C_WeatherSystem::UpdateLightning( float dt )
{
	const float flRate = m_Current.flLightning;	// strikes per minute
	const bool bLightning = flRate > 0.05f;
	if ( bLightning && !m_bLightningWasActive )
	{
		// a storm arrives: the first thunder comes a little later and rolls long
		m_bFirstStrike = true;
		m_flNextLightning = Max( m_flNextLightning, gpGlobals->curtime + RandomFloat( 6.0f, 15.0f ) );
	}
	m_bLightningWasActive = bLightning;

	if ( bLightning && dt > 0.0f )
	{
		if ( gpGlobals->curtime >= m_flNextLightning )
		{
			TriggerLightning( -1 );
			const float flMean = 60.0f / flRate;
			m_flNextLightning = gpGlobals->curtime + Max( 4.0f, -logf( RandomFloat( 0.01f, 1.0f ) ) * flMean );
		}
	}
	else if ( !bLightning )
	{
		m_flNextLightning = Max( m_flNextLightning, gpGlobals->curtime + 5.0f );
	}

	// flash envelope
	const float flEnv = GetStrikeEnvelope( gpGlobals->curtime, false );
	m_flFlash = flEnv;
	// the channel lights the scene directly only when it is close enough
	static const float s_flDirectional[STRIKE_CLASS_COUNT] = { 1.0f, 0.35f, 0.0f };
	m_flFlashLight = ( m_bStrikeChannel && cl_weather_lightning_light.GetBool() ) ? flEnv * s_flDirectional[m_iStrikeClass] : 0.0f;

	// thunder arrives later (speed of sound)
	for ( int i = m_Thunder.Count() - 1; i >= 0; i-- )
	{
		if ( gpGlobals->curtime < m_Thunder[i].flTime )
			continue;

		// muffled indoors
		const float flInside = 0.55f + 0.45f * m_flSkyExposure;
		const float flVol = clamp( m_Thunder[i].flVolume * flInside * cl_weather_volume.GetFloat(), 0.0f, 1.0f );
		if ( flVol > 0.01f )
		{
			const int iSet = clamp( m_Thunder[i].iClass, 0, STRIKE_CLASS_COUNT - 1 );
			const char *pszSound = m_Thunder[i].bFirst ? THUNDER_FIRST_OF_STORM
				: s_ppszThunderSets[iSet][ RandomInt( 0, s_nThunderSets[iSet] - 1 ) ];
			enginesound->EmitAmbientSound( pszSound, flVol, RandomInt( 92, 104 ) );
		}
		m_Thunder.Remove( i );
	}
}

void C_WeatherSystem::ApplyLightningFlash( lightData_Global_t &data, bool bCanShadow ) const
{
	if ( !m_bActive || m_flFlash <= 0.001f )
		return;

	const Vector vecFlash( 0.80f, 0.86f, 1.0f );

	// the whole sky lights up: sky light (kept bounded so AgX auto-exposure doesn't crush the lightning bolt!)
	const float flSkyFlash = Max( m_flBaseSunLum * 0.20f, m_flBaseSkyLum * 1.45f ) * m_flFlash;
	Vector ambH = data.ambh.AsVector3D() + vecFlash * ( flSkyFlash * 0.45f );
	Vector ambL = data.ambl.AsVector3D() + vecFlash * ( flSkyFlash * 0.28f );
	data.ambh.Init( ambH.x, ambH.y, ambH.z, data.ambh.w );
	data.ambl.Init( ambL.x, ambL.y, ambL.z, data.ambl.w );

	// a close channel is a light source of its own: sharp shadows for a split second.
	// Takes over the global light while it is much brighter than the storm's sun / moon.
	if ( m_flFlashLight > 0.02f )
	{
		const float flBolt = m_flBaseSunLum * 0.95f * m_flFlashLight;
		const Vector vecCur = data.diff.AsVector3D();
		if ( flBolt > Luminance( vecCur ) * 1.5f )
		{
			const Vector diff = vecFlash * flBolt;
			data.diff.Init( diff.x, diff.y, diff.z, data.diff.w );
			data.vecLight.Init( m_vecBoltLightDir.x, m_vecBoltLightDir.y, m_vecBoltLightDir.z, 0.0f );
			data.bShadow = bCanShadow;
		}
		else
		{
			const Vector diff = vecCur + vecFlash * flBolt;
			data.diff.Init( diff.x, diff.y, diff.z, data.diff.w );
		}
	}
}

bool C_WeatherSystem::GetLightningBolt( LightningBoltInfo_t &info ) const
{
	if ( !m_bActive || !m_bStrikeChannel || !cl_weather_lightning_bolts.GetBool() )
		return false;

	const float flAge = gpGlobals->curtime - m_flStrikeTime;
	if ( flAge < 0.0f || flAge > 1.5f )
		return false;

	const float flBright = GetStrikeEnvelope( gpGlobals->curtime, true );
	if ( flBright < 0.01f )
		return false;

	info.vecDir.Init( m_vecFlashDir.x, m_vecFlashDir.y, 0.0f );
	VectorNormalize( info.vecDir );
	info.flDistance = m_flStrikeDistance;
	info.flCloudBase = m_flStrikeCloudBase;
	info.iSeed = m_iStrikeSeed;
	info.flBrightness = flBright;
	info.flVisibility = m_flStrikeFade;
	return true;
}

CON_COMMAND( cl_weather_lightning, "Trigger a lightning strike: cl_weather_lightning [0 close | 1 mid | 2 far]" )
{
	GetWeatherSystem()->ForceLightning( args.ArgC() > 1 ? atoi( args[1] ) : 0 );
}

// ---------------------------------------------------------------------------
// How much of the sky is open around the camera (rain audio, precipitation)
// ---------------------------------------------------------------------------

// A roof protects the listener, but cannot turn off the weather on the
// pavement across a doorway. Test visual access separately. Only the
// horizontal query can see through a pane. The vertical precipitation ray
// must still hit skylights and rolling doors.
static bool IsOpenSkyNear( const Vector &vecEye, float flOffsetX, float flOffsetY, Vector2D *visible = NULL )
{
	Vector vecTarget = vecEye + Vector( flOffsetX, flOffsetY, 0.0f );
	const float flLen = sqrtf( flOffsetX * flOffsetX + flOffsetY * flOffsetY );
	if ( flLen > 1.0f )
	{
		trace_t tr;
		CTraceFilterWorldOnly filter;
		const int mask = visible ? ( MASK_SOLID_BRUSHONLY & ~( CONTENTS_WINDOW | CONTENTS_GRATE ) ) : MASK_SOLID_BRUSHONLY;
		UTIL_TraceLine( vecEye, vecTarget, mask, &filter, &tr );
		if ( tr.fraction < 1.0f )
			vecTarget = vecEye + ( vecTarget - vecEye ) * Max( 0.0f, tr.fraction - 16.0f / flLen );
	}
	if ( !WeatherPrecip_TraceOpenSky( vecTarget ) )
		return false;
	if ( visible )
		*visible += vecTarget.AsVector2D() - vecEye.AsVector2D();
	return true;
}

void C_WeatherSystem::UpdateSkyExposure( float dt )
{
	if ( gpGlobals->curtime < m_flNextExposureTrace )
		return;
	m_flNextExposureTrace = gpGlobals->curtime + 0.25f;

	const Vector vecEye = MainViewOrigin();

	// around the camera
	static const Vector2D s_Inner[] = { Vector2D( 0, 0 ), Vector2D( 120, 0 ), Vector2D( -120, 0 ), Vector2D( 0, 120 ), Vector2D( 0, -120 ) };
	const bool bSkyAbove = IsOpenSkyNear( vecEye, 0, 0 );
	int nOpen = bSkyAbove ? 1 : 0;
	for ( int i = 1; i < ARRAYSIZE( s_Inner ); i++ )
	{
		if ( IsOpenSkyNear( vecEye, s_Inner[i].x, s_Inner[i].y ) )
			nOpen++;
	}
	m_flSkyExposure = Approach( nOpen / (float)ARRAYSIZE( s_Inner ), m_flSkyExposure, 0.5f );

	// Focus the outdoor cylinder beyond an opening rather than spending
	// the densely sampled centre of the disc on an interior ceiling.
	const int nRing = 8;
	int nOpenRing = 0;
	Vector2D visible( 0, 0 );
	for ( int i = 0; i < nRing; i++ )
	{
		float s, c;
		SinCos( i * ( 2.0f * M_PI_F / nRing ), &s, &c );
		if ( IsOpenSkyNear( vecEye, c * 300.0f, s * 300.0f, &visible ) )
			nOpenRing++;
	}
	// The far ring is world-aligned. A quick turn in a deep room
	// must not empty an already visible street and restart the weather
	// as the viewer turns back. Only search when a wet or snowy sky is
	// hidden from every near sample.
	if ( !nOpen && !nOpenRing && ( m_Current.flRain > 0 || m_Current.flSnow > 0 || m_Current.flAsh > 0 ) )
	{
		const int nFar = 16;
		for ( int i = 0; i < nFar; ++i )
		{
			float s, c;
			SinCos( i * ( 2.0f * M_PI_F / nFar ), &s, &c );
			if ( IsOpenSkyNear( vecEye, c * 512.0f, s * 512.0f, &visible ) )
				nOpenRing++;
		}
		// A slit narrower than the sample spacing may be visible only
		// along the line of sight. Re-test the previous bearing first.
		if ( !nOpenRing )
		{
			Vector2D axis = m_vecPrecipFocus;
			if ( Vector2DNormalize( axis ) > 0.01f && IsOpenSkyNear( vecEye, axis.x * 512.0f, axis.y * 512.0f, &visible ) )
				nOpenRing++;
			if ( !nOpenRing )
			{
				axis = MainViewForward().AsVector2D();
				if ( Vector2DNormalize( axis ) > 0.01f && IsOpenSkyNear( vecEye, axis.x * 512.0f, axis.y * 512.0f, &visible ) )
					nOpenRing++;
			}
		}
	}
	m_vecPrecipFocus.Init();
	if ( !bSkyAbove && nOpenRing )
	{
		visible /= (float)nOpenRing;
		// Less displacement at the lip of the shelter. Only new drops
		// use this origin, never move existing particles with the camera.
		m_vecPrecipFocus = visible * ( nOpen == 0 ? 0.84f : 0.38f );
	}
	m_flOuterExposure = Approach( Min( nOpenRing, nRing ) / (float)nRing, m_flOuterExposure, 0.5f );
}

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------
static void UpdateLoop( const char *pszSound, float flVolume, bool &bPlaying, float &flLastVolume )
{
	flVolume = clamp( flVolume, 0.0f, 1.0f );
	if ( flVolume < 0.01f )
	{
		if ( bPlaying )
		{
			enginesound->EmitAmbientSound( pszSound, 0.0f, PITCH_NORM, SND_STOP );
			bPlaying = false;
		}
		flLastVolume = 0.0f;
		return;
	}

	if ( !bPlaying )
	{
		enginesound->EmitAmbientSound( pszSound, flVolume, PITCH_NORM );
		bPlaying = true;
		flLastVolume = flVolume;
		return;
	}

	if ( fabsf( flVolume - flLastVolume ) > 0.02f )
	{
		enginesound->EmitAmbientSound( pszSound, flVolume, PITCH_NORM, SND_CHANGE_VOL );
		flLastVolume = flVolume;
	}
}

void C_WeatherSystem::UpdateAudio( float dt )
{
	const float flMaster = cl_weather_volume.GetFloat();
	const float flRain = powf( Clamp( m_Current.flRain, 0.0f, 1.0f ), 0.6f );

	float flOut = flRain * ( 0.15f + 0.85f * m_flSkyExposure ) * flMaster;
	float flIn = flRain * ( 1.0f - m_flSkyExposure ) * 0.8f * flMaster;
	float flWind = Clamp( m_Current.flWind, 0.0f, 1.0f ) * ( 0.25f + 0.75f * m_flSkyExposure ) * ( 0.6f + 0.4f * m_flGust ) * 0.55f * flMaster;

	if ( engine->IsPaused() )
		flOut = flIn = flWind = 0.0f;

	UpdateLoop( WEATHER_SOUND_RAIN_OUT, flOut, m_bRainOutPlaying, m_flRainVolumeOut );
	UpdateLoop( WEATHER_SOUND_RAIN_IN, flIn, m_bRainInPlaying, m_flRainVolumeIn );
	UpdateLoop( WEATHER_SOUND_WIND, flWind, m_bWindPlaying, m_flWindVolume );
}

void C_WeatherSystem::StopAudio()
{
	float flDummy = 0.0f;
	UpdateLoop( WEATHER_SOUND_RAIN_OUT, 0.0f, m_bRainOutPlaying, flDummy );
	UpdateLoop( WEATHER_SOUND_RAIN_IN, 0.0f, m_bRainInPlaying, flDummy );
	UpdateLoop( WEATHER_SOUND_WIND, 0.0f, m_bWindPlaying, flDummy );
}

// ---------------------------------------------------------------------------
// Particle precipitation around the camera
// ---------------------------------------------------------------------------
Vector2D C_WeatherSystem::GetRainSlant() const
{
	if ( s_bFixedSlant )
		return s_FixedSlant;
	// The horizontal component scales with the fall speed.
	const float flSlant = Clamp( m_Current.flWind, 0.0f, 1.0f ) * ( 0.15f + 0.35f * m_flGust );
	return m_vecWindDir * flSlant;
}

static ConVar r_weather_trail_width( "r_weather_trail_width", "1.1", FCVAR_CHEAT,
	"Rain streak reconstruction width in internal pixels, 0 for authored radius", true, 0, true, 2.5f );

void C_WeatherSystem::UpdatePrecipitation()
{
	WeatherPrecipInput_t in;
	// Only one emitter owns falling rain. The PCF systems carry their
	// own rain streaks as well as splash children. Running them over
	// the depth-tested mesh doubled drops and bypassed the rain slider.
	const bool deferred = GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
	const bool particleRain = !deferred || WeatherRender_UseParticleRain();
	in.flRain = particleRain ? m_Current.flRain : 0.0f;
	in.flRainScale = deferred ? WeatherRender_ParticleRainScale() : 1.0f;
	in.flTrailFootprint = 0.0f;
	if ( deferred && particleRain && in.flRain > 0.0f )
	{
		int width, height;
		DeferredRenderScale_GetFrameSize( width, height );
		// Source's player FOV is expressed at a 4:3 reference aspect.
		C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
		const float fov = player ? clamp( (float)player->GetFOV(), 10.0f, 150.0f ) : 90.0f;
		if ( height >= 64 )
			in.flTrailFootprint = r_weather_trail_width.GetFloat() * 1.5f * tanf( DEG2RAD( 0.5f * fov ) ) / height;
	}
	in.flSnow = m_Current.flSnow;
	in.flAsh = m_Current.flAsh;
	in.flInnerExposure = m_flSkyExposure;
	in.flOuterExposure = Max( m_flOuterExposure, m_flSkyExposure );
	in.vecFocus = m_vecPrecipFocus;
	in.vecSlant = GetRainSlant();

	m_Precip.Update( particleRain || in.flSnow > 0 || in.flAsh > 0, in );
}

// ---------------------------------------------------------------------------
// Render data
// ---------------------------------------------------------------------------
void C_WeatherSystem::FillRenderData( weatherData_t &data, const CViewSetup &view ) const
{
	const WeatherParams_t &p = m_Current;

	data.bEnabled = m_bActive;

	data.vecCloudParams0.Init( p.flCloudCoverage, p.flCloudDensity, p.flCloudType, p.flCloudDarkness );
	data.vecCloudParams1.Init( p.flCloudBase, p.flCloudThickness, p.flCirrus, m_flCloudTime );
	// altocumulus sit well above the cumulus tops
	// z: meters of cloud space per world unit (1 unit = 1 inch, times the parallax scale)
	data.vecCloudParams3.Init( p.flAltocumulus * r_weather_altocumulus.GetFloat(),
		Max( 4800.0f, p.flCloudBase + p.flCloudThickness + 1200.0f ),
		0.0254f * r_weather_cloud_parallax.GetFloat(), (float)r_weather_cloud_debug.GetInt() );

	const Vector2D vecSlant = GetRainSlant();
	const Vector2D cellWind = m_vecCloudOffset + s_WeatherCell.origin * data.vecCloudParams3.z;
	data.vecWind.Init( cellWind.x, cellWind.y, vecSlant.x, vecSlant.y );
	data.vecCellOrigin.Init( s_WeatherCell.origin.x, s_WeatherCell.origin.y, 0.0f, 0.0f );

	data.vecAtmoParams.Init( p.flHaze, p.flSkyDesaturation, p.flSkyBrightness, m_flFlash );
	data.vecFogParams.Init( p.flFogDensity, p.flFogHeightFalloff, view.origin.z - 96.0f, p.flVolumetricDensity );
	data.vecRainParams.Init( p.flRain, m_flWetness, m_flPuddles, gpGlobals->curtime );

	data.vecMoonDir.Init( m_vecMoonDir.x, m_vecMoonDir.y, m_vecMoonDir.z, m_flNightFactor );
	data.vecSunDir.Init( m_vecSunDir.x, m_vecSunDir.y, m_vecSunDir.z, m_flSunAltitude );
	data.vecLightning.Init( m_vecFlashDir.x, m_vecFlashDir.y, m_vecFlashDir.z, m_flFlash );

	data.vecCameraParams.Init( view.origin.x, view.origin.y, view.origin.z, 0.0f );

	const float flSkyW = GetEffectiveSkyProfileWeight();
	if ( flSkyW > 0.001f )
	{
		const SkyProfile_t &prof = SkyProfile_Get( m_iSkyProfile );
		data.vecSkyZenithTint.Init(
			Lerp( flSkyW, 1.0f, prof.flZenithTint[0] ),
			Lerp( flSkyW, 1.0f, prof.flZenithTint[1] ),
			Lerp( flSkyW, 1.0f, prof.flZenithTint[2] ),
			prof.flZenithGlow * flSkyW );
		data.vecSkyHorizonTint.Init(
			Lerp( flSkyW, 1.0f, prof.flHorizonTint[0] ),
			Lerp( flSkyW, 1.0f, prof.flHorizonTint[1] ),
			Lerp( flSkyW, 1.0f, prof.flHorizonTint[2] ),
			prof.flHorizonDarken * flSkyW );
		data.vecCloudLitTint.Init(
			Lerp( flSkyW, 1.0f, prof.flCloudLitTint[0] ),
			Lerp( flSkyW, 1.0f, prof.flCloudLitTint[1] ),
			Lerp( flSkyW, 1.0f, prof.flCloudLitTint[2] ),
			prof.flCloudSculpt * flSkyW );
		data.vecCloudDarkTint.Init(
			Lerp( flSkyW, 1.0f, prof.flCloudDarkTint[0] ),
			Lerp( flSkyW, 1.0f, prof.flCloudDarkTint[1] ),
			Lerp( flSkyW, 1.0f, prof.flCloudDarkTint[2] ),
			flSkyW );
	}
	else
	{
		data.vecSkyZenithTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		data.vecSkyHorizonTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		data.vecCloudLitTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
		data.vecCloudDarkTint.Init( 1.0f, 1.0f, 1.0f, 0.0f );
	}
}

// ---------------------------------------------------------------------------
// Debug commands
// ---------------------------------------------------------------------------
CON_COMMAND( cl_weather_state, "Print the current weather parameters" )
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	const WeatherParams_t &p = pSys->GetParams();
	Msg( "Weather %s (blend %.2f, active %d, skyprofile [%d] %s w=%.2f)\n",
		GetWeatherPresetInfo( pSys->GetTargetPreset() ).pszName, pSys->GetTransitionProgress(), pSys->IsActive(),
		pSys->GetSkyProfile(), SkyProfile_Get( pSys->GetSkyProfile() ).pszName, pSys->GetEffectiveSkyProfileWeight() );
	Msg( "  clouds: coverage %.2f density %.2f type %.2f base %.0f thick %.0f dark %.2f cirrus %.2f speed %.1f\n",
		p.flCloudCoverage, p.flCloudDensity, p.flCloudType, p.flCloudBase, p.flCloudThickness, p.flCloudDarkness, p.flCirrus, p.flCloudSpeed );
	Msg( "  sky: haze %.2f desat %.2f bright %.2f | light: sun %.2f amb %.2f desat %.2f\n",
		p.flHaze, p.flSkyDesaturation, p.flSkyBrightness, p.flSunIntensity, p.flAmbientIntensity, p.flAmbientDesaturation );
	Msg( "  fog: density %.3f falloff %.2f skycol %.2f volumetric %.2f\n", p.flFogDensity, p.flFogHeightFalloff, p.flFogSkyColor, p.flVolumetricDensity );
	Msg( "  rain %.2f wet %.2f (target %.2f) puddles %.2f lightning %.2f/min wind %.2f exposure %.2f\n",
		p.flRain, pSys->GetWetness(), p.flWetness, pSys->GetPuddles(), p.flLightning, p.flWind, pSys->GetSkyExposure() );
	const bool deferred = GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
	const bool particles = WeatherPrecip_Enabled() && ( !deferred || WeatherRender_UseParticleRain() );
	Msg( "  precipitation rain PCF enabled %d mesh active %d ready %d snow %.2f ash %.2f\n",
		(int)particles, (int)( deferred && WeatherRender_WantsRain() ), (int)WeatherPrecip_HasRain(), p.flSnow, p.flAsh );
	const Vector2D wind = pSys->GetWindDir();
	Msg( "  wind direction (xy) %.3f %.3f\n", wind.x, wind.y );
}
