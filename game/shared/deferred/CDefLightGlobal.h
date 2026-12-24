#ifndef CDEF_LIGHT_GLOBAL_H
#define CDEF_LIGHT_GLOBAL_H

#include "deferred_shared_common.h"

struct lightData_Global_t;

class CDeferredLightGlobal : public CBaseEntity
{
	DECLARE_CLASS( CDeferredLightGlobal, CBaseEntity );
	DECLARE_NETWORKCLASS();
#ifdef GAME_DLL
	DECLARE_DATADESC();
#endif

public:

	CDeferredLightGlobal();
	~CDeferredLightGlobal();

#ifdef GAME_DLL
	virtual void Activate();

	virtual int UpdateTransmitState();
	// Only set on a converted light_environment. Keep the reference
	// separate from the entity's live angles, which change each tick.
	void SetMapSun( const QAngle &angles, float hour )
	{
		m_flMapSunTime = hour;
		m_flMapSunYaw = AngleNormalize( angles.y + 180.0f );
		m_flMapSunAltitude = angles.x;
	}
	float MapSunTime() const { return m_flMapSunTime; }
	float MapSunYaw() const { return m_flMapSunYaw; }
	float MapSunAltitude() const { return m_flMapSunAltitude; }

	// HL2RPM: world lighting/weather belongs to its map: never carried through a
	// changelevel landmark (point entities are by default -> doubled suns and lamps)
	virtual int ObjectCaps() { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
#else
	lightData_Global_t GetState();

#endif

	inline Vector GetColor_Diffuse();
	inline Vector GetColor_Ambient_High();
	inline Vector GetColor_Ambient_Low();

	inline float GetFadeTime();

	inline bool IsEnabled();
	inline bool HasShadow();
	inline bool ShouldFade();

private:

#ifdef GAME_DLL
	float m_flMapSunTime;
	float m_flMapSunYaw;
	float m_flMapSunAltitude;
	string_t m_str_Diff;
	string_t m_str_Ambient_High;
	string_t m_str_Ambient_Low;
#endif

	CNetworkVector( m_vecColor_Diff );
	CNetworkVector( m_vecColor_Ambient_High );
	CNetworkVector( m_vecColor_Ambient_Low );

	float m_flFadeTime;
	CNetworkVar( int, m_iDefFlags );
	
#ifdef GAME_DLL
public:
	bool bGenerated;
#endif
};

extern CDeferredLightGlobal *GetGlobalLight();

Vector CDeferredLightGlobal::GetColor_Diffuse()
{
	return m_vecColor_Diff;
}

Vector CDeferredLightGlobal::GetColor_Ambient_High()
{
	return m_vecColor_Ambient_High;
}

Vector CDeferredLightGlobal::GetColor_Ambient_Low()
{
	return m_vecColor_Ambient_Low;
}

float CDeferredLightGlobal::GetFadeTime()
{
	return m_flFadeTime;
}

bool CDeferredLightGlobal::IsEnabled()
{
	return ( m_iDefFlags & DEFLIGHTGLOBAL_ENABLED ) != 0;
}

bool CDeferredLightGlobal::HasShadow()
{
	return ( m_iDefFlags & DEFLIGHTGLOBAL_SHADOW_ENABLED ) != 0;
}

bool CDeferredLightGlobal::ShouldFade()
{
	return ( m_iDefFlags & DEFLIGHTGLOBAL_TRANSITION_FADE ) != 0;
}

#endif
