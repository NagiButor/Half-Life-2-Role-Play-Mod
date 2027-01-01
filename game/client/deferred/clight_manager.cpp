#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/vgui/vgui_deferred.h"
#include "collisionutils.h"

#include "viewrender.h"
#include "view_shared.h"
#include "engine/ivdebugoverlay.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imaterialvar.h"
#include "tier0/fasttimer.h"
#include "tier1/callqueue.h"

#include "deferred/deferred_rt.h"
#include "weather/weather_render.h"
#include "weather/c_weather_system.h"

#include "deferred/deferred_dlight_bridge.h"
#include "deferred/deferred_firelight.h"
#include "deferred/deferred_weaponlight.h"
#include "deferred/deferred_bounce.h"
#include "deferred/deferred_lightreach.h"
#include "deferred/deferred_gi.h"
#include "deferred/deferred_postfx.h"
#include "deferred/deferred_occlusion.h"
#include "deferred/deferred_gpuprof.h"
#include "deferred/deferred_shadowcache.h"
#include "deferred/clight_editor.h"

#include "tier0/memdbgon.h"

// Register before config.cfg is read, including on startup in the main menu.
static ConVar r_weather_sunshafts_overcast_cull( "r_weather_sunshafts_overcast_cull", "1", FCVAR_ARCHIVE,
	"Skip invisible atmospheric sun-shaft raymarch under opaque heavy storm/rain overcast decks" );

ConVar r_deferred_light_visleaf_cull( "r_deferred_light_visleaf_cull", "1", 0, "Cull lamps outside the camera PVS with a short visibility grace period" );
ConVar r_deferred_sun_volumetrics( "r_deferred_sun_volumetrics", "0" );
ConVar r_deferred_sun_volumetrics_intensity( "r_deferred_sun_volumetrics_intensity", "0.06" );
ConVar r_deferred_sun_volumetrics_radius( "r_deferred_sun_volumetrics_radius", "4096" );
ConVar r_deferred_sun_volumetrics_cone( "r_deferred_sun_volumetrics_cone", "3.0" );
ConVar r_deferred_sun_volumetrics_samples( "r_deferred_sun_volumetrics_samples", "8" );
ConVar r_deferred_sun_rays( "r_deferred_sun_rays", "1" );
ConVar r_deferred_sun_rays_intensity( "r_deferred_sun_rays_intensity", "0.25" );
ConVar r_deferred_sun_rays_radius( "r_deferred_sun_rays_radius", "0.85" );
ConVar r_deferred_volumetrics_blur( "r_deferred_volumetrics_blur", "1" );
static ConVar r_deferred_light_scissor( "r_deferred_light_scissor", "1", FCVAR_ARCHIVE,
	"HL2RPM: enable conservative 2D hardware scissor rects for local point & spot lights" );

static void SetDeferredSkyStencil( IMatRenderContext *pRC, bool bEnable )
{
	if ( bEnable )
	{
		pRC->SetStencilEnable( true );
		pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
		pRC->SetStencilReferenceValue( 1 );
		pRC->SetStencilTestMask( 0x01 );
		pRC->SetStencilWriteMask( 0x00 );
	}
	else
	{
		pRC->SetStencilEnable( false );
	}
}

// Conservative screen-space scissor rect [outX0, outY0, outX1, outY1) for a world-space AABB.
// Returns false if any corner crosses/lies behind the near plane (fallback: full viewport).
static bool ComputeAABBScissorRect( const CViewSetup &view, const VMatrix &matWorldToProj,
	const Vector &vecMins, const Vector &vecMaxs,
	int &outX0, int &outY0, int &outX1, int &outY1 )
{
	const float flNearGuard = Max( view.zNear, 0.5f ) + 0.5f;
	float minNdcX = 1.0f, maxNdcX = -1.0f;
	float minNdcY = 1.0f, maxNdcY = -1.0f;

	for ( int c = 0; c < 8; c++ )
	{
		const float px = ( c & 1 ) ? vecMaxs.x : vecMins.x;
		const float py = ( c & 2 ) ? vecMaxs.y : vecMins.y;
		const float pz = ( c & 4 ) ? vecMaxs.z : vecMins.z;

		const float clipW = matWorldToProj[3][0] * px + matWorldToProj[3][1] * py + matWorldToProj[3][2] * pz + matWorldToProj[3][3];
		if ( clipW <= flNearGuard )
			return false;

		const float invW = 1.0f / clipW;
		const float ndcX = ( matWorldToProj[0][0] * px + matWorldToProj[0][1] * py + matWorldToProj[0][2] * pz + matWorldToProj[0][3] ) * invW;
		const float ndcY = ( matWorldToProj[1][0] * px + matWorldToProj[1][1] * py + matWorldToProj[1][2] * pz + matWorldToProj[1][3] ) * invW;

		minNdcX = Min( minNdcX, ndcX );
		maxNdcX = Max( maxNdcX, ndcX );
		minNdcY = Min( minNdcY, ndcY );
		maxNdcY = Max( maxNdcY, ndcY );
	}

	const int pad = 4;
	const int x0 = Clamp( view.x + (int)floorf( ( minNdcX * 0.5f + 0.5f ) * view.width ) - pad, view.x, view.x + view.width );
	const int x1 = Clamp( view.x + (int)ceilf( ( maxNdcX * 0.5f + 0.5f ) * view.width ) + pad, view.x, view.x + view.width );
	const int y0 = Clamp( view.y + (int)floorf( ( -maxNdcY * 0.5f + 0.5f ) * view.height ) - pad, view.y, view.y + view.height );
	const int y1 = Clamp( view.y + (int)ceilf( ( -minNdcY * 0.5f + 0.5f ) * view.height ) + pad, view.y, view.y + view.height );

	if ( x1 <= x0 || y1 <= y0 )
		return false;

	outX0 = x0; outY0 = y0; outX1 = x1; outY1 = y1;
	return true;
}

// Tighter conservative screen-space scissor rect: for spotlights (<165 deg FOV), projects the
// exact 5-vertex cone-enclosing pyramid and intersects with the AABB rect (cuts diagonal-cone rect area 4-8x).
static bool ComputeLightScissorRect( const CViewSetup &view, const VMatrix &matWorldToProj,
	const Vector &vecMins, const Vector &vecMaxs,
	bool bSpot, const Vector &vecPos, const QAngle &ang, float flRadius, float flFOV,
	int &outX0, int &outY0, int &outX1, int &outY1 )
{
	int ax0 = 0, ay0 = 0, ax1 = 0, ay1 = 0;
	const bool bHaveAABB = ComputeAABBScissorRect( view, matWorldToProj, vecMins, vecMaxs, ax0, ay0, ax1, ay1 );
	if ( !bSpot || flFOV >= 165.0f )
	{
		if ( !bHaveAABB )
			return false;
		outX0 = ax0; outY0 = ay0; outX1 = ax1; outY1 = ay1;
		return true;
	}

	Vector vecFwd, vecRight, vecUp;
	AngleVectors( ang, &vecFwd, &vecRight, &vecUp );
	const float flR = Max( flRadius, 1.0f );
	const float flHalf = flR * tanf( DEG2RAD( flFOV * 0.5f ) ) * 1.06f;
	const Vector vecBase = vecPos + vecFwd * flR;
	const Vector vecR = vecRight * flHalf;
	const Vector vecU = vecUp * flHalf;

	Vector pts[ 5 ];
	pts[ 0 ] = vecPos;
	pts[ 1 ] = vecBase - vecR - vecU;
	pts[ 2 ] = vecBase + vecR - vecU;
	pts[ 3 ] = vecBase + vecR + vecU;
	pts[ 4 ] = vecBase - vecR + vecU;

	const float flNearGuard = Max( view.zNear, 0.5f ) + 0.5f;
	float minNdcX = 1.0f, maxNdcX = -1.0f;
	float minNdcY = 1.0f, maxNdcY = -1.0f;
	for ( int c = 0; c < 5; c++ )
	{
		const float px = pts[ c ].x, py = pts[ c ].y, pz = pts[ c ].z;
		const float clipW = matWorldToProj[3][0] * px + matWorldToProj[3][1] * py + matWorldToProj[3][2] * pz + matWorldToProj[3][3];
		if ( clipW <= flNearGuard )
		{
			if ( !bHaveAABB )
				return false;
			outX0 = ax0; outY0 = ay0; outX1 = ax1; outY1 = ay1;
			return true;
		}
		const float invW = 1.0f / clipW;
		const float ndcX = ( matWorldToProj[0][0] * px + matWorldToProj[0][1] * py + matWorldToProj[0][2] * pz + matWorldToProj[0][3] ) * invW;
		const float ndcY = ( matWorldToProj[1][0] * px + matWorldToProj[1][1] * py + matWorldToProj[1][2] * pz + matWorldToProj[1][3] ) * invW;
		minNdcX = Min( minNdcX, ndcX );
		maxNdcX = Max( maxNdcX, ndcX );
		minNdcY = Min( minNdcY, ndcY );
		maxNdcY = Max( maxNdcY, ndcY );
	}

	const int pad = 4;
	int px0 = Clamp( view.x + (int)floorf( ( minNdcX * 0.5f + 0.5f ) * view.width ) - pad, view.x, view.x + view.width );
	int px1 = Clamp( view.x + (int)ceilf( ( maxNdcX * 0.5f + 0.5f ) * view.width ) + pad, view.x, view.x + view.width );
	int py0 = Clamp( view.y + (int)floorf( ( -maxNdcY * 0.5f + 0.5f ) * view.height ) - pad, view.y, view.y + view.height );
	int py1 = Clamp( view.y + (int)ceilf( ( -minNdcY * 0.5f + 0.5f ) * view.height ) + pad, view.y, view.y + view.height );
	if ( bHaveAABB )
	{
		px0 = Max( px0, ax0 );
		py0 = Max( py0, ay0 );
		px1 = Min( px1, ax1 );
		py1 = Min( py1, ay1 );
	}
	if ( px1 <= px0 || py1 <= py0 )
	{
		outX0 = view.x; outY0 = view.y; outX1 = view.x; outY1 = view.y;
		return true;
	}
	outX0 = px0; outY0 = py0; outX1 = px1; outY1 = py1;
	return true;
}

// HL2RPM: a point light without a shadow lights everything inside its radius, through walls
// too. Most lamps converted from the classic lights have none (a shadow for every lamp of
// demo_map cost too much), so the nearest few get one while the camera is within their
// shadow distance (their shadows are rendered every frame anyway, nothing to invalidate).
static ConVar r_deferred_light_shadow_budget( "r_deferred_light_shadow_budget", "8", 0,
	"The nearest N point lights without shadows get one while the camera is within their shadow distance (clamped against r_deferred_max_active_point_shadows); 0 = off" );
static ConVar r_deferred_light_shadow_budget_fadetime( "r_deferred_light_shadow_budget_fadetime", "0.5", 0,
	"Seconds a budget shadow takes to fade in / out" );
static ConVar r_deferred_light_shadow_budget_minradius( "r_deferred_light_shadow_budget_minradius", "64", 0,
	"Smaller point lights never get a budget shadow" );
static ConVar r_deferred_light_occlusion_cull( "r_deferred_light_occlusion_cull", "0", 0,
	"Use coarse CPU software wall occlusion buffer to cull local lights (0 = off, relies on BSP PVS + frustum so lights behind pillars/doorframes never pop)" );
static ConVar r_deferred_max_active_lights( "r_deferred_max_active_lights", "64", 0,
	"Maximum non-pinned visible local deferred lights shaded per frame (0 = unlimited; sorted by screen importance with hysteresis)", true, 0.0f, true, 256.0f );
static ConVar r_deferred_max_active_spot_shadows( "r_deferred_max_active_spot_shadows", "12", 0,
	"Maximum dynamically-updated shadowed spot lights per frame (0 = pinned only; additional cached warm spots up to r_deferred_max_cached_spot_shadows stay lit frozen on their static shadow map)", true, 0.0f, true, 32.0f );
static ConVar r_deferred_max_cached_spot_shadows( "r_deferred_max_cached_spot_shadows", "24", 0,
	"Maximum total lit shadowed spot lights per frame including frozen cached overflow slots (clamped against the spot cache pool)", true, 0.0f, true, 24.0f );
static ConVar r_deferred_max_active_point_shadows( "r_deferred_max_active_point_shadows", "8", 0,
	"Maximum visible dynamically-updated shadowed point lights per frame (0 = pinned only; additional cached points stay lit frozen on their cache slot)", true, 0.0f, true, 16.0f );
static ConVar r_deferred_shadow_cold_spot_per_frame( "r_deferred_shadow_cold_spot_per_frame", "0", 0,
	"Max cold (uncached first-time) non-pinned spot shadow fills per frame after move/teleport (0 = unlimited)", true, 0.0f, true, 16.0f );
static ConVar r_deferred_shadow_cold_point_per_frame( "r_deferred_shadow_cold_point_per_frame", "0", 0,
	"Max cold (uncached first-time) non-pinned 6-face point shadow fills per frame after move/teleport (0 = unlimited)", true, 0.0f, true, 8.0f );
static ConVar r_deferred_shadow_cap_fadetime( "r_deferred_shadow_cap_fadetime", "0.45", 0,
	"Seconds for local shadow cap transitions to fade smoothly in/out", true, 0.0f, true, 2.0f );
static ConVar r_deferred_light_cap_fadetime( "r_deferred_light_cap_fadetime", "0.25", 0,
	"Seconds for non-pinned local lights to fade smoothly in/out across r_deferred_max_active_lights", true, 0.0f, true, 2.0f );
static ConVar r_deferred_shadow_dist_lod1( "r_deferred_shadow_dist_lod1", "800", FCVAR_ARCHIVE,
	"Distance (u) beyond which non-pinned, non-cookied spot shadows drop to half viewport resolution (+/-50u hysteresis; 0 = off)", true, 0.0f, true, 8192.0f );
static ConVar r_deferred_shadow_dist_lod2( "r_deferred_shadow_dist_lod2", "1600", FCVAR_ARCHIVE,
	"Distance (u) beyond which non-pinned, non-cookied spot shadows drop to quarter viewport resolution (+/-50u hysteresis; 0 = off)", true, 0.0f, true, 16384.0f );
static ConVar r_deferred_light_eff_radius_thresh( "r_deferred_light_eff_radius_thresh", "0.006", FCVAR_ARCHIVE,
	"Linear peak-intensity cutoff used to tighten overkill BSP inverse-square world light radii (0 = authored radius)", true, 0.0f, true, 0.05f );

extern ConVar r_csm_quality;

static ConVarRef r_deferred_shadow_dither_strength( "r_deferred_shadow_dither_strength" );

static CLightingManager __g_lightingMan;

CLightingManager* GetLightingManager()
{
	return &__g_lightingMan;
}

static void LightingResourceRelease()
{
	GetLightingManager()->OnMaterialReload();
}

CLightingManager::CLightingManager() : BaseClass( "LightingManagerSystem" )
{
#if DEBUG
	m_bVolatileLists = false;
#endif

	m_bDrawWorldLights = true;

	MatrixSetIdentity( m_matScreenToWorld );

	m_vecViewOrigin.Init();
	m_vecForward.Init();
	m_flzNear          = 0;
	m_bDrawVolumetrics = false;
	m_iShadowBudgetFrame = -1;
	m_pfnLightDestroyed = NULL;
	m_pSunVolumetricLight = NULL;
#if DEFCFG_USE_SSE
	m_pSortDataX4     = NULL;
	m_SortBufferDataSize = 0;
	m_uiSortDataCount = 0;
	m_bSortDataNeedsRealloc = false;
#endif
}

CLightingManager::~CLightingManager() {}

bool CLightingManager::Init()
{
	materials->AddReleaseFunc( LightingResourceRelease );
	return true;
}

void CLightingManager::Shutdown()
{
	Assert( m_hDeferredLights.Count() == 0 );
	materials->RemoveReleaseFunc( LightingResourceRelease );

	delete m_pSunVolumetricLight;
	m_pSunVolumetricLight = NULL;

#if DEFCFG_USE_SSE
	if ( m_pSortDataX4 != NULL )
	{
		MemAlloc_FreeAligned( m_pSortDataX4 );
		m_pSortDataX4 = NULL;
	}
#endif
}

void CLightingManager::LevelInitPostEntity() {}

void CLightingManager::LevelShutdownPostEntity()
{
	// HL2RPM: mirrored engine dynamic lights and the bounce lights belong to the level
	DeferredDLights_Clear();
	DeferredFireLights_Clear();
	DeferredWeaponLights_Clear();
	DeferredBounce_Clear();
	DeferredGI_Reset();
	DeferredPostFX_Reset();

	m_hRenderLights.Purge();

	for ( int i = 0; i < LSORT_COUNT; i++ )
		m_hPreSortedLights[i].Purge();

	delete m_pSunVolumetricLight;
	m_pSunVolumetricLight = NULL;
}

void CLightingManager::Update( float ft ) {}

