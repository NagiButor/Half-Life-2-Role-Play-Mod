//========= HL2RPM ============================================================//
//
// Shadow maps of spot lamps kept between frames - see deferred_shadowcache.h.
//
//=============================================================================//

#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_shadowcache.h"
#include "clientleafsystem.h"
#include "c_baseanimating.h"
#include "c_baseanimatingoverlay.h"
#include "model_types.h"
#include "view.h"
#include "view_shared.h"
#include "materialsystem/imaterialvar.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar r_deferred_shadow_cache( "r_deferred_shadow_cache", "1", FCVAR_NONE,
	"HL2RPM: shadow maps of spot lamps are kept while nothing in their cone changes (0 = drawn every frame)" );
static ConVar r_deferred_shadow_cache_debug( "r_deferred_shadow_cache_debug", "0", FCVAR_NONE,
	"HL2RPM: once a second - spot shadows taken from the cache / drawn, and why they were drawn" );
static ConVar r_deferred_shadow_cache_maxage( "r_deferred_shadow_cache_maxage", "0", FCVAR_NONE,
	"HL2RPM: seconds after which a kept spot shadow is drawn again anyway (0 = only when something changes)" );
static ConVar r_deferred_shadow_cache_npc_cycle_dist( "r_deferred_shadow_cache_npc_cycle_dist", "512", FCVAR_ARCHIVE,
	"HL2RPM: beyond this distance from camera (and 0.75x from light), omit idle animation cycle/pose from NPC/player shadow cache hash (origin/angles/sequence still exact)" );
static ConVar r_deferred_shadow_cache_npc_cycle_buckets( "r_deferred_shadow_cache_npc_cycle_buckets", "6", FCVAR_ARCHIVE,
	"HL2RPM: quantization buckets per animation cycle for nearby NPC/player shadow cache hashing (0 = exact)", true, 0.0f, true, 64.0f );
static ConVar r_deferred_shadow_cache_sway_dist( "r_deferred_shadow_cache_sway_dist", "512", FCVAR_ARCHIVE,
	"HL2RPM: distance beyond which $treesway foliage shadow casters stay cached as static inside local lamp shadows", true, 0.0f, true, 4096.0f );
static ConVar r_deferred_shadow_cache_sway_interval( "r_deferred_shadow_cache_sway_interval", "8", FCVAR_ARCHIVE,
	"HL2RPM: frame refresh interval for nearby $treesway foliage inside cached local lamp shadows", true, 1.0f, true, 60.0f );
static ConVar r_deferred_shadow_updates_per_frame( "r_deferred_shadow_updates_per_frame", "2", FCVAR_ARCHIVE,
	"HL2RPM: max amortized static local lamp shadow cache refreshes per frame (first-time fills, moving lights, flashlight, headlights, and active editor lights update immediately)", true, 0.0f, true, 32.0f );
static ConVar r_deferred_shadow_cache_dyn_dist_near( "r_deferred_shadow_cache_dyn_dist_near", "450", FCVAR_ARCHIVE,
	"HL2RPM: distance (u) from camera within which dynamic caster movement refreshes cached static lamp shadows at full rate (60 Hz)", true, 0.0f, true, 4096.0f );
static ConVar r_deferred_shadow_cache_dyn_dist_mid( "r_deferred_shadow_cache_dyn_dist_mid", "900", FCVAR_ARCHIVE,
	"HL2RPM: distance (u) beyond which dynamic-caster-only lamp shadow invalidations drop from mid to far interval", true, 0.0f, true, 8192.0f );
static ConVar r_deferred_shadow_cache_dyn_interval_mid( "r_deferred_shadow_cache_dyn_interval_mid", "3", FCVAR_ARCHIVE,
	"HL2RPM: frame refresh interval for mid-distance (450..900u) dynamic casters inside cached static map lamp shadows", true, 1.0f, true, 30.0f );
static ConVar r_deferred_shadow_cache_dyn_interval_far( "r_deferred_shadow_cache_dyn_interval_far", "6", FCVAR_ARCHIVE,
	"HL2RPM: frame refresh interval for far (>900u) dynamic casters inside cached static map lamp shadows", true, 1.0f, true, 60.0f );

static int ComputeDynCasterRefreshInterval( float flNearestDynCamDist )
{
	const float flNear = r_deferred_shadow_cache_dyn_dist_near.GetFloat();
	const float flMid = Max( r_deferred_shadow_cache_dyn_dist_mid.GetFloat(), flNear );
	if ( flNearestDynCamDist <= flNear )
		return 1;
	if ( flNearestDynCamDist <= flMid )
		return Max( r_deferred_shadow_cache_dyn_interval_mid.GetInt(), 1 );
	return Max( r_deferred_shadow_cache_dyn_interval_far.GetInt(), 1 );
}

// r_deferred_treesway lives in the shader DLL (hl2rpm_pbr.cpp): looked up when first used
static int TreeswayMode()
{
	static ConVarRef r_deferred_treesway( "r_deferred_treesway" );
	return r_deferred_treesway.IsValid() ? r_deferred_treesway.GetInt() : 1;
}

struct ShadowCacheEntry_t
{
	def_light_t *pLight;
	Vector vecPos;
	QAngle angDir;
	float flRadius;
	float flFov;
	int iRes;
	int iExclude;
	unsigned int uStaticCasters;
	unsigned int uDynCasters;
	unsigned int uSettings;
	int iEpoch;
	int iLastUsedFrame;
	int iDrawnFrame;
	int iFirstDirtyFrame;
	int iDeferredFrame;
	float flDrawnTime;
	bool bValid;
	bool bHadLocalPlayer;
};
static ShadowCacheEntry_t s_Entries[ MAX_SHADOW_CACHE_PROJ ];

struct PointShadowFaceState_t
{
	unsigned int uStaticCasters;
	unsigned int uDynCasters;
	unsigned int uSettings;
	int iEpoch;
	float flDrawnTime;
	bool bValid;
};

