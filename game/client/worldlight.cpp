//========= Copyright (C) 2018, CSProMod Team, All rights reserved. =========//
//
// Purpose: provide world light related functions to the client
//
// As the engine provides no access to brush/model data (brushdata_t, model_t),
// we hence have no access to dworldlight_t. Therefore, we manually extract the
// world light data from the BSP itself, before entities are initialised on map
// load.
//
// To find the brightest light at a point, all world lights are iterated.
// Lights whose radii do not encompass our sample point are quickly rejected,
// as are lights which are not in our PVS, or visible from the sample point.
// If the sky light is visible from the sample point, then it shall supersede
// all other world lights.
//
// Written: November 2011
// Author: Saul Rennison
//
//===========================================================================//

#include "cbase.h"
#include "worldlight.h"
#include "bspfile.h"
#include "filesystem.h"
#include "client_factorylist.h" // FactoryList_Retrieve
#include "eiface.h" // IVEngineServer

static IVEngineServer *g_pEngineServer = NULL;

#ifdef MAPBASE
ConVar cl_worldlight_use_new_method("cl_worldlight_use_new_method", "1", FCVAR_NONE, "Uses the new world light iteration method which splits lights into multiple lists for each cluster.");
#endif

//-----------------------------------------------------------------------------
// Singleton exposure
//-----------------------------------------------------------------------------
static CWorldLights s_WorldLights;
CWorldLights *g_pWorldLights = &s_WorldLights;

//-----------------------------------------------------------------------------
// Purpose: calculate intensity ratio for a worldlight by distance
// Author: Valve Software
//-----------------------------------------------------------------------------
static float Engine_WorldLightDistanceFalloff( const dworldlight_t *wl, const Vector& delta )
{
	float falloff;

	switch (wl->type)
	{
	case emit_surface:
		// Cull out stuff that's too far
		if(wl->radius != 0)
		{
			if(DotProduct( delta, delta ) > (wl->radius * wl->radius))
				return 0.0f;
		}

		return InvRSquared(delta);
		break;

	case emit_skylight:
		return 1.f;
		break;

	case emit_quakelight:
		// X - r;
		falloff = wl->linear_attn - FastSqrt( DotProduct( delta, delta ) );
		if(falloff < 0)
			return 0.f;

		return falloff;
		break;

	case emit_skyambient:
		return 1.f;
		break;

	case emit_point:
	case emit_spotlight:	// directional & positional
		{
			float dist2, dist;

			dist2 = DotProduct(delta, delta);
			dist = FastSqrt(dist2);

			// Cull out stuff that's too far
			if(wl->radius != 0 && dist > wl->radius)
				return 0.f;

			return 1.f / (wl->constant_attn + wl->linear_attn * dist + wl->quadratic_attn * dist2);
		}

		break;
	}

	return 1.f;
}

//-----------------------------------------------------------------------------
// Purpose: initialise game system and members
//-----------------------------------------------------------------------------
CWorldLights::CWorldLights() : CAutoGameSystem("World lights")
{
	m_nWorldLights = 0;
	m_pWorldLights = NULL;
}

//-----------------------------------------------------------------------------
// Purpose: clear worldlights, free memory
//-----------------------------------------------------------------------------
void CWorldLights::Clear()
{
	m_nWorldLights = 0;
	m_flSunSpreadAngle = 2.5f;
#ifdef MAPBASE
	m_iSunIndex = -1;
#endif

	if(m_pWorldLights)
	{
		delete [] m_pWorldLights;
		m_pWorldLights = NULL;
	}
}