void CLightingManager::SetRenderWorldLights( bool bRender )
{
	m_bDrawWorldLights = bRender;
}

void CLightingManager::GetAllDeferredLights( CUtlVector< def_light_t* > &outLights ) const
{
	outLights.Purge();
	outLights.AddVectorToTail( m_hDeferredLights );
}

bool CLightingManager::IsTempLight( const def_light_t *l ) const
{
	for ( int i = 0; i < m_hDeferredTempLights.Count(); i++ )
	{
		if ( m_hDeferredTempLights[i] == l )
			return true;
	}
	return false;
}

void CLightingManager::SetRenderConstants( const VMatrix&    ScreenToWorld,
                                           const CViewSetup& setup )
{
	m_matScreenToWorld = ScreenToWorld;

	m_vecViewOrigin = setup.origin;
	AngleVectors( setup.angles, &m_vecForward );

	m_flzNear = setup.zNear;
}

void CLightingManager::LightSetup( const CViewSetup& setup )
{
	// HL2RPM: muzzle flashes, explosions, fires, flares... (engine dlights / elights)
	DeferredDLights_Update( setup.origin );
	// HL2RPM: the fires (particle systems of fire, env_fire, burning things) and explosions
	DeferredFireLights_Update( setup.origin );
	// HL2RPM: glowing weapons, projectiles, and emissive items
	DeferredWeaponLights_Update( setup.origin );
	// HL2RPM: the light the lamps' surfaces throw back into the room
	DeferredBounce_Update( setup.origin );

	// Remove lights that have run out of time
	UpdateTemplights( gpGlobals->frametime );

	PrepareLights();

#if DEBUG
	m_bVolatileLists = true;
#endif

	UpdateShadowBudget( setup.origin );

	CullLights();

	// HL2RPM: the reach maps of the point lights (no light through walls; the leaves they are culled by)
	DeferredLightReach_Update( setup.origin, m_hDeferredLights );

	// SortLights() iterates m_hRenderLights directly in scalar; skip dead SIMD BuildLightSortDataBuffer() packing
	SortLights();

	if ( r_deferred_light_stats.GetInt() >= 2 )
	{
		DebugLights_Draw_Boundingboxes();
	}
}

void CLightingManager::LightTearDown()
{
	DoSceneDebug();

	ClearTmpLists();

#if DEBUG
	m_bVolatileLists = false;
#endif
}

void CLightingManager::OnCookieStringReceived( const char* pszString, const int& index )
{
	ITexture* pTexCookie = materials->FindTexture( pszString, TEXTURE_GROUP_OTHER );

	if ( IsErrorTexture( pTexCookie ) )
		return;
}

void CLightingManager::OnMaterialReload()
{
	FOR_EACH_VEC_FAST( def_light_t*, m_hDeferredLights, l )
	{
		l->ClearCookie();

		l->MakeDirtyAll();
	}
	FOR_EACH_VEC_FAST_END
}

void CLightingManager::AddLight( def_light_t* l )
{
	if ( !l || m_hDeferredLights.HasElement( l ) )
		return;

	m_hDeferredLights.AddToTail( l );

#if DEFCFG_USE_SSE
	m_bSortDataNeedsRealloc = true;
#endif
}

bool CLightingManager::RemoveLight( def_light_t* l )
{
#if DEBUG
	AssertMsg( m_bVolatileLists == false, "You MUST NOT remove lights while rendering." );
#endif

	DeferredShadowCache_OnLightRemoved( l );
	DeferredLightReach_OnLightRemoved( l );

#if DEFCFG_USE_SSE
	const bool bSuccess = m_hDeferredLights.FindAndRemove( l );
	//if ( bSuccess )
	//	m_bSortDataNeedsRealloc = true;
	return bSuccess;
#else
	return m_hDeferredLights.FindAndRemove( l );
#endif
}

void CLightingManager::SetLightDestroyedCallback( DefLightDestroyedFn pfn )
{
	m_pfnLightDestroyed = pfn;
}

void CLightingManager::NotifyLightDestroyed( def_light_t* l )
{
	if ( !l )
		return;
	if ( GetLightingEditor() )
		GetLightingEditor()->OnExternalLightDestroyed( l );
	if ( m_pfnLightDestroyed )
		m_pfnLightDestroyed( l );
}

bool CLightingManager::IsLightRendered( def_light_t* l ) const
{
#if DEBUG
	AssertMsg( m_bVolatileLists, "Only works correctly during rendering." );
#endif

	return m_hRenderLights.HasElement( l );
}

int CLightingManager::CountTempLights() const
{
	return m_hDeferredTempLights.Count();
}

void CLightingManager::AddTempLight( def_light_temp_t* l )
{
	if ( l && l->flInitialRadius <= 0.0f )
		l->flInitialRadius = l->flRadius;
	m_hDeferredTempLights.AddToTail( l );
	AddLight( l );
}

void CLightingManager::UpdateTemplights( float deltaTime )
{
	for ( int i = m_hDeferredTempLights.Count() - 1; i >= 0; i-- )
	{
		def_light_temp_t* light = m_hDeferredTempLights[i];
		if ( light->fEndLifeTime < gpGlobals->curtime )
		{
			RemoveLight( light );
			m_hDeferredTempLights.Remove( i );
			delete light;
		}
		else if ( light->fDecay != 0.0f )
		{
			const float flStep = light->flInitialRadius > 0.0f ? ( light->flInitialRadius * light->fDecay ) : light->fDecay;
			light->flRadius = Max( 0.0f, light->flRadius - deltaTime * flStep );
			if ( light->IsPoint() )
				light->UpdatePointTransformFast();
			else
				light->MakeDirtyXForms();
		}
	}
}

#if DEFCFG_USE_SSE
void CLightingManager::AllocateSortDataBuffer()
{
	const int count = m_hDeferredLights.Count();
	if ( count == 0 )
		return;

	const int iSortBufferDataSize = count % 4 == 0
		                                ? count / 4
		                                : ( ( count - ( count % 4 ) ) / 4 ) + 1;

	if ( m_SortBufferDataSize >= iSortBufferDataSize )
		return;

	m_SortBufferDataSize = iSortBufferDataSize;
	m_pSortDataX4        = reinterpret_cast<def_light_presortdatax4_t*>(
		MemAlloc_ReallocAligned( m_pSortDataX4, iSortBufferDataSize * sizeof( def_light_presortdatax4_t ),
		                         sizeof( fltx4 ) * 4 ) );
}

void CLightingManager::BuildLightSortDataBuffer()
{
	const int iPartiallyFullSortDataElementCount = m_hRenderLights.Count() % 4;
	m_uiSortDataCount                            = ( m_hRenderLights.Count() - iPartiallyFullSortDataElementCount ) / 4;

	for ( uint i = 0, baseLightIdx = 0; i < m_uiSortDataCount; i++, baseLightIdx += 4 )
	{
		def_light_presortdatax4_t& sortData = m_pSortDataX4[i];

		sortData.count = 4;

		def_light_t* lights[4] =
		{
			m_hRenderLights[baseLightIdx],
			m_hRenderLights[baseLightIdx + 1],
			m_hRenderLights[baseLightIdx + 2],
			m_hRenderLights[baseLightIdx + 3]
		};

		sortData.lights[0] = lights[0];
		sortData.lights[1] = lights[1];
		sortData.lights[2] = lights[2];
		sortData.lights[3] = lights[3];

		float boundsMinX[4] =
		{
			lights[0]->bounds_min_naive.x,
			lights[1]->bounds_min_naive.x,
			lights[2]->bounds_min_naive.x,
			lights[3]->bounds_min_naive.x
		};
		sortData.bounds_min_naive[0] = LoadUnalignedSIMD( boundsMinX );

		float boundsMinY[4] =
		{
			lights[0]->bounds_min_naive.y,
			lights[1]->bounds_min_naive.y,
			lights[2]->bounds_min_naive.y,
			lights[3]->bounds_min_naive.y
		};
		sortData.bounds_min_naive[1] = LoadUnalignedSIMD( boundsMinY );

		float boundsMinZ[4] =
		{
			lights[0]->bounds_min_naive.z,
			lights[1]->bounds_min_naive.z,
			lights[2]->bounds_min_naive.z,
			lights[3]->bounds_min_naive.z
		};
		sortData.bounds_min_naive[2] = LoadUnalignedSIMD( boundsMinZ );

		float boundsMaxX[4] =
		{
			lights[0]->bounds_max_naive.x,
			lights[1]->bounds_max_naive.x,
			lights[2]->bounds_max_naive.x,
			lights[3]->bounds_max_naive.x
		};
		sortData.bounds_max_naive[0] = LoadUnalignedSIMD( boundsMaxX );

		float boundsMaxY[4] =
		{
			lights[0]->bounds_max_naive.y,
			lights[1]->bounds_max_naive.y,
			lights[2]->bounds_max_naive.y,
			lights[3]->bounds_max_naive.y
		};
		sortData.bounds_max_naive[1] = LoadUnalignedSIMD( boundsMaxY );

		float boundsMaxZ[4] =
		{
			lights[0]->bounds_max_naive.z,
			lights[1]->bounds_max_naive.z,
			lights[2]->bounds_max_naive.z,
			lights[3]->bounds_max_naive.z
		};
		sortData.bounds_max_naive[2] = LoadUnalignedSIMD( boundsMaxZ );

		int hasShadowX4[4] =
		{
			lights[0]->HasShadow() ? 1 : 0,
			lights[1]->HasShadow() ? 1 : 0,
			lights[2]->HasShadow() ? 1 : 0,
			lights[3]->HasShadow() ? 1 : 0
		};
		sortData.hasShadow = LoadUnalignedIntSIMD( hasShadowX4 );

		int hasVolumetricsX4[4] =
		{
			lights[0]->HasVolumetrics() ? 1 : 0,
			lights[1]->HasVolumetrics() ? 1 : 0,
			lights[2]->HasVolumetrics() ? 1 : 0,
			lights[3]->HasVolumetrics() ? 1 : 0
		};
		sortData.hasVolumetrics = LoadUnalignedIntSIMD( hasVolumetricsX4 );
	}

	if ( iPartiallyFullSortDataElementCount != 0 )
	{
		def_light_presortdatax4_t& sortData = m_pSortDataX4[m_uiSortDataCount];

		sortData.count = iPartiallyFullSortDataElementCount;

		float boundsMinX[4]       = { 0 };
		float boundsMinY[4]       = { 0 };
		float boundsMinZ[4]       = { 0 };
		float boundsMaxX[4]       = { 0 };
		float boundsMaxY[4]       = { 0 };
		float boundsMaxZ[4]       = { 0 };
		int   hasShadowX4[4]      = { 0 };
		int   hasVolumetricsX4[4] = { 0 };

		int iBaseLightIndex = m_uiSortDataCount * 4;

		for ( int i = 0; i < iPartiallyFullSortDataElementCount; i++ )
		{
			def_light_t* l = m_hRenderLights[iBaseLightIndex + i];

			sortData.lights[i] = l;

			boundsMinX[i] = l->bounds_min_naive.x;
			boundsMinY[i] = l->bounds_min_naive.y;
			boundsMinZ[i] = l->bounds_min_naive.z;

			boundsMaxX[i] = l->bounds_max_naive.x;
			boundsMaxY[i] = l->bounds_max_naive.y;
			boundsMaxZ[i] = l->bounds_max_naive.z;

			hasShadowX4[i] = l->HasShadow() ? 1 : 0;

			hasVolumetricsX4[i] = l->HasVolumetrics() ? 1 : 0;
		}

		sortData.bounds_min_naive[0] = LoadUnalignedSIMD( boundsMinX );
		sortData.bounds_min_naive[1] = LoadUnalignedSIMD( boundsMinY );
		sortData.bounds_min_naive[2] = LoadUnalignedSIMD( boundsMinZ );

		sortData.bounds_max_naive[0] = LoadUnalignedSIMD( boundsMaxX );
		sortData.bounds_max_naive[1] = LoadUnalignedSIMD( boundsMaxY );
		sortData.bounds_max_naive[2] = LoadUnalignedSIMD( boundsMaxZ );

		sortData.hasShadow = LoadUnalignedIntSIMD( hasShadowX4 );

		sortData.hasVolumetrics = LoadUnalignedIntSIMD( hasVolumetricsX4 );

		m_uiSortDataCount++;
	}
}
#endif

void CLightingManager::ClearTmpLists()
{
	m_hRenderLights.RemoveAll();

	for ( int i = 0; i < LSORT_COUNT; i++ )
		m_hPreSortedLights[i].RemoveAll();
}

void CLightingManager::PrepareLights()
{
	const bool bEditorActive = ( GetLightingEditor() && GetLightingEditor()->IsEditorActive() );
	const float flEffThresh = r_deferred_light_eff_radius_thresh.GetFloat();

	FOR_EACH_VEC_FAST( def_light_t*, m_hDeferredLights, l )
	{
		l->UpdateCookieTexture();

		// Tighten overkill BSP-converted inverse-square light radii (e.g. rad=4096 dropping below 0.006 linear by ~1600u)
		// matching common_lighting_fxc.h DeferredLightFalloff() with a 1.12x smooth-window guard; reversible for editor sessions.
		if ( l->bWorldLight && l->flFalloffPower < 0.0f )
		{
			if ( !l->bRadiusClamped || l->IsDirtyXForms() )
			{
				l->flAuthoredRadius = l->flRadius;
				l->bRadiusClamped = false;
			}
			const bool bSkipClamp = bEditorActive || l->bEditorLocked || flEffThresh <= 1e-5f || l->flAuthoredRadius <= 256.0f;
			if ( bSkipClamp )
			{
				if ( l->bRadiusClamped )
				{
					l->flRadius = l->flAuthoredRadius;
					l->bRadiusClamped = false;
					l->MakeDirtyXForms();
					l->MakeDirtyRenderMesh();
				}
			}
			else
			{
				const float flDiffPeak = Max( l->col_diffuse.x, Max( l->col_diffuse.y, l->col_diffuse.z ) );
				const float flAmbPeak = Max( l->col_ambient.x, Max( l->col_ambient.y, l->col_ambient.z ) );
				const float flPeak = Max( flDiffPeak, flAmbPeak );
				const float flK = Max( -l->flFalloffPower, 576.0f );
				const float flRawR = sqrtf( Max( 0.0f, flPeak * ( flK + 10000.0f ) / flEffThresh - flK ) );
				const float flMinR = Min( 256.0f, l->flAuthoredRadius );
				const float flTargetR = Clamp( ceilf( ( flRawR * 1.12f ) / 32.0f ) * 32.0f, flMinR, l->flAuthoredRadius );
				if ( flTargetR < l->flAuthoredRadius * 0.90f && fabsf( l->flRadius - flTargetR ) > 32.0f )
				{
					l->flRadius = flTargetR;
					l->bRadiusClamped = true;
					l->MakeDirtyXForms();
					l->MakeDirtyRenderMesh();
				}
				else if ( l->bRadiusClamped && flTargetR >= l->flAuthoredRadius * 0.95f )
				{
					l->flRadius = l->flAuthoredRadius;
					l->bRadiusClamped = false;
					l->MakeDirtyXForms();
					l->MakeDirtyRenderMesh();
				}
			}
		}

		if ( !l->IsDirty() )
		{
			continue;
		}

		if ( l->IsDirtyXForms() )
		{
			if ( l->IsSpot() )
				l->UpdateMatrix();

			l->UpdateXForms();
		}

		if ( l->IsDirtyRenderMesh() )
		{
			l->UpdateRenderMesh();
			l->UpdateVolumetrics();
		}

		l->UnDirtyAll();
	}
	FOR_EACH_VEC_FAST_END
}

static ConVar r_deferred_light_dark_cull( "r_deferred_light_dark_cull", "0.035", 0,
	"Lights dimmer than this (brightest color channel) are not drawn and cast no shadows (0 = draw all)", true, 0.0f, true, 1.0f );

static inline bool IsLightDark( const def_light_t *l )
{
	const float flDark = r_deferred_light_dark_cull.GetFloat();
	return l->col_diffuse.x < flDark && l->col_diffuse.y < flDark && l->col_diffuse.z < flDark
		&& l->col_ambient.x < flDark && l->col_ambient.y < flDark && l->col_ambient.z < flDark;
}

// HL2RPM: BSP-converted lights used to inherit very short shadow/visibility cutoffs
// (e.g. shadow_dist = 0.83 * rad = 250..450u), causing room lamps to drop shadows and morph into
// unshadowed "budget" lights or vanish completely just a few meters away. Enforce generous floors
// so lights remain consistent across full rooms and hallways.
static inline void GetEffectiveLightDistances( const def_light_t *l, float &flVisDist, float &flVisRange,
	float &flShadowDist, float &flShadowRange )
{
	flVisDist = Max( (float)l->iVisible_Dist, Max( 3072.0f, l->flRadius * 4.0f ) );
	flVisRange = Max( (float)l->iVisible_Range, 768.0f );
	flShadowDist = Max( (float)l->iShadow_Dist, Max( 1536.0f, l->flRadius * 2.0f ) );
	flShadowRange = Max( (float)l->iShadow_Range, 512.0f );
	if ( l->bFireLight )
	{
		flShadowDist = (float)l->iShadow_Dist;
		flShadowRange = (float)l->iShadow_Range;
	}
}