struct PointShadowCacheEntry_t
{
	def_light_t *pLight;
	Vector vecPos;
	float flRadius;
	int iRes;
	int iExclude;
	int iEpoch;
	int iLastUsedFrame;
	int iDrawnFrame;
	int iFirstDirtyFrame;
	int iDeferredFrame;
	bool bHadLocalPlayer;
	PointShadowFaceState_t faces[ 6 ];
};
static PointShadowCacheEntry_t s_PointEntries[ MAX_SHADOW_CACHE_DP ];
static int s_iEpoch = 1;

static int s_iStaticUpdateBudgetFrame = -1;
static int s_iStaticUpdatesUsed = 0;

// HL2RPM (Phase 6): cap per-frame local-player dynamic shadow bypasses so standing beneath
// overlapping room lights never forces 18 full shadow rasterizations in a single frame.
static int s_iPlayerBypassFrame = -1;
static int s_nPlayerSpotBypassUsed = 0;
static int s_nPlayerPointBypassUsed = 0;

static void ResetPlayerBypassCountersIfNewFrame()
{
	const int iFrame = gpGlobals->framecount;
	if ( s_iPlayerBypassFrame != iFrame )
	{
		s_iPlayerBypassFrame = iFrame;
		s_nPlayerSpotBypassUsed = 0;
		s_nPlayerPointBypassUsed = 0;
	}
}

// Reserve remaining per-frame static shadow update units for entries that have been waiting
// dirty since an earlier frame so high-priority lamps cannot starve lower-ranked ones indefinitely.
static int CountOlderDeferredShadowUnits( int iMyFirstDirtyFrame, const def_light_t *pSelf, int iCap )
{
	const int iCurFrame = gpGlobals->framecount;
	int nUnits = 0;
	for ( int i = 0; i < MAX_SHADOW_CACHE_PROJ; i++ )
	{
		const ShadowCacheEntry_t &o = s_Entries[ i ];
		if ( o.bValid && o.iEpoch == s_iEpoch && o.pLight && o.pLight != pSelf
			&& o.iLastUsedFrame >= iCurFrame - 1 && o.iDeferredFrame >= iCurFrame - 1
			&& o.iFirstDirtyFrame > 0 && o.iFirstDirtyFrame < iMyFirstDirtyFrame )
		{
			nUnits += 1;
			if ( nUnits >= iCap )
				return iCap;
		}
	}
	const int iPointCost = Min( 2, iCap );
	for ( int i = 0; i < MAX_SHADOW_CACHE_DP; i++ )
	{
		const PointShadowCacheEntry_t &o = s_PointEntries[ i ];
		if ( o.iEpoch == s_iEpoch && o.pLight && o.pLight != pSelf
			&& o.iLastUsedFrame >= iCurFrame - 1 && o.iDeferredFrame >= iCurFrame - 1
			&& o.iFirstDirtyFrame > 0 && o.iFirstDirtyFrame < iMyFirstDirtyFrame )
		{
			nUnits += iPointCost;
			if ( nUnits >= iCap )
				return iCap;
		}
	}
	return nUnits;
}

static bool ConsumeStaticShadowUpdateBudget( int iCost, int iMyFirstDirtyFrame, const def_light_t *pSelf )
{
	if ( s_iStaticUpdateBudgetFrame != gpGlobals->framecount )
	{
		s_iStaticUpdateBudgetFrame = gpGlobals->framecount;
		s_iStaticUpdatesUsed = 0;
	}
	const int iCap = r_deferred_shadow_updates_per_frame.GetInt();
	if ( iCap <= 0 || s_iStaticUpdatesUsed >= iCap )
		return false;
	const int nOlderUnits = CountOlderDeferredShadowUnits( iMyFirstDirtyFrame, pSelf, iCap );
	if ( s_iStaticUpdatesUsed + nOlderUnits >= iCap )
		return false;
	s_iStaticUpdatesUsed += Max( iCost, 1 );
	return true;
}

// statistics for r_deferred_shadow_cache_debug
static int s_nStatKept, s_nStatNew, s_nStatLight, s_nStatCasters, s_nStatDynamic, s_nStatSettings, s_nStatAge, s_nStatNoEntry;
static int s_nStatPtKept, s_nStatPtDrawn, s_nStatPtNoEntry;
static float s_flNextStat = 0.0f;

//-----------------------------------------------------------------------------
static inline unsigned int Mix( unsigned int h, unsigned int v )
{
	h ^= v;
	h *= 16777619u;
	return h ^ ( h >> 15 );
}

static inline unsigned int MixFloat( unsigned int h, float f )
{
	unsigned int u;
	memcpy( &u, &f, sizeof( u ) );
	return Mix( h, u );
}

// does the model have swaying materials (the shadow VS moves them every frame: TREESWAY)
static CUtlMap< const model_t *, bool > s_SwayModels( DefLessFunc( const model_t * ) );

static bool ModelSways( const model_t *pModel )
{
	if ( !pModel || modelinfo->GetModelType( pModel ) != mod_studio )
		return false;
	const unsigned short idx = s_SwayModels.Find( pModel );
	if ( idx != s_SwayModels.InvalidIndex() )
		return s_SwayModels[ idx ];

	bool bSways = false;
	const int nMaterials = modelinfo->GetModelMaterialCount( pModel );
	if ( nMaterials > 0 )
	{
		CUtlVector< IMaterial * > materials;
		materials.SetCount( nMaterials );
		modelinfo->GetModelMaterials( pModel, nMaterials, materials.Base() );
		for ( int i = 0; i < nMaterials && !bSways; i++ )
		{
			IMaterial *pMat = materials[ i ];
			if ( !pMat || pMat->IsErrorMaterial() )
				continue;
			bool bFound = false;
			IMaterialVar *pVar = pMat->FindVar( "$treesway", &bFound, false );
			if ( bFound && pVar && pVar->GetIntValue() > 0 )
				bSways = true;
		}
	}
	s_SwayModels.Insert( pModel, bSways );
	return bSways;
}

