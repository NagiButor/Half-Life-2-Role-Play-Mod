//========= HL2RPM ============================================================//
//
// Purpose: Weather precipitation (see weather_precip.h).
//
//=============================================================================//

#include "cbase.h"
#include "weather/weather_precip.h"
#include "weather/weather_impacts.h"
#include "weather/weather_edge.h"
#include "coordsize.h"
#include "view.h"
#include "engine/IStaticPropMgr.h"
#include "particles/particles.h"
#include "tier0/threadtools.h"

#include "hl2rpm_crashdebug.h"

extern bool DeferredMaterials_TryReplaceMaterial( IMaterial *pMat );
#include "tier0/memdbgon.h"

static ConVar cl_weather_precip( "cl_weather_precip", "1", FCVAR_ARCHIVE, "Particle rain / snow around the camera" );
static ConVar cl_weather_precip_density( "cl_weather_precip_density", "1.0", FCVAR_ARCHIVE, "Density of the weather particle precipitation" );
static ConVar cl_weather_storm_density_scale( "cl_weather_storm_density_scale", "0.78", FCVAR_ARCHIVE,
	"Emission survival multiplier for thunderstorm rain streaks (honored in PrecipCover via CP3 density)", true, 0.1f, true, 1.5f );
static ConVar cl_weather_precip_mist_max( "cl_weather_precip_mist_max", "10", FCVAR_ARCHIVE,
	"Max simultaneous camera-locked outer_mist additive billboards (cuts 64x fullscreen thunderstorm overdraw while preserving misty atmosphere)", true, 0.0f, true, 64.0f );
static ConVar cl_weather_precip_storm_impact_mist_max( "cl_weather_precip_storm_impact_mist_max", "32", FCVAR_ARCHIVE,
	"Max simultaneous nodepth impact_04b ground mist puffs during thunderstorms", true, 0.0f, true, 120.0f );
static ConVar cl_weather_precip_min_radius( "cl_weather_precip_min_radius", "34.0", FCVAR_ARCHIVE,
	"Minimum horizontal clearance around camera eye for precipitation spawns (prevents giant near-plane refract quad overdraw)", true, 0.0f, true, 64.0f );
static ConVar r_precip_cull( "r_precip_cull", "1", 0, "Remove precipitation particles that spawn without open sky above them" );
static ConVar r_precip_cull_debug( "r_precip_cull_debug", "0", FCVAR_CHEAT, "Count culled precipitation particles. 2 also traces visible splash heights" );

// ---------------------------------------------------------------------------
// Open sky cache
//
// Precipitation spawns thousands of particles per second in a small volume
// around the camera, so the "is there open sky above this point" answer is
// cached per cell. Particles are initialized on the particle worker threads.
// ---------------------------------------------------------------------------
#define SKYCACHE_CELL_XY	24.0f
#define SKYCACHE_CELL_Z		48.0f
#define SKYCACHE_SIZE		16384		// power of two
#define SKYCACHE_LIFETIME	10.0f		// seconds; doors and moving brushes are rare above rain
#define SKY_TRACE_LENGTH	16384.0f

// Sky queries and collision traces share a version grid. A moving
// brush touches its old and new footprint. Invalidate just those columns
// instead of tracing an entire street every time a door moves.
// Aliases at 8192 units can cause an extra trace, never a stale hit.
static CInterlockedInt s_CoverRevision[128][128];

static int CoverTile( float pos )
{
	return (int)floorf( pos * ( 1.0f / 64.0f ) );
}

static int CoverRevision( float x, float y )
{
	return s_CoverRevision[CoverTile( x ) & 127][CoverTile( y ) & 127];
}

void WeatherPrecip_CoverChanged( const Vector &mins, const Vector &maxs )
{
	if ( !mins.IsValid() || !maxs.IsValid() )
		return;
	const int x0 = CoverTile( mins.x - 1.0f );
	const int y0 = CoverTile( mins.y - 1.0f );
	const int x1 = Min( x0 + 127, CoverTile( maxs.x + 1.0f ) );
	const int y1 = Min( y0 + 127, CoverTile( maxs.y + 1.0f ) );
	for ( int x = x0; x <= x1; ++x )
		for ( int y = y0; y <= y1; ++y )
			++s_CoverRevision[x & 127][y & 127];
}

struct SkyCacheEntry_t
{
	int x, y, z, revision;
	float flTime;
	bool bOpen;
};

static SkyCacheEntry_t s_SkyCache[SKYCACHE_SIZE];
static CThreadFastMutex s_SkyCacheMutex;
static CInterlockedInt s_nSkyTraces;
static CInterlockedInt s_nCulled;
static CInterlockedInt s_nTested;
static CInterlockedInt s_nOpInstances;
static CInterlockedInt s_nOpCalls;

static void SkyCache_Clear()
{
	AUTO_LOCK( s_SkyCacheMutex );
	for ( int i = 0; i < SKYCACHE_SIZE; i++ )
	{
		s_SkyCache[i].x = s_SkyCache[i].y = s_SkyCache[i].z = INT_MAX;
		s_SkyCache[i].flTime = -FLT_MAX;
		s_SkyCache[i].bOpen = true;
	}
}

// World, static props (awnings, bus stops) and solid brush entities stop rain
class CPrecipSkyTraceFilter : public CTraceFilter
{
public:
	virtual bool ShouldHitEntity( IHandleEntity *pHandleEntity, int contentsMask )
	{
		C_BaseEntity *pEntity = EntityFromEntityHandle( pHandleEntity );
		if ( !pEntity )
			return true;	// static prop
		// A moving brush roof (func_movelinear) uses SOLID_VPHYSICS.
		// Don't mistake a physics prop, actor or trigger for a building.
		return pEntity->IsSolid() && !pEntity->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) &&
			( pEntity->GetSolid() == SOLID_BSP || ( pEntity->GetModel() && pEntity->IsBrushModel() ) );
	}
	virtual TraceType_t GetTraceType() const
	{
		return TRACE_EVERYTHING;
	}
};

bool WeatherPrecip_TraceOpenSky( const Vector &vecStart )
{
	s_nSkyTraces++;

	// grates and fences let rain through, windows and solid geometry don't
	const int nMask = CONTENTS_SOLID | CONTENTS_WINDOW | CONTENTS_MOVEABLE;

	Ray_t ray;
	ray.Init( vecStart, vecStart + Vector( 0, 0, SKY_TRACE_LENGTH ) );
	CPrecipSkyTraceFilter filter;
	trace_t tr;
	enginetrace->TraceRay( ray, nMask, &filter, &tr );

	if ( tr.startsolid )
		return false;
	return tr.fraction >= 1.0f || ( tr.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) != 0;
}

static bool TryEdgeSky( const Vector &pos, bool &open );

bool WeatherPrecip_IsOpenSky( const Vector &vecPos )
{
	bool open;
	if ( TryEdgeSky( vecPos, open ) )
		return open;
	const int x = (int)floorf( vecPos.x / SKYCACHE_CELL_XY );
	const int y = (int)floorf( vecPos.y / SKYCACHE_CELL_XY );
	const int z = (int)floorf( vecPos.z / SKYCACHE_CELL_Z );
	const unsigned int h = ( (unsigned int)x * 73856093u ^ (unsigned int)y * 19349663u ^ (unsigned int)z * 83492791u ) & ( SKYCACHE_SIZE - 1 );
	const float flNow = gpGlobals->curtime;
	const int revision = CoverRevision( ( x + 0.5f ) * SKYCACHE_CELL_XY, ( y + 0.5f ) * SKYCACHE_CELL_XY );

	{
		AUTO_LOCK( s_SkyCacheMutex );
		const SkyCacheEntry_t &e = s_SkyCache[h];
		if ( e.x == x && e.y == y && e.z == z && e.revision == revision && e.flTime <= flNow && flNow - e.flTime < SKYCACHE_LIFETIME )
			return e.bOpen;
	}

	// every particle of a cell gets the same answer: trace from the cell center
	const Vector vecCenter( ( x + 0.5f ) * SKYCACHE_CELL_XY, ( y + 0.5f ) * SKYCACHE_CELL_XY, ( z + 0.5f ) * SKYCACHE_CELL_Z );
	const bool bOpen = WeatherPrecip_TraceOpenSky( vecCenter );

	{
		AUTO_LOCK( s_SkyCacheMutex );
		SkyCacheEntry_t &e = s_SkyCache[h];
		e.x = x;
		e.y = y;
		e.z = z;
		e.revision = revision;
		e.flTime = flNow;
		e.bOpen = bOpen;
	}
	return bOpen;
}

// ---------------------------------------------------------------------------
// "Cull relative to Ray Trace Environment"
//
// The precipitation systems carry a stack of these: "cull on miss" against the
// func_precipitation volumes, then tests against func_precipitation_blocker.
// Source 2013 has neither the operator nor the ray trace environments, so the
// volume test becomes "open sky above the spawn point" (the brush volume only
// placed the systems) and the blocker tests are no-ops (the client never
// filled the blocker environment anyway).
//
// Killing from an initializer is not safe in this particle library (the kill
// list must stay sorted), so a culled particle is made invisible and old:
// Lifespan Decay removes it on the next update. Initializers that run later
// (Lifetime from Time to Impact, Lifetime Random) only touch the lifespan.
// ---------------------------------------------------------------------------
class C_INIT_HL2RPM_PrecipCull : public CParticleOperatorInstance
{
	DECLARE_PARTICLE_OPERATOR( C_INIT_HL2RPM_PrecipCull );

public:
	C_INIT_HL2RPM_PrecipCull()
	{
		s_nOpInstances++;
	}

	uint32 GetWrittenAttributes( void ) const
	{
		return PARTICLE_ATTRIBUTE_CREATION_TIME_MASK | PARTICLE_ATTRIBUTE_ALPHA_MASK;
	}

	uint32 GetReadAttributes( void ) const
	{
		return PARTICLE_ATTRIBUTE_XYZ_MASK;
	}

	// The attributes written here were already set by the emitter and "Alpha Random":
	// without this the collection skips the initializer (it only runs initializers that
	// still have something left to initialize). Overriding initializers run in a second
	// pass, in list order, like "Lifetime from Time to Impact".
	virtual bool InitMultipleOverride()
	{
		return true;
	}

	virtual void InitNewParticlesScalar( CParticleCollection *pParticles, int start_p,
		int nParticleCount, int nAttributeWriteMask, void *pContext ) const;

	Vector m_vecTestDir;
	Vector m_vecTestNormal;
	bool m_bUseVelocity;
	bool m_bCullOnMiss;
	bool m_bLifeAdjust;
	char m_szRtEnvName[128];
};

DEFINE_PARTICLE_OPERATOR( C_INIT_HL2RPM_PrecipCull, "Cull relative to Ray Trace Environment", OPERATOR_GENERIC );

BEGIN_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_PrecipCull )
	DMXELEMENT_UNPACK_FIELD( "test direction", "0 0 1", Vector, m_vecTestDir )
	DMXELEMENT_UNPACK_FIELD( "cull normal", "0 0 0", Vector, m_vecTestNormal )
	DMXELEMENT_UNPACK_FIELD( "use velocity for test direction", "0", bool, m_bUseVelocity )
	DMXELEMENT_UNPACK_FIELD( "cull on miss", "0", bool, m_bCullOnMiss )
	DMXELEMENT_UNPACK_FIELD( "velocity test adjust lifespan", "0", bool, m_bLifeAdjust )
	DMXELEMENT_UNPACK_FIELD_STRING( "ray trace environment name", "PRECIPITATION", m_szRtEnvName )