void CLightingManager::UpdateShadowBudget( const Vector &vecViewOrigin )
{
	if ( m_iShadowBudgetFrame == gpGlobals->framecount )
		return;
	m_iShadowBudgetFrame = gpGlobals->framecount;

	const bool bLeafCull = r_deferred_light_visleaf_cull.GetBool();
	const bool bOccCull = r_deferred_light_occlusion_cull.GetBool();
	const Vector vecPad( 32.0f, 32.0f, 32.0f );
	const int iMaxPtShadows = r_deferred_max_active_point_shadows.GetInt();
	int iExplicitShadowPoints = 0;
	FOR_EACH_VEC_FAST( def_light_t*, m_hDeferredLights, l )
	{
		if ( l->IsPoint() && ( l->iFlags & DEFLIGHT_SHADOW_ENABLED ) && !IsLightDark( l ) )
		{
			const float flDist = l->pos.DistTo( vecViewOrigin );
			float flVisDist, flVisRange, flShadowDist, flShadowRange;
			GetEffectiveLightDistances( l, flVisDist, flVisRange, flShadowDist, flShadowRange );
			const float flShadowEnd = flShadowDist + flShadowRange;
			const Vector vecPaddedMins = l->bounds_min_naive - vecPad;
			const Vector vecPaddedMaxs = l->bounds_max_naive + vecPad;
			if ( flDist < flShadowEnd
				&& ( !bLeafCull || engine->IsBoxInViewCluster( vecPaddedMins, vecPaddedMaxs ) )
				&& !engine->CullBox( vecPaddedMins, vecPaddedMaxs )
				&& ( !bOccCull || !DeferredOcclusion_IsBoxHidden( vecPaddedMins, vecPaddedMaxs ) ) )
			{
				iExplicitShadowPoints++;
			}
		}
	}
	FOR_EACH_VEC_FAST_END
	const int iBudget = Min( Clamp( r_deferred_light_shadow_budget.GetInt(), 0, 16 ), Max( 0, iMaxPtShadows - iExplicitShadowPoints ) );
	const float flMinRadius = r_deferred_light_shadow_budget_minradius.GetFloat();
	const float flFadeTime = r_deferred_light_shadow_budget_fadetime.GetFloat();
	const float flStep = ( flFadeTime > 0.0f ) ? gpGlobals->frametime / flFadeTime : 1.0f;

	struct budgetCandidate_t
	{
		def_light_t *l;
		float flPriority;
	};
	CUtlVectorFixedGrowable< budgetCandidate_t, 32 > candidates;

	FOR_EACH_VEC_FAST( def_light_t*, m_hDeferredLights, l )
	{
		// Preserve an existing budget shadow if switched point -> spot; do not exclude orphaned
		// DEFLIGHT_VOLUMETRICS_ENABLED flags (volumetrics require explicit DEFLIGHT_SHADOW_ENABLED).
		const bool bEligible = iBudget > 0 &&
			( l->IsPoint() || l->bBudgetShadow ) &&
			!IsLightDark( l ) &&
			!( l->iFlags & DEFLIGHT_SHADOW_ENABLED ) &&
			l->flRadius >= flMinRadius &&
			( !l->bFireLight || l->iShadow_Dist > 0 ) &&
			!IsTempLight( l ) &&
			!DeferredBounce_IsBounceLight( l ) &&
			!DeferredDLights_IsMirrored( l ) &&
			!DeferredWeaponLights_IsWeaponLight( l );

		if ( !bEligible )
		{
			l->bBudgetShadow = false;
			l->flBudgetFade = 1.0f;
			continue;
		}

		const float flDist = l->pos.DistTo( vecViewOrigin );
		float flVisDist, flVisRange, flShadowDist, flShadowRange;
		GetEffectiveLightDistances( l, flVisDist, flVisRange, flShadowDist, flShadowRange );
		const float flShadowEnd = flShadowDist + flShadowRange;
		const Vector vecPaddedMins = l->bounds_min_naive - vecPad;
		const Vector vecPaddedMaxs = l->bounds_max_naive + vecPad;

		const bool bOccRaw = bOccCull && DeferredOcclusion_IsBoxHidden( vecPaddedMins, vecPaddedMaxs );
		if ( bOccRaw )
			l->iBudgetOccFrames = Min( l->iBudgetOccFrames + 1, 5 );
		else
			l->iBudgetOccFrames = 0;
		const bool bOccHidden = ( l->bBudgetShadow ) ? ( l->iBudgetOccFrames >= 5 ) : bOccRaw;

		if ( flDist < flShadowEnd &&
			( !bLeafCull || engine->IsBoxInViewCluster( vecPaddedMins, vecPaddedMaxs ) ) &&
			!engine->CullBox( vecPaddedMins, vecPaddedMaxs ) &&
			!bOccHidden )
		{
			// Pure distance + hysteresis priority (never demote a light's shadow just because a wall/pillar hides its bulb!)
			float flPriority = flDist * ( 0.8f + 0.2f * l->flBudgetFade );
			if ( l->bPlayerInLightLOS )
				flPriority *= 0.85f;
			budgetCandidate_t c = { l, flPriority };
			candidates.AddToTail( c );
		}
		else
		{
			l->flBudgetFade = Min( 1.0f, l->flBudgetFade + flStep );
			l->bBudgetShadow = l->flBudgetFade < 1.0f;
		}
	}
	FOR_EACH_VEC_FAST_END

	if ( candidates.Count() > iBudget )
	{
		struct sorter
		{
			static int Compare( const budgetCandidate_t *a, const budgetCandidate_t *b )
			{
				return ( a->flPriority < b->flPriority ) ? -1 : ( ( a->flPriority > b->flPriority ) ? 1 : 0 );
			}
		};
		candidates.Sort( sorter::Compare );
	}

	for ( int i = 0; i < candidates.Count(); i++ )
	{
		def_light_t *l = candidates[ i ].l;

		if ( i < iBudget )
			l->flBudgetFade = Max( 0.0f, l->flBudgetFade - flStep );
		else
			l->flBudgetFade = Min( 1.0f, l->flBudgetFade + flStep );

		l->bBudgetShadow = l->flBudgetFade < 1.0f;
	}
}

// HL2RPM (Phase 6): cached yaw-invariant world MASK_OPAQUE LOS check so lamps in the viewer's
// actual room and lamps casting onto the local player outrank adjacent-room lights behind walls.
static void UpdateLightRoomLOS( def_light_t *l, const Vector &vecEye, const Vector &vecPlayerChest, bool bHasPlayer, int iCurFrame, int iPhase )
{
	const bool bNeverRun = ( l->iLastLosFrame < 0 );
	const bool bEyeMoved = ( vecEye.DistToSqr( l->vecLastLosEye ) > ( 12.0f * 12.0f ) );
	const bool bAgeDue = ( ( iCurFrame - l->iLastLosFrame ) >= 4 ) && ( ( ( iCurFrame + iPhase ) & 3 ) == 0 );
	if ( !bNeverRun && !bEyeMoved && !bAgeDue )
		return;

	l->vecLastLosEye = vecEye;
	l->iLastLosFrame = iCurFrame;

	CTraceFilterWorldOnly filter;
	trace_t tr;
	Vector vecStart = l->pos;
	Vector vecSpotFwd( 0.0f, 0.0f, -1.0f );
	if ( l->IsSpot() )
	{
		AngleVectors( l->ang, &vecSpotFwd );
		if ( ( enginetrace->GetPointContents( vecStart ) & CONTENTS_SOLID ) != 0 )
			vecStart += vecSpotFwd * 24.0f;
	}

	UTIL_TraceLine( vecStart, vecEye, MASK_OPAQUE, &filter, &tr );
	bool bViewLOS = ( !tr.startsolid && tr.fraction >= 0.98f );
	if ( !bViewLOS )
	{
		// Probe below/along the light fixture so a ceiling housing, beam, or corner trim doesn't falsely mark the room light hidden.
		const Vector vecPool = l->IsSpot()
			? ( vecStart + vecSpotFwd * Min( l->flRadius * 0.40f, 192.0f ) )
			: ( vecStart + Vector( 0.0f, 0.0f, -Min( l->flRadius * 0.25f, 48.0f ) ) );
		UTIL_TraceLine( vecPool, vecEye, MASK_OPAQUE, &filter, &tr );
		bViewLOS = ( !tr.startsolid && tr.fraction >= 0.98f );
	}
	if ( !bViewLOS && bHasPlayer )
	{
		UTIL_TraceLine( vecStart, vecPlayerChest, MASK_OPAQUE, &filter, &tr );
		bViewLOS = ( !tr.startsolid && tr.fraction >= 0.98f );
	}
	l->bHasViewLOS = bViewLOS;

	bool bPlayerLOS = false;
	if ( bHasPlayer )
	{
		const Vector vecToPlayer = vecPlayerChest - l->pos;
		const float flDistSqr = vecToPlayer.LengthSqr();
		const float flPadRad = l->flRadius + 40.0f;
		if ( flDistSqr <= flPadRad * flPadRad )
		{
			bool bInCone = true;
			if ( l->IsSpot() && flDistSqr > 1.0f )
			{
				const float flDot = DotProduct( vecToPlayer, vecSpotFwd ) / sqrtf( flDistSqr );
				bInCone = ( flDot >= l->flSpotCone_Outer - 0.12f );
			}
			if ( bInCone )
			{
				UTIL_TraceLine( vecStart, vecPlayerChest, MASK_OPAQUE, &filter, &tr );
				bPlayerLOS = ( !tr.startsolid && tr.fraction >= 0.98f );
			}
		}
	}
	l->bPlayerInLightLOS = bPlayerLOS;
}

