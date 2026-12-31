//========= HL2RPM ============================================================//
//
// Purpose: Weather precipitation.
//
// Drives the particle precipitation of func_precipitation ("Particle Rain",
// "Particle Rainstorm", "Particle Snow", "Particle Ash" from rain_fx.pcf) from
// the weather instead of a brush volume: the systems follow the camera and
// their density follows the weather.
//
// Also provides the "Cull relative to Ray Trace Environment" particle
// initializer the precipitation systems were authored with (it is missing
// from the Source 2013 particle library, so rain used to fall through roofs):
// particles that spawn without open sky above them are removed.
//
//=============================================================================//

#ifndef WEATHER_PRECIP_H
#define WEATHER_PRECIP_H
#pragma once

#include "particles_new.h"

bool WeatherPrecip_HasRain();
bool WeatherPrecip_HasLiveTrails();
bool WeatherPrecip_Enabled();
void WeatherPrecip_CoverChanged( const Vector &mins, const Vector &maxs );

struct WeatherPrecipInput_t
{
	float flTrailFootprint;	// world-space filter width per unit of view distance
	float flRainScale;		// adjust rain density after selecting the authored layer
	float flRain;			// 0..1 (drizzle ~0.25, rain ~0.75, storm 1)
	float flSnow;			// 0..1
	float flAsh;			// 0..1
	float flInnerExposure;	// 0..1 open sky right around the camera
	float flOuterExposure;	// 0..1 open sky on a ring around the camera
	Vector2D vecFocus;		// horizontal offset to visible outdoor precipitation
	Vector2D vecSlant;		// horizontal drift per unit of fall (wind)
};

class CWeatherPrecipitation
{
public:
	CWeatherPrecipitation();

	void LevelInit();
	void LevelShutdown();

	// bActive false: stop emitting (particles in flight finish their fall)
	void Update( bool bActive, const WeatherPrecipInput_t &in );
	void FinishSimulation();

private:
	void StopLayer( int iLayer );
	void ReportProbes();

	enum { MAX_PRECIP_LAYERS = 16 };
	CSmartPtr<CNewParticleEffect> m_pLayers[MAX_PRECIP_LAYERS];
	float m_flDensity[MAX_PRECIP_LAYERS];
	float m_flLastProcessed[MAX_PRECIP_LAYERS];
	bool m_bMaterialReady[MAX_PRECIP_LAYERS];
	bool m_bPrecached;
};

// Registers the particle operators above; call before the .pcf files are parsed.
void WeatherPrecip_AddParticleOperators();

// Open-sky test used by the particle culling (cached per cell, thread safe).
bool WeatherPrecip_IsOpenSky( const Vector &vecPos );
// The same test, exact and uncached.
bool WeatherPrecip_TraceOpenSky( const Vector &vecPos );

// Scale baked particle lighting with daylight. In deferred VRAD mode
// retain the contribution from nearby lamps, even outside a building.
float WeatherPrecip_GetParticleLightScale( const Vector &vecPos );
// Convert a linear BSP sample for use as a vertex colour in deferred FX.
// Skip for authored colours or light already encoded by LinearToTexture.
void WeatherPrecip_EncodeParticleLight( Vector &light );
// Pass irradiance before the authored render colour, never an emission.
void WeatherPrecip_RelightParticle( const Vector &vecPos, Vector &light );

// Five points along the jet. The update owns BSP/visibility queries.
// Drawing only interpolates the cached, smoothed incident light.
class CWeatherPlumeRamp
{
public:
	enum Lighting { PLUME_STEAM, PLUME_SPHERE, PLUME_EMISSIVE, PLUME_LEGACY };
	CWeatherPlumeRamp() : m_bReady( false ), m_Lighting( PLUME_STEAM ), m_flNextSample( 0.0f ) {}
	void Update( const Vector &origin, const Vector &path, const Vector &tint, float dt, int entity,
		Lighting mode );
	Vector Color( float life, const Vector &pos ) const;

private:
	enum { COUNT = 5 };
	bool m_bReady;
	Lighting m_Lighting;
	float m_flNextSample;
	Vector m_Origin, m_Path, m_Tint;
	Vector m_Bake[COUNT], m_Target[COUNT], m_Color[COUNT];
};

#endif // WEATHER_PRECIP_H