END_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_PrecipCull )

void C_INIT_HL2RPM_PrecipCull::InitNewParticlesScalar( CParticleCollection *pParticles, int start_p,
	int nParticleCount, int nAttributeWriteMask, void *pContext ) const
{
	const bool bDebug = r_precip_cull_debug.GetBool();
	if ( bDebug )
		s_nOpCalls++;

	// only the volume test of the stack does anything, see above
	if ( !m_bCullOnMiss || !r_precip_cull.GetBool() )
		return;

	for ( ; nParticleCount--; start_p++ )
	{
		const float *pXYZ = pParticles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_XYZ, start_p );
		const Vector vecPos( pXYZ[0], pXYZ[4], pXYZ[8] );

		if ( bDebug )
			s_nTested++;

		if ( WeatherPrecip_IsOpenSky( vecPos ) )
			continue;

		float *pCreationTime = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_CREATION_TIME, start_p );
		*pCreationTime = pParticles->m_flCurTime - 1000.0f;
		float *pAlpha = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_ALPHA, start_p );
		*pAlpha = 0.0f;

		if ( bDebug )
			s_nCulled++;
	}
}

// ---------------------------------------------------------------------------
// Roof map: height of the first surface a drop falling from the sky meets at
// (x, y) - roofs, awnings, bridges, func_brush/func_detail, static props, water.
// Cached per 16x16 cell for the camera's height band; filled from the particle
// worker threads and warmed up around the camera on the main thread.
//
// Try the camera altitude first. Beneath a bridge, step upwards until
// the trace can see a sky face. Down from there gives the upper deck.
// Reject exterior void, which may have no solid above it at all.
// ---------------------------------------------------------------------------
#define ROOF_CELL			( (float)PrecipEdge::WIDTH )
#define ROOF_CACHE_SIZE		16384		// 128 x 128 cells
#define ROOF_LOCKS			64			// power of two
#define ROOF_LIFETIME		8.0f		// seconds (doors and lifts move)
#define ROOF_PROBE_UP		1200.0f		// probe point above the camera
#define ROOF_BAND			400.0f		// camera height change that invalidates an entry
#define ROOF_TRACE_DOWN		6000.0f
#define ROOF_COVERED		1.0e9f		// no open sky in this column

struct RoofCacheEntry_t
{
	int x, y, revision;
	float flTop;
	float flTime;
	float flRefZ;
	unsigned short fine;
	bool edge;
};

static RoofCacheEntry_t s_RoofCache[ROOF_CACHE_SIZE];
static CThreadFastMutex s_RoofLocks[ROOF_LOCKS];
static CInterlockedInt s_nRoofTraces;
static float s_flRoofRefZ = 0.0f;	// camera height (main thread)
static bool s_bRoofRefZValid = false;

static void RoofCache_Clear()
{
	s_bRoofRefZValid = false;
	for ( int l = 0; l < ROOF_LOCKS; l++ )
		s_RoofLocks[l].Lock();
	for ( int i = 0; i < ROOF_CACHE_SIZE; i++ )
	{
		s_RoofCache[i].x = s_RoofCache[i].y = INT_MAX;
		s_RoofCache[i].flTime = -FLT_MAX;
		s_RoofCache[i].flTop = -FLT_MAX;
		s_RoofCache[i].flRefZ = 0.0f;
		s_RoofCache[i].fine = 0;
		s_RoofCache[i].edge = false;
	}
	for ( int l = 0; l < ROOF_LOCKS; l++ )
		s_RoofLocks[l].Unlock();
}

static const int ROOF_MASK = CONTENTS_SOLID | CONTENTS_WINDOW | CONTENTS_MOVEABLE | CONTENTS_WATER | CONTENTS_SLIME;

static float RoofTrace( float x, float y, float flRefZ )
{
	s_nRoofTraces++;
	CPrecipSkyTraceFilter filter;
	Ray_t ray;
	trace_t tr;

	// 1. Fast path: start at camera eye height flRefZ (guaranteed inside map air at the camera).
	// If open sky is directly above (x, y, flRefZ), trace straight down to the ground.
	const Vector vecLocal( x, y, flRefZ );
	ray.Init( vecLocal, vecLocal + Vector( 0, 0, 16384.0f ) );
	enginetrace->TraceRay( ray, ROOF_MASK, &filter, &tr );
	if ( !tr.startsolid && ( tr.fraction >= 1.0f || ( tr.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) ) )
	{
		ray.Init( vecLocal, vecLocal - Vector( 0, 0, ROOF_TRACE_DOWN ) );
		enginetrace->TraceRay( ray, ROOF_MASK, &filter, &tr );
		if ( tr.fraction >= 1.0f )
			return vecLocal.z - ROOF_TRACE_DOWN;
		return tr.endpos.z;
	}

	// 2. Fallback: (x, y, flRefZ) is under a roof/awning/bridge or inside a wall/hill.
	// Step UPWARD from flRefZ to find an interior air band directly beneath SURF_SKY/SURF_SKY2D.
	// Requiring an actual SURF_SKY/SURF_SKY2D hit above the air point guarantees we NEVER accept
	// a void point outside the map's hollow skybox shell (whose top face is often TOOLSNODRAW).
	const float flMaxProbeZ = flRefZ + ROOF_PROBE_UP;
	for ( float z = flRefZ + 96.0f; z <= flMaxProbeZ; z += 96.0f )
	{
		if ( ( enginetrace->GetPointContents( Vector( x, y, z ) ) & ROOF_MASK ) != 0 )
			continue;

		const Vector vecProbe( x, y, z );
		ray.Init( vecProbe, vecProbe + Vector( 0, 0, 16384.0f ) );
		enginetrace->TraceRay( ray, ROOF_MASK, &filter, &tr );
		if ( tr.startsolid )
			continue;

		if ( tr.fraction < 1.0f && ( tr.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) )
		{
			// Confirmed interior air beneath the skybox: trace down to find the top of the roof/awning/ground.
			ray.Init( vecProbe, vecProbe - Vector( 0, 0, ROOF_TRACE_DOWN ) );
			enginetrace->TraceRay( ray, ROOF_MASK, &filter, &tr );
			if ( tr.fraction >= 1.0f )
				return vecProbe.z - ROOF_TRACE_DOWN;
			return tr.endpos.z;
		}
	}

	return ROOF_COVERED;
}

// Separate from the hot entries so an ordinary flat street still fits
// in cache. A touched bit and its height belong to the *same* revision
// of the coarse cell. Never interpolate a ground and a roof sample.
static float s_RoofDetail[ROOF_CACHE_SIZE][PrecipEdge::COUNT];
static ConVar r_precip_edge_detail( "r_precip_edge_detail", "1", FCVAR_CHEAT,
	"Refine rain and snow contacts to 4 HU along occlusion edges." );

static unsigned int RoofIndex( int cx, int cy )
{
	return ( ( (unsigned int)cx & 127u ) << 7 ) | ( (unsigned int)cy & 127u );
}

// The extra rays are paid once per visited subcell, only at edges.
// The caller holds the cell lock. Never hold it while tracing.
static float SampleRoofEdge( unsigned int h, float x, float y, CThreadFastMutex &lock )
{
	RoofCacheEntry_t &e = s_RoofCache[h];
	const int q = PrecipEdge::Subcell( x, y );
	const unsigned int flag = 1u << q;
	if ( ( e.fine & flag ) != 0 )
	{
		const float top = s_RoofDetail[h][q];
		lock.Unlock();
		return top;
	}
	const int cx = e.x, cy = e.y, rev = e.revision;
	const float ref = e.flRefZ, time = e.flTime;
	lock.Unlock();
	const float top = RoofTrace( PrecipEdge::Centre( cx, q % PrecipEdge::SIDE ),
		PrecipEdge::Centre( cy, q / PrecipEdge::SIDE ), ref );
	lock.Lock();
	if ( e.x == cx && e.y == cy && e.revision == rev && e.flRefZ == ref && e.flTime == time )
	{
		s_RoofDetail[h][q] = top;
		e.fine |= flag;
	}
	lock.Unlock();
	return top;
}

static bool CheckRoofNeighbour( int nx, int ny, float top )
{
	const unsigned int h = RoofIndex( nx, ny );
	AUTO_LOCK( s_RoofLocks[h & ( ROOF_LOCKS - 1 )] );
	RoofCacheEntry_t &other = s_RoofCache[h];
	if ( other.x != nx || other.y != ny || !PrecipEdge::Boundary( other.flTop, top ) )
		return false;
	other.edge = true;
	return true;
}

// A light probe and an impact must retire the same column on the
// same frame, even in the staggered 6-10 second refresh window.
static bool CurrentRoof( const RoofCacheEntry_t &e, unsigned int h, int revision, float now, float ref )
{
	return e.revision == revision && fabsf( e.flRefZ - ref ) < ROOF_BAND &&
		PrecipEdge::Fresh( h, now - e.flTime, ROOF_LIFETIME );
}

static float RoofHeightAt( float x, float y, bool detailed );

// The separate sky cache also lights airborne effects. Only replace
// its coarse answer when a finer, current column is available.
static bool TryEdgeSky( const Vector &pos, bool &open )
{
	if ( !s_bRoofRefZValid || !r_precip_edge_detail.GetBool() )
		return false;
	const int cx = (int)floorf( pos.x / ROOF_CELL ), cy = (int)floorf( pos.y / ROOF_CELL );
	const unsigned int h = RoofIndex( cx, cy );
	CThreadFastMutex &lock = s_RoofLocks[h & ( ROOF_LOCKS - 1 )];
	lock.Lock();
	const RoofCacheEntry_t &e = s_RoofCache[h];
	if ( !e.edge || e.x != cx || e.y != cy )
	{
		lock.Unlock();
		return false;
	}
	if ( !CurrentRoof( e, h, CoverRevision( pos.x, pos.y ), gpGlobals->curtime, s_flRoofRefZ ) )
	{
		lock.Unlock();
		open = pos.z > RoofHeightAt( pos.x, pos.y, true );
	}
	else
	{
		open = pos.z > SampleRoofEdge( h, pos.x, pos.y, lock );
	}
	return true;
}

// Height of the surface drops land on. Warm-up fetches the parent only.
static float RoofHeightAt( float x, float y, bool detailed )
{
	const int cx = (int)floorf( x / ROOF_CELL );
	const int cy = (int)floorf( y / ROOF_CELL );
	// toroidal 128 x 128 grid (2048 u around the camera): neighbouring cells never collide
	const unsigned int h = RoofIndex( cx, cy );
	const float flNow = gpGlobals->curtime;
	const float flRefZ = s_flRoofRefZ;
	const int revision = CoverRevision( x, y );
	CThreadFastMutex &lock = s_RoofLocks[h & ( ROOF_LOCKS - 1 )];


	lock.Lock();
	{
		const RoofCacheEntry_t &e = s_RoofCache[h];
		if ( e.x == cx && e.y == cy && CurrentRoof( e, h, revision, flNow, flRefZ ) )
		{
			if ( detailed && e.edge && r_precip_edge_detail.GetBool() )
				return SampleRoofEdge( h, x, y, lock );
			const float flTop = e.flTop;
			lock.Unlock();
			return flTop;
		}
	}
	lock.Unlock();

	const float flTop = RoofTrace( ( cx + 0.5f ) * ROOF_CELL, ( cy + 0.5f ) * ROOF_CELL, flRefZ );

	lock.Lock();
	{
		RoofCacheEntry_t &e = s_RoofCache[h];
		e.x = cx;
		e.y = cy;
		e.revision = revision;
		e.flTop = flTop;
		e.flTime = flNow;
		e.flRefZ = flRefZ;
		e.fine = 0;
		e.edge = false;
	}
	lock.Unlock();
	// Publish first, then mark *both* sides. Cold neighbours can be
	// filled by parallel PCF jobs. Only hold one stripe at a time.
	if ( r_precip_edge_detail.GetBool() )
	{
		bool edge = CheckRoofNeighbour( cx - 1, cy, flTop );
		edge |= CheckRoofNeighbour( cx + 1, cy, flTop );
		edge |= CheckRoofNeighbour( cx, cy - 1, flTop );
		edge |= CheckRoofNeighbour( cx, cy + 1, flTop );
		if ( edge )
		{
			lock.Lock();
			RoofCacheEntry_t &e = s_RoofCache[h];
			if ( e.x == cx && e.y == cy && e.revision == revision && e.flTime == flNow )
			{
				e.edge = true;
				if ( detailed )
					return SampleRoofEdge( h, x, y, lock );
			}
			lock.Unlock();
		}
	}
	return flTop;
}