bool CWorldLights::GetSunLight( Vector &vecSunDir, Vector &vecSunColor, Vector *pSkyAmbient, float *pSunSpreadDeg ) const
{
	if ( !m_pWorldLights || m_nWorldLights <= 0 )
		return false;

	int idx = -1;
#ifdef MAPBASE
	if ( m_iSunIndex >= 0 && m_iSunIndex < m_nWorldLights )
		idx = m_iSunIndex;
#endif
	if ( idx < 0 )
	{
		for ( int i = 0; i < m_nWorldLights; ++i )
		{
			if ( m_pWorldLights[i].type == emit_skylight )
			{
				idx = i;
				break;
			}
		}
	}
	if ( idx < 0 )
		return false;

	const dworldlight_t &sun = m_pWorldLights[idx];
	if ( sun.normal.LengthSqr() < 1e-4f )
		return false;

	vecSunDir = sun.normal;
	vecSunDir.NormalizeInPlace();
	vecSunColor = sun.intensity;

	if ( pSkyAmbient )
	{
		bool bFoundAmb = false;
		for ( int i = 0; i < m_nWorldLights; ++i )
		{
			if ( m_pWorldLights[i].type == emit_skyambient )
			{
				*pSkyAmbient = m_pWorldLights[i].intensity;
				bFoundAmb = true;
				break;
			}
		}
		if ( !bFoundAmb )
		{
			// Fallback neutral sky ambient if BSP omitted emit_skyambient
			*pSkyAmbient = vecSunColor * 0.22f;
		}
	}
	if ( pSunSpreadDeg )
	{
		*pSunSpreadDeg = m_flSunSpreadAngle;
	}
	return true;
}

bool CWorldLights::IsPointInSunlight( const Vector &vecPos ) const
{
	if ( !enginetrace )
		return false;

	Vector vecSunDir, vecSunColor;
	if ( !GetSunLight( vecSunDir, vecSunColor ) )
		return false;

	Vector vecStart = vecPos + Vector( 0, 0, 24.0f );
	Vector vecEnd = vecStart - vecSunDir * MAX_TRACE_LENGTH;

	// Trace against static world + static props ONLY so dynamic casters (crates, player, NPCs)
	// NEVER falsely suppress HL2RPM_CSM_MODEL on barrels/ragdolls/NPCs standing in their shadow!
	Ray_t ray;
	ray.Init( vecStart, vecEnd );
	CTraceFilterWorldAndPropsOnly filter;
	trace_t tr;
	enginetrace->TraceRay( ray, MASK_OPAQUE, &filter, &tr );
	return tr.DidHit() && ( ( tr.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) != 0 );
}

static bool HasStaticLampLOS( const Vector &vecStart, const Vector &vecLampOrigin )
{
	if ( !enginetrace )
		return true;

	Ray_t ray;
	ray.Init( vecStart, vecLampOrigin );
	CTraceFilterWorldAndPropsOnly filter;
	trace_t tr;
	enginetrace->TraceRay( ray, MASK_OPAQUE, &filter, &tr );
	return !tr.DidHit() || ( tr.endpos - vecLampOrigin ).LengthSqr() <= 24.0f * 24.0f;
}

