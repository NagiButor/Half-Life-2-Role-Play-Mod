//========= HL2RPM ============================================================//
//
// Purpose: env_weather - authoritative weather state.
//
// The server owns the target weather preset, the transition duration and the
// automatic weather cycle (a Markov chain over presets, see weather_shared).
// The client (C_WeatherSystem) blends the visuals toward the target.
// Created automatically on maps with a light_deferred_global.
//
//=============================================================================//

#ifndef ENV_WEATHER_H
#define ENV_WEATHER_H
#pragma once

#include "weather/weather_shared.h"

// Same class name on both sides (like env_timecycle), see IMPLEMENT_NETWORKCLASS_DT.
class CEnvWeather : public CBaseEntity
{
	DECLARE_CLASS( CEnvWeather, CBaseEntity );
	DECLARE_NETWORKCLASS();
#ifdef GAME_DLL
	DECLARE_DATADESC();
#endif

public:
	CEnvWeather();
	~CEnvWeather();

	int GetTargetPreset() const { return m_iTargetPreset; }
	float GetTransitionStartTime() const { return m_flTransitionStartTime; }
	float GetTransitionDuration() const { return m_flTransitionDuration; }
	int GetTransitionSerial() const { return m_iTransitionSerial; }
	bool IsAutomatic() const { return m_bAutomatic; }
	float GetWindYaw() const { return m_flWindYaw; }
	int GetSkyProfile() const { return m_iSkyProfile; }
	bool IsCellArrival() const { return m_bCellArrival; }
	bool IsSkyPresetLocked() const { return m_bSkyPresetLocked; }

#ifdef GAME_DLL
	virtual void Spawn();
	virtual void Activate();
	virtual int UpdateTransmitState();
	// HL2RPM: world lighting/weather belongs to its map: never carried through a
	// changelevel landmark (point entities are by default -> doubled suns and lamps)
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
	virtual void OnRestore();

	// HL2RPM: weather continuity across level transitions
	void StoreWorldWeather();
	bool ApplyWorldWeather();
	void SnapshotCellWeather();
	void ResumeCellWeather();

	void SetWeather( int iPreset, float flTransitionSeconds );
	void SetSkyProfile( int iProfile, float flTransitionSeconds );
	void SetAutomatic( bool bAuto );

	void InputSetWeather( inputdata_t &inputdata );
	void InputSetWeatherInstant( inputdata_t &inputdata );
	void InputEnableAuto( inputdata_t &inputdata );
	void InputDisableAuto( inputdata_t &inputdata );

private:
	void WeatherThink();
	float GameHoursToSeconds( float flHours ) const;
	void ScheduleNextChange();

	int m_iStartPreset;
	bool m_bStartAutomatic;
	float m_flNextChangeTime;
	float m_flDurationScale;
	float m_flWindYawTarget;
#endif

private:
	CNetworkVar( int, m_iTargetPreset );
	CNetworkVar( float, m_flTransitionStartTime );
	CNetworkVar( float, m_flTransitionDuration );
	CNetworkVar( int, m_iTransitionSerial );		// bumped on every change, even to the same preset
	CNetworkVar( bool, m_bAutomatic );
	CNetworkVar( float, m_flWindYaw );
	CNetworkVar( int, m_iSkyProfile );				// index into s_SkyProfiles (0 = none / custom procedural)
	CNetworkVar( bool, m_bCellArrival ); // transient. A landmark crossing, never a savegame load
	CNetworkVar( bool, m_bSkyPresetLocked );		// true while using the map's initial skybox-matched cloud preset
};

extern ConVar sv_weather_match_skybox;

CEnvWeather *GetWeatherEntity();

#ifdef GAME_DLL
void Weather_SetOriginalMapSkyname( const char *pszSkyName );
const char *Weather_GetOriginalMapSkyname();
void WorldWeather_GetSnapshot( bool &bValid, int &iPreset, bool &bAutomatic, float &flWindYaw, float &flSecondsToNextChange );
void WorldWeather_SetSnapshot( bool bValid, int iPreset, bool bAutomatic, float flWindYaw, float flSecondsToNextChange );
#endif

#endif // ENV_WEATHER_H