float WeatherPrecip_GetRoofHeight( float x, float y )
{
	return RoofHeightAt( x, y, true );
}

// main thread: remember the camera height band, fill a few cells around it per frame
static void RoofCache_Warm( const Vector &vecCenter, float flRadius, int nMaxTraces )
{
	if ( !s_bRoofRefZValid || fabsf( vecCenter.z - s_flRoofRefZ ) > 32.0f )
	{
		s_flRoofRefZ = vecCenter.z;
		s_bRoofRefZValid = true;
	}

	static int s_iRing = 0;
	const int nCells = (int)( flRadius / ROOF_CELL );
	const int nSide = nCells * 2 + 1;
	const int nTotal = nSide * nSide;
	const int cx0 = (int)floorf( vecCenter.x / ROOF_CELL ) - nCells;
	const int cy0 = (int)floorf( vecCenter.y / ROOF_CELL ) - nCells;
	const int nStart = s_nRoofTraces;
	for ( int i = 0; i < 400 && ( s_nRoofTraces - nStart ) < nMaxTraces; i++ )
	{
		s_iRing = ( s_iRing + 1 ) % nTotal;
		const int cx = cx0 + s_iRing % nSide;
		const int cy = cy0 + s_iRing / nSide;
		RoofHeightAt( ( cx + 0.5f ) * ROOF_CELL, ( cy + 0.5f ) * ROOF_CELL, false );
	}
}

// ---------------------------------------------------------------------------
// Rain and storm can coexist during a weather transition. Keep their
// projected contacts separate, including the tails of stopped effects.
// The parent and children are simulated on particle worker threads.
struct PrecipHits_t
{
	const CParticleCollection *owner;
	float lastUse;
	CWeatherImpacts<Vector, 8192> hits;
};

static PrecipHits_t s_Contacts[4];
static CThreadFastMutex s_ImpactMutex;
static int s_nScheduled, s_nOverflow, s_nTaken;
static float s_flMaxAge, s_flAge;

static void ImpactQueues_Clear()
{
	AUTO_LOCK( s_ImpactMutex );
	for ( PrecipHits_t &c : s_Contacts )
	{
		c.owner = NULL;
		c.hits.Clear();
		c.lastUse = -FLT_MAX;
	}
	s_nScheduled = s_nOverflow = s_nTaken = 0;
	s_flAge = s_flMaxAge = 0.0f;
}

static PrecipHits_t *ContactsFor( const CParticleCollection *owner, bool create )
{
	PrecipHits_t *oldest = s_Contacts;
	for ( PrecipHits_t &c : s_Contacts )
	{
		if ( c.owner == owner )
			return &c;
		if ( c.lastUse < oldest->lastUse )
			oldest = &c;
	}
	if ( !create )
		return NULL;
	oldest->owner = owner;
	oldest->hits.Clear();
	return oldest;
}

static void Impact_Reset( const CParticleCollection *owner )
{
	// Effects allocated by the pool may reuse an earlier parent's address.
	AUTO_LOCK( s_ImpactMutex );
	PrecipHits_t *c = ContactsFor( owner, false );
	if ( c )
	{
		c->owner = NULL;
		c->lastUse = -FLT_MAX;
		c->hits.Clear();
	}
}

static void Impact_Push( const CParticleCollection *owner, float due, const Vector &pos )
{
	AUTO_LOCK( s_ImpactMutex );
	PrecipHits_t *c = ContactsFor( owner, true );
	c->lastUse = gpGlobals->curtime;
	const bool success = c->hits.Schedule( due, pos );
	if ( r_precip_cull_debug.GetBool() )
	{
		if ( success )
			++s_nScheduled;
		else
			++s_nOverflow;
	}
}

static bool Impact_Pop( const CParticleCollection *owner, Vector &pos )
{
	AUTO_LOCK( s_ImpactMutex );
	PrecipHits_t *c = ContactsFor( owner, false );
	if ( !c )
		return false;
	float age;
	const float maxAge = clamp( 1.25f * owner->m_flDt, 0.018f, 0.05f );
	if ( !c->hits.Take( owner->m_flCurTime, maxAge, pos, age ) )
		return false;
	c->lastUse = gpGlobals->curtime;
	if ( r_precip_cull_debug.GetBool() )
	{
		++s_nTaken;
		s_flAge += age;
		s_flMaxAge = Max( s_flMaxAge, age );
	}
	return true;
}

static void Impact_Report()
{
	AUTO_LOCK( s_ImpactMutex );
	Msg( "[precip-timing] frame=%d scheduled=%d taken=%d overflow=%d age_ms=%.2f peak_ms=%.2f\n", gpGlobals->framecount,
		s_nScheduled, s_nTaken, s_nOverflow, 1000.0f * s_flAge / Max( s_nTaken, 1 ), 1000.0f * s_flMaxAge );
	s_nScheduled = s_nOverflow = s_nTaken = 0;
	s_flAge = s_flMaxAge = 0.0f;
}

// ---------------------------------------------------------------------------
// Random numbers for the HL2RPM operators. The particle library's own
// RandomFloat walks a 4096 entry table, so with a steady emitter the same
// positions came back every second or so (rain falling on the same spots).
// ---------------------------------------------------------------------------
static CInterlockedInt s_nPrecipRandomCounter;

static inline uint32 PrecipHash( uint32 x )
{
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}

static inline uint32 PrecipSeed()
{
	return PrecipHash( (uint32)( s_nPrecipRandomCounter++ ) * 0x9E3779B9u ^ (uint32)( gpGlobals->realtime * 1000.0f ) );
}

static inline float PrecipRand( uint32 &state )
{
	state = PrecipHash( state + 0x9E3779B9u );
	return ( state >> 8 ) * ( 1.0f / 16777216.0f );
}

static void PrecipKill( CParticleCollection *pParticles, int i )
{
	float *pCreationTime = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_CREATION_TIME, i );
	*pCreationTime = pParticles->m_flCurTime - 1000.0f;
	float *pAlpha = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_ALPHA, i );
	*pAlpha = 0.0f;
}

// ---------------------------------------------------------------------------
// "HL2RPM Precip Spawn": drops/flakes in a cylinder around the control point
// (the camera), falling along the control point's -up axis (tilted by the
// wind). A drop spawned at height h is moved upwind so that it crosses eye
// level inside the cylinder: looking up, the rain comes from everywhere.
// ---------------------------------------------------------------------------
class C_INIT_HL2RPM_PrecipSpawn : public CParticleOperatorInstance
{
	DECLARE_PARTICLE_OPERATOR( C_INIT_HL2RPM_PrecipSpawn );

public:
	uint32 GetWrittenAttributes( void ) const
	{
		return PARTICLE_ATTRIBUTE_XYZ_MASK | PARTICLE_ATTRIBUTE_PREV_XYZ_MASK;
	}
	uint32 GetReadAttributes( void ) const
	{
		return 0;
	}
	virtual uint64 GetReadControlPointMask() const
	{
		return ( 1ULL << m_nControlPoint ) | ( 1ULL << 2 );
	}
	virtual void InitNewParticlesScalar( CParticleCollection *pParticles, int start_p,
		int nParticleCount, int nAttributeWriteMask, void *pContext ) const;

	int m_nControlPoint;
	float m_flRadiusMin;
	float m_flRadiusMax;
	float m_flHeightMin;
	float m_flHeightMax;
	float m_flSpeedMin;
	float m_flSpeedMax;
	float m_flCenterBias;
};

DEFINE_PARTICLE_OPERATOR( C_INIT_HL2RPM_PrecipSpawn, "HL2RPM Precip Spawn", OPERATOR_GENERIC );

BEGIN_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_PrecipSpawn )
	DMXELEMENT_UNPACK_FIELD( "control_point_number", "1", int, m_nControlPoint )
	DMXELEMENT_UNPACK_FIELD( "radius_min", "0", float, m_flRadiusMin )
	DMXELEMENT_UNPACK_FIELD( "radius_max", "400", float, m_flRadiusMax )
	DMXELEMENT_UNPACK_FIELD( "height_min", "-40", float, m_flHeightMin )
	DMXELEMENT_UNPACK_FIELD( "height_max", "500", float, m_flHeightMax )
	DMXELEMENT_UNPACK_FIELD( "speed_min", "760", float, m_flSpeedMin )
	DMXELEMENT_UNPACK_FIELD( "speed_max", "840", float, m_flSpeedMax )
	DMXELEMENT_UNPACK_FIELD( "center_bias", "1", float, m_flCenterBias )
END_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_PrecipSpawn )

void C_INIT_HL2RPM_PrecipSpawn::InitNewParticlesScalar( CParticleCollection *pParticles, int start_p,
	int nParticleCount, int nAttributeWriteMask, void *pContext ) const
{
	const Vector vecCenter = pParticles->GetControlPointAtCurrentTime( m_nControlPoint );
	const Vector vecEye = pParticles->GetControlPointAtCurrentTime( 2 );
	Vector vecFwd, vecRight, vecUp;
	pParticles->GetControlPointOrientationAtCurrentTime( m_nControlPoint, &vecFwd, &vecRight, &vecUp );
	Vector vecFall = -vecUp;
	if ( vecFall.z > -0.2f || vecFall.LengthSqr() < 0.5f )
		vecFall.Init( 0, 0, -1 );
	VectorNormalize( vecFall );
	const float flInvFallZ = 1.0f / -vecFall.z;
	// center_bias 1 = uniform over the disc, 2 = uniform in radius (denser at the camera)
	const float flRadiusExp = 0.5f * Max( 0.25f, m_flCenterBias );
	const float flDt = Max( pParticles->m_flPreviousDt, 1.0f / 1000.0f );

	const float flMinR = Min( Max( m_flRadiusMin, cl_weather_precip_min_radius.GetFloat() ), m_flRadiusMax );
	uint32 st = PrecipSeed();
	for ( ; nParticleCount--; start_p++ )
	{
		const float flR = flMinR + ( m_flRadiusMax - flMinR ) * powf( PrecipRand( st ), flRadiusExp );
		float s, c;
		SinCos( PrecipRand( st ) * 2.0f * M_PI_F, &s, &c );
		// In a room the emitter can be offset toward a window. Keep
		// the near-plane exclusion centred on the eye, not just CP1.
		const float dx = vecCenter.x - vecEye.x + c * flR;
		const float dy = vecCenter.y - vecEye.y + s * flR;
		if ( dx * dx + dy * dy < flMinR * flMinR )
		{
			c = -c;
			s = -s;
		}
		const float flHeight = m_flHeightMin + ( m_flHeightMax - m_flHeightMin ) * PrecipRand( st );
		const float flSpeed = m_flSpeedMin + ( m_flSpeedMax - m_flSpeedMin ) * PrecipRand( st );

		// upwind: after falling flHeight the drop is over the chosen disc point
		const float flTravel = flHeight * flInvFallZ;
		Vector vecPos( vecCenter.x + c * flR - vecFall.x * flTravel,
			vecCenter.y + s * flR - vecFall.y * flTravel,
			vecCenter.z + flHeight );
		const Vector vecVel = vecFall * flSpeed;

		float *pXYZ = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_XYZ, start_p );
		float *pPrev = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_PREV_XYZ, start_p );
		pXYZ[0] = vecPos.x;
		pXYZ[4] = vecPos.y;
		pXYZ[8] = vecPos.z;
		pPrev[0] = vecPos.x - vecVel.x * flDt;
		pPrev[4] = vecPos.y - vecVel.y * flDt;
		pPrev[8] = vecPos.z - vecVel.z * flDt;
	}
}

