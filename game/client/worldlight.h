//========= Copyright (C) 2018, CSProMod Team, All rights reserved. =========//
//
// Purpose: provide world light related functions to the client
// 
// Written: November 2011
// Author: Saul Rennison
//
//===========================================================================//

#pragma once

#include "igamesystem.h" // CAutoGameSystem

class Vector;
struct dworldlight_t;

// HL2RPM Forward+: Local indoor lamp descriptor for real 3D perspective shadow maps
struct ForwardPlusLocalLamp_t
{
	Vector vecOrigin;
	Vector vecDirection;
	Vector vecIntensity;
	float  flRadius;
	float  flInnerCos;
	float  flOuterCos;
	float  flFovDeg;
	float  flScore;
	bool   bIsSpot;
	int    iLightIndex;
};

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
class CWorldLights : public CAutoGameSystem
{
public:
	CWorldLights();
	~CWorldLights() { Clear(); }

	//-------------------------------------------------------------------------
	// Find the brightest light source at a point
	//-------------------------------------------------------------------------
	bool GetBrightestLightSource(const Vector &vecPosition, Vector &vecLightPos, Vector &vecLightBrightness);
	void FindBrightestLightSourceOld( const Vector &vecPosition, Vector &vecLightPos, Vector &vecLightBrightness, int nCluster );
#ifdef MAPBASE
	void FindBrightestLightSourceNew(const Vector &vecPosition, Vector &vecLightPos, Vector &vecLightBrightness, int nCluster);
	bool GetCumulativeLightSource(const Vector &vecPosition, Vector &vecLightPos, float flMinBrightnessSqr);
#endif
	// HL2RPM Forward+: Sun light (emit_skylight + emit_skyambient + SunSpreadAngle) query for automatic CSM on stock/custom BSPs
	bool GetSunLight( Vector &vecSunDir, Vector &vecSunColor, Vector *pSkyAmbient = NULL, float *pSunSpreadDeg = NULL ) const;
	bool IsPointInSunlight( const Vector &vecPos ) const;
	int  GetBestLocalLamps( const Vector &vecPlayerPos, const Vector &vecFocusPos, const int *pPrevIndices, int nPrevCount, ForwardPlusLocalLamp_t *pOutLamps, int nMaxLamps ) const;

	// CAutoGameSystem overrides
public:
	virtual bool Init();
	virtual void LevelInitPreEntity();
	virtual void LevelShutdownPostEntity() { Clear(); }

private:
	void Clear();

	int m_nWorldLights;
	dworldlight_t *m_pWorldLights;
	float m_flSunSpreadAngle;

#ifdef MAPBASE
	int m_iSunIndex = -1; // The sun's personal index

	struct clusterLightList_t
	{
		unsigned short	lightCount;
		unsigned short	firstLight;
	};

	CUtlVector<clusterLightList_t>		m_WorldLightsInCluster;
	CUtlVector<unsigned short>			m_WorldLightsIndexList;
#endif
};

//-----------------------------------------------------------------------------
// Singleton exposure
//-----------------------------------------------------------------------------
extern CWorldLights *g_pWorldLights; 