// what the shadow map would show: the renderables collected for the view and their state.
// bDynamic: something in it moves every frame by itself (ragdolls, swaying trees).
// HL2RPM: NPCs & players hash origin/angles/sequence/overlay-sequence at full precision so walking,
// turning, and animation transitions invalidate immediately, while subtle idle breathing cycles
// and minor pose drift are omitted at distance and coarsely bucketed up close so wide static
// spotlight caches are not busted at 60 Hz by idle characters.
static void CastersSignature( const CClientRenderablesList *pList, const Vector &vecLightPos, float flLightRadius,
	const Frustum_t *pSpotFrustum, const Vector &vecCamPos, int iExcludeEntIndex, unsigned int uLightPhase,
	unsigned int &outStaticHash, unsigned int &outDynHash, float &outNearestDynCamDistSqr, bool &bDynamic, bool &outHasLocalPlayer )
{
	bDynamic = false;
	outHasLocalPlayer = false;
	unsigned int hStatic = 2166136261u;
	unsigned int hDyn = 2166136261u;
	outNearestDynCamDistSqr = FLT_MAX;
	if ( !pList )
	{
		outStaticHash = hStatic;
		outDynHash = hDyn;
		return;
	}
	C_BasePlayer *pLocalPlayer = C_BasePlayer::GetLocalPlayer();
	const bool bSway = TreeswayMode() != 0;
	const float flSwayDist = r_deferred_shadow_cache_sway_dist.GetFloat();
	const float flSwayDistSqr = flSwayDist * flSwayDist;
	const int iSwayInterval = Max( r_deferred_shadow_cache_sway_interval.GetInt(), 1 );
	const unsigned int uSwayTick = (unsigned int)( ( gpGlobals->framecount + (int)( uLightPhase % (unsigned int)iSwayInterval ) ) / iSwayInterval );
	const float flCycleDist = r_deferred_shadow_cache_npc_cycle_dist.GetFloat();
	const float flCamDistSqrMax = ( flCycleDist > 0.0f ) ? ( flCycleDist * flCycleDist ) : 0.0f;
	const float flLightDist = flCycleDist * 0.75f;
	const float flLightDistSqrMax = ( flLightDist > 0.0f ) ? ( flLightDist * flLightDist ) : 0.0f;
	// Within talking distance the spot map resolves individual facial
	// movements, even while sequence/cycle and root transforms stand still.
	// Let the existing light budget schedule distant or off-camera lamps.
	const float closeRange = Min( r_deferred_shadow_cache_dyn_dist_near.GetFloat(), 256.0f );
	const float closeRangeSqr = closeRange * closeRange;
	const float flCycleBuckets = r_deferred_shadow_cache_npc_cycle_buckets.GetFloat();

	for ( int g = 0; g < RENDER_GROUP_COUNT; g++ )
	{
		const int nCount = pList->m_RenderGroupCounts[ g ];
		const CClientRenderablesList::CEntry *pEntries = pList->m_RenderGroups[ g ];
		for ( int i = 0; i < nCount; i++ )
		{
			IClientRenderable *pRenderable = pEntries[ i ].m_pRenderable;
			if ( !pRenderable )
				continue;	// (the place of a leaf in the list)

			IClientUnknown *pUnknown = pRenderable->GetIClientUnknown();
			C_BaseEntity *pEntity = pUnknown ? pUnknown->GetBaseEntity() : NULL;
			if ( iExcludeEntIndex >= 0 && pEntity && pEntity->entindex() == iExcludeEntIndex )
				continue;

			const Vector &vecOrigin = pRenderable->GetRenderOrigin();
			const model_t *pModel = pRenderable->GetModel();
			const bool bSways = bSway && ModelSways( pModel );
			C_BaseAnimating *pAnimating = pEntity ? pEntity->GetBaseAnimating() : NULL;
			const bool bIsPlayer = ( pEntity && pEntity->IsPlayer() );
			const bool bIsLocalPlayer = ( pEntity && pEntity == pLocalPlayer );
			const bool bCharacter = ( pEntity && pEntity->IsNPC() ) || bIsPlayer;
			const bool bIsDynamicCaster = bCharacter || bSways
				|| ( pEntity && pEntity->GetMoveType() == MOVETYPE_VPHYSICS )
				|| ( pAnimating != NULL );
			// Conservatively cull only dynamic casters against light radius and spotlight frustum
			// (immovable static props cannot bust a stationary lamp cache, avoiding per-prop virtual
			// GetRenderBounds() + sqrtf() + 6-plane frustum tests across hundreds of static casters).
			if ( bIsDynamicCaster && ( pSpotFrustum || flLightRadius > 0.0f ) )
			{
				Vector vecMins, vecMaxs;
				pRenderable->GetRenderBounds( vecMins, vecMaxs );
				const float flBoundR = ( vecMaxs - vecMins ).Length() * 0.5f + 4.0f;
				const Vector vecCenter = vecOrigin + ( vecMins + vecMaxs ) * 0.5f;
				const float flMaxR = flLightRadius + flBoundR;
				if ( flLightRadius > 0.0f && vecCenter.DistToSqr( vecLightPos ) > flMaxR * flMaxR )
					continue;
				if ( pSpotFrustum )
				{
					const Vector vecExt( flBoundR, flBoundR, flBoundR );
					if ( R_CullBox( vecCenter - vecExt, vecCenter + vecExt, *pSpotFrustum ) )
						continue;
				}
			}
			if ( bIsLocalPlayer )
				outHasLocalPlayer = true;
			unsigned int &h = bIsDynamicCaster ? hDyn : hStatic;
			const float flCamDistSqr = vecOrigin.DistToSqr( vecCamPos );
			const bool bCanAnimateMove = bCharacter || bSways
				|| ( pEntity && pEntity->GetMoveType() == MOVETYPE_VPHYSICS )
				|| ( pAnimating && ( pAnimating->IsRagdoll() || fabsf( pAnimating->GetPlaybackRate() ) > 1e-3f ) );
			if ( bCanAnimateMove && flCamDistSqr < outNearestDynCamDistSqr )
				outNearestDynCamDistSqr = flCamDistSqr;

			const uint64 uRenderable = (uint64)(uintp)pRenderable;
			h = Mix( h, (unsigned int)( uRenderable ^ ( uRenderable >> 32 ) ) );
			h = Mix( h, (unsigned int)g );
			const QAngle &angles = pRenderable->GetRenderAngles();
			h = MixFloat( h, vecOrigin.x ); h = MixFloat( h, vecOrigin.y ); h = MixFloat( h, vecOrigin.z );
			h = MixFloat( h, angles.x ); h = MixFloat( h, angles.y ); h = MixFloat( h, angles.z );
			const uint64 uModel = (uint64)(uintp)pModel;
			h = Mix( h, (unsigned int)( uModel ^ ( uModel >> 32 ) ) );
			h = Mix( h, (unsigned int)pRenderable->GetFxBlend() );

			if ( bSways )
			{
				// Distance-gate and throttle $treesway invalidation so distant forest sway never nukes static lamp caches at 60 Hz
				if ( flSwayDist > 0.0f && flCamDistSqr <= flSwayDistSqr )
					h = Mix( h, uSwayTick );
			}

			if ( !pEntity )
				continue;
			h = Mix( h, (unsigned int)pEntity->GetEffects() );

			if ( !pAnimating )
				continue;
			if ( pAnimating->IsRagdoll() )
				bDynamic = true;
			if ( bCharacter && !bIsLocalPlayer && flCamDistSqr < closeRangeSqr )
			{
				// Look-at IK, facial flex and procedural bones aren't captured by
				// the cycle buckets below. Never reuse an old head for this frame.
				bDynamic = true;
				continue;
			}
			h = Mix( h, (unsigned int)pAnimating->GetSequence() );
			h = Mix( h, (unsigned int)pAnimating->GetSkin() );
			h = Mix( h, (unsigned int)pAnimating->GetBody() );

			bool bOmitCycle = false;
			bool bQuantizeCycle = false;
			float flActiveBuckets = flCycleBuckets;
			const float flPoseBuckets = bIsPlayer ? 32.0f : 12.0f;
			const float flWeightBuckets = bIsPlayer ? 16.0f : 4.0f;
			if ( bIsPlayer )
			{
				// Keep player shadow animation smooth (avoid 6-pose stop-motion at the player's feet)
				bQuantizeCycle = true;
				flActiveBuckets = 32.0f;
			}
			else if ( bCharacter && flCycleDist >= 0.0f )
			{
				const bool bFarFromCam = flCamDistSqr > flCamDistSqrMax;
				const bool bFarFromLight = vecOrigin.DistToSqr( vecLightPos ) > flLightDistSqrMax;
				if ( flCycleDist == 0.0f || ( bFarFromCam && bFarFromLight ) )
					bOmitCycle = true;
				else if ( flCycleBuckets >= 1.0f )
					bQuantizeCycle = true;
			}
			else if ( !bCharacter )
			{
				// Quantize non-NPC prop_dynamic animation cycles so subtle ambient looping props don't bust caches every frame
				bQuantizeCycle = true;
				flActiveBuckets = 16.0f;
			}

			if ( !bOmitCycle )
			{
				if ( bQuantizeCycle )
					h = Mix( h, (unsigned int)(int)floorf( pAnimating->GetCycle() * flActiveBuckets ) );
				else
					h = MixFloat( h, pAnimating->GetCycle() );

				CStudioHdr *pStudioHdr = pAnimating->GetModelPtr();
				const int nPose = pStudioHdr ? Min( pStudioHdr->GetNumPoseParameters(), (int)MAXSTUDIOPOSEPARAM ) : 0;
				for ( int k = 0; k < nPose; k++ )
				{
					const float flPose = pAnimating->GetPoseParameter( k );
					if ( bQuantizeCycle )
						h = Mix( h, (unsigned int)(int)floorf( flPose * flPoseBuckets + 0.5f ) );
					else
						h = MixFloat( h, flPose );
				}
			}

			// Hash active overlay layers (gestures, upper-body blends on NPCs and players)
			C_BaseAnimatingOverlay *pOverlay = dynamic_cast<C_BaseAnimatingOverlay *>( pAnimating );
			if ( pOverlay )
			{
				const int nOverlays = pOverlay->GetNumAnimOverlays();
				for ( int k = 0; k < nOverlays; k++ )
				{
					const C_AnimationLayer *pLayer = pOverlay->GetAnimOverlay( k );
					if ( !pLayer )
						continue;
					const float flWeight = (float)pLayer->m_flWeight;
					if ( flWeight <= 1e-4f )
						continue;
					h = Mix( h, (unsigned int)k );
					h = Mix( h, (unsigned int)(int)pLayer->m_nSequence );
					h = Mix( h, (unsigned int)pLayer->m_nOrder );
					if ( !bOmitCycle )
					{
						if ( bQuantizeCycle )
						{
							h = Mix( h, (unsigned int)(int)floorf( (float)pLayer->m_flCycle * flActiveBuckets ) );
							h = Mix( h, (unsigned int)(int)floorf( flWeight * flWeightBuckets + 0.5f ) );
						}
						else
						{
							h = MixFloat( h, (float)pLayer->m_flCycle );
							h = MixFloat( h, flWeight );
						}
					}
				}
			}
		}
	}
	outStaticHash = hStatic;
	outDynHash = hDyn;
}