// ---------------------------------------------------------------------------
// "HL2RPM Precip Cover": uses the roof map. Removes drops born under a roof,
// ends every drop's life where its path meets a surface and records that
// point for the splash children. Runs after the velocity initializers.
// ---------------------------------------------------------------------------
class C_INIT_HL2RPM_PrecipCover : public CParticleOperatorInstance
{
	DECLARE_PARTICLE_OPERATOR( C_INIT_HL2RPM_PrecipCover );

public:
	uint32 GetWrittenAttributes( void ) const
	{
		return PARTICLE_ATTRIBUTE_LIFE_DURATION_MASK | PARTICLE_ATTRIBUTE_CREATION_TIME_MASK |
			PARTICLE_ATTRIBUTE_ALPHA_MASK | PARTICLE_ATTRIBUTE_ALPHA2_MASK;
	}
	uint32 GetReadAttributes( void ) const
	{
		return PARTICLE_ATTRIBUTE_XYZ_MASK | PARTICLE_ATTRIBUTE_PREV_XYZ_MASK | PARTICLE_ATTRIBUTE_LIFE_DURATION_MASK |
			PARTICLE_ATTRIBUTE_ALPHA_MASK;
	}
	virtual uint64 GetReadControlPointMask() const
	{
		return 1ULL << 3;
	}
	virtual bool InitMultipleOverride()
	{
		return true;	// runs in the second pass, after position/velocity/lifetime
	}
	virtual void InitNewParticlesScalar( CParticleCollection *pParticles, int start_p,
		int nParticleCount, int nAttributeWriteMask, void *pContext ) const;

	bool m_bCullCovered;
	bool m_bLifeToImpact;
	bool m_bRecordImpacts;
	float m_flStep;
	Vector m_vecAcceleration;
};

DEFINE_PARTICLE_OPERATOR( C_INIT_HL2RPM_PrecipCover, "HL2RPM Precip Cover", OPERATOR_GENERIC );

BEGIN_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_PrecipCover )
	DMXELEMENT_UNPACK_FIELD( "cull covered spawn", "1", bool, m_bCullCovered )
	DMXELEMENT_UNPACK_FIELD( "lifetime to impact", "1", bool, m_bLifeToImpact )
	DMXELEMENT_UNPACK_FIELD( "record impacts", "1", bool, m_bRecordImpacts )
	DMXELEMENT_UNPACK_FIELD( "step", "16", float, m_flStep )
	DMXELEMENT_UNPACK_FIELD( "acceleration", "0 0 0", Vector, m_vecAcceleration )
END_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_PrecipCover )

void C_INIT_HL2RPM_PrecipCover::InitNewParticlesScalar( CParticleCollection *pParticles, int start_p,
	int nParticleCount, int nAttributeWriteMask, void *pContext ) const
{
	const bool bCover = r_precip_cull.GetBool();
	const bool bDebug = r_precip_cull_debug.GetBool();
	const float flDt = Max( pParticles->m_flPreviousDt, 1.0f / 1000.0f );
	// hl2rpm_weather.pcf emit_continuously does not bind scale_control_point to CP3; apply CP3.x density here
	// (pass 2, after Alpha Random) so smooth rain ramp-in, cl_weather_precip_density, and storm scale work cleanly.
	const float flDensity = Clamp( pParticles->GetControlPointAtCurrentTime( 3 ).x, 0.0f, 1.0f );
	const bool bThinByDensity = ( flDensity < 0.999f );
	uint32 uDensSeed = bThinByDensity ? PrecipSeed() : 0u;

	for ( ; nParticleCount--; start_p++ )
	{
		*pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_ALPHA2, start_p ) = 1.0f;
		if ( bThinByDensity && PrecipRand( uDensSeed ) > flDensity )
		{
			PrecipKill( pParticles, start_p );
			continue;
		}
		if ( !bCover )
			continue;
		const float *pXYZ = pParticles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_XYZ, start_p );
		const float *pPrev = pParticles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_PREV_XYZ, start_p );
		const Vector vecPos( pXYZ[0], pXYZ[4], pXYZ[8] );
		const Vector vecVel( ( pXYZ[0] - pPrev[0] ) / flDt, ( pXYZ[4] - pPrev[4] ) / flDt, ( pXYZ[8] - pPrev[8] ) / flDt );

		if ( bDebug )
			s_nTested++;

		float flTop = WeatherPrecip_GetRoofHeight( vecPos.x, vecPos.y );
		if ( m_bCullCovered && PrecipBirthCovered( vecPos.z, flTop ) )
		{
			PrecipKill( pParticles, start_p );
			if ( bDebug )
				s_nCulled++;
			continue;
		}

		if ( !m_bLifeToImpact )
			continue;

		// march along the path until it meets the roof map
		float *pLife = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_LIFE_DURATION, start_p );
		const float flLife = *pLife;
		const float flSpeed = Max( vecVel.Length(), 1.0f );
		const float flStepT = clamp( Max( m_flStep, 2.0f ) / flSpeed, 0.002f, 0.25f );
		float t = 0.0f;
		float flPrevGap = vecPos.z - flTop;
		int iLastCellX = INT_MAX, iLastCellY = INT_MAX;
		while ( t < flLife )
		{
			const float t2 = Min( t + flStepT, flLife );
			const Vector p = vecPos + vecVel * t2 + m_vecAcceleration * ( 0.5f * t2 * t2 );
			const int cx = (int)floorf( p.x / PrecipEdge::STEP );
			const int cy = (int)floorf( p.y / PrecipEdge::STEP );
			if ( cx != iLastCellX || cy != iLastCellY )
			{
				flTop = WeatherPrecip_GetRoofHeight( p.x, p.y );
				iLastCellX = cx;
				iLastCellY = cy;
			}
			const float flGap = p.z - flTop;
			if ( flGap <= 0.0f )
			{
				// between t (above) and t2 (below)
				const float f = ( flPrevGap > 0.0f ) ? clamp( flPrevGap / ( flPrevGap - flGap ), 0.0f, 1.0f ) : 0.0f;
				const float tHit = t + ( t2 - t ) * f;
				*pLife = Max( tHit, 0.01f );
				if ( m_bRecordImpacts && flTop < ROOF_COVERED * 0.5f )
				{
					const Vector vecHit = vecPos + vecVel * tHit + m_vecAcceleration * ( 0.5f * tHit * tHit );
					// Compute the contact from the individual drop's birth time.
					// No ground spray when the trajectory meets the side of a wall.
					const float born = *pParticles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_CREATION_TIME, start_p );
					if ( fabsf( vecHit.z - flTop ) < 8.0f )
						Impact_Push( pParticles, born + *pLife, Vector( vecHit.x, vecHit.y, flTop + 1.0f ) );
				}
				break;
			}
			flPrevGap = flGap;
			t = t2;
		}
	}
}

// Query the BSP on the main thread. CP4..7 carry the same incident
// lighting to the flake and water impact initializers, including during
// a cross-fade between systems. CP2 is the eye, not a lighting sample.
static const float PRECIP_PROBE_EXTENT = 196.0f;
static float s_flNextPrecipLight;
static Vector s_ProbeOrigin;
static Vector s_PrecipLight[4];

static void UpdatePrecipLight( CParticleCollection *layer, const Vector &eye )
{
	const float now = gpGlobals->curtime;
	if ( now >= s_flNextPrecipLight || now < s_flNextPrecipLight - 0.2f ||
		( eye - s_ProbeOrigin ).LengthSqr() > Square( 72.0f ) )
	{
		s_flNextPrecipLight = now + 0.15f;
		s_ProbeOrigin = eye;
		for ( int i = 0; i < 4; ++i )
		{
			const Vector p = eye + Vector( i & 1 ? PRECIP_PROBE_EXTENT : -PRECIP_PROBE_EXTENT,
				i & 2 ? PRECIP_PROBE_EXTENT : -PRECIP_PROBE_EXTENT, 32.0f );
			Vector light = engine->GetLightForPoint( p, false );
			WeatherPrecip_EncodeParticleLight( light );
			// The probes may start inside a wall. The drops and flakes
			// originate outside, where even a deep shadow sees the sky.
			for ( int k = 0; k < 3; ++k )
				light[k] = clamp( light[k], 0.80f, 1.0f );
			WeatherPrecip_RelightParticle( p, light );
			s_PrecipLight[i] = light;
		}
	}
	for ( int i = 0; i < 4; ++i )
		layer->SetControlPoint( 4 + i, s_PrecipLight[i] );
}

struct PrecipLight_t
{
	explicit PrecipLight_t( CParticleCollection *p )
	{
		origin = p->GetControlPointAtCurrentTime( 2 );
		for ( int i = 0; i < 4; ++i )
			samples[i] = p->GetControlPointAtCurrentTime( 4 + i );
	}

	Vector At( float x, float y ) const
	{
		const float u = clamp( 0.5f + ( x - origin.x ) / ( 2 * PRECIP_PROBE_EXTENT ), 0.0f, 1.0f );
		const float v = clamp( 0.5f + ( y - origin.y ) / ( 2 * PRECIP_PROBE_EXTENT ), 0.0f, 1.0f );
		return Lerp( v, Lerp( u, samples[0], samples[1] ), Lerp( u, samples[2], samples[3] ) );
	}

	Vector origin, samples[4];
};

// ---------------------------------------------------------------------------
// "HL2RPM Precip Splash Position": splash children spawn where the parent's
// drops really hit (replaces "Position from Parent Cache"); without a recorded
// impact the splash is dropped.
// ---------------------------------------------------------------------------
class C_INIT_HL2RPM_PrecipSplashPosition : public CParticleOperatorInstance
{
	DECLARE_PARTICLE_OPERATOR( C_INIT_HL2RPM_PrecipSplashPosition );

public:
	virtual uint64 GetReadControlPointMask() const
	{
		return ( 1ULL << 2 ) | ( 15ULL << 4 );
	}
	uint32 GetWrittenAttributes( void ) const
	{
		return PARTICLE_ATTRIBUTE_TINT_RGB_MASK | PARTICLE_ATTRIBUTE_XYZ_MASK | PARTICLE_ATTRIBUTE_PREV_XYZ_MASK |
			PARTICLE_ATTRIBUTE_TRACE_P1_MASK |
			PARTICLE_ATTRIBUTE_CREATION_TIME_MASK | PARTICLE_ATTRIBUTE_ALPHA_MASK | ( 1u << PARTICLE_ATTRIBUTE_RADIUS );
	}
	uint32 GetReadAttributes( void ) const
	{
		return PARTICLE_ATTRIBUTE_TINT_RGB_MASK | PARTICLE_ATTRIBUTE_LIFE_DURATION_MASK | ( 1u << PARTICLE_ATTRIBUTE_RADIUS );
	}
	virtual bool InitMultipleOverride()
	{
		return true;
	}
	virtual void InitNewParticlesScalar( CParticleCollection *pParticles, int start_p,
		int nParticleCount, int nAttributeWriteMask, void *pContext ) const;