void CLightingManager::CullLights()
{
	// Leaving the frustum is unrelated to occlusion. Illumination must
	// already be present when the camera turns back.
	auto SkipOffscreenLight = []( def_light_t *l )
	{
		l->iOccludedFrames = 0;
		l->flOccLightFade = 1.0f;
		l->bWasLightActive = false;
		l->bWasShadowActive = false;
	};

	Assert( m_hRenderLights.Count() == 0 );
	const float flCullDt = Max( gpGlobals->frametime, 0.0f );
	const float flOccFadeStep = ( flCullDt > 0.0f ) ? ( flCullDt / 0.20f ) : 1.0f;

	FOR_EACH_VEC_FAST( def_light_t*, m_hDeferredLights, l )
	{
		if ( !m_bDrawWorldLights && l->bWorldLight )
			continue;

		// HL2RPM: a light that is all but off - a map's lamps by day are dimmed to a percent or
		// less - still got its pass and, with the shadow budget, its shadow maps: the 4 nearest
		// black lamps of demo_map cost 7 ms a frame at noon (27 ms instead of 21)
		if ( IsLightDark( l ) )
			continue;

		// Use Source's full BSP PVS box test with generous padding instead of the truncated/buggy iLeaveIDs list
		// (which popped angled spotlights and lamps near visleaf/doorway boundaries).
		const Vector vecPad( 32.0f, 32.0f, 32.0f );
		const Vector vecPaddedMins = l->bounds_min_naive - vecPad;
		const Vector vecPaddedMaxs = l->bounds_max_naive + vecPad;
		if ( engine->CullBox( vecPaddedMins, vecPaddedMaxs ) )
		{
			SkipOffscreenLight( l );
			continue;
		}

		// PVS changes abruptly at cluster and area portal boundaries.
		// Use the existing occlusion grace period for a lost cluster too.
		const bool outsidePVS = r_deferred_light_visleaf_cull.GetBool()
			&& !IsPointInBox( m_vecViewOrigin, vecPaddedMins, vecPaddedMaxs )
			&& !engine->IsBoxInViewCluster( vecPaddedMins, vecPaddedMaxs );
		const bool bOccluded = outsidePVS || ( r_deferred_light_occlusion_cull.GetBool()
			&& DeferredOcclusion_IsBoxHidden( vecPaddedMins, vecPaddedMaxs ) );
		if ( bOccluded )
		{
			if ( !l->bWasLightActive )
			{
				l->iOccludedFrames = 5;
				l->flOccLightFade = 0.0f;
				l->bWasShadowActive = false;
				continue;
			}
			if ( ++l->iOccludedFrames >= 5 )
			{
				l->iOccludedFrames = 5;
				l->flOccLightFade = Max( 0.0f, l->flOccLightFade - flOccFadeStep );
				if ( l->flOccLightFade <= 0.001f )
				{
					l->flOccLightFade = 0.0f;
					l->bWasLightActive = false;
					l->bWasShadowActive = false;
					continue;
				}
			}
		}
		else
		{
			l->iOccludedFrames = 0;
			if ( l->iLastLightSeenFrame < 0 || flCullDt <= 0.0f )
				l->flOccLightFade = 1.0f;
			else
				l->flOccLightFade = Min( 1.0f, l->flOccLightFade + flOccFadeStep );
		}

		// spotMVPInv is updated for all spotlights (shadowed and unshadowed) in def_light_t::UpdateMatrix().
		// Skip frustum-vs-frustum on ultra-wide (>=120 deg) converted BSP spots whose extreme perspective
		// planes (tan(85 deg) = 11.4) can falsely cull them at oblique angles; padded AABB CullBox covers them safely.
		if ( l->IsSpot() && l->GetFOV() < 120.0f )
		{
			if ( !IsPointInBox( m_vecViewOrigin, vecPaddedMins, vecPaddedMaxs )
				&& IntersectFrustumWithFrustum( m_matScreenToWorld, l->spotMVPInv ) )
			{
				SkipOffscreenLight( l );
				continue;
			}
		}

		Vector veclightDelta = l->boundsCenter - m_vecViewOrigin;
		float flVisDist, flVisRange, flShadowDist, flShadowRange;
		GetEffectiveLightDistances( l, flVisDist, flVisRange, flShadowDist, flShadowRange );
		const float flMaxDist = flVisDist + flVisRange;
		const float flMaxDistSqr = Max( l->flMaxDistSqr, flMaxDist * flMaxDist );

		if ( veclightDelta.LengthSqr() > flMaxDistSqr )
		{
			SkipOffscreenLight( l );
			continue;
		}

		l->flDistance_ViewOrigin = veclightDelta.Length();
		l->flShadowFade          = l->HasShadow()
			                           ? SATURATE( ( l->flDistance_ViewOrigin - flShadowDist ) / flShadowRange )
			                           : 1.0f;
		if ( l->bBudgetShadow )
			l->flShadowFade = Max( l->flShadowFade, l->flBudgetFade );
		l->bHighPriorityShadow = false;

		m_hRenderLights.AddToTail( l );
	}
	FOR_EACH_VEC_FAST_END

	// HL2RPM: Yaw-invariant priority sort of visible local lights by luminance * screen-area proxy with hysteresis
	// and symmetric temporal fade-in/out across both the active-light cap and local shadow caps.
	const int nVisible = m_hRenderLights.Count();
	if ( nVisible > 0 )
	{
		const int iCurFrame = gpGlobals->framecount;
		const float flDt = Max( gpGlobals->frametime, 0.0f );
		const float flLightFadeTime = r_deferred_light_cap_fadetime.GetFloat();
		const float flLightFadeStep = ( flLightFadeTime > 0.0f && flDt > 0.0f ) ? ( flDt / flLightFadeTime ) : 1.0f;
		const bool bEditorActive = ( GetLightingEditor() && GetLightingEditor()->IsEditorActive() );
		C_BasePlayer *pLocalPlayer = C_BasePlayer::GetLocalPlayer();
		const bool bHasPlayer = ( pLocalPlayer != NULL );
		const Vector vecPlayerChest = bHasPlayer ? pLocalPlayer->WorldSpaceCenter() : ( m_vecViewOrigin - Vector( 0.0f, 0.0f, 24.0f ) );
		struct RankedLight_t
		{
			def_light_t *l;
			float flBaseScore;
			float flLightScore;
			float flShadowScore;
			bool bPinned;
			bool bIsBounce;
		};
		CUtlVectorFixedGrowable< RankedLight_t, 64 > ranked;
		ranked.SetCount( nVisible );

		for ( int i = 0; i < nVisible; i++ )
		{
			def_light_t *l = m_hRenderLights[ i ];
			const bool bIsBounce = DeferredBounce_IsBounceLight( l );
			const bool bPinned = ( bEditorActive && ( l->bEditorLocked || l->IsDirty() ) )
				|| IsTempLight( l )
				// A fire excludes its owner just like a headlight, but
				// does not require a high-priority shadow on every frame.
				|| ( l->iShadowExcludeEntIndex >= 0 && !DeferredFireLights_IsFireLight( l ) )
				|| ( !l->bWorldLight && l->HasCookie() )
				|| DeferredWeaponLights_IsWeaponLight( l );
			l->bHighPriorityShadow = bPinned;
			l->bFreezeDynamicShadow = false;
			l->bAllowPlayerShadowBypass = false;
			if ( bPinned )
			{
				l->bHasViewLOS = true;
				l->flOccLightFade = 1.0f;
			}
			else
			{
				UpdateLightRoomLOS( l, m_vecViewOrigin, vecPlayerChest, bHasPlayer, iCurFrame, i );
			}

			const float flLum = Max( 0.01f, 0.2126f * l->col_diffuse.x + 0.7152f * l->col_diffuse.y + 0.0722f * l->col_diffuse.z );
			const float flEffDist = Max( l->flDistance_ViewOrigin - l->flRadius * 0.35f, 32.0f );
			const float flAngRatio = Min( l->flRadius / flEffDist, 4.0f );
			// Never penalize a visible light when a wall/pillar hides its bulb; only give a small boost when directly illuminating the player.
			const float flLosWeight = l->bPlayerInLightLOS ? 1.15f : 1.0f;
			const float flBase = ( flLum * flAngRatio * flAngRatio * flLosWeight ) / ( 1.0f + flEffDist * flEffDist * 1e-6f );

			RankedLight_t &r = ranked[ i ];
			r.l = l;
			r.flBaseScore = flBase;
			r.flLightScore = l->bWasLightActive ? ( flBase * 1.25f ) : flBase;
			r.flShadowScore = l->bWasShadowActive ? ( flBase * 1.30f ) : flBase;
			r.bPinned = bPinned;
			r.bIsBounce = bIsBounce;
		}

		// 1) Active local light cap with symmetric 0.25s temporal fade-in / fade-out.
		//    Real lamps strictly outrank secondary bounce VPLs so a bounce light can NEVER evict a real lamp!
		const int iMaxActive = r_deferred_max_active_lights.GetInt();
		if ( iMaxActive > 0 && nVisible > iMaxActive )
		{
			struct CmpLight
			{
				static int Fn( const RankedLight_t *a, const RankedLight_t *b )
				{
					if ( a->bPinned != b->bPinned )
						return a->bPinned ? -1 : 1;
					if ( a->bIsBounce != b->bIsBounce )
						return a->bIsBounce ? 1 : -1;
					return ( a->flLightScore > b->flLightScore ) ? -1 : ( ( a->flLightScore < b->flLightScore ) ? 1 : 0 );
				}
			};
			ranked.Sort( CmpLight::Fn );

			m_hRenderLights.RemoveAll();
			int nNonPinnedKept = 0;
			int nFadeOutKept = 0;
			const int kMaxFadeOutTail = 4;
			int nNonPinnedBudget = iMaxActive;
			for ( int i = 0; i < nVisible; i++ )
			{
				if ( ranked[ i ].bPinned )
					nNonPinnedBudget = Max( 0, nNonPinnedBudget - 1 );
			}
			for ( int i = 0; i < nVisible; i++ )
			{
				RankedLight_t &r = ranked[ i ];
				const bool bFirstEver = ( r.l->iLastLightSeenFrame < 0 );
				const bool bSeenRecently = ( ( iCurFrame - r.l->iLastLightSeenFrame ) <= 2 );
				if ( r.bPinned )
				{
					r.l->bWasLightActive = true;
					r.l->flCapLightFade = 1.0f;
					r.l->iLastLightSeenFrame = iCurFrame;
					m_hRenderLights.AddToTail( r.l );
				}
				else if ( nNonPinnedKept < nNonPinnedBudget )
				{
					if ( flDt <= 0.0f || bFirstEver || !bSeenRecently )
						r.l->flCapLightFade = 1.0f;
					else
						r.l->flCapLightFade = Min( 1.0f, r.l->flCapLightFade + flLightFadeStep );
					r.l->bWasLightActive = true;
					r.l->iLastLightSeenFrame = iCurFrame;
					m_hRenderLights.AddToTail( r.l );
					nNonPinnedKept++;
				}
				else
				{
					r.l->bWasLightActive = false;
					if ( flDt > 0.0f && !bFirstEver && bSeenRecently && r.l->flCapLightFade > 0.001f && nFadeOutKept < kMaxFadeOutTail )
					{
						r.l->flCapLightFade = Max( 0.0f, r.l->flCapLightFade - flLightFadeStep );
						r.l->iLastLightSeenFrame = iCurFrame;
						if ( r.l->flCapLightFade > 0.001f )
						{
							m_hRenderLights.AddToTail( r.l );
							nFadeOutKept++;
						}
					}
					else
					{
						r.l->flCapLightFade = 0.0f;
						// Still in view, just outside the budget. Unlike a
						// returning off-screen lamp this one must fade in.
						r.l->iLastLightSeenFrame = iCurFrame;
						r.l->bWasShadowActive = false;
						r.l->flCapShadowFade = 1.0f;
					}
				}
			}
		}
		else
		{
			for ( int i = 0; i < nVisible; i++ )
			{
				def_light_t *l = ranked[ i ].l;
				if ( ranked[ i ].bPinned || flDt <= 0.0f || iCurFrame - l->iLastLightSeenFrame > 2 )
					l->flCapLightFade = 1.0f;
				else if ( l->flCapLightFade < 0.999f )
					l->flCapLightFade = Min( 1.0f, l->flCapLightFade + flLightFadeStep );
				else
					l->flCapLightFade = 1.0f;
				l->bWasLightActive = true;
				l->iLastLightSeenFrame = iCurFrame;
			}
		}

		// Budget and visibility are independent state. Multiply once on
		// upload. Feeding their product into next frame's fade produced
		// frame-rate-dependent dips even at a constant visibility.

		// 2) Two-tier local shadow caps: top N dynamic updating spots (default 4) + overflow cached
		//    spots up to r_deferred_max_cached_spot_shadows (default 6, backed by the 12-slot LRU pool
		//    so doorway backtracking stays warm) kept lit frozen on their static shadow map (0 ms raster).
		const int iMaxSpots = r_deferred_max_active_spot_shadows.GetInt();
		const int iPoolSpots = Min( GetNumShadowCacheRT_Proj(), (int)MAX_SHADOW_CACHE_PROJ );
		const int iWantCachedSpots = Max( iMaxSpots, r_deferred_max_cached_spot_shadows.GetInt() );
		const int iMaxCachedSpots = ( iMaxSpots > 0 ) ? Min( iWantCachedSpots, Max( iMaxSpots, iPoolSpots ) ) : 0;
		const int iMaxPoints = r_deferred_max_active_point_shadows.GetInt();
		const float flCapFadeTime = r_deferred_shadow_cap_fadetime.GetFloat();
		const float flCapFadeStep = ( flCapFadeTime > 0.0f && flDt > 0.0f ) ? ( flDt / flCapFadeTime ) : 1.0f;

		struct ShadowCand_t
		{
			def_light_t *l;
			float flScore;
			bool bPinned;
		};
		CUtlVectorFixedGrowable< ShadowCand_t, 32 > spotCands;
		CUtlVectorFixedGrowable< ShadowCand_t, 16 > pointCands;

		FOR_EACH_VEC_FAST( def_light_t*, m_hRenderLights, l )
		{
			if ( !l->ShouldRenderShadow() )
			{
				l->bWasShadowActive = false;
				l->bFreezeDynamicShadow = false;
				l->bAllowPlayerShadowBypass = false;
				l->flCapShadowFade = 1.0f;
				l->flShadowCapLightFade = 1.0f;
				continue;
			}
			const float flLum = Max( 0.01f, 0.2126f * l->col_diffuse.x + 0.7152f * l->col_diffuse.y + 0.0722f * l->col_diffuse.z );
			const float flEffDist = Max( l->flDistance_ViewOrigin - l->flRadius * 0.35f, 32.0f );
			const float flAngRatio = Min( l->flRadius / flEffDist, 4.0f );
			const float flLosWeight = l->bPlayerInLightLOS ? 1.15f : 1.0f;
			float flScore = ( flLum * flAngRatio * flAngRatio * flLosWeight ) / ( 1.0f + flEffDist * flEffDist * 1e-6f );
			const bool bRecentShadow = l->bWasShadowActive || ( ( iCurFrame - l->iLastShadowActiveFrame ) <= 10 );
			if ( bRecentShadow )
				flScore *= 1.30f;
			ShadowCand_t sc = { l, flScore, l->bHighPriorityShadow };
			if ( l->IsSpot() )
				spotCands.AddToTail( sc );
			else
				pointCands.AddToTail( sc );
		}
		FOR_EACH_VEC_FAST_END

		auto ApplyShadowCap = [&]( CUtlVectorFixedGrowable< ShadowCand_t, 32 > &cands, int iMaxDynamic, int iMaxCachedLit, int iMaxCold, int iMaxPlayerBypass )
		{
			if ( cands.Count() > 1 )
			{
				struct CmpShadow
				{
					static int Fn( const ShadowCand_t *a, const ShadowCand_t *b )
					{
						if ( a->bPinned != b->bPinned )
							return a->bPinned ? -1 : 1;
						return ( a->flScore > b->flScore ) ? -1 : ( ( a->flScore < b->flScore ) ? 1 : 0 );
					}
				};
				cands.Sort( CmpShadow::Fn );
			}
			int iUsed = 0;
			int iColdUsed = 0;
			int iGraceUsed = 0;
			const int kMaxDemoteGrace = 4;
			for ( int i = 0; i < cands.Count(); i++ )
			{
				def_light_t *l = cands[ i ].l;
				const bool bPinned = cands[ i ].bPinned;
				const bool bWantsSlot = bPinned || ( iUsed < iMaxCachedLit );
				const bool bWarm = bPinned || DeferredShadowCache_IsWarm( l );
				const bool bRecentShadow = ( ( iCurFrame - l->iLastShadowActiveFrame ) <= 10 );
				l->bFreezeDynamicShadow = false;
				l->bAllowPlayerShadowBypass = false;
				l->flShadowCapLightFade = 1.0f;
				if ( bWantsSlot && !bPinned && !bWarm && flDt > 0.0f && iMaxCold > 0 && iColdUsed >= iMaxCold )
				{
					// Defer only the shadow-map fill when cold-fill throttling is explicitly enabled;
					// NEVER shut off flCapLightFade (which turned visible lamps pitch black and caused popping).
					l->bWasShadowActive = false;
					l->flCapShadowFade = 1.0f;
					l->flShadowFade = 1.0f;
					continue;
				}
				if ( bWantsSlot )
				{
					if ( !bPinned && !bWarm && flDt > 0.0f )
						iColdUsed++;
					l->bFreezeDynamicShadow = ( !bPinned && iUsed >= iMaxDynamic );
					if ( bPinned || flDt <= 0.0f || ( bWarm && ( bRecentShadow || cands.Count() <= iMaxCachedLit ) ) || !bWarm )
						l->flCapShadowFade = 0.0f;
					else if ( l->flCapShadowFade > 0.001f )
						l->flCapShadowFade = Max( 0.0f, l->flCapShadowFade - flCapFadeStep );
					l->flShadowFade = Max( l->flShadowFade, l->flCapShadowFade );
					l->bWasShadowActive = true;
					l->iLastShadowActiveFrame = iCurFrame;
					iUsed++;
				}
				else
				{
					// Overflow beyond the 24-spot / 8-point shadow cache: smoothly fade ONLY the shadow
					// (never turn the entire lamp OFF via flCapLightFade = 0, which caused lights to vanish
					// and then suddenly pop back on as unshadowed "budget" lights past shadow_dist!).
					l->bWasShadowActive = false;
					l->bFreezeDynamicShadow = true;
					if ( flDt > 0.0f && bWarm && bRecentShadow && l->flCapShadowFade < 0.999f && iGraceUsed < kMaxDemoteGrace )
					{
						l->flCapShadowFade = Min( 1.0f, l->flCapShadowFade + flCapFadeStep );
						l->flShadowFade = Max( l->flShadowFade, l->flCapShadowFade );
						l->iLastShadowActiveFrame = iCurFrame;
						if ( l->flCapShadowFade < 0.999f )
							iGraceUsed++;
					}
					else
					{
						l->flCapShadowFade = 1.0f;
						l->flShadowFade = 1.0f;
					}
				}
			}
			// Grant immediate player-shadow deferral bypass only to the nearest iMaxPlayerBypass
			// active dynamic-updating lights that have verified world LOS to the player's torso.
			for ( int k = 0; k < iMaxPlayerBypass; k++ )
			{
				def_light_t *pBest = NULL;
				float flBestDistSqr = FLT_MAX;
				for ( int i = 0; i < cands.Count(); i++ )
				{
					def_light_t *l = cands[ i ].l;
					if ( !l->bWasShadowActive || l->bFreezeDynamicShadow || l->bAllowPlayerShadowBypass || !l->bPlayerInLightLOS )
						continue;
					const float flDistSqr = l->pos.DistToSqr( vecPlayerChest );
					if ( flDistSqr < flBestDistSqr )
					{
						flBestDistSqr = flDistSqr;
						pBest = l;
					}
				}
				if ( !pBest )
					break;
				pBest->bAllowPlayerShadowBypass = true;
			}
		};
		const int iPoolPoints = Min( GetNumShadowCacheRT_DP(), (int)MAX_SHADOW_CACHE_DP );
		const int iMaxCachedPoints = ( iMaxPoints > 0 ) ? Max( iMaxPoints, iPoolPoints ) : 0;
		CUtlVectorFixedGrowable< ShadowCand_t, 32 > pointCands32;
		pointCands32.AddMultipleToTail( pointCands.Count(), pointCands.Base() );
		ApplyShadowCap( spotCands, iMaxSpots, iMaxCachedSpots, r_deferred_shadow_cold_spot_per_frame.GetInt(), 2 );
		ApplyShadowCap( pointCands32, iMaxPoints, iMaxCachedPoints, r_deferred_shadow_cold_point_per_frame.GetInt(), 1 );

		// 3) Latch distance-adaptive spot shadow viewport resolution with hysteresis for non-pinned, non-cookied, non-volumetric spots.
		const int iFullSpotRes = Max( 1, GetShadowResolution_Spot() );
		const float flLod1 = r_deferred_shadow_dist_lod1.GetFloat();
		const float flLod2 = r_deferred_shadow_dist_lod2.GetFloat();
		const float flHyst1 = 50.0f;
		const float flHyst2 = 50.0f;
		const int iHalfRes = Max( 256, iFullSpotRes >> 1 );
		const int iQuarterRes = Max( 256, iFullSpotRes >> 2 );
		FOR_EACH_VEC_FAST( def_light_t*, m_hRenderLights, l )
		{
			if ( !l->IsSpot() )
				continue;
			if ( l->IsHighPriorityShadow() || l->HasCookie() || l->HasVolumetrics() || iFullSpotRes <= 512 )
			{
				l->iActiveSpotShadowRes = iFullSpotRes;
				continue;
			}
			const float flD = l->pos.DistTo( m_vecViewOrigin );
			int iTarget = l->iActiveSpotShadowRes;
			if ( iTarget <= 0 || iTarget > iFullSpotRes )
			{
				if ( flLod2 > 0.0f && flD > flLod2 )
					iTarget = iQuarterRes;
				else if ( flLod1 > 0.0f && flD > flLod1 )
					iTarget = iHalfRes;
				else
					iTarget = iFullSpotRes;
			}
			else if ( flLod2 > 0.0f && flD > flLod2 + flHyst2 )
			{
				iTarget = iQuarterRes;
			}
			else if ( flLod1 > 0.0f && flD > flLod1 + flHyst1 && ( iTarget != iQuarterRes || flLod2 <= 0.0f || flD < flLod2 - flHyst2 ) )
			{
				iTarget = iHalfRes;
			}
			else if ( ( flLod1 <= 0.0f || flD < flLod1 - flHyst1 ) && ( flLod2 <= 0.0f || flD < flLod2 - flHyst2 ) )
			{
				iTarget = iFullSpotRes;
			}
			l->iActiveSpotShadowRes = iTarget;
		}
		FOR_EACH_VEC_FAST_END
	}
}

inline fltx4 IsPointInBoundsX4( const Vector& point, fltx4 boundsMin[3], fltx4 boundsMax[3] )
{
	const fltx4& pointX = ReplicateX4( point.x );
	const fltx4& pointY = ReplicateX4( point.y );
	const fltx4& pointZ = ReplicateX4( point.z );

	return AndSIMD
	(
		AndSIMD
		(
			AndSIMD
			(
				CmpGeSIMD( pointX, boundsMin[0] ),
				CmpLeSIMD( pointX, boundsMax[0] )
			),
			AndSIMD
			(
				CmpGeSIMD( pointY, boundsMin[1] ),
				CmpLeSIMD( pointY, boundsMax[1] )
			)
		),
		AndSIMD
		(
			CmpGeSIMD( pointZ, boundsMin[2] ),
			CmpLeSIMD( pointZ, boundsMax[2] )
		)
	);
}