// the settings of the shadow passes that change what a map holds
static unsigned int SettingsSignature()
{
	static int s_iFrame = -1;
	static unsigned int s_uHash = 0;
	if ( s_iFrame == gpGlobals->framecount )
		return s_uHash;
	s_iFrame = gpGlobals->framecount;

	static ConVarRef r_deferred_shadow_proj_slope_bias( "r_deferred_shadow_proj_slope_bias" );
	static ConVarRef r_deferred_shadow_proj_depth_bias( "r_deferred_shadow_proj_depth_bias" );
	static ConVarRef r_deferred_shadow_worldmesh( "r_deferred_shadow_worldmesh" );
	static ConVarRef r_drawstaticprops( "r_drawstaticprops" );
	static ConVarRef r_drawentities( "r_drawentities" );

	unsigned int h = 2166136261u;
	if ( r_deferred_shadow_proj_slope_bias.IsValid() ) h = MixFloat( h, r_deferred_shadow_proj_slope_bias.GetFloat() );
	if ( r_deferred_shadow_proj_depth_bias.IsValid() ) h = MixFloat( h, r_deferred_shadow_proj_depth_bias.GetFloat() );
	if ( r_deferred_shadow_worldmesh.IsValid() ) h = Mix( h, (unsigned int)r_deferred_shadow_worldmesh.GetInt() );
	if ( r_drawstaticprops.IsValid() ) h = Mix( h, (unsigned int)r_drawstaticprops.GetInt() );
	if ( r_drawentities.IsValid() ) h = Mix( h, (unsigned int)r_drawentities.GetInt() );
	h = Mix( h, (unsigned int)TreeswayMode() );
	s_uHash = h;
	return h;
}

