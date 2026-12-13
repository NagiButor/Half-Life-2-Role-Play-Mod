//========= HL2RPM ============================================================//
//
// Purpose: Forward+ renderer — manages the Forward / Forward+ mode ConVar,
//          automatic & Hammer-authored Parallax-Corrected Cubemaps (PCC),
//          and render pipeline extension points.
//
// How automatic Parallax-Corrected Cubemaps work on stock & custom BSPs:
//   1. When a map loads, we scan all loaded materials that support the
//      Mapbase/SDK parallax shader parameters ($envmapparallax,
//      $envmapparallaxobb1..3, $envmaporigin) — SDK_LightmappedGeneric,
//      SDK_WorldVertexTransition, SDK_ShatteredGlass, sdk_windowimposter.
//   2. Any material whose VMT already has Hammer-authored $envmapparallax 1
//      keeps its exact authored OBB matrix.
//   3. For standard stock-map cubemap materials ($envmap "maps/<map>/cX_Y_Z"),
//      we parse the cubemap capture origin (X, Y, Z) and automatically measure
//      the enclosing room AABB using a 3x3 grid of MASK_SOLID_BRUSHONLY traces
//      per cardinal direction (+/-X, +/-Y, +/-Z), taking the upper-median hit
//      distance so thin pillars or narrow doorways don't distort the room box.
//   4. The room AABB [boxMin, boxMax] is encoded into the inverse local-space
//      matrix mapping boxMin -> (0,0,0) and boxMax -> (1,1,1):
//        obb1 = [ 1/Sx,  0,     0,    -boxMin.x / Sx ]
//        obb2 = [ 0,     1/Sy,  0,    -boxMin.y / Sy ]
//        obb3 = [ 0,     0,     1/Sz, -boxMin.z / Sz ]
//      matching SDK_lightmappedgeneric_ps20b/ps30 (Sebastien Lagarde's PCC).
//   5. Toggling r_forwardplus or r_forwardplus_pcc refreshes the tracked
//      materials via RefreshPreservingMaterialVars() on the next PreRender
//      for instant live switching between Forward and Forward+.
//
//=============================================================================//

#include "cbase.h"
#include "hl2rpm_forwardplus.h"
#include "igamesystem.h"
#include "tier0/icommandline.h"
#include "view_shared.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/itexture.h"
#include "engine/ivdebugoverlay.h"
#include "KeyValues.h"
#include "utlvector.h"
#include <stdlib.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static void OnForwardPlusModeChanged( IConVar *pVar, const char *pOldValue, float flOldValue );
static void OnForwardPlusPCCChanged( IConVar *pVar, const char *pOldValue, float flOldValue );

ConVar r_forwardplus(
	"r_forwardplus", "0", FCVAR_ARCHIVE,
	"Renderer mode: 0 = Classic Forward, 1 = Forward+",
	true, 0.0f, true, 1.0f,
	OnForwardPlusModeChanged );

ConVar r_forwardplus_pcc(
	"r_forwardplus_pcc", "1", FCVAR_ARCHIVE,
	"Forward+: Parallax-Corrected Cubemaps (0 = off, 1 = on)",
	true, 0.0f, true, 1.0f,
	OnForwardPlusPCCChanged );

static ConVar r_forwardplus_pcc_debug(
	"r_forwardplus_pcc_debug", "0", FCVAR_CHEAT,
	"Forward+: draw measured cubemap OBB boxes (1 = nearest cubemap, 2 = all cubemaps within 1500 units)" );

static ConVar r_forwardplus_pcc_maxdist(
	"r_forwardplus_pcc_maxdist", "2048", 0,
	"Forward+: maximum trace distance per axis when auto-measuring cubemap room bounds",
	true, 128.0f, true, 8192.0f );

static ConVar r_forwardplus_pcc_pad(
	"r_forwardplus_pcc_pad", "6.0", 0,
	"Forward+: outward padding (units) added to measured cubemap bounds so boundary surfaces stay inside (0..1)",
	true, 0.0f, true, 64.0f );

static bool s_bForwardPlusForceDisabled = false;
static bool s_bPCCStateDirty = false;
static bool s_bPCCNeedsScan = false;
static bool s_bPCCApplied = false;

bool ForwardPlus_IsEnabled()
{
	if ( s_bForwardPlusForceDisabled )
		return false;
	return r_forwardplus.GetBool();
}

bool ForwardPlus_IsPCCEnabled()
{
	return ForwardPlus_IsEnabled() && r_forwardplus_pcc.GetBool();
}

// ---------------------------------------------------------------------------
// Parallax-Corrected Cubemaps data structures & helpers
// ---------------------------------------------------------------------------
struct PCC_CubemapBox_t
{
	int ix, iy, iz;
	Vector vecOrigin;
	Vector vecBoxMin;
	Vector vecBoxMax;
	float obb1[4];
	float obb2[4];
	float obb3[4];
	bool bOutdoor;
};