void CLightingManager::SortLights()
{
#if DEBUG
	for ( int i = 0; i < LSORT_COUNT; i++ )
		Assert( m_hPreSortedLights[ i ].Count() == 0 );
#endif

	m_bDrawVolumetrics = false;

	// HL2RPM: Generous near-plane margin (handles wide FOV / ultrawide near-plane corners) + exact scalar box/frustum test
	const float zNear = m_flzNear * 2.5f + 8.0f;
	const Vector vecBloat( zNear, zNear, zNear );

	FOR_EACH_VEC_FAST( def_light_t*, m_hRenderLights, l )
	{
		if ( l->flCapLightFade * l->flOccLightFade <= 0.001f )
			continue;
		// Point sphere mesh is 1.05x radius at vertices; spot cone mesh also gets a small margin so camera crossing
		// the shell never cuts a hole or turns the lamp off for a frame!
		const float flExtraBloat = l->IsPoint() ? ( l->flRadius * 0.08f + 4.0f ) : ( l->flRadius * 0.04f + 4.0f );
		const Vector vecBloatLight = vecBloat + Vector( flExtraBloat, flExtraBloat, flExtraBloat );
		bool bNeedsFullscreen = IsPointInBox( m_vecViewOrigin,
			l->bounds_min_naive - vecBloatLight,
			l->bounds_max_naive + vecBloatLight );

		if ( bNeedsFullscreen && l->IsSpot() )
		{
			const Vector spotCamMins( m_vecViewOrigin - vecBloatLight );
			const Vector spotCamMaxs( m_vecViewOrigin + vecBloatLight );
			bNeedsFullscreen = !R_CullBox( spotCamMins, spotCamMaxs, l->spotFrustum );
		}

		// Require explicit DEFLIGHT_SHADOW_ENABLED + non-faded shadow so faded or budget lights
		// never trigger an empty clear/blur/blend volumetric pass or pop volumetrics in.
		const bool bVolume = ( ( l->iFlags & DEFLIGHT_SHADOW_ENABLED ) != 0 && l->ShouldRenderShadow() && l->HasVolumetrics() );
		m_bDrawVolumetrics = m_bDrawVolumetrics || bVolume;

		if ( l->IsSpot() )
			m_hPreSortedLights[ bNeedsFullscreen ? LSORT_SPOT_FULLSCREEN : LSORT_SPOT_WORLD ].AddToTail( l );
		else
			m_hPreSortedLights[ bNeedsFullscreen ? LSORT_POINT_FULLSCREEN : LSORT_POINT_WORLD ].AddToTail( l );
	}
	FOR_EACH_VEC_FAST_END

	static CUtlVector<def_light_t*> hBatchFullscreen;

	for ( int i = 0; i < 2; i++ )
	{
		FOR_EACH_VEC_FAST( def_light_t*, m_hPreSortedLights[ i * 2 ], l )
		{
			if ( l->HasVolumetrics() )
				continue;

			const bool  bSpot        = l->IsSpot();
			// HL2RPM: keep a safe margin above the 1.05x proxy sphere without promoting small
			// nearby lamps to full-screen passes (old 2.25/1.5 turned small rooms' lamps fullscreen).
			const float flSizeFactor = bSpot ? 1.00f : 1.15f;
			// Scale spotlight coverage proxy by its outer cone sine half-width so narrow rad=768..4096 spots stay
			// on clipped cone geometry + pyramid scissor rects instead of expanding into fullscreen quads.
			const float flConeSin = bSpot ? Clamp( sqrtf( Max( 0.0f, 1.0f - l->flSpotCone_Outer * l->flSpotCone_Outer ) ) * 1.15f, 0.25f, 1.0f ) : 1.0f;
			const float flEffRadius = l->flRadius * flConeSin;

			const Vector& viewVec = l->boundsCenter - m_vecViewOrigin;
			const float   flDot   = DotProduct( m_vecForward, viewVec.Normalized() );

			const float flCoverageFactor = ( l->flDistance_ViewOrigin > 1e-3f )
				? ( flSizeFactor * flEffRadius / l->flDistance_ViewOrigin * flDot ) : 2.0f;

			if ( flCoverageFactor > 1.35f )
				hBatchFullscreen.AddToTail( l );
		}
		FOR_EACH_VEC_FAST_END

		if ( hBatchFullscreen.Count() > 1 )
		{
			FOR_EACH_VEC_FAST( def_light_t*, hBatchFullscreen, l )
			{
#if DEBUG
				Assert( m_hPreSortedLights[ i * 2 ].FindAndRemove( l ) );
#else
				m_hPreSortedLights[i * 2].FindAndRemove( l );
#endif
				m_hPreSortedLights[i * 2 + 1].AddToTail( l );
			}
			FOR_EACH_VEC_FAST_END
		}

		hBatchFullscreen.RemoveAll();
	}
}

FORCEINLINE float CLightingManager::DoLightStyle( def_light_t* l )
{
	if ( !l->HasLightstyle() )
		return 1.0f;

	const float flAmt = clamp( l->flStyle_Amount, 0.0f, 1.0f );
	const float flSpeed = Max( l->flStyle_Speed, 0.0f );
	if ( flAmt <= 1e-4f || flSpeed <= 1e-4f )
		return 1.0f;

	// HL2RPM: Deterministic per-tick hash for random flicker (never clobbers global RNG or strobes at framerate!)
	const float flStepTime = clamp( 1.0f / Max( flSpeed, 0.25f ), 0.04f, 2.0f );
	if ( gpGlobals->curtime > l->flLastRandomTime || l->flLastRandomTime > gpGlobals->curtime + 4.0f )
	{
		l->flLastRandomTime = gpGlobals->curtime + flStepTime;
		const unsigned int uTick = (unsigned int)Max( 0, (int)( gpGlobals->curtime / flStepTime ) );
		unsigned int h = ( (unsigned int)l->iStyleSeed * 747796405u ) ^ ( uTick * 2891336453u ) ^ 0x9E3779B9u;
		h = ( ( h >> 16 ) ^ h ) * 0x45D9F3Bu;
		h = ( h >> 16 ) ^ h;
		const float flRand01 = (float)( h & 0xFFFFu ) * ( 1.0f / 65535.0f );
		l->flLastRandomValue = 1.0f - flRand01 * flAmt;
	}

	const float ran = clamp( l->flLastRandomValue, 0.0f, 1.0f );
	float sine = FastCos( gpGlobals->curtime * flSpeed + l->iStyleSeed ) * 0.5f + 0.5f;
	sine = Bias( clamp( sine, 0.0f, 1.0f ), clamp( l->flStyle_Smooth, 0.01f, 0.99f ) );

	return clamp( Lerp( clamp( l->flStyle_Random, 0.0f, 1.0f ), Lerp( flAmt, 1.0f, sine ), ran ), 0.0f, 1.0f );
}

/* Which data to commit and how:

	Point lights:

	position		x y z	radius			w
	color diffuse	x y z	falloffpower	w
	color ambient	x y z

	** shadowed or cookied **
							shadowscale		w

	rotationmatrix	x y z
					x y z
					x y z

	max num constants: 10 * 3 +				-- simple
						3 * 6 +				-- cookie
						3 * 6 +				-- shadowed
						2 * 6				-- shadowed cookie


	Spot lights:

	position			x y z	radius			w
	color diffuse		x y z	falloffpower	w
	color ambient		x y z	cone outer		w
	backward			x y z	cone inner		w

	** shadowed or cookied **
	shadowscale			x

	world2texture		x y z w
						x y z w
						x y z w
						x y z w

	max num constants: 10 * 4 +				-- simple
						3 * 9 +				-- cookie
						3 * 9 +				-- shadowed
						2 * 9				-- shadowed cookie
	*/

FORCEINLINE int CLightingManager::WriteLight( def_light_t* l, float* pfl4 )
{
	const bool bShadow = l->ShouldRenderShadow();
	const bool bCookie = l->HasCookie() && l->IsCookieReady();

	const bool bAdvanced = bShadow || bCookie;

	int numConsts = 0;

	const float flLightstyle = DoLightStyle( l );
	const float flDistance   = l->flDistance_ViewOrigin;
	float flVisDist, flVisRange, flShadowDist, flShadowRange;
	GetEffectiveLightDistances( l, flVisDist, flVisRange, flShadowDist, flShadowRange );
	const float flVisFade    = ( flVisRange > 0.0f ) ? SATURATE( ( flDistance - flVisDist ) / flVisRange ) : ( ( flDistance > flVisDist ) ? 1.0f : 0.0f );
	const float flMasterFade = flLightstyle * ( 1.0f - flVisFade ) * l->flCapLightFade * l->flOccLightFade;

	const int iFloatSize = sizeof( float );

	const Vector& colDiffuse = l->col_diffuse * flMasterFade;
	const Vector& colAmbient = l->col_ambient * flMasterFade;

	switch ( l->iLighttype )
	{
	default:
		Assert(0);
	case DEFLIGHTTYPE_POINT:
		{
			numConsts = bAdvanced ? NUM_CONSTS_POINT_ADVANCED : NUM_CONSTS_POINT_SIMPLE;

			Q_memcpy( pfl4, l->pos.Base(), iFloatSize * 3 );
			pfl4 += 3;

			*pfl4 = l->flRadius;
			pfl4++;

			Q_memcpy( pfl4, colDiffuse.Base(), iFloatSize * 3 );
			pfl4 += 3;

			*pfl4 = l->flFalloffPower;
			pfl4++;

			Q_memcpy( pfl4, colAmbient.Base(), iFloatSize * 3 );
			pfl4 += 3;

			// HL2RPM: the reach map of the light (lightingpass_point_ps30 LightReach): row 2 .w of a simple
			// light, row 3 .w (unused by the rotation) of an advanced one
			if ( !bAdvanced )
				*pfl4 = l->flReachParam;

			if ( bAdvanced )
			{
				float flShadowScalar = l->flShadowFade;
				if ( r_deferred_shadowpoint_legacy.GetBool() )
					flShadowScalar = -( l->flShadowFade + 0.0001f );
				*pfl4 = flShadowScalar;
				pfl4++;

				VMatrix rotMatrix, rotMatrixit;
				rotMatrix.Identity();
				rotMatrix.SetupMatrixOrgAngles( vec3_origin, l->ang );
				MatrixSourceToDeviceSpaceInv( rotMatrix );
				rotMatrix = rotMatrix.Transpose3x3();
				MatrixInverseGeneral( rotMatrix, rotMatrixit );
				Q_memcpy( pfl4, rotMatrixit.Base(), iFloatSize * 12 );
				pfl4[3] = l->flReachParam;
			}
		}
		break;
	case DEFLIGHTTYPE_SPOT:
		{
			numConsts = bAdvanced ? NUM_CONSTS_SPOT_ADVANCED : NUM_CONSTS_SPOT_SIMPLE;

			Q_memcpy( pfl4, l->pos.Base(), iFloatSize * 3 );
			pfl4 += 3;

			*pfl4 = l->flRadius;
			pfl4++;

			Q_memcpy( pfl4, colDiffuse.Base(), iFloatSize * 3 );
			pfl4 += 3;

			*pfl4 = l->flFalloffPower;
			pfl4++;

			Q_memcpy( pfl4, colAmbient.Base(), iFloatSize * 3 );
			pfl4 += 3;

			*pfl4 = l->flSpotCone_Outer;
			pfl4++;

			Q_memcpy( pfl4, l->backDir.Base(), iFloatSize * 3 );
			pfl4 += 3;

			*pfl4 = l->flSpotCone_Inner;
			pfl4++;

			if ( bAdvanced )
			{
				const int iFullRes = Max( 1, GetShadowResolution_Spot() );
				const bool bUseSubViewport = ( !l->HasCookie() && !l->HasVolumetrics() && !l->IsHighPriorityShadow()
					&& l->iActiveSpotShadowRes > 0 && l->iActiveSpotShadowRes < iFullRes );
				const int iActiveRes = bUseSubViewport ? l->iActiveSpotShadowRes : iFullRes;
				const float flUVScale = (float)iActiveRes / (float)iFullRes;
				pfl4[0] = l->flShadowFade;
				pfl4[1] = flUVScale;
				pfl4[2] = 0.0f;
				pfl4[3] = 0.0f;
				pfl4 += 4;

				if ( bUseSubViewport )
				{
					VMatrix matScaled = l->spotWorldToTex;
					const float flHalfFull = 0.5f / (float)iFullRes;
					for ( int r = 0; r < 4; r++ )
					{
						const float w = matScaled[r][3];
						matScaled[r][0] = ( matScaled[r][0] - flHalfFull * w ) * flUVScale + flHalfFull * w;
						matScaled[r][1] = ( matScaled[r][1] - flHalfFull * w ) * flUVScale + flHalfFull * w;
					}
					Q_memcpy( pfl4, matScaled.Base(), iFloatSize * 16 );
				}
				else
				{
					Q_memcpy( pfl4, l->spotWorldToTex.Base(), iFloatSize * 16 );
				}
				pfl4 += 16;

				const float zNear = DEFLIGHT_SPOT_ZNEAR;
				const float zFar = Max( l->flRadius, zNear + 1.0f );
				const float res = (float)iActiveRes;
				const float tanHalfFov = tanf( DEG2RAD( l->flFOV ) * 0.5f );
				const float depthDerivScale = ( zNear * zFar ) / ( zFar - zNear );

				pfl4[0] = ( 2.0f * tanHalfFov / res ) * depthDerivScale;
				pfl4[1] = tanHalfFov / res;
				pfl4[2] = zNear;
				pfl4[3] = zFar;
			}
		}
		break;
	}

	return numConsts;
}

FORCEINLINE bool SortLightsByComboType( const CUtlVector<def_light_t*>& hLights,
                                        CUtlVector<def_light_t*>& hLightsShadowedCookie,
                                        CUtlVector<def_light_t*>& hLightsShadowed,
                                        CUtlVector<def_light_t*>& hLightsCookied,
                                        CUtlVector<def_light_t*>& hLightsSimple )
{
	hLightsShadowedCookie.RemoveAll();
	hLightsShadowed.RemoveAll();
	hLightsCookied.RemoveAll();
	hLightsSimple.RemoveAll();

	FOR_EACH_VEC_FAST( def_light_t* const, hLights, l )
	{
		const bool bShadowed = l->ShouldRenderShadow();
		const bool bCookie   = l->HasCookie() && l->IsCookieReady();

		if ( bShadowed && bCookie )
			hLightsShadowedCookie.AddToTail( l );
		else if ( bShadowed )
			hLightsShadowed.AddToTail( l );
		else if ( bCookie )
			hLightsCookied.AddToTail( l );
		else
			hLightsSimple.AddToTail( l );
	}
	FOR_EACH_VEC_FAST_END

	Assert( hLights.Count() ==
		hLightsShadowedCookie.Count() + hLightsShadowed.Count() +
		hLightsCookied.Count() + hLightsSimple.Count() );

	return hLights.Count() > 0;
}

FORCEINLINE void CLightingManager::DrawVolumePrepass( bool bDoModelTransform, const CViewSetup& view, def_light_t* l )
{
	// HL2RPM (Phase 5): Analytical ray-cone & ray-sphere intersection in volumpass_spot/point_ps30
	// eliminates _rt_VolumPrepass completely (0 extra draw calls & 0 extra VRAM!).
	NOTE_UNUSED( bDoModelTransform );
	NOTE_UNUSED( view );
	NOTE_UNUSED( l );
}

void CLightingManager::RenderLights( const CViewSetup& view, CDeferredViewRender* pCaller )
{
	static CUtlVector<def_light_t*> lightsShadowedCookied;
	static CUtlVector<def_light_t*> lightsShadowed;
	static CUtlVector<def_light_t*> lightsCookied;
	static CUtlVector<def_light_t*> lightsSimple;

#if DEFCFG_EXTRA_SORT
	struct Lightpass_t
	{
		CUtlVector<def_light_t*> *lightVecFullscreenSimple;
		CUtlVector<def_light_t*> *lightVecFullscreenAdvanced;
		CUtlVector<def_light_t*> *lightVecWorldSimple;
		CUtlVector<def_light_t*> *lightVecWorldAdvanced;
		IMaterial *pMatPassFullscreen;
		IMaterial *pMatPassWorld;
		IMaterial *pMatVolumeFullscreen;
		IMaterial *pMatVolumeWorld;
		int constCount_simple;
		int constCount_advanced;
	};

	Lightpass_t lightTypes[] =
	{
		{ &m_hPreSortedLights[ LSORT_POINT_FULLSCREEN_SIMPLE ], &m_hPreSortedLights[ LSORT_POINT_FULLSCREEN_ADVANCED ],
		 &m_hPreSortedLights[ LSORT_POINT_WORLD_SIMPLE ], &m_hPreSortedLights[ LSORT_POINT_WORLD_ADVANCED ],//JACK: Here we could be sorting into
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_POINT_FULLSCREEN ),						//		simple and advanced lights as
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_POINT_WORLD ),								//		simple lights only need  a single
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_POINT_FULLSCREEN ),					//		state change (model proj) to render
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_POINT_WORLD ),
		NUM_CONSTS_POINT_SIMPLE, NUM_CONSTS_POINT_ADVANCED },

		{ &m_hPreSortedLights[ LSORT_SPOT_FULLSCREEN_SIMPLE ], &m_hPreSortedLights[ LSORT_SPOT_FULLSCREEN_ADVANCED ],
		&m_hPreSortedLights[ LSORT_SPOT_WORLD_SIMPLE ], &m_hPreSortedLights[ LSORT_SPOT_WORLD_ADVANCED ],
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_SPOT_FULLSCREEN ),
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_SPOT_WORLD ),
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_SPOT_FULLSCREEN ),
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_SPOT_WORLD ),
		NUM_CONSTS_SPOT_SIMPLE, NUM_CONSTS_SPOT_ADVANCED },
	};