	float m_flOffset;
};

DEFINE_PARTICLE_OPERATOR( C_INIT_HL2RPM_PrecipSplashPosition, "HL2RPM Precip Splash Position", OPERATOR_GENERIC );

BEGIN_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_PrecipSplashPosition )
	DMXELEMENT_UNPACK_FIELD( "offset radius", "4", float, m_flOffset )
END_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_PrecipSplashPosition )

static ConVar r_precip_spray_contact( "r_precip_spray_contact", "1", FCVAR_CHEAT,
	"Resolve actual contact on stairs, pavement edges and slopes" );

static bool SprayContact( float x, float y, float &top )
{
	// The 16-unit sky cache can straddle a kerb. This short trace
	// confirms the surface at the final randomized splash position.
	CPrecipSkyTraceFilter filter;
	trace_t tr;
	Ray_t ray;
	ray.Init( Vector( x, y, top + 6.0f ), Vector( x, y, top - 8.0f ) );
	enginetrace->TraceRay( ray, ROOF_MASK, &filter, &tr );
	if ( tr.startsolid || tr.fraction >= 1.0f || tr.plane.normal.z < 0.4f )
		return false;
	top = tr.endpos.z + 1.0f;
	return true;
}

static bool HasSprayOrigin( CParticleCollection *effect )
{
	size_t stride = 0;
	const fltx4 *contacts = effect->GetM128AttributePtr( PARTICLE_ATTRIBUTE_TRACE_P1, &stride );
	return contacts && stride == 3;
}

void C_INIT_HL2RPM_PrecipSplashPosition::InitNewParticlesScalar( CParticleCollection *pParticles, int start_p,
	int nParticleCount, int nAttributeWriteMask, void *pContext ) const
{
	const CParticleCollection *pOwner = pParticles->m_pParent;
	// control point 2 is the eye (CWeatherPrecipitation::Update)
	const Vector vecEye = pParticles->GetControlPointAtCurrentTime( 2 );
	const PrecipLight_t lighting( pParticles );
	const bool plume = !V_stricmp( pParticles->GetName(), "hl2rpm_rain_storm_impact_04b" );
	const bool storm = !V_stricmp( pParticles->GetName(), "hl2rpm_rain_storm_impact_04" );
	const float dt = clamp( pParticles->m_flPreviousDt, 0.001f, 0.1f );
	const bool saved = HasSprayOrigin( pParticles );
	const bool precise = r_precip_spray_contact.GetBool() && saved;
	uint32 st = PrecipSeed();
	for ( ; nParticleCount--; start_p++ )
	{
		Vector vecHit;
		if ( !pOwner || !Impact_Pop( pOwner, vecHit ) )
		{
			PrecipKill( pParticles, start_p );
			continue;
		}

		// A moving door may have crossed this column since the forecast.
		// The offset must not push a splash through the side of a step.
		const float x = vecHit.x + ( PrecipRand( st ) * 2.0f - 1.0f ) * m_flOffset;
		const float y = vecHit.y + ( PrecipRand( st ) * 2.0f - 1.0f ) * m_flOffset;
		float top = WeatherPrecip_GetRoofHeight( x, y ) + 1.0f;
		if ( top > vecEye.z + 2.0f || fabsf( top - vecHit.z ) > 5.0f ||
			( precise && !SprayContact( x, y, top ) ) )
		{
			PrecipKill( pParticles, start_p );
			continue;
		}
		float *pXYZ = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_XYZ, start_p );
		float *pPrev = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_PREV_XYZ, start_p );
		// This initializer replaced Position from Parent Cache. Until
		// both positions are written their difference may still contain
		// the previous occupant of this recycled particle slot. Never
		// carry that displacement into Verlet integration.
		const float life = clamp( *pParticles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_LIFE_DURATION, start_p ), 0.05f, 0.25f );
		// The spray sheet expands from a fixed point on the ground.
		// Only the secondary cloud of fine droplets drifts sideways.
		const float lateral = plume ? 22.0f : 0.0f;
		const float vx = ( PrecipRand( st ) * 2.0f - 1.0f ) * lateral;
		const float vy = ( PrecipRand( st ) * 2.0f - 1.0f ) * lateral;
		// Movement Basic applies -400 HU/s^2 to the spray. Shape the
		// small arc to the authored sheet lifetime (0.15 - 0.2 s).
		const float vz = plume ? 12.0f + 24.0f * PrecipRand( st ) :
			200.0f * life + ( storm ? 10.0f : 7.0f ) + 5.0f * PrecipRand( st );
		if ( !plume )
		{
			float *radius = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_RADIUS, start_p );
			*radius = clamp( *radius * 0.63f, 0.65f, 3.0f );
		}
		pXYZ[0] = x;
		pXYZ[4] = y;
		pXYZ[8] = top;
		pPrev[0] = x - vx * dt;
		pPrev[4] = y - vy * dt;
		pPrev[8] = top - vz * dt;
		if ( saved )
		{
			// TRACE_P1 belongs to the collection. It follows the living
			// particle when dead slots are compacted by the simulator.
			float *contact = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_TRACE_P1, start_p );
			contact[0] = x;
			contact[4] = y;
			contact[8] = top - 1.0f;
		}
		// Preserve the spray sheet, alpha and randomized colour. Foam
		// catches the sky at a grazing angle. Diffuse impact mist should
		// follow the same daylight without the sharp water highlight.
		const Vector light = lighting.At( x, y );
		float *tint = pParticles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_TINT_RGB, start_p );
		for ( int k = 0; k < 3; ++k )
		{
			const float base = tint[k * 4];
			const float foam = plume ? base : 0.32f + 0.72f * base;
			tint[k * 4] = clamp( foam * light[k], 0.0f, 1.0f );
		}
	}
}

// ---------------------------------------------------------------------------
// Compatibility for a later branch. Our rain and storm explicitly
// place their own splash children and do not use this operator.
// ---------------------------------------------------------------------------
class C_OP_HL2RPM_Missing : public CParticleOperatorInstance
{
	DECLARE_PARTICLE_OPERATOR( C_OP_HL2RPM_Missing );

public:
	uint32 GetWrittenAttributes( void ) const { return 0; }
	uint32 GetReadAttributes( void ) const { return 0; }
	virtual void Operate( CParticleCollection *pParticles, float flStrength, void *pContext ) const {}
};

DEFINE_PARTICLE_OPERATOR( C_OP_HL2RPM_Missing, "Set Control Point to Impact Point", OPERATOR_GENERIC );

BEGIN_PARTICLE_OPERATOR_UNPACK( C_OP_HL2RPM_Missing )
END_PARTICLE_OPERATOR_UNPACK( C_OP_HL2RPM_Missing )

// The weather branch's Color Lit Per Particle. Interpolate at birth
// and keep the file's colour floor and light bias.

class C_INIT_HL2RPM_Lit : public CParticleOperatorInstance
{
	DECLARE_PARTICLE_OPERATOR( C_INIT_HL2RPM_Lit );

public:
	uint32 GetWrittenAttributes() const { return PARTICLE_ATTRIBUTE_TINT_RGB_MASK; }
	uint32 GetReadAttributes() const { return PARTICLE_ATTRIBUTE_XYZ_MASK | PARTICLE_ATTRIBUTE_TINT_RGB_MASK; }
	virtual uint64 GetReadControlPointMask() const { return ( 1ULL << 2 ) | ( 15ULL << 4 ); }
	virtual bool InitMultipleOverride() { return true; }
	virtual void InitNewParticlesScalar( CParticleCollection *particles, int start,
		int count, int mask, void *context ) const
	{
		// Do not interpret the control points of unrelated mounted PCFs
		// as colours. They can have other meanings in those effects.
		if ( particles->GetHighestControlPoint() < 7 || !particles->GetName() ||
			V_stricmp( particles->GetName(), "hl2rpm_snow" ) )
			return;
		const PrecipLight_t lighting( particles );
		const float bias = clamp( m_flLightBias, 0.0f, 1.0f );
		for ( ; count--; ++start )
		{
			const float *p = particles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_XYZ, start );
			const Vector rgb = lighting.At( p[0], p[4] );
			float *tint = particles->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_TINT_RGB, start );
			for ( int k = 0; k < 3; ++k )
			{
				const float floor = m_Clamp[k] * ( 1.0f / 255.0f );
				tint[k * 4] = clamp( Lerp( bias, floor, rgb[k] ), floor, 1.0f );
			}
		}
	}
	float m_flLightBias;
	Color m_Clamp;
};

DEFINE_PARTICLE_OPERATOR( C_INIT_HL2RPM_Lit, "Color Lit Per Particle", OPERATOR_GENERIC );

BEGIN_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_Lit )
	DMXELEMENT_UNPACK_FIELD( "light bias", "0.75", float, m_flLightBias )
	DMXELEMENT_UNPACK_FIELD( "tint clamp min", "0 0 0 0", Color, m_Clamp )
END_PARTICLE_OPERATOR_UNPACK( C_INIT_HL2RPM_Lit )

void WeatherPrecip_AddParticleOperators()
{
	REGISTER_PARTICLE_OPERATOR( FUNCTION_OPERATOR, C_OP_HL2RPM_Missing );
	REGISTER_PARTICLE_OPERATOR( FUNCTION_INITIALIZER, C_INIT_HL2RPM_Lit );
	REGISTER_PARTICLE_OPERATOR( FUNCTION_INITIALIZER, C_INIT_HL2RPM_PrecipCull );
	REGISTER_PARTICLE_OPERATOR( FUNCTION_INITIALIZER, C_INIT_HL2RPM_PrecipSpawn );
	REGISTER_PARTICLE_OPERATOR( FUNCTION_INITIALIZER, C_INIT_HL2RPM_PrecipCover );
	REGISTER_PARTICLE_OPERATOR( FUNCTION_INITIALIZER, C_INIT_HL2RPM_PrecipSplashPosition );
	Msg( "Registered HL2RPM precipitation particle initializers\n" );
	SkyCache_Clear();
	RoofCache_Clear();
	ImpactQueues_Clear();
}

// ---------------------------------------------------------------------------
// Precipitation layers: the same systems and placement as func_precipitation
// (c_effects.cpp), control point 1 above the camera, 2 = camera entity (the
// systems only render for it, and tint from the light there), 3 = density.
// ---------------------------------------------------------------------------
enum PrecipKind_e
{
	PRECIP_KIND_RAIN = 0,
	PRECIP_KIND_STORM,
	PRECIP_KIND_SNOW,
	PRECIP_KIND_ASH,
};

struct PrecipLayer_t
{
	const char *pszSystem;
	int iKind;
	float flForward;	// emitter center ahead of the camera
	bool bOuter;		// ring around the camera: uses the outer exposure
};