struct PCC_MaterialEntry_t
{
	IMaterial *pMaterial;
	KeyValues *pStockKV;		// Snapshot of original stock VMT params (non-NULL when dynamically upgraded from stock shader)
	char szSDKShader[48];		// Target SDK_* shader name (e.g. "SDK_LightmappedGeneric")
	int iCubemapIndex;			// -1 if Hammer-authored only
	bool bAuthoredParallax;		// true if VMT already had $envmapparallax 1
	bool bNativeSDKShader;		// true if VMT natively loaded as SDK_* shader
	bool bCurrentlyUpgraded;	// true if stock material is currently switched to SDK_*
};

static CUtlVector< PCC_CubemapBox_t > s_Cubemaps;
static CUtlVector< PCC_MaterialEntry_t > s_PCCMaterials;

static void ClearPCCData()
{
	for ( int i = 0; i < s_PCCMaterials.Count(); ++i )
	{
		if ( s_PCCMaterials[i].pStockKV )
		{
			s_PCCMaterials[i].pStockKV->deleteThis();
			s_PCCMaterials[i].pStockKV = NULL;
		}
	}
	s_Cubemaps.Purge();
	s_PCCMaterials.Purge();
	s_bPCCApplied = false;
}

static bool MapStockShaderToSDK( const char *pszShaderName, char *pszOutBase, size_t nBaseSize, char *pszOutSDK, size_t nSDKSize )
{
	if ( !pszShaderName || !pszShaderName[0] )
		return false;

	if ( !Q_strnicmp( pszShaderName, "LightmappedGeneric", 18 ) )
	{
		Q_strncpy( pszOutBase, "LightmappedGeneric", nBaseSize );
		Q_strncpy( pszOutSDK, "SDK_LightmappedGeneric", nSDKSize );
		return true;
	}
	if ( !Q_strnicmp( pszShaderName, "WorldVertexTransition", 21 ) )
	{
		Q_strncpy( pszOutBase, "WorldVertexTransition", nBaseSize );
		Q_strncpy( pszOutSDK, "SDK_WorldVertexTransition", nSDKSize );
		return true;
	}
	if ( !Q_strnicmp( pszShaderName, "ShatteredGlass", 14 ) )
	{
		Q_strncpy( pszOutBase, "ShatteredGlass", nBaseSize );
		Q_strncpy( pszOutSDK, "SDK_ShatteredGlass", nSDKSize );
		return true;
	}
	return false;
}

static bool ShouldSkipParamForSnapshot( const char *pszName )
{
	if ( !pszName || !pszName[0] )
		return true;

	return !Q_stricmp( pszName, "$flags" )
		|| !Q_stricmp( pszName, "$flags_defined" )
		|| !Q_stricmp( pszName, "$flags2" )
		|| !Q_stricmp( pszName, "$flags_defined2" )
		|| !Q_stricmp( pszName, "$envmapparallax" )
		|| !Q_stricmp( pszName, "$envmapparallaxobb1" )
		|| !Q_stricmp( pszName, "$envmapparallaxobb2" )
		|| !Q_stricmp( pszName, "$envmapparallaxobb3" )
		|| !Q_stricmp( pszName, "$envmaporigin" )
		|| !Q_stricmp( pszName, "$flashlighttexture" )
		|| !Q_stricmp( pszName, "$flashlighttextureframe" )
		|| !Q_stricmp( pszName, "$fbtexture" )
		|| !Q_stricmp( pszName, "$lightmap" );
}