#else
	struct Lightpass_t
	{
		CUtlVector<def_light_t*>* lightVecFullscreen;
		CUtlVector<def_light_t*>* lightVecWorld;
		IMaterial*                pMatPassFullscreen;
		IMaterial*                pMatPassWorld;
		IMaterial*                pMatVolumeFullscreen;
		IMaterial*                pMatVolumeWorld;
		int                       constCount_simple;
		int                       constCount_advanced;
	};

	Lightpass_t lightTypes[] =
	{
		{
			&m_hPreSortedLights[LSORT_POINT_FULLSCREEN], &m_hPreSortedLights[LSORT_POINT_WORLD],
			//JACK: Here we could be sorting into
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_POINT_FULLSCREEN ), //		simple and advanced lights as
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_POINT_WORLD ),      //		simple lights only need  a single
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_POINT_FULLSCREEN ),
			//		state change (model proj) to render
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_POINT_WORLD ),
			NUM_CONSTS_POINT_SIMPLE, NUM_CONSTS_POINT_ADVANCED
		},

		{
			&m_hPreSortedLights[LSORT_SPOT_FULLSCREEN], &m_hPreSortedLights[LSORT_SPOT_WORLD],
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_SPOT_FULLSCREEN ),
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_SPOT_WORLD ),
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_SPOT_FULLSCREEN ),
			GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_SPOT_WORLD ),
			NUM_CONSTS_SPOT_SIMPLE, NUM_CONSTS_SPOT_ADVANCED
		},
	};
#endif
	const int iNumLightTypes = ARRAYSIZE( lightTypes );

	int iPassesDrawnFullscreen[iNumLightTypes] = { 0 };
	int iPassesVolumetrics[2]                  = { 0 };
	int iDrawnShadowed                         = 0;
	int iDrawnCookied                          = 0;
	int iDrawnSimple                           = 0;

	ITexture* pVolumBuffer0 = GetDefRT_VolumetricsBuffer( 0 );

	if ( m_bDrawVolumetrics )
	{
		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->PushRenderTargetAndViewport( pVolumBuffer0 );
		pRenderContext->ClearColor3ub( 0, 0, 0 );
		pRenderContext->ClearBuffers( true, false );
		pRenderContext->PopRenderTargetAndViewport();
	}

	struct queueVolume
	{
		queueVolume( def_light_t* l, int offset_data, int offset_sampler )
		{
			dataoffset    = offset_data;
			sampleroffset = offset_sampler;
			pLight        = l;
		};

		int          dataoffset;
		int          sampleroffset;
		def_light_t* pLight;
	};

	static ConVarRef building_cubemaps_ref( "building_cubemaps" );
	const bool bStencilSkySkip = ( CurrentViewID() == VIEW_MAIN && ( !building_cubemaps_ref.IsValid() || !building_cubemaps_ref.GetBool() ) );
	const bool bUseScissor = r_deferred_light_scissor.GetBool() && view.width > 0 && view.height > 0;
	const int iFullArea95 = (int)( (int64)view.width * (int64)view.height * 95 / 100 );
	VMatrix matW2V, matV2P, matWorldToProj, matW2Px;
	if ( bUseScissor )
		render->GetMatricesForView( view, &matW2V, &matV2P, &matWorldToProj, &matW2Px );

	for ( int i = 0; i < iNumLightTypes; i++ )
	{
		if ( SortLightsByComboType( *( lightTypes[i].lightVecFullscreen ),
		                            lightsShadowedCookied, lightsShadowed, lightsCookied, lightsSimple ) )
		{
			while ( lightsShadowedCookied.Count() > 0 || lightsShadowed.Count() > 0 ||
				lightsCookied.Count() > 0 || lightsSimple.Count() > 0 )
			{
				int drawShadowedCookied = Min( MAX_LIGHTS_SHADOWEDCOOKIE, lightsShadowedCookied.Count() );
				int drawShadowed        = Min( MAX_LIGHTS_SHADOWED, lightsShadowed.Count() );
				int drawCookied         = Min( MAX_LIGHTS_COOKIE, lightsCookied.Count() );
				int drawSimple          = Min( MAX_LIGHTS_SIMPLE, lightsSimple.Count() );

				int numRows = ( drawShadowedCookied * lightTypes[i].constCount_advanced +
					drawShadowed * lightTypes[i].constCount_advanced +
					drawCookied * lightTypes[i].constCount_advanced +
					drawSimple * lightTypes[i].constCount_simple );

				int memToAlloc = 4 * numRows;

				Assert( memToAlloc > 0 );

				lightDataCommon_t* pFlLightDataBlock = new lightDataCommon_t( memToAlloc );

				Assert( pFlLightDataBlock != NULL && pFlLightDataBlock->pFlData != NULL );

				if ( pFlLightDataBlock != NULL )
				{
					static CUtlVector<def_light_t*> commitableLights;
					static CUtlVector<queueVolume>  volumeLights;

					commitableLights.AddMultipleToTail( drawShadowedCookied, lightsShadowedCookied.Base() );
					commitableLights.AddMultipleToTail( drawShadowed, lightsShadowed.Base() );
					commitableLights.AddMultipleToTail( drawCookied, lightsCookied.Base() );
					commitableLights.AddMultipleToTail( drawSimple, lightsSimple.Base() );

					float* pFlWriter = pFlLightDataBlock->pFlData;

					FOR_EACH_VEC_FAST( def_light_t*, commitableLights, l )
					{
						pFlWriter += WriteLight( l, pFlWriter ) * 4;
					}
					FOR_EACH_VEC_FAST_END

					Assert( pFlWriter - pFlLightDataBlock->pFlData == memToAlloc );

					iPassesDrawnFullscreen[i]++;

					//JACK: Here we can use the MAX_LIGHTS_X macros to mean the max light textures to use
					//		and render multiple lower LOD lights to the same texture, will need to commit the
					//		number of lights to draw, light sample lod, and texture id,

					for ( int iShadowed = 0; iShadowed < ( drawShadowedCookied + drawShadowed ); iShadowed++ )
					{
						def_light_t* pLight = commitableLights[iShadowed];
						pCaller->DrawLightShadowView( view, iShadowed, pLight );

						if ( pLight->HasVolumetrics() && ( pLight->iFlags & DEFLIGHT_SHADOW_ENABLED ) != 0 )
						{
							const int iDataOffset	 = iShadowed * lightTypes[i].constCount_advanced * 4;
							const int iSamplerOffset = iShadowed;

							volumeLights.AddToTail( queueVolume( pLight, iDataOffset, iSamplerOffset ) );
						}
					}

					bool bBatchScissor = false;
					bool bBatchEmpty = false;
					int nValidRects = 0;
					int scX0 = view.x + view.width, scY0 = view.y + view.height, scX1 = view.x, scY1 = view.y;
					if ( bUseScissor && commitableLights.Count() > 0 )
					{
						bBatchScissor = true;
						FOR_EACH_VEC_FAST( def_light_t*, commitableLights, l )
						{
							int lx0, ly0, lx1, ly1;
							if ( !ComputeLightScissorRect( view, matWorldToProj, l->bounds_min_naive, l->bounds_max_naive, l->IsSpot(), l->pos, l->ang, l->flRadius, l->GetFOV(), lx0, ly0, lx1, ly1 ) )
							{
								bBatchScissor = false;
								break;
							}
							if ( lx1 <= lx0 || ly1 <= ly0 )
								continue;
							nValidRects++;
							scX0 = Min( scX0, lx0 );
							scY0 = Min( scY0, ly0 );
							scX1 = Max( scX1, lx1 );
							scY1 = Max( scY1, ly1 );
						}
						FOR_EACH_VEC_FAST_END
						if ( bBatchScissor && nValidRects == 0 )
						{
							bBatchEmpty = true;
							bBatchScissor = false;
						}
						else if ( bBatchScissor && ( scX1 <= scX0 || scY1 <= scY0 || ( scX1 - scX0 ) * ( scY1 - scY0 ) >= iFullArea95 ) )
						{
							bBatchScissor = false;
						}
					}

					commitableLights.RemoveAll();

					pFlLightDataBlock->numRows            = numRows;
					pFlLightDataBlock->numShadowedCookied = drawShadowedCookied;
					pFlLightDataBlock->numShadowed        = drawShadowed;
					pFlLightDataBlock->numCookied         = drawCookied;
					pFlLightDataBlock->numSimple          = drawSimple;
					QUEUE_FIRE( CommitLightData_Common, pFlLightDataBlock );

					iDrawnShadowed += drawShadowedCookied + drawShadowed;
					iDrawnCookied += drawShadowedCookied + drawCookied;
					iDrawnSimple += drawSimple;

					static CUtlVector<def_light_t*> cookiedLights;
					if ( drawShadowedCookied > 0 )
						cookiedLights.AddMultipleToTail( drawShadowedCookied, lightsShadowedCookied.Base() );
					if ( drawCookied > 0 )
						cookiedLights.AddMultipleToTail( drawCookied, lightsCookied.Base() );

					for ( int iCookied = 0; iCookied < cookiedLights.Count(); iCookied++ )
					{
						ITexture* pCookie = cookiedLights[iCookied]->GetCookieForDraw( iCookied );

						Assert( pCookie != NULL );

						QUEUE_FIRE( CommitTexture_Cookie, iCookied, pCookie );
					}

					cookiedLights.RemoveAll();

					if ( !bBatchEmpty )
					{
						CMatRenderContextPtr pRC( materials );
						if ( bStencilSkySkip )
							SetDeferredSkyStencil( pRC, true );
						if ( bBatchScissor )
							pRC->SetScissorRect( scX0, scY0, scX1, scY1, true );
						DrawLightPassFullscreen( lightTypes[i].pMatPassFullscreen, view.width, view.height );
						if ( bBatchScissor )
							pRC->SetScissorRect( 0, 0, 0, 0, false );
						if ( bStencilSkySkip )
							SetDeferredSkyStencil( pRC, false );
					}

					FOR_EACH_VEC_FAST( queueVolume, volumeLights, entry )
					{
#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
						const float flCameraLightDelta = (view.origin).DistTo(entry.pLight->pos);
						int iVolumeLOD = 4;
						if( flCameraLightDelta < entry.pLight->flVolumeLOD0Dist )
						{
							iVolumeLOD = 0;
						}
						else if( flCameraLightDelta < entry.pLight->flVolumeLOD1Dist )
						{
							iVolumeLOD = 1;
						}
						else if( flCameraLightDelta < entry.pLight->flVolumeLOD2Dist )
						{
							iVolumeLOD = 2;
						}
						else if( flCameraLightDelta < entry.pLight->flVolumeLOD3Dist )
						{
							iVolumeLOD = 3;
						}
#endif
						volumeData_t data;
						data.iDataOffset    = entry.dataoffset;
						data.iSamplerOffset = entry.sampleroffset;
						data.iNumRows       = lightTypes[i].constCount_advanced;
						data.bHasShadow     = entry.pLight->ShouldRenderShadow();
						data.bHasCookie     = entry.pLight->HasCookie() && entry.pLight->IsCookieReady();
#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
					data.iLOD = iVolumeLOD;
#endif
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
						data.iSamples = entry.pLight->iVolumeSamples;
#endif
						QUEUE_FIRE( CommitVolumeData, data );

						DrawVolumePrepass( true, view, entry.pLight );

						CMatRenderContextPtr pRenderContext( materials );
						pRenderContext->PushRenderTargetAndViewport( pVolumBuffer0 );

						DrawLightPassFullscreen( lightTypes[i].pMatVolumeFullscreen,
						                         (float)Max( 1, pVolumBuffer0->GetActualWidth() ),
						                         (float)Max( 1, pVolumBuffer0->GetActualHeight() ) );

						pRenderContext->PopRenderTargetAndViewport();

						iPassesVolumetrics[1]++;
					}
					FOR_EACH_VEC_FAST_END

					volumeLights.RemoveAll();
				}

				lightsShadowedCookied.RemoveMultipleFromHead( drawShadowedCookied );
				lightsShadowed.RemoveMultipleFromHead( drawShadowed );
				lightsCookied.RemoveMultipleFromHead( drawCookied );
				lightsSimple.RemoveMultipleFromHead( drawSimple );
			}
		}
	}

	for ( int i = 0; i < iNumLightTypes; i++ )
	{
#if DEFCFG_EXTRA_SORT
		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->Bind( lightTypes[i].pMatPassWorld );
		pRenderContext->MatrixMode( MATERIAL_MODEL );

		FOR_EACH_VEC_FAST( def_light_t*, (*(lightTypes[i].lightVecWorldSimple)), l )
		{
			if ( l->pMesh_World == NULL )
				continue;

			const bool bCookie = l->HasCookie() && l->IsCookieReady();

			int numRows = bCookie ? lightTypes[i].constCount_advanced : lightTypes[i].constCount_simple;

			int memToAlloc = 4 * numRows;

			Assert( memToAlloc > 0 );

			lightDataCommon_t *pFlLightDataBlock = new lightDataCommon_t( memToAlloc );

			WriteLight( l, pFlLightDataBlock->pFlData );

			pFlLightDataBlock->numRows = lightTypes[i].constCount_simple;
			pFlLightDataBlock->numShadowedCookied = 0;
			pFlLightDataBlock->numShadowed = 0;
			pFlLightDataBlock->numCookied = bCookie ? 1 : 0;
			pFlLightDataBlock->numSimple = 0;
			QUEUE_FIRE( CommitLightData_Common, pFlLightDataBlock );

			if ( !bCookie )
				iDrawnSimple++;

			pRenderContext->PushMatrix();
			pRenderContext->LoadMatrix( l->worldTransform );
			bool bLightScissor = false;
			int lx0 = 0, ly0 = 0, lx1 = 0, ly1 = 0;
			if ( bUseScissor && ComputeLightScissorRect( view, matWorldToProj, l->bounds_min_naive, l->bounds_max_naive, l->IsSpot(), l->pos, l->ang, l->flRadius, l->GetFOV(), lx0, ly0, lx1, ly1 ) )
			{
				if ( lx1 <= lx0 || ly1 <= ly0 )
				{
					pRenderContext->PopMatrix();
					continue;
				}
				if ( ( lx1 - lx0 ) * ( ly1 - ly0 ) < iFullArea95 )
					bLightScissor = true;
			}
			if ( bStencilSkySkip )
				SetDeferredSkyStencil( pRenderContext, true );
			if ( bLightScissor )
				pRenderContext->SetScissorRect( lx0, ly0, lx1, ly1, true );

			l->pMesh_World->Draw();

			if ( bLightScissor )
				pRenderContext->SetScissorRect( 0, 0, 0, 0, false );
			if ( bStencilSkySkip )
				SetDeferredSkyStencil( pRenderContext, false );
			pRenderContext->PopMatrix();

			//ShaderStencilState_t stencilLightVolume;
		//set to reference 1 where draw succeeds
		//pRenderContext->Bind( lightTypes[i].pMatPassWorldStencilStage );
		//pMatPassWorldStencilStage only draws the backface where depth test fails
		//pRenderContext->SetStencilState( stencilLightVolume );
		//l->pMesh_World->Draw();
		//set to only draw where stencil is reference 1, set depth test to nearer
			//pRenderContext->SetStencilState( stencilLightVolume );
		}
		FOR_EACH_VEC_FAST_END

		FOR_EACH_VEC_FAST( def_light_t*, (*(lightTypes[i].lightVecWorldAdvanced)), l )
		{
			if ( l->pMesh_World == NULL )
				continue;

			const bool bShadow = l->ShouldRenderShadow();
			const bool bCookie = l->HasCookie() && l->IsCookieReady();
			const bool bVolumetrics = l->HasVolumetrics() && bShadow;

			const bool bAdvanced = ( bShadow || bCookie );

			int numRows = bAdvanced ? lightTypes[i].constCount_advanced : lightTypes[i].constCount_simple;
			int memToAlloc = 4 * numRows;

			Assert( memToAlloc > 0 );

			lightDataCommon_t *pFlLightDataBlock = new lightDataCommon_t( memToAlloc );

			WriteLight( l, pFlLightDataBlock->pFlData );

			if ( bShadow )
			{
				pCaller->DrawLightShadowView( view, 0, l );

				iDrawnShadowed++;
			}

			pFlLightDataBlock->numRows = numRows;
			pFlLightDataBlock->numShadowedCookied = ( bShadow && bCookie ) ? 1 : 0;
			pFlLightDataBlock->numShadowed = ( bShadow && !bCookie ) ? 1 : 0;
			pFlLightDataBlock->numCookied = ( !bShadow && bCookie ) ? 1 : 0;
			pFlLightDataBlock->numSimple = bAdvanced ? 0 : 1;
			QUEUE_FIRE( CommitLightData_Common, pFlLightDataBlock );

			if ( bCookie )
			{
				ITexture* pCookie = l->GetCookieForDraw();
				Assert( pCookie != NULL );
				QUEUE_FIRE( CommitTexture_Cookie, 0, pCookie );

				iDrawnCookied++;
			}

			if ( !bShadow && !bCookie )
				iDrawnSimple++;

			pRenderContext->MatrixMode( MATERIAL_MODEL );
			pRenderContext->PushMatrix();
			pRenderContext->LoadMatrix( l->worldTransform );
			pRenderContext->Bind( lightTypes[i].pMatPassWorld );

			//ShaderStencilState_t stencilLightVolume;
		//set to reference 1 where draw succeeds
		//pRenderContext->Bind( lightTypes[i].pMatPassWorldStencilStage );
		//pMatPassWorldStencilStage only draws the backface where depth test fails
		//pRenderContext->SetStencilState( stencilLightVolume );
		//l->pMesh_World->Draw();
		//set to only draw where stencil is reference 1, set depth test to nearer
			//pRenderContext->SetStencilState( stencilLightVolume );

			bool bLightScissor = false;
			int lx0 = 0, ly0 = 0, lx1 = 0, ly1 = 0;
			if ( bUseScissor && ComputeLightScissorRect( view, matWorldToProj, l->bounds_min_naive, l->bounds_max_naive, l->IsSpot(), l->pos, l->ang, l->flRadius, l->GetFOV(), lx0, ly0, lx1, ly1 ) )
			{
				if ( lx1 <= lx0 || ly1 <= ly0 )
				{
					pRenderContext->MatrixMode( MATERIAL_MODEL );
					pRenderContext->PopMatrix();
					continue;
				}
				if ( ( lx1 - lx0 ) * ( ly1 - ly0 ) < iFullArea95 )
					bLightScissor = true;
			}
			if ( bStencilSkySkip )
				SetDeferredSkyStencil( pRenderContext, true );
			if ( bLightScissor )
				pRenderContext->SetScissorRect( lx0, ly0, lx1, ly1, true );

			l->pMesh_World->Draw();

			if ( bLightScissor )
				pRenderContext->SetScissorRect( 0, 0, 0, 0, false );
			if ( bStencilSkySkip )
				SetDeferredSkyStencil( pRenderContext, false );

			if ( bVolumetrics )
			{
				Assert( m_bDrawVolumetrics );
				Assert( l->pMesh_Volumetrics != NULL );

#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
				const float flCameraLightDelta = (view.origin).DistTo(l->pos);
				int iVolumeLOD = 4;
				if( flCameraLightDelta < l->flVolumeLOD0Dist )
				{
					iVolumeLOD = 0;
				}
				else if( flCameraLightDelta < l->flVolumeLOD1Dist )
				{
					iVolumeLOD = 1;
				}
				else if( flCameraLightDelta < l->flVolumeLOD2Dist )
				{
					iVolumeLOD = 2;
				}
				else if( flCameraLightDelta < l->flVolumeLOD3Dist )
				{
					iVolumeLOD = 3;
				}
#endif

				volumeData_t data;
				data.iDataOffset = 0;
				data.iSamplerOffset = 0;
				data.iNumRows = lightTypes[i].constCount_advanced;
				data.bHasShadow = bShadow;
				data.bHasCookie = bCookie;
#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
				data.iLOD = iVolumeLOD;
#endif
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
				data.iSamples = l->iVolumeSamples;
#endif
				QUEUE_FIRE( CommitVolumeData, data );

				DrawVolumePrepass( false, view, l );

				pRenderContext->PushRenderTargetAndViewport( pVolumBuffer0 );

				pRenderContext->Bind( lightTypes[i].pMatVolumeWorld );
				l->pMesh_Volumetrics->Draw();

				pRenderContext->PopRenderTargetAndViewport();

				iPassesVolumetrics[0]++;
			}

			pRenderContext->MatrixMode( MATERIAL_MODEL );
			pRenderContext->PopMatrix();
		}
		FOR_EACH_VEC_FAST_END

		pRenderContext.SafeRelease();
#else
		FOR_EACH_VEC_FAST( def_light_t*, (*(lightTypes[i].lightVecWorld)), l )
		{
			if ( l->pMesh_World == NULL )
				continue;

			const bool bShadow      = l->ShouldRenderShadow();
			const bool bCookie      = l->HasCookie() && l->IsCookieReady();
			const bool bVolumetrics = l->HasVolumetrics() && ( l->iFlags & DEFLIGHT_SHADOW_ENABLED ) != 0 && bShadow && l->pMesh_Volumetrics != NULL;

			const bool bAdvanced = ( bShadow || bCookie );

			int numRows    = bAdvanced ? lightTypes[i].constCount_advanced : lightTypes[i].constCount_simple;
			int memToAlloc = 4 * numRows;

			Assert( memToAlloc > 0 );

			lightDataCommon_t* pFlLightDataBlock = new lightDataCommon_t( memToAlloc );

			WriteLight( l, pFlLightDataBlock->pFlData );

			if ( bShadow )
			{
				pCaller->DrawLightShadowView( view, 0, l );

				iDrawnShadowed++;
			}

			pFlLightDataBlock->numRows            = numRows;
			pFlLightDataBlock->numShadowedCookied = ( bShadow && bCookie ) ? 1 : 0;
			pFlLightDataBlock->numShadowed        = ( bShadow && !bCookie ) ? 1 : 0;
			pFlLightDataBlock->numCookied         = ( !bShadow && bCookie ) ? 1 : 0;
			pFlLightDataBlock->numSimple          = bAdvanced ? 0 : 1;
			QUEUE_FIRE( CommitLightData_Common, pFlLightDataBlock );

			if ( bCookie )
			{
				ITexture* pCookie = l->GetCookieForDraw();
				Assert( pCookie != NULL );
				QUEUE_FIRE( CommitTexture_Cookie, 0, pCookie );

				iDrawnCookied++;
			}

			if ( !bShadow && !bCookie )
				iDrawnSimple++;

			CMatRenderContextPtr pRenderContext( materials );
			pRenderContext->MatrixMode( MATERIAL_MODEL );
			pRenderContext->PushMatrix();
			pRenderContext->LoadMatrix( l->worldTransform );
			pRenderContext->Bind( lightTypes[i].pMatPassWorld );

			//ShaderStencilState_t stencilLightVolume;
			//set to reference 1 where draw succeeds
			//pRenderContext->Bind( lightTypes[i].pMatPassWorldStencilStage );
			//pMatPassWorldStencilStage only draws the backface where depth test fails
			//pRenderContext->SetStencilState( stencilLightVolume );
			//l->pMesh_World->Draw();
			//set to only draw where stencil is reference 1, set depth test to nearer
			//pRenderContext->SetStencilState( stencilLightVolume );

			bool bLightScissor = false;
			int lx0 = 0, ly0 = 0, lx1 = 0, ly1 = 0;
			if ( bUseScissor && ComputeLightScissorRect( view, matWorldToProj, l->bounds_min_naive, l->bounds_max_naive, l->IsSpot(), l->pos, l->ang, l->flRadius, l->GetFOV(), lx0, ly0, lx1, ly1 ) )
			{
				if ( lx1 <= lx0 || ly1 <= ly0 )
				{
					pRenderContext->MatrixMode( MATERIAL_MODEL );
					pRenderContext->PopMatrix();
					continue;
				}
				if ( ( lx1 - lx0 ) * ( ly1 - ly0 ) < iFullArea95 )
					bLightScissor = true;
			}
			if ( bStencilSkySkip )
				SetDeferredSkyStencil( pRenderContext, true );
			if ( bLightScissor )
				pRenderContext->SetScissorRect( lx0, ly0, lx1, ly1, true );

			l->pMesh_World->Draw();

			if ( bLightScissor )
				pRenderContext->SetScissorRect( 0, 0, 0, 0, false );
			if ( bStencilSkySkip )
				SetDeferredSkyStencil( pRenderContext, false );

			if ( bVolumetrics )
			{
				Assert( m_bDrawVolumetrics );
				Assert( l->pMesh_Volumetrics != NULL );

#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
			const float flCameraLightDelta = (view.origin).DistTo(l->pos);
			int iVolumeLOD = 4;
			if( flCameraLightDelta < l->flVolumeLOD0Dist )
			{
				iVolumeLOD = 0;
			}
			else if( flCameraLightDelta < l->flVolumeLOD1Dist )
			{
				iVolumeLOD = 1;
			}
			else if( flCameraLightDelta < l->flVolumeLOD2Dist )
			{
				iVolumeLOD = 2;
			}
			else if( flCameraLightDelta < l->flVolumeLOD3Dist )
			{
				iVolumeLOD = 3;
			}
#endif

				volumeData_t data;
				data.iDataOffset    = 0;
				data.iSamplerOffset = 0;
				data.iNumRows       = lightTypes[i].constCount_advanced;
				data.bHasShadow     = bShadow;
				data.bHasCookie     = bCookie;
#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
			data.iLOD = iVolumeLOD;
#endif
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
				data.iSamples = l->iVolumeSamples;
#endif
				#pragma warning(suppress: 4456)
				QUEUE_FIRE( CommitVolumeData, data );

				DrawVolumePrepass( false, view, l );

				pRenderContext->PushRenderTargetAndViewport( pVolumBuffer0 );

				pRenderContext->Bind( lightTypes[i].pMatVolumeWorld );
				l->pMesh_Volumetrics->Draw();

				pRenderContext->PopRenderTargetAndViewport();

				iPassesVolumetrics[0]++;
			}

			pRenderContext->MatrixMode( MATERIAL_MODEL );
			pRenderContext->PopMatrix();
			pRenderContext.SafeRelease();
		}
		FOR_EACH_VEC_FAST_END
#endif
	}

	if ( r_deferred_light_stats.GetBool() )
	{
		Assert( iNumLightTypes == 2 );

		const char* pszFilterName = "UNKNOWN FILTER";
		const char* pszProfile    = "HARDWARE";

#if SHADOWMAPPING_USE_COLOR
		pszProfile = "SOFTWARE";
#endif

		switch ( SHADOWMAPPING_METHOD )
		{
		case SHADOWMAPPING_DEPTH_COLOR__RAW:
		case SHADOWMAPPING_DEPTH_STENCIL__RAW:
			pszFilterName = "RAW";
			break;
		case SHADOWMAPPING_DEPTH_STENCIL__3X3_GAUSSIAN:
			pszFilterName = "3x3 GAUSS";
			break;
		case SHADOWMAPPING_DEPTH_COLOR__4X4_SOFTWARE_BILINEAR_BOX:
			pszFilterName = "4x4 BOX";
			break;
		case SHADOWMAPPING_DEPTH_COLOR__4X4_SOFTWARE_BILINEAR_GAUSSIAN:
			pszFilterName = "4x4 GAUSS";
			break;
		case SHADOWMAPPING_DEPTH_COLOR__5X5_SOFTWARE_BILINEAR_GAUSSIAN:
		case SHADOWMAPPING_DEPTH_STENCIL__5X5_GAUSSIAN:
			pszFilterName = "5x5 GAUSS";
			break;
		case SHADOWMAPPING_DEPTH_COLOR__PCSS_4X4_PCF_4X4:
			pszFilterName = "PCSS 4x4 PCF 4x4";
			break;
		default:
			Assert(0); // add filter name to this switch case
		}

		engine->Con_NPrintf( 17, "STATS - RENDERING" );
		engine->Con_NPrintf( 18, "Fullscreen passes - point: %i, spot: %i, total: %i",
		                     iPassesDrawnFullscreen[0], iPassesDrawnFullscreen[1],
		                     iPassesDrawnFullscreen[0] + iPassesDrawnFullscreen[1] );
		engine->Con_NPrintf( 19, "Volumetric passes - world: %i, fullscreen: %i",
		                     iPassesVolumetrics[0], iPassesVolumetrics[1] );
		engine->Con_NPrintf( 20, "Stats drawn - simple: %i, shadows: %i, cookies: %i", iDrawnSimple, iDrawnShadowed,
		                     iDrawnCookied );
		const int spotRes = GetShadowResolution_Spot();
		const int pointFaceRes = GetShadowResolution_Point();
		const bool bLegacyPoint = r_deferred_shadowpoint_legacy.GetBool();
		const int pointAtlasW = bLegacyPoint ? pointFaceRes : pointFaceRes * 3;
		const int pointAtlasH = pointFaceRes * 2;
		const float flDitherTexels = r_deferred_shadow_dither_strength.IsValid() ? r_deferred_shadow_dither_strength.GetFloat() : 0.0f;
		engine->Con_NPrintf( 21, "Shadow RT: CSM=%dx%d  Spot=%dx%d  Point=%dx%d  Dither=%.2f tex",
			CSM_COMP_RES_X, CSM_COMP_RES_Y,
			spotRes, spotRes,
			pointAtlasW, pointAtlasH,
			flDitherTexels );
		engine->Con_NPrintf( 22, "Shadow mapping filter profile: %s - %s", pszProfile, pszFilterName );
	}
}