static const PrecipLayer_t s_PrecipLayers[] =
{
	// HL2RPM systems (particles/hl2rpm_weather.pcf, built from rain_fx.pcf by
	// hl2rpm_extras/tools/make_weather_pcf.py): one cylinder around the camera each,
	// spawn/cover/splash by the HL2RPM initializers above
	{ "hl2rpm_rain",		PRECIP_KIND_RAIN,	0.0f,	false },
	{ "hl2rpm_rain_storm",	PRECIP_KIND_STORM,	0.0f,	false },
	{ "hl2rpm_snow",		PRECIP_KIND_SNOW,	0.0f,	false },
	{ "hl2rpm_ash",			PRECIP_KIND_ASH,	0.0f,	false },
};

#define PRECIP_PCF "particles/hl2rpm_weather.pcf"

// These are private definitions, loaded directly rather than through
// particles_manifest. Validate what is actually registered each level.
// An earlier failed read must not poison subsequent map loads.
static unsigned int s_PrecipAvailable;
static bool s_bLiveTrails;

bool WeatherPrecip_HasLiveTrails()
{
	return s_bLiveTrails;
}

bool WeatherPrecip_HasRain()
{
	const unsigned int mask = ( 1u << PRECIP_KIND_RAIN ) | ( 1u << PRECIP_KIND_STORM );
	return ( s_PrecipAvailable & mask ) == mask;
}

static unsigned int RegisteredLayers()
{
	unsigned int available = 0;
	for ( const PrecipLayer_t &layer : s_PrecipLayers )
		if ( g_pParticleSystemMgr->IsParticleSystemDefined( layer.pszSystem ) )
			available |= ( 1u << layer.iKind );
	return available;
}

// Spawn-time impact prediction is insufficient for a roof which moved
// across a drop's path, or a flake driven sideways by a PCF oscillator.
// A drop already below a sliding panel should finish falling normally.
// Look for an actual crossing from above, never cull an entire room.
static ConVar r_precip_follow_cover( "r_precip_follow_cover", "1", FCVAR_CHEAT,
	"Detect crossings of changed cover and drifting particles after spawn" );

struct CoverSample_t
{
	Vector center;
	float end;
	int frames, covered, diverted, through, free, expired;
};
static CoverSample_t s_CoverSample;

CON_COMMAND_F( cl_weather_precip_track, "Count downward crossings near roof x y z over N seconds (radius 96)", FCVAR_CHEAT )
{
	if ( args.ArgC() != 5 )
		return;
	Vector p( V_atof( args[1] ), V_atof( args[2] ), V_atof( args[3] ) );
	float seconds = V_atof( args[4] );
	if ( !p.IsValid() || p.LengthSqr() > 32768.0f * 32768.0f || !( seconds > 0 && seconds <= 60.0f ) )
		return;
	s_CoverSample = CoverSample_t();
	s_CoverSample.center = p;
	s_CoverSample.end = gpGlobals->curtime + seconds;
}

static void SampleCurrentCover()
{
	CoverSample_t &s = s_CoverSample;
	if ( s.end <= 0 )
		return;
	if ( gpGlobals->curtime >= s.end )
	{
		Msg( "[precip-track] x=%.0f y=%.0f z=%.0f frames=%d covered=%d diverted=%d through=%d free=%d expired=%d\n",
			s.center.x, s.center.y, s.center.z, s.frames, s.covered, s.diverted, s.through, s.free, s.expired );
		s.end = 0;
		return;
	}
	++s.frames;
	if ( fabsf( WeatherPrecip_GetRoofHeight( s.center.x, s.center.y ) - s.center.z ) < 2.0f )
		++s.covered;
}

static ConVar r_precip_side_cover( "r_precip_side_cover", "1", FCVAR_CHEAT,
	"Also resolve a particle crossing into a higher roof column during flight" );

// These two children were authored with different motion. The outer
// veil follows the camera as well as its own velocity, so even an
// initially exposed puff can find itself inside the next building.
// The small spray cloud is tied to a real impact and may drift over a
// kerb. Do not snap it onto the roof above that impact.
static void UpdateMistCover( CParticleCollection *layer, bool inspect )
{
	if ( inspect && r_precip_cull_debug.GetInt() < 2 )
		return;
	if ( !inspect && ( !r_precip_follow_cover.GetBool() || !r_precip_cull.GetBool() ) )
		return;
	int count = 0, below = 0;
	for ( int n = 0; n < layer->m_nActiveParticles; ++n )
	{
		const float age = layer->m_flCurTime - *layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_CREATION_TIME, n );
		if ( age < 0 || age >= *layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_LIFE_DURATION, n ) )
			continue;
		if ( inspect && *layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_ALPHA, n ) < 1.0f / 255.0f )
			continue;
		const float *p = layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_XYZ, n );
		const float roof = inspect ? RoofTrace( p[0], p[4], s_flRoofRefZ ) : WeatherPrecip_GetRoofHeight( p[0], p[4] );
		++count;
		if ( p[8] < roof )
		{
			++below;
			if ( !inspect )
				PrecipKill( layer, n );
		}
	}
	if ( inspect )
		Msg( "[precip-mist] name=%s live=%d below=%d\n", layer->GetName(), count, below );
}

static void UpdateFlight( CParticleCollection *layer, bool rain )
{
	CoverSample_t &s = s_CoverSample;
	const bool track = s.end > 0;
	const bool recheck = r_precip_follow_cover.GetBool() && r_precip_cull.GetBool();
	const bool sides = recheck && r_precip_side_cover.GetBool();
	if ( !track && !recheck && !rain )
		return;
	const float footprint = rain ? layer->GetControlPointAtCurrentTime( 3 ).y : 0;
	const Vector forward = MainViewForward();
	const float origin = DotProduct( forward, MainViewOrigin() );
	for ( int n = 0; n < layer->m_nActiveParticles; ++n )
	{
		const float *p = layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_XYZ, n );
		const float *v = layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_PREV_XYZ, n );
		// Use the final radius from the PCF's Radius Scale, which tapers
		// to one quarter near impact. The second opacity channel belongs
		// to the filter, leaving Alpha Random and Alpha Fade independent.
		if ( rain )
		{
			float *a = layer->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_ALPHA2, n );
			*a = 1.0f;
			if ( footprint > 0.0f )
			{
				float *r = layer->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_RADIUS, n );
				const float projection = p[0] * forward.x + p[4] * forward.y + p[8] * forward.z - origin;
				if ( projection > 0.0f && *r > 0.0f )
				{
					const float base = *r;
					*r = Min( 6.0f * base, sqrtf( base * base + Square( projection * footprint ) ) );
					*a = sqrtf( base / *r );
				}
			}
		}
		if ( p[8] >= v[8] && !sides )
			continue;
		const bool monitor = track && p[8] <= s.center.z && v[8] > s.center.z &&
			Square( p[0] - s.center.x ) + Square( p[4] - s.center.y ) <= 96.0f * 96.0f;
		if ( !monitor && !recheck )
			continue;

		const float top = WeatherPrecip_GetRoofHeight( p[0], p[4] );
		bool hit = PrecipStrikesCover( v[8], p[8], top, (float)DIST_EPSILON );
		// Gusts and velocity noise move particles off the predicted line.
		// On a lateral crossing compare the old position to its *own*
		// column. If a moving roof closed above both positions the
		// particle was already underneath it and may finish its fall.
		if ( sides && !hit && p[8] <= top &&
			( floorf( p[0] / PrecipEdge::STEP ) != floorf( v[0] / PrecipEdge::STEP ) ||
			  floorf( p[4] / PrecipEdge::STEP ) != floorf( v[4] / PrecipEdge::STEP ) ) )
		{
			hit = v[8] > WeatherPrecip_GetRoofHeight( v[0], v[4] );
		}
		if ( monitor )
		{
			// Lifespan Decay runs before Movement Basic in this PCF.
			// Do not count that last transparent step as a leak.
			const float age = layer->m_flCurTime - *layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_CREATION_TIME, n );
			if ( age >= *layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_LIFE_DURATION, n ) ||
				*layer->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_ALPHA, n ) < 1.0f / 255.0f )
				++s.expired;
			else if ( fabsf( top - s.center.z ) > 2.0f )
				++s.free;
			else if ( hit && recheck )
				++s.diverted;
			else
			{
				if ( ++s.through <= 4 )
				{
					Msg( "[precip-cross] %s frame=%d x=%.2f y=%.2f before=%.5f after=%.5f roof=%.5f exact=%.5f age=%.3f\n",
						layer->GetName(), s.frames, p[0], p[4], v[8], p[8], top, RoofTrace( p[0], p[4], s_flRoofRefZ ), age );
				}
			}
		}
		if ( hit && recheck )
			PrecipKill( layer, n );
	}
}

// Sample on the main thread. An optional duration records the maximum
// live count so a sparse, one-frame leak cannot escape a still photograph.
struct PrecipProbe_t
{
	Vector position;
	float end, radius;
	int frames, present, drops, splashes;
};
static PrecipProbe_t s_Probes[8];
static int s_nProbes;

CON_COMMAND_F( cl_weather_precip_probe, "Probe below x y z [seconds] [radius] (default 96, 160 high)", FCVAR_CHEAT )
{
	if ( args.ArgC() < 4 || args.ArgC() > 6 || s_nProbes >= ARRAYSIZE( s_Probes ) )
		return;
	Vector p( V_atof( args[1] ), V_atof( args[2] ), V_atof( args[3] ) );
	const float duration = args.ArgC() >= 5 ? V_atof( args[4] ) : 0.0f;
	const float radius = args.ArgC() == 6 ? V_atof( args[5] ) : 96.0f;
	if ( !( radius >= 1.0f && radius <= 512.0f ) )
		return;
	if ( !p.IsValid() || p.LengthSqr() > 32768.0f * 32768.0f || !( duration >= 0 && duration <= 60.0f ) )
		return;
	PrecipProbe_t &probe = s_Probes[s_nProbes++];
	probe.position = p;
	probe.radius = radius;
	probe.end = gpGlobals->curtime + duration;
	probe.frames = probe.present = probe.drops = probe.splashes = 0;
}

static int CountLiveBelow( CParticleCollection *particles, const Vector &pos, float radius )
{
	int count = 0;
	for ( int n = 0; n < particles->m_nActiveParticles; ++n )
	{
		const float *p = particles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_XYZ, n );
		if ( p[8] < pos.z - 160.0f || p[8] > pos.z )
			continue;
		const float dx = p[0] - pos.x, dy = p[4] - pos.y;
		if ( dx * dx + dy * dy > radius * radius )
			continue;
		const float age = particles->m_flCurTime - *particles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_CREATION_TIME, n );
		if ( age >= 0.0f && age <= *particles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_LIFE_DURATION, n ) &&
			*particles->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_ALPHA, n ) > 0.0f )
			++count;
	}
	return count;
}