static void PrintStats()
{
	if ( !r_deferred_shadow_cache_debug.GetBool() || gpGlobals->realtime < s_flNextStat )
		return;
	s_flNextStat = gpGlobals->realtime + 1.0f;
	int nEntries = 0;
	for ( int i = 0; i < GetNumShadowCacheRT_Proj(); i++ )
	{
		if ( s_Entries[ i ].bValid )
			nEntries++;
	}
	int nPtEntries = 0;
	for ( int i = 0; i < GetNumShadowCacheRT_DP(); i++ )
	{
		if ( s_PointEntries[ i ].pLight != NULL )
			nPtEntries++;
	}
	Msg( "[shadowcache] 1 s: spot kept %d, drawn: new %d, lamp %d, casters %d, dynamic %d, settings %d, age %d; no entry %d (%d/%d) | point faces kept %d, drawn %d, no entry %d (%d/%d)\n",
		s_nStatKept, s_nStatNew, s_nStatLight, s_nStatCasters, s_nStatDynamic, s_nStatSettings, s_nStatAge, s_nStatNoEntry,
		nEntries, GetNumShadowCacheRT_Proj(),
		s_nStatPtKept, s_nStatPtDrawn, s_nStatPtNoEntry, nPtEntries, GetNumShadowCacheRT_DP() );
	s_nStatKept = s_nStatNew = s_nStatLight = s_nStatCasters = s_nStatDynamic = s_nStatSettings = s_nStatAge = s_nStatNoEntry = 0;
	s_nStatPtKept = s_nStatPtDrawn = s_nStatPtNoEntry = 0;
}

//-----------------------------------------------------------------------------
int DeferredShadowCache_Acquire( def_light_t *pLight )
{
	PrintStats();

	const int nEntries = Min( GetNumShadowCacheRT_Proj(), (int)MAX_SHADOW_CACHE_PROJ );
	if ( !r_deferred_shadow_cache.GetBool() || nEntries <= 0 || !pLight )
		return -1;

	const int iFrame = gpGlobals->framecount;
	int iFree = -1;
	int iOldest = INT_MAX;
	for ( int i = 0; i < nEntries; i++ )
	{
		ShadowCacheEntry_t &e = s_Entries[ i ];
		if ( e.pLight == pLight )
		{
			e.iLastUsedFrame = iFrame;
			return i;
		}
		// (an entry used this frame holds the map of another lamp drawn now)
		if ( e.iLastUsedFrame != iFrame && e.iLastUsedFrame < iOldest )
		{
			iOldest = e.iLastUsedFrame;
			iFree = i;
		}
	}
	if ( iFree < 0 )
	{
		s_nStatNoEntry++;
		return -1;
	}

	ShadowCacheEntry_t &e = s_Entries[ iFree ];
	e.pLight = pLight;
	e.bValid = false;
	e.iLastUsedFrame = iFrame;
	e.iFirstDirtyFrame = 0;
	e.iDeferredFrame = -1;
	e.bHadLocalPlayer = false;
	return iFree;
}

ITexture *DeferredShadowCache_GetTexture( int iEntry )
{
	return GetShadowCacheRT_Proj( iEntry );
}

bool DeferredShadowCache_IsFrozenSpotCurrent( int iEntry, const def_light_t *pLight, int iResolution )
{
	if ( !pLight || !pLight->bFreezeDynamicShadow || iEntry < 0 || iEntry >= MAX_SHADOW_CACHE_PROJ )
		return false;
	ShadowCacheEntry_t &e = s_Entries[ iEntry ];
	if ( !e.bValid || e.pLight != pLight || e.iEpoch != s_iEpoch || e.bHadLocalPlayer )
		return false;
	const float flFov = const_cast< def_light_t * >( pLight )->GetFOV();
	if ( e.vecPos != pLight->pos || e.angDir != pLight->ang || e.flRadius != pLight->flRadius
		|| e.flFov != flFov || e.iRes != iResolution
		|| e.iExclude != pLight->iShadowExcludeEntIndex || e.uSettings != SettingsSignature() )
		return false;
	e.iLastUsedFrame = gpGlobals->framecount;
	e.iFirstDirtyFrame = 0;
	e.iDeferredFrame = -1;
	s_nStatKept++;
	return true;
}