int CWorldLights::GetBestLocalLamps( const Vector &vecPlayerPos, const Vector &vecFocusPos, const int *pPrevIndices, int nPrevCount, ForwardPlusLocalLamp_t *pOutLamps, int nMaxLamps ) const
{
	if ( !m_nWorldLights || !m_pWorldLights || !g_pEngineServer || !pOutLamps || nMaxLamps <= 0 )
		return 0;

	const Vector vecTestPos = vecPlayerPos + Vector( 0.0f, 0.0f, 44.0f );
	const Vector vecEyePos  = vecPlayerPos + Vector( 0.0f, 0.0f, 60.0f );
	int nCluster = g_pEngineServer->GetClusterForOrigin( vecTestPos );
	if ( nCluster < 0 )
		nCluster = g_pEngineServer->GetClusterForOrigin( vecFocusPos );

	int nFound = 0;

#ifdef MAPBASE
	if ( cl_worldlight_use_new_method.GetBool() && nCluster >= 0 && nCluster < m_WorldLightsInCluster.Count() )
	{
		const int nCount = m_WorldLightsInCluster[nCluster].lightCount;
		const int nFirst = m_WorldLightsInCluster[nCluster].firstLight;
		for ( int j = 0; j < nCount; ++j )
		{
			const int iIdx = m_WorldLightsIndexList[nFirst + j];
			const dworldlight_t &light = m_pWorldLights[iIdx];
			if ( light.type == emit_skylight || light.type == emit_skyambient )
				continue;

			// Evaluate against both the player AND the focus area 120u ahead of camera so
			// lamps lighting nearby NPCs (Alyx, Vortigaunt) don't drop out as you step back!
			const Vector vecDeltaPl = light.origin - vecTestPos;
			const Vector vecDeltaFoc = light.origin - vecFocusPos;
			const float flDistPlSq = vecDeltaPl.LengthSqr();
			const float flDistFocSq = vecDeltaFoc.LengthSqr();
			const bool bUseFocus = ( flDistFocSq < flDistPlSq );
			const Vector &vecDelta = bUseFocus ? vecDeltaFoc : vecDeltaPl;
			const Vector &vecRef = bUseFocus ? vecFocusPos : vecTestPos;
			const float flDistSqr = bUseFocus ? flDistFocSq : flDistPlSq;

			if ( flDistSqr < 14.0f * 14.0f || flDistSqr > 560.0f * 560.0f )
				continue;

			const float flMaxRad = ( light.radius > 32.0f ) ? light.radius : 520.0f;
			if ( flDistSqr >= flMaxRad * flMaxRad )
				continue;

			const float flDist = sqrtf( flDistSqr );
			const Vector vecFromLamp = -vecDelta / flDist;

			bool bIsSpot = ( light.type == emit_spotlight || light.type == emit_surface );
			Vector vecDir( 0.0f, 0.0f, -1.0f );
			float flInnerCos = -1.0f;
			float flOuterCos = -1.0f;
			float flFovDeg = 135.0f;

			if ( bIsSpot && light.normal.LengthSqr() > 1e-4f )
			{
				vecDir = light.normal;
				vecDir.NormalizeInPlace();
				flInnerCos = clamp( light.stopdot, 0.05f, 0.99f );
				flOuterCos = clamp( light.stopdot2, 0.02f, flInnerCos );
				if ( light.type == emit_surface )
				{
					flInnerCos = 0.35f;
					flOuterCos = 0.05f;
				}
				const float flCosToRef = DotProduct( vecFromLamp, vecDir );
				if ( flCosToRef < Max( flOuterCos - 0.20f, 0.0f ) )
					continue;

				const float flHalfConeDeg = RAD2DEG( acosf( clamp( flOuterCos, 0.18f, 0.96f ) ) );
				flFovDeg = clamp( flHalfConeDeg * 2.0f + 12.0f, 65.0f, 134.0f );
			}
			else
			{
				bIsSpot = false;
				if ( light.origin.z > vecPlayerPos.z + 32.0f )
				{
					// Overhead ceiling omnidirectional bulb: point nearly straight down with
					// 140-deg FOV -> full 360-deg room coverage AND static cached sLampWorld!
					Vector vecHoriz( vecRef.x - light.origin.x, vecRef.y - light.origin.y, 0.0f );
					if ( vecHoriz.LengthSqr() > 1e-4f )
						vecHoriz.NormalizeInPlace();
					else
						vecHoriz.Init();
					vecDir = Vector( 0.0f, 0.0f, -1.0f ) + vecHoriz * 0.15f;
					vecDir.NormalizeInPlace();
					flFovDeg = 140.0f;
				}
				else
				{
					// Wall-mounted or low point light (e.g. console glow)
					vecDir = ( vecRef - Vector( 0.0f, 0.0f, 12.0f ) ) - light.origin;
					if ( vecDir.LengthSqr() > 1e-4f )
						vecDir.NormalizeInPlace();
					else
						vecDir = Vector( 0.0f, 0.0f, -1.0f );
					vecDir.z -= 0.15f;
					vecDir.NormalizeInPlace();
					flFovDeg = 135.0f;
				}
			}

			const float flRatio = Engine_WorldLightDistanceFalloff( &light, vecDelta );
			const Vector vecAtten = light.intensity * flRatio;
			float flScore = vecAtten.Length();
			if ( flScore < 0.12f )
				continue;

			// Deduplicate co-located fill bulbs inside the same light fixture (Valve often pairs
			// a dim point light 16u below a bright light_spot at the exact same ceiling lamp)
			bool bDuplicateFixture = false;
			for ( int k = 0; k < nFound; ++k )
			{
				if ( pOutLamps[k].vecOrigin.DistToSqr( light.origin ) < 72.0f * 72.0f )
				{
					if ( flScore <= pOutLamps[k].flScore )
					{
						bDuplicateFixture = true;
						break;
					}
					// Replace the dimmer co-located lamp in-place
					pOutLamps[k].flScore = -1.0f;
				}
			}
			if ( bDuplicateFixture )
				continue;

			// Hysteresis bonus for currently active lamps to prevent popping midway between two equal lamps
			for ( int p = 0; p < nPrevCount; ++p )
			{
				if ( pPrevIndices && pPrevIndices[p] == iIdx )
				{
					flScore *= 1.22f;
					break;
				}
			}

			// Prefer lamps above the player (overhead ceiling/wall lights)
			if ( light.origin.z > vecPlayerPos.z + 20.0f )
				flScore *= 1.25f;

			// Compact any replaced co-located slot before insertion
			int nWrite = 0;
			for ( int k = 0; k < nFound; ++k )
			{
				if ( pOutLamps[k].flScore >= 0.0f )
					pOutLamps[nWrite++] = pOutLamps[k];
			}
			nFound = nWrite;

			// Reject if already worse than all kept lamps before paying for LOS trace
			if ( nFound >= nMaxLamps && flScore <= pOutLamps[nFound - 1].flScore )
				continue;

			// Multi-point static world+props LOS check: ignore dynamic NPCs/props and allow
			// lamp if visible from chest, eye, OR focus point (no pipe/ledge/NPC blinking!)
			const Vector &vecAltRef = bUseFocus ? vecTestPos : vecFocusPos;
			if ( !HasStaticLampLOS( vecRef, light.origin ) &&
				 !HasStaticLampLOS( vecEyePos, light.origin ) &&
				 !HasStaticLampLOS( vecAltRef, light.origin ) )
				continue;

			ForwardPlusLocalLamp_t cand;
			cand.vecOrigin = light.origin;
			cand.vecDirection = vecDir;
			cand.vecIntensity = light.intensity;
			cand.flRadius = clamp( flMaxRad, 240.0f, 520.0f );
			cand.flInnerCos = flInnerCos;
			cand.flOuterCos = flOuterCos;
			cand.flFovDeg = flFovDeg;
			cand.flScore = flScore;
			cand.bIsSpot = bIsSpot;
			cand.iLightIndex = iIdx;

			// Insertion sort descending by score
			int ins = nFound;
			if ( ins < nMaxLamps )
				++nFound;
			else
				ins = nMaxLamps - 1;

			while ( ins > 0 && cand.flScore > pOutLamps[ins - 1].flScore )
			{
				pOutLamps[ins] = pOutLamps[ins - 1];
				--ins;
			}
			pOutLamps[ins] = cand;
		}
	}
#endif

	return nFound;
}