static KeyValues *BuildMaterialKeyValuesSnapshot( IMaterial *pMat, const char *pszShaderName )
{
	KeyValues *pKV = new KeyValues( pszShaderName );

	IMaterialVar **ppVars = pMat->GetShaderParams();
	const int nVars = pMat->ShaderParamCount();
	for ( int i = 0; i < nVars; ++i )
	{
		IMaterialVar *pVar = ppVars[i];
		if ( !pVar || !pVar->IsDefined() )
			continue;

		const char *pszName = pVar->GetName();
		if ( ShouldSkipParamForSnapshot( pszName ) )
			continue;

		switch ( pVar->GetType() )
		{
			case MATERIAL_VAR_TYPE_TEXTURE:
			{
				ITexture *pTex = pVar->GetTextureValue();
				if ( pTex && pTex->GetName() && pTex->GetName()[0] )
					pKV->SetString( pszName, pTex->GetName() );
				break;
			}
			case MATERIAL_VAR_TYPE_STRING:
			{
				const char *pszVal = pVar->GetStringValue();
				if ( pszVal && pszVal[0] )
					pKV->SetString( pszName, pszVal );
				break;
			}
			case MATERIAL_VAR_TYPE_INT:
				pKV->SetInt( pszName, pVar->GetIntValue() );
				break;
			case MATERIAL_VAR_TYPE_FLOAT:
				pKV->SetFloat( pszName, pVar->GetFloatValue() );
				break;
			case MATERIAL_VAR_TYPE_VECTOR:
			{
				const int nComps = clamp( pVar->VectorSize(), 1, 4 );
				const float *v = pVar->GetVecValue();
				char szVec[128];
				if ( nComps == 2 )
					Q_snprintf( szVec, sizeof( szVec ), "[%.6g %.6g]", v[0], v[1] );
				else if ( nComps == 3 )
					Q_snprintf( szVec, sizeof( szVec ), "[%.6g %.6g %.6g]", v[0], v[1], v[2] );
				else if ( nComps == 4 )
					Q_snprintf( szVec, sizeof( szVec ), "[%.6g %.6g %.6g %.6g]", v[0], v[1], v[2], v[3] );
				else
					Q_snprintf( szVec, sizeof( szVec ), "%.6g", v[0] );
				pKV->SetString( pszName, szVec );
				break;
			}
			default:
				break;
		}
	}

	// Explicitly preserve VMT boolean flags that live in $flags
	struct FlagMapping_t { MaterialVarFlags_t flag; const char *pszKey; };
	static const FlagMapping_t s_FlagMap[] =
	{
		{ MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK, "$normalmapalphaenvmapmask" },
		{ MATERIAL_VAR_BASEALPHAENVMAPMASK,      "$basealphaenvmapmask" },
		{ MATERIAL_VAR_TRANSLUCENT,              "$translucent" },
		{ MATERIAL_VAR_ALPHATEST,                "$alphatest" },
		{ MATERIAL_VAR_NOCULL,                   "$nocull" },
		{ MATERIAL_VAR_SELFILLUM,                "$selfillum" },
		{ MATERIAL_VAR_ADDITIVE,                 "$additive" },
		{ MATERIAL_VAR_VERTEXCOLOR,              "$vertexcolor" },
		{ MATERIAL_VAR_VERTEXALPHA,              "$vertexalpha" },
		{ MATERIAL_VAR_DECAL,                    "$decal" },
		{ MATERIAL_VAR_NOFOG,                    "$nofog" },
		{ MATERIAL_VAR_IGNOREZ,                  "$ignorez" },
		{ MATERIAL_VAR_SUPPRESS_DECALS,          "$nodecal" },
		{ MATERIAL_VAR_ALLOWALPHATOCOVERAGE,     "$allowalphatocoverage" },
	};
	for ( int f = 0; f < ARRAYSIZE( s_FlagMap ); ++f )
	{
		if ( pMat->GetMaterialVarFlag( s_FlagMap[f].flag ) )
			pKV->SetInt( s_FlagMap[f].pszKey, 1 );
	}

	return pKV;
}

static bool HasNonIdentityTextureTransform( IMaterial *pMat )
{
	static const char *s_pszTransforms[] = { "$basetexturetransform", "$bumptransform", "$detailtexturetransform", "$envmapmasktransform" };
	for ( int i = 0; i < ARRAYSIZE( s_pszTransforms ); ++i )
	{
		bool bFound = false;
		IMaterialVar *pVar = pMat->FindVar( s_pszTransforms[i], &bFound, false );
		if ( bFound && pVar && pVar->IsDefined() && pVar->GetType() == MATERIAL_VAR_TYPE_MATRIX && !pVar->MatrixIsIdentity() )
			return true;
	}
	return false;
}

// Parses a cubemap world origin from Source's patched $envmap naming convention:
//   "maps/<mapname>/c-3996_-810_137" or "maps/<mapname>/c-3996_-810_137.hdr"
static bool ParseCubemapOriginFromEnvmap( const char *pszEnvmap, int &outX, int &outY, int &outZ )
{
	if ( !pszEnvmap || !pszEnvmap[0] )
		return false;

	// Locate the filename after the last slash
	const char *pSlash = strrchr( pszEnvmap, '/' );
	const char *pBack = strrchr( pszEnvmap, '\\' );
	const char *pName = ( pBack && ( !pSlash || pBack > pSlash ) ) ? ( pBack + 1 ) : ( pSlash ? pSlash + 1 : pszEnvmap );

	if ( pName[0] != 'c' && pName[0] != 'C' )
		return false;

	const char *p = pName + 1;
	char *pEnd = NULL;

	long lx = strtol( p, &pEnd, 10 );
	if ( pEnd == p || *pEnd != '_' )
		return false;
	p = pEnd + 1;

	long ly = strtol( p, &pEnd, 10 );
	if ( pEnd == p || *pEnd != '_' )
		return false;
	p = pEnd + 1;

	long lz = strtol( p, &pEnd, 10 );
	if ( pEnd == p )
		return false;

	// Must end at string terminator or extension (.hdr / .vtf)
	if ( *pEnd != '\0' && *pEnd != '.' )
		return false;

	outX = (int)lx;
	outY = (int)ly;
	outZ = (int)lz;
	return true;
}