bool CLightingManager::RenderVolumetrics( const CViewSetup& view, bool bSkipBlend, bool bSubmerged, float &shaftFade )
{
	shaftFade = 0.0f;
	ITexture* pVolumBuffer0 = GetDefRT_VolumetricsBuffer( 0 );
	ITexture* pVolumBuffer1 = GetDefRT_VolumetricsBuffer( 1 );

	CMatRenderContextPtr pRenderContext( materials );

	// HL2RPM: raymarched sun/moon volumetric shafts through the atmosphere (see weather_render).
	// Skip clear dry nights looking away from the moon AND opaque heavy rain/storm overcast decks
	// where direct sun is dimmed to <=0.08 behind 95%+ dark clouds (sub-1/255 contribution; keeps local lamp volumetrics & sunbreaks intact!).
	bool bSunShafts = false;
	if ( !bSubmerged && WeatherRender_GetSunShaftQuality() > 0 && WeatherRender_IsShaftsVisible() && GetWeatherSystem()->IsActive() && GetGlobalLight() )
	{
		const lightData_Global_t globalState = GetGlobalLight()->GetState();
		const WeatherParams_t &wp = GetWeatherSystem()->GetParams();
		const float flDiffMax = Max( globalState.diff.x, Max( globalState.diff.y, globalState.diff.z ) );
		const float flNightFade = WeatherRender_GetSunShaftNightFade( view );
		const bool bHeavyOvercastOpaque = r_weather_sunshafts_overcast_cull.GetBool()
			&& ( wp.flCloudCoverage >= 0.93f )
			&& ( wp.flCloudDarkness >= 0.45f )
			&& ( ( wp.flSunIntensity * wp.flVolumetricDensity ) < 0.025f );
		const bool bHasDensity = ( wp.flVolumetricDensity > 0.001f ) && ( flNightFade > 0.001f ) && !bHeavyOvercastOpaque && ( flDiffMax > 0.005f );
		bSunShafts = bHasDensity && globalState.bEnabled && globalState.bShadow;
	}

	static ConVarRef cl_weather_debug( "cl_weather_debug" );
	if ( cl_weather_debug.IsValid() && cl_weather_debug.GetBool() )
	{
		static float s_flNext = 0.0f;
		if ( gpGlobals->realtime > s_flNext )
		{
			s_flNext = gpGlobals->realtime + 1.0f;
			const lightData_Global_t dbgState = GetGlobalLight() ? GetGlobalLight()->GetState() : lightData_Global_t();
			Msg( "[volumetrics] shafts %d (quality %d, active %d, vol %.2f, light en %d sh %d) volumetrics %d\n",
				bSunShafts ? 1 : 0, WeatherRender_GetSunShaftQuality(), GetWeatherSystem()->IsActive() ? 1 : 0,
				GetWeatherSystem()->GetParams().flVolumetricDensity, dbgState.bEnabled ? 1 : 0, dbgState.bShadow ? 1 : 0,
				m_bDrawVolumetrics ? 1 : 0 );
		}
	}

	if ( !m_bDrawVolumetrics && !bSunShafts )
		return false;

	if ( bSunShafts )
	{
		GPUPROF_SCOPE( "vol_sun" );
		// Depth-layered sunlight has already been resolved into the scene.
		bSunShafts = WeatherRender_SunShafts( view, pVolumBuffer0, !m_bDrawVolumetrics, shaftFade );
		if ( !m_bDrawVolumetrics && !bSunShafts )
			return false;
	}

	const bool doBlur = r_deferred_volumetrics_blur.GetBool() && ( m_bDrawVolumetrics || bSunShafts );
	if ( doBlur )
	{
		GPUPROF_SCOPE( "vol_blur" );
		const int vw = Max( 1, pVolumBuffer0->GetActualWidth() );
		const int vh = Max( 1, pVolumBuffer0->GetActualHeight() );
		pRenderContext->PushRenderTargetAndViewport( pVolumBuffer1 );
		pRenderContext->DrawScreenSpaceRectangle( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_BLUR_G6_X ),
		                                          0, 0, vw, vh,
		                                          0, 0, vw - 1, vh - 1,
		                                          vw, vh );
		pRenderContext->PopRenderTargetAndViewport();

		pRenderContext->PushRenderTargetAndViewport( pVolumBuffer0 );
		pRenderContext->DrawScreenSpaceRectangle( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_BLUR_G6_Y ),
		                                          0, 0, vw, vh,
		                                          0, 0, vw - 1, vh - 1,
		                                          vw, vh );
		pRenderContext->PopRenderTargetAndViewport();
	}

	if ( !bSkipBlend )
	{
		GPUPROF_SCOPE( "vol_blend" );
		pRenderContext->DrawScreenSpaceRectangle( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_VOLUME_BLEND ),
		                                          view.x, view.y, view.width, view.height,
		                                          0, 0, view.width - 1, view.height - 1,
		                                          view.width, view.height );
	}
	return true;
}