//-----------------------------------------------------------------------------
// Purpose: get the IVEngineServer, we need this for the PVS functions
//-----------------------------------------------------------------------------
bool CWorldLights::Init()
{
#ifdef MAPBASE
	// Moved to its own clientside interface after I found out it was possible
	// (still have no idea how or why this works)
	if ((g_pEngineServer = serverengine) == NULL)
		return false;

	return true;
#else
	factorylist_t factories;
	FactoryList_Retrieve(factories);

	if((g_pEngineServer = (IVEngineServer*)factories.appSystemFactory(INTERFACEVERSION_VENGINESERVER, NULL)) == NULL)
		return false;

	return true;
#endif
}

//-----------------------------------------------------------------------------
// Purpose: get all world lights from the BSP
//-----------------------------------------------------------------------------
void CWorldLights::LevelInitPreEntity()
{
	// Get the map path
	const char *pszMapName = modelinfo->GetModelName(modelinfo->GetModel(1));

	// Open map
	FileHandle_t hFile = g_pFullFileSystem->Open(pszMapName, "rb");
	if(!hFile)
	{
		Warning("CWorldLights: unable to open map\n");
		return;
	}

	// Read the BSP header. We don't need to do any version checks, etc. as we
	// can safely assume that the engine did this for us
	dheader_t hdr;
	g_pFullFileSystem->Read(&hdr, sizeof(hdr), hFile);

	// Prefer HDR worldlights lump when available (matches HDR lightmaps on stock & custom maps)
	lump_t &lightLump = ( hdr.lumps[LUMP_WORLDLIGHTS_HDR].filelen > 0 )
		? hdr.lumps[LUMP_WORLDLIGHTS_HDR]
		: hdr.lumps[LUMP_WORLDLIGHTS];

	// If we can't divide the lump data into a whole number of worldlights,
	// then the BSP format changed and we're unaware
	if(lightLump.filelen % sizeof(dworldlight_t))
	{
		Warning("CWorldLights: unknown world light lump\n");

		// Close file
		g_pFullFileSystem->Close(hFile);
		return;
	}

	g_pFullFileSystem->Seek(hFile, lightLump.fileofs, FILESYSTEM_SEEK_HEAD);

	// Allocate memory for the worldlights
	m_nWorldLights = lightLump.filelen / sizeof(dworldlight_t);
	m_pWorldLights = new dworldlight_t[m_nWorldLights];

	// Read worldlights
	g_pFullFileSystem->Read(m_pWorldLights, lightLump.filelen, hFile);

	// Also read SunSpreadAngle from light_environment in LUMP_ENTITIES so Forward+ CSM
	// matches VRAD's exact baked sun penumbra width on every stock and custom map!
	m_flSunSpreadAngle = 2.5f;
	const lump_t &entLump = hdr.lumps[LUMP_ENTITIES];
	if ( entLump.filelen > 0 && entLump.filelen < 4 * 1024 * 1024 )
	{
		char *pEntBuf = new char[entLump.filelen + 1];
		g_pFullFileSystem->Seek( hFile, entLump.fileofs, FILESYSTEM_SEEK_HEAD );
		g_pFullFileSystem->Read( pEntBuf, entLump.filelen, hFile );
		pEntBuf[entLump.filelen] = '\0';

		const char *pCur = pEntBuf;
		while ( ( pCur = strchr( pCur, '{' ) ) != NULL )
		{
			const char *pEnd = strchr( pCur, '}' );
			if ( !pEnd )
				break;

			const char *pCls = strstr( pCur, "\"light_environment\"" );
			if ( pCls && pCls < pEnd )
			{
				const char *pKey = strstr( pCur, "\"SunSpreadAngle\"" );
				if ( pKey && pKey < pEnd )
				{
					const char *pValStart = strchr( pKey + 16, '"' );
					if ( pValStart && pValStart < pEnd )
					{
						float flSpread = (float)atof( pValStart + 1 );
						if ( flSpread > 0.0f )
						{
							m_flSunSpreadAngle = clamp( flSpread, 0.5f, 12.0f );
						}
					}
				}
				break;
			}
			pCur = pEnd + 1;
		}
		delete[] pEntBuf;
	}

	g_pFullFileSystem->Close(hFile);

	DevMsg("CWorldLights: load successful (%d lights at 0x%p)\n", m_nWorldLights, m_pWorldLights);

#ifdef MAPBASE
	// Now that the lights have been gathered, begin separating them into lists for each PVS cluster.
	// This code is adapted from the soundscape cluster list code (see soundscape_system.cpp) and is intended to
	// reduce frame drops in large maps which use dynamic RTT shadow angles.
	CUtlVector<bbox_t> clusterbounds;
	int clusterCount = g_pEngineServer->GetClusterCount();
	clusterbounds.SetCount( clusterCount );
	g_pEngineServer->GetAllClusterBounds( clusterbounds.Base(), clusterCount );
	m_WorldLightsInCluster.SetCount(clusterCount);
	for ( int i = 0; i < clusterCount; i++ )
	{
		m_WorldLightsInCluster[i].lightCount = 0;
		m_WorldLightsInCluster[i].firstLight = 0;
	}
	unsigned char myPVS[16 * 1024];
	CUtlVector<short> clusterIndexList;
	CUtlVector<short> lightIndexList;

	// Find the clusters visible from each light, then add it to those clusters' light lists
	// (Also try to clip for radius if possible)
	for (int i = 0; i < m_nWorldLights; ++i)
	{
		dworldlight_t *light = &m_pWorldLights[i];

		// Assign the sun to its own pointer and never treat skyambient as a local lamp
		if (light->type == emit_skylight)
		{
			m_iSunIndex = i;
			continue;
		}
		if (light->type == emit_skyambient)
		{
			continue;
		}

		float radiusSq = light->radius * light->radius;
		if (radiusSq == 0.0f)
		{
			// TODO: Use intensity instead?
			radiusSq = FLT_MAX;
		}

		g_pEngineServer->GetPVSForCluster( light->cluster, sizeof( myPVS ), myPVS );
		for ( int j = 0; j < clusterCount; j++ )
		{
			if ( myPVS[ j >> 3 ] & (1<<(j&7)) )
			{
				float distSq = CalcSqrDistanceToAABB( clusterbounds[j].mins, clusterbounds[j].maxs, light->origin );
				if ( distSq < radiusSq )
				{
					m_WorldLightsInCluster[j].lightCount++;
					clusterIndexList.AddToTail(j);
					lightIndexList.AddToTail(i);
				}
			}
		}
	}

	m_WorldLightsIndexList.SetCount(lightIndexList.Count());

	// Compute the starting index of each cluster
	int firstLight = 0;
	for ( int i = 0; i < clusterCount; i++ )
	{
		m_WorldLightsInCluster[i].firstLight = firstLight;
		firstLight += m_WorldLightsInCluster[i].lightCount;
		m_WorldLightsInCluster[i].lightCount = 0;
	}

	// Now add each light index to the appropriate cluster's list
	for ( int i = 0; i < lightIndexList.Count(); i++ )
	{
		int cluster = clusterIndexList[i];
		int outIndex = m_WorldLightsInCluster[cluster].lightCount + m_WorldLightsInCluster[cluster].firstLight;
		m_WorldLightsInCluster[cluster].lightCount++;
		m_WorldLightsIndexList[outIndex] = lightIndexList[i];
	}

	//DevMsg( "CWorldLights: Light clusters list has %i elements; Light index list has %i\n", m_WorldLightsInCluster.Count(), m_WorldLightsIndexList.Count() );
#endif
}