static void SortFloats( float *pVals, int nCount )
{
	for ( int i = 1; i < nCount; ++i )
	{
		float key = pVals[i];
		int j = i - 1;
		while ( j >= 0 && pVals[j] > key )
		{
			pVals[j + 1] = pVals[j];
			--j;
		}
		pVals[j + 1] = key;
	}
}

// Measures the enclosing room AABB around a cubemap origin using a 3x3 grid of
// world-brush traces along each of the 6 cardinal directions.
static void MeasureCubemapRoomAABB( const Vector &vecOrigin, Vector &vecBoxMin, Vector &vecBoxMax, bool &bOutOutdoor )
{
	const float flMaxDist = r_forwardplus_pcc_maxdist.GetFloat();
	const float flPad = r_forwardplus_pcc_pad.GetFloat();

	static const Vector s_Dirs[6] =
	{
		Vector(  1.0f,  0.0f,  0.0f ),
		Vector( -1.0f,  0.0f,  0.0f ),
		Vector(  0.0f,  1.0f,  0.0f ),
		Vector(  0.0f, -1.0f,  0.0f ),
		Vector(  0.0f,  0.0f,  1.0f ),
		Vector(  0.0f,  0.0f, -1.0f ),
	};
	static const Vector s_AxisU[6] =
	{
		Vector( 0.0f, 1.0f, 0.0f ), Vector( 0.0f, 1.0f, 0.0f ),
		Vector( 1.0f, 0.0f, 0.0f ), Vector( 1.0f, 0.0f, 0.0f ),
		Vector( 1.0f, 0.0f, 0.0f ), Vector( 1.0f, 0.0f, 0.0f ),
	};
	static const Vector s_AxisV[6] =
	{
		Vector( 0.0f, 0.0f, 1.0f ), Vector( 0.0f, 0.0f, 1.0f ),
		Vector( 0.0f, 0.0f, 1.0f ), Vector( 0.0f, 0.0f, 1.0f ),
		Vector( 0.0f, 1.0f, 0.0f ), Vector( 0.0f, 1.0f, 0.0f ),
	};
	static const float s_GridOffsets[3] = { -28.0f, 0.0f, 28.0f };

	CTraceFilterWorldOnly worldFilter;
	float flFaceDist[6];
	int nOutdoorFaces = 0;

	for ( int f = 0; f < 6; ++f )
	{
		const Vector &dir = s_Dirs[f];
		const Vector &u = s_AxisU[f];
		const Vector &v = s_AxisV[f];

		float dists[9];
		int nDists = 0;
		int nSkyHits = 0;

		for ( int iu = 0; iu < 3; ++iu )
		{
			for ( int iv = 0; iv < 3; ++iv )
			{
				Vector vecStart = vecOrigin;
				const float du = s_GridOffsets[iu];
				const float dv = s_GridOffsets[iv];

				if ( du != 0.0f || dv != 0.0f )
				{
					Vector vecTarget = vecOrigin + u * du + v * dv;
					Ray_t offsetRay;
					offsetRay.Init( vecOrigin, vecTarget );
					trace_t trOff;
					enginetrace->TraceRay( offsetRay, MASK_SOLID_BRUSHONLY, &worldFilter, &trOff );
					if ( trOff.startsolid )
					{
						vecStart = vecOrigin;
					}
					else if ( trOff.DidHit() )
					{
						// Back off slightly from the side wall so the main ray doesn't start inside solid
						Vector vecDelta = trOff.endpos - vecOrigin;
						const float flLen = vecDelta.Length();
						if ( flLen > 4.0f )
							vecStart = vecOrigin + vecDelta * ( ( flLen - 2.0f ) / flLen );
						else
							vecStart = vecOrigin;
					}
					else
					{
						vecStart = vecTarget;
					}
				}

				Ray_t ray;
				ray.Init( vecStart, vecStart + dir * flMaxDist );
				trace_t tr;
				enginetrace->TraceRay( ray, MASK_SOLID_BRUSHONLY, &worldFilter, &tr );

				float d = flMaxDist;
				if ( tr.startsolid )
				{
					d = 32.0f;
				}
				else if ( !tr.DidHit() )
				{
					d = flMaxDist;
					++nSkyHits;
				}
				else if ( ( tr.surface.flags & SURF_SKY ) != 0 )
				{
					d = Max( DotProduct( tr.endpos - vecOrigin, dir ), 1024.0f );
					++nSkyHits;
				}
				else
				{
					d = DotProduct( tr.endpos - vecOrigin, dir );
				}

				dists[nDists++] = clamp( d, 16.0f, flMaxDist );
			}
		}

		SortFloats( dists, nDists );

		// Upper-median (67th percentile) ignores narrow columns/trims while resisting
		// 1-2 rays escaping through a doorway or window.
		float flChosen = dists[ ( nDists * 2 ) / 3 ];
		if ( nSkyHits >= 5 )
		{
			flChosen = Max( flChosen, 1536.0f );
			++nOutdoorFaces;
		}

		flFaceDist[f] = clamp( flChosen + flPad, 20.0f, flMaxDist );
	}

	bOutOutdoor = ( nOutdoorFaces >= 2 );

	vecBoxMax.x = vecOrigin.x + flFaceDist[0];
	vecBoxMin.x = vecOrigin.x - flFaceDist[1];
	vecBoxMax.y = vecOrigin.y + flFaceDist[2];
	vecBoxMin.y = vecOrigin.y - flFaceDist[3];
	vecBoxMax.z = vecOrigin.z + flFaceDist[4];
	vecBoxMin.z = vecOrigin.z - flFaceDist[5];
}