bool DeferredShadowCache_IsCurrent( int iEntry, def_light_t *pLight, int iResolution, const CClientRenderablesList *pList, bool bHighPriority )
{
	if ( iEntry < 0 || iEntry >= MAX_SHADOW_CACHE_PROJ )
		return false;
	ShadowCacheEntry_t &e = s_Entries[ iEntry ];

	const unsigned int uSettings = SettingsSignature();
	const float flFov = pLight->GetFOV();
	const float flMaxAge = r_deferred_shadow_cache_maxage.GetFloat();

	const bool bMustDraw = !e.bValid || e.iEpoch != s_iEpoch
		|| e.vecPos != pLight->pos || e.angDir != pLight->ang || e.flRadius != pLight->flRadius || e.flFov != flFov
		|| e.iRes != iResolution || e.iExclude != pLight->iShadowExcludeEntIndex
		|| e.uSettings != uSettings;

	// Overflow cached spot slots (#5..#12) stay frozen on their valid static shadow map (0 ms raster).
	if ( pLight->bFreezeDynamicShadow && !bMustDraw && !e.bHadLocalPlayer )
	{
		e.iFirstDirtyFrame = 0;
		e.iDeferredFrame = -1;
		s_nStatKept++;
		return true;
	}

	bool bDynamic = false;
	bool bHasLocalPlayer = false;
	unsigned int uStaticCasters = 0, uDynCasters = 0;
	float flNearestDynDistSqr = FLT_MAX;
	const Vector vecCamPos = MainViewOrigin();
	const unsigned int uPhase = (unsigned int)( (uintp)pLight >> 6 );
	const Frustum_t *pSpotFrustum = pLight->IsSpot() ? &pLight->GetSpotFrustum() : NULL;
	CastersSignature( pList, pLight->pos, pLight->flRadius, pSpotFrustum, vecCamPos, pLight->iShadowExcludeEntIndex, uPhase,
		uStaticCasters, uDynCasters, flNearestDynDistSqr, bDynamic, bHasLocalPlayer );
	const bool bPlayerLit = bHasLocalPlayer && ( pLight->bPlayerInLightLOS || bHighPriority );
	const bool bPlayerExiting = e.bHadLocalPlayer && !bPlayerLit;
	const bool bTouchesLocalPlayer = ( bPlayerLit && pLight->bAllowPlayerShadowBypass ) || bPlayerExiting;

	if ( pLight->bFreezeDynamicShadow && !bMustDraw && !bPlayerExiting )
	{
		e.iFirstDirtyFrame = 0;
		e.iDeferredFrame = -1;
		s_nStatKept++;
		return true;
	}
	const bool bStaticChanged = ( e.uStaticCasters != uStaticCasters );
	const bool bDynOnlyChanged = !bMustDraw && !bStaticChanged && ( bDynamic || e.uDynCasters != uDynCasters );

	bool bCurrent = false;
	if ( !e.bValid || e.iEpoch != s_iEpoch )
		s_nStatNew++;
	else if ( e.vecPos != pLight->pos || e.angDir != pLight->ang || e.flRadius != pLight->flRadius || e.flFov != flFov
		|| e.iRes != iResolution || e.iExclude != pLight->iShadowExcludeEntIndex )
		s_nStatLight++;
	else if ( e.uSettings != uSettings )
		s_nStatSettings++;
	else if ( bDynOnlyChanged && !bHighPriority && !bTouchesLocalPlayer )
	{
		const float flRefDist = ( flNearestDynDistSqr < FLT_MAX * 0.5f ) ? sqrtf( flNearestDynDistSqr ) : pLight->pos.DistTo( vecCamPos );
		const int iDynInterval = ComputeDynCasterRefreshInterval( flRefDist );
		const int iFrameAge = gpGlobals->framecount - e.iDrawnFrame;
		if ( iDynInterval > 1 && iFrameAge >= 0 && iFrameAge < iDynInterval )
			bCurrent = true;
		else if ( bDynamic )
			s_nStatDynamic++;
		else
			s_nStatCasters++;
	}
	else if ( bDynamic )
		s_nStatDynamic++;
	else if ( bStaticChanged || e.uDynCasters != uDynCasters )
		s_nStatCasters++;
	else if ( flMaxAge > 0.0f && gpGlobals->realtime - e.flDrawnTime > flMaxAge )
		s_nStatAge++;
	else
		bCurrent = true;

	if ( bCurrent )
	{
		e.iFirstDirtyFrame = 0;
		e.iDeferredFrame = -1;
		s_nStatKept++;
		return true;
	}

	// Amortize non-urgent static-lamp refreshes across frames with FIFO/age fairness so no dirty
	// lamp starves indefinitely; only up to 2 nearest LOS-verified player-illuminating (or just-exited)
	// spots bypass deferral per frame, spilling any extra overlapping lamps back into the FIFO budget.
	bool bBypassBudget = false;
	if ( !bMustDraw && !bHighPriority && bTouchesLocalPlayer )
	{
		ResetPlayerBypassCountersIfNewFrame();
		if ( s_nPlayerSpotBypassUsed < 2 )
		{
			s_nPlayerSpotBypassUsed++;
			bBypassBudget = true;
		}
	}
	if ( !bMustDraw && !bHighPriority && !bBypassBudget )
	{
		if ( e.iFirstDirtyFrame <= 0 )
			e.iFirstDirtyFrame = gpGlobals->framecount;
		if ( !ConsumeStaticShadowUpdateBudget( 1, e.iFirstDirtyFrame, pLight ) )
		{
			e.iDeferredFrame = gpGlobals->framecount;
			s_nStatKept++;
			return true;
		}
	}

	// drawn now: remember what it shows
	e.iFirstDirtyFrame = 0;
	e.iDeferredFrame = -1;
	e.bHadLocalPlayer = bPlayerLit;
	e.vecPos = pLight->pos;
	e.angDir = pLight->ang;
	e.flRadius = pLight->flRadius;
	e.flFov = flFov;
	e.iRes = iResolution;
	e.iExclude = pLight->iShadowExcludeEntIndex;
	e.uStaticCasters = uStaticCasters;
	e.uDynCasters = uDynCasters;
	e.uSettings = uSettings;
	e.iEpoch = s_iEpoch;
	e.iDrawnFrame = gpGlobals->framecount;
	e.flDrawnTime = gpGlobals->realtime;
	e.bValid = true;
	return false;
}