//-----------------------------------------------------------------------------
// Purpose: find the brightest light source at a point
//-----------------------------------------------------------------------------
bool CWorldLights::GetBrightestLightSource(const Vector &vecPosition, Vector &vecLightPos, Vector &vecLightBrightness)
{
	if(!m_nWorldLights || !m_pWorldLights)
		return false;

	// Default light position and brightness to zero
	vecLightBrightness.Init();
	vecLightPos.Init();

	// Find the size of the PVS for our current position
	int nCluster = g_pEngineServer->GetClusterForOrigin(vecPosition);

#ifdef MAPBASE
	if (cl_worldlight_use_new_method.GetBool())
	{
		FindBrightestLightSourceNew( vecPosition, vecLightPos, vecLightBrightness, nCluster );
	}
	else
#endif
	{
		FindBrightestLightSourceOld( vecPosition, vecLightPos, vecLightBrightness, nCluster );
	}

	//engine->Con_NPrintf(m_nWorldLights, "result: %d", !vecLightBrightness.IsZero());
	return !vecLightBrightness.IsZero();
}

void CWorldLights::FindBrightestLightSourceOld( const Vector &vecPosition, Vector &vecLightPos, Vector &vecLightBrightness, int nCluster )
{
	// Find the size of the PVS for our current position
	int nPVSSize = g_pEngineServer->GetPVSForCluster(nCluster, 0, NULL);

	// Get the PVS at our position
	byte *pvs = new byte[nPVSSize];
	g_pEngineServer->GetPVSForCluster(nCluster, nPVSSize, pvs);

	// Iterate through all the worldlights
	for(int i = 0; i < m_nWorldLights; ++i)
	{
		dworldlight_t *light = &m_pWorldLights[i];

		// Skip skyambient
		if(light->type == emit_skyambient)
		{
			//engine->Con_NPrintf(i, "%d: skyambient", i);
			continue;
		}

		// Handle sun
		if(light->type == emit_skylight)
		{
			// Calculate sun position
			Vector vecAbsStart = vecPosition + Vector(0,0,30);
			Vector vecAbsEnd = vecAbsStart - (light->normal * MAX_TRACE_LENGTH);

			trace_t tr;
			UTIL_TraceLine(vecPosition, vecAbsEnd, MASK_OPAQUE, NULL, COLLISION_GROUP_NONE, &tr);

			// If we didn't hit anything then we have a problem
			if(!tr.DidHit())
			{
				//engine->Con_NPrintf(i, "%d: skylight: couldn't touch sky", i);
				continue;
			}

			// If we did hit something, and it wasn't the skybox, then skip
			// this worldlight
			if(!(tr.surface.flags & SURF_SKY) && !(tr.surface.flags & SURF_SKY2D))
			{
				//engine->Con_NPrintf(i, "%d: skylight: no sight to sun", i);
				continue;
			}

			// Act like we didn't find any valid worldlights, so the shadow
			// manager uses the default shadow direction instead (should be the
			// sun direction)

			delete[] pvs;

			return;
		}

		// Calculate square distance to this worldlight
		Vector vecDelta = light->origin - vecPosition;
		float flDistSqr = vecDelta.LengthSqr();
		float flRadiusSqr = light->radius * light->radius;

		// Skip lights that are out of our radius
		if(flRadiusSqr > 0 && flDistSqr >= flRadiusSqr)
		{
			//engine->Con_NPrintf(i, "%d: out-of-radius (dist: %d, radius: %d)", i, sqrt(flDistSqr), light->radius);
			continue;
		}

		// Is it out of our PVS?
		if(!g_pEngineServer->CheckOriginInPVS(light->origin, pvs, nPVSSize))
		{
			//engine->Con_NPrintf(i, "%d: out of PVS", i);
			continue;
		}

		// Calculate intensity at our position
		float flRatio = Engine_WorldLightDistanceFalloff(light, vecDelta);
		Vector vecIntensity = light->intensity * flRatio;

		// Is this light more intense than the one we already found?
		if(vecIntensity.LengthSqr() <= vecLightBrightness.LengthSqr())
		{
			//engine->Con_NPrintf(i, "%d: too dim", i);
			continue;
		}

		// Can we see the light?
		trace_t tr;
		Vector vecAbsStart = vecPosition + Vector(0,0,30);
		UTIL_TraceLine(vecAbsStart, light->origin, MASK_OPAQUE, NULL, COLLISION_GROUP_NONE, &tr);

		if(tr.DidHit())
		{
			//engine->Con_NPrintf(i, "%d: trace failed", i);
			continue;
		}

		vecLightPos = light->origin;
		vecLightBrightness = vecIntensity;

		//engine->Con_NPrintf(i, "%d: set (%.2f)", i, vecIntensity.Length());
	}

	delete[] pvs;
}