void CWeatherPrecipitation::ReportProbes()
{
	int pending = 0;
	for ( int n = 0; n < s_nProbes; ++n )
	{
		PrecipProbe_t &probe = s_Probes[n];
		const Vector &p = probe.position;
		int live = 0, splashes = 0;
		for ( int i = 0; i < ARRAYSIZE( s_PrecipLayers ); ++i )
		{
			if ( !m_pLayers[i].IsValid() )
				continue;
			CParticleCollection *layer = m_pLayers[i].GetObject();
			live += CountLiveBelow( layer, p, probe.radius );
			for ( CParticleCollection *child = layer->m_Children.m_pHead; child; child = child->m_pNext )
				if ( child->GetName() && V_stristr( child->GetName(), "_impact" ) )
					splashes += CountLiveBelow( child, p, probe.radius );
		}
		++probe.frames;
		probe.present += live > 0 || splashes > 0;
		probe.drops = Max( probe.drops, live );
		probe.splashes = Max( probe.splashes, splashes );
		if ( gpGlobals->curtime < probe.end )
		{
			s_Probes[pending++] = probe;
			continue;
		}
		const float top = WeatherPrecip_GetRoofHeight( p.x, p.y );
		Msg( "[precip-probe] x=%.0f y=%.0f z=%.0f top=%.1f open=%d direct=%d drops=%d splashes=%d frames=%d present=%d radius=%.1f\n",
			p.x, p.y, p.z, top, (int)WeatherPrecip_IsOpenSky( p ), (int)WeatherPrecip_TraceOpenSky( p ),
			probe.drops, probe.splashes, probe.frames, probe.present, probe.radius );
	}
	s_nProbes = pending;
}

bool WeatherPrecip_Enabled()
{
	return cl_weather_precip.GetBool() && cl_weather_precip_density.GetFloat() > 0.0f;
}

CWeatherPrecipitation::CWeatherPrecipitation()
{
	COMPILE_TIME_ASSERT( ARRAYSIZE( s_PrecipLayers ) <= MAX_PRECIP_LAYERS );
	for ( int i = 0; i < MAX_PRECIP_LAYERS; i++ )
		m_flDensity[i] = 0.0f;
	m_bPrecached = false;
}

static void PrecacheWeatherLayers();

void CWeatherPrecipitation::LevelInit()
{
	s_flNextPrecipLight = -FLT_MAX;
	s_ProbeOrigin.Init();
	SkyCache_Clear();
	RoofCache_Clear();
	ImpactQueues_Clear();

	s_PrecipAvailable = RegisteredLayers();
	if ( !s_PrecipAvailable )
	{
		if ( !g_pParticleSystemMgr->ReadParticleConfigFile( PRECIP_PCF, true, false ) )
			Warning( "Weather: can't read %s\n", PRECIP_PCF );
		s_PrecipAvailable = RegisteredLayers();
	}
	for ( const PrecipLayer_t &layer : s_PrecipLayers )
	{
		if ( !( s_PrecipAvailable & ( 1u << layer.iKind ) ) )
			Warning( "Weather: missing %s in %s\n", layer.pszSystem, PRECIP_PCF );
	}
	if ( !WeatherPrecip_HasRain() )
		Warning( "Weather: default rain will use GPU streaks until the PCF is available\n" );
	m_bPrecached = WeatherPrecip_Enabled();
	if ( m_bPrecached )
		PrecacheWeatherLayers();
	for ( int i = 0; i < MAX_PRECIP_LAYERS; i++ )
		m_flDensity[i] = 0.0f;
}

void CWeatherPrecipitation::LevelShutdown()
{
	s_nProbes = 0;
	s_CoverSample.end = 0;
	s_PrecipAvailable = 0;
	s_bLiveTrails = false;
	// the particle manager deletes every effect on level change: never hold one past it
	for ( int i = 0; i < MAX_PRECIP_LAYERS; i++ )
	{
		m_pLayers[i] = NULL;
		m_flDensity[i] = 0.0f;
	}
}

void CWeatherPrecipitation::StopLayer( int iLayer )
{
	if ( m_pLayers[iLayer].IsValid() )
	{
		// the drops in the air finish their fall, then the effect deletes itself
		m_pLayers[iLayer]->StopEmission();
		m_pLayers[iLayer] = NULL;
	}
}

// A PCF can have registered definitions with only the material variables
// resident. Resolve the texture on the main thread before replacing a shader.
static bool ReadyWeatherMaterial( CParticleSystemDefinition *layer )
{
	if ( !layer )
		return false;
	IMaterial *mat = layer->GetMaterial();
	if ( !mat || mat->IsErrorMaterial() )
		return false;
	const bool resident = mat->IsPrecached();
	if ( !resident )
		mat->GetMappingWidth();
	if ( !mat->IsPrecached() )
		return false;
	const bool changed = DeferredMaterials_TryReplaceMaterial( mat );
	if ( r_precip_cull_debug.GetBool() )
		Msg( "[precip-material] layer=%s cached=%d changed=%d shader=%s\n",
			layer->GetName(), (int)resident, (int)changed, mat->GetShaderName() );
	return true;
}

// Load materials under the map's loading screen. The first shower used
// to force a render queue flush for every new material, including mist
// and splashes. Do not create a live effect or simulate during level init.
static void PrecacheWeatherLayers()
{
	for ( const PrecipLayer_t &layer : s_PrecipLayers )
	{
		if ( !( s_PrecipAvailable & ( 1u << layer.iKind ) ) )
			continue;
		PrecacheParticleSystem( layer.pszSystem );
		CParticleSystemDefinition *parent = g_pParticleSystemMgr->FindParticleSystem( layer.pszSystem );
		if ( !parent )
			continue;
		ReadyWeatherMaterial( parent );
		// The weather PCF's child systems are one level deep. Support
		// both DMX references and children specified by name.
		for ( int i = 0; i < parent->m_Children.Count(); ++i )
		{
			const ParticleChildrenInfo_t &child = parent->m_Children[i];
			ReadyWeatherMaterial( child.m_bUseNameBasedLookup ?
				g_pParticleSystemMgr->FindParticleSystem( child.m_Name.Get() ) :
				g_pParticleSystemMgr->FindParticleSystem( child.m_Id ) );
		}
	}
}

static bool IsSpraySheet( const char *name )
{
	return name && ( !V_stricmp( name, "hl2rpm_rain_impact_04" ) ||
		!V_stricmp( name, "hl2rpm_rain_storm_impact_04" ) );
}

// A hitch can span most of the lifetime of a splash. The stock Verlet
// operator at large dt can put the entire sheet under the road. Solve
// only the short vertical arc against the surface analytically, leaving
// drift, colour, sequence, radius and fade to the original operators.
static void UpdateSprayFlight( CParticleCollection *spray )
{
	const float dt = clamp( spray->m_flDt, 0.001f, 0.10f );
	const bool precise = r_precip_spray_contact.GetBool();
	const bool saved = precise && HasSprayOrigin( spray );
	for ( int n = 0; n < spray->m_nActiveParticles; ++n )
	{
		const float age = spray->m_flCurTime - *spray->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_CREATION_TIME, n );
		const float life = *spray->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_LIFE_DURATION, n );
		if ( age < 0.0f || age >= life || *spray->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_ALPHA, n ) < 0.003f )
			continue;
		float *p = spray->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_XYZ, n );
		float base;
		if ( saved )
		{
			const float *contact = spray->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_TRACE_P1, n );
			base = contact[8] + 1.0f;
		}
		else
		{
			// Fallback for particle runtimes without a trace field.
			base = WeatherPrecip_GetRoofHeight( p[0], p[4] ) + 1.0f;
			if ( precise && base < ROOF_COVERED * 0.5f && !SprayContact( p[0], p[4], base ) )
			{
				PrecipKill( spray, n );
				continue;
			}
		}
		if ( fabsf( p[8] - base ) > 9.0f )
		{
			// The ground changed, for example at the edge of a step.
			// Do not transfer the splash to the surface above or below.
			PrecipKill( spray, n );
			continue;
		}
		float *prev = spray->GetFloatAttributePtrForWrite( PARTICLE_ATTRIBUTE_PREV_XYZ, n );
		const float before = age - dt;
		p[8] = base + 200.0f * age * ( life - age );
		prev[8] = base + 200.0f * before * ( life - before );
	}
}

// Optional, sampled once per second. Measure actual sprite centres against
// the surface below them, independently of the cached impact estimate.
static void ReportSpray( CParticleCollection *effect, const Vector &eye )
{
	if ( r_precip_cull_debug.GetInt() < 2 || !IsSpraySheet( effect->GetName() ) )
		return;
	int count = 0, over = 0, lost = 0, under = 0;
	float sum = 0, peak = 0, rise = 0;
	CPrecipSkyTraceFilter filter;
	for ( int n = 0; n < effect->m_nActiveParticles; ++n )
	{
		if ( *effect->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_ALPHA, n ) < 0.01f )
			continue;
		const float *p = effect->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_XYZ, n );
		Vector pos( p[0], p[4], p[8] );
		if ( pos.DistToSqr( eye ) > 384.0f * 384.0f )
			continue;
		const float *prev = effect->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_PREV_XYZ, n );
		rise = Max( rise, ( p[8] - prev[8] ) / Max( effect->m_flDt, 0.001f ) );
		Ray_t ray;
		trace_t tr;
		ray.Init( pos + Vector( 0, 0, 6 ), pos - Vector( 0, 0, 96 ) );
		enginetrace->TraceRay( ray, ROOF_MASK, &filter, &tr );
		if ( tr.startsolid || tr.fraction == 1.0f )
		{
			++lost;
			continue;
		}
		const float h = pos.z - tr.endpos.z;
		sum += h;
		peak = Max( peak, h );
		over += h > 10.0f;
		under += h < -0.5f;
		++count;
	}
	Msg( "[precip-spray] frame=%d samples=%d mean=%.2f peak=%.2f high=%d low=%d missed=%d rise=%.1f eye=%.1f anchor=%d\n",
		gpGlobals->framecount, count, sum / Max( count, 1 ), peak, over, under, lost, rise, eye.z, (int)HasSprayOrigin( effect ) );
}

// Use the live attributes, separate from allocated slots (which include
// killed drops). This diagnostic does not read the GPU or change culling.
static void ReportPrecipAttributes( CParticleCollection *effect )
{
	int live = 0;
	float radius = 0, alpha = 0, tint = 0;
	for ( int i = 0; i < effect->m_nActiveParticles; ++i )
	{
		const float opacity = *effect->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_ALPHA, i );
		if ( opacity < 1.0f / 255.0f )
			continue;
		const float *rgb = effect->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_TINT_RGB, i );
		tint += ( rgb[0] + rgb[4] + rgb[8] ) / 3;
		alpha += opacity;
		radius += *effect->GetFloatAttributePtr( PARTICLE_ATTRIBUTE_RADIUS, i );
		++live;
	}
	const float scale = 1.0f / Max( 1, live );
	Msg( "[precip-attrib] frame=%d name=%s live=%d radius=%.3f opacity=%.3f tint=%.3f\n", gpGlobals->framecount,
		effect->GetName(), live, radius * scale, alpha * scale, tint * scale );
}

// Called once on the game thread after the SDK joins its particle
// workers. Test exactly the positions that can reach the next draw.
// Update() installs controls before simulation, not afterwards.
void CWeatherPrecipitation::FinishSimulation()
{
	SampleCurrentCover();
	for ( int i = 0; i < ARRAYSIZE( s_PrecipLayers ); ++i )
	{
		if ( !m_pLayers[i].IsValid() )
			continue;
		CNewParticleEffect *layer = m_pLayers[i].GetObject();
		if ( !layer->IsValid() || layer->m_flCurTime == m_flLastProcessed[i] )
			continue;
		m_flLastProcessed[i] = layer->m_flCurTime;
		const int kind = s_PrecipLayers[i].iKind;
		const bool rain = kind == PRECIP_KIND_RAIN || kind == PRECIP_KIND_STORM;
		s_bLiveTrails |= rain && layer->m_nActiveParticles > 0;
		UpdateFlight( layer, rain );
		if ( !rain || !r_precip_cull.GetBool() )
			continue;
		for ( CParticleCollection *child = layer->m_Children.m_pHead; child; child = child->m_pNext )
		{
			if ( !child->IsValid() || !child->GetName() )
				continue;
			const char *name = child->GetName();
			if ( IsSpraySheet( name ) )
				UpdateSprayFlight( child );
			else if ( V_stristr( name, "outer_mist" ) || V_stristr( name, "impact_04b" ) )
				UpdateMistCover( child, false );
		}
	}
	if ( s_nProbes )
		ReportProbes();
}