int DeferredShadowCache_AcquirePoint( def_light_t *pLight, int iResolution )
{
	PrintStats();

	const int nEntries = Min( GetNumShadowCacheRT_DP(), (int)MAX_SHADOW_CACHE_DP );
	if ( !r_deferred_shadow_cache.GetBool() || nEntries <= 0 || !pLight )
		return -1;

	const int iFrame = gpGlobals->framecount;
	int iMatch = -1;
	int iFree = -1;
	int iOldest = INT_MAX;
	for ( int i = 0; i < nEntries; i++ )
	{
		PointShadowCacheEntry_t &e = s_PointEntries[ i ];
		if ( e.pLight == pLight )
		{
			iMatch = i;
			break;
		}
		if ( e.iLastUsedFrame != iFrame && e.iLastUsedFrame < iOldest )
		{
			iOldest = e.iLastUsedFrame;
			iFree = i;
		}
	}

	int iEntry = iMatch;
	bool bInvalidateFaces = false;
	if ( iEntry < 0 )
	{
		if ( iFree < 0 )
		{
			s_nStatPtNoEntry++;
			return -1;
		}
		iEntry = iFree;
		bInvalidateFaces = true;
	}

	PointShadowCacheEntry_t &e = s_PointEntries[ iEntry ];
	if ( !bInvalidateFaces )
	{
		if ( e.iEpoch != s_iEpoch || e.vecPos != pLight->pos || e.flRadius != pLight->flRadius
			|| e.iRes != iResolution || e.iExclude != pLight->iShadowExcludeEntIndex )
		{
			bInvalidateFaces = true;
		}
	}

	if ( bInvalidateFaces )
	{
		e.pLight = pLight;
		e.vecPos = pLight->pos;
		e.flRadius = pLight->flRadius;
		e.iRes = iResolution;
		e.iExclude = pLight->iShadowExcludeEntIndex;
		e.iEpoch = s_iEpoch;
		e.iFirstDirtyFrame = 0;
		e.iDeferredFrame = -1;
		e.bHadLocalPlayer = false;
		for ( int f = 0; f < 6; f++ )
			e.faces[ f ].bValid = false;
	}

	e.iLastUsedFrame = iFrame;
	return iEntry;
}

ITexture *DeferredShadowCache_GetPointTexture( int iEntry )
{
	return GetShadowCacheRT_DP( iEntry );
}

bool DeferredShadowCache_IsCurrentPointAllFaces( int iEntry, def_light_t *pLight, int iResolution, const CClientRenderablesList *const pLists[6], bool bHighPriority )
{
	if ( iEntry < 0 || iEntry >= MAX_SHADOW_CACHE_DP || !pLight )
		return false;

	PointShadowCacheEntry_t &e = s_PointEntries[ iEntry ];
	const unsigned int uSettings = SettingsSignature();
	const float flMaxAge = r_deferred_shadow_cache_maxage.GetFloat();
	const Vector vecCamPos = MainViewOrigin();

	const bool bLightSame = ( e.pLight == pLight && e.iEpoch == s_iEpoch
		&& e.vecPos == pLight->pos && e.flRadius == pLight->flRadius
		&& e.iRes == iResolution && e.iExclude == pLight->iShadowExcludeEntIndex );

	unsigned int uFaceStatic[ 6 ];
	unsigned int uFaceDyn[ 6 ];
	const unsigned int uPhase = (unsigned int)( (uintp)pLight >> 6 );
	bool bAllCurrent = bLightSame;
	bool bMustDraw = !bLightSame;
	bool bAnyStaticOrAge = !bLightSame;
	float flNearestDynDistSqr = FLT_MAX;
	bool bHasLocalPlayer = false;

	for ( int iFace = 0; iFace < 6; iFace++ )
	{
		bool bDynamic = false;
		bool bFaceHasLocalPlayer = false;
		float flFaceDynDistSqr = FLT_MAX;
		CastersSignature( pLists[ iFace ], pLight->pos, pLight->flRadius, NULL, vecCamPos, pLight->iShadowExcludeEntIndex, uPhase,
			uFaceStatic[ iFace ], uFaceDyn[ iFace ], flFaceDynDistSqr, bDynamic, bFaceHasLocalPlayer );
		if ( bFaceHasLocalPlayer )
			bHasLocalPlayer = true;
		if ( flFaceDynDistSqr < flNearestDynDistSqr )
			flNearestDynDistSqr = flFaceDynDistSqr;

		const PointShadowFaceState_t &f = e.faces[ iFace ];
		if ( !f.bValid || f.iEpoch != s_iEpoch || f.uSettings != uSettings )
		{
			bMustDraw = true;
			bAnyStaticOrAge = true;
			bAllCurrent = false;
		}
		else if ( f.uStaticCasters != uFaceStatic[ iFace ]
			|| ( flMaxAge > 0.0f && gpGlobals->realtime - f.flDrawnTime > flMaxAge ) )
		{
			bAnyStaticOrAge = true;
			bAllCurrent = false;
		}
		else if ( bDynamic || f.uDynCasters != uFaceDyn[ iFace ] )
		{
			bAllCurrent = false;
		}
	}

	const bool bPlayerLit = bHasLocalPlayer && ( pLight->bPlayerInLightLOS || bHighPriority );
	const bool bPlayerExiting = e.bHadLocalPlayer && !bPlayerLit;
	const bool bTouchesLocalPlayer = ( bPlayerLit && pLight->bAllowPlayerShadowBypass ) || bPlayerExiting;

	// Pace dynamic-caster-only 6-face point cube shadows: 2-frame cadence while the local player moves
	// inside an illuminating cube light (still flushing exit frames immediately), distance-throttled otherwise.
	if ( !bAllCurrent && !bMustDraw && !bAnyStaticOrAge && !bHighPriority )
	{
		const int iFrameAge = gpGlobals->framecount - e.iDrawnFrame;
		if ( bTouchesLocalPlayer )
		{
			if ( !bPlayerExiting && iFrameAge >= 0 && iFrameAge < 2 )
				bAllCurrent = true;
		}
		else
		{
			const float flRefDist = ( flNearestDynDistSqr < FLT_MAX * 0.5f ) ? sqrtf( flNearestDynDistSqr ) : pLight->pos.DistTo( vecCamPos );
			const int iDynInterval = ComputeDynCasterRefreshInterval( flRefDist );
			if ( iDynInterval > 1 && iFrameAge >= 0 && iFrameAge < iDynInterval )
				bAllCurrent = true;
		}
	}

	if ( bAllCurrent )
	{
		e.iFirstDirtyFrame = 0;
		e.iDeferredFrame = -1;
		s_nStatPtKept += 6;
		return true;
	}

	// A 6-face point cube shadow atlas is ~6x a spot shadow pass; weight as 2 budget units with FIFO/age fairness.
	// Allow at most 1 nearest LOS-verified player-illuminating (or just-exited) point cube bypass per frame.
	bool bBypassBudget = false;
	if ( !bMustDraw && !bHighPriority && bTouchesLocalPlayer )
	{
		ResetPlayerBypassCountersIfNewFrame();
		if ( s_nPlayerPointBypassUsed < 1 )
		{
			s_nPlayerPointBypassUsed++;
			bBypassBudget = true;
		}
	}
	if ( !bMustDraw && !bHighPriority && !bBypassBudget )
	{
		if ( e.iFirstDirtyFrame <= 0 )
			e.iFirstDirtyFrame = gpGlobals->framecount;
		if ( !ConsumeStaticShadowUpdateBudget( 2, e.iFirstDirtyFrame, pLight ) )
		{
			e.iDeferredFrame = gpGlobals->framecount;
			s_nStatPtKept += 6;
			return true;
		}
	}

	// Any face changed: redraw all 6 faces atomically so the 3x2 NV_DST16 atlas stays coherent
	e.iFirstDirtyFrame = 0;
	e.iDeferredFrame = -1;
	e.bHadLocalPlayer = bPlayerLit;
	s_nStatPtDrawn += 6;
	e.pLight = pLight;
	e.vecPos = pLight->pos;
	e.flRadius = pLight->flRadius;
	e.iRes = iResolution;
	e.iExclude = pLight->iShadowExcludeEntIndex;
	e.iEpoch = s_iEpoch;
	e.iDrawnFrame = gpGlobals->framecount;
	for ( int iFace = 0; iFace < 6; iFace++ )
	{
		PointShadowFaceState_t &f = e.faces[ iFace ];
		f.uStaticCasters = uFaceStatic[ iFace ];
		f.uDynCasters = uFaceDyn[ iFace ];
		f.uSettings = uSettings;
		f.iEpoch = s_iEpoch;
		f.flDrawnTime = gpGlobals->realtime;
		f.bValid = true;
	}
	return false;
}