static void ComputeOBBMatrixFromAABB( const Vector &vecBoxMin, const Vector &vecBoxMax, float obb1[4], float obb2[4], float obb3[4] )
{
	Vector vecSize = vecBoxMax - vecBoxMin;
	vecSize.x = Max( vecSize.x, 32.0f );
	vecSize.y = Max( vecSize.y, 32.0f );
	vecSize.z = Max( vecSize.z, 32.0f );

	const float invX = 1.0f / vecSize.x;
	const float invY = 1.0f / vecSize.y;
	const float invZ = 1.0f / vecSize.z;

	obb1[0] = invX; obb1[1] = 0.0f; obb1[2] = 0.0f; obb1[3] = -vecBoxMin.x * invX;
	obb2[0] = 0.0f; obb2[1] = invY; obb2[2] = 0.0f; obb2[3] = -vecBoxMin.y * invY;
	obb3[0] = 0.0f; obb3[1] = 0.0f; obb3[2] = invZ; obb3[3] = -vecBoxMin.z * invZ;
}

static int FindOrAddCubemap( int ix, int iy, int iz )
{
	for ( int i = 0; i < s_Cubemaps.Count(); ++i )
	{
		const PCC_CubemapBox_t &c = s_Cubemaps[i];
		if ( c.ix == ix && c.iy == iy && c.iz == iz )
			return i;
	}

	PCC_CubemapBox_t box;
	box.ix = ix;
	box.iy = iy;
	box.iz = iz;
	box.vecOrigin = Vector( (float)ix, (float)iy, (float)iz );
	MeasureCubemapRoomAABB( box.vecOrigin, box.vecBoxMin, box.vecBoxMax, box.bOutdoor );
	ComputeOBBMatrixFromAABB( box.vecBoxMin, box.vecBoxMax, box.obb1, box.obb2, box.obb3 );

	return s_Cubemaps.AddToTail( box );
}