void CLightingManager::DoSceneDebug()
{
	if ( !r_deferred_light_stats.GetBool() )
		return;

#if DEBUG
	if ( r_deferred_light_stats.GetInt() >= 2 )
	{
		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->ClearBuffers( false, true );

		DebugLights_Draw_DebugMeshes();
	}
#endif

	engine->Con_NPrintf( 10, "Total deferred lights: %i", m_hDeferredLights.Count() );
	engine->Con_NPrintf( 11, "lights rendered: %i", m_hRenderLights.Count() );
	if ( GetGlobalLight() )
	{
		const lightData_Global_t state = GetGlobalLight()->GetState();
		engine->Con_NPrintf( 12, "global: enabled=%d shadow=%d diff=%.3f amb=%.3f",
			state.bEnabled ? 1 : 0,
			state.bShadow ? 1 : 0,
			state.diff.AsVector3D().Length(),
			state.ambh.AsVector3D().Length() );
	}
	else
	{
		engine->Con_NPrintf( 12, "global: none" );
	}
	engine->Con_NPrintf( 13, "STATS - SORTING" );
	engine->Con_NPrintf( 14, "lights point - world: %i, fullscreen: %i",
	                     m_hPreSortedLights[LSORT_POINT_WORLD].Count(),
	                     m_hPreSortedLights[LSORT_POINT_FULLSCREEN].Count() );
	engine->Con_NPrintf( 15, "lights spot - world: %i, fullscreen: %i",
	                     m_hPreSortedLights[LSORT_SPOT_WORLD].Count(), m_hPreSortedLights[LSORT_SPOT_FULLSCREEN].Count() );
}

void CLightingManager::DebugLights_Draw_Boundingboxes()
{
	FOR_EACH_VEC_FAST( def_light_t*, m_hDeferredLights, l )
	{
		const bool bVisible = m_hRenderLights.HasElement( l );

		Color cFace = bVisible ? Color( 32, 196, 64, 16 ) : Color( 196, 64, 32, 16 );
		Color cEdge = Color( cFace[0] * 0.5f, cFace[1] * 0.5f, cFace[2] * 0.5f, 255.0f );

		debugoverlay->AddBoxOverlay2( vec3_origin,
		                              l->bounds_min,
		                              l->bounds_max,
		                              vec3_angle,
		                              cFace, cEdge, -1.0f );

		debugoverlay->AddBoxOverlay2( vec3_origin,
		                              l->bounds_min_naive,
		                              l->bounds_max_naive,
		                              vec3_angle,
		                              Color( 32, 64, 96, 16 ),
		                              Color( 32, 64, 96, 255 ), -1.0f );
	}
	FOR_EACH_VEC_FAST_END
}

void CLightingManager::DumpLights() const
{
	int numPoint = 0;
	int numSpot = 0;
	int numShadow = 0;
	int numCookie = 0;

	Msg( "Deferred lights total: %d\n", m_hDeferredLights.Count() );

	for ( int i = 0; i < m_hDeferredLights.Count(); ++i )
	{
		def_light_t *l = m_hDeferredLights[ i ];
		const bool bSpot = l->IsSpot();
		const bool bShadow = l->ShouldRenderShadow();
		const bool bCookie = l->HasCookie();

		if ( bSpot )
			numSpot++;
		else
			numPoint++;

		if ( bShadow )
			numShadow++;
		if ( bCookie )
			numCookie++;

		float innerDeg = 0.0f;
		float outerDeg = 0.0f;
		if ( bSpot )
		{
			innerDeg = SPOT_RAD_TO_DEGREE( l->flSpotCone_Inner );
			outerDeg = SPOT_RAD_TO_DEGREE( l->flSpotCone_Outer );
		}

		Msg( "  %s pos=(%.1f %.1f %.1f) rad=%.1f power=%.2f shadow=%d cookie=%d cone=(%.1f %.1f) flags=0x%x budget=%d(%.2f) shadowdist=%d+%d col=(%.2f %.2f %.2f)\n",
			bSpot ? "spot " : "point",
			XYZ( l->pos ),
			l->flRadius,
			l->flFalloffPower,
			bShadow ? 1 : 0,
			bCookie ? 1 : 0,
			innerDeg,
			outerDeg,
			l->iFlags,
			l->bBudgetShadow ? 1 : 0,
			l->flBudgetFade,
			l->iShadow_Dist,
			l->iShadow_Range,
			XYZ( l->col_diffuse ) );
	}

	Msg( "Deferred lights summary: point=%d spot=%d shadow=%d cookie=%d\n", numPoint, numSpot, numShadow, numCookie );
}

void CLightingManager::ProfileShadowPresets() const
{
	static const char *s_QualityNames[] = { "Very Low", "Low", "Medium", "High", "Very High", "Ultra" };
	const int pointSpotQuality = clamp( r_deferred_shadow_quality_pointspot.GetInt(), 0, 5 );
	const int csmQuality = clamp( r_csm_quality.GetInt(), 0, 5 );

	const int spotRes = GetShadowResolution_Spot();
	const int pointFaceRes = GetShadowResolution_Point();
	const bool bLegacyPoint = r_deferred_shadowpoint_legacy.GetBool();
	const int pointAtlasW = bLegacyPoint ? pointFaceRes : pointFaceRes * 3;
	const int pointAtlasH = pointFaceRes * 2;

	int numShadowPoint = 0;
	int numShadowSpot = 0;

	FOR_EACH_VEC_FAST( def_light_t* const, m_hRenderLights, l )
	{
		if ( !l->ShouldRenderShadow() )
			continue;

		if ( l->iLighttype == DEFLIGHTTYPE_POINT )
			numShadowPoint++;
		else if ( l->iLighttype == DEFLIGHTTYPE_SPOT )
			numShadowSpot++;
	}
	FOR_EACH_VEC_FAST_END

	const int64 texelsSpotPerLight = (int64)spotRes * (int64)spotRes;
	const int64 texelsPointPerLight = (int64)pointAtlasW * (int64)pointAtlasH;
	const int64 texelsSpotTotal = texelsSpotPerLight * numShadowSpot;
	const int64 texelsPointTotal = texelsPointPerLight * numShadowPoint;

	Msg( "Shadow profile:\n" );
	Msg( "  CSM quality=%d (%s)\n", csmQuality, s_QualityNames[csmQuality] );
	Msg( "  Point/Spot quality=%d (%s)\n", pointSpotQuality, s_QualityNames[pointSpotQuality] );
	Msg( "  Point shadow mode=%s\n", bLegacyPoint ? "legacy_dual_paraboloid" : "cube_atlas" );
	Msg( "  Spot shadow map=%dx%d, texels/light=%I64d\n", spotRes, spotRes, texelsSpotPerLight );
	Msg( "  Point shadow map=%dx%d, texels/light=%I64d\n", pointAtlasW, pointAtlasH, texelsPointPerLight );
	Msg( "  Active shadowed point=%d, spot=%d\n", numShadowPoint, numShadowSpot );
	Msg( "  Total texels this frame: point=%I64d, spot=%I64d, combined=%I64d\n",
		texelsPointTotal,
		texelsSpotTotal,
		texelsPointTotal + texelsSpotTotal );
}

CON_COMMAND( r_deferred_dump_lights, "" )
{
	if ( GetLightingManager() )
		GetLightingManager()->DumpLights();
}

void CLightingManager::FillReflectLights( const Vector &vecRefOrigin, const Vector &vecRefFwd, reflectLightsData_t &out )
{
	out.iCount = 0;

	struct Cand_t
	{
		def_light_t *pLight;
		float flScore;
		float flMasterFade;
	};
	// Keep top MAX_REFLECT_LIGHTS directly across ALL lights in the map (never drop lights > 128!)
	Cand_t cands[ MAX_REFLECT_LIGHTS ];
	int nCands = 0;

	auto ConsiderLight = [&]( def_light_t *l )
	{
		if ( !l || l->flRadius <= 1.0f )
			return;
		if ( !( l->iFlags & DEFLIGHT_ENABLED ) )
			return;
		if ( !l->IsPoint() && !l->IsSpot() )
			return;

		const float flDist = ( l->pos - vecRefOrigin ).Length();
		float flDistFade = 1.0f;
		if ( l->iVisible_Dist > 0 )
			flDistFade = 1.0f - clamp( ( flDist - (float)l->iVisible_Dist ) / Max( (float)l->iVisible_Range, 1.0f ), 0.0f, 1.0f );
		else if ( flDist > l->flRadius + 3000.0f )
			return;

		const float flStyle = DoLightStyle( l );
		const float flMasterFade = flStyle * flDistFade;
		if ( flMasterFade <= 0.002f )
			return;

		const float flLum = ( l->col_diffuse.x * 0.30f + l->col_diffuse.y * 0.59f + l->col_diffuse.z * 0.11f
			+ ( l->col_ambient.x * 0.30f + l->col_ambient.y * 0.59f + l->col_ambient.z * 0.11f ) * 0.5f ) * flMasterFade;
		if ( flLum <= 0.002f )
			return;

		// Favor lights ahead of the camera and nearby bright lamps that illuminate reflected facades
		const Vector vecDir = ( l->pos - vecRefOrigin ) / Max( flDist, 1.0f );
		const float flAhead = 0.65f + 0.35f * clamp( DotProduct( vecDir, vecRefFwd ), -1.0f, 1.0f );
		const float flScore = flLum * flAhead * ( l->flRadius / Max( flDist + 128.0f, 128.0f ) );

		if ( nCands < MAX_REFLECT_LIGHTS )
		{
			cands[ nCands ].pLight = l;
			cands[ nCands ].flScore = flScore;
			cands[ nCands ].flMasterFade = flMasterFade;
			nCands++;
		}
		else
		{
			int iMin = 0;
			for ( int k = 1; k < MAX_REFLECT_LIGHTS; k++ )
			{
				if ( cands[k].flScore < cands[iMin].flScore )
					iMin = k;
			}
			if ( flScore > cands[iMin].flScore )
			{
				cands[ iMin ].pLight = l;
				cands[ iMin ].flScore = flScore;
				cands[ iMin ].flMasterFade = flMasterFade;
			}
		}
	};

	// m_hDeferredLights already includes all active temp lights added via AddTempLight()
	if ( m_bDrawWorldLights )
	{
		for ( int i = 0; i < m_hDeferredLights.Count(); i++ )
			ConsiderLight( m_hDeferredLights[i] );
	}

	// Partial selection sort for top MAX_REFLECT_LIGHTS brightest/nearest lights
	const int nTake = Min( nCands, MAX_REFLECT_LIGHTS );
	for ( int i = 0; i < nTake; i++ )
	{
		int iBest = i;
		for ( int j = i + 1; j < nCands; j++ )
		{
			if ( cands[j].flScore > cands[iBest].flScore )
				iBest = j;
		}
		if ( iBest != i )
			V_swap( cands[i], cands[iBest] );

		def_light_t *l = cands[i].pLight;
		const float flFade = cands[i].flMasterFade;
		const Vector colDiff = l->col_diffuse * flFade;
		const Vector colAmb = l->col_ambient * flFade;

		reflectLight_t &dst = out.lights[ out.iCount++ ];
		dst.posRadius.Init( l->pos.x, l->pos.y, l->pos.z, l->flRadius );
		dst.diffPower.Init( colDiff.x, colDiff.y, colDiff.z, l->flFalloffPower );
		if ( l->IsSpot() )
		{
			Vector vecFwd;
			AngleVectors( l->ang, &vecFwd );
			const Vector vecBack = -vecFwd;
			dst.ambAux.Init( colAmb.x, colAmb.y, colAmb.z, l->flSpotCone_Outer );
			dst.spotDirInner.Init( vecBack.x, vecBack.y, vecBack.z, l->flSpotCone_Inner );
		}
		else
		{
			dst.ambAux.Init( colAmb.x, colAmb.y, colAmb.z, l->flReachParam );
			dst.spotDirInner.Init( 0.0f, 0.0f, 0.0f, -2.0f );
		}
	}
}

CON_COMMAND( r_deferred_shadow_profile_pointspot, "" )
{
	if ( GetLightingManager() )
		GetLightingManager()->ProfileShadowPresets();
}

CON_COMMAND( r_deferred_dump_global, "" )
{
	if ( !GetGlobalLight() )
	{
		Msg( "Global light: none\n" );
		return;
	}

	const lightData_Global_t state = GetGlobalLight()->GetState();
	Msg( "Global light: enabled=%d shadow=%d dir=(%.3f %.3f %.3f) diff=(%.3f %.3f %.3f) ambh=(%.3f %.3f %.3f) ambl=(%.3f %.3f %.3f)\n",
		state.bEnabled ? 1 : 0,
		state.bShadow ? 1 : 0,
		XYZ( state.vecLight.AsVector3D() ),
		XYZ( state.diff.AsVector3D() ),
		XYZ( state.ambh.AsVector3D() ),
		XYZ( state.ambl.AsVector3D() ) );

	ITexture *pCSM = GetShadowDepthRT_Ortho( 0 );
	if ( !pCSM )
	{
		Msg( "CSM texture: null\n" );
		return;
	}

	Msg( "CSM texture: %s %dx%d\n", pCSM->GetName(), pCSM->GetActualWidth(), pCSM->GetActualHeight() );

	ITexture *pSceneRT = GetDefRT_Scene();
	ITexture *pPostLDR = GetDefRT_PostLDR();
	ITexture *pEngineFB = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET, false );
	Msg( "Deferred RTs: scene=%s(%d %dx%d) postLDR=%s(%d %dx%d) fullFrameFB=%s(%d %dx%d)\n",
		pSceneRT ? pSceneRT->GetName() : "null", pSceneRT ? (int)pSceneRT->GetImageFormat() : -1,
		pSceneRT ? pSceneRT->GetActualWidth() : 0, pSceneRT ? pSceneRT->GetActualHeight() : 0,
		pPostLDR ? pPostLDR->GetName() : "null", pPostLDR ? (int)pPostLDR->GetImageFormat() : -1,
		pPostLDR ? pPostLDR->GetActualWidth() : 0, pPostLDR ? pPostLDR->GetActualHeight() : 0,
		( pEngineFB && !pEngineFB->IsError() ) ? pEngineFB->GetName() : "null",
		( pEngineFB && !pEngineFB->IsError() ) ? (int)pEngineFB->GetImageFormat() : -1,
		( pEngineFB && !pEngineFB->IsError() ) ? pEngineFB->GetActualWidth() : 0,
		( pEngineFB && !pEngineFB->IsError() ) ? pEngineFB->GetActualHeight() : 0 );
}

#if DEBUG
void CLightingManager::DebugLights_Draw_DebugMeshes()
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_WIREFRAME_DEBUG ) );

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();

	FOR_EACH_VEC_FAST( def_light_t*, m_hRenderLights, l )
	{
		if ( !l->pMesh_Debug )
			continue;

		pRenderContext->MatrixMode( MATERIAL_MODEL );
		pRenderContext->LoadMatrix( l->worldTransform );

		l->pMesh_Debug->Draw();

		if ( l->pMesh_Debug_Volumetrics )
			l->pMesh_Debug_Volumetrics->Draw();
	}
	FOR_EACH_VEC_FAST_END

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();
}
#endif