#ifdef MAPBASE
void CWorldLights::FindBrightestLightSourceNew( const Vector &vecPosition, Vector &vecLightPos, Vector &vecLightBrightness, int nCluster )
{
	// Handle sun
	if (m_iSunIndex != -1)
	{
		dworldlight_t *light = &m_pWorldLights[m_iSunIndex];

		// Calculate sun position
		Vector vecAbsStart = vecPosition + Vector(0,0,30);
		Vector vecAbsEnd = vecAbsStart - (light->normal * MAX_TRACE_LENGTH);

		trace_t tr;
		UTIL_TraceLine(vecPosition, vecAbsEnd, MASK_OPAQUE, NULL, COLLISION_GROUP_NONE, &tr);

		// If we didn't hit anything then we have a problem
		if(tr.DidHit())
		{
			// If we did hit something, and it wasn't the skybox, then skip
			// this worldlight
			if((tr.surface.flags & SURF_SKY) || (tr.surface.flags & SURF_SKY2D))
			{
				// Act like we didn't find any valid worldlights, so the shadow
				// manager uses the default shadow direction instead (should be the
				// sun direction)

				return;
			}
		}
	}

	// Iterate through all the worldlights
	if ( nCluster >= 0 && nCluster < m_WorldLightsInCluster.Count() )
	{
		// find all soundscapes that could possibly attach to this player and update them
		for ( int j = 0; j < m_WorldLightsInCluster[nCluster].lightCount; j++ )
		{
			int ssIndex = m_WorldLightsIndexList[m_WorldLightsInCluster[nCluster].firstLight + j];
			dworldlight_t *light = &m_pWorldLights[ssIndex];
			if ( light->type == emit_skyambient || light->type == emit_skylight )
				continue;

			// Calculate square distance to this worldlight
			Vector vecDelta = light->origin - vecPosition;
			float flDistSqr = vecDelta.LengthSqr();
			float flRadiusSqr = light->radius * light->radius;

			// Skip lights that are out of our radius
			if(flRadiusSqr > 0 && flDistSqr >= flRadiusSqr)
			{
				//engine->Con_NPrintf(i, "%d: out-of-radius (dist: %d, radius: %d)", i, sqrt(flDistSqr), light->radius);
				continue;
			}

			// Calculate intensity at our position
			float flRatio = Engine_WorldLightDistanceFalloff(light, vecDelta);
			Vector vecIntensity = light->intensity * flRatio;

			// Is this light more intense than the one we already found?
			if(vecIntensity.LengthSqr() <= vecLightBrightness.LengthSqr())
			{
				//engine->Con_NPrintf(i, "%d: too dim", i);
				continue;
			}

			// Can we see the light?
			trace_t tr;
			Vector vecAbsStart = vecPosition + Vector(0,0,30);
			UTIL_TraceLine(vecAbsStart, light->origin, MASK_OPAQUE, NULL, COLLISION_GROUP_NONE, &tr);

			if(tr.DidHit())
			{
				//engine->Con_NPrintf(i, "%d: trace failed", i);
				continue;
			}

			vecLightPos = light->origin;
			vecLightBrightness = vecIntensity;

			//engine->Con_NPrintf(i, "%d: set (%.2f)", i, vecIntensity.Length());
		}
	}
}
#endif