static void ScanMapCubemapMaterials()
{
	ClearPCCData();

	if ( !materials || !enginetrace )
		return;

	int nAuthored = 0;
	int nStockUpgradeable = 0;
	for ( MaterialHandle_t h = materials->FirstMaterial(); h != materials->InvalidMaterial(); h = materials->NextMaterial( h ) )
	{
		IMaterial *pMat = materials->GetMaterial( h );
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;

		bool bHasEnvmap = false;
		IMaterialVar *pEnvmapVar = pMat->FindVar( "$envmap", &bHasEnvmap, false );
		if ( !bHasEnvmap || !pEnvmapVar || !pEnvmapVar->IsDefined() )
			continue;

		bool bHasParallax = false;
		IMaterialVar *pParallaxVar = pMat->FindVar( "$envmapparallax", &bHasParallax, false );

		char szBaseShader[48] = "";
		char szSDKShader[48] = "";
		const bool bNativeSDK = ( bHasParallax && pParallaxVar != NULL );
		if ( !bNativeSDK )
		{
			if ( pMat->HasProxy() || HasNonIdentityTextureTransform( pMat ) )
				continue;
			if ( !MapStockShaderToSDK( pMat->GetShaderName(), szBaseShader, sizeof( szBaseShader ), szSDKShader, sizeof( szSDKShader ) ) )
				continue;
		}

		// Preserve Hammer-authored parallax_obb materials without overwriting their OBB
		if ( bNativeSDK && pParallaxVar->GetIntValue() > 0 )
		{
			PCC_MaterialEntry_t entry;
			entry.pMaterial = pMat;
			entry.pStockKV = NULL;
			entry.szSDKShader[0] = '\0';
			entry.iCubemapIndex = -1;
			entry.bAuthoredParallax = true;
			entry.bNativeSDKShader = true;
			entry.bCurrentlyUpgraded = false;
			s_PCCMaterials.AddToTail( entry );
			++nAuthored;
			continue;
		}

		// Parse cubemap world coordinates from the patched $envmap texture path
		const char *pszEnvmap = NULL;
		if ( pEnvmapVar->GetType() == MATERIAL_VAR_TYPE_STRING )
		{
			pszEnvmap = pEnvmapVar->GetStringValue();
		}
		else if ( pEnvmapVar->GetType() == MATERIAL_VAR_TYPE_TEXTURE )
		{
			ITexture *pTex = pEnvmapVar->GetTextureValue();
			if ( pTex )
				pszEnvmap = pTex->GetName();
		}

		int cx = 0, cy = 0, cz = 0;
		if ( !ParseCubemapOriginFromEnvmap( pszEnvmap, cx, cy, cz ) )
			continue;

		const int iCube = FindOrAddCubemap( cx, cy, cz );
		PCC_MaterialEntry_t entry;
		entry.pMaterial = pMat;
		entry.pStockKV = bNativeSDK ? NULL : BuildMaterialKeyValuesSnapshot( pMat, szBaseShader );
		Q_strncpy( entry.szSDKShader, szSDKShader, sizeof( entry.szSDKShader ) );
		entry.iCubemapIndex = iCube;
		entry.bAuthoredParallax = false;
		entry.bNativeSDKShader = bNativeSDK;
		entry.bCurrentlyUpgraded = false;
		s_PCCMaterials.AddToTail( entry );
		if ( !bNativeSDK )
			++nStockUpgradeable;
	}

	Msg( "[HL2RPM Forward+] PCC scan: %d cubemaps, %d materials (%d stock upgradeable, %d Hammer-authored)\n",
		s_Cubemaps.Count(), s_PCCMaterials.Count(), nStockUpgradeable, nAuthored );
}

static void ApplyPCCState( bool bEnable )
{
	if ( !materials )
		return;

	ConVarRef matSpecular( "mat_specular" );
	const bool bEffectiveEnable = bEnable && ( !matSpecular.IsValid() || matSpecular.GetBool() );

	int nUpdated = 0;
	for ( int i = 0; i < s_PCCMaterials.Count(); ++i )
	{
		PCC_MaterialEntry_t &entry = s_PCCMaterials[i];
		IMaterial *pMat = entry.pMaterial;
		if ( !pMat || IsErrorMaterial( pMat ) )
			continue;

		if ( !entry.bNativeSDKShader )
		{
			if ( !entry.pStockKV )
				continue;

			if ( bEffectiveEnable )
			{
				if ( entry.iCubemapIndex < 0 || entry.iCubemapIndex >= s_Cubemaps.Count() )
					continue;

				const PCC_CubemapBox_t &cube = s_Cubemaps[ entry.iCubemapIndex ];
				KeyValues *pKV = entry.pStockKV->MakeCopy();
				pKV->SetName( entry.szSDKShader );
				pKV->SetInt( "$envmapparallax", 1 );
				pKV->SetString( "$envmaporigin", VarArgs( "[%.6g %.6g %.6g]", cube.vecOrigin.x, cube.vecOrigin.y, cube.vecOrigin.z ) );
				pKV->SetString( "$envmapparallaxobb1", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb1[0], cube.obb1[1], cube.obb1[2], cube.obb1[3] ) );
				pKV->SetString( "$envmapparallaxobb2", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb2[0], cube.obb2[1], cube.obb2[2], cube.obb2[3] ) );
				pKV->SetString( "$envmapparallaxobb3", VarArgs( "[%.6g %.6g %.6g %.6g]", cube.obb3[0], cube.obb3[1], cube.obb3[2], cube.obb3[3] ) );
				pMat->SetShaderAndParams( pKV );
				pKV->deleteThis();
				entry.bCurrentlyUpgraded = true;
				++nUpdated;
			}
			else if ( entry.bCurrentlyUpgraded )
			{
				KeyValues *pKV = entry.pStockKV->MakeCopy();
				pMat->SetShaderAndParams( pKV );
				pKV->deleteThis();
				entry.bCurrentlyUpgraded = false;
				++nUpdated;
			}
			continue;
		}

		bool bFound = false;
		IMaterialVar *pParallaxVar = pMat->FindVar( "$envmapparallax", &bFound, false );
		if ( !bFound || !pParallaxVar )
			continue;

		if ( bEffectiveEnable && !entry.bAuthoredParallax && entry.iCubemapIndex >= 0 && entry.iCubemapIndex < s_Cubemaps.Count() )
		{
			const PCC_CubemapBox_t &cube = s_Cubemaps[ entry.iCubemapIndex ];

			IMaterialVar *pOriginVar = pMat->FindVar( "$envmaporigin", &bFound, false );
			if ( bFound && pOriginVar )
				pOriginVar->SetVecValue( cube.vecOrigin.x, cube.vecOrigin.y, cube.vecOrigin.z );

			IMaterialVar *pObb1 = pMat->FindVar( "$envmapparallaxobb1", &bFound, false );
			if ( bFound && pObb1 )
				pObb1->SetVecValue( cube.obb1, 4 );

			IMaterialVar *pObb2 = pMat->FindVar( "$envmapparallaxobb2", &bFound, false );
			if ( bFound && pObb2 )
				pObb2->SetVecValue( cube.obb2, 4 );

			IMaterialVar *pObb3 = pMat->FindVar( "$envmapparallaxobb3", &bFound, false );
			if ( bFound && pObb3 )
				pObb3->SetVecValue( cube.obb3, 4 );
		}

		const int iDesired = bEffectiveEnable ? 1 : 0;
		const bool bWasEnabled = ( pParallaxVar->GetIntValue() > 0 );
		if ( bWasEnabled != ( iDesired != 0 ) )
		{
			pParallaxVar->SetIntValue( iDesired );
			pMat->RefreshPreservingMaterialVars();
			++nUpdated;
		}
		else if ( bEffectiveEnable && !entry.bAuthoredParallax )
		{
			// Refresh semi-static constants if bounds were rebuilt while already enabled
			pMat->RefreshPreservingMaterialVars();
			++nUpdated;
		}
	}

	s_bPCCApplied = bEffectiveEnable;
	s_bPCCStateDirty = false;

	if ( nUpdated > 0 )
	{
		Msg( "[HL2RPM Forward+] Parallax-Corrected Cubemaps %s (%d materials refreshed)\n",
			bEffectiveEnable ? "ENABLED" : "DISABLED", nUpdated );
	}
}