bool DeferredShadowCache_IsWarm( const def_light_t *pLight )
{
	if ( !pLight || !r_deferred_shadow_cache.GetBool() )
		return true;
	if ( pLight->IsPoint() )
	{
		const int nEntries = Min( GetNumShadowCacheRT_DP(), (int)MAX_SHADOW_CACHE_DP );
		for ( int i = 0; i < nEntries; i++ )
		{
			const PointShadowCacheEntry_t &e = s_PointEntries[ i ];
			if ( e.pLight == pLight && e.iEpoch == s_iEpoch
				&& e.vecPos == pLight->pos && e.flRadius == pLight->flRadius
				&& e.iExclude == pLight->iShadowExcludeEntIndex )
			{
				for ( int f = 0; f < 6; f++ )
				{
					if ( !e.faces[ f ].bValid || e.faces[ f ].iEpoch != s_iEpoch )
						return false;
				}
				return true;
			}
		}
		return false;
	}
	const int nEntries = Min( GetNumShadowCacheRT_Proj(), (int)MAX_SHADOW_CACHE_PROJ );
	for ( int i = 0; i < nEntries; i++ )
	{
		const ShadowCacheEntry_t &e = s_Entries[ i ];
		if ( e.pLight == pLight && e.bValid && e.iEpoch == s_iEpoch
			&& e.vecPos == pLight->pos && e.angDir == pLight->ang
			&& e.flRadius == pLight->flRadius && e.iExclude == pLight->iShadowExcludeEntIndex )
		{
			return true;
		}
	}
	return false;
}

void DeferredShadowCache_OnLightRemoved( def_light_t *pLight )
{
	if ( !pLight )
		return;
	for ( int i = 0; i < MAX_SHADOW_CACHE_PROJ; i++ )
	{
		if ( s_Entries[ i ].pLight == pLight )
		{
			s_Entries[ i ].pLight = NULL;
			s_Entries[ i ].bValid = false;
			s_Entries[ i ].iLastUsedFrame = -1000;
		}
	}
	for ( int i = 0; i < MAX_SHADOW_CACHE_DP; i++ )
	{
		if ( s_PointEntries[ i ].pLight == pLight )
		{
			s_PointEntries[ i ].pLight = NULL;
			s_PointEntries[ i ].iLastUsedFrame = -1000;
			for ( int f = 0; f < 6; f++ )
				s_PointEntries[ i ].faces[ f ].bValid = false;
		}
	}
}

void DeferredShadowCache_InvalidateAll()
{
	s_iEpoch++;
	for ( int i = 0; i < MAX_SHADOW_CACHE_PROJ; i++ )
	{
		s_Entries[ i ].bValid = false;
		s_Entries[ i ].pLight = NULL;
		s_Entries[ i ].iLastUsedFrame = -1000;
	}
	for ( int i = 0; i < MAX_SHADOW_CACHE_DP; i++ )
	{
		s_PointEntries[ i ].pLight = NULL;
		s_PointEntries[ i ].iLastUsedFrame = -1000;
		for ( int f = 0; f < 6; f++ )
			s_PointEntries[ i ].faces[ f ].bValid = false;
	}
	s_SwayModels.RemoveAll();
}