void CWeatherPrecipitation::Update( bool bActive, const WeatherPrecipInput_t &in )
{
	const int nLayers = ARRAYSIZE( s_PrecipLayers );
	s_bLiveTrails = false;

	if ( !bActive || !WeatherPrecip_Enabled() )
	{
		for ( int i = 0; i < nLayers; i++ )
		{
			StopLayer( i );
			m_flDensity[i] = 0.0f;
		}
		return;
	}

	C_BaseEntity *pViewEntity = cl_entitylist->GetEnt( render->GetViewEntity() );
	if ( !pViewEntity )
		pViewEntity = C_BasePlayer::GetLocalPlayer();
	if ( !pViewEntity )
		return;

	const float dt = engine->IsPaused() ? 0.0f : Clamp( gpGlobals->frametime, 0.0f, 0.1f );

	// light rain uses "Particle Rain", a downpour turns into "Particle Rainstorm"
	const float flStorm = clamp( ( in.flRain - 0.8f ) / 0.2f, 0.0f, 1.0f );
	float flKind[4];
	flKind[PRECIP_KIND_RAIN] = Min( in.flRain / 0.75f, 1.0f ) * ( 1.0f - flStorm * flStorm * ( 3.0f - 2.0f * flStorm ) );
	flKind[PRECIP_KIND_STORM] = flStorm * flStorm * ( 3.0f - 2.0f * flStorm ) * cl_weather_storm_density_scale.GetFloat();
	flKind[PRECIP_KIND_SNOW] = Clamp( in.flSnow, 0.0f, 1.0f );
	flKind[PRECIP_KIND_ASH] = Clamp( in.flAsh, 0.0f, 1.0f );

	const float flScale = Max( cl_weather_precip_density.GetFloat(), 0.0f );

	// camera (fallback to view entity eye position before first rendered frame so s_flRoofRefZ never locks to 0.0!)
	Vector vecEye = MainViewOrigin();
	if ( vecEye.IsZero() )
		vecEye = pViewEntity->EyePosition();
	if ( !s_bRoofRefZValid || fabsf( vecEye.z - s_flRoofRefZ ) > 32.0f )
	{
		s_flRoofRefZ = vecEye.z;
		s_bRoofRefZValid = true;
	}
	Vector vecForward = MainViewForward();
	vecForward.z = 0.0f;
	if ( vecForward.NormalizeInPlace() < 0.01f )
		vecForward.Init( 1, 0, 0 );

	for ( int i = 0; i < nLayers; i++ )
	{
		const PrecipLayer_t &layer = s_PrecipLayers[i];

		// With real roof culling, even a single visible opening should
		// show full outdoor density. The roof test clips individual drops.
		const float exposure = Max( in.flInnerExposure, in.flOuterExposure );
		const float visibility = r_precip_cull.GetBool() ? ( exposure > 0.0f ? 1.0f : 0.0f ) : Clamp( exposure * 2.0f, 0.0f, 1.0f );
		const bool rain = layer.iKind == PRECIP_KIND_RAIN || layer.iKind == PRECIP_KIND_STORM;
		const float quality = rain ? in.flRainScale : 1.0f;
		const float flTarget = Clamp( flKind[layer.iKind] * flScale * quality * visibility, 0.0f, 1.0f );
		m_flDensity[i] = Approach( flTarget, m_flDensity[i], dt * 0.75f );

		if ( m_flDensity[i] < 0.01f || !( s_PrecipAvailable & ( 1u << layer.iKind ) ) )
		{
			StopLayer( i );
			continue;
		}

		if ( !m_pLayers[i].IsValid() )
		{
			if ( !m_bPrecached )
			{
				// The player can enable PCF effects after entering a map.
				PrecacheWeatherLayers();
				m_bPrecached = true;
			}

			RPM_CRUMB( "weather: create precipitation layer %s", layer.pszSystem );
			m_pLayers[i] = CNewParticleEffect::Create( NULL, layer.pszSystem, "weather_precip" );
			if ( !m_pLayers[i].IsValid() )
				continue;

			if ( !m_pLayers[i]->IsValid() )
			{
				ParticleMgr()->RemoveEffect( m_pLayers[i].GetObject() );
				m_pLayers[i] = NULL;
				continue;
			}

			m_bMaterialReady[i] = false;
			m_flLastProcessed[i] = -FLT_MAX;
			// Keep the root independent of the camera entity.
			m_pLayers[i]->SetControlPoint( 0, vec3_origin );
			if ( rain )
				Impact_Reset( m_pLayers[i].GetObject() );
		}

		CNewParticleEffect *pEffect = m_pLayers[i].GetObject();
		if ( !m_bMaterialReady[i] )
		{
			// Recheck on first use for device restores and late loads.
			bool ready = ReadyWeatherMaterial( pEffect->m_pDef );
			for ( CParticleCollection *child = pEffect->m_Children.m_pHead; child; child = child->m_pNext )
			{
				if ( !child->IsValid() || !child->GetName() )
					continue;
				if ( rain )
					ready &= ReadyWeatherMaterial( child->m_pDef );
			}
			m_bMaterialReady[i] = ready;
		}
		s_bLiveTrails |= rain && pEffect->m_nActiveParticles > 0;
		// Cap high-overdraw child mist billboards (outer_mist spawns 200-280u camera-locked additive quads at 32/s in storm,
		// saturating all 64 slots = 64x fullscreen additive fillrate regardless of CP3 density).
		const int iMistCap = cl_weather_precip_mist_max.GetInt();
		const int iImpactMistCap = cl_weather_precip_storm_impact_mist_max.GetInt();
		for ( CParticleCollection *pChild = pEffect->m_Children.m_pHead; pChild; pChild = pChild->m_pNext )
		{
			const char *pszChildName = pChild->GetName();
			if ( !pszChildName )
				continue;
			if ( V_stristr( pszChildName, "outer_mist" ) )
			{
				const int iSafeCap = Max( iMistCap, pChild->m_nActiveParticles );
				if ( pChild->m_nAllocatedParticles > 0 )
					pChild->m_nMaxAllowedParticles = Min( iSafeCap, pChild->m_nAllocatedParticles );
				else
					pChild->m_nMaxAllowedParticles = iSafeCap;
			}
			else if ( V_stristr( pszChildName, "impact_04b" ) )
			{
				const int iSafeCap = Max( iImpactMistCap, pChild->m_nActiveParticles );
				if ( pChild->m_nAllocatedParticles > 0 )
					pChild->m_nMaxAllowedParticles = Min( iSafeCap, pChild->m_nAllocatedParticles );
				else
					pChild->m_nMaxAllowedParticles = iSafeCap;
			}
		}
		const Vector vecEmitter = vecEye + vecForward * layer.flForward +
			Vector( in.vecFocus.x, in.vecFocus.y, 0.0f );

		// Snow and ash drift twice as far as drops. Keep both fall
		// directions stable while the controller blends rain and snow.
		const float drift = rain ? 1.0f : 2.0f;
		Vector vecUp( -drift * in.vecSlant.x, -drift * in.vecSlant.y, 1.0f );
		VectorNormalize( vecUp );
		Vector vecCPForward = CrossProduct( vecUp, Vector( 0, 1, 0 ) );
		if ( vecCPForward.NormalizeInPlace() < 0.01f )
			vecCPForward.Init( 1, 0, 0 );
		const Vector vecCPRight = CrossProduct( vecCPForward, vecUp );

		pEffect->SetSortOrigin( vecEye );
		pEffect->SetControlPoint( 1, vecEmitter );
		pEffect->SetControlPointOrientation( 1, vecCPForward, vecCPRight, vecUp );
		pEffect->SetControlPointEntity( 2, pViewEntity );
		pEffect->SetControlPoint( 2, vecEye );
		pEffect->SetControlPoint( 3, Vector( m_flDensity[i], rain ? in.flTrailFootprint : 0.0f, 0 ) );
		if ( rain || layer.iKind == PRECIP_KIND_SNOW )
			UpdatePrecipLight( pEffect, vecEye );
	}

	// fill the roof map around the camera on the main thread (a few traces per frame)
	bool bAnyLayer = false;
	for ( int i = 0; i < nLayers; i++ )
		bAnyLayer = bAnyLayer || m_pLayers[i].IsValid();
	if ( bAnyLayer && r_precip_cull.GetBool() )
		RoofCache_Warm( vecEye, 520.0f, 40 );

	if ( r_precip_cull_debug.GetBool() )
	{
		static float s_flNextReport = 0.0f;
		if ( gpGlobals->realtime >= s_flNextReport )
		{
			s_flNextReport = gpGlobals->realtime + 1.0f;
			Msg( "[precip] ops %d calls %d tested %d culled %d traces sky %d roof %d | rain %.2f storm %.2f snow %.2f ash %.2f | exposure in %.2f out %.2f\n",
				(int)s_nOpInstances, (int)s_nOpCalls, (int)s_nTested, (int)s_nCulled, (int)s_nSkyTraces, (int)s_nRoofTraces,
				flKind[PRECIP_KIND_RAIN], flKind[PRECIP_KIND_STORM], flKind[PRECIP_KIND_SNOW], flKind[PRECIP_KIND_ASH],
				in.flInnerExposure, in.flOuterExposure );
			Msg( "[precip-layers] frame=%d mask=%u scale=%.3f slant=%.3f,%.3f\n", gpGlobals->framecount,
				s_PrecipAvailable, in.flRainScale, in.vecSlant.x, in.vecSlant.y );
			for ( int i = 0; i < nLayers; ++i )
			{
				if ( !m_pLayers[i].IsValid() )
					continue;
				CParticleCollection *pLayer = m_pLayers[i].GetObject();
				IMaterial *mat = pLayer->IsValid() ? pLayer->m_pDef->GetMaterial() : NULL;
				Msg( "[precip-live] frame=%d layer=%s cp3=%.3f active=%d material=%s shader=%s\n", gpGlobals->framecount,
					s_PrecipLayers[i].pszSystem, pLayer->GetControlPointAtCurrentTime( 3 ).x,
					pLayer->m_nActiveParticles, mat ? mat->GetName() : "-", mat ? mat->GetShaderName() : "-" );
				ReportPrecipAttributes( pLayer );
				for ( CParticleCollection *child = pLayer->m_Children.m_pHead; child; child = child->m_pNext )
				{
					mat = child->IsValid() ? child->m_pDef->GetMaterial() : NULL;
					Msg( "[precip-live] frame=%d child=%s active=%d material=%s shader=%s\n", gpGlobals->framecount, child->GetName(),
						child->m_nActiveParticles, mat ? mat->GetName() : "-", mat ? mat->GetShaderName() : "-" );
					ReportPrecipAttributes( child );
					ReportSpray( child, vecEye );
					if ( V_stristr( child->GetName(), "outer_mist" ) || V_stristr( child->GetName(), "impact_04b" ) )
						UpdateMistCover( child, true );
				}
			}
			Impact_Report();
			s_nTested = 0;
			s_nOpCalls = 0;
			s_nCulled = 0;
			s_nSkyTraces = 0;
			s_nRoofTraces = 0;
		}
	}
}