static void DrawPCCDebugOverlay()
{
	const int iMode = r_forwardplus_pcc_debug.GetInt();
	if ( iMode <= 0 || !debugoverlay || s_Cubemaps.Count() == 0 )
		return;

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return;

	const Vector vecEye = pPlayer->EyePosition();

	if ( iMode == 1 )
	{
		int iBest = -1;
		float flBestDistSqr = FLT_MAX;
		for ( int i = 0; i < s_Cubemaps.Count(); ++i )
		{
			const float d2 = vecEye.DistToSqr( s_Cubemaps[i].vecOrigin );
			if ( d2 < flBestDistSqr )
			{
				flBestDistSqr = d2;
				iBest = i;
			}
		}
		if ( iBest >= 0 )
		{
			const PCC_CubemapBox_t &c = s_Cubemaps[iBest];
			const Vector vecMins = c.vecBoxMin - c.vecOrigin;
			const Vector vecMaxs = c.vecBoxMax - c.vecOrigin;
			const int r = c.bOutdoor ? 80 : 0;
			const int g = c.bOutdoor ? 200 : 255;
			const int b = c.bOutdoor ? 255 : 140;
			debugoverlay->AddBoxOverlay( c.vecOrigin, vecMins, vecMaxs, vec3_angle, r, g, b, 24, 0.0f );
			debugoverlay->AddBoxOverlay( c.vecOrigin, Vector( -6, -6, -6 ), Vector( 6, 6, 6 ), vec3_angle, 255, 220, 40, 200, 0.0f );
		}
	}
	else
	{
		for ( int i = 0; i < s_Cubemaps.Count(); ++i )
		{
			const PCC_CubemapBox_t &c = s_Cubemaps[i];
			if ( vecEye.DistToSqr( c.vecOrigin ) > 1500.0f * 1500.0f )
				continue;
			const Vector vecMins = c.vecBoxMin - c.vecOrigin;
			const Vector vecMaxs = c.vecBoxMax - c.vecOrigin;
			debugoverlay->AddBoxOverlay( c.vecOrigin, vecMins, vecMaxs, vec3_angle, 0, 220, 160, 16, 0.0f );
			debugoverlay->AddBoxOverlay( c.vecOrigin, Vector( -4, -4, -4 ), Vector( 4, 4, 4 ), vec3_angle, 255, 220, 40, 180, 0.0f );
		}
	}
}

CON_COMMAND( r_forwardplus_pcc_rebuild, "Forward+: re-scan cubemaps and rebuild Parallax-Corrected Cubemap room bounds" )
{
	if ( !engine->IsInGame() )
	{
		Msg( "[HL2RPM Forward+] Not in a map.\n" );
		return;
	}
	ScanMapCubemapMaterials();
	ApplyPCCState( ForwardPlus_IsPCCEnabled() );
}

CON_COMMAND( r_forwardplus_pcc_info, "Forward+: print nearest cubemap PCC room bounds and active state" )
{
	Msg( "[HL2RPM Forward+] mode=%s, pcc=%d (applied=%d), cubemaps=%d, materials=%d\n",
		ForwardPlus_IsEnabled() ? "Forward+" : "Forward",
		r_forwardplus_pcc.GetInt(),
		s_bPCCApplied ? 1 : 0,
		s_Cubemaps.Count(),
		s_PCCMaterials.Count() );

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || s_Cubemaps.Count() == 0 )
		return;

	const Vector vecEye = pPlayer->EyePosition();
	int iBest = -1;
	float flBestDistSqr = FLT_MAX;
	for ( int i = 0; i < s_Cubemaps.Count(); ++i )
	{
		const float d2 = vecEye.DistToSqr( s_Cubemaps[i].vecOrigin );
		if ( d2 < flBestDistSqr )
		{
			flBestDistSqr = d2;
			iBest = i;
		}
	}
	if ( iBest >= 0 )
	{
		const PCC_CubemapBox_t &c = s_Cubemaps[iBest];
		const Vector sz = c.vecBoxMax - c.vecOrigin + ( c.vecOrigin - c.vecBoxMin );
		Msg( "  Nearest cubemap #%d: origin=(%d, %d, %d) dist=%.1f outdoor=%d\n",
			iBest, c.ix, c.iy, c.iz, sqrtf( flBestDistSqr ), c.bOutdoor ? 1 : 0 );
		Msg( "  BoxMin=(%.1f, %.1f, %.1f) BoxMax=(%.1f, %.1f, %.1f) Size=(%.1f x %.1f x %.1f)\n",
			c.vecBoxMin.x, c.vecBoxMin.y, c.vecBoxMin.z,
			c.vecBoxMax.x, c.vecBoxMax.y, c.vecBoxMax.z,
			sz.x, sz.y, sz.z );
	}
}

static void OnForwardPlusModeChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	ConVarRef var( pVar );
	const bool bNewEnabled = var.IsValid() && var.GetBool();
	const bool bOldEnabled = ( flOldValue != 0.0f );
	if ( bNewEnabled == bOldEnabled )
		return;

	if ( s_bForwardPlusForceDisabled && bNewEnabled )
	{
		Msg( "[HL2RPM] Forward+ is disabled by -noforwardplus command line parameter.\n" );
		return;
	}

	Msg( "[HL2RPM] Renderer mode switched to: %s\n", bNewEnabled ? "Forward+" : "Forward" );
	s_bPCCStateDirty = true;
}

static void OnForwardPlusPCCChanged( IConVar *pVar, const char *pOldValue, float flOldValue )
{
	ConVarRef var( pVar );
	const bool bNewEnabled = var.IsValid() && var.GetBool();
	const bool bOldEnabled = ( flOldValue != 0.0f );
	if ( bNewEnabled == bOldEnabled )
		return;

	s_bPCCStateDirty = true;
}

void ForwardPlus_OnPreRender( const CViewSetup &view )
{
	if ( !ForwardPlus_IsEnabled() )
		return;
}

void ForwardPlus_OnPostOpaqueRender( const CViewSetup &view )
{
	if ( !ForwardPlus_IsEnabled() )
		return;
}

void ForwardPlus_OnPostProcess( int x, int y, int w, int h )
{
	if ( !ForwardPlus_IsEnabled() )
		return;
}

class CForwardPlusSystem : public CAutoGameSystemPerFrame
{
public:
	CForwardPlusSystem() : CAutoGameSystemPerFrame( "CForwardPlusSystem" ) {}

	virtual bool Init()
	{
		s_bForwardPlusForceDisabled = ( CommandLine() && CommandLine()->FindParm( "-noforwardplus" ) != 0 );
		Msg( "[HL2RPM] Renderer initialized: %s\n", ForwardPlus_IsEnabled() ? "Forward+" : "Forward" );
		return true;
	}

	virtual void Shutdown()
	{
		ClearPCCData();
	}

	virtual void LevelInitPostEntity()
	{
		s_bPCCNeedsScan = true;
		s_bPCCStateDirty = true;
	}

	virtual void LevelShutdownPreEntity()
	{
		// Restore materials cleanly before map unload
		if ( s_bPCCApplied )
			ApplyPCCState( false );
		ClearPCCData();
		s_bPCCNeedsScan = false;
		s_bPCCStateDirty = false;
	}

	virtual void PreRender()
	{
		if ( !engine->IsInGame() )
			return;

		if ( s_bPCCNeedsScan )
		{
			s_bPCCNeedsScan = false;
			ScanMapCubemapMaterials();
			s_bPCCStateDirty = true;
		}

		if ( s_bPCCStateDirty )
		{
			ApplyPCCState( ForwardPlus_IsPCCEnabled() );
		}

		DrawPCCDebugOverlay();
	}
};

static CForwardPlusSystem g_ForwardPlusSystem;
