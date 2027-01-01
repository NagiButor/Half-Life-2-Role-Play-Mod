#include "cbase.h"
#include "viewrender_deferred.h"
#include "hl2rpm_save_client.h"
#include "vprof.h"
#include "c_rope.h"
#include "c_point_camera.h"
#include "rendertexture.h"
#include "renderparm.h"
#include "deferred/deferred_render_stage.h"
#include "materialsystem/deferred_coverage.h"
#include "materialsystem/deferred_field.h"
#include "materialsystem/meridian_particle_grid.h"
#include "viewdebug.h"
#include "glow_overlay.h"
#include "c_effects.h"
#include "clientsideeffects.h"
#include "view_scene.h"
#include "toolframework_client.h"
#include "model_types.h"
#include "studio.h"
#include "view.h"
#include "viewpostprocess.h"
#include "colorcorrectionmgr.h"
#include "ivieweffects.h"
#include "smoke_fog_overlay.h"
#include "clientmode_shared.h"

#include "ienginevgui.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "client_virtualreality.h"
#include "sourcevr/isourcevirtualreality.h"

#ifdef SHADEREDITOR
#include "ShaderEditor/IVShaderEditor.h"
#endif

#include "materialsystem/itexture.h"
#include "materialsystem/imaterialvar.h"
#include "tier1/callqueue.h"

#include "deferred/deferred_rt.h"
#include "deferred/cdeferred_manager_client.h"
#include "weather/weather_render.h"
#include "weather/c_weather_system.h"
#include "deferred/deferred_ssao.h"
#include "deferred/deferred_gi.h"
#include "deferred/deferred_postfx.h"
#include "deferred/deferred_worldmesh.h"
#include "deferred/deferred_shadow_receiver.h"
#include "deferred/deferred_map_lighting.h"
#include "deferred/deferred_probe_bake.h"
#include "deferred/deferred_occlusion.h"
#include "deferred/deferred_gpuprof.h"
#include "deferred/deferred_shadowcache.h"
#include "detailobjectsystem.h"
#include "c_func_reflective_glass.h"
#include "hl2rpm_vitals.h"
#include "hl2rpm_itempreview.h"
extern void RPMLockpick_Render();
#include "particles_new.h"

#include "vgui_int.h"
#include "vgui/IPanel.h"
#include "vgui_controls/Controls.h"
#include "debugoverlay_shared.h"
#include "engine/IStaticPropMgr.h"

//#include "viewrender_deferred_helper.h" // doesn't seem to be working, let's not hook into the engine dll

#include "tier0/memdbgon.h"

// HL2RPM: see CBaseWorldViewDeferred::DrawExecute (viewrender.cpp draws the ropes)
extern bool g_bDeferredHoldRopes;

// HL2RPM (Phase 2): tracks whether any static prop or dynamic entity received a bullet/blood decal on this map
bool g_bDeferredStaticPropDecalsDirty = false;
bool g_bDeferredEntityDecalsDirty = false;

extern ConVar r_drawopaquerenderables;
extern ConVar r_entityclips;
// r_ForceWaterLeaf is static in viewrender.cpp
extern ConVar mat_viewportupscale;
extern ConVar mat_viewportscale;
extern ConVar mat_motion_blur_enabled;
extern ConVar r_depthoverlay;

extern void MaybeInvalidateLocalPlayerAnimation();
extern bool DoesViewPlaneIntersectWater( float waterZ, int leafWaterDataID );
extern void SetupCurrentView( const Vector &vecOrigin, const QAngle &angles, view_id_t viewID );
extern void FinishCurrentView();
extern void FlushWorldLists();

static ConVar forwardPasses( "r_hl2rpm_profile_forward", "0", FCVAR_NONE, "Separate world, models and translucency in the forward tail" );
static ConVar probeTrace( "r_deferred_probe_trace", "0", FCVAR_NONE, "Log local reflection transitions and resolve path changes" );
static ConVar r_deferred_debug_shadow( "r_deferred_debug_shadow", "0", FCVAR_ARCHIVE, "Draw DEBUG_SHADOW (CSM debug) instead of global lighting pass." );

// HL2RPM Wave 2 zero-downgrade optimization toggles (kept as A/B kill-switches)
static ConVar r_deferred_scene_half( "r_deferred_scene_half", "1", FCVAR_ARCHIVE,
	"Use half-res (S/2) bilinear RGBA16F _rt_hl2rpm_scene_half for SSGI, SSR, REFLECTVIEW, and BloomPre (lazy full-res SceneCopy for water/glass/DoF)" );
static ConVar r_csm_coarse_classify( "r_csm_coarse_classify", "1", FCVAR_ARCHIVE,
	"Use 960x540 CSM+Cloud pre-classifier with stencil bit 0x02 split for sun_pbr (0=off, 1=on, 2=debug green=flat/red=edge)" );
static ConVar r_deferred_cloud_diffusion( "r_deferred_cloud_diffusion", "1", FCVAR_ARCHIVE,
	"Scatter the remaining directional light into the sky under an opaque storm deck." );
static ConVar r_weather_fog_fused( "r_weather_fog_fused", "0", FCVAR_ARCHIVE,
	"Fuse height fog & aerial perspective into HL2RPM_MIRROR Pass 2 (0=separate lean passes [faster on GM107], 1=fused)" );
static ConVar r_deferred_vol_fused( "r_deferred_vol_fused", "1", FCVAR_ARCHIVE,
	"Fuse quarter-res volumetric blend into HL2RPM_POSTFX (standalone fallback when DoF/editor active or PostFX off)" );
static ConVar r_deferred_soft_particles_legacy( "r_deferred_soft_particles_legacy", "0", FCVAR_NONE,
	"Force standalone HL2RPM_DEPTHALPHA pass instead of SoftParticleDepth fused into sun_pbr alpha" );

static bool s_bSceneHalfFresh = false;
static bool s_bVolumetricsPendingForPostFX = false;

// Entity index to exclude from current deferred shadow pass (e.g. flashlight owner)
int g_iDeferredShadowExcludeEntIndex = -1;
// True while rendering the coarse top-down rain/SkyVisibility occlusion map (4x4u per texel)
bool g_bDeferredRainOcclusionPass = false;

static ConVar r_deferred_skyatmo_lut( "r_deferred_skyatmo_lut", "1" );
static ConVar r_deferred_skyatmo_lut_update_interval( "r_deferred_skyatmo_lut_update_interval", "0.0" );
static ConVar r_deferred_skyatmo_transmittance_lut_update_interval( "r_deferred_skyatmo_transmittance_lut_update_interval", "30.0" );
static ConVar r_deferred_skyatmo_multiscattering_lut_update_interval( "r_deferred_skyatmo_multiscattering_lut_update_interval", "30.0" );
static ConVar r_deferred_skyatmo_skyview_lut_update_interval( "r_deferred_skyatmo_skyview_lut_update_interval", "0.0" );

static ConVar r_deferred_light_global_smooth( "r_deferred_light_global_smooth", "1" );
static ConVar r_deferred_light_global_smooth_tau( "r_deferred_light_global_smooth_tau", "0.6" );

static lightData_Global_t& GetActiveGlobalLightState();

static void DrawSkyLUTPass( IMaterial *pMat, ITexture *pLut )
{
	if ( !pMat || !pLut )
		return;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushRenderTargetAndViewport( pLut );
	pRenderContext->ClearColor3ub( 0, 0, 0 );
	pRenderContext->ClearBuffers( true, false );
	const int w = pLut->GetActualWidth();
	const int h = pLut->GetActualHeight();
	pRenderContext->DrawScreenSpaceRectangle( pMat, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
	pRenderContext->PopRenderTargetAndViewport();
}

// HL2RPM: the atmosphere LUTs used to be regenerated (all four, including an
// unused 512x256 one) every single frame while the time of day was running.
// Now each LUT is only rebuilt when something it depends on changed:
//   transmittance / multi-scattering -> air turbidity (weather haze)
//   sky-view                         -> sun direction, light color, haze
static bool s_bForceSkyAtmoLUT = false;
CON_COMMAND( r_deferred_skyatmo_lut_rebuild, "Rebuild all atmosphere LUTs" )
{
	s_bForceSkyAtmoLUT = true;
}

// (the LUT targets lost their content: a device reset, mat_reloadallmaterials)
void DeferredSkyLUT_ForceRebuild()
{
	s_bForceSkyAtmoLUT = true;
	// WeatherRender_OnMaterialsRestored invalidates the IBL atlas too.
	// Rendering here is unsafe: the device restore callback runs before
	// the sky LUT and standard cubemap textures have valid contents.
}

void DeferredCSM_OnRTContentLost()
{
	if ( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() && view )
	{
		static_cast<CDeferredViewRender *>( view )->ResetCascadeDelay();
	}
}

// the global light as committed to the shaders this frame (after the temporal smoothing,
// before a lightning flash): what the LUT shaders will actually see
static lightData_Global_t s_skyLightState;
static bool s_bSkyLightStateValid = false;
static lightData_Global_t s_csmLightState;
static bool s_bCsmLightStateValid = false;
static bool s_bGlobalLightSmoothed = false;
static bool s_bMainViewSkySkipActive = false;
static bool s_bHDRSceneActive = false;

static ConVar r_deferred_indoor_sky_skip( "r_deferred_indoor_sky_skip", "1", FCVAR_ARCHIVE,
	"Skip outdoor sky/sun/rain deferred passes (csm, rainmap, wet_gbuf, puddlerefl, vol_sun, sun_pbr coarse CSM) when no 2D/3D skybox is in view PVS" );
static ConVar r_deferred_env_probe_faces_per_frame( "r_deferred_env_probe_faces_per_frame", "1", FCVAR_ARCHIVE,
	"Number of 360-degree environment probe cubemap faces rendered per frame (6 = full real-time every frame, 1..6)", true, 1.0f, true, 6.0f );
static ConVar r_deferred_env_probe_interval_steady( "r_deferred_env_probe_interval_steady", "1", FCVAR_ARCHIVE,
	"Frames between environment probe updates when the camera is stationary (1 = real-time every frame)", true, 1.0f, true, 60.0f );
static ConVar r_deferred_env_probe_interval_move( "r_deferred_env_probe_interval_move", "1", FCVAR_ARCHIVE,
	"Frames between environment probe updates while moving (1 = real-time every frame)", true, 1.0f, true, 60.0f );
static ConVar r_deferred_env_probe_teleport_defer( "r_deferred_env_probe_teleport_defer", "0", FCVAR_ARCHIVE,
	"Frames to defer environment probe capture after a large camera teleport (>512u)", true, 0.0f, true, 16.0f );
static ConVar r_deferred_sky3d_restore_depth( "r_deferred_sky3d_restore_depth", "0", FCVAR_ARCHIVE,
	"Restore 3D skybox HW Z-buffer via HL2RPM_DEPTHALPHA MODE=3 oDepth pass around sky3d_fwd (prefer r_deferred_sky3d_zprepass 1)" );
static ConVar r_deferred_sky3d_zprepass( "r_deferred_sky3d_zprepass", "1", FCVAR_ARCHIVE,
	"Restore 3D skybox HW Z-buffer via zero-oDepth opaque depth-only pass on (stencil & 0x05)==0x01 + ClearBuffersObeyStencil reset (skipped automatically when sky3d has 0 opaque pixels)" );
static ConVar r_deferred_steep_down_sky_cull( "r_deferred_steep_down_sky_cull", "1", FCVAR_ARCHIVE,
	"Reduce cloud updates when the whole frustum is below the horizon" );
static ConVar r_deferred_prewarm( "r_deferred_prewarm", "1", FCVAR_NONE,
	"Prepare the rain mesh, wet surface pass and twilight lighting during the first scene." );

static ConVar r_csm_receiver_cull( "r_csm_receiver_cull", "1", FCVAR_ARCHIVE,
	"Conservatively cull casters whose shadow misses the camera: 0 off, 1 distant cascades, 2 all", true, 0, true, 2 );
static ConVar r_csm_static_reuse( "r_csm_static_reuse", "0", FCVAR_ARCHIVE,
	"Allow slower refresh of settled sun cascades within the protected receiver region", true, 0, true, 1 );
static ConVar r_csm_static_c0_interval( "r_csm_static_c0_interval", "3", FCVAR_ARCHIVE,
	"Frames between Cascade 0 redraws when camera, sun, and nearby visible NPCs/players/moving physics are stationary (0/1 = every frame)", true, 1.0f, true, 16.0f );

// Saved main-view & 3D-skybox projection constants for thread-safe QUEUE_FIRE sky3d HW Z/stencil restore
static bool s_bMainCommonValid = false;
static Vector s_vecMainCommonOrigin = vec3_origin;
static Vector s_vecMainCommonFwd( 1, 0, 0 );
static float s_flMainCommonNear = 7.0f;
static float s_flMainCommonFar = 16384.0f;
static VMatrix s_matMainCommonFrustum;
#if DEFCFG_BILATERAL_DEPTH_TEST
static VMatrix s_matMainCommonWorldToDepthTex;
#endif

static bool s_bSky3dProjValid = false;
static Vector s_vecSky3dOrigin = vec3_origin;
static Vector s_vecSky3dFwd( 1, 0, 0 );
static float s_flSky3dNear = 2.0f;
static float s_flSky3dFar = MAX_TRACE_LENGTH;
static float s_flSky3dScale = 16.0f;

static int s_iProbeInitRemaining = 0;
static int s_iProbeStepFace = 0;
static int s_iProbeDeferFrames = 0;

static int s_iLastOccWorldListFrame = -1;
static Vector s_vecLastOccOrigin = vec3_origin;
static QAngle s_angLastOccAngles = vec3_angle;
static float s_flLastOccFov = 0.0f;
static float s_flLastOccAspect = 0.0f;
static int s_iLastOccForceLeaf = -999;

static const int kNumSky3dOccQueries = 3;
static OcclusionQueryObjectHandle_t s_hSky3dOccQuery[ kNumSky3dOccQueries ] = {
	INVALID_OCCLUSION_QUERY_OBJECT_HANDLE,
	INVALID_OCCLUSION_QUERY_OBJECT_HANDLE,
	INVALID_OCCLUSION_QUERY_OBJECT_HANDLE
};
static bool s_bSky3dOccInFlight[ kNumSky3dOccQueries ] = { false, false, false };
static int s_iSky3dOccFrame[ kNumSky3dOccQueries ] = { -100, -100, -100 };
static int s_iSky3dOpaquePixels = -1; // -1 = unknown (conservatively assume opaque sky3d geometry exists)
static int s_iSky3dOccLastIssuedFrame = -1;
struct SmallShadowCasterEntry_t
{
	bool bKept;
	int iLastFrame;
};
static CUtlMap< uintp, SmallShadowCasterEntry_t > s_SmallShadowCasterKept( DefLessFunc( uintp ) );

static float ComputeViewFrustumTopRayZ( const CViewSetup &view )
{
	Vector vecFwd, vecRight, vecUp;
	AngleVectors( view.angles, &vecFwd, &vecRight, &vecUp );
	const float flAspect = ( view.m_flAspectRatio > 0.01f ) ? view.m_flAspectRatio
		: ( (float)Max( view.width, 1 ) / (float)Max( view.height, 1 ) );
	const float flTanX = tanf( DEG2RAD( clamp( view.fov, 1.0f, 170.0f ) * 0.5f ) );
	const float flTanY = flTanX / flAspect;
	Vector vecTC = vecFwd + vecUp * flTanY;
	Vector vecTL = vecTC - vecRight * flTanX;
	Vector vecTR = vecTC + vecRight * flTanX;
	vecTC.NormalizeInPlace();
	vecTL.NormalizeInPlace();
	vecTR.NormalizeInPlace();
	return Max( vecTC.z, Max( vecTL.z, vecTR.z ) );
}

static bool IsWorldFogOverridden()
{
	static ConVarRef fog_override( "fog_override" );
	return fog_override.IsValid() && fog_override.GetInt() != 0;
}

static bool ApplyMainForwardWeatherFog()
{
	float flStart = 0.0f, flEnd = 0.0f, flMaxDensity = 0.0f;
	float fogColor[3] = { 0.0f, 0.0f, 0.0f };
	if ( !WeatherRender_GetForwardFog( flStart, flEnd, flMaxDensity ) || !WeatherRender_GetSkyboxFogColor( fogColor ) )
		return false;
	// Use the weather system's own linear fog span instead of clamping with tight dark-tinted map fogend
	// (e.g. ep2_outland_06 fogend=5000 with dark slate 60/73/87 combined with bright sky-horizon fog color
	// inflated tools/toolsblack areaportal brushes into flat bright grey polygons at 1556u).
	// Note: shaderapidx9 already linearizes FogColor3fv(gamma) into g_LinearFogColor (c29).
	CMatRenderContextPtr pRC( materials );
	pRC->FogMode( MATERIAL_FOG_LINEAR );
	pRC->FogColor3fv( fogColor );
	pRC->FogStart( flStart );
	pRC->FogEnd( flEnd );
	pRC->FogMaxDensity( flMaxDensity );
	return true;
}

void DeferredModelMatCache_Clear();
extern int DeferredMaterials_GetReplaceGeneration();
extern bool DeferredMaterials_TryReplaceMaterial( IMaterial *pMat );
extern bool DeferredShadowCache_IsFrozenSpotCurrent( int iEntry, const def_light_t *pLight, int iResolution );
extern bool DeferredPostFX_DrawSMAA( const CViewSetup &view, ITexture *pSourceTex );
static void DeferredRestoreSky3dHWDepth( int w, int h, bool bWriteStencil );
static void DeferredResetSky3dHWDepthToFar( int w, int h );

// HL2RPM: smart sun-angle quantization for CSM stability (eliminates crawling shadow-edge
// stairs while the timecycle continuously rotates the sun; sky/atmosphere stay continuous).
static ConVar r_csm_sun_snap_deg( "r_csm_sun_snap_deg", "0.35", FCVAR_ARCHIVE,
	"HL2RPM: hold sun shadow direction fixed until the sun moves by this many degrees (0 = continuous, eliminates crawling shadow edges)", true, 0.0f, true, 5.0f );
static ConVar r_csm_sun_snap_move( "r_csm_sun_snap_move", "1", FCVAR_ARCHIVE,
	"HL2RPM: quietly catch up quantized sun shadow direction while the camera or player is moving" );
static ConVar r_csm_sun_snap_move_deg( "r_csm_sun_snap_move_deg", "0.20", FCVAR_ARCHIVE,
	"HL2RPM: minimum sun angle drift (degrees) before catching up during camera/player motion", true, 0.01f, true, 2.0f );
static ConVar r_csm_sun_snap_debug( "r_csm_sun_snap_debug", "0", 0,
	"Dev: log when the quantized CSM sun direction steps" );

static Vector s_vecCsmSunSnapDir( 0, 0, 1 );
static bool s_bCsmSunSnapValid = false;
static Vector s_vecSunSnapCamPos( 0, 0, 0 );
static Vector s_vecSunSnapCamFwd( 1, 0, 0 );
static bool s_bSunSnapCamValid = false;

static void UpdateSkyAtmoLUT()
{
	if ( !r_deferred_skyatmo_lut.GetBool() )
		return;
	if ( !GetGlobalLight() )
		return;

	// NOT the raw state: the shaders get the smoothed light (r_deferred_light_global_smooth_tau),
	// so after a time of day jump the raw direction was already at noon while the LUT was
	// built for a sun that had barely started to move - and never rebuilt again
	const lightData_Global_t &state = s_bSkyLightStateValid ? s_skyLightState : GetActiveGlobalLightState();
	const Vector curSunDir( state.vecLight.x, state.vecLight.y, state.vecLight.z );
	C_WeatherSystem *pWeather = GetWeatherSystem();
	// the LUT is built for WeatherRender_GetSkyLightIlluminance() when the weather is active
	const float flSkyLight = pWeather->IsActive() ? WeatherRender_GetSkyLightIlluminance() : 0.0f;
	const Vector curDiff = pWeather->IsActive() ? Vector( flSkyLight, flSkyLight, flSkyLight )
		: Vector( state.diff.x, state.diff.y, state.diff.z );
	const float flHaze = pWeather->IsActive() ? pWeather->GetParams().flHaze : 1.0f;

	static bool s_bInitialized = false;
	static Vector s_prevSunDir( 0, 0, 1 );
	static Vector s_prevDiff( 0, 0, 0 );
	static float s_flPrevHaze = -1.0f;
	static float s_flLastSkyView = -1000.0f;
	// The LUT shaders read the light/weather data committed to the shader DLL, which lags
	// this client-side state by a frame. A single rebuild right when the state changed
	// would bake the old sky - and with the time of day stopped (a jump with the F1 slider
	// or sv_timecycle_set_time) nothing would trigger another one: the sky stayed at dusk
	// under the noon sun. So every change is followed by a few more rebuilds.
	static int s_iFollowUp = 0;
	static int s_iFollowUpTransmittance = 0;

	if ( s_bForceSkyAtmoLUT )
	{
		s_bForceSkyAtmoLUT = false;
		s_bInitialized = false;
	}

	const bool bHazeChanged = fabsf( flHaze - s_flPrevHaze ) > 0.01f;
	const bool bTransmittance = !s_bInitialized || bHazeChanged || s_iFollowUpTransmittance > 0;

	const float flDiffDelta = ( curDiff - s_prevDiff ).Length();
	const bool bChanged = bTransmittance
		|| DotProduct( curSunDir, s_prevSunDir ) < 0.9999996f	// ~0.05 degrees
		|| flDiffDelta > 0.004f * Max( 0.05f, s_prevDiff.Length() );

	if ( !bChanged && s_iFollowUp <= 0 )
		return;

	const float flInterval = r_deferred_skyatmo_skyview_lut_update_interval.GetFloat();
	if ( bChanged && !bTransmittance && flInterval > 0.0f && gpGlobals->realtime - s_flLastSkyView < flInterval )
		return;

	if ( bChanged )
	{
		s_iFollowUp = 3;
		if ( !s_bInitialized || bHazeChanged )
			s_iFollowUpTransmittance = 3;
	}
	s_iFollowUp--;
	if ( s_iFollowUpTransmittance > 0 )
		s_iFollowUpTransmittance--;

	s_bInitialized = true;
	s_prevSunDir = curSunDir;
	s_prevDiff = curDiff;
	s_flPrevHaze = flHaze;
	s_flLastSkyView = gpGlobals->realtime;

	static ConVarRef cl_weather_debug( "cl_weather_debug" );
	if ( cl_weather_debug.IsValid() && cl_weather_debug.GetBool() )
		Msg( "[skylut] frame %d: sky-view%s (sun %.3f %.3f %.3f, light %.3f, haze %.2f, follow-up %d)\n",
			gpGlobals->framecount, bTransmittance ? " + transmittance" : "", curSunDir.x, curSunDir.y, curSunDir.z,
			curDiff.x, flHaze, s_iFollowUp );

	if ( bTransmittance )
	{
		DrawSkyLUTPass( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_SKY_ATMO_TRANSMITTANCE_LUTGEN ), GetDefRT_SkyAtmoTransmittanceLUT() );
		DrawSkyLUTPass( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_SKY_ATMO_MULTISCATTERING_LUTGEN ), GetDefRT_SkyAtmoMultiScatteringLUT() );
	}

	DrawSkyLUTPass( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_SKY_ATMO_SKYVIEW_LUTGEN ), GetDefRT_SkyAtmoSkyViewLUT() );
}

// old implementation, kept for reference: regenerated every LUT whenever the sun moved
#if 0
static void UpdateSkyAtmoLUT_Old()
{
	// Transmittance LUT
	{
		IMaterial *pTransMat = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_SKY_ATMO_TRANSMITTANCE_LUTGEN );
		ITexture *pTransLut = GetDefRT_SkyAtmoTransmittanceLUT();
		if ( pTransMat && pTransLut )
		{
			CMatRenderContextPtr pRenderContext( materials );
			pRenderContext->PushRenderTargetAndViewport( pTransLut );
			pRenderContext->ClearColor3ub( 0, 0, 0 );
			pRenderContext->ClearBuffers( true, false );
			const int tw = pTransLut->GetActualWidth();
			const int th = pTransLut->GetActualHeight();
			pRenderContext->DrawScreenSpaceRectangle( pTransMat,
			                                          0, 0, tw, th,
			                                          0, 0, tw - 1, th - 1,
			                                          tw, th );
			pRenderContext->PopRenderTargetAndViewport();
		}
	}

	// Multi-scattering LUT
	{
		IMaterial *pMsMat = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_SKY_ATMO_MULTISCATTERING_LUTGEN );
		ITexture *pMsLut = GetDefRT_SkyAtmoMultiScatteringLUT();
		if ( pMsMat && pMsLut )
		{
			CMatRenderContextPtr pRenderContext( materials );
			pRenderContext->PushRenderTargetAndViewport( pMsLut );
			pRenderContext->ClearColor3ub( 0, 0, 0 );
			pRenderContext->ClearBuffers( true, false );
			const int mw = pMsLut->GetActualWidth();
			const int mh = pMsLut->GetActualHeight();
			pRenderContext->DrawScreenSpaceRectangle( pMsMat,
			                                          0, 0, mw, mh,
			                                          0, 0, mw - 1, mh - 1,
			                                          mw, mh );
			pRenderContext->PopRenderTargetAndViewport();
		}
	}

	// SkyView LUT
	{
		IMaterial *pSvMat = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_SKY_ATMO_SKYVIEW_LUTGEN );
		ITexture *pSvLut = GetDefRT_SkyAtmoSkyViewLUT();
		if ( pSvMat && pSvLut )
		{
			CMatRenderContextPtr pRenderContext( materials );
			pRenderContext->PushRenderTargetAndViewport( pSvLut );
			pRenderContext->ClearColor3ub( 0, 0, 0 );
			pRenderContext->ClearBuffers( true, false );
			const int sw = pSvLut->GetActualWidth();
			const int sh = pSvLut->GetActualHeight();
			pRenderContext->DrawScreenSpaceRectangle( pSvMat,
			                                          0, 0, sw, sh,
			                                          0, 0, sw - 1, sh - 1,
			                                          sw, sh );
			pRenderContext->PopRenderTargetAndViewport();
		}
	}

	// SkyAtmo latlong LUT
	{
		IMaterial *pMat = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_SKY_ATMO_LUTGEN );
		ITexture *pLut = GetDefRT_SkyAtmoLUT();
		if ( pMat && pLut )
		{
			CMatRenderContextPtr pRenderContext( materials );
			pRenderContext->PushRenderTargetAndViewport( pLut );
			pRenderContext->ClearColor3ub( 0, 0, 0 );
			pRenderContext->ClearBuffers( true, false );
			const int w = pLut->GetActualWidth();
			const int h = pLut->GetActualHeight();
			pRenderContext->DrawScreenSpaceRectangle( pMat,
			                                          0, 0, w, h,
			                                          0, 0, w - 1, h - 1,
			                                          w, h );
			pRenderContext->PopRenderTargetAndViewport();
		}
	}
}
#endif

void SetClearColorToFogColor()
{
	unsigned char ucFogColor[3];
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->GetFogColor( ucFogColor );
	if ( s_bHDRSceneActive )
	{
		for ( int i = 0; i < 3; i++ )
			ucFogColor[i] = (unsigned char)clamp( (int)( GammaToLinear( (float)ucFogColor[i] * ( 1.0f / 255.0f ) ) * 255.0f + 0.5f ), 0, 255 );
	}
	else if ( g_pMaterialSystemHardwareConfig->GetHDRType() == HDR_TYPE_INTEGER )
	{
		float scale = LinearToGammaFullRange( pRenderContext->GetToneMappingScaleLinear().x );
		ucFogColor[0] *= scale;
		ucFogColor[1] *= scale;
		ucFogColor[2] *= scale;
	}
	pRenderContext->ClearColor4ub( ucFogColor[0], ucFogColor[1], ucFogColor[2], 255 );
}

void GetSkyboxFogColor( float *pColor )
{
	C_BasePlayer *pbp = C_BasePlayer::GetLocalPlayer();
	if ( !pbp )
	{
		return;
	}
	CPlayerLocalData *local = &pbp->m_Local;

	static ConVarRef fog_override( "fog_override" );
	static ConVarRef fog_colorskybox( "fog_colorskybox" );

	const char *fogColorString = fog_colorskybox.IsValid() ? fog_colorskybox.GetString() : NULL;
	if ( fog_override.IsValid() && fog_override.GetInt() && fogColorString )
	{
		sscanf( fogColorString, "%f%f%f", pColor, pColor + 1, pColor + 2 );
	}
	else
	{
		if ( local->m_skybox3d.fog.blend )
		{
			Vector forward;
			pbp->EyeVectors( &forward, NULL, NULL );

			Vector vNormalized = local->m_skybox3d.fog.dirPrimary;
			VectorNormalize( vNormalized );
			local->m_skybox3d.fog.dirPrimary = vNormalized;

			float flBlendFactor = 0.5f * forward.Dot( local->m_skybox3d.fog.dirPrimary ) + 0.5f;

			pColor[0] = local->m_skybox3d.fog.colorPrimary.GetR() * flBlendFactor + local->m_skybox3d.fog.colorSecondary.GetR() * ( 1 - flBlendFactor );
			pColor[1] = local->m_skybox3d.fog.colorPrimary.GetG() * flBlendFactor + local->m_skybox3d.fog.colorSecondary.GetG() * ( 1 - flBlendFactor );
			pColor[2] = local->m_skybox3d.fog.colorPrimary.GetB() * flBlendFactor + local->m_skybox3d.fog.colorSecondary.GetB() * ( 1 - flBlendFactor );
		}
		else
		{
			pColor[0] = local->m_skybox3d.fog.colorPrimary.GetR();
			pColor[1] = local->m_skybox3d.fog.colorPrimary.GetG();
			pColor[2] = local->m_skybox3d.fog.colorPrimary.GetB();
		}
	}

	VectorScale( pColor, 1.0f / 255.0f, pColor );
}

float GetSkyboxFogStart( void )
{
	C_BasePlayer *pbp = C_BasePlayer::GetLocalPlayer();
	if ( !pbp )
	{
		return 0.0f;
	}
	CPlayerLocalData *local = &pbp->m_Local;

	static ConVarRef fog_override( "fog_override" );
	static ConVarRef fog_startskybox( "fog_startskybox" );

	if ( fog_override.IsValid() && fog_override.GetInt() )
	{
		if ( fog_startskybox.IsValid() && fog_startskybox.GetFloat() != -1.0f )
		{
			return fog_startskybox.GetFloat();
		}
		return local->m_skybox3d.fog.start;
	}
	return local->m_skybox3d.fog.start;
}

float GetSkyboxFogEnd( void )
{
	C_BasePlayer *pbp = C_BasePlayer::GetLocalPlayer();
	if ( !pbp )
	{
		return 0.0f;
	}
	CPlayerLocalData *local = &pbp->m_Local;

	static ConVarRef fog_override( "fog_override" );
	static ConVarRef fog_endskybox( "fog_endskybox" );

	if ( fog_override.IsValid() && fog_override.GetInt() )
	{
		if ( fog_endskybox.IsValid() && fog_endskybox.GetFloat() != -1.0f )
		{
			return fog_endskybox.GetFloat();
		}
		return local->m_skybox3d.fog.end;
	}
	return local->m_skybox3d.fog.end;
}

float GetSkyboxFogMaxDensity()
{
	C_BasePlayer *pbp = C_BasePlayer::GetLocalPlayer();
	if ( !pbp )
		return 1.0f;

	static ConVarRef cl_leveloverview( "cl_leveloverview" );
	if ( cl_leveloverview.IsValid() && cl_leveloverview.GetFloat() > 0 )
		return 1.0f;

	if ( !g_pClientMode->ShouldDrawFog() )
		return 1.0f;

	CPlayerLocalData *local = &pbp->m_Local;

	static ConVarRef fog_override( "fog_override" );
	static ConVarRef fog_maxdensityskybox( "fog_maxdensityskybox" );

	if ( fog_override.IsValid() && fog_override.GetInt() )
	{
		if ( fog_maxdensityskybox.IsValid() && fog_maxdensityskybox.GetFloat() != -1.0f )
			return fog_maxdensityskybox.GetFloat();
		return local->m_skybox3d.fog.maxdensity;
	}

	return local->m_skybox3d.fog.maxdensity;
}

void DrawCube( CMeshBuilder &meshBuilder, Vector vecPos, float flRadius, float *pfl2Texcoords )
{
	const float flOffsets[24][3] = {
		-flRadius, -flRadius, -flRadius,
		flRadius, -flRadius, -flRadius,
		flRadius, flRadius, -flRadius,
		-flRadius, flRadius, -flRadius,

		flRadius, flRadius, flRadius,
		flRadius, flRadius, -flRadius,
		flRadius, -flRadius, -flRadius,
		flRadius, -flRadius, flRadius,

		-flRadius, flRadius, flRadius,
		-flRadius, -flRadius, flRadius,
		-flRadius, -flRadius, -flRadius,
		-flRadius, flRadius, -flRadius,

		flRadius, flRadius, flRadius,
		-flRadius, flRadius, flRadius,
		-flRadius, flRadius, -flRadius,
		flRadius, flRadius, -flRadius,

		flRadius, -flRadius, flRadius,
		flRadius, -flRadius, -flRadius,
		-flRadius, -flRadius, -flRadius,
		-flRadius, -flRadius, flRadius,

		flRadius, flRadius, flRadius,
		flRadius, -flRadius, flRadius,
		-flRadius, -flRadius, flRadius,
		-flRadius, flRadius, flRadius,
	};

	for ( int i = 0; i < 24; i++ )
	{
		meshBuilder.Position3f( vecPos.x + flOffsets[i][0],
			vecPos.y + flOffsets[i][1],
			vecPos.z + flOffsets[i][2] );
		meshBuilder.TexCoord2fv( 0, pfl2Texcoords );
		meshBuilder.AdvanceVertex();
	}
}


class CBaseWorldViewDeferred : public CRendering3dView
{
	DECLARE_CLASS( CBaseWorldViewDeferred, CRendering3dView );
protected:
	CBaseWorldViewDeferred(CViewRender *pMainView) : CRendering3dView( pMainView ),
		m_bRenderablesListBuilt( false ),
		m_bFilterGBufferForceOpaque( false ),
		m_bFilterForwardOnlyOpaque( false ),
		m_bSkipIgnoreZ( false ),
		m_bOnlyIgnoreZ( false ) {}

	virtual bool	AdjustView( float waterHeight );

	void			DrawSetup( float waterHeight, int nSetupFlags, float waterZAdjust, int iForceViewLeaf = -1, bool bShadowDepth = false );
	void			DrawExecute( float waterHeight, view_id_t viewID, float waterZAdjust, bool bShadowDepth = false );

	virtual void	PushView( float waterHeight );
	virtual void	PopView();

	// BUGBUG this causes all sorts of problems
	virtual bool	ShouldCacheLists(){ return false; };

	virtual void	DrawWorldDeferred( float waterZAdjust );
	virtual void	DrawOpaqueRenderablesDeferred(bool);

	// HL2RPM: called after the opaque scene, before translucents
	virtual void	OnPostOpaque() {}

	// HL2RPM: the main G-buffer view also draws the opaque parts of translucent models and
	// the detail sprites (grass) into the G-buffer
	virtual bool	IsMainGBufferView() const { return false; }
	virtual bool	IsSkyboxView() const { return false; }

	// HL2RPM: the composite of a view with the weather pass (wet surfaces, fog). Whatever
	// belongs to the opaque scene - the opaque meshes of "translucent" models, props fading
	// with distance, the alpha tested detail sprites - is composited ahead of that pass there
	// (after it they stayed dry, unfogged and saturated in a rainy scene).
	virtual bool	IsMainCompositeView() const { return false; }
	virtual bool	IsEyeInFogVolume() const { return false; }
	void			DrawTranslucentModelsOpaqueParts( bool bComposite, bool bSkybox = false );
	void			MarkTranslucentModelsOpaquePartsDrawn( bool bSkybox = false );
	bool			DrawDetailSpritesOpaque();
	// HL2RPM: the grass (detail sprites) into a shadow map - the nearest sun cascades
	virtual bool	WantsDetailSpriteShadows() const { return false; }
	virtual float	GetDetailSpriteShadowDist() const;
	void			DrawDetailSpriteShadowCasters();

	// HL2RPM: shadow views skip casters whose angular size from the camera is below this
	// (their shadow would be a couple of pixels) - 0 = keep everything
	virtual float	GetShadowCasterCullRatio() { return 0.0f; }
	virtual int		GetShadowCascadeIndex() const { return -1; }
	virtual const CDeferredShadowReceivers *GetShadowReceivers() const { return NULL; }
	void			CullSmallShadowCasters();

protected:

	static void PushComposite();
	static void PopComposite();

	// HL2RPM: DrawSetup built this view's renderables list (it does only with entities)
	bool m_bRenderablesListBuilt;
	bool m_bFilterGBufferForceOpaque;
	bool m_bFilterForwardOnlyOpaque;
	bool m_bSkipIgnoreZ;
	bool m_bOnlyIgnoreZ;

	// HL2RPM: a shadow map is drawn (the main view's G-buffer pass runs DrawExecute with
	// bShadowDepth set as well: it means "depth-like pass", not "shadow map")
	virtual bool	IsShadowMapView() const { return false; }

	// HL2RPM: planar puddle reflection skips translucent particles/sprites so the alpha coverage mask stays exact
	virtual bool	ShouldDrawTranslucents() const { return true; }
};

// HL2RPM: soft particles - the scene depth into the frame's alpha before the translucent pass
static void DeferredSoftParticleDepth( const CViewSetup &view );

//-----------------------------------------------------------------------------
// Draws the scene when there's no water or only cheap water
//-----------------------------------------------------------------------------
class CSimpleWorldViewDeferred : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( CSimpleWorldViewDeferred, CBaseWorldViewDeferred );
public:
	CSimpleWorldViewDeferred(CViewRender *pMainView) : CBaseWorldViewDeferred( pMainView ) {}

	void			Setup( const CViewSetup &view, int nClearFlags, bool bDrawSkybox, const VisibleFogVolumeInfo_t &fogInfo, const WaterRenderInfo_t& info, ViewCustomVisibility_t *pCustomVisibility = NULL );
	void			Draw();

	virtual bool	ShouldCacheLists() { return true; }

	// HL2RPM: wet surfaces + weather fog on the lit opaque scene, the depth for soft particles
	virtual void	OnPostOpaque() { WeatherRender_PostOpaque( *this ); DeferredSoftParticleDepth( *this ); }
	virtual bool	IsMainCompositeView() const { return true; }
	virtual bool	IsEyeInFogVolume() const { return m_fogInfo.m_bEyeInFogVolume; }

private:
	VisibleFogVolumeInfo_t m_fogInfo;
};

//-----------------------------------------------------------------------------
// HL2RPM: func_reflective_glass (mirrors, windows) - the reflection / refraction views were
// never ported to the deferred renderer ("#if 0 // TODO"): the glass showed its render
// targets as they were (black). Drawn like the water views: composite only, a reflection
// looks its lighting up in the main view's light buffer (REFLECTVIEW, approximate light
// where the main view doesn't see the point).
//-----------------------------------------------------------------------------
class CGlassViewDeferred : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( CGlassViewDeferred, CBaseWorldViewDeferred );
public:
	CGlassViewDeferred( CViewRender *pMainView, bool bReflection ) :
		CBaseWorldViewDeferred( pMainView ), m_pRenderTarget( NULL ), m_bReflection( bReflection ) {}

	void			Setup( const CViewSetup &view, bool bDrawSkybox, const cplane_t &plane, ITexture *pRenderTarget );
	void			Draw();

	virtual bool	AdjustView( float waterHeight );
	virtual void	PushView( float waterHeight );
	virtual void	PopView();

private:
	cplane_t		m_Plane;
	ITexture		*m_pRenderTarget;
	bool			m_bReflection;
};

//-----------------------------------------------------------------------------
// HL2RPM: Half-Res Linear HDR Planar Puddle Reflection View
// Renders mirrored opaque world + props/NPCs above z = m_flPlaneZ into RGBA16F
// (_rt_hl2rpm_puddle_refl, cleared to alpha=0 for sky) so horizontal rain puddles
// reflect tall buildings & prop undersides cleanly at any camera down-tilt angle!
//-----------------------------------------------------------------------------
extern ConVar r_weather_puddles;
static ConVar r_weather_puddle_planar( "r_weather_puddle_planar", "1", FCVAR_ARCHIVE,
	"HL2RPM: half-res linear HDR planar reflection pass for horizontal rain puddles (eliminates camera tilt cutoff and prop double-layering)" );
static ConVar r_weather_puddle_reuse( "r_weather_puddle_reuse", "0", FCVAR_NONE,
	"Reproject at most one frame of a nearby planar reflection on a stationary camera." );

class CPuddleReflViewDeferred : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( CPuddleReflViewDeferred, CBaseWorldViewDeferred );
public:
	CPuddleReflViewDeferred( CViewRender *pMainView ) :
		CBaseWorldViewDeferred( pMainView ), m_flPlaneZ( 0.0f ), m_iForceViewLeaf( -1 ), m_pRenderTarget( NULL )
	{
		m_matWorldToPuddleRefl.Identity();
	}

	void			Setup( const CViewSetup &view, float flPlaneZ, int iForceViewLeaf, ITexture *pRenderTarget );
	void			Draw();

	virtual bool	AdjustView( float waterHeight );
	virtual void	PushView( float waterHeight );
	virtual void	PopView();
	virtual bool	ShouldDrawTranslucents() const { return false; }

	const VMatrix &GetWorldToTex() const { return m_matWorldToPuddleRefl; }

private:
	float			m_flPlaneZ;
	int				m_iForceViewLeaf;
	ITexture		*m_pRenderTarget;
	VMatrix			m_matWorldToPuddleRefl;
};

static ConVar r_deferred_env_probe( "r_deferred_env_probe", "0", FCVAR_ARCHIVE,
	"HL2RPM: real-time 360-degree dynamic camera environment probe (zero env_cubemap needed; eliminates SSR screen-edge cutoffs)" );

class CEnvProbeViewDeferred : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( CEnvProbeViewDeferred, CBaseWorldViewDeferred );
public:
	CEnvProbeViewDeferred( CViewRender *pMainView ) :
		CBaseWorldViewDeferred( pMainView ), m_iFace( 0 ), m_iForceViewLeaf( -1 ),
		m_pRenderTarget( NULL ), m_pAtlasTarget( NULL ) {}

	void			Setup( const CViewSetup &view, int iFace, int iForceViewLeaf, ITexture *pFaceRT, ITexture *pAtlasRT );
	void			Draw();

	virtual bool	AdjustView( float waterHeight );
	virtual void	PushView( float waterHeight );
	virtual void	PopView();
	virtual bool	ShouldDrawTranslucents() const { return false; }

private:
	int				m_iFace;
	int				m_iForceViewLeaf;
	ITexture		*m_pRenderTarget;
	ITexture		*m_pAtlasTarget;
};

// HL2RPM: the G-buffer pass and the composite of the same view drew from world lists built twice
// - the walk of the tree, the surfaces of every leaf in sight, their sort: ~2.4 ms of the main thread
// each on an open map. The G-buffer view now puts its lists into the engine's world list cache
// (r_worldlistcache, keyed by the view), and the composite - which always looked there - takes them.
static ConVar r_deferred_gbuffer_listcache( "r_deferred_gbuffer_listcache", "1", FCVAR_NONE,
	"HL2RPM: the G-buffer pass shares its world lists with the composite of the same view (0 = each builds its own)" );

class CGBufferView : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( CGBufferView, CBaseWorldViewDeferred );
public:
	CGBufferView(CViewRender *pMainView) : CBaseWorldViewDeferred( pMainView )
	{
	}

	virtual bool	ShouldCacheLists() { return r_deferred_gbuffer_listcache.GetBool(); }

	void			Setup( const CViewSetup &view, bool bDrewSkybox );
	void			Draw();

	virtual void	PushView( float waterHeight );
	virtual void	PopView();

	static void PushGBuffer( bool bInitial, float zScale = 1.0f, bool bClearDepth = true );
	static void PopGBuffer();
	static void PushGBufferDecals();
	static void PopGBufferDecals();

	virtual bool	IsMainGBufferView() const { return true; }

private:
	void			CollectDecalCandidateEntities();
	void			DrawGBufferDecals();

	VisibleFogVolumeInfo_t m_fogInfo;
	bool m_bDrewSkybox;
	CUtlVector< IClientRenderable * > m_hDecalEntities;
};

class CSkyboxViewDeferred : public CGBufferView
{
	DECLARE_CLASS( CSkyboxViewDeferred, CRendering3dView );
public:
	CSkyboxViewDeferred(CViewRender *pMainView) :
		CGBufferView( pMainView ),
		m_pSky3dParams( NULL )
	  {
	  }

	virtual bool	IsSkyboxView() const { return true; }
	bool			Setup( const CViewSetup &view, bool bGBuffer, SkyboxVisibility_t *pSkyboxVisible );
	void			Draw();

protected:

	virtual SkyboxVisibility_t	ComputeSkyboxVisibility();
	bool			GetSkyboxFogEnable();

	void			Enable3dSkyboxFog( void );
	void			DrawInternal( view_id_t iSkyBoxViewID = VIEW_3DSKY, ITexture *pRenderTarget = NULL, ITexture *pDepthTarget = NULL );

	sky3dparams_t *	PreRender3dSkyboxWorld( SkyboxVisibility_t nSkyboxVisible );
	sky3dparams_t *m_pSky3dParams;

	bool		m_bGBufferPass;
};

// HL2RPM (Phase 2): draws ONLY the 2D skybox into the active 3D scene RT before LIGHTING_GLOBAL
class C2DSkyboxViewDeferred : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( C2DSkyboxViewDeferred, CBaseWorldViewDeferred );
public:
	C2DSkyboxViewDeferred( CViewRender *pMainView ) : CBaseWorldViewDeferred( pMainView ) {}

	virtual bool	ShouldCacheLists() { return r_deferred_gbuffer_listcache.GetBool(); }

	void			Setup( const CViewSetup &view );
	void			Draw();
};

// HL2RPM (Phase 2): Full Deferred PBR main forward pass (DEFERRED_RENDER_STAGE_FORWARD_ONLY).
// Opaque DEFERRED_BRUSH/MODEL/EYES/TEETH/DECAL skip via Draw(false) while water surfaces,
// func_reflective_glass mirrors, UnlitGeneric lights/screens, DEFERRED_GLASS, $deferredtranslucent
// models and particles draw with exact HW Z-test and zero opaque world/prop shading cost.
class CMainForwardViewDeferred : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( CMainForwardViewDeferred, CBaseWorldViewDeferred );
public:
	CMainForwardViewDeferred( CViewRender *pMainView ) : CBaseWorldViewDeferred( pMainView ) {}

	virtual bool	ShouldCacheLists() { return true; }
	virtual bool	IsEyeInFogVolume() const { return m_fogInfo.m_bEyeInFogVolume; }

	void			Setup( const CViewSetup &view, const VisibleFogVolumeInfo_t &fogInfo, const WaterRenderInfo_t &waterInfo );
	void			Draw();
	void			DrawHeldRopes();

private:
	VisibleFogVolumeInfo_t m_fogInfo;
	WaterRenderInfo_t m_waterInfo;
};

class CBaseShadowView : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( CBaseShadowView, CBaseWorldViewDeferred );
public:
	enum ShadowDrawPhase_t
	{
		SHADOW_PHASE_ALL = 0,
		SHADOW_PHASE_SETUP_ONLY,
		SHADOW_PHASE_EXECUTE_ONLY,
	};

	CBaseShadowView(CViewRender *pMainView) : CBaseWorldViewDeferred( pMainView )
	{
		m_bOutputRadiosity = false;
		m_iShadowExcludeEntIndex = -1;
		m_eShadowPhase = SHADOW_PHASE_ALL;
	};

	int m_iShadowExcludeEntIndex;

	void			Setup( const CViewSetup &view,
						ITexture *pDepthTexture,
						ITexture *pDummyTexture );
	void			SetupRadiosityTargets(
						ITexture *pAlbedoTexture,
						ITexture *pNormalTexture );

	void SetRadiosityOutputEnabled( bool bEnabled );
	void SetShadowPhase( ShadowDrawPhase_t ePhase ) { m_eShadowPhase = ePhase; }
	const CClientRenderablesList *GetBuiltRenderablesList() const { return m_bRenderablesListBuilt ? m_pRenderablesList : NULL; }

	void			Draw();
	virtual bool	AdjustView( float waterHeight );
	virtual void	PushView( float waterHeight );
	virtual void	PopView();

	virtual void	CalcShadowView() = 0;
	virtual void	CommitData(){};

	virtual int		GetShadowMode() = 0;

	// HL2RPM: after the casters are collected - true = the map from an earlier frame still shows
	// them, nothing is drawn (deferred_shadowcache.cpp)
	virtual bool	KeepsLastShadow() { return false; }

	virtual bool	IsShadowMapView() const { return true; }

	void			AddExtraVisOrigin( const Vector &vecOrigin ) { shadowVis.AddVisOrigin( vecOrigin ); }

private:

	ITexture *m_pDepthTexture;
	ITexture *m_pDummyTexture;
	ITexture *m_pRadAlbedoTexture;
	ITexture *m_pRadNormalTexture;
	ViewCustomVisibility_t shadowVis;

	bool m_bOutputRadiosity;
	ShadowDrawPhase_t m_eShadowPhase;
};

// HL2RPM: top-down depth map of everything that can block rain ("rain occlusion map").
// Rendered through the regular shadow depth pass, only when the player moved or
// every second, and only while it's raining or surfaces are wet.
class CRainOcclusionView : public CBaseShadowView
{
	DECLARE_CLASS( CRainOcclusionView, CBaseShadowView );
public:
	CRainOcclusionView( CViewRender *pMainView, const Vector &vecCenter, float flSize )
		: CBaseShadowView( pMainView )
	{
		m_vecCenter = vecCenter;
		m_flSize = flSize;
	}

	virtual void	CalcShadowView();
	virtual void	CommitData();
	virtual int		GetShadowMode() { return DEFERRED_SHADOW_MODE_ORTHO; }
	virtual void	Draw()
	{
		g_bDeferredRainOcclusionPass = true;
		BaseClass::Draw();
		g_bDeferredRainOcclusionPass = false;
	}

private:
	Vector m_vecCenter;
	float m_flSize;
};

#define RAINMAP_HEIGHT_ABOVE	6000.0f
#define RAINMAP_ZFAR			14000.0f

void CRainOcclusionView::CalcShadowView()
{
	const int iRes = GetWeatherRainMapResolution();

	origin = m_vecCenter + Vector( 0, 0, RAINMAP_HEIGHT_ABOVE );
	angles.Init( 90.0f, 0.0f, 0.0f );	// straight down

	x = 0;
	y = 0;
	width = iRes;
	height = iRes;

	const float flHalf = m_flSize * 0.5f;
	m_bOrtho = true;
	m_OrthoLeft = -flHalf;
	m_OrthoTop = -flHalf;
	m_OrthoRight = flHalf;
	m_OrthoBottom = flHalf;

	zNear = zNearViewmodel = 0.0f;
	zFar = zFarViewmodel = RAINMAP_ZFAR;
	m_flAspectRatio = 1.0f;
	fov = fovViewmodel = 90.0f;
}

void CRainOcclusionView::CommitData()
{
	VMatrix a, b, c, d, screenToTexture;
	render->GetMatricesForView( *this, &a, &b, &c, &d );
	MatrixBuildScale( screenToTexture, 0.5f, -0.5f, 1.0f );
	// D3D9 half-texel center alignment for rainmap UV lookups
	screenToTexture[0][3] = 0.5f + 0.5f / (float)Max( width, 1 );
	screenToTexture[1][3] = 0.5f + 0.5f / (float)Max( height, 1 );

	VMatrix matWorldToTexture;
	MatrixMultiply( screenToTexture, c, matWorldToTexture );
	const float halfSize = m_flSize * 0.5f;
	ClientWatchOpaqueBrushRegion( origin - Vector( halfSize, halfSize, RAINMAP_ZFAR ),
		origin + Vector( halfSize, halfSize, 0 ) );
	WeatherRender_OnRainMapRendered( matWorldToTexture, m_vecCenter, m_flSize, RAINMAP_ZFAR );
	static ConVarRef debugCover( "r_deferred_skyvis_log", true );
	if ( debugCover.IsValid() && debugCover.GetBool() )
		Msg( "[cover] frame=%d time=%.2f mesh=%d centre=(%.0f %.0f %.0f) size=%.0f\n",
			gpGlobals->framecount, gpGlobals->curtime, DeferredWorldMesh_IsReady() ? 1 : 0,
			m_vecCenter.x, m_vecCenter.y, m_vecCenter.z, m_flSize );

	// depth written by the shadow pass = distance straight down from this camera / zFar
	shadowData_ortho_t shadowData;
	shadowData.iRes_x = width;
	shadowData.iRes_y = height;
	shadowData.matWorldToTexture = matWorldToTexture;
	shadowData.vecUVTransform.Init( 0, 0, 1, 1 );
	shadowData.vecSlopeSettings.Init( 0, 0, 0, 1.0f / RAINMAP_ZFAR );
	shadowData.vecOrigin.Init( origin, 1.0f );
	QUEUE_FIRE( CommitShadowData_Rain, shadowData );

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_SHADOW_INDEX, DEFERRED_SHADOW_INDEX_RAIN );
	// ortho maps take their slope bias from the rasterizer (see COrthoShadowView::CommitData)
	const float flTexelDepth = ( m_flSize / (float)Max( width, 1 ) ) / RAINMAP_ZFAR;
	pRenderContext->SetShadowDepthBiasFactors( 2.0f, flTexelDepth * 0.5f );
}

class COrthoShadowView : public CBaseShadowView
{
	DECLARE_CLASS( COrthoShadowView, CBaseShadowView );
public:
	COrthoShadowView( CViewRender *pMainView, int index, bool radiosity, bool storm )
		: CBaseShadowView( pMainView )
	{
		iCascadeIndex = index;
		m_bCullReceivers = false;
		m_bFillsRadiosity = radiosity;
		m_bStorm = storm;
	}

	virtual void	CalcShadowView();
	virtual void	CommitData();

	virtual int		GetShadowMode(){
		return DEFERRED_SHADOW_MODE_ORTHO;
	};

	// the first cascade keeps everything (contact shadows up close)
	virtual float	GetShadowCasterCullRatio();
	virtual int		GetShadowCascadeIndex() const { return iCascadeIndex; }
	virtual const CDeferredShadowReceivers *GetShadowReceivers() const
	{
		return m_bCullReceivers && !m_bFillsRadiosity ? &m_Receivers : NULL;
	}


	virtual bool	WantsDetailSpriteShadows() const;
	virtual float	GetDetailSpriteShadowDist() const;

private:
	bool m_bCullReceivers;
	bool m_bFillsRadiosity, m_bStorm;
	CDeferredShadowReceivers m_Receivers;
	int iCascadeIndex;
};

// HL2RPM: small - the receivers get theirs (moved along the geometric normal, see
// lightingpass_global_ps30). The old 3x pushed the casters' steep faces back so far that the
// floor at the foot of a wall was in front of the wall: a lit gap along the base of walls.
static ConVar r_csm_slope_bias( "r_csm_slope_bias", "0.5", 0, "Slope-scaled depth bias of the sun shadow cascades (rasterizer)" );
// HL2RPM dev: moves the cascade fits by a random offset every frame (units) with the camera
// still - with texel snapping the shadows must not change at all; anything that does flickers
// when the player walks
static ConVar r_csm_debug_log( "r_csm_debug_log", "0", 0, "Dev: print every sun cascade fit (frame, cascade, fov, radius, texel, snapped origin, light)" );
// (0 by default: with the camera at the center the culling of the casters ignored the negative near
// plane - whatever stood toward the sun from the cascade's center was dropped, and parts of the
// shadows of things over the player (the floating boxes of test_deferred) came and went with a
// step or a turn of the camera)
static ConVar r_csm_center_origin( "r_csm_center_origin", "0", 0, "Sun cascades: the light camera at the cascade's center with a negative near plane (0 = 12000 units toward the sun)" );
static ConVar r_csm_debug_jitter( "r_csm_debug_jitter", "0", FCVAR_CHEAT, "Dev: random offset of the sun cascade fits every frame (units), to test their stability" );
static ConVar r_csm_const_bias( "r_csm_const_bias", "0.5", 0, "Constant depth bias of the sun shadow cascades (rasterizer), in shadow map texels" );
// HL2RPM: the spot / point light maps don't write the depth from the shader any more either
// (shadowpass_ps30): the old "d + ( fwidth( d ) + 1e-6 ) * 3" bias is the rasterizer's now
static ConVar r_deferred_shadow_proj_slope_bias( "r_deferred_shadow_proj_slope_bias", "4.0", 0, "Slope-scaled depth bias of the spot / point light shadow maps (rasterizer)" );
static ConVar r_deferred_shadow_proj_depth_bias( "r_deferred_shadow_proj_depth_bias", "0.000003", 0, "Constant depth bias of the spot / point light shadow maps (rasterizer)" );

static void SetProjectedShadowDepthBias()
{
	CMatRenderContextPtr pRenderContext( materials );
	const float flMinDepthBias = GetProjShadowDepthStep() * 2.0f;
	pRenderContext->SetShadowDepthBiasFactors( r_deferred_shadow_proj_slope_bias.GetFloat(),
		Max( r_deferred_shadow_proj_depth_bias.GetFloat(), flMinDepthBias ) );
}
// HL2RPM: the old order (the weather constants carry the matrix of the previous rain map
// render): for A/B of the one-frame flash it gave while walking
static ConVar r_deferred_rainmap_debug_late( "r_deferred_rainmap_debug_late", "0", FCVAR_CHEAT,
	"Debug: render the rain occlusion map after the weather constants of the frame (old, wrong order)" );
static ConVar r_csm_novis( "r_csm_novis", "1", 0, "Sun shadow cascades draw casters from every leaf (0 = only the PVS of the camera: shadows of what's outside it pop in and out)" );

// HL2RPM: open maps with thousands of props rendered them into every sun cascade;
// a prop far away that covers a few pixels casts a shadow of a few pixels
static ConVar r_csm_caster_cull( "r_csm_caster_cull", "0.0025", FCVAR_ARCHIVE,
	"Distant sun shadow cascades (C2/C3) skip props smaller than this fraction of their distance to the camera (0 = off)", true, 0.0f, true, 0.05f );

float COrthoShadowView::GetShadowCasterCullRatio()
{
	// Keep near and mid cascades (C0 and C1) completely free of small-caster culling so nearby
	// poles/props never drop their shadows while moving; cull conservatively only on C2/C3.
	if ( iCascadeIndex <= 1 )
		return 0.0f;
	static const float s_flCascadeCullScale[4] = { 0.0f, 0.0f, 1.4f, 2.0f };
	const int iIdx = clamp( iCascadeIndex, 0, 3 );
	return r_csm_caster_cull.GetFloat() * s_flCascadeCullScale[iIdx];
}

// HL2RPM: the grass of the detail props casts its shadow into the nearest cascade (Cascade 0
// keeps crisp close-up grass shadows; farther cascades skip sub-texel detail casters by default)
static ConVar r_deferred_detail_shadows( "r_deferred_detail_shadows", "1", FCVAR_ARCHIVE,
	"Grass and the other detail sprites cast sun shadows: into this many of the nearest cascades (0 = none)", true, 0.0f, true, 4.0f );
static ConVar r_deferred_detail_shadows_dist( "r_deferred_detail_shadows_dist", "1200", 0,
	"Grass shadows: the sprites within this distance of the eye cast them", true, 64.0f, true, 8192.0f );

float CBaseWorldViewDeferred::GetDetailSpriteShadowDist() const
{
	return r_deferred_detail_shadows_dist.GetFloat();
}

bool COrthoShadowView::WantsDetailSpriteShadows() const
{
	return iCascadeIndex < r_deferred_detail_shadows.GetInt();
}

float COrthoShadowView::GetDetailSpriteShadowDist() const
{
	return Min( r_deferred_detail_shadows_dist.GetFloat(), GetCascadeInfo( iCascadeIndex ).flSplitFar + 64.0f );
}

void CBaseWorldViewDeferred::DrawDetailSpriteShadowCasters()
{
	static ConVarRef r_DrawDetailProps( "r_DrawDetailProps" );
	if ( r_DrawDetailProps.IsValid() && !r_DrawDetailProps.GetBool() )
		return;
	// (only sprites of a deferred material have a shadow pass)
	IMaterial *pMat = DetailObjectSystem()->GetDetailSpriteMaterial();
	const char *pszShader = ( pMat && pMat->IsPrecached() ) ? pMat->GetShaderName() : NULL;
	if ( !pszShader || V_strnicmp( pszShader, "DEFERRED_", 9 ) != 0 )
		return;
	DetailObjectSystem()->RenderSpriteShadowCasters( MainViewOrigin(), GetDetailSpriteShadowDist() );
}

class CDualParaboloidShadowView : public CBaseShadowView
{
	DECLARE_CLASS( CDualParaboloidShadowView, CBaseShadowView );
public:
	CDualParaboloidShadowView(CViewRender *pMainView,
		def_light_t *pLight,
		const bool &bSecondary)
		: CBaseShadowView( pMainView )
	{
			m_pLight = pLight;
			m_bSecondary = bSecondary;
			m_iShadowExcludeEntIndex = pLight->iShadowExcludeEntIndex;
	}
	virtual bool	AdjustView( float waterHeight );
	virtual void	PushView( float waterHeight );
	virtual void	PopView();

	virtual void	CalcShadowView();

	virtual int		GetShadowMode(){
		return DEFERRED_SHADOW_MODE_DPSM;
	};

private:
	bool m_bSecondary;
	def_light_t *m_pLight;
};

class CPointLightCubeFaceShadowView : public CBaseShadowView
{
	DECLARE_CLASS( CPointLightCubeFaceShadowView, CBaseShadowView );
public:
	CPointLightCubeFaceShadowView( CViewRender *pMainView,
		def_light_t *pLight, int faceIndex, int shadowMapIndex )
		: CBaseShadowView( pMainView )
	{
		m_pLight = pLight;
		m_iFaceIndex = faceIndex;
		m_iShadowMapIndex = shadowMapIndex;
		m_iShadowExcludeEntIndex = pLight->iShadowExcludeEntIndex;
		m_iCacheEntry = -1;
	}

	virtual void	CalcShadowView();
	virtual void	CommitData();

	virtual int		GetShadowMode(){
		return DEFERRED_SHADOW_MODE_PROJECTED;
	};

	void			SetCacheEntry( int iEntry ) { m_iCacheEntry = iEntry; }
	// Point cube atlases are validated atomically across all 6 faces in DrawLightShadowView
	virtual bool	KeepsLastShadow() { return false; }

private:
	def_light_t *m_pLight;
	int m_iFaceIndex;
	int m_iShadowMapIndex;
	int m_iCacheEntry;
};

class CSpotLightShadowView : public CBaseShadowView
{
	DECLARE_CLASS( CSpotLightShadowView, CBaseShadowView );
public:
	CSpotLightShadowView(CViewRender *pMainView,
		def_light_t *pLight, int index )
		: CBaseShadowView( pMainView )
	{
			m_pLight = pLight;
			m_iIndex = index;
			m_iShadowExcludeEntIndex = pLight->iShadowExcludeEntIndex;
	}

	virtual void	CalcShadowView();
	virtual void	CommitData();

	virtual int		GetShadowMode(){
		return DEFERRED_SHADOW_MODE_PROJECTED;
	};

	// HL2RPM: the lamp's map kept between frames (deferred_shadowcache.cpp), -1 = the shared slot
	void			SetCacheEntry( int iEntry ) { m_iCacheEntry = iEntry; }
	virtual bool	KeepsLastShadow()
	{
		return m_iCacheEntry >= 0 &&
			DeferredShadowCache_IsCurrent( m_iCacheEntry, m_pLight, width, m_bRenderablesListBuilt ? m_pRenderablesList : NULL, m_pLight ? m_pLight->IsHighPriorityShadow() : false );
	}

private:
	def_light_t *m_pLight;
	int m_iIndex;
	int m_iCacheEntry = -1;
};

//-----------------------------------------------------------------------------
// Base class for scenes with water
//-----------------------------------------------------------------------------
class CBaseWaterViewDeferred : public CBaseWorldViewDeferred
{
	DECLARE_CLASS( CBaseWaterViewDeferred, CBaseWorldViewDeferred );
public:
	CBaseWaterViewDeferred(CViewRender *pMainView) :
		CBaseWorldViewDeferred( pMainView ),
		m_SoftwareIntersectionView( pMainView )
	{}

	//	void Setup( const CViewSetup &, const WaterRenderInfo_t& info );

protected:
	void			CalcWaterEyeAdjustments( const VisibleFogVolumeInfo_t &fogInfo, float &newWaterHeight, float &waterZAdjust, bool bSoftwareUserClipPlane );

	class CSoftwareIntersectionView : public CBaseWorldViewDeferred
	{
		DECLARE_CLASS( CSoftwareIntersectionView, CBaseWorldViewDeferred );
	public:
		CSoftwareIntersectionView(CViewRender *pMainView) : CBaseWorldViewDeferred( pMainView ) {}

		void Setup( bool bAboveWater );
		void Draw();

	private:
		CBaseWaterViewDeferred *GetOuter() { return GET_OUTER( CBaseWaterViewDeferred, m_SoftwareIntersectionView ); }
	};

	friend class CSoftwareIntersectionView;

	CSoftwareIntersectionView m_SoftwareIntersectionView;

	WaterRenderInfo_t m_waterInfo;
	float m_waterHeight;
	float m_waterZAdjust;
	bool m_bSoftwareUserClipPlane;
	VisibleFogVolumeInfo_t m_fogInfo;
};


//-----------------------------------------------------------------------------
// Scenes above water
//-----------------------------------------------------------------------------
class CAboveWaterViewDeferred : public CBaseWaterViewDeferred
{
	DECLARE_CLASS( CAboveWaterViewDeferred, CBaseWaterViewDeferred );
public:
	CAboveWaterViewDeferred(CViewRender *pMainView) :
		CBaseWaterViewDeferred( pMainView ),
		m_ReflectionView( pMainView ),
		m_RefractionView( pMainView ),
		m_IntersectionView( pMainView )
	{}

	void Setup(  const CViewSetup &view, bool bDrawSkybox, const VisibleFogVolumeInfo_t &fogInfo, const WaterRenderInfo_t& waterInfo );
	void			Draw();
	void			DrawWaterSubViewsOnly( bool &bSubViewsRan );

	virtual bool	ShouldCacheLists() { return true; }

	// HL2RPM: wet surfaces + weather fog on the lit opaque scene, as CSimpleWorldViewDeferred.
	// With water in sight the main view is drawn by this class, which had none: the wet
	// look and the height fog vanished whenever water came into view. (Only this view's own
	// pass - the reflection/refraction views below keep the empty one.)
	virtual void	OnPostOpaque() { WeatherRender_PostOpaque( *this ); DeferredSoftParticleDepth( *this ); }
	virtual bool	IsMainCompositeView() const { return true; }

	class CReflectionView : public CBaseWorldViewDeferred
	{
		DECLARE_CLASS( CReflectionView, CBaseWorldViewDeferred );
	public:
		CReflectionView(CViewRender *pMainView) : CBaseWorldViewDeferred( pMainView ) {}

		void Setup( bool bReflectEntities );
		void Draw();

	private:
		CAboveWaterViewDeferred *GetOuter() { return GET_OUTER( CAboveWaterViewDeferred, m_ReflectionView ); }
	};

	class CRefractionView : public CBaseWorldViewDeferred
	{
		DECLARE_CLASS( CRefractionView, CBaseWorldViewDeferred );
	public:
		CRefractionView(CViewRender *pMainView) : CBaseWorldViewDeferred( pMainView ) {}

		void Setup();
		void Draw();

	private:
		CAboveWaterViewDeferred *GetOuter() { return GET_OUTER( CAboveWaterViewDeferred, m_RefractionView ); }
	};

	class CIntersectionView : public CBaseWorldViewDeferred
	{
		DECLARE_CLASS( CIntersectionView, CBaseWorldViewDeferred );
	public:
		CIntersectionView(CViewRender *pMainView) : CBaseWorldViewDeferred( pMainView ) {}

		void Setup();
		void Draw();

	private:
		CAboveWaterViewDeferred *GetOuter() { return GET_OUTER( CAboveWaterViewDeferred, m_IntersectionView ); }
	};


	friend class CRefractionView;
	friend class CReflectionView;
	friend class CIntersectionView;

	bool m_bViewIntersectsWater;

	CReflectionView m_ReflectionView;
	CRefractionView m_RefractionView;
	CIntersectionView m_IntersectionView;
};


//-----------------------------------------------------------------------------
// Scenes below water
//-----------------------------------------------------------------------------
class CUnderWaterViewDeferred : public CBaseWaterViewDeferred
{
	DECLARE_CLASS( CUnderWaterViewDeferred, CBaseWaterViewDeferred );
public:
	CUnderWaterViewDeferred(CViewRender *pMainView) :
		CBaseWaterViewDeferred( pMainView ),
		m_RefractionView( pMainView )
	{}

	void			Setup( const CViewSetup &view, bool bDrawSkybox, const VisibleFogVolumeInfo_t &fogInfo, const WaterRenderInfo_t& info );
	void			Draw();
	void			DrawWaterSubViewsOnly( bool &bSubViewsRan );

	class CRefractionView : public CBaseWorldViewDeferred
	{
		DECLARE_CLASS( CRefractionView, CBaseWorldViewDeferred );
	public:
		CRefractionView(CViewRender *pMainView) : CBaseWorldViewDeferred( pMainView ) {}

		void Setup();
		void Draw();

		// HL2RPM: above-water geometry seen from underwater uses EnableWorldFog() in composite_ps30
		// (matches WeatherRender_GetForwardFog() cleanly per-pixel; calling WeatherRender_PostOpaque here
		// would project the 16:9 main-view G-buffer depth onto the square _rt_WaterRefraction RT).
		virtual void	OnPostOpaque() {}

	private:
		CUnderWaterViewDeferred *GetOuter() { return GET_OUTER( CUnderWaterViewDeferred, m_RefractionView ); }
	};

	friend class CRefractionView;

	bool m_bDrawSkybox; // @MULTICORE (toml 8/17/2006): remove after setup hoisted

	CRefractionView m_RefractionView;
};

bool CBaseWorldViewDeferred::AdjustView( float waterHeight )
{
	if( m_DrawFlags & DF_RENDER_REFRACTION )
	{
		ITexture *pTexture = GetWaterRefractionTexture();

		// Use the aspect ratio of the main view! So, don't recompute it here
		x = y = 0;
		width = pTexture->GetActualWidth();
		height = pTexture->GetActualHeight();

		return true;
	}

	if( m_DrawFlags & DF_RENDER_REFLECTION )
	{
		ITexture *pTexture = GetWaterReflectionTexture();

		// Use the aspect ratio of the main view! So, don't recompute it here
		x = y = 0;
		width = pTexture->GetActualWidth();
		height = pTexture->GetActualHeight();
		angles[0] = -angles[0];
		angles[2] = -angles[2];
		origin[2] -= 2.0f * ( origin[2] - (waterHeight));
		return true;
	}

	return false;
}

// HL2RPM: shadow views build their world lists as shadow depth lists. A normal list drops
// the faces turned away from the view (the side of each BSP node plane the view is on),
// so a wall whose sunlit side is nodraw - vbsp keeps no face there - cast only the thin
// shadow of its edges. Together with the shadow pass drawing both sides (defpass_shadow)
// every face casts.
static ConVar r_deferred_shadow_worldlists( "r_deferred_shadow_worldlists", "1", 0, "Shadow views keep world faces turned away from the light (single-sided walls with nodraw backs cast shadows)" );

// HL2RPM: a shadow view whose world is drawn from the renderer's own meshes takes only the leaves in
// its frustum (CRendering3dView::BuildLeafListsOnly), and a lamp's shadow views need no visibility
// setup of their own then (DrawLightShadowView)
static ConVar r_deferred_shadow_leaflists( "r_deferred_shadow_leaflists", "1", FCVAR_NONE,
	"HL2RPM: shadow views drawing the world from the renderer's meshes collect their renderables from the leaves "
	"in their frustum - no engine world lists, no visibility setup per lamp (0 = the engine's world lists)" );
extern void ClientLeafSystem_SetDeferredPass( bool active, bool bNoTest, const IWorldRenderList *mainList );

static bool ShadowLeafListsUsable( bool bOrtho )
{
	if ( !r_deferred_shadow_leaflists.GetBool() || DeferredWorldMesh_AlsoEngine() || !DeferredWorldMesh_IsReady() )
		return false;
	const int iMeshMode = DeferredWorldMesh_Mode();
	return iMeshMode >= 2 || ( iMeshMode == 1 && bOrtho );
}

void CBaseWorldViewDeferred::DrawSetup( float waterHeight, int nSetupFlags, float waterZAdjust, int iForceViewLeaf,
	bool bShadowDepth )
{
	const view_id_t savedViewID = CurrentViewID();
	const Vector savedOrigin = CurrentViewOrigin();
	const QAngle savedAngles = CurrentViewAngles();

	const bool bViewChanged = AdjustView( waterHeight );
	SetupCurrentView( origin, angles, bShadowDepth ? VIEW_DEFERRED_SHADOW : VIEW_MAIN );

	if ( bViewChanged )
	{
		render->Push3DView( *this, 0, NULL, GetFrustum() );
	}

	const bool bDrawEntities = ( nSetupFlags & DF_DRAW_ENTITITES ) != 0;
	const bool bDrawReflection = ( nSetupFlags & DF_RENDER_REFLECTION ) != 0;
	// HL2RPM: the leaves of the map behind the walls are left out of the main view's world lists
	// (not the shadow views': what the eye can't see still casts its shadow into view)
	static ConVarRef r_worldlistcache( "r_worldlistcache" );
	const bool bCacheLists = ShouldCacheLists() && ( !r_worldlistcache.IsValid() || r_worldlistcache.GetBool() );
	const bool bMainVisDirty = static_cast< CDeferredViewRender * >( m_pMainView )->IsMainViewVisDirty();
	const bool bWorldListAlreadyCached = bCacheLists && bDrawEntities && !bDrawReflection && !bMainVisDirty
		&& s_iLastOccWorldListFrame == gpGlobals->framecount
		&& s_iLastOccForceLeaf == iForceViewLeaf
		&& s_vecLastOccOrigin == origin
		&& s_angLastOccAngles == angles
		&& s_flLastOccFov == fov
		&& s_flLastOccAspect == m_flAspectRatio;
	const bool bOccludeWorld = !IsShadowMapView() && !bDrawReflection && bDrawEntities && !bWorldListAlreadyCached;
	bool bLeafLists = false;
	{
		CCPUProfScope profLists( IsShadowMapView() ? "sh_worldlists" : "v_worldlists" );
		if ( bShadowDepth && IsShadowMapView() && ShadowLeafListsUsable( m_bOrtho ) )
			bLeafLists = BuildLeafListsOnly();
		if ( !bLeafLists )
		{
			if ( bOccludeWorld )
				DeferredOcclusion_HideWorldLeaves( origin, angles, fov, m_flAspectRatio );
			BuildWorldRenderLists( bDrawEntities, iForceViewLeaf, ShouldCacheLists(), bShadowDepth && r_deferred_shadow_worldlists.GetBool(), bDrawReflection ? &waterHeight : NULL );
			if ( bOccludeWorld )
			{
				DeferredOcclusion_RestoreWorldLeaves();
				if ( bCacheLists )
				{
					s_iLastOccWorldListFrame = gpGlobals->framecount;
					s_vecLastOccOrigin = origin;
					s_angLastOccAngles = angles;
					s_flLastOccFov = fov;
					s_flLastOccAspect = m_flAspectRatio;
					s_iLastOccForceLeaf = iForceViewLeaf;
				}
			}
		}
	}

	PruneWorldListInfo();

	m_bRenderablesListBuilt = bDrawEntities;
	if ( bDrawEntities )
	{
		CCPUProfScope profRLists( IsShadowMapView() ? "sh_rlists" : "v_rlists" );
		const bool bOptimized = bShadowDepth;
		// HL2RPM: what the walls of the map hide from this camera is left out of the lists (not
		// in the shadow views: what the eye can't see still casts its shadow into view)
		DeferredOcclusion_SetCollecting( !IsShadowMapView() && DeferredOcclusion_IsForView( origin, angles, fov, m_flAspectRatio ) );
		// A cached world list does not reinstall the area frusta. Pair the
		// opaque and forward passes by the actual list, not the frame alone.
		const bool mainList = bCacheLists && !bDrawReflection && !bShadowDepth &&
			savedViewID == VIEW_MAIN && !m_pCustomVisibility;
		ClientLeafSystem_SetDeferredPass( true, bLeafLists, mainList ? m_pWorldRenderList : NULL );
		BuildRenderableRenderLists( bOptimized ? VIEW_SHADOW_DEPTH_TEXTURE : savedViewID );
		ClientLeafSystem_SetDeferredPass( false, false, NULL );
		DeferredOcclusion_SetCollecting( false );

		// HL2RPM (Phase 6): ensure the local player cannot vanish from nearby shadow depth passes
		// when straddling a BSP leaf boundary missed by tight/cached BuildLeafListsOnly() or PVS.
		if ( bShadowDepth && IsShadowMapView() && m_pRenderablesList )
		{
			extern int g_iDeferredShadowExcludeEntIndex;
			C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
			IClientRenderable *pLocalRend = pLocal ? pLocal->GetClientRenderable() : NULL;
			if ( pLocal && pLocalRend && pLocal->GetModel() && !pLocal->IsEffectActive( EF_NODRAW )
				&& pLocal->IsAlive() && pLocal->entindex() != g_iDeferredShadowExcludeEntIndex
#ifdef MAPBASE
				&& ( pLocal->DrawingLegs() || pLocal->DrawingPlayerModelExternally() )
#endif
				)
			{
				const Vector vecCenter = pLocal->WorldSpaceCenter();
				bool bNearShadow = m_bOrtho;
				if ( !bNearShadow )
				{
					const Vector vecDelta = vecCenter - origin;
					if ( vecDelta.LengthSqr() <= ( zFar + 64.0f ) * ( zFar + 64.0f ) )
					{
						Vector vecFwd;
						AngleVectors( angles, &vecFwd );
						bNearShadow = ( DotProduct( vecDelta, vecFwd ) >= -48.0f );
					}
				}
				if ( bNearShadow )
				{
					CClientRenderablesList::CEntry *pOpaque = m_pRenderablesList->m_RenderGroups[ RENDER_GROUP_OPAQUE_ENTITY ];
					const int nOpaque = m_pRenderablesList->m_RenderGroupCounts[ RENDER_GROUP_OPAQUE_ENTITY ];
					bool bFound = false;
					for ( int i = 0; i < nOpaque; i++ )
					{
						if ( pOpaque[ i ].m_pRenderable == pLocalRend )
						{
							bFound = true;
							break;
						}
					}
					if ( !bFound )
					{
						CClientRenderablesList::CEntry *pTrans = m_pRenderablesList->m_RenderGroups[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
						const int nTrans = m_pRenderablesList->m_RenderGroupCounts[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
						for ( int i = 0; i < nTrans; i++ )
						{
							if ( pTrans[ i ].m_pRenderable == pLocalRend )
							{
								bFound = true;
								break;
							}
						}
					}
					if ( !bFound && nOpaque < CClientRenderablesList::MAX_GROUP_ENTITIES )
					{
						CClientRenderablesList::CEntry entry;
						Q_memset( &entry, 0, sizeof( entry ) );
						entry.m_pRenderable = pLocalRend;
						entry.m_iWorldListInfoLeaf = ( nOpaque > 0 ) ? pOpaque[ 0 ].m_iWorldListInfoLeaf : 0;
						entry.m_TwoPass = 0;
						entry.m_RenderHandle = pLocalRend->RenderHandle();
						pOpaque[ nOpaque ] = entry;
						m_pRenderablesList->m_RenderGroupCounts[ RENDER_GROUP_OPAQUE_ENTITY ] = nOpaque + 1;
					}
				}
			}
		}

		if ( bShadowDepth )
			CullSmallShadowCasters();
	}

	if ( bViewChanged )
	{
		render->PopView( GetFrustum() );
	}

	SetupCurrentView( savedOrigin, savedAngles, savedViewID );
}

extern void DeferredWarmStaticCasters();
static bool HasOpaqueStudioParts( const CClientRenderablesList::CEntry &entry );
static unsigned int HashCascadeAnimPose( C_BaseAnimating *pAnim );

// Reuse beyond the normal cadence is safe only if the entities drawn
// into this tile are still present in the same pose. This includes doors,
// props and off-screen casters. Never retain renderable pointers.
struct CachedSunCaster
{
	CHandle<C_BaseEntity> entity;
	Vector origin;
	QAngle angles;
	int model, body, skin, sequence;
	unsigned int pose;
	float scale, cycle;
	bool casts;
};

struct CachedSunCasters
{
	CUtlVector<CachedSunCaster> objects;
	int frame;
	int entityCount;

	void Capture( const CClientRenderablesList &list )
	{
		frame = -1;
		objects.RemoveAll();
		C_BasePlayer *local = C_BasePlayer::GetLocalPlayer();
		for ( int g = RENDER_GROUP_OPAQUE_ENTITY_HUGE; g <= RENDER_GROUP_OPAQUE_BRUSH; ++g )
		{
			if ( g <= RENDER_GROUP_OPAQUE_ENTITY && ( g & 1 ) == ( RENDER_GROUP_OPAQUE_STATIC_HUGE & 1 ) )
				continue; // Static props are immutable.
			if ( g != RENDER_GROUP_OPAQUE_BRUSH && g > RENDER_GROUP_TRANSLUCENT_ENTITY )
				continue;
			const int count = list.m_RenderGroupCounts[g];
			const CClientRenderablesList::CEntry *entries = list.m_RenderGroups[g];
			for ( int i = 0; i < count; ++i )
			{
				IClientRenderable *r = entries[i].m_pRenderable;
				IClientUnknown *unknown = r ? r->GetIClientUnknown() : NULL;
				C_BaseEntity *ent = unknown ? unknown->GetBaseEntity() : NULL;
				if ( !r || !r->GetModel() || ( !ent && unknown && staticpropmgr->IsStaticProp( unknown ) ) )
					continue;
				if ( g == RENDER_GROUP_TRANSLUCENT_ENTITY && !HasOpaqueStudioParts( entries[i] ) )
					continue;
				if ( !ent || !ent->GetRefEHandle().IsValid() )
					return;
				if ( ent == local )
					continue; // Separate checks track legs and pose parameters.
				C_BaseAnimating *anim = ent->GetBaseAnimating();
				if ( ( anim && anim->IsRagdoll() ) || objects.Count() >= 512 )
					return;
				CachedSunCaster &rec = objects[objects.AddToTail()];
				rec.entity = ent;
				rec.origin = ent->GetRenderOrigin();
				rec.angles = ent->GetRenderAngles();
				rec.model = ent->GetModelIndex();
				rec.body = ent->GetBody();
				rec.skin = ent->GetSkin();
				rec.sequence = anim ? anim->GetSequence() : -1;
				rec.cycle = anim ? anim->GetCycle() : 0.0f;
				rec.scale = anim ? anim->GetModelScale() : 1.0f;
				rec.pose = HashCascadeAnimPose( anim );
				rec.casts = !ent->IsEffectActive( EF_NOSHADOW );
			}
		}
		entityCount = cl_entitylist->NumberOfEntities( false );
		frame = gpGlobals->framecount;
	}

	bool Unchanged( int lastDraw ) const
	{
		if ( frame != lastDraw || entityCount != cl_entitylist->NumberOfEntities( false ) )
			return false;
		FOR_EACH_VEC( objects, i )
		{
			const CachedSunCaster &rec = objects[i];
			C_BaseEntity *ent = rec.entity.Get();
			if ( !ent || ent->IsDormant() || ent->IsEffectActive( EF_NODRAW ) ||
				( !ent->IsEffectActive( EF_NOSHADOW ) ) != rec.casts ||
				ent->GetModelIndex() != rec.model || ent->GetRenderOrigin() != rec.origin ||
				ent->GetRenderAngles() != rec.angles || ent->GetBody() != rec.body || ent->GetSkin() != rec.skin )
				return false;
			C_BaseAnimating *anim = ent->GetBaseAnimating();
			if ( anim && ( anim->GetSequence() != rec.sequence || anim->GetCycle() != rec.cycle || anim->IsRagdoll() ||
				anim->GetModelScale() != rec.scale || HashCascadeAnimPose( anim ) != rec.pose ) )
				return false;
		}
		return true;
	}
};
static CachedSunCasters s_CachedSunCasters[3];

extern void DeferredDrawStaticCasters( CClientRenderablesList &list, int cascade, bool rain );

void CBaseWorldViewDeferred::CullSmallShadowCasters()
{
	const float flRatio = GetShadowCasterCullRatio();
	const CDeferredShadowReceivers *pReceivers = GetShadowReceivers();
	if ( ( !pReceivers && flRatio <= 0.0f ) || !m_pRenderablesList )
		return;

	const Vector &vecCamera = MainViewOrigin();
	const int iCascade = GetShadowCascadeIndex();
	const uintp uCascadeSalt = ( iCascade >= 0 ) ? ( (uintp)( iCascade + 1 ) * (uintp)0x9E3779B9u ) : 0u;
	const float flDropRatio = flRatio * 0.80f;
	const float flShowRatio = flRatio * 1.15f;
	const int iCurFrame = gpGlobals->framecount;
	if ( s_SmallShadowCasterKept.Count() > 8192 )
	{
		// Evict stale/oldest entries instead of flushing active hysteresis state across the whole map.
		CUtlVector< uintp > staleKeys;
		for ( int iMaxAge = 120; iMaxAge >= 15 && s_SmallShadowCasterKept.Count() > 6144; iMaxAge >>= 1 )
		{
			staleKeys.RemoveAll();
			FOR_EACH_MAP_FAST( s_SmallShadowCasterKept, hCur )
			{
				if ( ( iCurFrame - s_SmallShadowCasterKept[ hCur ].iLastFrame ) > iMaxAge )
					staleKeys.AddToTail( s_SmallShadowCasterKept.Key( hCur ) );
			}
			for ( int k = 0; k < staleKeys.Count(); k++ )
				s_SmallShadowCasterKept.Remove( staleKeys[ k ] );
		}
	}
	for ( int g = RENDER_GROUP_OPAQUE_STATIC_HUGE; g <= RENDER_GROUP_OPAQUE_ENTITY; g++ )
	{
		CClientRenderablesList::CEntry *pEntries = m_pRenderablesList->m_RenderGroups[g];
		const int nCount = m_pRenderablesList->m_RenderGroupCounts[g];
		int nKept = 0;
		for ( int i = 0; i < nCount; i++ )
		{
			IClientRenderable *pRenderable = pEntries[i].m_pRenderable;
			if ( pRenderable )
			{
				Vector vecMins, vecMaxs;
				pRenderable->GetRenderBoundsWorldspace( vecMins, vecMaxs );
				if ( pReceivers && pReceivers->Cull( vecMins, vecMaxs ) )
					continue;
				if ( flRatio <= 0.0f )
				{
					pEntries[nKept++] = pEntries[i];
					continue;
				}
				const float flRadius = ( vecMaxs - vecMins ).Length() * 0.5f;
				const Vector vecCenter = ( vecMins + vecMaxs ) * 0.5f;
				const float flDist = vecCenter.DistTo( vecCamera );
				const uintp uKey = (uintp)pRenderable ^ uCascadeSalt;
				const unsigned short hIdx = s_SmallShadowCasterKept.Find( uKey );
				bool bKeep = true;
				if ( hIdx != s_SmallShadowCasterKept.InvalidIndex() )
				{
					SmallShadowCasterEntry_t &entry = s_SmallShadowCasterKept[ hIdx ];
					bKeep = entry.bKept ? ( flRadius >= flDist * flDropRatio ) : ( flRadius >= flDist * flShowRatio );
					entry.bKept = bKeep;
					entry.iLastFrame = iCurFrame;
				}
				else
				{
					bKeep = ( flRadius >= flDist * flRatio );
					if ( flRadius >= flDist * flDropRatio && flRadius <= flDist * flShowRatio )
					{
						SmallShadowCasterEntry_t entry = { bKeep, iCurFrame };
						s_SmallShadowCasterKept.Insert( uKey, entry );
					}
				}
				if ( !bKeep )
					continue;
			}
			pEntries[nKept++] = pEntries[i];
		}
		m_pRenderablesList->m_RenderGroupCounts[g] = nKept;
	}
}

extern ConVar r_deferred_translucent_weather_fog;

void CBaseWorldViewDeferred::DrawExecute( float waterHeight, view_id_t viewID, float waterZAdjust, bool bShadowDepth )
{
	const view_id_t savedViewID = CurrentViewID();
	const Vector savedOrigin = CurrentViewOrigin();
	const QAngle savedAngles = CurrentViewAngles();

	// @MULTICORE (toml 8/16/2006): rethink how, where, and when this is done...
	SetupCurrentView( origin, angles, VIEW_DEFERRED_SHADOW );
	//MaybeInvalidateLocalPlayerAnimation();
	//g_pClientShadowMgr->ComputeShadowTextures( *this, m_pWorldListInfo->m_LeafCount, m_pWorldListInfo->m_pLeafList );
	MaybeInvalidateLocalPlayerAnimation();

	// Make sure sound doesn't stutter (main view only; avoid 15-40x redundant calls across shadow/reflection sub-views)
	if ( !bShadowDepth && viewID == VIEW_MAIN )
		engine->Sound_ExtraUpdate();

	SetupCurrentView( origin, angles, viewID );

	// Update our render view flags.
	const int iDrawFlagsBackup = m_DrawFlags;
	m_DrawFlags |= m_pMainView->GetBaseDrawFlags();

	PushView( waterHeight );

	CMatRenderContextPtr pRenderContext( materials );

	ITexture *pSaveFrameBufferCopyTexture = pRenderContext->GetFrameBufferCopyTexture( 0 );
	if ( engine->GetDXSupportLevel() >= 80 )
	{
		pRenderContext->SetFrameBufferCopyTexture( GetPowerOfTwoFrameBufferTexture() );
	}

	pRenderContext.SafeRelease();

	//helper::bDisableDecalRendering = m_bDrawWorldNormal;

	// During shadow pass, disable world decals to prevent engine-internal
	// Subrect shader from writing decals into the shadow depth buffer.
	static ConVarRef r_drawdecals( "r_drawdecals" );
	const int iOldDrawDecals = r_drawdecals.IsValid() ? r_drawdecals.GetInt() : -1;
	if ( bShadowDepth && r_drawdecals.IsValid() )
		r_drawdecals.SetValue( 0 );

	// HL2RPM: the world of a shadow map comes from the renderer's own meshes of the map
	// (deferred_worldmesh.cpp): the engine's world lists drop materials past 127 mesh changes -
	// on a map with hundreds of materials walls cast no shadow in the views that see all of it
	const bool bProfMain = !bShadowDepth && IsMainCompositeView();
	bool bWorldDrawn = false;
	if ( IsShadowMapView() )
	{
		const int iMeshMode = DeferredWorldMesh_Mode();
		if ( iMeshMode >= 2 || ( iMeshMode == 1 && m_bOrtho ) )
		{
			if ( DeferredWorldMesh_AlsoEngine() )
				DrawWorldDeferred( waterZAdjust );
			{
				CPUPROF_SCOPE( "sh_worldmesh" );
				bWorldDrawn = DeferredWorldMesh_DrawShadowCasters( GetShadowReceivers(), m_bOrtho );
			}
			if ( DeferredWorldMesh_AlsoEngine() )
				bWorldDrawn = true;
		}
	}
	// (a view with leaf lists only has no engine world list to draw)
	if ( !bWorldDrawn && m_pWorldRenderList )
	{
		CCPUProfScope profWorld( bShadowDepth ? "sh_world" : "v_world" );
		GPUPROF_SCOPE_IF( "c_world", bProfMain );
		DrawWorldDeferred( waterZAdjust );
	}

	if ( bShadowDepth && iOldDrawDecals >= 0 )
		r_drawdecals.SetValue( iOldDrawDecals );

	// HL2RPM: only with a renderables list of this view's own. A view drawn without entities
	// (the reflection of a water without $reflectentities) builds none and read whatever the
	// pointer held - freed memory: a crash in DrawOpaqueRenderables_DrawBrushModels
	// HL2RPM: the ropes (wires) are drawn by a forward shader at the end of the opaque
	// entities - in every pass: into the G-buffer (color where a normal belongs, no depth), into
	// the shadow maps, and in the composite before the weather pass, which then saw the sky's
	// depth behind them: black wires, sharp and unfogged, in front of buildings fading into the
	// rain. Not in the G-buffer and shadow passes; in the main composite after the weather pass,
	// with the fog the translucents get.
	const bool bCompositeOpaqueParts = !bShadowDepth && IsMainCompositeView();
	const bool bHoldRopes = bShadowDepth || IsMainGBufferView() || bCompositeOpaqueParts || !ShouldDrawTranslucents();
	g_bDeferredHoldRopes = bHoldRopes;
	if ( m_bRenderablesListBuilt && m_pRenderablesList )
	{
		CCPUProfScope profProps( bShadowDepth ? "sh_props" : "v_props" );
		GPUPROF_SCOPE_IF( "c_props", bProfMain );
		const int shadowTile = bShadowDepth ? GetShadowCascadeIndex() : -1;
		if ( r_csm_static_reuse.GetBool() && shadowTile >= 0 && shadowTile < 3 && !g_bDeferredRainOcclusionPass )
			s_CachedSunCasters[shadowTile].Capture( *m_pRenderablesList );
		static const char * const shadowModels[] = { "models0", "models1", "models2", "models3" };
		GPUPROF_SCOPE_IF( shadowModels[clamp( shadowTile, 0, 3 )], shadowTile >= 0 );
		if ( bShadowDepth && IsShadowMapView() && ( shadowTile > 0 || g_bDeferredRainOcclusionPass ) )
		{
			GPUPROF_SCOPE( "rigid" );
			DeferredDrawStaticCasters( *m_pRenderablesList, shadowTile, g_bDeferredRainOcclusionPass );
		}
		m_bFilterGBufferForceOpaque = IsMainGBufferView();
		DrawOpaqueRenderablesDeferred( false );
		m_bFilterGBufferForceOpaque = false;
	}
	g_bDeferredHoldRopes = false;

	// HL2RPM: the shadows of the grass (the sun's nearest cascades)
	if ( bShadowDepth && IsShadowMapView() && WantsDetailSpriteShadows() )
		DrawDetailSpriteShadowCasters();

	// HL2RPM: what belongs to the opaque scene but sits in the translucent lists - into the
	// G-buffer, and composited before the weather pass
	bool bDetailSpritesDrawn = false;
	if ( IsMainGBufferView() )
	{
		DrawTranslucentModelsOpaqueParts( false );
		DrawDetailSpritesOpaque();
	}
	else if ( bCompositeOpaqueParts )
	{
		GPUPROF_SCOPE_IF( "c_sprites", bProfMain );
		DrawTranslucentModelsOpaqueParts( true );
		bDetailSpritesDrawn = DrawDetailSpritesOpaque();
	}
	else if ( bShadowDepth && IsShadowMapView() )
	{
		// Draw opaque submeshes of studio models/static props with translucent parts (e.g. non-$mostlyopaque
		// vehicles with glass, buildings with windows, fading props) so they cast accurate shadows & block volumetrics.
		DrawTranslucentModelsOpaqueParts( false );
	}
	else if ( !bShadowDepth && !ShouldDrawTranslucents() )
	{
		// Planar puddle reflections skip translucents, so explicitly draw opaque submeshes of
		// vehicles/buildings-with-windows/fading props (RENDER_GROUP_TRANSLUCENT_ENTITY) into the reflection!
		DrawTranslucentModelsOpaqueParts( true );
	}

	if ( !bShadowDepth )
	{
		// HL2RPM: the passes of OnPostOpaque are full screen quads - without the view's height
		// clip plane. With the eye right at a water's surface (the view plane cuts the water) the
		// main view is drawn clipped at the water's height, and the plane clipped the quads too:
		// no weather fog, no wet surfaces on anything while wading into a pool or swimming at the
		// surface ("objects turn fullbright when I get into the water").
		CMatRenderContextPtr pPostContext( materials );
		const MaterialHeightClipMode_t clipMode = pPostContext->GetHeightClipMode();
		if ( clipMode != MATERIAL_HEIGHTCLIPMODE_DISABLE )
			pPostContext->SetHeightClipMode( MATERIAL_HEIGHTCLIPMODE_DISABLE );
		pPostContext.SafeRelease();

		{
			GPUPROF_SCOPE_IF( "c_postopaque", bProfMain );
			OnPostOpaque();
		}

		if ( bCompositeOpaqueParts )
			DeferredWorldMesh_DebugDraw();

		if ( clipMode != MATERIAL_HEIGHTCLIPMODE_DISABLE )
		{
			pPostContext.GetFrom( materials );
			pPostContext->SetHeightClipMode( clipMode );
			pPostContext.SafeRelease();
		}
	}

	//if (!m_bDrawWorldNormal)
	if ( ShouldDrawTranslucents() )
	{
		if ( m_DrawFlags & DF_DRAW_ENTITITES )
		{
			if (!bShadowDepth)
			{
				// (the sprites are in the frame already; the rest of the translucent pass gets the
				// weather's fog from its own shaders)
				if ( bDetailSpritesDrawn )
					DetailObjectSystem()->SuppressTranslucentSprites( true );
				const bool bWeatherFog = bCompositeOpaqueParts && !IsEyeInFogVolume()
					&& r_deferred_translucent_weather_fog.GetBool() && ( IsWorldFogOverridden() ? EnableWorldFogWithWeather() : ApplyMainForwardWeatherFog() );

				// (the ropes held back above: their cache is still this view's)
				if ( bCompositeOpaqueParts && m_bRenderablesListBuilt && m_pRenderablesList )
					RopeManager()->DrawRenderCache( false );

				{
					GPUPROF_SCOPE_IF( "c_translucent", bProfMain );
					DrawTranslucentRenderables( false, false );
					DrawNoZBufferTranslucentRenderables();
				}

				if ( bWeatherFog )
					EnableWorldFog();
				if ( bDetailSpritesDrawn )
					DetailObjectSystem()->SuppressTranslucentSprites( false );
			}
		}
		else if ( !bShadowDepth )
		{
			// Draw translucent world brushes only, no entities
			DrawTranslucentWorldInLeaves( false );
		}
	}

	pRenderContext.GetFrom( materials );
	pRenderContext->SetFrameBufferCopyTexture( pSaveFrameBufferCopyTexture );
	PopView();

	m_DrawFlags = iDrawFlagsBackup;

	SetupCurrentView( savedOrigin, savedAngles, savedViewID );
	//helper::bDisableDecalRendering = false;
}

void CBaseWorldViewDeferred::PushView( float waterHeight )
{
	// Refraction needs a narrow overlap to hide gaps where a brush
	// meets the plane. In the mirror that same overlap exposes strips
	// of the seafloor at grazing angles, especially on 3D sky water.
	if ( !( m_DrawFlags & DF_RENDER_REFLECTION ) )
		waterHeight += ( m_DrawFlags & DF_FUDGE_UP ) ? 2.0f : -2.0f;

	MaterialHeightClipMode_t clipMode = MATERIAL_HEIGHTCLIPMODE_DISABLE;
	static ConVarRef mat_clipz( "mat_clipz" );
	if ( ( m_DrawFlags & DF_CLIP_Z ) && mat_clipz.IsValid() && mat_clipz.GetBool() )
	{
		if( m_DrawFlags & DF_CLIP_BELOW )
		{
			clipMode = MATERIAL_HEIGHTCLIPMODE_RENDER_ABOVE_HEIGHT;
		}
		else
		{
			clipMode = MATERIAL_HEIGHTCLIPMODE_RENDER_BELOW_HEIGHT;
		}
	}

	CMatRenderContextPtr pRenderContext( materials );

	if( m_DrawFlags & DF_RENDER_REFRACTION )
	{
		pRenderContext->SetFogZ( waterHeight );
		pRenderContext->SetHeightClipZ( waterHeight );
		pRenderContext->SetHeightClipMode( clipMode );

		// Have to re-set up the view since we reset the size
		render->Push3DView( *this, m_ClearFlags, GetWaterRefractionTexture(), GetFrustum() );

		return;
	}

	if( m_DrawFlags & DF_RENDER_REFLECTION )
	{
		ITexture *pTexture = GetWaterReflectionTexture();

		pRenderContext->SetFogZ( waterHeight );

		bool bSoftwareUserClipPlane = g_pMaterialSystemHardwareConfig->UseFastClipping();
		static ConVarRef r_eyewaterepsilon( "r_eyewaterepsilon" );
		const float flEyeWaterEpsilon = r_eyewaterepsilon.IsValid() ? r_eyewaterepsilon.GetFloat() : 10.0f;
		if( bSoftwareUserClipPlane && ( origin[2] > waterHeight - flEyeWaterEpsilon ) )
		{
			waterHeight = origin[2] + flEyeWaterEpsilon;
		}

		pRenderContext->SetHeightClipZ( waterHeight );
		pRenderContext->SetHeightClipMode( clipMode );

		render->Push3DView( *this, m_ClearFlags, pTexture, GetFrustum() );
		return;
	}

	if ( m_ClearFlags & ( VIEW_CLEAR_DEPTH | VIEW_CLEAR_COLOR | VIEW_CLEAR_STENCIL ) )
	{
		if ( m_ClearFlags & VIEW_CLEAR_OBEY_STENCIL )
		{
			pRenderContext->ClearBuffersObeyStencil( m_ClearFlags & VIEW_CLEAR_COLOR, m_ClearFlags & VIEW_CLEAR_DEPTH );
		}
		else
		{
			pRenderContext->ClearBuffers( m_ClearFlags & VIEW_CLEAR_COLOR, m_ClearFlags & VIEW_CLEAR_DEPTH, m_ClearFlags & VIEW_CLEAR_STENCIL );
		}
	}

	pRenderContext->SetHeightClipMode( clipMode );
	if ( clipMode != MATERIAL_HEIGHTCLIPMODE_DISABLE )
	{
		pRenderContext->SetHeightClipZ( waterHeight );
	}
}

void CBaseWorldViewDeferred::PopView()
{
	CMatRenderContextPtr pRenderContext( materials );

	pRenderContext->SetHeightClipMode( MATERIAL_HEIGHTCLIPMODE_DISABLE );
	if( m_DrawFlags & (DF_RENDER_REFRACTION | DF_RENDER_REFLECTION) )
	{
		if ( IsX360() )
		{
			// these renders paths used their surfaces, so blit their results
			if ( m_DrawFlags & DF_RENDER_REFRACTION )
			{
				pRenderContext->CopyRenderTargetToTextureEx( GetWaterRefractionTexture(), NULL, NULL );
			}
			if ( m_DrawFlags & DF_RENDER_REFLECTION )
			{
				pRenderContext->CopyRenderTargetToTextureEx( GetWaterReflectionTexture(), NULL, NULL );
			}
		}

		render->PopView( GetFrustum() );
	}
}

void CBaseWorldViewDeferred::DrawWorldDeferred( float waterZAdjust )
{
	DrawWorld( waterZAdjust );
}

// HL2RPM dev: what the renderables lists of the views hold (two-pass models by name)
static ConVar r_deferred_debug_lists( "r_deferred_debug_lists", "0", 0, "Dev: print the renderables lists of the deferred views once a second" );
static void DebugPrintRenderablesList( CClientRenderablesList *pList, const char *pszView )
{
	static float s_flNext = 0.0f;
	static int s_nPrinted = 0;
	if ( gpGlobals->realtime >= s_flNext )
	{
		s_flNext = gpGlobals->realtime + 1.0f;
		s_nPrinted = 0;
	}
	if ( s_nPrinted++ > 8 )
		return;
	Msg( "[lists] %s:", pszView );
	for ( int g = 0; g < RENDER_GROUP_COUNT; g++ )
		Msg( " %d", pList->m_RenderGroupCounts[g] );
	Msg( "\n" );
	for ( int g = 0; g < RENDER_GROUP_COUNT; g++ )
	{
		for ( int i = 0; i < pList->m_RenderGroupCounts[g]; i++ )
		{
			const CClientRenderablesList::CEntry &e = pList->m_RenderGroups[g][i];
			if ( !e.m_pRenderable || !e.m_pRenderable->GetModel() )
				continue;
			const char *pszModel = modelinfo->GetModelName( e.m_pRenderable->GetModel() );
			if ( e.m_TwoPass || ( pszModel && V_stristr( pszModel, "fullscale" ) ) )
				Msg( "[lists]   group %d twopass %d %s\n", g, e.m_TwoPass ? 1 : 0, pszModel ? pszModel : "?" );
		}
	}
}

// HL2RPM: a model with one translucent material among opaque ones is a translucent renderable;
// only when the engine flags it two-pass (not always: the full scale row houses of demo_map
// with their translucent antenna aren't) is it drawn in the opaque pass as well. Otherwise it was
// drawn only with the translucents, after the lighting: its opaque facade never got into the
// G-buffer and its composite read the light of whatever was behind it - the 3D skybox city: the
// shapes of the skybox buildings showed "through" the houses of the map. Their opaque parts are
// drawn into the G-buffer here (STUDIO_TWOPASS without STUDIO_TRANSPARENCY = opaque meshes only);
// the translucent pass draws them as before and now reads their own light.
//
// The same in the composite of the main view (bComposite), ahead of the weather pass - drawn
// with the translucents these facades stayed dry and unfogged in the rain ("fullbright" houses
// next to fogged ones) - and the entry is marked: the translucent pass then draws only the
// translucent meshes (the antenna).
//
// A model fading with distance (static props, and entities with fade distances) is a
// translucent renderable for as long as it fades: lit by whatever is behind it, without shadow
// and fog - a distant tree turned into a crisp dark shape. It is drawn solid until it is gone.
// An entity with a render alpha, mode or fx of its own is see-through on purpose and left alone.
static ConVar r_deferred_gbuffer_translucent_models( "r_deferred_gbuffer_translucent_models", "1", 0,
	"Draw the opaque parts of translucent (not two-pass) models with the opaque scene: G-buffer and composite" );
static ConVar r_deferred_solid_fading_props( "r_deferred_solid_fading_props", "1", 0,
	"Props fading with distance are drawn solid (fading they are lit by what is behind them)" );
ConVar r_deferred_translucent_weather_fog( "r_deferred_translucent_weather_fog", "1", 0,
	"The weather's height fog on what is drawn after the weather pass (water, particles, glass)" );
enum StudioModelMatFlags_e
{
	MODEL_MAT_HAS_OPAQUE_DEFERRED  = ( 1 << 0 ),
	MODEL_MAT_HAS_NON_DEFERRED     = ( 1 << 1 ),
	MODEL_MAT_IS_FORCE_OPAQUE      = ( 1 << 2 ),
	MODEL_MAT_IS_IGNOREZ           = ( 1 << 3 ),
	MODEL_MAT_ALL_EXPLICIT_CLOUD   = ( 1 << 4 ),
	MODEL_MAT_HAS_FIELD            = ( 1 << 5 ),
};

static CUtlMap< const model_t *, uint8 > s_StudioModelMatCache( DefLessFunc( const model_t * ) );
static CUtlMap< const model_t *, uint8 > s_StudioPanelCache( DefLessFunc( const model_t * ) );
static int s_iStudioModelMatCount = -1;
static int s_iStudioModelMatReplaceGen = -1;

static bool IsReplaceableOpaqueStockShader( IMaterial *pMat, const char *pszShader )
{
	if ( !pMat || !pszShader || pMat->IsTranslucent() || pMat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE ) )
		return false;
	const char *s = pszShader;
	if ( V_strnicmp( s, "SDK_", 4 ) == 0 )
		s += 4;
	if ( V_strnicmp( s, "VertexLitGeneric", 16 ) == 0
		|| V_strnicmp( s, "LightmappedGeneric", 18 ) == 0
		|| V_strnicmp( s, "WorldVertexTransition", 21 ) == 0
		|| V_strnicmp( s, "MultiBlend", 10 ) == 0
		|| V_strnicmp( s, "WorldTwoTextureBlend", 20 ) == 0
		|| V_strnicmp( s, "Lightmapped_4WayBlend", 21 ) == 0 )
		return true;
	if ( V_strnicmp( s, "Eyes", 4 ) == 0 && ( s[ 4 ] == '\0' || s[ 4 ] == '_' ) )
		return true;
	if ( V_strnicmp( s, "Teeth", 5 ) == 0 && ( s[ 5 ] == '\0' || s[ 5 ] == '_' ) )
		return true;
	return false;
}

void DeferredModelMatCache_Clear()
{
	s_StudioModelMatCache.RemoveAll();
	s_StudioPanelCache.RemoveAll();
	s_iStudioModelMatCount = materials ? materials->GetNumMaterials() : -1;
	s_iStudioModelMatReplaceGen = DeferredMaterials_GetReplaceGeneration();
}

static bool IsExplicitCloudOrTransShader( IMaterial *pMat, const char *pszShader )
{
	if ( !pMat || !pszShader )
		return false;
	if ( pMat->IsTranslucent() || pMat->GetMaterialVarFlag( MATERIAL_VAR_ADDITIVE ) )
		return true;
	return V_stristr( pszShader, "VolumeClouds" ) != NULL
		|| V_stristr( pszShader, "Sprite" ) != NULL
		|| V_stristr( pszShader, "Refract" ) != NULL
		|| V_stristr( pszShader, "Modulate" ) != NULL;
}

static uint8 ClassifyStudioModelMaterials( const model_t *pModel, bool bAllowUnreplacedOpaque = false )
{
	if ( !pModel || modelinfo->GetModelType( pModel ) != mod_studio )
		return 0;
	const int nLoadedMats = materials ? materials->GetNumMaterials() : -1;
	const int nReplaceGen = DeferredMaterials_GetReplaceGeneration();
	if ( nLoadedMats != s_iStudioModelMatCount || nReplaceGen != s_iStudioModelMatReplaceGen )
		DeferredModelMatCache_Clear();
	const unsigned short idx = s_StudioModelMatCache.Find( pModel );
	if ( idx != s_StudioModelMatCache.InvalidIndex() )
		return s_StudioModelMatCache[ idx ];

	uint8 uFlags = 0;
	const studiohdr_t *pHdr = modelinfo->GetStudiomodel( pModel );
	if ( !pHdr )
		return MODEL_MAT_HAS_OPAQUE_DEFERRED | MODEL_MAT_HAS_NON_DEFERRED;
	if ( ( pHdr->flags & STUDIOHDR_FLAGS_FORCE_OPAQUE ) != 0 )
		uFlags |= MODEL_MAT_IS_FORCE_OPAQUE;

	const int nMats = modelinfo->GetModelMaterialCount( pModel );
	bool bCacheable = ( nMats > 0 );
	bool bHasUnknownMat = ( nMats <= 0 );
	bool bAllExplicitCloud = ( nMats > 0 );
	if ( nMats > 0 )
	{
		CUtlVectorFixedGrowable< IMaterial *, 16 > mats;
		mats.SetCount( nMats );
		modelinfo->GetModelMaterials( pModel, nMats, mats.Base() );
		for ( int i = 0; i < nMats; i++ )
		{
			IMaterial *pMat = mats[ i ];
			if ( !pMat || pMat->IsErrorMaterial() )
			{
				bCacheable = false;
				bHasUnknownMat = true;
				continue;
			}
			// Keep inspecting shader metadata even before first-draw precache so non-deferred
			// FORCE_OPAQUE skybox cloud shells (e.g. combine_citadelcloud003.mdl / VolumeClouds)
			// are classified accurately immediately without caching an unprecached entry.
			if ( !pMat->IsPrecached() )
				bCacheable = false;
			if ( pMat->GetMaterialVarFlag( MATERIAL_VAR_IGNOREZ ) )
				uFlags |= MODEL_MAT_IS_IGNOREZ;
			const char *pszShader = pMat->GetShaderName();
			if ( !pszShader || !pszShader[0] )
			{
				bCacheable = false;
				bHasUnknownMat = true;
				continue;
			}
			bool bDeferred = ( V_strnicmp( pszShader, "DEFERRED_", 9 ) == 0 );
			if ( !bDeferred && IsReplaceableOpaqueStockShader( pMat, pszShader ) )
			{
				// HL2RPM (Phase 6/6b): in the main-world G-buffer, lazily replace late-precached FORCE_OPAQUE
				// NPC/model stock shaders (e.g. vortigaunt.mdl, combine_soldier.mdl) spawned after startup sweep
				// retries expire; never fabricate MODEL_MAT_HAS_OPAQUE_DEFERRED for 3D skybox models.
				if ( bAllowUnreplacedOpaque && pMat->IsPrecached() && DeferredMaterials_TryReplaceMaterial( pMat ) )
				{
					bCacheable = false;
					pszShader = pMat->GetShaderName();
					bDeferred = ( pszShader && V_strnicmp( pszShader, "DEFERRED_", 9 ) == 0 );
				}
				if ( !bDeferred )
				{
					bCacheable = false;
					bAllExplicitCloud = false;
					uFlags |= MODEL_MAT_HAS_NON_DEFERRED;
					if ( bAllowUnreplacedOpaque )
						uFlags |= MODEL_MAT_HAS_OPAQUE_DEFERRED;
					continue;
				}
			}
			if ( bDeferred && !V_stricmp( pszShader, "DEFERRED_FIELD" ) )
				uFlags |= MODEL_MAT_HAS_FIELD;
			if ( bDeferred && !pMat->IsTranslucent() )
			{
				uFlags |= MODEL_MAT_HAS_OPAQUE_DEFERRED;
				bAllExplicitCloud = false;
			}
			else if ( !bDeferred )
			{
				uFlags |= MODEL_MAT_HAS_NON_DEFERRED;
				if ( !IsExplicitCloudOrTransShader( pMat, pszShader ) )
					bAllExplicitCloud = false;
			}
		}
	}
	if ( !bHasUnknownMat && bAllExplicitCloud )
		uFlags |= MODEL_MAT_ALL_EXPLICIT_CLOUD;
	if ( !bCacheable )
	{
		if ( bHasUnknownMat )
		{
			uFlags |= MODEL_MAT_HAS_NON_DEFERRED;
			// Hide uninspectable FORCE_OPAQUE shells in the 3D skybox (e.g. combine_citadelcloud003.mdl,
			// which would otherwise stamp stencil 0x01 on its quad), but keep uninspectable main-world
			// FORCE_OPAQUE models (e.g. vortigaunt.mdl, combine_soldier.mdl) visible in CGBufferView.
			if ( !( uFlags & MODEL_MAT_IS_FORCE_OPAQUE ) || bAllowUnreplacedOpaque )
				uFlags |= MODEL_MAT_HAS_OPAQUE_DEFERRED;
		}
		return uFlags;
	}
	s_StudioModelMatCache.Insert( pModel, uFlags );
	return uFlags;
}

static bool IsRenderableIgnoreZ( IClientRenderable *pRenderable )
{
	if ( !pRenderable )
		return false;
	if ( pRenderable->IgnoresZBuffer() )
		return true;
	const model_t *pModel = pRenderable->GetModel();
	return ( pModel && ( ClassifyStudioModelMaterials( pModel ) & MODEL_MAT_IS_IGNOREZ ) != 0 );
}

static bool HasOpaqueStudioParts( const CClientRenderablesList::CEntry &entry )
{
	IClientRenderable *pRenderable = entry.m_pRenderable;
	// (two-pass ones are in the opaque list already)
	if ( !pRenderable || ( entry.m_TwoPass & CClientRenderablesList::ENTRY_TWOPASS ) )
		return false;
	const model_t *pModel = pRenderable->GetModel();
	if ( !pModel || modelinfo->GetModelType( pModel ) != mod_studio )
		return false;
	if ( !( ClassifyStudioModelMaterials( pModel ) & MODEL_MAT_HAS_OPAQUE_DEFERRED ) )
		return false;
	if ( pRenderable->IgnoresZBuffer() )
		return false;

	if ( pRenderable->GetFxBlend() < 255 )
	{
		if ( !r_deferred_solid_fading_props.GetBool() )
			return false;
		// (a static prop has no entity)
		IClientUnknown *unknown = pRenderable->GetIClientUnknown();
		C_BaseEntity *pEntity = unknown ? unknown->GetBaseEntity() : NULL;
		if ( pEntity && ( pEntity->GetRenderMode() != kRenderNormal || pEntity->GetRenderColor().a != 255
			|| pEntity->m_nRenderFX != kRenderFxNone ) )
			return false;
	}
	return true;
}

void CBaseWorldViewDeferred::DrawTranslucentModelsOpaqueParts( bool bComposite, bool bSkybox )
{
	// (the 3D skybox view builds its list itself and has no DF_DRAW_ENTITITES)
	if ( !m_pRenderablesList || !( bSkybox || ( m_DrawFlags & DF_DRAW_ENTITITES ) ) || !r_deferred_gbuffer_translucent_models.GetBool() )
		return;

	CClientRenderablesList::CEntry *pEntities = m_pRenderablesList->m_RenderGroups[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
	const int nEntities = m_pRenderablesList->m_RenderGroupCounts[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
	for ( int i = 0; i < nEntities; i++ )
	{
		if ( !HasOpaqueStudioParts( pEntities[i] ) )
			continue;
		IClientRenderable *pRenderable = pEntities[i].m_pRenderable;
		float color[3];
		pRenderable->GetColorModulation( color );
		render->SetColorModulation( color );
		render->SetBlend( 1.0f );
		pRenderable->DrawModel( STUDIO_RENDER | STUDIO_TWOPASS );

		if ( bComposite )
			pEntities[i].m_TwoPass |= CClientRenderablesList::ENTRY_OPAQUE_PARTS_DRAWN;
	}
}

void CBaseWorldViewDeferred::MarkTranslucentModelsOpaquePartsDrawn( bool bSkybox )
{
	if ( !m_pRenderablesList || !( bSkybox || ( m_DrawFlags & DF_DRAW_ENTITITES ) ) || !r_deferred_gbuffer_translucent_models.GetBool() )
		return;

	CClientRenderablesList::CEntry *pEntities = m_pRenderablesList->m_RenderGroups[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
	const int nEntities = m_pRenderablesList->m_RenderGroupCounts[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
	for ( int i = 0; i < nEntities; i++ )
	{
		if ( HasOpaqueStudioParts( pEntities[i] ) )
			pEntities[i].m_TwoPass |= CClientRenderablesList::ENTRY_OPAQUE_PARTS_DRAWN;
	}
}

// HL2RPM: the detail sprites (grass tufts) are drawn with the translucents, after the
// G-buffer: lit by the light buffer of whatever was behind them, or with their stock
// material by a color baked per sprite - grass in the shade of a wall was as bright as in the
// sun. With a deferred material (materialsystem_passthru.cpp: alpha-tested DEFERRED_BRUSH)
// they are drawn into the G-buffer here as well (up normal), and the composite of the
// translucent pass lights them with their own depth and normal.
// The composite of the main view draws them here too, with the opaque scene (they are alpha
// tested and write depth): the weather pass that follows wets and fogs them like the ground
// they stand on.
bool CBaseWorldViewDeferred::DrawDetailSpritesOpaque()
{
	static ConVarRef r_DrawDetailProps( "r_DrawDetailProps" );
	if ( !m_pWorldListInfo || !( m_DrawFlags & DF_DRAW_ENTITITES ) || ( r_DrawDetailProps.IsValid() && !r_DrawDetailProps.GetBool() ) )
		return false;

	IMaterial *pMat = DetailObjectSystem()->GetDetailSpriteMaterial();
	const char *pszShader = pMat ? pMat->GetShaderName() : NULL;
	if ( !pszShader || V_strnicmp( pszShader, "DEFERRED_", 9 ) != 0 )
		return false;

	DrawDetailPropsInAllLeaves();
	return true;
}

void CBaseWorldViewDeferred::DrawOpaqueRenderablesDeferred(bool k)
{
	if ( r_deferred_debug_lists.GetBool() && m_pRenderablesList && CurrentViewID() != VIEW_DEFERRED_SHADOW )
		DebugPrintRenderablesList( m_pRenderablesList, ( CurrentViewID() == VIEW_MAIN ) ? "main" : "other" );

	const bool bAnyFilter = m_pRenderablesList && ( m_bFilterGBufferForceOpaque || m_bFilterForwardOnlyOpaque || m_bSkipIgnoreZ || m_bOnlyIgnoreZ );
	if ( !bAnyFilter )
	{
		DrawOpaqueRenderables(k ? DEPTH_MODE_SHADOW : DEPTH_MODE_NORMAL);
		return;
	}

	struct SavedEntry_t
	{
		int iGroup;
		int iIndex;
		IClientRenderable *pRenderable;
	};
	CUtlVectorFixedGrowable< SavedEntry_t, 256 > saved;
	for ( int g = RENDER_GROUP_OPAQUE_STATIC_HUGE; g <= RENDER_GROUP_OPAQUE_ENTITY; ++g )
	{
		CClientRenderablesList::CEntry *pEntries = m_pRenderablesList->m_RenderGroups[ g ];
		const int nCount = m_pRenderablesList->m_RenderGroupCounts[ g ];
		for ( int i = 0; i < nCount; ++i )
		{
			IClientRenderable *pRenderable = pEntries[ i ].m_pRenderable;
			if ( !pRenderable )
				continue;
			const bool bIgnoreZ = ( m_bSkipIgnoreZ || m_bOnlyIgnoreZ ) ? IsRenderableIgnoreZ( pRenderable ) : false;
			bool bHide = false;
			if ( m_bSkipIgnoreZ && bIgnoreZ )
				bHide = true;
			else if ( m_bOnlyIgnoreZ && !bIgnoreZ )
				bHide = true;

			if ( !bHide && ( m_bFilterGBufferForceOpaque || m_bFilterForwardOnlyOpaque ) )
			{
				const model_t *pModel = pRenderable->GetModel();
				if ( pModel && modelinfo->GetModelType( pModel ) == mod_studio )
				{
					const bool bMainGBuf = IsMainGBufferView() && !IsSkyboxView();
					const uint8 uFlags = ClassifyStudioModelMaterials( pModel, bMainGBuf );
					if ( m_bFilterGBufferForceOpaque && ( uFlags & MODEL_MAT_IS_FORCE_OPAQUE ) && !( uFlags & MODEL_MAT_HAS_OPAQUE_DEFERRED ) )
					{
						// Strictly skip any unconfirmed/non-deferred FORCE_OPAQUE shell in 3D skybox passes
						// (combine_citadelcloud003/center.mdl); in the main-world G-buffer, only hide a
						// FORCE_OPAQUE model when every material is explicitly translucent or a cloud/FX shader.
						if ( !bMainGBuf || ( uFlags & MODEL_MAT_ALL_EXPLICIT_CLOUD ) )
							bHide = true;
					}
					else if ( m_bFilterForwardOnlyOpaque && !( uFlags & MODEL_MAT_HAS_NON_DEFERRED ) )
						bHide = true;
				}
			}
			if ( bHide )
			{
				SavedEntry_t &se = saved[ saved.AddToTail() ];
				se.iGroup = g;
				se.iIndex = i;
				se.pRenderable = pRenderable;
				pEntries[ i ].m_pRenderable = NULL;
			}
		}
	}

	DrawOpaqueRenderables(k ? DEPTH_MODE_SHADOW : DEPTH_MODE_NORMAL);

	for ( int i = 0; i < saved.Count(); ++i )
		m_pRenderablesList->m_RenderGroups[ saved[ i ].iGroup ][ saved[ i ].iIndex ].m_pRenderable = saved[ i ].pRenderable;
}

void CBaseWorldViewDeferred::PushComposite()
{
	CMatRenderContextPtr pRenderContext( materials );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_COMPOSITION );
}

void CBaseWorldViewDeferred::PopComposite()
{
	CMatRenderContextPtr pRenderContext( materials );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_INVALID );
}

//-----------------------------------------------------------------------------
// Draws the scene when there's no water or only cheap water
//-----------------------------------------------------------------------------
void CSimpleWorldViewDeferred::Setup( const CViewSetup &view, int nClearFlags, bool bDrawSkybox,
	const VisibleFogVolumeInfo_t &fogInfo, const WaterRenderInfo_t &waterInfo, ViewCustomVisibility_t *pCustomVisibility )
{
	BaseClass::Setup( view );

	m_ClearFlags = nClearFlags;
	m_DrawFlags = DF_DRAW_ENTITITES;

	if ( !waterInfo.m_bOpaqueWater )
	{
		m_DrawFlags |= DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER;
	}
	else
	{
		const bool bViewIntersectsWater = DoesViewPlaneIntersectWater( fogInfo.m_flWaterHeight, fogInfo.m_nVisibleFogVolume );
		if( bViewIntersectsWater )
		{
			// have to draw both sides if we can see both.
			m_DrawFlags |= DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER;
		}
		else if ( fogInfo.m_bEyeInFogVolume )
		{
			m_DrawFlags |= DF_RENDER_UNDERWATER;
		}
		else
		{
			m_DrawFlags |= DF_RENDER_ABOVEWATER;
		}
	}
	if ( waterInfo.m_bDrawWaterSurface )
	{
		m_DrawFlags |= DF_RENDER_WATER;
	}

	if ( !fogInfo.m_bEyeInFogVolume && bDrawSkybox )
	{
		m_DrawFlags |= DF_DRAWSKYBOX;
	}

	m_pCustomVisibility = pCustomVisibility;
	m_fogInfo = fogInfo;
}

void CSimpleWorldViewDeferred::Draw()
{
	VPROF( "CViewRender::ViewDrawScene_NoWater" );

	CMatRenderContextPtr pRenderContext( materials );
	PIXEVENT( pRenderContext, "CSimpleWorldView::Draw" );

	pRenderContext.SafeRelease();

	PushComposite();

	DrawSetup( 0, m_DrawFlags, 0 );

	if ( !m_fogInfo.m_bEyeInFogVolume )
	{
		EnableWorldFog();
	}
	else
	{
		m_ClearFlags |= VIEW_CLEAR_COLOR;

		SetFogVolumeState( m_fogInfo, false );

		pRenderContext.GetFrom( materials );

		unsigned char ucFogColor[3];
		pRenderContext->GetFogColor( ucFogColor );
		pRenderContext->ClearColor4ub( ucFogColor[0], ucFogColor[1], ucFogColor[2], 255 );
	}

	pRenderContext.SafeRelease();

	DrawExecute( 0, CurrentViewID(), 0 );

	PopComposite();

	pRenderContext.GetFrom( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
}

//-----------------------------------------------------------------------------
// HL2RPM: reflective glass (see the class)
//-----------------------------------------------------------------------------
void CGlassViewDeferred::Setup( const CViewSetup &view, bool bDrawSkybox, const cplane_t &plane, ITexture *pRenderTarget )
{
	BaseClass::Setup( view );

	m_ClearFlags = VIEW_CLEAR_DEPTH | VIEW_CLEAR_COLOR;
	m_DrawFlags = DF_DRAW_ENTITITES | DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER;
	if ( bDrawSkybox )
		m_DrawFlags |= DF_DRAWSKYBOX;

	m_Plane = plane;
	m_pRenderTarget = pRenderTarget;
}

bool CGlassViewDeferred::AdjustView( float waterHeight )
{
	// the aspect ratio of the main view is kept
	x = y = 0;
	width = m_pRenderTarget->GetActualWidth();
	height = m_pRenderTarget->GetActualHeight();
	m_bOffCenter = false;

	if ( m_bReflection )
	{
		// the camera mirrored in the glass plane
		const float flDist = DotProduct( origin, m_Plane.normal ) - m_Plane.dist;
		VectorMA( origin, -2.0f * flDist, m_Plane.normal, origin );

		Vector vecForward, vecUp;
		AngleVectors( angles, &vecForward, NULL, &vecUp );

		float flDot = DotProduct( vecForward, m_Plane.normal );
		VectorMA( vecForward, -2.0f * flDot, m_Plane.normal, vecForward );

		flDot = DotProduct( vecUp, m_Plane.normal );
		VectorMA( vecUp, -2.0f * flDot, m_Plane.normal, vecUp );

		VectorAngles( vecForward, vecUp, angles );
	}
	return true;
}

void CGlassViewDeferred::PushView( float waterHeight )
{
	render->Push3DView( *this, m_ClearFlags, m_pRenderTarget, GetFrustum() );

	// a reflection shows what is in front of the glass, a refraction what is behind it
	Vector4D plane;
	if ( m_bReflection )
	{
		VectorCopy( m_Plane.normal, plane.AsVector3D() );
		plane.w = m_Plane.dist + 0.1f;
	}
	else
	{
		VectorMultiply( m_Plane.normal, -1, plane.AsVector3D() );
		plane.w = -m_Plane.dist + 0.1f;
	}

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushCustomClipPlane( plane.Base() );
}

void CGlassViewDeferred::PopView()
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PopCustomClipPlane();
	render->PopView( GetFrustum() );
}

void CGlassViewDeferred::Draw()
{
	VPROF( "CGlassViewDeferred::Draw" );
	GPUPROF_SCOPE( "glassview" );

	const view_id_t nSaveViewID = CurrentViewID();
	const Vector vecSaveOrigin = CurrentViewOrigin();
	const QAngle angSaveAngles = CurrentViewAngles();
	const view_id_t nViewID = m_bReflection ? VIEW_REFLECTION : VIEW_REFRACTION;
	SetupCurrentView( origin, angles, nViewID );

	// no occlusion visualization in the reflection
	static ConVarRef r_visocclusion( "r_visocclusion" );
	const int iVisOcclusion = r_visocclusion.IsValid() ? r_visocclusion.GetInt() : 0;
	if ( r_visocclusion.IsValid() )
		r_visocclusion.SetValue( 0 );

	PushComposite();
	DrawSetup( 0.0f, m_DrawFlags, 0.0f );

	// as the water reflection: the lighting comes from the main view's light buffer, the
	// screen-space clouds belong to the main view (a refraction sees what the main view
	// sees behind the glass - the same pixels)
	const bool bCloudsValid = m_bReflection && WeatherRender_IsCloudTextureValid();
	if ( bCloudsValid )
		WeatherRender_SetCloudTextureValid( false );
	// Enable REFLECTVIEW for both glass reflection and glass refraction so composite_ps30
	// reprojects SceneCopy and evaluates deferred point/spot ReflectLights!
	{
		const bool bReflectionOn = true;
		QUEUE_FIRE( CommitReflectionView, bReflectionOn );
	}
	const bool bSavedSkySkip = s_bMainViewSkySkipActive;
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = false;
		const bool bSkipOff = false;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOff );
	}
	const bool bSavedHDRScene = s_bHDRSceneActive;
	if ( bSavedHDRScene )
	{
		s_bHDRSceneActive = false;
		const bool bHDROff = false;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROff );
	}

	EnableWorldFog();
	DrawExecute( 0.0f, nViewID, 0.0f );

	if ( bSavedHDRScene )
	{
		s_bHDRSceneActive = true;
		const bool bHDROn = true;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROn );
	}
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = true;
		const bool bSkipOn = true;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOn );
	}
	{
		const bool bReflectionOff = false;
		QUEUE_FIRE( CommitReflectionView, bReflectionOff );
	}
	if ( bCloudsValid )
		WeatherRender_SetCloudTextureValid( true );

	PopComposite();

	if ( r_visocclusion.IsValid() )
		r_visocclusion.SetValue( iVisOcclusion );

	SetupCurrentView( vecSaveOrigin, angSaveAngles, nSaveViewID );

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
}

//-----------------------------------------------------------------------------
// HL2RPM: Half-Res Linear HDR Planar Puddle Reflection View
//-----------------------------------------------------------------------------
void CPuddleReflViewDeferred::Setup( const CViewSetup &view, float flPlaneZ, int iForceViewLeaf, ITexture *pRenderTarget )
{
	BaseClass::Setup( view );

	m_ClearFlags = VIEW_CLEAR_DEPTH | VIEW_CLEAR_COLOR;
	// No DF_DRAWSKYBOX: sky stays alpha=0 so hl2rpm_mirror_ps30 resolves it from crisp linear Sky IBL!
	m_DrawFlags = DF_RENDER_REFLECTION | DF_DRAW_ENTITITES | DF_RENDER_ABOVEWATER | DF_RENDER_UNDERWATER;

	m_flPlaneZ = flPlaneZ;
	m_iForceViewLeaf = iForceViewLeaf;
	m_pRenderTarget = pRenderTarget;
}

bool CPuddleReflViewDeferred::AdjustView( float waterHeight )
{
	x = y = 0;
	width = m_pRenderTarget->GetActualWidth();
	height = m_pRenderTarget->GetActualHeight();
	m_bOffCenter = false;
	zFar = Min( zFar, 2200.0f );

	// Mirror camera across horizontal puddle plane z = m_flPlaneZ
	origin.z = 2.0f * m_flPlaneZ - origin.z;

	Vector vecForward, vecUp;
	AngleVectors( angles, &vecForward, NULL, &vecUp );
	vecForward.z = -vecForward.z;
	vecUp.z = -vecUp.z;
	VectorAngles( vecForward, vecUp, angles );

	// Capture exact world -> planar reflection texture UV matrix matching Push3DView (+ D3D9 half-texel center!)
	VMatrix matW2V, matV2P, matW2P, matW2Px, matScaleBias;
	render->GetMatricesForView( *this, &matW2V, &matV2P, &matW2P, &matW2Px );
	MatrixBuildScale( matScaleBias, 0.5f, -0.5f, 1.0f );
	matScaleBias[0][3] = 0.5f + 0.5f / (float)Max( width, 1 );
	matScaleBias[1][3] = 0.5f + 0.5f / (float)Max( height, 1 );
	MatrixMultiply( matScaleBias, matW2P, m_matWorldToPuddleRefl );
	return true;
}

void CPuddleReflViewDeferred::PushView( float waterHeight )
{
	CMatRenderContextPtr pRenderContext( materials );
	// Clear alpha=0 so open sky is cleanly distinguished from reflected geometry (alpha=1)
	pRenderContext->ClearColor4ub( 0, 0, 0, 0 );

	render->Push3DView( *this, m_ClearFlags, m_pRenderTarget, GetFrustum() );

	// Clip everything at or below the puddle surface so the ground floor never occludes the reflection
	float plane[4] = { 0.0f, 0.0f, 1.0f, m_flPlaneZ + 0.05f };
	pRenderContext->PushCustomClipPlane( plane );
}

void CPuddleReflViewDeferred::PopView()
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PopCustomClipPlane();
	render->PopView( GetFrustum() );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
}

void CPuddleReflViewDeferred::Draw()
{
	VPROF( "CPuddleReflViewDeferred::Draw" );
	GPUPROF_SCOPE( "puddlerefl" );

	const view_id_t nSaveViewID = CurrentViewID();
	const Vector vecSaveOrigin = CurrentViewOrigin();
	const QAngle angSaveAngles = CurrentViewAngles();
	SetupCurrentView( origin, angles, VIEW_REFLECTION );

	static ConVarRef r_visocclusion( "r_visocclusion" );
	const int iVisOcclusion = r_visocclusion.IsValid() ? r_visocclusion.GetInt() : 0;
	if ( r_visocclusion.IsValid() )
		r_visocclusion.SetValue( 0 );
	static ConVarRef r_DrawDetailProps( "r_DrawDetailProps" );
	const int iDrawDetailProps = r_DrawDetailProps.IsValid() ? r_DrawDetailProps.GetInt() : 1;
	if ( r_DrawDetailProps.IsValid() )
		r_DrawDetailProps.SetValue( 0 );

	PushComposite();
	DrawSetup( m_flPlaneZ, m_DrawFlags, 0.0f, m_iForceViewLeaf );

	const bool bReflectionOn = true;
	QUEUE_FIRE( CommitReflectionView, bReflectionOn );
	const bool bSavedSkySkip = s_bMainViewSkySkipActive;
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = false;
		const bool bSkipOff = false;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOff );
	}

	extern void Player_InvalidateFPBonesForExternalView();
	Player_InvalidateFPBonesForExternalView();

	EnableWorldFog();
	DrawExecute( m_flPlaneZ, VIEW_REFLECTION, 0.0f );

	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = true;
		const bool bSkipOn = true;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOn );
	}
	const bool bReflectionOff = false;
	QUEUE_FIRE( CommitReflectionView, bReflectionOff );

	PopComposite();

	if ( r_DrawDetailProps.IsValid() )
		r_DrawDetailProps.SetValue( iDrawDetailProps );
	if ( r_visocclusion.IsValid() )
		r_visocclusion.SetValue( iVisOcclusion );

	SetupCurrentView( vecSaveOrigin, angSaveAngles, nSaveViewID );

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
}

//-----------------------------------------------------------------------------
// HL2RPM: Real-Time 360° Dynamic Camera Environment Probe Face View (64x64)
//-----------------------------------------------------------------------------
void CEnvProbeViewDeferred::Setup( const CViewSetup &view, int iFace, int iForceViewLeaf, ITexture *pFaceRT, ITexture *pAtlasRT )
{
	BaseClass::Setup( view );

	m_ClearFlags = VIEW_CLEAR_DEPTH | VIEW_CLEAR_COLOR;
	// No DF_DRAWSKYBOX: open sky stays alpha=0 so hl2rpm_sky_ibl_ps30 (PROBE=1) fills it with live Hillaire SkyView!
	m_DrawFlags = DF_RENDER_REFLECTION | DF_DRAW_ENTITITES | DF_RENDER_ABOVEWATER | DF_RENDER_UNDERWATER;

	m_iFace = clamp( iFace, 0, 5 );
	m_iForceViewLeaf = iForceViewLeaf;
	m_pRenderTarget = pFaceRT;
	m_pAtlasTarget = pAtlasRT;
}

bool CEnvProbeViewDeferred::AdjustView( float waterHeight )
{
	static const QAngle s_FaceAngles[6] = {
		QAngle(   0.0f,   0.0f, 0.0f ), // 0: +X
		QAngle(   0.0f, 180.0f, 0.0f ), // 1: -X
		QAngle(   0.0f,  90.0f, 0.0f ), // 2: +Y
		QAngle(   0.0f, -90.0f, 0.0f ), // 3: -Y
		QAngle( -90.0f,   0.0f, 0.0f ), // 4: +Z
		QAngle(  90.0f,   0.0f, 0.0f )  // 5: -Z
	};

	x = y = 0;
	width = m_pRenderTarget->GetActualWidth();
	height = m_pRenderTarget->GetActualHeight();
	fov = 90.0f;
	m_flAspectRatio = 1.0f;
	m_bOffCenter = false;
	zNear = 7.0f;
	angles = s_FaceAngles[ m_iFace ];
	return true;
}

void CEnvProbeViewDeferred::PushView( float waterHeight )
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
	render->Push3DView( *this, m_ClearFlags, m_pRenderTarget, GetFrustum() );
}

void CEnvProbeViewDeferred::PopView()
{
	CMatRenderContextPtr pRenderContext( materials );
	if ( m_pAtlasTarget && !m_pAtlasTarget->IsError() )
	{
		const int iFaceSize = m_pRenderTarget ? m_pRenderTarget->GetActualWidth() : 128;
		Rect_t srcRect = { 0, 0, iFaceSize, iFaceSize };
		Rect_t dstRect = { ( m_iFace % 3 ) * iFaceSize, ( m_iFace / 3 ) * iFaceSize, iFaceSize, iFaceSize };
		pRenderContext->CopyRenderTargetToTextureEx( m_pAtlasTarget, 0, &srcRect, &dstRect );
	}
	render->PopView( GetFrustum() );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
}

bool g_bDeferredEnvProbeActive = false;

void CEnvProbeViewDeferred::Draw()
{
	VPROF( "CEnvProbeViewDeferred::Draw" );
	GPUPROF_SCOPE( "envprobe" );

	g_bDeferredEnvProbeActive = true;

	const view_id_t nSaveViewID = CurrentViewID();
	const Vector vecSaveOrigin = CurrentViewOrigin();
	const QAngle angSaveAngles = CurrentViewAngles();
	SetupCurrentView( origin, angles, VIEW_REFLECTION );

	static ConVarRef r_visocclusion( "r_visocclusion" );
	const int iVisOcclusion = r_visocclusion.IsValid() ? r_visocclusion.GetInt() : 0;
	if ( r_visocclusion.IsValid() )
		r_visocclusion.SetValue( 0 );
	static ConVarRef r_DrawDetailProps( "r_DrawDetailProps" );
	const int iDrawDetailProps = r_DrawDetailProps.IsValid() ? r_DrawDetailProps.GetInt() : 1;
	if ( r_DrawDetailProps.IsValid() )
		r_DrawDetailProps.SetValue( 0 );

	PushComposite();
	DrawSetup( 0.0f, m_DrawFlags, 0.0f, m_iForceViewLeaf );

	const bool bReflectionOn = true;
	QUEUE_FIRE( CommitReflectionView, bReflectionOn );
	const bool bSavedSkySkip = s_bMainViewSkySkipActive;
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = false;
		const bool bSkipOff = false;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOff );
	}

	EnableWorldFog();
	DrawExecute( 0.0f, VIEW_REFLECTION, 0.0f );

	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = true;
		const bool bSkipOn = true;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOn );
	}
	const bool bReflectionOff = false;
	QUEUE_FIRE( CommitReflectionView, bReflectionOff );

	PopComposite();

	if ( r_DrawDetailProps.IsValid() )
		r_DrawDetailProps.SetValue( iDrawDetailProps );
	if ( r_visocclusion.IsValid() )
		r_visocclusion.SetValue( iVisOcclusion );

	SetupCurrentView( vecSaveOrigin, angSaveAngles, nSaveViewID );
	g_bDeferredEnvProbeActive = false;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
}

static int s_iWaterTargetsEpoch = 1;
static int s_iPreparedPuddle = -1;

// World-space lock for the single planar target. A one-frame probe loss
// (thin rails, the crest of a slope, etc.) must neither shift the reflected
// horizon nor swap between planar and screen-space reflections.
struct PuddlePlane_t
{
	float z = 0.0f;
	float weight = 0.0f;
	int frame = -1;
	int epoch = -1;
	Vector eye = vec3_origin;

	bool Update( const CViewSetup &view, int generation, bool hit, float target )
	{
		const int current = gpGlobals->framecount;
		const bool discontinuity = epoch != generation || frame != current - 1 ||
			view.origin.DistToSqr( eye ) > Square( 128.0f ) || view.origin.z <= z + 2.0f;
		frame = current;
		epoch = generation;
		eye = view.origin;
		if ( discontinuity )
			weight = 0.0f;
		const float dt = clamp( gpGlobals->frametime, 0.0f, 0.05f );
		if ( hit && weight == 0.0f )
			z = target;
		if ( hit && fabsf( z - target ) <= 3.0f )
		{
			// Never move the plane for sub-unit differences in collision hulls.
			if ( fabsf( z - target ) > 1.0f )
				z = Approach( target, z, 6.0f * dt );
			weight = Min( 1.0f, weight + 8.0f * dt );
		}
		else
		{
			// Fall back to the same water BRDF and cubemap during the
			// handoff. Never interpolate a plane through empty space.
			weight = Max( 0.0f, weight - 8.0f * dt );
			// On stairs the next horizontal surface is already in view.
			// Begin its fade immediately when the old lock has faded out.
			// A one-frame gap would toggle the full lighting path twice.
			if ( hit && weight <= 0.0f )
			{
				z = target;
				weight = 8.0f * dt;
			}
		}
		return weight > 0.0f;
	}
};

static bool FindDominantPuddlePlaneZ( const CViewSetup &view, int epoch, PuddlePlane_t &plane )
{
	Vector vecFwd;
	AngleVectors( view.angles, &vecFwd );
	// Looking steep upward into the sky pushes horizontal ground puddles out of the viewport
	if ( vecFwd.z > 0.35f )
		return plane.Update( view, epoch, false, 0.0f );
	Vector vecFwdH( vecFwd.x, vecFwd.y, 0.0f );
	if ( vecFwdH.LengthSqr() > 1e-4f )
		vecFwdH.NormalizeInPlace();
	else
		vecFwdH.Init( 1.0f, 0.0f, 0.0f );

	CTraceFilterWorldAndPropsOnly filter;
	struct ZBucket_t { float zSum; int weight; };
	ZBucket_t buckets[8];
	int nBuckets = 0;

	auto AddProbe = [&]( const Vector &start, const Vector &end, int weight )
	{
		Ray_t ray;
		ray.Init( start, end );
		trace_t tr;
		enginetrace->TraceRay( ray, MASK_SOLID_BRUSHONLY, &filter, &tr );
		if ( !tr.DidHit() || tr.startsolid || ( tr.surface.flags & ( SURF_NODRAW | SURF_SKY ) ) ||
			 tr.plane.normal.z < 0.996f || tr.endpos.z >= view.origin.z - 2.0f )
			return;
		// Don't spend another world view on a floor under a solid roof.
		trace_t cover;
		Ray_t up;
		up.Init( tr.endpos + Vector( 0, 0, 2 ), tr.endpos + Vector( 0, 0, 8192 ) );
		enginetrace->TraceRay( up, MASK_SOLID_BRUSHONLY, &filter, &cover );
		if ( cover.startsolid || ( cover.DidHit() && !( cover.surface.flags & SURF_SKY ) ) )
			return;
		for ( int i = 0; i < nBuckets; i++ )
		{
			const float zAvg = buckets[i].zSum / (float)buckets[i].weight;
			if ( fabsf( tr.endpos.z - zAvg ) <= 3.0f )
			{
				buckets[i].zSum += tr.endpos.z * (float)weight;
				buckets[i].weight += weight;
				return;
			}
		}
		if ( nBuckets < 8 )
		{
			buckets[nBuckets].zSum = tr.endpos.z * (float)weight;
			buckets[nBuckets].weight = weight;
			nBuckets++;
		}
	};

	// 1) Directly beneath camera + two forward ground drops
	AddProbe( view.origin, view.origin - Vector( 0, 0, 512.0f ), 2 );
	AddProbe( view.origin + vecFwdH * 160.0f + Vector( 0, 0, 24.0f ), view.origin + vecFwdH * 160.0f - Vector( 0, 0, 512.0f ), 2 );
	AddProbe( view.origin + vecFwdH * 360.0f + Vector( 0, 0, 24.0f ), view.origin + vecFwdH * 360.0f - Vector( 0, 0, 512.0f ), 2 );

	// 2) Active camera look ray when looking down toward puddles
	if ( vecFwd.z < -0.10f )
		AddProbe( view.origin, view.origin + vecFwd * 900.0f, 3 );

	// 3) Fan of downward-pitched rays ahead of camera
	static const float s_flYawOffs[3] = { 0.0f, -20.0f, 20.0f };
	for ( int i = 0; i < 3; i++ )
	{
		Vector dir;
		AngleVectors( QAngle( 24.0f, view.angles.y + s_flYawOffs[i], 0.0f ), &dir );
		AddProbe( view.origin, view.origin + dir * 900.0f, 1 );
	}

	if ( nBuckets == 0 )
		return plane.Update( view, epoch, false, 0.0f );
	const bool preferCurrent = plane.epoch == epoch && plane.weight > 0.0f &&
		plane.frame == gpGlobals->framecount - 1 && view.origin.DistToSqr( plane.eye ) <= Square( 128.0f );
	int iBest = 0;
	int bestScore = -1;
	for ( int i = 0; i < nBuckets; i++ )
	{
		const float zAvg = buckets[i].zSum / (float)buckets[i].weight;
		int score = buckets[i].weight;
		if ( preferCurrent && fabsf( zAvg - plane.z ) <= 3.0f )
			score += 2; // Hysteresis prevents oscillation on curbs/stairs
		if ( score > bestScore )
		{
			bestScore = score;
			iBest = i;
		}
	}

	return plane.Update( view, epoch, true, buckets[iBest].zSum / (float)buckets[iBest].weight );
}

// Decide before lighting whether any pixels can use the planar view.
// An enabled menu switch on a dry street should not force an extra scene
// copy and fullscreen IBL pass. Update the plane lock only once per view.
struct DeferredPuddleRequest
{
	bool prepare = false;
	float z = 0.0f;
	float weight = 0.0f;
};

static DeferredPuddleRequest PlanPuddle( const CViewSetup &view, view_id_t id, bool sky )
{
	DeferredPuddleRequest request;
	static ConVarRef wet( "r_weather_wetness" );
	if ( id != VIEW_MAIN || !sky || building_cubemaps.GetBool() ||
		!r_weather_puddle_planar.GetBool() || !r_weather_puddles.GetBool() ||
		( wet.IsValid() && !wet.GetBool() ) )
		return request;

	C_WeatherSystem *weather = GetWeatherSystem();
	ITexture *rt = GetDefRT_PuddleRefl();
	if ( !weather || !weather->IsActive() || !rt || rt->IsError() )
		return request;

	// Keep the first offscreen draw on the separate path so it warms
	// the mirrored geometry and its matching resolve permutation.
	request.prepare = r_deferred_prewarm.GetBool() && s_iPreparedPuddle != s_iWaterTargetsEpoch;
	static PuddlePlane_t plane;
	if ( weather->GetPuddles() > 0.40f && FindDominantPuddlePlaneZ( view, s_iWaterTargetsEpoch, plane ) )
	{
		request.z = plane.z;
		request.weight = plane.weight;
	}
	return request;
}

void CGBufferView::Setup( const CViewSetup &view, bool bDrewSkybox )
{
	m_fogInfo.m_bEyeInFogVolume = false;
	m_bDrewSkybox = bDrewSkybox;

	BaseClass::Setup( view );

	m_ClearFlags = 0;
	m_DrawFlags = DF_DRAW_ENTITITES | DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER;
	// HL2RPM (Phase 2): NEVER draw 2D skybox into the G-buffer; 2D skybox renders directly into
	// _rt_hl2rpm_scene right before LIGHTING_GLOBAL (which clips sky pixels depth < 0.1).
}

void CGBufferView::CollectDecalCandidateEntities()
{
	m_hDecalEntities.RemoveAll();
	if ( !m_bRenderablesListBuilt || !m_pRenderablesList )
		return;

	// Save brush entities (doors, func_brush) and dynamic opaque entities (NPCs, ragdolls, props)
	// BEFORE DrawOpaqueRenderables mutates m_pRenderablesList by nulling NPC entries.
	{
		CClientRenderablesList::CEntry *pBegin = m_pRenderablesList->m_RenderGroups[ RENDER_GROUP_OPAQUE_BRUSH ];
		const int nCount = m_pRenderablesList->m_RenderGroupCounts[ RENDER_GROUP_OPAQUE_BRUSH ];
		for ( int i = 0; i < nCount; i++ )
		{
			if ( pBegin[i].m_pRenderable )
				m_hDecalEntities.AddToTail( pBegin[i].m_pRenderable );
		}
	}

	for ( int bucket = 0; bucket < RENDER_GROUP_CFG_NUM_OPAQUE_ENT_BUCKETS; ++bucket )
	{
		const int group = RENDER_GROUP_OPAQUE_ENTITY_HUGE + 2 * bucket;
		CClientRenderablesList::CEntry *pBegin = m_pRenderablesList->m_RenderGroups[ group ];
		const int nCount = m_pRenderablesList->m_RenderGroupCounts[ group ];
		for ( int i = 0; i < nCount; i++ )
		{
			if ( pBegin[i].m_pRenderable )
				m_hDecalEntities.AddToTail( pBegin[i].m_pRenderable );
		}
	}
}

void CGBufferView::DrawGBufferDecals()
{
#if DEFCFG_DEFERRED_SHADING == 1
	static ConVarRef r_drawdecals( "r_drawdecals" );
	static ConVarRef r_renderoverlayfragment( "r_renderoverlayfragment" );
	static ConVarRef r_drawmodeldecals( "r_drawmodeldecals" );

	const bool bWorldDecals = !r_drawdecals.IsValid() || r_drawdecals.GetBool();
	const bool bOverlays = !r_renderoverlayfragment.IsValid() || r_renderoverlayfragment.GetBool();
	const bool bModelDecals = !r_drawmodeldecals.IsValid() || r_drawmodeldecals.GetBool();
	if ( !bWorldDecals && !bOverlays && !bModelDecals )
		return;

	GPUPROF_SCOPE( "gbuf_decals" );
	PushGBufferDecals();

	if ( ( bWorldDecals || bOverlays ) && m_pWorldRenderList )
	{
		DrawWorldDeferred( 0.0f );
	}

	if ( bModelDecals && ( g_bDeferredEntityDecalsDirty || g_bDeferredStaticPropDecalsDirty ) )
	{
		if ( g_bDeferredEntityDecalsDirty )
		{
			render->SetBlend( 1.0f );
			const int nDecalEnts = m_hDecalEntities.Count();
			for ( int i = 0; i < nDecalEnts; i++ )
			{
				IClientRenderable *pEnt = m_hDecalEntities[ i ];
				if ( !pEnt || pEnt->GetModelInstance() == MODEL_INSTANCE_INVALID )
					continue;
				float color[3];
				pEnt->GetColorModulation( color );
				render->SetColorModulation( color );
				pEnt->DrawModel( STUDIO_RENDER );
			}
		}

		// Static prop bullet holes/blood: 0 CPU cost until a static prop actually receives a decal!
		if ( g_bDeferredStaticPropDecalsDirty && m_bRenderablesListBuilt && m_pRenderablesList )
		{
			float one[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			render->SetColorModulation( one );
			render->SetBlend( 1.0f );
			IClientRenderable *pBatch[ 512 ];
			for ( int bucket = 0; bucket < RENDER_GROUP_CFG_NUM_OPAQUE_ENT_BUCKETS; ++bucket )
			{
				const int group = RENDER_GROUP_OPAQUE_STATIC_HUGE + 2 * bucket;
				CClientRenderablesList::CEntry *pBegin = m_pRenderablesList->m_RenderGroups[ group ];
				const int nCount = m_pRenderablesList->m_RenderGroupCounts[ group ];
				int nNum = 0;
				for ( int i = 0; i < nCount; i++ )
				{
					if ( !pBegin[i].m_pRenderable )
						continue;
					pBatch[ nNum++ ] = pBegin[i].m_pRenderable;
					if ( nNum == 512 )
					{
						staticpropmgr->DrawStaticProps( pBatch, nNum, DEPTH_MODE_NORMAL, false );
						nNum = 0;
					}
				}
				if ( nNum > 0 )
					staticpropmgr->DrawStaticProps( pBatch, nNum, DEPTH_MODE_NORMAL, false );
			}
		}
	}

	PopGBufferDecals();
#endif
}

void CGBufferView::Draw()
{
	VPROF( "CViewRender::ViewDrawScene_NoWater" );

	CMatRenderContextPtr pRenderContext( materials );
	PIXEVENT( pRenderContext, "CGBufferView::Draw" );

#if defined( _X360 )
	pRenderContext->PushVertexShaderGPRAllocation( 32 ); //lean toward pixel shader threads
#endif

	pRenderContext.SafeRelease();

	SetupCurrentView( origin, angles, VIEW_MAIN );

	DrawSetup( 0, m_DrawFlags, 0 );

#if DEFCFG_DEFERRED_SHADING == 1
	// DrawOpaqueRenderables moves NPCs out of the leaf buckets.
	// Gather while those entries still own their renderables.
	DeferredGround_Collect( m_bRenderablesListBuilt ? m_pRenderablesList : NULL, *this );
	CollectDecalCandidateEntities();
	static ConVarRef r_renderoverlayfragment( "r_renderoverlayfragment" );
	const int iOldOverlay = r_renderoverlayfragment.IsValid() ? r_renderoverlayfragment.GetInt() : -1;
	if ( r_renderoverlayfragment.IsValid() )
		r_renderoverlayfragment.SetValue( 0 );
#endif

	// Pass bShadowDepth=true ("depth-like opaque pass": disables r_drawdecals & skips OnPostOpaque/translucents)
	DeferredMotion_BeginGBuffer();
	DrawExecute( 0, CurrentViewID(), 0, true );
	DeferredMotion_EndGBuffer();

#if DEFCFG_DEFERRED_SHADING == 1
	if ( iOldOverlay >= 0 )
		r_renderoverlayfragment.SetValue( iOldOverlay );

	// Stage 1b: 1-Pass Alpha-Blended PBR Decals into 3x RGBA8888 G-Buffer (Albedo, Normals, Material)
	DrawGBufferDecals();
#endif

	pRenderContext.GetFrom( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );

#if defined( _X360 )
	pRenderContext->PopVertexShaderGPRAllocation();
#endif
}

void CGBufferView::PushView( float waterHeight )
{
	PushGBuffer( !m_bDrewSkybox );
}

void CGBufferView::PopView()
{
	PopGBuffer();
}

void CGBufferView::PushGBuffer( bool bInitial, float zScale, bool bClearDepth )
{
	static ConVarRef r_mat_disablehwmorph( "mat_disablehwmorph" );
	if ( r_mat_disablehwmorph.IsValid() && !r_mat_disablehwmorph.GetBool() )
		r_mat_disablehwmorph.SetValue( 1 );

	// shaderapidx9 caches mat_disablehwmorph before client.dll loads; studiorender reads r_hwmorph every frame.
	static ConVar *s_pR_HWMorph = g_pCVar ? g_pCVar->FindVar( "r_hwmorph" ) : NULL;
	if ( !s_pR_HWMorph && g_pCVar )
		s_pR_HWMorph = g_pCVar->FindVar( "r_hwmorph" );
	if ( s_pR_HWMorph && s_pR_HWMorph->GetInt() != 0 )
		s_pR_HWMorph->SetValue( 0 );

	ITexture *pNormals = GetDefRT_Normals();
	ITexture *pDepth = GetDefRT_Depth();

	CMatRenderContextPtr pRenderContext( materials );

	pRenderContext->ClearColor4ub( 0, 0, 0, 0 );

	if ( bInitial )
	{
		pRenderContext->PushRenderTargetAndViewport( pDepth );
		pRenderContext->ClearBuffers( true, false );
		pRenderContext->PopRenderTargetAndViewport();
	}

#if DEFCFG_DEFERRED_SHADING == 1
	pRenderContext->PushRenderTargetAndViewport( GetDefRT_Albedo() );
#else
	pRenderContext->PushRenderTargetAndViewport( pNormals );
#endif

	if ( bClearDepth )
		pRenderContext->ClearBuffers( false, true, bInitial );

	// HL2RPM stencil bit map:
	//   0x01 = any opaque geometry (3D skybox + main world + props + viewmodel) -> skips open sky in deferred passes
	//   0x02 = sun_pbr coarse CSM penumbra/edge tag
	//   0x04 = main-world + viewmodel opaque geometry (cleared on 3D skybox pixels so sky3d_fwd is strictly occluded)
	const bool bIsMainWorldOrVM = ( zScale <= 1.5f );
	pRenderContext->SetStencilEnable( true );
	pRenderContext->SetStencilFailOperation( STENCILOPERATION_KEEP );
	pRenderContext->SetStencilZFailOperation( STENCILOPERATION_KEEP );
	pRenderContext->SetStencilPassOperation( STENCILOPERATION_REPLACE );
	pRenderContext->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_ALWAYS );
	pRenderContext->SetStencilReferenceValue( bIsMainWorldOrVM ? 0x05 : 0x01 );
	pRenderContext->SetStencilTestMask( 0xFF );
	pRenderContext->SetStencilWriteMask( 0x05 );

	pRenderContext->SetRenderTargetEx( 1, pDepth );

#if DEFCFG_DEFERRED_SHADING == 1
	pRenderContext->SetRenderTargetEx( 2, pNormals );
	pRenderContext->SetRenderTargetEx( 3, GetDefRT_Material() );
#elif !DEFCFG_LIGHTCTRL_PACKING
	pRenderContext->SetRenderTargetEx( 2, GetDefRT_LightCtrl() );
#endif

	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_GBUFFER );

	struct defData_setZScale
	{
	public:
		float zScale;

		static void Fire( defData_setZScale d )
		{
			GetDeferredExt()->CommitZScale( d.zScale );
		};
	};

	defData_setZScale data;
	data.zScale = zScale;
	#pragma warning(suppress: 4456)
	QUEUE_FIRE( CommitZScale, zScale );
}

void CGBufferView::PopGBuffer()
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetStencilEnable( false );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_INVALID );

	pRenderContext->PopRenderTargetAndViewport();
}

void CGBufferView::PushGBufferDecals()
{
	// 3x RGBA8888 MRT (NO R32F bound -> hardware SeparateAlpha blending is 100% D3D9 compliant!)
	// RT0 = _rt_defAlbedo (has MATERIAL_RT_DEPTH_SHARED -> preserves exact HW Z-buffer from Stage 1a!)
	// RT1 = _rt_defNormals
	// RT2 = _rt_defMaterial
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushRenderTargetAndViewport( GetDefRT_Albedo() );
	pRenderContext->SetRenderTargetEx( 1, GetDefRT_Normals() );
	pRenderContext->SetRenderTargetEx( 2, GetDefRT_Material() );
	pRenderContext->SetRenderTargetEx( 3, NULL );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_GBUFFER_DECALS );
}

void CGBufferView::PopGBufferDecals()
{
	CMatRenderContextPtr pRenderContext( materials );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_INVALID );
	pRenderContext->PopRenderTargetAndViewport();
}

SkyboxVisibility_t CSkyboxViewDeferred::ComputeSkyboxVisibility()
{
	if ( ( enginetrace->GetPointContents( origin ) & CONTENTS_SOLID ) != 0 )
		return SKYBOX_NOT_VISIBLE;

	return engine->IsSkyboxVisibleFromPoint( origin );
}

bool CSkyboxViewDeferred::GetSkyboxFogEnable()
{
	C_BasePlayer *pbp = C_BasePlayer::GetLocalPlayer();
	if( !pbp )
	{
		return false;
	}
	CPlayerLocalData	*local		= &pbp->m_Local;

	static ConVarRef fog_override( "fog_override" );
	static ConVarRef fog_enableskybox( "fog_enableskybox" );
	if( fog_override.IsValid() && fog_override.GetInt() )
	{
		return fog_enableskybox.IsValid() && fog_enableskybox.GetBool();
	}
	else
	{
		return !!local->m_skybox3d.fog.enable;
	}
}

void CSkyboxViewDeferred::Enable3dSkyboxFog( void )
{
	C_BasePlayer *pbp = C_BasePlayer::GetLocalPlayer();
	if( !pbp )
	{
		return;
	}
	CPlayerLocalData *local = &pbp->m_Local;

	CMatRenderContextPtr pRenderContext( materials );

	if( GetSkyboxFogEnable() )
	{
		float mapFog[3];
		GetSkyboxFogColor( mapFog );
		float fogColor[3] = { mapFog[0], mapFog[1], mapFog[2] };
		float flMaxDensity = GetSkyboxFogMaxDensity();
		// HL2RPM: follow weather / time-of-day fog (so skybox silhouettes never glow at night),
		// retain 40% of the map's authored daylight slate tint in linear space, and cap opacity to
		// match weather_post_ps30.fxc so distant trees_skybox01 and the Citadel superportal stay crisp.
		// (shaderapidx9 already linearizes FogColor3fv gamma input into g_LinearFogColor.)
		if ( WeatherRender_GetSkyboxFogColor( fogColor ) )
		{
			const C_WeatherSystem *pWS = GetWeatherSystem();
			const float flNight = ( pWS && pWS->IsActive() ) ? clamp( pWS->GetNightFactor(), 0.0f, 1.0f ) : 0.0f;
			const float flOvercast = ( pWS && pWS->IsActive() )
				? clamp( pWS->GetParams().flCloudCoverage * 0.75f + pWS->GetParams().flCloudDarkness * 0.50f, 0.0f, 1.0f )
				: 0.0f;
			const float flDayMapTint = 0.40f * ( 1.0f - flNight ) * ( 1.0f - flOvercast );
			if ( flDayMapTint > 0.001f )
			{
				for ( int i = 0; i < 3; i++ )
				{
					const float flLinW = GammaToLinear( clamp( fogColor[i], 0.0f, 1.0f ) );
					const float flLinM = GammaToLinear( clamp( mapFog[i], 0.0f, 1.0f ) );
					fogColor[i] = powf( clamp( Lerp( flDayMapTint, flLinW, flLinM ), 0.0f, 1.0f ), 1.0f / 2.2f );
				}
			}
			flMaxDensity = Min( flMaxDensity, WeatherRender_GetSkyboxFogMaxDensity() );
		}
		float scale = 1.0f;
		if ( local->m_skybox3d.scale > 0.0f )
		{
			scale = 1.0f / local->m_skybox3d.scale;
		}
		pRenderContext->FogMode( MATERIAL_FOG_LINEAR );
		pRenderContext->FogColor3fv( fogColor );
		pRenderContext->FogStart( GetSkyboxFogStart() * scale );
		pRenderContext->FogEnd( GetSkyboxFogEnd() * scale );
		pRenderContext->FogMaxDensity( flMaxDensity );
	}
	else
	{
		pRenderContext->FogMode( MATERIAL_FOG_NONE );
	}
}

sky3dparams_t *CSkyboxViewDeferred::PreRender3dSkyboxWorld( SkyboxVisibility_t nSkyboxVisible )
{
	static ConVarRef r_3dsky( "r_3dsky" );
	if ( ( nSkyboxVisible != SKYBOX_3DSKYBOX_VISIBLE ) && ( !r_3dsky.IsValid() || r_3dsky.GetInt() != 2 ) )
		return NULL;

	// render the 3D skybox
	if ( !r_3dsky.IsValid() || !r_3dsky.GetInt() )
		return NULL;

	C_BasePlayer *pbp = C_BasePlayer::GetLocalPlayer();

	// No local player object yet...
	if ( !pbp )
		return NULL;

	CPlayerLocalData* local = &pbp->m_Local;
	if ( local->m_skybox3d.area == 255 )
		return NULL;

	return &local->m_skybox3d;
}

void CSkyboxViewDeferred::DrawInternal( view_id_t iSkyBoxViewID, ITexture *pRenderTarget, ITexture *pDepthTarget )
{
	const bool bInvokePreAndPostRender = !m_bGBufferPass;

	unsigned char **areabits = render->GetAreaBits();
	unsigned char *savebits;
	unsigned char tmpbits[ 32 ];
	savebits = *areabits;
	memset( tmpbits, 0, sizeof(tmpbits) );

	// set the sky area bit
	tmpbits[m_pSky3dParams->area>>3] |= 1 << (m_pSky3dParams->area&7);

	*areabits = tmpbits;

	// if you can get really close to the skybox geometry it's possible that you'll be able to clip into it
	// with this near plane.  If so, move it in a bit.  It's at 2.0 to give us more precision.  That means you
	// need to keep the eye position at least 2 * scale away from the geometry in the skybox
	zNear = 2.0f;
	if ( m_pSky3dParams->fog.farz > 0 )
	{
		zFar = ( m_pSky3dParams->scale > 0.0f )
			? ( m_pSky3dParams->fog.farz / m_pSky3dParams->scale )
			: m_pSky3dParams->fog.farz;
	}
	else
	{
		zFar = MAX_TRACE_LENGTH;
	}

	float skyScale = 1.0f;
	// scale origin by sky scale and translate to sky origin
	{
		skyScale = (m_pSky3dParams->scale > 0) ? m_pSky3dParams->scale : 1.0f;
		const float scale = 1.0f / skyScale;

		const Vector& vSkyOrigin = m_pSky3dParams->origin;
		VectorScale( origin, scale, origin );
		VectorAdd( origin, vSkyOrigin, origin );
	}

	if ( m_bGBufferPass )
	{
		s_vecSky3dOrigin = origin;
		AngleVectors( angles, &s_vecSky3dFwd );
		s_flSky3dNear = zNear;
		s_flSky3dFar = zFar;
		s_flSky3dScale = skyScale;
		s_bSky3dProjValid = true;
	}

	if ( !m_bGBufferPass )
		Enable3dSkyboxFog();

	// BUGBUG: Fix this!!!  We shouldn't need to call setup vis for the sky if we're connecting
	// the areas.  We'd have to mark all the clusters in the skybox area in the PVS of any
	// cluster with sky.  Then we could just connect the areas to do our vis.
	//m_bOverrideVisOrigin could hose us here, so call direct
	render->ViewSetupVis( false, 1, &m_pSky3dParams->origin.Get() );
	render->Push3DView( (*this), m_ClearFlags, pRenderTarget, GetFrustum(), pDepthTarget );

	if ( m_bGBufferPass )
		PushGBuffer( true, skyScale );
	else
	{
#if DEFCFG_DEFERRED_SHADING == 1
		CMatRenderContextPtr pRC( materials );
		DeferredSetRenderStage( pRC, DEFERRED_RENDER_STAGE_FORWARD_ONLY );
#else
		PushComposite();
#endif
	}

	// Store off view origin and angles
	SetupCurrentView( origin, angles, iSkyBoxViewID );

#if defined( _X360 )
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushVertexShaderGPRAllocation( 32 );
	pRenderContext.SafeRelease();
#endif

	// Invoke pre-render methods
	if ( bInvokePreAndPostRender )
	{
		IGameSystem::PreRenderAllSystems();
	}

	BuildWorldRenderLists( true, -1, ShouldCacheLists() );

	// HL2RPM: the G-buffer pass built its list like a shadow view - without the translucent
	// renderables, so the skybox models with one translucent material (the house rows with their
	// antennas: row_res_2, row_upscale, row_hill_cluster) had nothing for
	// DrawTranslucentModelsOpaqueParts to put into the G-buffer: no depth - no weather fog, and
	// the composite lit them with the light of the sky behind them. "Fullbright" houses standing
	// sharp in the rain behind a street fading into it.
	BuildRenderableRenderLists( ( m_bGBufferPass && !r_deferred_gbuffer_translucent_models.GetBool() ) ? VIEW_SHADOW_DEPTH_TEXTURE : iSkyBoxViewID );

	// Tag both halves of the sky camera, even at 1:1. A numeric Z
	// scale alone cannot separate such a camera from the main view.
	{
		CMatRenderContextPtr pRC( materials );
		pRC->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SKY_SCALE, skyScale );
	}

#if DEFCFG_DEFERRED_SHADING == 1
	if ( m_bGBufferPass )
	{
		int iOccSlot = -1;
		const int iCurFrame = gpGlobals->framecount;
		if ( !building_cubemaps.GetBool() && s_iSky3dOccLastIssuedFrame != iCurFrame )
		{
			CMatRenderContextPtr pRC( materials );
			for ( int q = 0; q < kNumSky3dOccQueries; q++ )
			{
				if ( !s_bSky3dOccInFlight[ q ] || s_hSky3dOccQuery[ q ] == INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
					continue;
				const int iAge = iCurFrame - s_iSky3dOccFrame[ q ];
				if ( iAge < 0 || iAge > 32 )
				{
					s_bSky3dOccInFlight[ q ] = false;
					s_iSky3dOpaquePixels = -1;
					continue;
				}
				if ( iAge >= 2 )
				{
					const int nPx = pRC->OcclusionQuery_GetNumPixelsRendered( s_hSky3dOccQuery[ q ] );
					if ( nPx >= 0 )
					{
						s_iSky3dOpaquePixels = nPx;
						s_bSky3dOccInFlight[ q ] = false;
					}
				}
			}
			for ( int q = 0; q < kNumSky3dOccQueries; q++ )
			{
				if ( !s_bSky3dOccInFlight[ q ] )
				{
					if ( s_hSky3dOccQuery[ q ] == INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
						s_hSky3dOccQuery[ q ] = pRC->CreateOcclusionQueryObject();
					if ( s_hSky3dOccQuery[ q ] != INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
					{
						iOccSlot = q;
						pRC->BeginOcclusionQueryDrawing( s_hSky3dOccQuery[ q ] );
						s_iSky3dOccLastIssuedFrame = iCurFrame;
					}
					break;
				}
			}
		}
		DrawWorldDeferred( 0.0f );
		// Iterate over all leaves and render objects in those leaves (no ropes; skip FORCE_OPAQUE non-deferred cloud/card models)
		g_bDeferredHoldRopes = true;
		m_bFilterGBufferForceOpaque = true;
		DrawOpaqueRenderablesDeferred( false );
		m_bFilterGBufferForceOpaque = false;
		g_bDeferredHoldRopes = false;
		DrawTranslucentModelsOpaqueParts( false, true );
		if ( iOccSlot >= 0 )
		{
			CMatRenderContextPtr pRC( materials );
			pRC->EndOcclusionQueryDrawing( s_hSky3dOccQuery[ iOccSlot ] );
			s_iSky3dOccFrame[ iOccSlot ] = iCurFrame;
			s_bSky3dOccInFlight[ iOccSlot ] = true;
		}
	}
	else
	{
		MarkTranslucentModelsOpaquePartsDrawn( true );

		// Separate $ignorez skybox backdrop cards (e.g. nature/mountains_skybox01) from depth-tested translucents/cloud shells.
		typedef CClientRenderablesList::CEntry SkyEntry_t;
		CUtlVectorFixedGrowable< IClientRenderable *, 32 > ignoreZTrans;
		CUtlVectorFixedGrowable< SkyEntry_t, 64 > normalTrans;
		bool bHasNonDeferredOpaque = false;
		bool bHasIgnoreZOpaque = false;
		if ( m_pRenderablesList )
		{
			for ( int g = RENDER_GROUP_OPAQUE_STATIC_HUGE; g <= RENDER_GROUP_OPAQUE_ENTITY; ++g )
			{
				const CClientRenderablesList::CEntry *pEntries = m_pRenderablesList->m_RenderGroups[ g ];
				const int nCount = m_pRenderablesList->m_RenderGroupCounts[ g ];
				for ( int i = 0; i < nCount; ++i )
				{
					IClientRenderable *pR = pEntries[ i ].m_pRenderable;
					if ( !pR )
						continue;
					const model_t *pModel = pR->GetModel();
					const bool bStudio = ( pModel && modelinfo->GetModelType( pModel ) == mod_studio );
					if ( bStudio && !( ClassifyStudioModelMaterials( pModel ) & MODEL_MAT_HAS_NON_DEFERRED ) )
						continue;
					if ( IsRenderableIgnoreZ( pR ) )
						bHasIgnoreZOpaque = true;
					else
						bHasNonDeferredOpaque = true;
				}
			}
			CClientRenderablesList::CEntry *pT = m_pRenderablesList->m_RenderGroups[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
			const int nT = m_pRenderablesList->m_RenderGroupCounts[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
			for ( int i = 0; i < nT; ++i )
			{
				if ( !pT[ i ].m_pRenderable )
					continue;
				if ( IsRenderableIgnoreZ( pT[ i ].m_pRenderable ) )
					ignoreZTrans.AddToTail( pT[ i ].m_pRenderable );
				else
					normalTrans.AddToTail( pT[ i ] );
			}
		}

		const bool bMaskSky3d = !building_cubemaps.GetBool();
		const bool bHasPassAGeo = ( m_pWorldRenderList != NULL || bHasNonDeferredOpaque || normalTrans.Count() > 0 );
		const bool bSky3dHasOpaque = ( s_iSky3dOpaquePixels != 0 );
		bool bWroteSky3dZ = false;
		if ( bMaskSky3d && bHasPassAGeo && bSky3dHasOpaque && r_deferred_sky3d_zprepass.GetBool() && !r_deferred_sky3d_restore_depth.GetBool() )
		{
			// Zero-oDepth opaque 3D skybox HW Z-fill strictly on opaque sky3d pixels ((stencil & 0x05) == 0x01, where HW Z is already 1.0).
			// Reuses DEFERRED_RENDER_STAGE_SHADOWPASS / PROJECTED (exact clip-space z/w, skinning + alphatest, zero oDepth -> preserves Maxwell Z-cull).
			{
				CMatRenderContextPtr pRC( materials );
				pRC->SetShadowDepthBiasFactors( 0.0f, 0.0f );
				DeferredSetRenderStage( pRC, DEFERRED_RENDER_STAGE_SHADOWPASS );
				pRC->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_SHADOW_MODE, DEFERRED_SHADOW_MODE_PROJECTED );
				pRC->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_SHADOW_INDEX, 0 );
				pRC->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SHADOW_RADIOSITY, 0.0f );
				pRC->OverrideColorWriteEnable( true, false );
				pRC->OverrideAlphaWriteEnable( true, false );
				pRC->SetStencilEnable( true );
				pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
				pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
				pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
				pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
				pRC->SetStencilReferenceValue( 0x01 );
				pRC->SetStencilTestMask( 0x05 );
				pRC->SetStencilWriteMask( 0x00 );
			}
			if ( m_pWorldRenderList )
				DrawWorldDeferred( 0.0f );
			g_bDeferredHoldRopes = true;
			m_bFilterGBufferForceOpaque = true;
			DrawOpaqueRenderablesDeferred( false );
			m_bFilterGBufferForceOpaque = false;
			g_bDeferredHoldRopes = false;
			DrawTranslucentModelsOpaqueParts( false, true );
			{
				CMatRenderContextPtr pRC( materials );
				pRC->OverrideColorWriteEnable( false, true );
				pRC->OverrideAlphaWriteEnable( false, true );
				DeferredSetRenderStage( pRC, DEFERRED_RENDER_STAGE_FORWARD_ONLY );
				pRC->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SHADOW_RADIOSITY, 0.0f );
				pRC->SetShadowDepthBiasFactors( 2.0f, 0.00001f );
			}
			bWroteSky3dZ = true;
		}

		if ( bMaskSky3d )
		{
			// Pass A: depth-tested 3D skybox forward/translucent geometry — strictly behind main-world geometry ((stencil & 0x04) == 0)
			// while depth-testing against the restored 3D skybox HW Z-buffer on (stencil & 0x05) == 0x01.
			CMatRenderContextPtr pRC( materials );
			pRC->SetStencilEnable( true );
			pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
			pRC->SetStencilReferenceValue( 0x00 );
			pRC->SetStencilTestMask( 0x04 );
			pRC->SetStencilWriteMask( 0x00 );
		}

		if ( m_pWorldRenderList )
		{
			DrawWorldDeferred( 0.0f );
			bWroteSky3dZ = true;
		}

		if ( bHasNonDeferredOpaque )
		{
			g_bDeferredHoldRopes = false;
			m_bFilterForwardOnlyOpaque = true;
			m_bSkipIgnoreZ = true;
			DrawOpaqueRenderablesDeferred( false );
			m_bSkipIgnoreZ = false;
			m_bFilterForwardOnlyOpaque = false;
			bWroteSky3dZ = true;
		}

		// Always run DrawTranslucentRenderables when m_pWorldRenderList is present so translucent 3D skybox
		// BSP world brushes (e.g. nature/mountains_skybox01, mountains_skybox01a, trees_skybox01 on ep2_outland_06)
		// render even when there are zero translucent entities in m_pRenderablesList.
		if ( m_pWorldRenderList != NULL || normalTrans.Count() > 0 )
		{
			// The normal world pass expects a dense list in leaf order, even
			// when all translucent models belong to the backdrop. Preserve the
			// leaf, render handle and two-pass flags along with each model.
			const int group = RENDER_GROUP_TRANSLUCENT_ENTITY;
			const int count = m_pRenderablesList ? m_pRenderablesList->m_RenderGroupCounts[group] : 0;
			if ( count == normalTrans.Count() )
			{
				DrawTranslucentRenderables( true, false );
			}
			else
			{
				CUtlVectorFixedGrowable< SkyEntry_t, 64 > original;
				SkyEntry_t *entries = m_pRenderablesList->m_RenderGroups[group];
				original.AddMultipleToTail( count, entries );
				for ( int i = 0; i < normalTrans.Count(); ++i )
					entries[i] = normalTrans[i];
				m_pRenderablesList->m_RenderGroupCounts[group] = normalTrans.Count();
				DrawTranslucentRenderables( true, false );
				for ( int i = 0; i < count; ++i )
					entries[i] = original[i];
				m_pRenderablesList->m_RenderGroupCounts[group] = count;
			}
		}

		if ( bMaskSky3d )
		{
			// Pass B: $ignorez skybox horizon/mountain backdrop entities — draw ONLY on open 2D sky pixels ((stencil & 0x01) == 0)
			// without re-calling DrawTranslucentRenderables (which would double-draw translucent BSP world brushes).
			CMatRenderContextPtr pRC( materials );
			pRC->SetStencilReferenceValue( 0x00 );
			pRC->SetStencilTestMask( 0x01 );
		}

		if ( bHasIgnoreZOpaque )
		{
			g_bDeferredHoldRopes = true;
			m_bFilterForwardOnlyOpaque = true;
			m_bOnlyIgnoreZ = true;
			DrawOpaqueRenderablesDeferred( false );
			m_bOnlyIgnoreZ = false;
			m_bFilterForwardOnlyOpaque = false;
			g_bDeferredHoldRopes = false;
		}

		if ( ignoreZTrans.Count() > 0 )
		{
			for ( int i = 0; i < ignoreZTrans.Count(); ++i )
			{
				IClientRenderable *pR = ignoreZTrans[ i ];
				if ( !pR )
					continue;
				float col[ 3 ];
				pR->GetColorModulation( col );
				render->SetColorModulation( col );
				render->SetBlend( (float)pR->GetFxBlend() * ( 1.0f / 255.0f ) );
				pR->DrawModel( STUDIO_RENDER | STUDIO_TRANSPARENCY );
			}
			const float one[ 3 ] = { 1.0f, 1.0f, 1.0f };
			render->SetColorModulation( one );
			render->SetBlend( 1.0f );
		}

		DrawNoZBufferTranslucentRenderables();
		{
			CMatRenderContextPtr pRC( materials );
			pRC->Flush( false );
		}

		if ( bMaskSky3d )
		{
			CMatRenderContextPtr pRC( materials );
			if ( bWroteSky3dZ )
			{
				// Vertex-only fixed z=1.0 depth reset across all non-main-world pixels ((stencil & 0x04) == 0)
				// so 1/16-scale 3D skybox depth never leaks into CMainForwardViewDeferred (zero oDepth).
				pRC->SetStencilReferenceValue( 0x00 );
				pRC->SetStencilTestMask( 0x04 );
				pRC->SetStencilWriteMask( 0x00 );
				pRC->ClearBuffersObeyStencil( false, true );
			}
			pRC->SetStencilEnable( false );
		}
	}
#else
	DrawWorldDeferred( 0.0f );
	g_bDeferredHoldRopes = m_bGBufferPass;
	DrawOpaqueRenderablesDeferred( false );
	g_bDeferredHoldRopes = false;
	DrawTranslucentModelsOpaqueParts( !m_bGBufferPass, true );

	if ( !m_bGBufferPass )
	{
		DrawTranslucentRenderables( true, false );
		DrawNoZBufferTranslucentRenderables();
	}
#endif

	{
		CMatRenderContextPtr pRC( materials );
		pRC->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SKY_SCALE, 0.0f );
	}

	if ( !m_bGBufferPass )
	{
		m_pMainView->DisableFog();

		CGlowOverlay::UpdateSkyOverlays( zFar, m_bCacheFullSceneState );

		PixelVisibility_EndCurrentView();
	}

	// restore old area bits
	*areabits = savebits;

	// Invoke post-render methods
	if( bInvokePreAndPostRender )
	{
		IGameSystem::PostRenderAllSystems();
		FinishCurrentView();
	}

	if ( m_bGBufferPass )
		PopGBuffer();
	else
		PopComposite();

	render->PopView( GetFrustum() );

#if defined( _X360 )
	pRenderContext.GetFrom( materials );
	pRenderContext->PopVertexShaderGPRAllocation();
#endif
}

bool CSkyboxViewDeferred::Setup( const CViewSetup &view, bool bGBuffer, SkyboxVisibility_t *pSkyboxVisible )
{
	BaseClass::Setup( view );

	// The skybox might not be visible from here
	*pSkyboxVisible = ComputeSkyboxVisibility();
	m_pSky3dParams = PreRender3dSkyboxWorld( *pSkyboxVisible );

	if ( !m_pSky3dParams )
	{
		return false;
	}

	m_bGBufferPass = bGBuffer;
#if DEFCFG_DEFERRED_SHADING == 1
	// In Full Deferred PBR, the post-lighting 3D skybox pass draws ONLY beacons/translucents
	// and MUST keep the main world HW Z-buffer intact so main geometry occludes skybox sprites!
	m_ClearFlags = m_bGBufferPass ? VIEW_CLEAR_DEPTH : 0;
	m_DrawFlags = m_bGBufferPass
		? ( DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER )
		: ( DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER | DF_RENDER_WATER );
#else
	m_ClearFlags = VIEW_CLEAR_DEPTH;
	m_DrawFlags = DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER | DF_RENDER_WATER;
	static ConVarRef r_skybox( "r_skybox" );
	if( !m_bGBufferPass && r_skybox.IsValid() && r_skybox.GetBool() )
	{
		m_DrawFlags |= DF_DRAWSKYBOX;
	}
#endif

	return true;
}

void CSkyboxViewDeferred::Draw()
{
	VPROF_BUDGET( "CViewRender::Draw3dSkyboxworld", "3D Skybox" );

	ITexture *pRTColor = NULL;
	ITexture *pRTDepth = NULL;
	if( m_eStereoEye != STEREO_EYE_MONO )
	{
		pRTColor = g_pSourceVR->GetRenderTarget( (ISourceVirtualReality::VREye)(m_eStereoEye-1), ISourceVirtualReality::RT_Color );
		pRTDepth = g_pSourceVR->GetRenderTarget( (ISourceVirtualReality::VREye)(m_eStereoEye-1), ISourceVirtualReality::RT_Depth );
	}

	// PopView restores the device and matrices, but not the client
	// CurrentView* globals. A stale VIEW_3DSKY caused world glows to
	// reuse the sky pixel queries, issued at miniature-world depth.
	const view_id_t savedID = CurrentViewID();
	const Vector savedOrigin = CurrentViewOrigin();
	const QAngle savedAngles = CurrentViewAngles();
	DrawInternal( VIEW_3DSKY, pRTColor, pRTDepth );
	SetupCurrentView( savedOrigin, savedAngles, savedID );
}

void C2DSkyboxViewDeferred::Setup( const CViewSetup &view )
{
	BaseClass::Setup( view );
	m_ClearFlags = 0;
	m_DrawFlags = DF_DRAWSKYBOX;
}

static ConVar r_deferred_sky_fullscreen( "r_deferred_sky_fullscreen", "1", FCVAR_ARCHIVE,
	"Render the procedural atmosphere as a single continuous frustum" );
static CMaterialReference s_ProbeMix;
static ConVar r_deferred_probe_mix( "r_deferred_probe_mix", "1", 0,
	"Precompute weather/time interpolation on the small probe grid before shading the scene" );
static CMaterialReference s_ReflectTable;
static CMaterialReference s_RefractionResolve;
static CMaterialReference s_UnderwaterFog;
static CMaterialReference s_UnderwaterWarp;

static CMaterialReference s_FullSky;
static CMaterialReference s_FinalAA[3]; // CAS, FXAA RGB, FXAA with packed luma


// A leaf can see the outdoor PVS even while the entire screen is a wall.
// Count pixels of the existing depth/stencil-tested sky draw. Delayed
// visibility affects only the rate of the next cloud sweep, never whether
// a pixel of sky, its reflection or its shadow is allowed to draw.
ConVar r_weather_cloud_budget( "r_weather_cloud_budget", "1", FCVAR_ARCHIVE,
	"Cloud budget: 0 fixed, 1 use sky visibility, 2 also spread slow lighting changes over more frames", true, 0, true, 2 );
struct SkyCoverage_t
{
	OcclusionQueryObjectHandle_t query;
	int issued, sampled, total;
	float fraction;
	bool pending;

	void Clear( IMatRenderContext *ctx )
	{
		if ( query != INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
			ctx->DestroyOcclusionQueryObject( query );
		query = INVALID_OCCLUSION_QUERY_OBJECT_HANDLE;
		issued = sampled = -128;
		pending = false;
		fraction = 1;
	}

	bool Begin( IMatRenderContext *ctx, int w, int h )
	{
		const int frame = gpGlobals->framecount;
		if ( !r_weather_cloud_budget.GetBool() || frame - issued < 8 || w < 8 || h < 8 )
			return false;
		if ( pending )
		{
			const int count = ctx->OcclusionQuery_GetNumPixelsRendered( query );
			if ( count < 0 && frame - issued < 32 )
				return false;
			if ( count >= 0 && frame - issued < 32 )
			{
				fraction = (float)count / total;
				sampled = issued;
			}
			else
				Clear( ctx );
		}
		if ( query == INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
			query = ctx->CreateOcclusionQueryObject();
		if ( query == INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
			return false;
		issued = frame;
		total = w * h;
		pending = true;
		ctx->BeginOcclusionQueryDrawing( query );
		return true;
	}

	int Interval( bool visible ) const
	{
		if ( !r_weather_cloud_budget.GetBool() || building_cubemaps.GetBool() || CurrentViewID() != VIEW_MAIN )
			return 1;
		if ( !visible )
			return 4;
		const int age = gpGlobals->framecount - sampled;
		if ( age < 0 || age >= 24 )
			return 1;
		return fraction < 0.002f ? 4 : fraction < 0.02f ? 2 : 1;
	}
};
static SkyCoverage_t s_SkyCoverage;
static IMaterial *GetScreenSky()
{
	static ConVarRef sky( "sv_skyname" );
	if ( !r_deferred_sky_fullscreen.GetBool() || !sky.IsValid() ||
		V_stricmp( sky.GetString(), "sky_proc_atmo_01" ) || building_cubemaps.GetBool() )
		return NULL;

	if ( !s_FullSky.IsValid() )
	{
		// Use the parameters of the installed procedural sky. Any other
		// (including artist-authored) cubemap remains an engine skybox.
		KeyValues *kv = new KeyValues( "SkyAtmoProc" );
		if ( !kv->LoadFromFile( filesystem, "materials/skybox/sky_proc_atmo_01ft.vmt", "GAME" )
			|| V_stricmp( kv->GetName(), "SkyAtmoProc" ) )
		{
			kv->deleteThis();
			return NULL;
		}
		kv->SetInt( "$screensky", 1 );
		s_FullSky.Init( "__hl2rpm_atmo_fullscreen", kv );
	}
	return s_FullSky.IsValid() && !s_FullSky->IsErrorMaterial() ? (IMaterial *)s_FullSky : NULL;
}

void C2DSkyboxViewDeferred::Draw()
{
	VPROF( "C2DSkyboxViewDeferred::Draw" );
	SetupCurrentView( origin, angles, VIEW_MAIN );
	IMaterial *screenSky = GetScreenSky();
	if ( !screenSky )
		DrawSetup( 0, m_DrawFlags, 0 );
	if ( screenSky || m_pWorldRenderList )
	{
		// Hardware Early-Stencil rejects 100% of opaque geometry pixels (stencil == 1) on VIEW_MAIN
		const bool bStencilSkyOnly = !building_cubemaps.GetBool();
		if ( bStencilSkyOnly )
		{
			CMatRenderContextPtr pRC( materials );
			pRC->SetStencilEnable( true );
			pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
			pRC->SetStencilReferenceValue( 0 );
			pRC->SetStencilTestMask( 0x01 );
			pRC->SetStencilWriteMask( 0x00 );
		}
		if ( screenSky )
		{
			CMatRenderContextPtr pRC( materials );
			const bool query = bStencilSkyOnly && s_SkyCoverage.Begin( pRC, width, height );
			DrawLightPassFullscreen( screenSky, width, height );
			if ( query )
				pRC->EndOcclusionQueryDrawing( s_SkyCoverage.query );
		}
		else
			render->DrawWorldLists( m_pWorldRenderList, DRAWWORLDLISTS_DRAW_SKYBOX, 0.0f );
		if ( bStencilSkyOnly )
		{
			CMatRenderContextPtr pRC( materials );
			pRC->SetStencilEnable( false );
		}
	}
}

void CMainForwardViewDeferred::Setup( const CViewSetup &view, const VisibleFogVolumeInfo_t &fogInfo, const WaterRenderInfo_t &waterInfo )
{
	BaseClass::Setup( view );
	m_ClearFlags = 0;
	m_DrawFlags = DF_DRAW_ENTITITES | DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER;
	if ( waterInfo.m_bDrawWaterSurface )
		m_DrawFlags |= DF_RENDER_WATER;
	m_fogInfo = fogInfo;
	m_waterInfo = waterInfo;
}

void CMainForwardViewDeferred::DrawHeldRopes()
{
	const bool bEyeUnderWater = m_fogInfo.m_bEyeInFogVolume;
	bool bWeatherFog = false;
	if ( bEyeUnderWater )
	{
		SetFogVolumeState( m_fogInfo, false );
	}
	else
	{
		EnableWorldFog();
		bWeatherFog = r_deferred_translucent_weather_fog.GetBool() && ( IsWorldFogOverridden() ? EnableWorldFogWithWeather() : ApplyMainForwardWeatherFog() );
	}

	RopeManager()->DrawRenderCache( false );

	if ( bWeatherFog )
		EnableWorldFog();
}

static bool CopySceneToSceneHalf( const CViewSetup &view, bool bCommitAsSceneCopy );

// Some static props have a complete MDL but zero material slots in
// IVModelInfo on the MP branch. Preserve conservative flags in the other
// passes. Reading texture names here avoids synchronizing the queued
// studio renderer with GetMaterialList for every visible model.
static bool HasFieldPanel( const model_t *model )
{
	const uint8 flags = ClassifyStudioModelMaterials( model );
	if ( flags & MODEL_MAT_HAS_FIELD )
		return true;
	if ( !( flags & MODEL_MAT_HAS_NON_DEFERRED ) )
		return false;

	const unsigned short cached = s_StudioPanelCache.Find( model );
	if ( cached != s_StudioPanelCache.InvalidIndex() )
		return s_StudioPanelCache[cached] != 0;
	const studiohdr_t *hdr = modelinfo->GetStudiomodel( model );
	if ( !hdr || hdr->numtextures <= 0 )
		return false;

	bool found = false;
	for ( int i = 0; i < hdr->numtextures && !found; ++i )
	{
		const char *name = hdr->pTexture( i )->pszName();
		if ( V_strnicmp( V_UnqualifiedFileName( name ), "com_shield", 10 ) != 0 )
			continue;
		// The Combine texture also has unrelated namesakes in effects/.
		for ( int j = 0; j < Max( hdr->numcdtextures, 1 ) && !found; ++j )
		{
			char path[MAX_PATH];
			V_snprintf( path, sizeof( path ), "%s%s", hdr->numcdtextures ? hdr->pCdtexture( j ) : "", name );
			V_FixSlashes( path, '/' );
			found = V_stristr( path, "models/props_combine/com_shield" ) != NULL;
		}
	}
	s_StudioPanelCache.Insert( model, found ? 1 : 0 );
	return found;
}

// Refract only nearby, visible panels. The existing half-size FP16 buffer
// becomes available after opaque lighting, weather and water subviews.
static bool HasVisibleField( const CViewSetup &view, CClientRenderablesList *list, float range )
{
	if ( !list || !DeferredHDRScene_IsActive() || view.x || view.y || building_cubemaps.GetBool() )
		return false;
	const int n = list->m_RenderGroupCounts[ RENDER_GROUP_TRANSLUCENT_ENTITY ];
	for ( int i = 0; i < n; ++i )
	{
		IClientRenderable *r = list->m_RenderGroups[ RENDER_GROUP_TRANSLUCENT_ENTITY ][i].m_pRenderable;
		const model_t *model = r ? r->GetModel() : NULL;
		if ( !model || !HasFieldPanel( model ) )
			continue;
		Vector lo, hi;
		r->GetRenderBoundsWorldspace( lo, hi );
		if ( CalcSqrDistanceToAABB( lo, hi, view.origin ) < range * range )
			return true;
	}
	return false;
}

static float ResolveViewAtmosphere( const CViewSetup &view, view_id_t viewID, bool bSubmerged, bool beforeRefraction )
{
	GPUPROF_SCOPE( "volumetrics" );
	const bool bCanFuseVol = ( !beforeRefraction && viewID == VIEW_MAIN && !building_cubemaps.GetBool()
		&& view.m_bDoBloomAndToneMapping && s_bHDRSceneActive
		&& r_deferred_vol_fused.GetBool() && DeferredPostFX_IsActive()
		&& !DeferredPostFX_WillDrawDoF()
		&& !( GetLightingEditor() && GetLightingEditor()->IsEditorActive() ) );
	float shaftFade;
	const bool bVolRendered = GetLightingManager()->RenderVolumetrics( view, bCanFuseVol, bSubmerged, shaftFade );
	if ( viewID == VIEW_MAIN )
		s_bVolumetricsPendingForPostFX = ( bCanFuseVol && bVolRendered );
	return viewID == VIEW_MAIN && !building_cubemaps.GetBool() ? shaftFade : 0.0f;
}

void CMainForwardViewDeferred::Draw()
{
	VPROF( "CMainForwardViewDeferred::Draw" );
	GPUPROF_SCOPE( "forward_only" );
	const bool profile = forwardPasses.GetBool() && GPUProf_IsActive();

	const view_id_t savedViewID = CurrentViewID();
	const Vector savedOrigin = CurrentViewOrigin();
	const QAngle savedAngles = CurrentViewAngles();

	SetupCurrentView( origin, angles, savedViewID );
	DrawSetup( 0, m_DrawFlags, 0 );

	CMatRenderContextPtr pRenderContext( materials );
	ITexture *pSaveFrameBufferCopyTexture = pRenderContext->GetFrameBufferCopyTexture( 0 );
	if ( engine->GetDXSupportLevel() >= 80 )
		pRenderContext->SetFrameBufferCopyTexture( GetPowerOfTwoFrameBufferTexture() );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_FORWARD_ONLY );
	pRenderContext.SafeRelease();

	const bool bEyeUnderWater = m_fogInfo.m_bEyeInFogVolume;
	bool bWeatherFog = false;
	if ( bEyeUnderWater )
	{
		SetFogVolumeState( m_fogInfo, false );
	}
	else
	{
		EnableWorldFog();
		bWeatherFog = r_deferred_translucent_weather_fog.GetBool() && ( IsWorldFogOverridden() ? EnableWorldFogWithWeather() : ApplyMainForwardWeatherFog() );
	}

	// Mark translucent models' opaque parts as already drawn in G-Buffer (do NOT redraw them!)
	MarkTranslucentModelsOpaquePartsDrawn( false );

	// Grass detail sprites were already drawn into G-Buffer & lit -> suppress translucent redraw
	bool bSuppressDetail = false;
	{
		IMaterial *pMat = DetailObjectSystem()->GetDetailSpriteMaterial();
		const char *pszShader = pMat ? pMat->GetShaderName() : NULL;
		if ( pszShader && V_strnicmp( pszShader, "DEFERRED_", 9 ) == 0 )
		{
			DetailObjectSystem()->SuppressTranslucentSprites( true );
			bSuppressDetail = true;
		}
	}

	// Draw world (water surfaces + any UnlitGeneric / LightmappedReflective brushes; all DEFERRED_BRUSH skip via Draw(false))
	if ( m_pWorldRenderList )
	{
		float waterBias = 0.0f;
		if ( m_waterInfo.m_bDrawWaterSurface && m_fogInfo.m_nVisibleFogVolume != -1 )
		{
			const float delta = origin.z - m_fogInfo.m_flWaterHeight;
			const float margin = zNear * ( 1.0f + fabsf( sinf( DEG2RAD( angles.x ) ) ) * 0.3f );
			if ( fabsf( delta ) < margin )
				waterBias = delta + ( bEyeUnderWater ? margin : -margin );
		}
		GPUPROF_SCOPE_IF( "tail_world", profile );
		DrawWorldDeferred( waterBias );
	}

	// Draw non-deferred opaque entities (func_reflective_glass mirrors, UnlitGeneric light bulbs/screens, MonitorScreen;
	// all DEFERRED_MODEL / EYES / TEETH / DECAL skip via Draw(false)) AND true main-view ropes (never hold ropes here,
	// because shadow & puddle sub-views wipe RopeManager's cache before CMainForwardViewDeferred runs!).
	g_bDeferredHoldRopes = false;
	if ( m_bRenderablesListBuilt && m_pRenderablesList )
	{
		// Skip pure DEFERRED_* studio models already drawn into the G-buffer (avoids 2x CPU static-prop submission)
		GPUPROF_SCOPE_IF( "tail_models", profile );
		m_bFilterForwardOnlyOpaque = true;
		WeatherRender_SetBrushPlateLighting( true );
		DrawOpaqueRenderablesDeferred( false );
		WeatherRender_SetBrushPlateLighting( false );
		m_bFilterForwardOnlyOpaque = false;
	}

	// The shaft integral runs to opaque depth. Resolve it into the scene
	// before refractors copy the background, so the back of the pane
	// filters distant shafts instead of receiving them on its front.
	// If a copy is needed, include the fallback shafts and local volumes
	// too. On other views the postfx pass can still fold in that blend.
	const float fieldRange = 880.0f;
	const bool refract = ( m_DrawFlags & DF_DRAW_ENTITITES ) && m_bRenderablesListBuilt &&
		!bEyeUnderWater && ( HasVisibleField( *this, m_pRenderablesList, fieldRange ) ||
			( savedViewID == VIEW_MAIN && WeatherRender_NeedsDropScene() ) );
	const float shaftFade = ResolveViewAtmosphere( *this, savedViewID, bEyeUnderWater, refract );
	if ( shaftFade > 0.0f )
	{
		CMatRenderContextPtr rc( materials );
		rc->SetFloatRenderingParameter( FLOAT_RENDERPARM_MERIDIAN_SHAFT_FADE, shaftFade );
	}

	// Draw all forward translucents: DEFERRED_GLASS, $deferredtranslucent models, particles, glass decals
	if ( m_DrawFlags & DF_DRAW_ENTITITES )
	{
		GPUPROF_SCOPE_IF( "tail_alpha", profile );
		const bool field = refract && CopySceneToSceneHalf( *this, false );
		const bool grid = savedViewID == VIEW_MAIN && !bEyeUnderWater
			&& r_deferred_translucent_weather_fog.GetBool() && WeatherRender_ParticleAir( *this );
		if ( field || grid )
		{
			CMatRenderContextPtr rc( materials );
			if ( field ) rc->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_FIELD_RANGE, fieldRange );
			if ( grid ) rc->SetFloatRenderingParameter( FLOAT_RENDERPARM_MERIDIAN_PARTICLE_AIR, 1.0f );
		}
		DrawTranslucentRenderables( false, false );
		DrawNoZBufferTranslucentRenderables();
		if ( field || grid )
		{
			CMatRenderContextPtr rc( materials );
			if ( grid ) rc->SetFloatRenderingParameter( FLOAT_RENDERPARM_MERIDIAN_PARTICLE_AIR, 0.0f );
			if ( field ) rc->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_FIELD_RANGE, 0.0f );
		}
	}
	else
	{
		DrawTranslucentWorldInLeaves( false );
	}
	if ( shaftFade > 0.0f )
	{
		CMatRenderContextPtr rc( materials );
		rc->SetFloatRenderingParameter( FLOAT_RENDERPARM_MERIDIAN_SHAFT_FADE, 0.0f );
	}

	if ( bSuppressDetail )
		DetailObjectSystem()->SuppressTranslucentSprites( false );
	if ( bWeatherFog )
		EnableWorldFog();

	pRenderContext.GetFrom( materials );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_INVALID );
	pRenderContext->SetFrameBufferCopyTexture( pSaveFrameBufferCopyTexture );
	pRenderContext.SafeRelease();

	SetupCurrentView( savedOrigin, savedAngles, savedViewID );
}

void CBaseShadowView::Setup( const CViewSetup &view, ITexture *pDepthTexture, ITexture *pDummyTexture )
{
	m_pDepthTexture = pDepthTexture;
	m_pDummyTexture = pDummyTexture;

	BaseClass::Setup( view );

	m_DrawFlags = DF_DRAW_ENTITITES | DF_RENDER_UNDERWATER | DF_RENDER_ABOVEWATER;
	m_ClearFlags = 0;

	CalcShadowView();

	m_pCustomVisibility = &shadowVis;
	shadowVis.AddVisOrigin( origin );
}

void CBaseShadowView::SetupRadiosityTargets( ITexture *pAlbedoTexture, ITexture *pNormalTexture )
{
	m_pRadAlbedoTexture = pAlbedoTexture;
	m_pRadNormalTexture = pNormalTexture;
}

void CBaseShadowView::Draw()
{
	const view_id_t oldViewID = CurrentViewID();
	const Vector oldOrigin = CurrentViewOrigin();
	const QAngle oldAngles = CurrentViewAngles();
	SetupCurrentView( origin, angles, VIEW_DEFERRED_SHADOW );

	// Set the shadow exclude entity index for this shadow pass
	g_iDeferredShadowExcludeEntIndex = m_iShadowExcludeEntIndex;

	CMatRenderContextPtr pRenderContext( materials );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_SHADOWPASS );
	pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_SHADOW_MODE,
		GetShadowMode() );
	pRenderContext->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SHADOW_RADIOSITY,
		m_bOutputRadiosity ? 1.0f : 0.0f );
	pRenderContext.SafeRelease();

	if ( m_eShadowPhase == SHADOW_PHASE_SETUP_ONLY )
	{
		DrawSetup( 0, m_DrawFlags, 0, -1, true );
	}
	else if ( m_eShadowPhase == SHADOW_PHASE_EXECUTE_ONLY )
	{
		CommitData();
		DrawExecute( 0, CurrentViewID(), 0, true );
	}
	else
	{
		DrawSetup( 0, m_DrawFlags, 0, -1, true );

		if ( !KeepsLastShadow() )
			DrawExecute( 0, CurrentViewID(), 0, true );
	}

	pRenderContext.GetFrom( materials );
	DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_INVALID );
	pRenderContext->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_SHADOW_RADIOSITY, 0.0f );

	// Clear the shadow exclude entity index
	g_iDeferredShadowExcludeEntIndex = -1;

	SetupCurrentView( oldOrigin, oldAngles, oldViewID );
}

bool CBaseShadowView::AdjustView( float waterHeight )
{
	CommitData();

	return true;
}

void CBaseShadowView::PushView( float waterHeight )
{
	render->Push3DView( *this, 0, m_pDummyTexture, GetFrustum(), m_pDepthTexture );

	CMatRenderContextPtr pRenderContext( materials );
	// For reduced-resolution distance-adaptive spot shadow sub-viewports (square single-spot RT anchored at 0,0),
	// clear an 8-px outer border to depth 1.0 first so PCF taps near the sub-rect edge never read stale texels.
	if ( !m_bOrtho && GetShadowMode() == DEFERRED_SHADOW_MODE_PROJECTED && m_pDepthTexture
		&& x == 0 && y == 0 && m_pDepthTexture->GetActualWidth() == m_pDepthTexture->GetActualHeight()
		&& ( width < m_pDepthTexture->GetActualWidth() || height < m_pDepthTexture->GetActualHeight() ) )
	{
		const int iPadW = Min( width + 8, m_pDepthTexture->GetActualWidth() );
		const int iPadH = Min( height + 8, m_pDepthTexture->GetActualHeight() );
		pRenderContext->PushRenderTargetAndViewport( m_pDummyTexture, m_pDepthTexture, 0, 0, iPadW, iPadH );
		pRenderContext->ClearBuffers( false, true );
		pRenderContext->PopRenderTargetAndViewport();
	}
	pRenderContext->PushRenderTargetAndViewport( m_pDummyTexture, m_pDepthTexture, x, y, width, height );
	if ( GetShadowCascadeIndex() == 0 && !m_bOutputRadiosity && !g_bDeferredRainOcclusionPass && r_deferred_prewarm.GetBool() )
		DeferredWarmStaticCasters();

#if defined( DEBUG ) || defined( SHADOWMAPPING_USE_COLOR )
	pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
	pRenderContext->ClearBuffers( true, true );
#else
	// HL2RPM: the sun atlas keeps the caster depth as color (PCSS blocker search):
	// clear it to "far" like the depth, or empty areas keep stale casters
	if ( m_pDummyTexture && m_pDummyTexture->GetImageFormat() == IMAGE_FORMAT_R32F )
	{
		pRenderContext->ClearColor4ub( 255, 255, 255, 255 );
		pRenderContext->ClearBuffers( true, true );
	}
	else
		pRenderContext->ClearBuffers( false, true );
#endif

	if ( m_bOutputRadiosity )
	{
		Assert( !IsErrorTexture( m_pRadAlbedoTexture ) );
		Assert( !IsErrorTexture( m_pRadNormalTexture ) );

		pRenderContext->SetRenderTargetEx( 1, m_pRadAlbedoTexture );
		pRenderContext->SetRenderTargetEx( 2, m_pRadNormalTexture );
	}
}

void CBaseShadowView::PopView()
{
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PopRenderTargetAndViewport();

	render->PopView( GetFrustum() );
}

void CBaseShadowView::SetRadiosityOutputEnabled( bool bEnabled )
{
	m_bOutputRadiosity = bEnabled;
}

static lightData_Global_t& GetActiveGlobalLightState()
{
	static lightData_Global_t data;
	CLightingEditor *pEditor = GetLightingEditor();

	if ( pEditor->IsEditorLightingActive() && pEditor->GetKVGlobalLight() != NULL )
	{
		data = pEditor->GetGlobalState();
	}
	else if ( GetGlobalLight() != NULL )
	{
		data = GetGlobalLight()->GetState();
	}

	return data;
}

// Near cascades are selected by UV containment. A motion wholly inside
// the non-blending square of the first tile cannot expose the second tile's
// copy of the player's shadow. Keep both old and new footprints conservative.
static ConVar r_csm_inner_reuse( "r_csm_inner_reuse", "1", 0,
	"Allow C1 to keep its normal schedule while the player is fully covered by C0." );
struct NearSunTile_t
{
	Vector center, right, up;
	float radius;

	bool ContainsPlayer( const Vector &feet ) const
	{
		// Global light begins blending at 84% of the half extent. Reserve
		// 8% for camera travel plus a sphere around the whole player.
		const Vector offset = feet + Vector( 0, 0, 36 ) - center;
		const float limit = radius * 0.76f - 58.0f;
		return fabsf( DotProduct( offset, right ) ) < limit &&
			fabsf( DotProduct( offset, up ) ) < limit;
	}
};
static NearSunTile_t s_nearSunTile;

void COrthoShadowView::CalcShadowView()
{
	// A subpixel TAA translation is not an asymmetric camera frustum.
	// Keep the shadow projection snapped and keep receiver culling active.
	if ( m_bOffCenter && width > 0 && height > 0 &&
		fabsf( m_flOffCenterLeft ) * width <= 1.5f && fabsf( m_flOffCenterBottom ) * height <= 1.5f &&
		fabsf( m_flOffCenterRight - 1.0f - m_flOffCenterLeft ) < 1e-5f &&
		fabsf( m_flOffCenterTop - 1.0f - m_flOffCenterBottom ) < 1e-5f )
		m_bOffCenter = false;

	const cascade_t &m_data = GetCascadeInfo( iCascadeIndex );

	// HL2RPM: at this point 'this' still holds the main camera (copied in Setup).
	// Fit the cascade to the bounding sphere of its slice of the view frustum
	// instead of centering every cascade on the player's feet: the old way
	// wasted half of each shadow map on what's behind the camera.
	const Vector vecViewOrigin = origin;
	Vector vecViewFwd;
	AngleVectors( angles, &vecViewFwd );

	float flSphereCenter, flSphereRadius;
	const int cullMode = r_csm_receiver_cull.GetInt();
	m_bCullReceivers = cullMode > 0 && ( iCascadeIndex >= 2 || cullMode >= 2 )
		&& !m_bOrtho && !m_bOffCenter && !m_bViewToProjectionOverride
		&& m_flAspectRatio > 0.01f && fov > 1.0f && fov < 148.0f;

	{
		const float flTanX = tanf( DEG2RAD( clamp( fov, 1.0f, 170.0f ) * 0.5f ) );
		const float flTanY = flTanX / Max( m_flAspectRatio, 0.01f );
		const float k2 = flTanX * flTanX + flTanY * flTanY;
		if ( m_bCullReceivers )
		{
			Vector right, up;
			AngleVectors( angles, NULL, &right, &up );
			const lightData_Global_t &light = s_bCsmLightStateValid ? s_csmLightState : GetActiveGlobalLightState();
			// Match the camera motion accepted between updates. No far
			// plane: the shader can select any cascade by tile coverage.
			const bool storm = m_bStorm;
			const float margin = Max( storm ? 64.0f : 16.0f, m_data.flSplitFar * ( storm ? 0.12f : 0.04f ) );
			const float kernel = 10.0f * m_data.flSplitFar * sqrtf( 1.0f + k2 ) / Max( m_data.iResolution, 64 );
			m_Receivers.Setup( vecViewOrigin, vecViewFwd, right, up, light.vecLight.AsVector3D(),
				flTanX, flTanY, storm ? 11.5f : 8.5f, margin + kernel );
		}
		const float n = m_data.flSplitNear;
		const float f = Max( m_data.flSplitFar, n + 1.0f );

		// sphere through the near and far corners of the slice, centered on the view axis
		flSphereCenter = 0.5f * ( n + f ) * ( 1.0f + k2 );
		if ( flSphereCenter >= f )
		{
			flSphereCenter = f;
			flSphereRadius = Max( f * sqrtf( k2 ), sqrtf( ( f - n ) * ( f - n ) + n * n * k2 ) );
		}
		else
		{
			flSphereRadius = sqrtf( ( f - flSphereCenter ) * ( f - flSphereCenter ) + f * f * k2 );
		}

		// Quantize so tiny fov/aspect jitter doesn't change the texel size,
		// and pad for the shadow filter kernel.
		flSphereRadius = ceilf( flSphereRadius / 16.0f ) * 16.0f;
		flSphereRadius *= (float)m_data.iResolution / (float)Max( m_data.iResolution - 8, 64 );
	}

	origin = vecViewOrigin + vecViewFwd * flSphereCenter;
	if ( r_csm_debug_jitter.GetFloat() > 0.0f )
	{
		const float flAmp = r_csm_debug_jitter.GetFloat();
		const int iFrame = gpGlobals->framecount;
		origin += Vector( sinf( iFrame * 12.9898f ) , cosf( iFrame * 78.233f ), sinf( iFrame * 37.719f ) * 0.5f ) * flAmp;
	}

	const lightData_Global_t& state = s_bCsmLightStateValid ? s_csmLightState : GetActiveGlobalLightState();
	QAngle lightAng;
	VectorAngles( -state.vecLight.AsVector3D(), lightAng );

	Vector viewFwd, viewRight, viewUp;
	AngleVectors( lightAng, &viewFwd, &viewRight, &viewUp );

	const float halfOrthoSize = flSphereRadius;

	// HL2RPM: tightly fit ortho caster Z range to the map's playable world bounds projected onto
	// viewFwd (quantized in 256u steps so depth steps stay constant during camera motion).
	// Gives 3x-11x better depth precision in fast hardware 16-bit NV_DST16 with zero shadow acne!
	float flDynOriginOffset = m_data.flOriginOffset;
	float flDynFrontExtent = flSphereRadius + 2048.0f;
	{
		Vector vecWorldMins, vecWorldMaxs;
		if ( DeferredOcclusion_GetPlayableWorldBounds( vecWorldMins, vecWorldMaxs ) )
		{
			float flMinProj = FLT_MAX;
			float flMaxProj = -FLT_MAX;
			for ( int c = 0; c < 8; c++ )
			{
				const Vector corner(
					( c & 1 ) ? vecWorldMaxs.x : vecWorldMins.x,
					( c & 2 ) ? vecWorldMaxs.y : vecWorldMins.y,
					( c & 4 ) ? vecWorldMaxs.z : vecWorldMins.z );
				const float p = DotProduct( corner - origin, viewFwd );
				flMinProj = Min( flMinProj, p );
				flMaxProj = Max( flMaxProj, p );
			}
			flDynOriginOffset = clamp( ceilf( ( Max( -flMinProj, flSphereRadius ) + 256.0f ) / 256.0f ) * 256.0f, 512.0f, m_data.flOriginOffset );
			flDynFrontExtent = clamp( ceilf( ( Max( flMaxProj, flSphereRadius ) + 256.0f ) / 256.0f ) * 256.0f, 512.0f, flSphereRadius + 2048.0f );
		}
	}

	// HL2RPM: the light camera sits at the cascade's center, the casters toward the sun are in
	// front of a negative near plane.
	const bool bCenter = r_csm_center_origin.GetBool();
	if ( !bCenter )
		origin += -viewFwd * flDynOriginOffset;

	angles = lightAng;

	x = 0;
	y = 0;
	height = m_data.iResolution;
	width = m_data.iResolution;

	m_bOrtho = true;
	m_OrthoLeft = -halfOrthoSize;
	m_OrthoTop = -halfOrthoSize;
	m_OrthoRight = halfOrthoSize;
	m_OrthoBottom = halfOrthoSize;

	if ( bCenter )
	{
		zNear = zNearViewmodel = -flDynOriginOffset;
		zFar = zFarViewmodel = flDynFrontExtent;
	}
	else
	{
		zNear = zNearViewmodel = 0;
		zFar = zFarViewmodel = flDynOriginOffset + flDynFrontExtent;
	}
	m_flAspectRatio = 1.0f;

	// Snap to the shadow texel grid in light space so the shadow doesn't shimmer
	// when the camera moves (texels always land on the same world positions).
	// HL2RPM: in double precision - the light space coordinates are exact multiples of the texel
	// (and of the depth step), the same bits every frame the cascade stays within a texel
	const float mapping_world = ( 2.0f * halfOrthoSize ) / m_data.iResolution;
	{
		const double flTexel = mapping_world;
		const double flDepthStep = GetDepthMapDepthResolution( zFar - zNear );
		const double ox = origin.x, oy = origin.y, oz = origin.z;
		double r = (double)viewRight.x * ox + (double)viewRight.y * oy + (double)viewRight.z * oz;
		double u = (double)viewUp.x * ox + (double)viewUp.y * oy + (double)viewUp.z * oz;
		double f = (double)viewFwd.x * ox + (double)viewFwd.y * oy + (double)viewFwd.z * oz;
		r = floor( r / flTexel ) * flTexel;
		u = floor( u / flTexel ) * flTexel;
		if ( flDepthStep > 0.0 )
			f = floor( f / flDepthStep ) * flDepthStep;
		origin.x = (float)( r * viewRight.x + u * viewUp.x + f * viewFwd.x );
		origin.y = (float)( r * viewRight.y + u * viewUp.y + f * viewFwd.y );
		origin.z = (float)( r * viewRight.z + u * viewUp.z + f * viewFwd.z );
	}

	if ( iCascadeIndex == 0 )
	{
		s_nearSunTile.center = origin;
		s_nearSunTile.right = viewRight;
		s_nearSunTile.up = viewUp;
		s_nearSunTile.radius = halfOrthoSize;
	}

	if ( r_csm_debug_log.GetBool() )
		Msg( "[csm] f%d c%d fov %.3f R %.3f texel %.5f org %.3f %.3f %.3f light %.4f %.4f %.4f\n", gpGlobals->framecount, iCascadeIndex, fov, halfOrthoSize, mapping_world,
			DotProduct( viewRight, origin ), DotProduct( viewUp, origin ), DotProduct( viewFwd, origin ), viewFwd.x, viewFwd.y, viewFwd.z );

#if CSM_USE_COMPOSITED_TARGET
	x = m_data.iViewport_x;
	y = m_data.iViewport_y;
#endif
}

void COrthoShadowView::CommitData()
{
	struct sendShadowDataOrtho
	{
		shadowData_ortho_t data;
		int index;
		static void Fire( sendShadowDataOrtho d )
		{
			GetDeferredExt()->CommitShadowData_Ortho( d.index, d.data );
		};
	};

	Vector fwd, right, down;
	AngleVectors( angles, &fwd, &right, &down );
	down *= -1.0f;

	shadowData_ortho_t shadowData;

#if CSM_USE_COMPOSITED_TARGET
	shadowData.iRes_x = CSM_COMP_RES_X;
	shadowData.iRes_y = CSM_COMP_RES_Y;
#else
	shadowData.iRes_x = width;
	shadowData.iRes_y = height;
#endif

	// Compute adaptive per-cascade bias parameters from texel size & depth range.
	// These replace the old hand-tuned flSlopeScaleMin / flSlopeScaleMax / flNormalScaleMax.
	const float texelWorldSize = ( m_OrthoRight - m_OrthoLeft ) / (float)Max( width, 1 );	// HL2RPM: real fitted size
	const float oneTexelDepth  = texelWorldSize / Max( zFar - zNear, 1.0f );   // one-texel depth in [0,1] range (the near plane can be negative)

	shadowData.vecSlopeSettings.Init(
		oneTexelDepth * 0.5f,        // .x = constant depth bias (half texel depth)
		oneTexelDepth * 3.0f,        // .y = slope bias factor  (3 texels per tan unit)
		texelWorldSize * 0.5f,       // .z = normal offset (half texel in world units)
		1.0f / Max( zFar - zNear, 1.0f )	// .w = projection depth (used by VS)
		);
	shadowData.vecOrigin.Init( origin, 1.0f );

	// HL2RPM: the caster bias comes from the rasterizer (the shadow pass writes no depth for
	// the sun cascades, which keeps early-z): a little slope (r_csm_slope_bias) and a part of
	// a texel (r_csm_const_bias) - at least a step and a half of the depth map (16 bit ones
	// are that coarse)
	{
		const float flDepthStep = GetDepthMapDepthResolution( zFar - zNear ) / Max( zFar - zNear, 1.0f );
		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->SetShadowDepthBiasFactors( r_csm_slope_bias.GetFloat(), Max( oneTexelDepth * r_csm_const_bias.GetFloat(), flDepthStep * 1.5f ) );
	}

	Vector4D matrix_scale_offset( 0.5f, -0.5f, 0.5f, 0.5f );

#if CSM_USE_COMPOSITED_TARGET
	shadowData.vecUVTransform.Init( x / (float)CSM_COMP_RES_X,
		y / (float)CSM_COMP_RES_Y,
		width / (float) CSM_COMP_RES_X,
		height / (float) CSM_COMP_RES_Y );
#endif

	VMatrix a,b,c,d,screenToTexture;
	render->GetMatricesForView( *this, &a, &b, &c, &d );
	MatrixBuildScale( screenToTexture, matrix_scale_offset.x,
		matrix_scale_offset.y,
		1.0f );

	// D3D9 half-texel center alignment in tile-local UV (matches CRainOcclusionView::CommitData)
	screenToTexture[0][3] = matrix_scale_offset.z + 0.5f / (float)Max( width, 1 );
	screenToTexture[1][3] = matrix_scale_offset.w + 0.5f / (float)Max( height, 1 );

	MatrixMultiply( screenToTexture, c, shadowData.matWorldToTexture );

	QUEUE_FIRE( CommitShadowData_Ortho, iCascadeIndex, shadowData );

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_SHADOW_INDEX, iCascadeIndex );
}

bool CDualParaboloidShadowView::AdjustView( float waterHeight )
{
	BaseClass::AdjustView( waterHeight );

	// HACK: when pushing our actual view the renderer fails building the worldlist right!
	// So we can't. Shit.
	return false;
}

void CDualParaboloidShadowView::PushView( float waterHeight )
{
	BaseClass::PushView( waterHeight );
}

void CDualParaboloidShadowView::PopView()
{
	BaseClass::PopView();
}

void CDualParaboloidShadowView::CalcShadowView()
{
	float flRadius = m_pLight->flRadius;

	m_bOrtho = true;
	m_OrthoTop = m_OrthoLeft = -flRadius;
	m_OrthoBottom = m_OrthoRight = flRadius;

	const int dpsmRes = GetShadowResolution_Point();

	width = dpsmRes;
	height = dpsmRes;

	zNear = zNearViewmodel = DEFLIGHT_SPOT_ZNEAR;
	zFar = zFarViewmodel = Max( flRadius, DEFLIGHT_SPOT_ZNEAR + 1.0f );

	if ( m_bSecondary )
	{
		y = dpsmRes;

		Vector fwd, up;
		AngleVectors( angles, &fwd, NULL, &up );
		VectorAngles( -fwd, up, angles );
	}
}

void CPointLightCubeFaceShadowView::CalcShadowView()
{
	static const QAngle s_faceAngles[6] = {
		QAngle( 0, 0, 0 ),       // Face 0: +X
		QAngle( 0, 180, 0 ),     // Face 1: -X
		QAngle( 0, 90, 0 ),      // Face 2: +Y
		QAngle( 0, -90, 0 ),     // Face 3: -Y
		QAngle( -90, 0, 0 ),     // Face 4: +Z
		QAngle( 90, 0, 0 ),      // Face 5: -Z
	};

	const float flRadius = m_pLight->flRadius;
	const int faceRes = GetShadowResolution_Point();

	angles = s_faceAngles[m_iFaceIndex];

	const int col = m_iFaceIndex % 3;
	const int row = m_iFaceIndex / 3;
	x = col * faceRes;
	y = row * faceRes;
	width = faceRes;
	height = faceRes;

	m_bOrtho = false;
	m_flAspectRatio = 1.0f;
	fov = fovViewmodel = 92.0f; // 1 degree guard band per edge for PCF at cube face boundaries
	zNear = zNearViewmodel = DEFLIGHT_SPOT_ZNEAR;
	zFar = zFarViewmodel = Max( flRadius, DEFLIGHT_SPOT_ZNEAR + 1.0f );
}

void CPointLightCubeFaceShadowView::CommitData()
{
	struct sendShadowDataProj
	{
		shadowData_proj_t data;
		int index;
		static void Fire( sendShadowDataProj d )
		{
			GetDeferredExt()->CommitShadowData_Proj( d.index, d.data );
		};
	};

	Vector fwd;
	AngleVectors( angles, &fwd );

	shadowData_proj_t data;
	data.vecForward.Init( fwd, 0.0f );
	data.vecOrigin.Init( origin, 1.0f );
	data.vecSlopeSettings.Init( 0.0f, 0.0f,
		DEFLIGHT_SPOT_ZNEAR,
		Max( m_pLight->flRadius, DEFLIGHT_SPOT_ZNEAR + 1.0f ) );

	QUEUE_FIRE( CommitShadowData_Proj, m_iShadowMapIndex, data );

	SetProjectedShadowDepthBias();

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_SHADOW_INDEX, m_iShadowMapIndex );
}

void CSpotLightShadowView::CalcShadowView()
{
	float flRadius = m_pLight->flRadius;

	const int iFullRes = GetShadowResolution_Spot();
	const int iAdaptive = m_pLight->GetActiveSpotShadowRes();
	const bool bAllowAdaptive = ( !m_pLight->HasCookie() && !m_pLight->HasVolumetrics() && !m_pLight->IsHighPriorityShadow() );
	const int spotRes = ( bAllowAdaptive && iAdaptive > 0 && iAdaptive < iFullRes ) ? iAdaptive : iFullRes;

	width = spotRes;
	height = spotRes;

	zNear = zNearViewmodel = DEFLIGHT_SPOT_ZNEAR;
	zFar = zFarViewmodel = Max( flRadius, DEFLIGHT_SPOT_ZNEAR + 1.0f );

	fov = fovViewmodel = m_pLight->GetFOV();
}

void CSpotLightShadowView::CommitData()
{
	struct sendShadowDataProj
	{
		shadowData_proj_t data;
		int index;
		static void Fire( sendShadowDataProj d )
		{
			GetDeferredExt()->CommitShadowData_Proj( d.index, d.data );
		};
	};

	Vector fwd;
	AngleVectors( angles, &fwd );

	shadowData_proj_t data;
	data.vecForward.Init( fwd, 0.0f );
	data.vecOrigin.Init( origin, 1.0f );
	const float zNear = DEFLIGHT_SPOT_ZNEAR;
	const float zFar = Max( m_pLight->flRadius, zNear + 1.0f );
	const float res = (float)Max( 1, width );
	const float tanHalfFov = tanf( DEG2RAD( fov ) * 0.5f );
	const float depthDerivScale = ( zNear * zFar ) / ( zFar - zNear );
	data.vecSlopeSettings.Init( ( 2.0f * tanHalfFov / res ) * depthDerivScale, tanHalfFov / res, zNear, zFar );

	QUEUE_FIRE( CommitShadowData_Proj, m_iIndex, data );

	SetProjectedShadowDepthBias();

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_SHADOW_INDEX, m_iIndex );
}

CDeferredViewRender::CDeferredViewRender()
{
	m_pMesh_RadiosityScreenGrid[0] = NULL;
	m_pMesh_RadiosityScreenGrid[1] = NULL;
	m_bMainViewVisDirty = false;
}

void CDeferredViewRender::Shutdown()
{
	s_ProbeMix.Shutdown();
	s_ReflectTable.Shutdown();
	s_RefractionResolve.Shutdown();
	s_UnderwaterFog.Shutdown();
	s_UnderwaterWarp.Shutdown();
	s_FullSky.Shutdown();
	for ( int i = 0; i < ARRAYSIZE( s_FinalAA ); ++i ) s_FinalAA[i].Shutdown();
	CMatRenderContextPtr pRenderContext( materials );
	s_SkyCoverage.Clear( pRenderContext );
	for ( int q = 0; q < kNumSky3dOccQueries; q++ )
	{
		if ( s_hSky3dOccQuery[ q ] != INVALID_OCCLUSION_QUERY_OBJECT_HANDLE )
		{
			pRenderContext->DestroyOcclusionQueryObject( s_hSky3dOccQuery[ q ] );
			s_hSky3dOccQuery[ q ] = INVALID_OCCLUSION_QUERY_OBJECT_HANDLE;
		}
		s_bSky3dOccInFlight[ q ] = false;
	}
	s_iSky3dOpaquePixels = -1;
	s_SmallShadowCasterKept.RemoveAll();
	for ( IMesh* &mesh : m_pMesh_RadiosityScreenGrid)
	{
		if ( mesh != NULL )
			pRenderContext->DestroyStaticMesh( mesh );

		mesh = NULL;
	}

	for ( CUtlVector<IMesh*>& list : m_hRadiosityDebugMeshList )
	{
        const int count = list.Count();
		for ( int i = 0; i < count; i++ )
		{
            IMesh* mesh = list[i];
			Assert( mesh != NULL );

			pRenderContext->DestroyStaticMesh( mesh );
		}
	}

	BaseClass::Shutdown();
}

void DeferredWaterTargets_Invalidate();

static void InvalidateGlobalLighting()
{
	s_bGlobalLightSmoothed = false;
	s_bSkyLightStateValid = false;
	s_bCsmLightStateValid = false;
	s_bCsmSunSnapValid = false;
	s_bSunSnapCamValid = false;
}

void CDeferredViewRender::LevelInit()
{
	BaseClass::LevelInit();

	InvalidateGlobalLighting();
	m_bMainViewVisDirty = true;
	s_bSky3dProjValid = false;
	s_bMainCommonValid = false;
	s_iLastOccWorldListFrame = -1;
	s_iProbeInitRemaining = 0;
	s_iProbeStepFace = 0;
	s_iProbeDeferFrames = 0;
	for ( int q = 0; q < kNumSky3dOccQueries; q++ )
		s_bSky3dOccInFlight[ q ] = false;
	s_iSky3dOpaquePixels = -1;
	s_iSky3dOccLastIssuedFrame = -1;
	{
		CMatRenderContextPtr ctx( materials );
		s_SkyCoverage.Clear( ctx );
	}
	s_SmallShadowCasterKept.RemoveAll();
	g_bDeferredStaticPropDecalsDirty = false;
	g_bDeferredEntityDecalsDirty = false;
	ResetCascadeDelay();
	DeferredWaterTargets_Invalidate();
	s_UnderwaterWarp.Shutdown();
	DeferredShadowCache_InvalidateAll();
	extern void ClearShadowLeafCache();
	ClearShadowLeafCache();
}

// HL2RPM: staggered cascade updates. A cascade that isn't re-rendered this frame keeps
// both its shadow map tile and its world->texture matrix from the frame it was drawn,
// so it stays correct in world space; it only has to be redrawn when it may no longer
// cover what the camera sees, or when the sun moved.
struct CascadeUpdateState_t
{
	bool motionPending;
	bool bHasPlayer;
	Vector vecPlayerFeet;
	bool bValid;
	bool bZeroed;
	int iLastFrame;
	Vector vecViewPos;
	Vector vecViewFwd;
	Vector vecLightDir;
	float flFov;
	float flSplitFar;
};
static CascadeUpdateState_t s_CascadeUpdateState[SHADOW_NUM_CASCADES];

static ConVar r_csm_stagger( "r_csm_stagger", "1", FCVAR_ARCHIVE, "Update distant sun shadow cascades less often (big performance win)" );
static ConVar r_csm_overcast_stagger( "r_csm_overcast_stagger", "1", FCVAR_ARCHIVE,
	"Stagger CSM cascade refresh cadence under opaque dark storm overcast (cov>=0.93, dark>=0.45, max(diff)<0.12; bypassed on lightning flash)" );

struct CascadeNPCTrack_t
{
	int iLastCascadeFrame[3];
	Vector vecOrigin[3];
	float flYaw[3];
	int iSeq[3];
	float flCycle[3];
	unsigned int uPoseHash[3];
	bool bDrawingLegs[3];
};
static CascadeNPCTrack_t s_CascadeNPCTrack[ MAX_EDICTS ];

static unsigned int HashCascadeAnimPose( C_BaseAnimating *pAnim )
{
	if ( !pAnim )
		return 0u;
	unsigned int h = 2166136261u;
	CStudioHdr *pHdr = pAnim->GetModelPtr();
	const int nPose = pHdr ? Min( pHdr->GetNumPoseParameters(), (int)MAXSTUDIOPOSEPARAM ) : 0;
	for ( int k = 0; k < nPose; k++ )
	{
		h = ( h ^ (unsigned int)(int)floorf( pAnim->GetPoseParameter( k ) * 32.0f + 0.5f ) ) * 16777619u;
	}
	C_BaseAnimatingOverlay *pOverlay = dynamic_cast< C_BaseAnimatingOverlay * >( pAnim );
	if ( pOverlay )
	{
		const int nOverlays = pOverlay->GetNumAnimOverlays();
		for ( int k = 0; k < nOverlays; k++ )
		{
			const C_AnimationLayer *pLayer = pOverlay->GetAnimOverlay( k );
			if ( !pLayer || (float)pLayer->m_flWeight <= 1e-4f )
				continue;
			h = ( h ^ (unsigned int)k ) * 16777619u;
			h = ( h ^ (unsigned int)(int)pLayer->m_nSequence ) * 16777619u;
			h = ( h ^ (unsigned int)(int)floorf( (float)pLayer->m_flCycle * 32.0f ) ) * 16777619u;
			h = ( h ^ (unsigned int)(int)floorf( (float)pLayer->m_flWeight * 16.0f + 0.5f ) ) * 16777619u;
		}
	}
	return h;
}

void CDeferredViewRender::ResetCascadeDelay()
{
	s_nearSunTile.radius = 0;
	for ( int i = 0; i < SHADOW_NUM_CASCADES; i++ )
	{
		m_flRenderDelay[i] = 0;
		s_CascadeUpdateState[i].bValid = false;
		s_CascadeUpdateState[i].bZeroed = false;
		s_CascadeUpdateState[i].motionPending = false;
		if ( i < 3 )
		{
			s_CachedSunCasters[i].frame = -1;
			s_CachedSunCasters[i].objects.RemoveAll();
		}
	}
	Q_memset( s_CascadeNPCTrack, 0, sizeof( s_CascadeNPCTrack ) );
}

static bool HasVisibleNPCInCascade( int iCascade, const cascade_t &cascade, const CViewSetup &view,
	const Vector &vecViewFwd )
{
	// Check cascades 0, 1, and 2 (cascade 3 stays staggered for stability).
	// Require frustum visibility, non-occlusion, and actual movement/rotation/animation delta since the
	// cascade's last draw so idle or off-screen NPCs never bust CSM staggering.
	if ( iCascade < 0 || iCascade > 2 || !cl_entitylist )
		return false;

	const float flMinDist = Max( 0.0f, cascade.flSplitNear - 96.0f );
	const float flMaxDist = cascade.flSplitFar + 96.0f;
	const float flTexel = cascade.flProjectionSize / Max( (float)cascade.iResolution, 1.0f );
	const float flMoveThreshSqr = ( iCascade == 0 )
		? 0.25f
		: ( ( iCascade == 2 ) ? Max( 4.0f, flTexel * flTexel ) : Max( 0.25f, ( flTexel * 0.5f ) * ( flTexel * 0.5f ) ) );
	const int iLastCascadeFrame = s_CascadeUpdateState[ iCascade ].iLastFrame;

	C_BasePlayer *pLocalPlayer = C_BasePlayer::GetLocalPlayer();
	const int nHighest = Min( cl_entitylist->GetHighestEntityIndex(), MAX_EDICTS - 1 );
	bool bNeedsRefresh = false;
	for ( int i = 1; i <= nHighest; ++i )
	{
		C_BaseEntity *pEnt = cl_entitylist->GetEnt( i );
		if ( !pEnt || pEnt->IsDormant() )
			continue;
		const bool bIsLocalPlayer = ( pEnt == pLocalPlayer );
		if ( bIsLocalPlayer )
		{
			// Always track the local player on C0 and C1 without frustum/occlusion culling so
			// first-person movement, turning, crouching, and gait updates never freeze the player's shadow.
			if ( iCascade > 1 )
				continue;
			if ( iCascade == 1 && r_csm_inner_reuse.GetBool() &&
				s_CascadeUpdateState[0].bValid && s_CascadeUpdateState[1].bHasPlayer &&
				s_nearSunTile.ContainsPlayer( s_CascadeUpdateState[1].vecPlayerFeet ) &&
				s_nearSunTile.ContainsPlayer( pEnt->GetAbsOrigin() ) )
				continue;
		}
		else
		{
			const bool bMovingBody = ( iCascade == 0 ) && ( pEnt->GetAbsVelocity().LengthSqr() > 4.0f );
			if ( !pEnt->IsNPC() && !pEnt->IsPlayer() && !bMovingBody )
				continue;
		}

		const Vector vecOrg = pEnt->GetAbsOrigin();
		if ( !bIsLocalPlayer )
		{
			Vector vecMins, vecMaxs;
			pEnt->GetRenderBoundsWorldspace( vecMins, vecMaxs );
			const float flBoundR = ( vecMaxs - vecMins ).Length() * 0.5f;
			const float flEntMinDist = ( iCascade <= 1 )
				? -( 96.0f + flBoundR * 2.0f )
				: Max( 0.0f, flMinDist - flBoundR );
			const float flFwd = DotProduct( vecOrg - view.origin, vecViewFwd );
			if ( flFwd < flEntMinDist || flFwd > flMaxDist + flBoundR )
				continue;

			// Allow nearby casters beside/just behind the camera on C0 to refresh their forward-cast shadow
			if ( !( iCascade == 0 && flFwd <= 96.0f + flBoundR ) )
			{
				vecMins -= Vector( 16.0f, 16.0f, 16.0f );
				vecMaxs += Vector( 16.0f, 16.0f, 16.0f );
				if ( engine->CullBox( vecMins, vecMaxs ) || DeferredOcclusion_IsBoxHidden( vecMins, vecMaxs ) )
					continue;
			}
		}

		const float flYaw = pEnt->GetAbsAngles().y;
		C_BaseAnimating *pAnim = pEnt->GetBaseAnimating();
		const int iSeq = pAnim ? pAnim->GetSequence() : 0;
		const float flCycle = pAnim ? pAnim->GetCycle() : 0.0f;
		const unsigned int uPoseHash = bIsLocalPlayer ? HashCascadeAnimPose( pAnim ) : 0u;
#ifdef MAPBASE
		const bool bLegs = bIsLocalPlayer ? pLocalPlayer->DrawingLegs() : false;
#else
		const bool bLegs = false;
#endif

		CascadeNPCTrack_t &tr = s_CascadeNPCTrack[ i ];
		// Do not invalidate tracking just because the cascade redrew for camera movement or timer expiry
		const bool bTracked = ( tr.iLastCascadeFrame[ iCascade ] > 0 && ( gpGlobals->framecount - tr.iLastCascadeFrame[ iCascade ] ) <= 120 );
		const float flDistMovedSqr = vecOrg.DistToSqr( tr.vecOrigin[ iCascade ] );
		const float flEntMoveThreshSqr = ( bIsLocalPlayer && iCascade == 0 ) ? 0.04f : flMoveThreshSqr;
		const float flYawThresh = ( bIsLocalPlayer && iCascade == 0 ) ? 1.0f : 2.5f;
		const float flCycleThreshC0 = bIsLocalPlayer ? 0.015f : 0.03f;
		const float flCycleThreshC1 = bIsLocalPlayer ? 0.04f : 0.06f;
		if ( !bTracked
			|| flDistMovedSqr > flEntMoveThreshSqr
			|| fabsf( AngleDiff( flYaw, tr.flYaw[ iCascade ] ) ) > flYawThresh
			|| iSeq != tr.iSeq[ iCascade ]
			|| ( iCascade == 0 && fabsf( flCycle - tr.flCycle[ iCascade ] ) > flCycleThreshC0 )
			|| ( iCascade == 1 && fabsf( flCycle - tr.flCycle[ iCascade ] ) > flCycleThreshC1 )
			|| ( bIsLocalPlayer && ( uPoseHash != tr.uPoseHash[ iCascade ] || bLegs != tr.bDrawingLegs[ iCascade ] ) ) )
		{
			tr.iLastCascadeFrame[ iCascade ] = gpGlobals->framecount;
			tr.vecOrigin[ iCascade ] = vecOrg;
			tr.flYaw[ iCascade ] = flYaw;
			tr.iSeq[ iCascade ] = iSeq;
			tr.flCycle[ iCascade ] = flCycle;
			tr.uPoseHash[ iCascade ] = uPoseHash;
			tr.bDrawingLegs[ iCascade ] = bLegs;
			bNeedsRefresh = true;
		}
		else if ( iLastCascadeFrame > 0 )
		{
			tr.iLastCascadeFrame[ iCascade ] = gpGlobals->framecount;
		}
	}
	return bNeedsRefresh;
}

// Sun intensity already includes attenuation by the weather. Redistribute
// just the small residual beam under a closed, optically thick cloud deck.
// Clear skies, gaps, sunsets and thin fog still receive the directional lobe.
static Vector CloudDiffusedBeam( const lightData_Global_t &light )
{
	const C_WeatherSystem *weather = GetWeatherSystem();
	if ( !r_deferred_cloud_diffusion.GetBool() || !light.bEnabled || !weather || !weather->IsActive() ||
		r_deferred_light_global_override.GetBool() || GetLightingEditor()->IsEditorLightingActive() ||
		r_deferred_debug_shadow.GetBool() || building_cubemaps.GetBool() )
		return vec3_origin;

	const WeatherParams_t &p = weather->GetParams();
	const float cover = SimpleSplineRemapValClamped( p.flCloudCoverage, 0.83f, 0.945f, 0.0f, 1.0f );
	const float depth = SimpleSplineRemapValClamped( p.flCloudDarkness, 0.35f, 0.48f, 0.0f, 1.0f );
	const float opaque = SimpleSplineRemapValClamped( p.flSunIntensity, 0.14f, 0.26f, 1.0f, 0.0f );
	return light.diff.AsVector3D() * ( cover * depth * opaque );
}

static bool IsStormOvercastDiffusedSun( const lightData_Global_t &light )
{
	C_WeatherSystem *pWS = GetWeatherSystem();
	if ( !pWS || !pWS->IsActive() )
		return false;
	const WeatherParams_t &wp = pWS->GetParams();
	// Check preset cloud deck & sun attenuation directly (independent of map base HDR sun luminance:
	// bright EP2 maps have diff=1.77..2.46 clear -> 0.14..0.20 in rain, which defeated the old <0.12 check).
	// Lightning flashes clear this immediately so close strikes render fresh crisp bolt shadows.
	return ( pWS->GetLightningFlash() < 0.05f )
		&& ( wp.flCloudCoverage >= 0.90f )
		&& ( wp.flCloudDarkness >= 0.42f )
		&& ( wp.flSunIntensity <= 0.14f );
}

static bool ShouldUpdateCascade( int iCascade, const cascade_t &cascade, const CViewSetup &view,
	const Vector &vecViewFwd, const Vector &vecLightDir, bool bStormOvercast )
{
	CascadeUpdateState_t &st = s_CascadeUpdateState[iCascade];
	if ( !st.bValid || !r_csm_stagger.GetBool() )
		return true;

	const int iIdx = clamp( iCascade, 0, 3 );
	const int iAge = gpGlobals->framecount - st.iLastFrame;

	// Coprime intervals under opaque dark storm overcast (rain/thunderstorm/overcast_heavy) avoid frame collisions
	// while preserving coherent soft shadow maps and immediate refresh on lightning flash, camera move/turn, or sun snap.
	static const int s_iOvercastIntervals[4] = { 8, 19, 37, 59 };
	static const int s_iClearMinIntervals[4] = { 1, 4, 8, 14 };
	const int iBaseInterval = ( iIdx == 0 )
		? Max( cascade.iUpdateInterval, r_csm_static_c0_interval.GetInt() )
		: Max( cascade.iUpdateInterval, s_iClearMinIntervals[ iIdx ] );
	const int iInterval = bStormOvercast
		? Max( iBaseInterval, s_iOvercastIntervals[ iIdx ] )
		: iBaseInterval;
	if ( iAge < 0 || st.motionPending )
		return true;
	if ( iAge >= iInterval )
	{
		const int limit = Min( iInterval * 3, 30 );
		if ( !r_csm_static_reuse.GetBool() || bStormOvercast || iAge >= limit ||
			iInterval <= 1 || iIdx > 2 || DotProduct( vecViewFwd, st.vecViewFwd ) < 0.9990f ||
			view.origin.DistToSqr( st.vecViewPos ) > Square( Max( 0.5f, cascade.flSplitFar * 0.0125f ) ) ||
			!s_CachedSunCasters[iIdx].Unchanged( st.iLastFrame ) )
			return true;
	}

	const C_WeatherSystem *pWS = GetWeatherSystem();
	const bool bSunActiveInStorm = bStormOvercast && pWS && pWS->IsActive() && ( pWS->GetParams().flSunIntensity > 0.02f );

	// Camera translation check: keep C0 responsive whenever directional sun light is still active
	// (including rain/overcast when flSunIntensity > 0.02) so player/NPC shadows never glue to the floor.
	const float flMoveTolerance = bStormOvercast
		? ( ( iIdx == 0 && bSunActiveInStorm ) ? 4.0f : Max( 64.0f, cascade.flSplitFar * 0.12f ) )
		: ( ( iIdx == 0 ) ? 2.0f : Max( 16.0f, cascade.flSplitFar * 0.04f ) );
	if ( ( view.origin - st.vecViewPos ).LengthSqr() > flMoveTolerance * flMoveTolerance )
		return true;

	// Camera rotation check
	const float flTurnDot = bStormOvercast ? 0.985f : ( ( iIdx == 0 ) ? 0.99998f : 0.9925f );
	if ( DotProduct( vecViewFwd, st.vecViewFwd ) < flTurnDot )
		return true;

	// Sun moved (when sun angle quantization is active, vecLightDir stays bit-exact while held)
	const float flSunDotThresh = ( r_csm_sun_snap_deg.GetFloat() > 0.001f ) ? 0.999999f : 0.99996f;
	if ( DotProduct( vecLightDir, st.vecLightDir ) < flSunDotThresh )
		return true;

	if ( fabsf( view.fov - st.flFov ) > 0.5f || fabsf( cascade.flSplitFar - st.flSplitFar ) > 1.0f )
		return true;

	// Visible moving NPCs / local player: instant 1-frame refresh in C0 (bypasses static C0 interval),
	// also kept active on C0 during rain/overcast whenever directional sun remains above 0.02.
	if ( ( !bStormOvercast && iIdx <= 2 ) || ( bSunActiveInStorm && iIdx == 0 ) )
	{
		static const int s_iNpcMinAge[3] = { 1, 1, 3 };
		if ( iAge >= s_iNpcMinAge[ iIdx ] && HasVisibleNPCInCascade( iCascade, cascade, view, vecViewFwd ) )
		{
			// The scheduler may choose a different tile. Do not consume a
			// pose change until the new shadow was actually queued.
			st.motionPending = true;
			return true;
		}
	}

	return false;
}

// Resolve basic environment reflections while material data and the
// bilateral AO taps are live. Keep the separate pass for effects that
// require the lit frame, four cubemaps or independent debug output.
static ConVar r_deferred_ibl_fused( "r_deferred_ibl_fused", "1", 0,
	"Evaluate specular IBL alongside global light when no secondary scene is required" );

static bool CanCombineReflections( view_id_t id, const deferredLocalProbe_t &probe )
{
	if ( id != VIEW_MAIN || !s_bHDRSceneActive || !r_deferred_ibl_fused.GetBool() ||
		building_cubemaps.GetBool() || r_deferred_env_probe.GetBool() ||
		r_weather_fog_fused.GetBool() ||
		r_deferred_debug_shadow.GetBool() )
		return false;
	// Two available cube samplers support a pair of spatial probes or a
	// pair of time slots. Leave four-way blends to the mirror material.
	if ( probe.previous.pA && ( probe.origin.w > 0.001f || probe.previous.origin.w > 0.001f ) )
		return false;
	static ConVarRef ssr( "r_deferred_reflections", true );
	static ConVarRef quality( "r_deferred_gi_quality", true );
	static ConVarRef reflectionDebug( "r_deferred_reflections_debug", true );
	static ConVarRef pccDebug( "r_deferred_pcc_debug", true );
	static ConVarRef pbrDebug( "r_deferred_pbr_debug", true );
	static ConVarRef bakedDebug( "r_deferred_baked_debug", true );
	if ( !ssr.IsValid() || ssr.GetBool() || !quality.IsValid() || quality.GetInt() ||
		( reflectionDebug.IsValid() && reflectionDebug.GetInt() ) ||
		( pccDebug.IsValid() && pccDebug.GetInt() ) ||
		( pbrDebug.IsValid() && pbrDebug.GetInt() ) ||
		( bakedDebug.IsValid() && bakedDebug.GetInt() ) )
		return false;
	ITexture *sky = GetDefRT_SkyIBL();
	return sky && !sky->IsError();
}

bool CDeferredViewRender::ViewDrawSceneDeferred( const CViewSetup &view, int nClearFlags, view_id_t viewID, bool bDrawViewModel, bool temporal )
{
	VPROF( "CViewRender::ViewDrawScene" );

	// Ensure GPU HW morphing stays off before G-buffer/shadow studio draw setup on every frame
	{
		static ConVar *s_pR_HWMorphTop = NULL;
		if ( !s_pR_HWMorphTop && g_pCVar )
			s_pR_HWMorphTop = g_pCVar->FindVar( "r_hwmorph" );
		if ( s_pR_HWMorphTop && s_pR_HWMorphTop->GetInt() != 0 )
			s_pR_HWMorphTop->SetValue( 0 );
	}

	bool bDrew3dSkybox = false;
	SkyboxVisibility_t nSkyboxVisible = SKYBOX_NOT_VISIBLE;

	{
		GPUPROF_SCOPE( "gbuffer" );
		CPUPROF_SCOPE( "gbuffer" );
		ViewDrawGBuffer( view, bDrew3dSkybox, nSkyboxVisible, bDrawViewModel );
	}

	// A render context can still point at the last model's cubemap here.
	// Select a real map probe for the main camera before queueing the resolve.
	deferredLocalProbe_t probe = DeferredSelectLocalProbe( view.origin );
	const bool sky = nSkyboxVisible != SKYBOX_NOT_VISIBLE || bDrew3dSkybox || !r_deferred_indoor_sky_skip.GetBool();
	const DeferredPuddleRequest puddle = PlanPuddle( view, viewID, sky );
	probe.combinedIBL = !puddle.prepare && puddle.weight <= 0.0f && CanCombineReflections( viewID, probe );
	if ( probeTrace.GetBool() && viewID == VIEW_MAIN )
	{
		static const ITexture *last = NULL, *previous = NULL;
		static bool fused = false;
		if ( last != probe.pA || previous != probe.previous.pA || fused != probe.combinedIBL )
		{
			Msg( "[probe-view] f%d combined=%d first=%s second=%s\n", gpGlobals->framecount, (int)probe.combinedIBL,
				probe.pA ? probe.pA->GetName() : "-",
				probe.previous.pA ? probe.previous.pA->GetName() : "-" );
			last = probe.pA;
			previous = probe.previous.pA;
			fused = probe.combinedIBL;
		}
	}
	QUEUE_FIRE( CommitLocalProbe, probe );

	{
		CPUPROF_SCOPE( "lighting" );
		PerformLighting( view, bDrew3dSkybox, nSkyboxVisible, probe );
	}

	bool bSubmerged = false;
#if DEFCFG_DEFERRED_SHADING == 1
	{
		CPUPROF_SCOPE( "forward" );
		bSubmerged = ViewDrawForwardDeferred( view, bDrew3dSkybox, nSkyboxVisible, viewID, bDrawViewModel, probe.combinedIBL, puddle );
	}
#else
	// HL2RPM: volumetric clouds, read by the sky shader during the composite
	{
		GPUPROF_SCOPE( "clouds" );
		CPUPROF_SCOPE( "clouds" );
		WeatherRender_Clouds( view );
	}

	{
		CPUPROF_SCOPE( "composite" );
		ViewDrawComposite( view, bDrew3dSkybox, nSkyboxVisible, nClearFlags, viewID, bDrawViewModel );
	}
#endif

#if DEFCFG_ENABLE_RADIOSITY
	if ( r_deferred_radiosity_nodes.GetBool() )
		DebugRadiosity( view );
#endif

	#ifdef SHADEREDITOR
	g_ShaderEditorSystem->UpdateSkymask( bDrew3dSkybox, view.x, view.y, view.width, view.height );
	#endif

#if DEFCFG_DEFERRED_SHADING != 1
	ResolveViewAtmosphere( view, viewID, bSubmerged, false );
#endif

	// other views (monitors, cubemaps...) must not sample this view's screen-space clouds
	WeatherRender_SetCloudTextureValid( false );

	GPUPROF_SCOPE( "effects" );

	// Disable fog for the rest of the stuff
	DisableFog();

	// UNDONE: Don't do this with masked brush models, they should probably be in a separate list
	// render->DrawMaskEntities()

	// Here are the overlays...
	CGlowOverlay::DrawOverlays( view.m_bCacheFullSceneState );

	// issue the pixel visibility tests
	PixelVisibility_EndCurrentView();

	// Weather sprites live in air. Test this view's eye, including spectator and
	// third-person cameras, rather than the local player's water level.
	const bool deferRain = !bSubmerged && temporal && WeatherRender_DeferRain();
	if ( !bSubmerged )
	{
		DrawPrecipitation();
		WeatherRender_Lightning( view );
		if ( !deferRain )
			WeatherRender_Rain( false );
	}

	// Make sure sound doesn't stutter
	engine->Sound_ExtraUpdate();

	// Debugging info goes over the top
	CDebugViewRender::Draw3DDebuggingInfo( view );

	// Draw client side effects
	// NOTE: These are not sorted against the rest of the frame
	clienteffects->DrawEffects( gpGlobals->frametime );

	// Mark the frame as locked down for client fx additions
	SetFXCreationAllowed( false );

	// Invoke post-render methods
	IGameSystem::PostRenderAllSystems();

	FinishCurrentView();

	// Set int rendering parameters back to defaults
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_ENABLE_FIXED_LIGHTING, 0 );
	return deferRain;
}

void CDeferredViewRender::ViewDrawGBuffer( const CViewSetup &view, bool &bDrew3dSkybox, SkyboxVisibility_t &nSkyboxVisible,
	bool bDrawViewModel )
{
	MDLCACHE_CRITICAL_SECTION();

	const view_id_t oldViewID = CurrentViewID();
	const Vector oldOrigin = CurrentViewOrigin();
	const QAngle oldAngles = CurrentViewAngles();
	SetupCurrentView( view.origin, view.angles, VIEW_MAIN );

	CSkyboxViewDeferred *pSkyView = new CSkyboxViewDeferred( this );
	if ( ( bDrew3dSkybox = pSkyView->Setup( view, true, &nSkyboxVisible ) ) != false )
	{
		AddViewToScene( pSkyView );
		m_bMainViewVisDirty = true;
	}

	SafeRelease( pSkyView );

	// Start view: only re-run SetupVis if the 3D skybox or another sub-view clobbered main vis
	if ( m_bMainViewVisDirty )
	{
		unsigned int visFlags;
		SetupVis( view, visFlags, NULL );
		m_bMainViewVisDirty = false;
	}

	CRefPtr<CGBufferView> pGBufferView = new CGBufferView( this );
	pGBufferView->Setup( view, bDrew3dSkybox );
	AddViewToScene( pGBufferView );

	DrawViewModels( view, bDrawViewModel, true );

	deferredBakeField_t field = DeferredGetBakeField();
	if ( ShouldDrawViewModel( bDrawViewModel ) )
		DeferredSampleViewLight( view.origin, field );
	QUEUE_FIRE( CommitBakeField, field );
	if ( field.irradiance && field.gridMax.w > 0 && r_deferred_probe_mix.GetBool() )
	{
		ITexture *dst = GetDefRT_ProbeMix();
		if ( !s_ProbeMix.IsValid() )
			s_ProbeMix.Init( "__meridian_probe_mix", new KeyValues( "Meridian_Probe_Mix" ) );
		if ( dst && !dst->IsError() && dst->GetActualWidth() == 384 && dst->GetActualHeight() == 192 &&
			s_ProbeMix.IsValid() && !s_ProbeMix->IsErrorMaterial() )
		{
			GPUPROF_SCOPE( "probe_mix" );
			CMatRenderContextPtr rc( materials );
			rc->PushRenderTargetAndViewport( dst, 0, 0, 384, 192 );
			DrawLightPassFullscreen( s_ProbeMix, 384, 192 );
			rc->PopRenderTargetAndViewport();
			// Queue a copy *after* the grid draw. The main-thread snapshot
			// still owns the original nine layers for the next view.
			deferredBakeField_t mixed = field;
			mixed.irradiance = dst;
			mixed.gridOrigin.w = -1.0f;
			mixed.timeSlots.Init( 0, 0, 192, 0 );
			QUEUE_FIRE( CommitBakeField, mixed );
		}
	}

	SetupCurrentView( oldOrigin, oldAngles, oldViewID );
}

void CDeferredViewRender::ViewDrawComposite( const CViewSetup &view, bool &bDrew3dSkybox, SkyboxVisibility_t &nSkyboxVisible,
		int nClearFlags, view_id_t viewID, bool bDrawViewModel )
{
	s_bMainViewSkySkipActive = ( viewID == VIEW_MAIN );
	{
		const bool bMainSkySkip = s_bMainViewSkySkipActive;
		QUEUE_FIRE( CommitMainViewSkySkip, bMainSkySkip );
	}
	{
		GPUPROF_SCOPE( "sky3d" );
		UpdateSkyAtmoLUT();
		DrawSkyboxComposite( view, bDrew3dSkybox );
		if ( bDrew3dSkybox )
			m_bMainViewVisDirty = true;
	}

	// this allows the refract texture to be updated once per *scene* on 360
	// (e.g. once for a monitor scene and once for the main scene)
	g_viewscene_refractUpdateFrame = gpGlobals->framecount - 1;

	m_BaseDrawFlags = 0;

	SetupCurrentView( view.origin, view.angles, viewID );

	// Invoke pre-render methods
	IGameSystem::PreRenderAllSystems();

	// Start view: only re-run SetupVis when a sub-view (skybox, rainmap, non-leaflist shadow) clobbered main vis
	if ( m_bMainViewVisDirty )
	{
		unsigned int visFlags;
		SetupVis( view, visFlags, NULL );
		m_bMainViewVisDirty = false;
	}

	// HL2RPM: no sky at all - the engine says none is in sight from here (CSkyboxViewDeferred::
	// ComputeSkyboxVisibility: the eye in a solid - a camera pushed into a wall, noclip - or a leaf the
	// map's vis gave no sky): neither the 3D skybox nor the sky is drawn, and where the sky still shows
	// the frame kept what the deferred passes left in it - acid green, yellow and pink blotches. The
	// stock clear for radial vis, for this too: the fog color.
	if ( !bDrew3dSkybox && ( nSkyboxVisible == SKYBOX_NOT_VISIBLE ) )
	{
		// This covers the case where we don't see a 3dskybox, yet radial vis is clipping
		// the far plane.  Need to clear to fog color in this case.
		nClearFlags |= VIEW_CLEAR_COLOR;
		SetClearColorToFogColor( );
	}
	else
		nClearFlags |= VIEW_CLEAR_DEPTH;

	static ConVarRef r_skybox( "r_skybox" );
	bool drawSkybox = r_skybox.IsValid() && r_skybox.GetBool();
	if ( bDrew3dSkybox || ( nSkyboxVisible == SKYBOX_NOT_VISIBLE ) )
		drawSkybox = false;

	ParticleMgr()->IncrementFrameCode();

	{
		GPUPROF_SCOPE( "composite" );
		DrawWorldComposite( view, nClearFlags, drawSkybox );
	}
	if ( s_bMainViewSkySkipActive )
	{
		s_bMainViewSkySkipActive = false;
		const bool bMainSkySkipOff = false;
		QUEUE_FIRE( CommitMainViewSkySkip, bMainSkySkipOff );
	}

	#ifdef SHADEREDITOR
	VisibleFogVolumeInfo_t fogVolumeInfo;
	render->GetVisibleFogVolume(view.origin, &fogVolumeInfo);
	WaterRenderInfo_t info;
	DetermineWaterRenderInfo(fogVolumeInfo, info);
	int nShaderEditorViewID = (int)CurrentViewID();
	g_ShaderEditorSystem->CustomViewRender( &nShaderEditorViewID, fogVolumeInfo, info );
	SetupCurrentView( CurrentViewOrigin(), CurrentViewAngles(), (view_id_t)nShaderEditorViewID );
	#endif

	GPUPROF_SCOPE( "viewmodel" );
	DrawViewModels( view, bDrawViewModel, false );
}

void CDeferredViewRender::Draw2DSkyboxDeferred( const CViewSetup &view, SkyboxVisibility_t nSkyboxVisible )
{
	if ( nSkyboxVisible == SKYBOX_NOT_VISIBLE )
		return;

	static ConVarRef r_skybox( "r_skybox" );
	if ( r_skybox.IsValid() && !r_skybox.GetBool() )
		return;

	if ( m_bMainViewVisDirty )
	{
		unsigned int visFlags;
		SetupVis( view, visFlags, NULL );
		m_bMainViewVisDirty = false;
	}

	// Enable sky-skip so procsky_atmo clips covered geometry pixels (depth >= 0.1)
	s_bMainViewSkySkipActive = true;
	{
		const bool bSkipOn = true;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOn );
	}

	{
		GPUPROF_SCOPE( "sky2d" );
		CRefPtr<C2DSkyboxViewDeferred> pSky2D = new C2DSkyboxViewDeferred( this );
		pSky2D->Setup( view );
		AddViewToScene( pSky2D );
	}

	s_bMainViewSkySkipActive = false;
	{
		const bool bSkipOff = false;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOff );
	}
}

void CDeferredViewRender::DrawSkyboxComposite( const CViewSetup &view, const bool &bDrew3dSkybox )
{
	if ( !bDrew3dSkybox )
		return;

	CSkyboxViewDeferred *pSkyView = new CSkyboxViewDeferred( this );
	SkyboxVisibility_t nSkyboxVisible = SKYBOX_NOT_VISIBLE;
	if ( pSkyView->Setup( view, false, &nSkyboxVisible ) )
	{
		AddViewToScene( pSkyView );

		#ifdef SHADEREDITOR
		g_ShaderEditorSystem->UpdateSkymask(false, view.x, view.y, view.width, view.height);
		#endif
	}

	SafeRelease( pSkyView );
	Assert( nSkyboxVisible == SKYBOX_3DSKYBOX_VISIBLE );
}

static ConVar r_deferred_water_views( "r_deferred_water_views", "1", FCVAR_ARCHIVE, "Render reflection/refraction views (0 = inexpensive sky and water tint)" );

// HL2RPM: the screen effect under water came from the water material's $underwateroverlay -
// most waters have none (on test_deferred only one of the pools had one) - and only from the
// expensive water path (not with cheap water or r_deferred_water_views 0)
static ConVar r_deferred_water_all_targets( "r_deferred_water_all_targets", "1", FCVAR_ARCHIVE,
	"Draw the water reflection and refraction targets whenever a water is in sight, not only when the closest water's material asks for them" );
// which water targets the expensive waters loaded with the map use (cached across the level,
// invalidated on level load, material restore, material count change, or r_waterforceexpensive change)
void DeferredWaterTargets_Invalidate()
{
	s_iWaterTargetsEpoch++;
	DeferredModelMatCache_Clear();
}

static void GetMapWaterTargets( bool &bAnyReflect, bool &bAnyRefract )
{
	static int s_nMaterialCount = -1;
	static int s_iCachedEpoch = -1;
	static bool s_bLastForceExpensive = false;
	static bool s_bReflect = false, s_bRefract = false;
	static ConVarRef r_waterforceexpensive( "r_waterforceexpensive" );
	const bool bForceExpensive = r_waterforceexpensive.IsValid() && r_waterforceexpensive.GetBool();
	const int nCount = materials->GetNumMaterials();
	if ( s_iCachedEpoch != s_iWaterTargetsEpoch || nCount != s_nMaterialCount || bForceExpensive != s_bLastForceExpensive )
	{
		s_iCachedEpoch = s_iWaterTargetsEpoch;
		s_nMaterialCount = nCount;
		s_bLastForceExpensive = bForceExpensive;
		s_bReflect = s_bRefract = false;
		for ( MaterialHandle_t h = materials->FirstMaterial(); h != materials->InvalidMaterial(); h = materials->NextMaterial( h ) )
		{
			IMaterial *pMat = materials->GetMaterial( h );
			if ( !pMat || !pMat->IsPrecached() || pMat->IsErrorMaterial() )
				continue;
			const char *pszShader = pMat->GetShaderName();
			if ( !pszShader || !V_stristr( pszShader, "Water" ) )
				continue;
			bool bFound = false;
			IMaterialVar *pVar = pMat->FindVar( "$forcecheap", &bFound, false );
			if ( bFound && pVar && pVar->GetIntValue() != 0 )
				continue;
			pVar = pMat->FindVar( "$refracttexture", &bFound, false );
			if ( bFound && pVar && pVar->IsTexture() )
				s_bRefract = true;
			pVar = pMat->FindVar( "$reflecttexture", &bFound, false );
			if ( bFound && pVar && pVar->IsTexture() )
			{
				IMaterialVar *pExpensive = pMat->FindVar( "$forceexpensive", &bFound, false );
				if ( bForceExpensive || ( bFound && pExpensive && pExpensive->GetIntValue() != 0 ) )
					s_bReflect = true;
			}
		}
	}
	bAnyReflect = s_bReflect;
	bAnyRefract = s_bRefract;
}

static ConVar r_deferred_water_debug( "r_deferred_water_debug", "0", 0, "Dev: print the visible water (fog volume) and how it's drawn, once a second" );
static ConVar r_deferred_underwater_warp( "r_deferred_underwater_warp", "1", FCVAR_ARCHIVE,
	"Distort the screen with the water material overlay (or the fallback) when submerged", true, 0, true, 1 );
static ConVar r_deferred_underwater_overlay( "r_deferred_underwater_overlay", "effects/water_warp01", FCVAR_ARCHIVE,
	"Screen overlay under water when the water material has no $underwateroverlay (empty = none)" );

static IMaterial *UnderwaterFogMaterial()
{
	if ( !s_UnderwaterFog.IsValid() )
	{
		KeyValues *kv = new KeyValues( "HL2RPM_DEPTHALPHA" );
		kv->SetInt( "$mode", 2 );
		s_UnderwaterFog.Init( "__hl2rpm_underwater_fog", kv );
	}
	return s_UnderwaterFog;
}

// Warm the D3D9 fog and stock overlay on the first main view of a wet
// map. Waiting for the actual dive can flush the render queue. A custom
// water volume still selects its own overlay at draw time.
static void DeferredPrecacheWater()
{
	static int prepared = -1;
	if ( prepared == s_iWaterTargetsEpoch || !r_deferred_prewarm.GetBool() ||
		!DeferredMapHasWater() || engine->GetDXSupportLevel() < 90 )
		return;
	ITexture *scratch = GetDefRT_SSRBlur();
	if ( !scratch || scratch->IsError() || scratch->GetActualWidth() < 8 || scratch->GetActualHeight() < 8 )
		return;
	prepared = s_iWaterTargetsEpoch;
	GPUPROF_SCOPE( "water_warm" );
	IMaterial *fog = UnderwaterFogMaterial();
	const char *name = r_deferred_underwater_overlay.GetString();
	if ( r_deferred_underwater_warp.GetBool() && name && name[0] && name[0] != '0' )
		s_UnderwaterWarp.Init( name, TEXTURE_GROUP_OTHER, false );
	CMatRenderContextPtr rc( materials );
	rc->PushRenderTargetAndViewport( scratch, 0, 0, 8, 8 );
	if ( fog && !fog->IsErrorMaterial() )
		DrawLightPassFullscreen( fog, 8, 8 );
	// Only the known stock overlay. Never invoke a mapper's proxy off screen.
	if ( s_UnderwaterWarp.IsValid() && !s_UnderwaterWarp->IsErrorMaterial()
		&& !V_stricmp( s_UnderwaterWarp->GetName(), "effects/water_warp01" )
		&& r_deferred_underwater_warp.GetBool() )
	{
		ITexture *saved = rc->GetFrameBufferCopyTexture( 0 );
		ITexture *frame = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET, false );
		if ( frame && !frame->IsError() )
		{
			rc->SetFrameBufferCopyTexture( frame, 0 );
			rc->DrawScreenSpaceRectangle( s_UnderwaterWarp, 0, 0, 8, 8,
				0, 0, 7, 7, frame->GetActualWidth(), frame->GetActualHeight() );
			rc->SetFrameBufferCopyTexture( saved, 0 );
		}
	}
	rc->PopRenderTargetAndViewport();
}

static void SetUnderwaterOverlay( CViewRender *pMainView, IMaterial *pWaterMaterial )
{
	if ( !r_deferred_underwater_warp.GetBool() || !pMainView || engine->GetDXSupportLevel() < 90 )	// screen overlays underwater are a dx9 feature
		return;

	const char *pOverlayName = NULL;
	if ( pWaterMaterial )
	{
		IMaterialVar *pScreenOverlayVar = pWaterMaterial->FindVar( "$underwateroverlay", NULL, false );
		if ( pScreenOverlayVar && pScreenOverlayVar->IsDefined() )
			pOverlayName = pScreenOverlayVar->GetStringValue();
	}
	if ( !pOverlayName || !pOverlayName[0] || pOverlayName[0] == '0' )
		pOverlayName = r_deferred_underwater_overlay.GetString();
	if ( !pOverlayName || !pOverlayName[0] || pOverlayName[0] == '0' )
		return;

	IMaterial *pOverlayMaterial = s_UnderwaterWarp;
	if ( !pOverlayMaterial || V_stricmp( pOverlayName, pOverlayMaterial->GetName() ) )
		pOverlayMaterial = materials->FindMaterial( pOverlayName, TEXTURE_GROUP_OTHER, false );
	if ( pOverlayMaterial && !pOverlayMaterial->IsErrorMaterial() )
		pMainView->SetWaterOverlayMaterial( pOverlayMaterial );
}
static ConVar r_deferred_glass_views( "r_deferred_glass_views", "1", FCVAR_ARCHIVE, "Render the reflection/refraction views of func_reflective_glass (mirrors; 0 = black glass)" );

// HL2RPM: soft particles. The stock SpriteCard with $depthblend fades particles where they cut
// into the scene, reading the frame's alpha the engine copies into _rt_FullFrameDepth right
// before the translucent pass - the stock shaders write their depth there. The deferred
// composite wrote 1: every smoke puff ended in a hard line on the floor and the walls. The
// scene depth from the G-buffer goes there instead (hl2rpm_depthalpha.cpp), and the particle
// materials get $depthblend (materialsystem_passthru.cpp).
ConVar r_deferred_soft_particles( "r_deferred_soft_particles", "1", FCVAR_ARCHIVE,
	"Soft particles: smoke, dust and sparks fade where they cut into walls and the floor (takes effect for particle materials loaded after it is turned on)" );

static bool HasActiveSoftParticles()
{
	CParticleMgr *pMgr = ParticleMgr();
	if ( !pMgr )
		return false;
	if ( pMgr->GetNumActiveOldParticles() > 0 )
		return true;
	for ( CNewParticleEffect *pEffect = pMgr->FirstNewEffect(); pEffect; pEffect = pEffect->m_pNext )
	{
		if ( pEffect->IsValid() && !pEffect->m_bDormant && !pEffect->GetRemoveFlag() && pEffect->m_nActiveParticles > 0 )
			return true;
	}
	return false;
}

bool DeferredShouldUpdateFullScreenDepth()
{
	if ( !GetDeferredManager() || !GetDeferredManager()->IsDeferredRenderingEnabled() )
		return true;
	if ( r_depthoverlay.GetBool() )
		return true;
	return HasActiveSoftParticles();
}

static void DeferredSoftParticleDepth( const CViewSetup &view )
{
	if ( !r_deferred_soft_particles.GetBool() || CurrentViewID() != VIEW_MAIN )
		return;

	// [1]: the debug variant (r_deferred_soft_particles_debug, shown in color)
	static IMaterial *s_pMatDepthAlpha[2] = { NULL, NULL };
	static ConVarRef r_deferred_soft_particles_debug( "r_deferred_soft_particles_debug" );
	const int iMat = ( r_deferred_soft_particles_debug.IsValid() && r_deferred_soft_particles_debug.GetInt() > 0 ) ? 1 : 0;
#if DEFCFG_DEFERRED_SHADING == 1
	// LIGHTING_GLOBAL writes exact SoftParticleDepth(flProjZ) straight into _rt_hl2rpm_scene.a
	// (EnableAlphaWrites(true); sky cleared to alpha=1.0, downstream passes preserve alpha).
	// Only run the standalone 1920x1080 HL2RPM_DEPTHALPHA pass for debug views or legacy A/B!
	if ( iMat == 0 && !r_depthoverlay.GetBool() && !r_deferred_soft_particles_legacy.GetBool() )
		return;
#endif
	if ( iMat == 0 && !r_depthoverlay.GetBool() && !HasActiveSoftParticles() )
		return;
	if ( !s_pMatDepthAlpha[ iMat ] )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_DEPTHALPHA" );
		pKV->SetInt( "$debugview", iMat );
		s_pMatDepthAlpha[ iMat ] = materials->CreateMaterial( iMat ? "__hl2rpm_depthalpha_dbg" : "__hl2rpm_depthalpha", pKV );
		if ( !s_pMatDepthAlpha[ iMat ] )
			return;
		s_pMatDepthAlpha[ iMat ]->IncrementReferenceCount();
	}
	if ( s_pMatDepthAlpha[ iMat ]->IsErrorMaterial() )
		return;

	ITexture *pDepth = GetDefRT_Depth();
	if ( !pDepth )
		return;

	GPUPROF_SCOPE( "softpart_z" );
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->DrawScreenSpaceRectangle( s_pMatDepthAlpha[ iMat ], view.x, view.y, view.width, view.height,
		view.x, view.y, view.x + view.width - 1, view.y + view.height - 1,
		pDepth->GetActualWidth(), pDepth->GetActualHeight() );
}

static void RestoreSavedMainCommonData()
{
	if ( !s_bMainCommonValid )
		return;
#if DEFCFG_BILATERAL_DEPTH_TEST
	QUEUE_FIRE( CommitCommonData, s_vecMainCommonOrigin, s_vecMainCommonFwd, s_flMainCommonNear, s_flMainCommonFar, s_matMainCommonFrustum, s_matMainCommonWorldToDepthTex );
#else
	QUEUE_FIRE( CommitCommonData, s_vecMainCommonOrigin, s_vecMainCommonFwd, s_flMainCommonNear, s_flMainCommonFar, s_matMainCommonFrustum );
#endif
	const float flUnitScale = 1.0f;
	QUEUE_FIRE( CommitZScale, flUnitScale );
}

// Restores 3D skybox HW Z-buffer from _rt_defProjDepth (MODE 3 clips non-sky3d pixels).
// When bWriteStencil is true, also stamps stencil bit 0x01 on sky3d pixels after a planar sub-view clear.
static void DeferredRestoreSky3dHWDepth( int w, int h, bool bWriteStencil )
{
	if ( !s_bSky3dProjValid || !s_bMainCommonValid || w <= 0 || h <= 0 )
		return;
	static IMaterial *s_pMatRestoreSky3d = NULL;
	if ( !s_pMatRestoreSky3d )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_DEPTHALPHA" );
		pKV->SetInt( "$mode", 3 );
		s_pMatRestoreSky3d = materials->CreateMaterial( "__hl2rpm_restore_sky3d_hwdepth", pKV );
		if ( !s_pMatRestoreSky3d )
			return;
		s_pMatRestoreSky3d->IncrementReferenceCount();
	}
	if ( s_pMatRestoreSky3d->IsErrorMaterial() )
		return;

#if DEFCFG_BILATERAL_DEPTH_TEST
	QUEUE_FIRE( CommitCommonData, s_vecSky3dOrigin, s_vecSky3dFwd, s_flSky3dNear, s_flSky3dFar, s_matMainCommonFrustum, s_matMainCommonWorldToDepthTex );
#else
	QUEUE_FIRE( CommitCommonData, s_vecSky3dOrigin, s_vecSky3dFwd, s_flSky3dNear, s_flSky3dFar, s_matMainCommonFrustum );
#endif
	QUEUE_FIRE( CommitZScale, s_flSky3dScale );

	CMatRenderContextPtr pRC( materials );
	pRC->SetStencilEnable( true );
	pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
	pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
	if ( bWriteStencil )
	{
		pRC->SetStencilPassOperation( STENCILOPERATION_REPLACE );
		pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_ALWAYS );
		pRC->SetStencilReferenceValue( 0x01 );
		pRC->SetStencilTestMask( 0xFF );
		pRC->SetStencilWriteMask( 0x05 );
	}
	else
	{
		pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
		pRC->SetStencilReferenceValue( 0x01 );
		pRC->SetStencilTestMask( 0x05 );
		pRC->SetStencilWriteMask( 0x00 );
	}
	DrawLightPassFullscreen( s_pMatRestoreSky3d, w, h );
	pRC->SetStencilEnable( false );
	pRC.SafeRelease();

	RestoreSavedMainCommonData();
}

static void DeferredResetSky3dHWDepthToFar( int w, int h )
{
	if ( w <= 0 || h <= 0 )
		return;
	CMatRenderContextPtr pRC( materials );
	pRC->SetStencilEnable( true );
	pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
	pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
	pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
	pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
	pRC->SetStencilReferenceValue( 0x01 );
	pRC->SetStencilTestMask( 0x05 );
	pRC->SetStencilWriteMask( 0x00 );
	pRC->ClearBuffersObeyStencil( false, true );
	pRC->SetStencilEnable( false );
}

// HL2RPM (Phase 2): restores the shared HW Z-buffer and stencil bits (0x05 main world, 0x01 sky3d)
// from _rt_defProjDepth ONLY when planar water or reflective glass sub-views ran and may have cleared shared depth/stencil.
static void DeferredRestoreHWDepthFromGBuffer( const CViewSetup &view, bool bRestoreSky3d = false )
{
	static IMaterial *s_pMatRestoreDepthClip = NULL;
	if ( !s_pMatRestoreDepthClip )
	{
		KeyValues *pKV = new KeyValues( "HL2RPM_DEPTHALPHA" );
		pKV->SetInt( "$mode", 1 );
		pKV->SetInt( "$clipsky", 1 );
		s_pMatRestoreDepthClip = materials->CreateMaterial( "__hl2rpm_restore_hwdepth_clipsky", pKV );
		if ( !s_pMatRestoreDepthClip )
			return;
		s_pMatRestoreDepthClip->IncrementReferenceCount();
	}
	if ( s_pMatRestoreDepthClip->IsErrorMaterial() )
		return;

	GPUPROF_SCOPE( "restore_z" );
	{
		CMatRenderContextPtr pRC( materials );
		pRC->ClearBuffers( false, true, true );
		pRC->SetStencilEnable( true );
		pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilPassOperation( STENCILOPERATION_REPLACE );
		pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_ALWAYS );
		pRC->SetStencilReferenceValue( 0x05 );
		pRC->SetStencilTestMask( 0xFF );
		pRC->SetStencilWriteMask( 0x05 );
		DrawLightPassFullscreen( s_pMatRestoreDepthClip, view.width, view.height );
		pRC->SetStencilEnable( false );
	}
	if ( bRestoreSky3d )
	{
		DeferredRestoreSky3dHWDepth( view.width, view.height, true );
		DeferredResetSky3dHWDepthToFar( view.width, view.height );
	}
}

extern bool DeferredReflectionHasPrivateDepth();
static ConVar r_deferred_water_restore_z( "r_deferred_water_restore_z", "0", FCVAR_CHEAT,
	"Debug: reconstruct depth after a dedicated reflection even when the scene was preserved" );
static ConVar r_deferred_water_reuse( "r_deferred_water_reuse", "1", FCVAR_ARCHIVE,
	"Refract the lit main view (0 renders a separate geometry pass, including translucent props)" );

static bool DeferredWaterRefraction( const VisibleFogVolumeInfo_t &fogInfo )
{
	if ( !r_deferred_water_reuse.GetBool() || !s_bHDRSceneActive || building_cubemaps.GetBool() )
		return false;
	ITexture *rt = GetWaterRefractionTexture();
	ITexture *sceneCopy = GetDefRT_SceneCopy();
	if ( !rt || rt->IsError() || !sceneCopy || sceneCopy->IsError() || rt->GetActualWidth() <= 0 || rt->GetActualHeight() <= 0 )
		return false;
	if ( !s_RefractionResolve.IsValid() )
		s_RefractionResolve.Init( "__meridian_water_refraction", new KeyValues( "Meridian_Refraction" ) );
	if ( !s_RefractionResolve.IsValid() || s_RefractionResolve->IsErrorMaterial() )
		return false;
	GPUPROF_SCOPE( "water_resolve" );
	s_RefractionResolve->FindVar( "$planez", NULL )->SetFloatValue( fogInfo.m_flWaterHeight );
	s_RefractionResolve->FindVar( "$inside", NULL )->SetIntValue( fogInfo.m_bEyeInFogVolume ? 1 : 0 );
	CMatRenderContextPtr rc( materials );
	const int w = rt->GetActualWidth();
	const int h = rt->GetActualHeight();
	rc->PushRenderTargetAndViewport( rt, 0, 0, w, h );
	DrawLightPassFullscreen( s_RefractionResolve, w, h );
	rc->PopRenderTargetAndViewport();
	return true;
}

static void DeferredUnderwaterFog( const CViewSetup &view, const VisibleFogVolumeInfo_t &fogInfo )
{
	CPUPROF_SCOPE( "underwater_fog" );
	IMaterial *pFogMaterial = UnderwaterFogMaterial();
	if ( !pFogMaterial || pFogMaterial->IsErrorMaterial() )
		return;

	bool bFound = false;
	IMaterialVar *pSubmerged = pFogMaterial->FindVar( "$submerged", &bFound, false );
	if ( bFound )
		pSubmerged->SetFloatValue( fogInfo.m_flWaterHeight - view.origin.z );
	float extinction[4] = { 1, 1, 1, 1 };
	float glow = 0.0f;
	if ( IMaterial *mat = fogInfo.m_pFogVolumeMaterial )
	{
		IMaterialVar *absorb = mat->FindVar( "$water_absorb", &bFound, false );
		if ( bFound && absorb && absorb->IsDefined() )
		{
			float coeff[4];
			absorb->GetVecValue( coeff, 4 );
			for ( int i = 0; i < 4; ++i )
				if ( coeff[i] > 0.0f )
					extinction[i] = coeff[i];
		}
		IMaterialVar *emit = mat->FindVar( "$water_glow", &bFound, false );
		if ( bFound && emit && emit->IsDefined() )
			glow = emit->GetFloatValue();
	}
	pFogMaterial->FindVar( "$liquidextinction", NULL )->SetVecValue( extinction, 4 );
	pFogMaterial->FindVar( "$liquidglow", NULL )->SetFloatValue( glow );
	render->SetFogVolumeState( fogInfo.m_nVisibleFogVolume, false );
	GPUPROF_SCOPE( "underwater_fog" );
	if ( r_deferred_water_debug.GetBool() )
	{
		static float next = -1.0f;
		if ( gpGlobals->realtime >= next )
		{
			next = gpGlobals->realtime + 1.0f;
			CMatRenderContextPtr rc( materials );
			float start, end, z;
			rc->GetFogDistances( &start, &end, &z );
			Msg( "[water] %s submerged %.2f near %.2f fog %.2f..%.2f\n",
				fogInfo.m_pFogVolumeMaterial ? fogInfo.m_pFogVolumeMaterial->GetName() : "-",
				fogInfo.m_flWaterHeight - view.origin.z, view.zNear, start, end );
		}
	}
	DrawLightPassFullscreen( pFogMaterial, view.width, view.height );
}

static void CopySceneToSceneCopy( const CViewSetup &view )
{
	// Only copy into FP16 _rt_hl2rpm_scenecopy when the active scene target actually matches its format;
	// otherwise use 8-bit _rt_FullFrameFB to avoid illegal D3D9 RGBA8 -> RGBA16F StretchRect calls!
	ITexture *pSceneCopy = ( s_bHDRSceneActive || DeferredRenderScale_IsActive() ) ? GetDefRT_SceneCopy() : NULL;
	if ( !pSceneCopy || pSceneCopy->IsError() )
		pSceneCopy = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET );
	if ( !pSceneCopy || pSceneCopy->IsError() )
		return;

	CMatRenderContextPtr pRenderContext( materials );
	ITexture *pCurRT = pRenderContext->GetRenderTarget();
	if ( pSceneCopy == GetDefRT_SceneCopy() && pCurRT != GetDefRT_Scene() )
	{
		pSceneCopy = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET );
		if ( !pSceneCopy || pSceneCopy->IsError() )
			return;
	}
	Rect_t rect;
	rect.x = view.x;
	rect.y = view.y;
	rect.width = view.width;
	rect.height = view.height;
	pRenderContext->CopyRenderTargetToTextureEx( pSceneCopy, 0, &rect, &rect );
	QUEUE_FIRE( CommitTexture_SceneCopy, pSceneCopy );
}

static bool CopySceneToSceneHalf( const CViewSetup &view, bool bCommitAsSceneCopy )
{
	ITexture *pSceneRT = GetDefRT_Scene();
	ITexture *pSceneHalf = GetDefRT_SceneHalf();
	if ( !pSceneRT || pSceneRT->IsError() || !pSceneHalf || pSceneHalf->IsError() )
		return false;

	CMatRenderContextPtr pRenderContext( materials );
	// Format-match guard: _rt_hl2rpm_scene_half shares fmtScene with _rt_hl2rpm_scene.
	if ( pRenderContext->GetRenderTarget() != pSceneRT )
		return false;

	const int halfW = clamp( view.width >> 1, 1, pSceneHalf->GetActualWidth() );
	const int halfH = clamp( view.height >> 1, 1, pSceneHalf->GetActualHeight() );
	if ( halfW < 2 || halfH < 2 )
		return false;

	Rect_t srcRect = { view.x, view.y, view.width, view.height };
	Rect_t dstRect = { 0, 0, halfW, halfH };
	pRenderContext->CopyRenderTargetToTextureEx( pSceneHalf, 0, &srcRect, &dstRect );
	if ( bCommitAsSceneCopy )
		QUEUE_FIRE( CommitTexture_SceneCopy, pSceneHalf );
	return true;
}

// HL2RPM: the deferred renderer has no working MSAA - the composite reads one lit surface
// per pixel, whatever mat_antialias says. Thin geometry (the ribs of corrugated metal, roof
// trims, railings, wires) became dotted lines that crawled while the player walked (turning
// hides it: the engine's motion blur). FXAA smooths the final frame instead.
extern ConVar r_deferred_aa; // deferred_rt.cpp
static ConVar r_deferred_aa_info( "r_deferred_aa_info", "0", 0,
	"Log the requested and resolved AA modes, actual TAA history and motion storage once a second" );

// Snapshot the main view's resolve for the graphics page. This is also
// correct while the user edits a pending preset or the device has fallen
// back to a spatial mode. VGUI never needs to hold a render target.
static int s_nResolvedAA = -1;
static int s_nAAFrame = -1;
int DeferredAA_GetLastMode( int &historyWidth, int &historyHeight )
{
	historyWidth = historyHeight = 0;
	if ( s_nAAFrame < 0 || gpGlobals->framecount < s_nAAFrame || gpGlobals->framecount - s_nAAFrame > 3 )
		return -1;
	if ( s_nResolvedAA >= 3 )
	{
		ITexture *history = GetDefRT_TAAHist( 0 );
		if ( !history )
			return -1;
		historyWidth = history->GetActualWidth();
		historyHeight = history->GetActualHeight();
	}
	return s_nResolvedAA;
}

static void DrawDeferredFXAA( const CViewSetup &view, bool useFXAA, ITexture *pSourceTex )
{
	// The frame's actual output, not the requested menu mode: TAA and
	// SMAA both fall back to FXAA when their history or targets are absent.
	const ImageFormat fmt = pSourceTex ? pSourceTex->GetImageFormat() : IMAGE_FORMAT_UNKNOWN;
	const bool packed = fmt == IMAGE_FORMAT_RGBA8888 || fmt == IMAGE_FORMAT_BGRA8888;
	const int mode = !useFXAA ? 0 : ( packed ? 2 : 1 );
	if ( !s_FinalAA[mode].IsValid() )
	{
		KeyValues *kv = new KeyValues( "HL2RPM_FXAA" );
		kv->SetInt( "$resolvemode", mode );
		char name[32];
		V_snprintf( name, sizeof( name ), "__hl2rpm_fxaa_%d", mode );
		s_FinalAA[mode].Init( name, kv );
	}
	IMaterial *pMatFXAA = s_FinalAA[mode];
	if ( !pMatFXAA || pMatFXAA->IsErrorMaterial() )
		return;

	CMatRenderContextPtr pRenderContext( materials );

	// Direct RT-to-current-RT path (zero extra backbuffer copy when PostFX writes straight into _rt_FullFrameFB)
	if ( pSourceTex && !pSourceTex->IsError() )
	{
		ITexture *pSavedCopy = pRenderContext->GetFrameBufferCopyTexture( 0 );
		pRenderContext->SetFrameBufferCopyTexture( pSourceTex, 0 );
		pRenderContext->DrawScreenSpaceRectangle( pMatFXAA, view.x, view.y, view.width, view.height,
			0, 0, view.width - 1, view.height - 1,
			pSourceTex->GetActualWidth(), pSourceTex->GetActualHeight() );
		pRenderContext->SetFrameBufferCopyTexture( pSavedCopy, 0 );
		return;
	}

	// Post-tonemap FXAA + CAS runs on the sRGB backbuffer -> always copy to _rt_FullFrameFB (matching backbuffer format & size).
	ITexture *pFrame = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET );
	if ( !pFrame || pFrame->IsError() )
		return;

	Rect_t rect;
	rect.x = view.x;
	rect.y = view.y;
	rect.width = view.width;
	rect.height = view.height;
	pRenderContext->CopyRenderTargetToTextureEx( pFrame, 0, &rect, &rect );
	// (the shader binds "the frame buffer copy": make it this copy - whatever refracted last
	// (a weapon, a particle) may have left the slot pointing at _rt_PowerOfTwoFB)
	pRenderContext->SetFrameBufferCopyTexture( pFrame, 0 );
	pRenderContext->DrawScreenSpaceRectangle( pMatFXAA, view.x, view.y, view.width, view.height,
		view.x, view.y, view.x + view.width - 1, view.y + view.height - 1,
		pFrame->GetActualWidth(), pFrame->GetActualHeight() );
}

void CDeferredViewRender::DrawWorldComposite( const CViewSetup &view, int nClearFlags, bool bDrawSkybox )
{
	// HL2RPM: the water views were compiled out (#if 0): the reflection and refraction
	// textures were never drawn and every expensive water was a flat, unlit fog color
	if ( r_deferred_water_views.GetBool() )
	{
	MDLCACHE_CRITICAL_SECTION();

	VisibleFogVolumeInfo_t fogVolumeInfo;

	render->GetVisibleFogVolume( view.origin, &fogVolumeInfo );

	WaterRenderInfo_t info;
	DetermineWaterRenderInfo( fogVolumeInfo, info );

	// HL2RPM: the engine picks one water - the one closest to the eye - and draws the
	// reflection / refraction targets that *its* material asks for. Different waters in sight
	// lost theirs as soon as another one was closer: walking away from a reflective pool toward
	// a refract-only one (test_deferred), or past the $forcecheap part of the demo_map canal,
	// the targets stopped updating and the other waters' shader looked switched off. Whenever a
	// water is in sight, draw both (at the height of the picked one).
	// (only the targets some water of the map can use: demo_map's waters - a refract-only one
	// and a $forcecheap one - would pay for a reflection view nobody reads)
	if ( r_deferred_water_all_targets.GetBool() && fogVolumeInfo.m_nVisibleFogVolume != -1 && fogVolumeInfo.m_pFogVolumeMaterial
		&& info.m_bDrawWaterSurface && engine->GetDXSupportLevel() >= 90 )
	{
		bool bAnyReflect, bAnyRefract;
		GetMapWaterTargets( bAnyReflect, bAnyRefract );
		info.m_bReflect = info.m_bReflect || bAnyReflect;
		info.m_bRefract = info.m_bRefract || bAnyRefract;
		if ( info.m_bRefract )
			info.m_bOpaqueWater = false;
		info.m_bCheapWater = !info.m_bReflect && !info.m_bRefract;
	}

	if ( r_deferred_water_debug.GetBool() )
	{
		static float s_flNextPrint = 0.0f;
		if ( gpGlobals->realtime >= s_flNextPrint )
		{
			s_flNextPrint = gpGlobals->realtime + 1.0f;
			Msg( "[water] eye %.0f %.0f %.0f: fog volume %d (leaf %d) eye in %d, dist %.0f, height %.1f, cheap %d draw %d refract %d reflect %d, %s\n",
				view.origin.x, view.origin.y, view.origin.z, fogVolumeInfo.m_nVisibleFogVolume, fogVolumeInfo.m_nVisibleFogVolumeLeaf,
				fogVolumeInfo.m_bEyeInFogVolume ? 1 : 0, fogVolumeInfo.m_flDistanceToWater, fogVolumeInfo.m_flWaterHeight,
				info.m_bCheapWater ? 1 : 0, info.m_bDrawWaterSurface ? 1 : 0, info.m_bRefract ? 1 : 0, info.m_bReflect ? 1 : 0,
				fogVolumeInfo.m_pFogVolumeMaterial ? fogVolumeInfo.m_pFogVolumeMaterial->GetName() : "-" );
			// its own color as the shaders get it now (it follows the time of day) and its fog range
			if ( fogVolumeInfo.m_pFogVolumeMaterial )
			{
				float flFog[3] = { 0, 0, 0 };
				bool bFound = false;
				IMaterialVar *pVar = fogVolumeInfo.m_pFogVolumeMaterial->FindVar( "$fogcolor", &bFound, false );
				if ( bFound && pVar )
					pVar->GetVecValue( flFog, 3 );
				IMaterialVar *pStart = fogVolumeInfo.m_pFogVolumeMaterial->FindVar( "$fogstart", &bFound, false );
				const float flStart = ( bFound && pStart ) ? pStart->GetFloatValue() : 0.0f;
				IMaterialVar *pEnd = fogVolumeInfo.m_pFogVolumeMaterial->FindVar( "$fogend", &bFound, false );
				const float flEnd = ( bFound && pEnd ) ? pEnd->GetFloatValue() : 0.0f;
				Msg( "[water]   $fogcolor now %.0f %.0f %.0f, fog %.0f..%.0f, world light %.3f of the daylight\n",
					flFog[0] * 255.0f, flFog[1] * 255.0f, flFog[2] * 255.0f, flStart, flEnd,
					GetWeatherSystem()->IsActive() ? GetWeatherSystem()->GetEnvLightScale() : 1.0f );
			}
		}
	}

	// HL2RPM: mirrors and reflective windows (func_reflective_glass, its own render
	// targets with Mapbase) - must run for expensive water views too, not only cheap water.
	if ( r_deferred_glass_views.GetBool() )
	{
		cplane_t glassPlane;
		Frustum_t frustum;
		GeneratePerspectiveFrustum( view.origin, view.angles, view.zNear, view.zFar, view.fov, view.m_flAspectRatio, frustum );

		ITexture *pTargets[2] = { NULL, NULL };
		C_BaseEntity *pGlass = NextReflectiveGlass( NULL, view, glassPlane, frustum, pTargets );
		while ( pGlass != NULL )
		{
			if ( pTargets[0] )
			{
				CRefPtr<CGlassViewDeferred> pReflectionView = new CGlassViewDeferred( this, true );
				pReflectionView->Setup( view, bDrawSkybox, glassPlane, pTargets[0] );
				AddViewToScene( pReflectionView );
			}
			if ( pTargets[1] )
			{
				CRefPtr<CGlassViewDeferred> pRefractionView = new CGlassViewDeferred( this, false );
				pRefractionView->Setup( view, bDrawSkybox, glassPlane, pTargets[1] );
				AddViewToScene( pRefractionView );
			}
			pGlass = NextReflectiveGlass( pGlass, view, glassPlane, frustum, pTargets );
		}
	}

	if ( info.m_bCheapWater )
	{
		// (the eye can be under cheap water as well)
		if ( fogVolumeInfo.m_bEyeInFogVolume )
			SetUnderwaterOverlay( this, fogVolumeInfo.m_pFogVolumeMaterial );

		CRefPtr<CSimpleWorldViewDeferred> pNoWaterView = new CSimpleWorldViewDeferred( this );
		pNoWaterView->Setup( view, nClearFlags, bDrawSkybox, fogVolumeInfo, info );
		AddViewToScene( pNoWaterView );
		return;
	}

	// Blat out the visible fog leaf if we're not going to use it
	static ConVarRef r_ForceWaterLeaf( "r_ForceWaterLeaf" );
	if ( !r_ForceWaterLeaf.IsValid() || !r_ForceWaterLeaf.GetBool() )
	{
		fogVolumeInfo.m_nVisibleFogVolumeLeaf = -1;
	}

	// We can see water of some sort
	if ( !fogVolumeInfo.m_bEyeInFogVolume )
	{
		CRefPtr<CAboveWaterViewDeferred> pAboveWaterView = new CAboveWaterViewDeferred( this );
		pAboveWaterView->Setup( view, bDrawSkybox, fogVolumeInfo, info );
		AddViewToScene( pAboveWaterView );
	}
	else
	{
		CRefPtr<CUnderWaterViewDeferred> pUnderWaterView = new CUnderWaterViewDeferred( this );
		pUnderWaterView->Setup( view, bDrawSkybox, fogVolumeInfo, info );
		AddViewToScene( pUnderWaterView );
	}
	return;
	}

	MDLCACHE_CRITICAL_SECTION();
	VisibleFogVolumeInfo_t fogVolumeInfo;
	render->GetVisibleFogVolume( view.origin, &fogVolumeInfo );

	WaterRenderInfo_t info;
	DetermineWaterRenderInfo( fogVolumeInfo, info );

	if ( fogVolumeInfo.m_bEyeInFogVolume )
		SetUnderwaterOverlay( this, fogVolumeInfo.m_pFogVolumeMaterial );

	CRefPtr<CSimpleWorldViewDeferred> pNoWaterView = new CSimpleWorldViewDeferred( this );
	pNoWaterView->Setup( view, nClearFlags, bDrawSkybox, fogVolumeInfo, info );
	AddViewToScene( pNoWaterView );
}

bool CDeferredViewRender::ViewDrawForwardDeferred( const CViewSetup &view, bool bDrew3dSkybox, SkyboxVisibility_t nSkyboxVisible,
	view_id_t viewID, bool bDrawViewModel, bool combinedIBL, const DeferredPuddleRequest &puddle )
{
	g_viewscene_refractUpdateFrame = gpGlobals->framecount - 1;
	m_BaseDrawFlags = 0;

	SetupCurrentView( view.origin, view.angles, viewID );
	IGameSystem::PreRenderAllSystems();

	if ( m_bMainViewVisDirty )
	{
		unsigned int visFlags;
		SetupVis( view, visFlags, NULL );
		m_bMainViewVisDirty = false;
	}

	ParticleMgr()->IncrementFrameCode();

	MDLCACHE_CRITICAL_SECTION();

	VisibleFogVolumeInfo_t fogVolumeInfo;
	render->GetVisibleFogVolume( view.origin, &fogVolumeInfo );

	WaterRenderInfo_t waterInfo;
	DetermineWaterRenderInfo( fogVolumeInfo, waterInfo );

	if ( viewID == VIEW_MAIN && r_deferred_water_debug.GetBool() )
	{
		static float nextFog = 0.0f;
		if ( nextFog <= gpGlobals->realtime || nextFog > gpGlobals->realtime + 1.0f )
		{
			nextFog = gpGlobals->realtime + 0.67f;
			DeferredMapFog_t fog;
			ReadDeferredMapFog( fog );
			C_BasePlayer *pl = C_BasePlayer::GetLocalPlayer();
			float start = 0, end = 0, cap = 0;
			const bool weather = WeatherRender_GetForwardFog( start, end, cap );
			Msg( "[FogView] at %.0f %.0f %.0f contents %x pl %d leaf %d eye %d fog %.0f %.0f rgb %.4f %.4f %.4f cap %.2f weather %d %.0f %.0f usesMap %d\n",
				view.origin.x, view.origin.y, view.origin.z, enginetrace->GetPointContents( view.origin ), pl ? (int)pl->GetWaterLevel() : -1,
				fogVolumeInfo.m_nVisibleFogVolume, fogVolumeInfo.m_bEyeInFogVolume ? 1 : 0,
				fog.spans[1] > 0 ? fog.spans[0] / fog.spans[1] : 0.0f, fog.spans[1] > 0 ? ( fog.spans[0] + 1 ) / fog.spans[1] : 0.0f,
				fog.color[0], fog.color[1], fog.color[2], fog.color[3], weather ? 1 : 0, start, end, WeatherRender_UsesMapFog() ? 1 : 0 );
		}
	}

	if ( r_deferred_water_views.GetBool() && r_deferred_water_all_targets.GetBool()
		&& fogVolumeInfo.m_nVisibleFogVolume != -1 && fogVolumeInfo.m_pFogVolumeMaterial
		&& waterInfo.m_bDrawWaterSurface && engine->GetDXSupportLevel() >= 90 )
	{
		bool bAnyReflect, bAnyRefract;
		GetMapWaterTargets( bAnyReflect, bAnyRefract );
		waterInfo.m_bReflect = waterInfo.m_bReflect || bAnyReflect;
		waterInfo.m_bRefract = waterInfo.m_bRefract || bAnyRefract;
		if ( waterInfo.m_bRefract )
			waterInfo.m_bOpaqueWater = false;
		waterInfo.m_bCheapWater = !waterInfo.m_bReflect && !waterInfo.m_bRefract;
	}

	if ( fogVolumeInfo.m_bEyeInFogVolume )
		SetUnderwaterOverlay( this, fogVolumeInfo.m_pFogVolumeMaterial );

	// Lazy helper: pack active point/spot lights once per frame if any planar reflection view runs
	bool bReflectLightsCommitted = false;
	auto EnsureReflectLightsCommitted = [&]()
	{
		if ( bReflectLightsCommitted || !GetLightingManager() )
			return;
		bReflectLightsCommitted = true;
		Vector vecFwd;
		AngleVectors( view.angles, &vecFwd );
		reflectLightsData_t reflLights;
		GetLightingManager()->FillReflectLights( view.origin, vecFwd, reflLights );
		ITexture *table = GetDefRT_ReflectTable();
		if ( reflLights.iCount && table && !table->IsError() && table->GetActualWidth() == 16 && table->GetActualHeight() == 4 )
		{
			if ( !s_ReflectTable.IsValid() )
				s_ReflectTable.Init( "__hl2rpm_reflect_table", new KeyValues( "Meridian_Reflect_Table" ) );
			if ( s_ReflectTable.IsValid() && !s_ReflectTable->IsErrorMaterial() )
				reflLights.table = table;
		}
		QUEUE_FIRE( CommitReflectLights, reflLights );
		if ( reflLights.table )
		{
			GPUPROF_SCOPE( "reflect_table" );
			CMatRenderContextPtr rc( materials );
			rc->PushRenderTargetAndViewport( table, 0, 0, 16, 4 );
			DrawLightPassFullscreen( s_ReflectTable, 16, 4 );
			rc->PopRenderTargetAndViewport();
		}
	};

	bool bCopiedPostOpaqueScene = false;
	// 1) Post-opaque screen-space passes on lit _rt_hl2rpm_scene (HW Z-buffer intact from G-Buffer!)
	static Vector s_vecEnvProbeOrigin = vec3_origin;
	{
		GPUPROF_SCOPE( "postopaque" );
		CPUPROF_SCOPE( "postopaque" );

		// HL2RPM: Half-Res Linear HDR Planar Wet/Puddle Reflection pass (active from the first seconds of rain!)
		// Copy lit opaque scene -> _rt_hl2rpm_scenecopy and commit active point/spot lights first so
		// composite_ps30 REFLECTVIEW keeps full deferred lighting even on walls that scroll off-screen!
		// A combined view has no SSGI, SSR or planar reflection consumers.
		// Request a fresh copy if another subview still needs it.
		static ConVarRef r_deferred_gi_debug_ref( "r_deferred_gi_debug" );
		bool bSceneCopyFresh = ( !combinedIBL && viewID == VIEW_MAIN && !building_cubemaps.GetBool()
			&& ( !r_deferred_gi_debug_ref.IsValid() || r_deferred_gi_debug_ref.GetInt() == 0 ) );

		bool bStep1SubViewRan = false;
		ITexture *pPuddleReflRT = GetDefRT_PuddleRefl();
		const bool havePlane = !fogVolumeInfo.m_bEyeInFogVolume && puddle.weight > 0.0f;
		const bool preparePuddle = !fogVolumeInfo.m_bEyeInFogVolume && puddle.prepare;
		const float flPuddlePlaneZ = havePlane ? puddle.z : view.origin.z - 64.0f;
		// Reprojection is exact for a rotation around a stationary eye.
		// Reuse *both* the target and its original world-to-texture matrix.
		// Update animated objects every other frame at minimum.
		static VMatrix matPuddle;
		static Vector cachedEye = vec3_origin;
		static QAngle cachedAngles = vec3_angle;
		static int cachedFrame = -1, cachedEpoch = -1;
		static float cachedZ = 0, cachedFov = 0, cachedFlash = 0;
		const float flash = havePlane ? GetWeatherSystem()->GetLightningFlashLight() : 0.0f;
		const bool reuse = havePlane && r_weather_puddle_reuse.GetBool() &&
			cachedEpoch == s_iWaterTargetsEpoch && cachedFrame == gpGlobals->framecount - 1 &&
			gpGlobals->absoluteframetime < 0.033f && cachedZ == flPuddlePlaneZ && cachedFov == view.fov &&
			view.origin.DistToSqr( cachedEye ) < Square( 0.1f ) && fabsf( flash - cachedFlash ) < 0.005f &&
			fabsf( AngleDiff( view.angles.y, cachedAngles.y ) ) < 1.5f &&
			fabsf( AngleDiff( view.angles.x, cachedAngles.x ) ) < 1.5f &&
			fabsf( AngleDiff( view.angles.z, cachedAngles.z ) ) < 1.5f;
		if ( ( havePlane || preparePuddle ) && !reuse )
		{
			s_iPreparedPuddle = s_iWaterTargetsEpoch;
			if ( !bSceneCopyFresh )
			{
				CopySceneToSceneCopy( view );
				bSceneCopyFresh = true;
			}
			EnsureReflectLightsCommitted();
			const int iViewLeaf = enginetrace->GetLeafContainingPoint( view.origin );
			CRefPtr<CPuddleReflViewDeferred> pPuddleView = new CPuddleReflViewDeferred( this );
			pPuddleView->Setup( view, flPuddlePlaneZ, iViewLeaf, pPuddleReflRT );
			AddViewToScene( pPuddleView );
			bStep1SubViewRan = true;

			matPuddle = pPuddleView->GetWorldToTex();
			cachedFrame = havePlane ? gpGlobals->framecount : -1;
			cachedEpoch = s_iWaterTargetsEpoch;
			cachedEye = view.origin;
			cachedAngles = view.angles;
			cachedZ = flPuddlePlaneZ;
			cachedFov = view.fov;
			cachedFlash = flash;
		}
		if ( havePlane || preparePuddle )
		{
			const Vector4D vecPlane( flPuddlePlaneZ, havePlane ? puddle.weight : 0.0f,
				1.0f / Max( pPuddleReflRT->GetActualWidth(), 1 ),
				1.0f / Max( pPuddleReflRT->GetActualHeight(), 1 ) );
			// Warm up the matching resolve permutation too. A weight of zero
			// prevents a dummy plane from affecting either SSR or the image.
			QUEUE_FIRE( CommitPuddlePlanarData, pPuddleReflRT, matPuddle, vecPlane );
		}
		else
		{
			ITexture *pNoRefl = NULL;
			VMatrix matIdentity;
			matIdentity.Identity();
			const Vector4D vecInvalid( 0.0f, 0.0f, 0.0f, 0.0f );
			QUEUE_FIRE( CommitPuddlePlanarData, pNoRefl, matIdentity, vecInvalid );
		}

		// HL2RPM: Real-time 360° Dynamic Camera Environment Probe (zero env_cubemap needed!)
		// Captures faces + GGX prefilter RIGHT BEFORE DeferredRenderIBLSSR so walls, entities, and viewmodels
		// get smooth, 0-frame-lag real-time reflections every frame (default: all 6 faces per frame).
		static bool s_bEnvProbeInit = false;
		static int s_iEnvProbeLastW = 0;
		static int s_iEnvProbeLastH = 0;
		static char s_szEnvProbeMap[128] = "";
		static Vector s_vecProbeLastCamPos( 0, 0, 0 );
		static int s_iProbeLastFrame = -100;
		ITexture *pEnvFaceRT = GetDefRT_EnvFace();
		ITexture *pEnvFacesRT = GetDefRT_EnvFaces();
		ITexture *pEnvIBLSrcRT = GetDefRT_EnvIBLSrc();
		ITexture *pEnvIBLRT = GetDefRT_EnvIBL();
		const bool bEnvProbeCapable = ( viewID == VIEW_MAIN && !fogVolumeInfo.m_bEyeInFogVolume
			&& r_deferred_env_probe.GetBool()
			&& pEnvFaceRT && !pEnvFaceRT->IsError()
			&& pEnvFacesRT && !pEnvFacesRT->IsError()
			&& pEnvIBLSrcRT && !pEnvIBLSrcRT->IsError()
			&& pEnvIBLRT && !pEnvIBLRT->IsError() );
		if ( bEnvProbeCapable )
		{
			const char *pszCurMap = engine->GetLevelName();
			if ( !pszCurMap )
				pszCurMap = "";
			const bool bMapChanged = ( Q_stricmp( s_szEnvProbeMap, pszCurMap ) != 0 );
			const bool bResChanged = ( view.width != s_iEnvProbeLastW || view.height != s_iEnvProbeLastH );
			const bool bTeleported = !s_bEnvProbeInit || bResChanged
				|| ( ( view.origin - s_vecEnvProbeOrigin ).LengthSqr() > ( 512.0f * 512.0f ) );

			int nFacesToRender = 0;
			if ( bMapChanged || bTeleported )
			{
				Q_strncpy( s_szEnvProbeMap, pszCurMap, sizeof( s_szEnvProbeMap ) );
				s_iEnvProbeLastW = view.width;
				s_iEnvProbeLastH = view.height;
				if ( s_bEnvProbeInit && !bMapChanged && !bResChanged && r_deferred_env_probe_teleport_defer.GetInt() > 0 )
				{
					s_iProbeStepFace = 0;
					s_iProbeInitRemaining = 6;
					s_iProbeDeferFrames = r_deferred_env_probe_teleport_defer.GetInt();
					s_vecEnvProbeOrigin = view.origin;
				}
				else
				{
					s_iProbeStepFace = 0;
					s_iProbeInitRemaining = 0;
					s_iProbeDeferFrames = 0;
					nFacesToRender = 6;
				}
			}
			else if ( s_iProbeDeferFrames > 0 )
			{
				s_iProbeDeferFrames--;
			}
			else
			{
				const int iFramesSinceProbe = gpGlobals->framecount - s_iProbeLastFrame;
				const bool bCamMoved = ( ( view.origin - s_vecProbeLastCamPos ).LengthSqr() > ( 4.0f * 4.0f ) );
				const int iInterval = bCamMoved ? r_deferred_env_probe_interval_move.GetInt() : r_deferred_env_probe_interval_steady.GetInt();
				if ( s_iProbeInitRemaining > 0 || iFramesSinceProbe >= iInterval )
				{
					nFacesToRender = clamp( r_deferred_env_probe_faces_per_frame.GetInt(), 1, 6 );
					if ( s_iProbeInitRemaining > 0 )
						nFacesToRender = Max( nFacesToRender, s_iProbeInitRemaining );
				}
			}

			if ( nFacesToRender > 0 )
			{
				if ( !bSceneCopyFresh )
				{
					CopySceneToSceneCopy( view );
					bSceneCopyFresh = true;
				}
				EnsureReflectLightsCommitted();
				const int iProbeLeaf = enginetrace->GetLeafContainingPoint( view.origin );
				for ( int iFaceStep = 0; iFaceStep < nFacesToRender; iFaceStep++ )
				{
					CRefPtr<CEnvProbeViewDeferred> pProbeView = new CEnvProbeViewDeferred( this );
					pProbeView->Setup( view, s_iProbeStepFace, iProbeLeaf, pEnvFaceRT, pEnvFacesRT );
					AddViewToScene( pProbeView );
					s_iProbeStepFace = ( s_iProbeStepFace + 1 ) % 6;
					if ( s_iProbeInitRemaining > 0 )
						s_iProbeInitRemaining--;
				}
				DeferredUpdateEnvProbeIBL();
				s_bEnvProbeInit = true;
				s_vecEnvProbeOrigin = view.origin;
				s_vecProbeLastCamPos = view.origin;
				s_iProbeLastFrame = gpGlobals->framecount;
				bStep1SubViewRan = true;
			}

			const bool bProbeValid = s_bEnvProbeInit;
			QUEUE_FIRE( CommitTexture_EnvProbe, pEnvFacesRT, pEnvIBLSrcRT, pEnvIBLRT, bProbeValid );
		}
		else if ( viewID == VIEW_MAIN )
		{
			const bool bProbeValid = false;
			QUEUE_FIRE( CommitTexture_EnvProbe, pEnvFacesRT, pEnvIBLSrcRT, pEnvIBLRT, bProbeValid );
		}

		// Restore main-camera PVS/vis if any Step-1 reflection sub-view ran.
		// Both _rt_hl2rpm_puddle_refl and _rt_hl2rpm_env_face own MATERIAL_RT_DEPTH_SEPARATE surfaces,
		// so the main shared HW Z-buffer & stencil remain untouched (saves ~0.46 ms restore_z in rain!).
		// Planar water/glass sub-views below still call DeferredRestoreHWDepthFromGBuffer when bSubViewsRan.
		if ( bStep1SubViewRan )
		{
			unsigned int visFlags;
			SetupVis( view, visFlags, NULL );
			m_bMainViewVisDirty = false;
		}

		// HL2RPM (Phase 3): Unified Specular IBL + Local Cubemap + Planar Wet/Puddle + 2-Tier Depth-Pyramid SSR.
		// When !m_bEyeInFogVolume and not in weather debug view, fuse height fog & aerial perspective into Pass 2!
		const bool bUseHalfForSSR = ( viewID == VIEW_MAIN && s_bSceneHalfFresh && r_deferred_scene_half.GetBool() );
		const bool bFuseFog = ( viewID == VIEW_MAIN && !fogVolumeInfo.m_bEyeInFogVolume
			&& r_weather_fog_fused.GetBool() && WeatherRender_CanFusePostOpaque() );
		if ( !combinedIBL )
			DeferredRenderIBLSSR( view, bFuseFog, bUseHalfForSSR );
		if ( !fogVolumeInfo.m_bEyeInFogVolume )
		{
			if ( !bFuseFog )
				WeatherRender_PostOpaque( view );
		}
		else
		{
			// Refracted walls above the surface must keep their unfogged radiance.
			// The underside water shader applies absorption over eye -> surface.
			// Copying after underwater fog charged the entire distance to the wall
			// as submerged, then charged the eye -> surface segment a second time.
			if ( s_bHDRSceneActive || waterInfo.m_bRefract || waterInfo.m_bReflect )
			{
				CopySceneToSceneCopy( view );
				bCopiedPostOpaqueScene = true;
			}
			DeferredUnderwaterFog( view, fogVolumeInfo );
		}
		DeferredSoftParticleDepth( view );
		DeferredWorldMesh_DebugDraw();
	}

	// Prepare main forward view (draws true main-view ropes, water surfaces, mirrors, glass, and particles)
	CRefPtr<CMainForwardViewDeferred> pForwardView = new CMainForwardViewDeferred( this );
	pForwardView->Setup( view, fogVolumeInfo, waterInfo );

	// 4) Planar Glass & Water sub-views (render into their own 8-bit RTs via composite_ps30).
	// Only re-copy 16.6 MB FP16 _rt_hl2rpm_scene -> _rt_hl2rpm_scenecopy when water or planar reflective glass
	// actually exists in the view (PerformLighting already copied the lit opaque scene into _rt_hl2rpm_scenecopy!).
	if ( !bCopiedPostOpaqueScene && ( waterInfo.m_bRefract || waterInfo.m_bReflect ) )
	{
		CopySceneToSceneCopy( view );
		bCopiedPostOpaqueScene = true;
	}

	bool bSubViewsRan = false;
	static ConVarRef r_skybox( "r_skybox" );
	const bool bSubViewSkybox = ( !r_skybox.IsValid() || r_skybox.GetBool() ) && ( nSkyboxVisible != SKYBOX_NOT_VISIBLE );

	if ( r_deferred_water_views.GetBool() && r_deferred_glass_views.GetBool() )
	{
		cplane_t glassPlane;
		Frustum_t frustum;
		GeneratePerspectiveFrustum( view.origin, view.angles, view.zNear, view.zFar, view.fov, view.m_flAspectRatio, frustum );

		ITexture *pTargets[2] = { NULL, NULL };
		C_BaseEntity *pGlass = NextReflectiveGlass( NULL, view, glassPlane, frustum, pTargets );
		if ( pGlass != NULL && !bCopiedPostOpaqueScene )
		{
			CopySceneToSceneCopy( view );
			bCopiedPostOpaqueScene = true;
		}
		while ( pGlass != NULL )
		{
			if ( pTargets[0] )
			{
				EnsureReflectLightsCommitted();
				CRefPtr<CGlassViewDeferred> pReflectionView = new CGlassViewDeferred( this, true );
				pReflectionView->Setup( view, bSubViewSkybox, glassPlane, pTargets[0] );
				AddViewToScene( pReflectionView );
				bSubViewsRan = true;
			}
			if ( pTargets[1] )
			{
				EnsureReflectLightsCommitted();
				CRefPtr<CGlassViewDeferred> pRefractionView = new CGlassViewDeferred( this, false );
				pRefractionView->Setup( view, bSubViewSkybox, glassPlane, pTargets[1] );
				AddViewToScene( pRefractionView );
				bSubViewsRan = true;
			}
			pGlass = NextReflectiveGlass( pGlass, view, glassPlane, frustum, pTargets );
		}
	}

	// Glass still uses the shared depth target. Refraction only touches
	// color in the main-scene path, and reflection has its own depth.
	bool bRestoreDepth = bSubViewsRan;
	if ( r_deferred_water_views.GetBool() && !waterInfo.m_bCheapWater )
	{
		VisibleFogVolumeInfo_t waterFogInfo = fogVolumeInfo;
		static ConVarRef r_ForceWaterLeaf( "r_ForceWaterLeaf" );
		if ( !r_ForceWaterLeaf.IsValid() || !r_ForceWaterLeaf.GetBool() )
			waterFogInfo.m_nVisibleFogVolumeLeaf = -1;

		// This pass writes only the refraction texture, no depth or PVS changes.
		WaterRenderInfo_t subview = waterInfo;
		if ( subview.m_bRefract && viewID == VIEW_MAIN && DeferredWaterRefraction( waterFogInfo ) )
			subview.m_bRefract = false;
		bRestoreDepth |= subview.m_bRefract || ( subview.m_bReflect &&
			( !DeferredReflectionHasPrivateDepth() || r_deferred_water_restore_z.GetBool() ) );
		if ( !waterFogInfo.m_bEyeInFogVolume && ( subview.m_bRefract || subview.m_bReflect ) )
		{
			EnsureReflectLightsCommitted();
			CRefPtr<CAboveWaterViewDeferred> pAboveWaterView = new CAboveWaterViewDeferred( this );
			pAboveWaterView->Setup( view, bSubViewSkybox, waterFogInfo, subview );
			pAboveWaterView->DrawWaterSubViewsOnly( bSubViewsRan );
		}
		else if ( subview.m_bRefract )
		{
			EnsureReflectLightsCommitted();
			CRefPtr<CUnderWaterViewDeferred> pUnderWaterView = new CUnderWaterViewDeferred( this );
			pUnderWaterView->Setup( view, bSubViewSkybox, waterFogInfo, subview );
			pUnderWaterView->DrawWaterSubViewsOnly( bSubViewsRan );
		}
	}

	// Always restore PVS. Restore HW depth only after writes to the shared surface.
	if ( bSubViewsRan )
	{
		unsigned int visFlags;
		SetupVis( view, visFlags, NULL );
		m_bMainViewVisDirty = false;
		if ( bRestoreDepth )
			DeferredRestoreHWDepthFromGBuffer( view, bDrew3dSkybox );
	}

	// 5) 3D Skybox beacons & translucents (restore sky3d HW Z strictly on (stencil & 0x05) == 0x01,
	//    occlude behind main world via (stencil & 0x04) == 0, then reset sky3d HW Z to 1.0 before forward_only)
	if ( bDrew3dSkybox )
	{
		GPUPROF_SCOPE( "sky3d_fwd" );
		CPUPROF_SCOPE( "sky3d_fwd" );
		const bool bRestoreSkyZ = r_deferred_sky3d_restore_depth.GetBool() && !building_cubemaps.GetBool() && s_bSky3dProjValid;
		if ( bRestoreSkyZ )
			DeferredRestoreSky3dHWDepth( view.width, view.height, false );
		DrawSkyboxComposite( view, bDrew3dSkybox );
		if ( bRestoreSkyZ )
			DeferredResetSky3dHWDepthToFar( view.width, view.height );
		unsigned int visFlags;
		SetupVis( view, visFlags, NULL );
		m_bMainViewVisDirty = false;
	}

	// Ensure main-view engine vis is restored even on maps without planar sub-views or a 3D skybox
	// (e.g. canyon_loop when rain occlusion, CSM fallback, or local lamp shadow views dirtied vis).
	if ( m_bMainViewVisDirty )
	{
		unsigned int visFlags;
		SetupVis( view, visFlags, NULL );
		m_bMainViewVisDirty = false;
	}

	// 6) Main view Forward-Only pass (water surface, mirrors, UnlitGeneric lights/screens, DEFERRED_GLASS,
	//    $deferredtranslucent models, particles; all opaque DEFERRED_* shaders skip via Draw(false)!)
	AddViewToScene( pForwardView );

	// 7) Translucent & effect ViewModels (opaque weapon already lit in _rt_hl2rpm_scene!)
	{
		GPUPROF_SCOPE( "viewmodel" );
		CPUPROF_SCOPE( "viewmodel" );
		DrawViewModels( view, bDrawViewModel, false );
	}
	return fogVolumeInfo.m_bEyeInFogVolume;
}

void CDeferredViewRender::PerformLighting( const CViewSetup &view, bool bDrew3dSkybox, SkyboxVisibility_t nSkyboxVisible, const deferredLocalProbe_t &probe )
{
	const bool combinedIBL = probe.combinedIBL;
	bool bResetLightAccum = false;
	const bool bRadiosityEnabled = DEFCFG_ENABLE_RADIOSITY != 0 && r_deferred_radiosity.GetBool() && AreRadiosityRTsAvailable();
	bool bDrawDebugShadow = false;
	bool bGlobalSunShadowLit = false;

	if ( bRadiosityEnabled )
		BeginRadiosity( view );

	if ( GetGlobalLight() != NULL )
	{
		struct defData_setGlobalLightState
		{
		public:
			lightData_Global_t state;

			static void Fire( defData_setGlobalLightState d )
			{
				GetDeferredExt()->CommitLightData_Global( d.state );
			};
		};

		lightData_Global_t lightDataState = GetActiveGlobalLightState();

		if ( !GetLightingEditor()->IsEditorLightingActive() &&
			r_deferred_light_global_override.GetBool() )
		{
			lightDataState.bShadow = r_deferred_light_global_override_shadow.GetBool();
			UTIL_StringToVector( lightDataState.diff.AsVector3D().Base(), r_deferred_light_global_override_diffuse.GetString() );
			UTIL_StringToVector( lightDataState.ambh.AsVector3D().Base(), r_deferred_light_global_override_ambient_high.GetString() );
			UTIL_StringToVector( lightDataState.ambl.AsVector3D().Base(), r_deferred_light_global_override_ambient_low.GetString() );

			lightDataState.bEnabled = true;
		}

		Vector diffuseBeam = CloudDiffusedBeam( lightDataState );
		if ( r_deferred_light_global_smooth.GetBool() )
		{
			static lightData_Global_t s_smoothed;
			static Vector s_smoothedBeam( 0, 0, 0 );

			const float dt = gpGlobals ? Max( 0.0f, gpGlobals->frametime ) : 0.0f;
			const float tau = Max( 0.001f, r_deferred_light_global_smooth_tau.GetFloat() );
			const float a = 1.0f - expf( -dt / tau );

			if ( !s_bGlobalLightSmoothed )
			{
				s_smoothed = lightDataState;
				s_smoothedBeam = diffuseBeam;
				s_bGlobalLightSmoothed = true;
			}
			else
			{
				s_smoothedBeam = s_smoothedBeam * ( 1.0f - a ) + diffuseBeam * a;
				s_smoothed.bEnabled = lightDataState.bEnabled;
				s_smoothed.bShadow = lightDataState.bShadow;
				s_smoothed.flFadeTime = lightDataState.flFadeTime;
				s_smoothed.flShadowBlend = lightDataState.flShadowBlend;

				Vector curDir = lightDataState.vecLight.AsVector3D();
				Vector prevDir = s_smoothed.vecLight.AsVector3D();
				Vector newDir = prevDir * ( 1.0f - a ) + curDir * a;
				const float len = newDir.Length();
				if ( len > 0.0001f )
					newDir /= len;
				else
					newDir.Init( 0, 0, 1 );
				s_smoothed.vecLight.Init( newDir.x, newDir.y, newDir.z );

				const float invA = 1.0f - a;

				float *prevDiff = s_smoothed.diff.Base();
				const float *curDiff = lightDataState.diff.Base();
				float *prevAmbH = s_smoothed.ambh.Base();
				const float *curAmbH = lightDataState.ambh.Base();
				float *prevAmbL = s_smoothed.ambl.Base();
				const float *curAmbL = lightDataState.ambl.Base();

				for ( int i = 0; i < 3; i++ )
				{
					prevDiff[i] = prevDiff[i] * invA + curDiff[i] * a;
					prevAmbH[i] = prevAmbH[i] * invA + curAmbH[i] * a;
					prevAmbL[i] = prevAmbL[i] * invA + curAmbL[i] * a;
				}
			}

			lightDataState = s_smoothed;
			diffuseBeam = s_smoothedBeam;
		}

		// HL2RPM: the lightning flash lasts a few frames, it must not go through the smoothing;
		// the sky and the clouds keep the sun / moon
		WeatherRender_SetSkyLight( lightDataState );
		s_skyLightState = lightDataState;
		s_bSkyLightStateValid = true;

		// HL2RPM: smart sun-angle quantization for shadow stability (eliminates crawling shadow-edge
		// stairs during real-time timecycle motion without blurring shadows or hurting FPS).
		// Sky/clouds/atmosphere keep the continuous s_skyLightState above; shadows + global sun light
		// hold their direction bit-exact while the player is still, catching up quietly during camera
		// or player motion, or once the sun drifts by r_csm_sun_snap_deg.
		const float flSnapDeg = r_csm_sun_snap_deg.GetFloat();
		const bool bEditorActive = GetLightingEditor()->IsEditorLightingActive();
		if ( flSnapDeg > 0.001f && !bEditorActive && !building_cubemaps.GetBool() )
		{
			Vector curSunDir = lightDataState.vecLight.AsVector3D();
			const float flCurLen = curSunDir.Length();
			if ( flCurLen > 1e-4f )
				curSunDir /= flCurLen;
			else
				curSunDir.Init( 0, 0, 1 );

			const bool bIsMainView = ( CurrentViewID() == VIEW_MAIN );
			if ( !s_bCsmSunSnapValid )
			{
				s_vecCsmSunSnapDir = curSunDir;
				s_bCsmSunSnapValid = true;
			}
			else if ( bIsMainView )
			{
				const float flDot = clamp( DotProduct( curSunDir, s_vecCsmSunSnapDir ), -1.0f, 1.0f );
				const float flCosStill = cosf( DEG2RAD( flSnapDeg ) );

				bool bCameraMoving = false;
				if ( r_csm_sun_snap_move.GetBool() )
				{
					Vector camFwd;
					AngleVectors( view.angles, &camFwd );
					if ( s_bSunSnapCamValid )
					{
						const float flDt = gpGlobals ? Max( gpGlobals->frametime, 0.001f ) : 0.016f;
						const float flMoveSpeed = ( view.origin - s_vecSunSnapCamPos ).Length() / flDt;
						const float flTurnCos = clamp( DotProduct( camFwd, s_vecSunSnapCamFwd ), -1.0f, 1.0f );
						const float flTurnDegPerSec = RAD2DEG( acosf( flTurnCos ) ) / flDt;
						bCameraMoving = ( flMoveSpeed > 40.0f || flTurnDegPerSec > 25.0f );
					}
					s_vecSunSnapCamPos = view.origin;
					s_vecSunSnapCamFwd = camFwd;
					s_bSunSnapCamValid = true;
				}

				const float flMoveDeg = Min( flSnapDeg, r_csm_sun_snap_move_deg.GetFloat() );
				const float flCosMove = cosf( DEG2RAD( flMoveDeg ) );

				const bool bAngleStep = ( flDot < flCosStill );
				const bool bMoveCatchup = ( bCameraMoving && flDot < flCosMove );
				if ( bAngleStep || bMoveCatchup )
				{
					if ( r_csm_sun_snap_debug.GetBool() )
					{
						Msg( "[csm_snap] update (%s) delta=%.3f deg (still=%.2f move=%.2f)\n",
							bAngleStep ? "angle" : "move", RAD2DEG( acosf( flDot ) ), flSnapDeg, flMoveDeg );
					}
					s_vecCsmSunSnapDir = curSunDir;
				}
			}

			lightDataState.vecLight.Init( s_vecCsmSunSnapDir.x, s_vecCsmSunSnapDir.y, s_vecCsmSunSnapDir.z, lightDataState.vecLight.w );
		}
		else if ( CurrentViewID() == VIEW_MAIN )
		{
			s_bCsmSunSnapValid = false;
		}

		// Keep the unmodified source for atmosphere and cloud scattering.
		// Fade the *radiance* alongside the light, so a weather cut cannot turn
		// yesterday's bright sun into a one-frame ambient flash. Apply lightning
		// afterwards: a nearby strike still gets real, directional CSM.
		if ( !bEditorActive && !building_cubemaps.GetBool() && !r_deferred_debug_shadow.GetBool() &&
			!r_deferred_light_global_override.GetBool() && diffuseBeam.LengthSqr() > 0.0f )
		{
			const float horizon = clamp( lightDataState.vecLight.z, 0.0f, 1.0f );
			for ( int channel = 0; channel < 3; ++channel )
			{
				const float beam = Min( diffuseBeam[channel], lightDataState.diff[channel] );
				lightDataState.diff[channel] -= beam;
				lightDataState.ambh[channel] += beam * ( 0.12f + 0.30f * horizon );
				lightDataState.ambl[channel] += beam * ( 0.04f + 0.10f * horizon );
			}
		}

		// The procedural sky keeps its own photometry (captured above).
		// Fit lighting on geometry before adding the independent flash.
		if ( !bEditorActive && !building_cubemaps.GetBool() && !r_deferred_light_global_override.GetBool() )
			DeferredMatchMapLight( lightDataState );
		if ( GetGlobalLight() && !bEditorActive )
			GetWeatherSystem()->ApplyLightningFlash( lightDataState, GetGlobalLight()->HasShadow() );

		// Sealed deep-indoor views (no 2D or 3D skybox leaf anywhere in PVS) skip outdoor CSM, wet_gbuf,
		// clouds, puddlerefl, vol_sun, and sun_pbr coarse CSM while keeping hemisphere indoor ambient & $selfillum intact.
		// Never trigger deep-indoor skip when the camera is outside valid BSP air leaves (solid/void seam near a cliff or wall).
		const bool bValidAirEye = ( enginetrace && enginetrace->GetLeafContainingPoint( view.origin ) >= 0
			&& ( enginetrace->GetPointContents( view.origin ) & CONTENTS_SOLID ) == 0 );
		const bool bDeepIndoorSkip = ( CurrentViewID() == VIEW_MAIN && !building_cubemaps.GetBool()
			&& bValidAirEye && r_deferred_indoor_sky_skip.GetBool() && nSkyboxVisible == SKYBOX_NOT_VISIBLE && !bDrew3dSkybox );
		// Looking at the floor still crosses shafts from windows and roof
		// openings. Only the sky pass may use the top ray of the frustum.
		if ( CurrentViewID() == VIEW_MAIN )
			WeatherRender_SetShaftsVisible( !bDeepIndoorSkip );
		if ( bDeepIndoorSkip )
		{
			lightDataState.bShadow = false;
			lightDataState.diff.Init( 0.0f, 0.0f, 0.0f, lightDataState.diff.w );
		}

		s_csmLightState = lightDataState;
		s_bCsmLightStateValid = true;
		WeatherRender_SetCommittedGlobalLight( lightDataState );
		QUEUE_FIRE( CommitLightData_Global, lightDataState );

		// Indoor VRAD/sky mixing needs a valid cover map even if the
		// player spawned indoors and no sky polygon is in this PVS.
		const bool needCover = !bDeepIndoorSkip || DeferredSSAO_WantsSkyVisibility();
		bool bRainMapUpdated = false;
		if ( needCover && !r_deferred_rainmap_debug_late.GetBool() )
		{
			GPUPROF_SCOPE( "rainmap" );
			CPUPROF_SCOPE( "rainmap" );
			bRainMapUpdated = RenderRainOcclusion( view );
		}

		// HL2RPM: weather constants for this frame (clouds, sky, fog, rain...)
		// Pass pre-lightning s_skyLightState so lightning flashes never divide by thunderstorm flSunIntensity (16.7x cloud blowout),
		// bake into the 16-frame Sky IBL atlas, or triple-flash rain streaks!
		WeatherRender_CommitFrame( view, s_skyLightState );

		if ( needCover && r_deferred_rainmap_debug_late.GetBool() )
			bRainMapUpdated = RenderRainOcclusion( view );

		// Filter SkyVis after WeatherRender_CommitFrame so DEFERRED_SKYVIS always reads this
		// frame's rainmap size and depth range (including on the very first frame after map load).
		if ( bRainMapUpdated || DeferredSSAO_RefreshPending() )
		{
			GPUPROF_SCOPE( "skyvis" );
			DeferredSSAO_UpdateSkyVisibility( bRainMapUpdated );
		}

		if ( r_deferred_prewarm.GetBool() && CurrentViewID() == VIEW_MAIN && !building_cubemaps.GetBool() )
		{
			WeatherRender_PrepareRain();
			DeferredPrecacheWater();
		}

		// HL2RPM (Phase 2): Pre-lighting G-Buffer Rain Wetness & Puddles modifier (0 MB extra VRAM;
		// modifies _rt_defNormals.rgb & _rt_defAlbedo.rgb BEFORE direct sun & lamp shading!)
		if ( !bDeepIndoorSkip && !building_cubemaps.GetBool() )
		{
			GPUPROF_SCOPE( "wet_gbuf" );
			WeatherRender_WetGBuffer( view );
		}

		if ( bDeepIndoorSkip )
		{
			ResetCascadeDelay();
		}
		else if ( lightDataState.bEnabled )
		{
			const float flMaxDiff = Max( lightDataState.diff.x, Max( lightDataState.diff.y, lightDataState.diff.z ) );
			bGlobalSunShadowLit = lightDataState.bShadow && ( flMaxDiff >= 0.002f ) && ( lightDataState.vecLight.z > -0.025f );
			if ( lightDataState.bShadow && ( bGlobalSunShadowLit || r_deferred_debug_shadow.GetBool() ) )
			{
				bDrawDebugShadow = r_deferred_debug_shadow.GetBool();

				GPUPROF_SCOPE( "csm" );
				CPUPROF_SCOPE( "csm" );
				RenderCascadedShadows( view, bRadiosityEnabled, bRainMapUpdated );
			}
			else if ( lightDataState.bShadow )
			{
				ResetCascadeDelay();
			}
		}
		else
			bResetLightAccum = true;
	}
	else
	{
		bResetLightAccum = true;

		// no global light: clear global light state & disable weather so stale previous-map sun never leaks!
		lightData_Global_t noLight;
		noLight.bEnabled = false;
		noLight.bShadow = false;
		noLight.diff.Init( 0, 0, 0, 0 );
		noLight.ambh.Init( 0, 0, 0, 0 );
		noLight.ambl.Init( 0, 0, 0, 0 );
		noLight.vecLight.Init( 0, 0, 1, 0 );
		QUEUE_FIRE( CommitLightData_Global, noLight );
		WeatherRender_CommitFrame( view, noLight );
	}

	CViewSetup lightingView = view;

	if ( building_cubemaps.GetBool() )
		engine->GetScreenSize( lightingView.width, lightingView.height );

	// HL2RPM (Phase 3): Build shared Half-Res Depth Pyramid Atlas on EVERY map (SSR, Glass, GTAO, SSGI, Volumetrics)
	{
		GPUPROF_SCOPE( "depth_mip" );
		DeferredBuildDepthPyramid( lightingView );
	}

	// HL2RPM: camera sky visibility for indoor sunshafts, plus ambient
	// occlusion & sky visibility (SSAO + SkyVis), read by the global light pass.
	DeferredGI_UpdateCameraSky( lightingView.origin );
	{
		GPUPROF_SCOPE( "ssao" );
		DeferredSSAO_Render( lightingView );
	}

#if DEFCFG_DEFERRED_SHADING == 1
	// Update sky LUT, Dynamic Prefiltered Sky IBL & volumetric clouds BEFORE drawing the 2D skybox!
	{
		GPUPROF_SCOPE( "skylut" );
		UpdateSkyAtmoLUT();
	}
	const bool bSteepDownSkipClouds = ( CurrentViewID() == VIEW_MAIN && !building_cubemaps.GetBool()
		&& r_deferred_steep_down_sky_cull.GetBool() && ComputeViewFrustumTopRayZ( lightingView ) < -0.05f );
	{
		// The dome also supplies incident sunlight. Looking down must not
		// change the position or the colour of the shadows on the ground.
		GPUPROF_SCOPE( "clouds" );
		CPUPROF_SCOPE( "clouds" );
		const bool visible = nSkyboxVisible != SKYBOX_NOT_VISIBLE && !bSteepDownSkipClouds;
		WeatherRender_Clouds( lightingView, visible, s_SkyCoverage.Interval( visible ) );
	}
	{
		// The cached hemisphere has just committed its projection for
		// this camera. Use that same snapshot for diffuse/specular IBL.
		GPUPROF_SCOPE( "skyibl" );
		DeferredUpdateSkyIBL();
	}

	// HL2RPM (Phase 2): Shade DIRECTLY into the active 3D scene RT (_rt_hl2rpm_scene RGBA16F
	// or backbuffer fallback) with HW Z-buffer intact from G-Buffer! _rt_LightAccum is deleted.
	// Always clear color (preserving HW Z-buffer!) so WeatherRender_WetGBuffer Pass 0's pink/magenta
	// octahedral scratch can NEVER leak through any skybox seam or unshaded pixel!
	{
		CMatRenderContextPtr pRC( materials );
		if ( !bResetLightAccum )
			SetClearColorToFogColor();
		else
			pRC->ClearColor4ub( 0, 0, 0, 255 );
		pRC->ClearBuffers( true, false ); // COLOR ONLY - preserve HW Z-buffer!
		pRC->ClearColor4ub( 0, 0, 0, 255 );
	}

	// 1) 2D Skybox ONLY (procsky_atmo clips covered geometry d >= 0.1; legacy 2D skybox is cleanly
	//    overwritten on geometry pixels by LIGHTING_GLOBAL right below!)
	Draw2DSkyboxDeferred( lightingView, nSkyboxVisible );

	// 2) Full Deferred PBR Direct Sun + Hemisphere Sky Ambient + Split-Sum EnvSpec + Emissive
	//    (+ SoftParticleDepth written into _rt_hl2rpm_scene.a!).
	//    Coarse 960x540 CSM+Cloud pre-classifier reuses idle _rt_hl2rpm_ssao_blur & _rt_hl2rpm_ssr (0 extra VRAM)
	//    and tags mixed/penumbra/edge pixels into stencil bit 0x02 (preserving bit 0x01 for downstream passes).
	{
		GPUPROF_SCOPE( "sun_pbr" );
		CPUPROF_SCOPE( "sun_pbr" );
		const bool bShowDebug = !bResetLightAccum && bDrawDebugShadow;
		const bool bStencilSkySkip = ( CurrentViewID() == VIEW_MAIN && !building_cubemaps.GetBool() );

		static ConVarRef r_csm_color_ref( "r_csm_color" );
		static ConVarRef r_csm_pcss_ref( "r_csm_pcss" );
		static ConVarRef r_deferred_contact_shadows_debug_ref( "r_deferred_contact_shadows_debug" );
		static ConVarRef r_deferred_pbr_debug_ref( "r_deferred_pbr_debug" );
		static ConVarRef r_deferred_pbr_sun_ref( "r_deferred_pbr_sun" );
		const bool bAnyDebug = ( r_csm_color_ref.IsValid() && r_csm_color_ref.GetBool() )
			|| ( r_csm_pcss_ref.IsValid() && r_csm_pcss_ref.GetInt() >= 2 )
			|| ( r_deferred_contact_shadows_debug_ref.IsValid() && r_deferred_contact_shadows_debug_ref.GetBool() )
			|| ( r_deferred_pbr_debug_ref.IsValid() && r_deferred_pbr_debug_ref.GetInt() > 0 )
			|| ( r_deferred_pbr_sun_ref.IsValid() && fabsf( r_deferred_pbr_sun_ref.GetFloat() - 1.0f ) >= 0.001f );

		ITexture *pMaskRaw = GetDefRT_SSAOBlur();
		ITexture *pMaskDil = GetDefRT_SSR();
		IMaterial *pMatClassify = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_GLOBAL_CLASSIFY );
		IMaterial *pMatDilate   = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_GLOBAL_DILATE );
		IMaterial *pMatTag      = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_GLOBAL_TAG );
		IMaterial *pMatFlat     = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_GLOBAL_FLAT );
		IMaterial *pMatEdge     = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_GLOBAL_EDGE );
		const bool bCoarseReady = pMaskRaw && pMaskDil && !pMaskRaw->IsError() && !pMaskDil->IsError()
			&& pMatClassify && !pMatClassify->IsErrorMaterial()
			&& pMatDilate && !pMatDilate->IsErrorMaterial()
			&& pMatTag && !pMatTag->IsErrorMaterial()
			&& pMatFlat && !pMatFlat->IsErrorMaterial()
			&& pMatEdge && !pMatEdge->IsErrorMaterial();
		const int cw = bCoarseReady ? clamp( lightingView.width / 2, 1, Min( pMaskRaw->GetActualWidth(), pMaskDil->GetActualWidth() ) ) : 0;
		const int ch = bCoarseReady ? clamp( lightingView.height / 2, 1, Min( pMaskRaw->GetActualHeight(), pMaskDil->GetActualHeight() ) ) : 0;
		const bool bUseCoarse = bStencilSkySkip && !bShowDebug && !bResetLightAccum && bGlobalSunShadowLit
			&& !bAnyDebug && ( r_csm_coarse_classify.GetInt() >= 1 ) && bCoarseReady && cw >= 4 && ch >= 4;

		if ( bUseCoarse )
		{
			CMatRenderContextPtr pRC( materials );

			// The unshadowed pass is first used when direct light goes
			// below the horizon, or on entry into a sealed interior. Make
			// that variant resident during setup using a disposable RT.
			static bool twilightReady = false;
			if ( !twilightReady && r_deferred_prewarm.GetBool() && s_bCsmLightStateValid )
			{
				ITexture *scratch = GetDefRT_SSRBlur();
				if ( scratch && !scratch->IsError() && scratch->GetActualWidth() >= 8 && scratch->GetActualHeight() >= 8 )
				{
					twilightReady = true;
					// A probe boundary or visible water can require a separate
					// specular pass. When the first view is warming the planar
					// path, also prepare the dry permutation for the next frame.
					if ( combinedIBL || ( r_weather_puddle_planar.GetBool() && CanCombineReflections( VIEW_MAIN, probe ) ) )
					{
						deferredLocalProbe_t alternate = probe;
						alternate.combinedIBL = !combinedIBL;
						QUEUE_FIRE( CommitLocalProbe, alternate );
						pRC->PushRenderTargetAndViewport( scratch, 0, 0, 8, 8 );
						DrawLightPassFullscreen( pMatFlat, 8, 8 );
						DrawLightPassFullscreen( pMatEdge, 8, 8 );
						pRC->PopRenderTargetAndViewport();
						QUEUE_FIRE( CommitLocalProbe, probe );
					}
					lightData_Global_t twilight = s_csmLightState;
					twilight.bShadow = false;
					twilight.diff.Init( 0, 0, 0, twilight.diff.w );
					QUEUE_FIRE( CommitLightData_Global, twilight );
					pRC->PushRenderTargetAndViewport( scratch, 0, 0, 8, 8 );
					DrawLightPassFullscreen( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_GLOBAL ), 8, 8 );
					// The first rain front (or dusk) also crosses the soft-sun
					// threshold. Prime PCF without contact or PCSS before the
					// first transition. Do not touch any live scene pixels.
					static ConVarRef contact( "r_deferred_contact_shadows" );
					if ( ( contact.IsValid() && contact.GetBool() ) ||
						( r_csm_pcss_ref.IsValid() && r_csm_pcss_ref.GetBool() ) )
					{
						twilight.bShadow = true;
						twilight.vecLight.Init( 0, 0, 1, twilight.vecLight.w );
						twilight.diff.Init( 0.02f, 0.02f, 0.02f, twilight.diff.w );
						QUEUE_FIRE( CommitLightData_Global, twilight );
						DrawLightPassFullscreen( pMatFlat, 8, 8 );
						DrawLightPassFullscreen( pMatEdge, 8, 8 );
					}
					pRC->PopRenderTargetAndViewport();
					QUEUE_FIRE( CommitLightData_Global, s_csmLightState );
				}
			}

			// PASS 0: 960x540 CSM + Cloud classify -> _rt_hl2rpm_ssao_blur
			{
				GPUPROF_SCOPE( "sun_cls" );
				pRC->PushRenderTargetAndViewport( pMaskRaw, 0, 0, cw, ch );
				DrawLightPassFullscreen( pMatClassify, cw, ch );
				pRC->PopRenderTargetAndViewport();
			}

			// PASS 1: 960x540 3x3 conservative dilate -> _rt_hl2rpm_ssr
			{
				GPUPROF_SCOPE( "sun_dil" );
				pRC->PushRenderTargetAndViewport( pMaskDil, 0, 0, cw, ch );
				DrawLightPassFullscreen( pMatDilate, cw, ch );
				pRC->PopRenderTargetAndViewport();
			}

			// PASS 4: 1920x1080 color-off stencil tagger — sets bit 0x02 on mixed/penumbra geometry (0x01 -> 0x03)
			pRC->SetStencilEnable( true );
			pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilPassOperation( STENCILOPERATION_REPLACE );
			pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
			pRC->SetStencilReferenceValue( 0x03 );
			pRC->SetStencilTestMask( 0x01 );
			pRC->SetStencilWriteMask( 0x02 );
			{
				GPUPROF_SCOPE( "sun_tag" );
				DrawLightPassFullscreen( pMatTag, lightingView.width, lightingView.height );
			}

			// PASS 2: lean single-sNormals flat lit/umbra PBR (stencil & 0x03 == 0x01)
			pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
			pRC->SetStencilReferenceValue( 0x01 );
			pRC->SetStencilTestMask( 0x03 );
			pRC->SetStencilWriteMask( 0x00 );
			{
				GPUPROF_SCOPE( "sun_flat" );
				DrawLightPassFullscreen( pMatFlat, lightingView.width, lightingView.height );
			}

			// PASS 3: exact full-res PCSS + B-spline PBR on penumbra/edges (stencil & 0x03 == 0x03)
			pRC->SetStencilReferenceValue( 0x03 );
			{
				GPUPROF_SCOPE( "sun_edge" );
				DrawLightPassFullscreen( pMatEdge, lightingView.width, lightingView.height );
			}

			pRC->SetStencilEnable( false );
		}
		else
		{
			if ( bStencilSkySkip )
			{
				CMatRenderContextPtr pRC( materials );
				pRC->SetStencilEnable( true );
				pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
				pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
				pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
				pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
				pRC->SetStencilReferenceValue( 1 );
				pRC->SetStencilTestMask( 0x01 );
				pRC->SetStencilWriteMask( 0x00 );
			}
			DrawLightPassFullscreen(
				GetDeferredManager()->GetDeferredMaterial( bShowDebug ? DEF_MAT_DEBUG_SHADOW_ORTHO : DEF_MAT_LIGHT_GLOBAL ),
				lightingView.width, lightingView.height );
			if ( bStencilSkySkip )
			{
				CMatRenderContextPtr pRC( materials );
				pRC->SetStencilEnable( false );
			}
		}
	}

	// 3) Full Deferred PBR Additive Point & Spot Lights (ONE, ONE directly into _rt_hl2rpm_scene!)
	{
		GPUPROF_SCOPE( "lamps_pbr" );
		CPUPROF_SCOPE( "lamps" );
		GetLightingManager()->RenderLights( lightingView, this );
	}

	// 4) HL2RPM (Phase 4): Quarter-Res Temporal Multi-Bounce SSGI.
	//    Prefer S/2 bilinear _rt_hl2rpm_scene_half (~0.11 ms vs 0.41 ms full-res copy, 4x smaller L2 working set)
	//    and commit it as SceneCopy for SSGI, SSR, glass SSR, and REFLECTVIEW sub-views; water & planar reflective
	//    glass still lazily call full-res CopySceneToSceneCopy() only when present in the view.
	if ( !building_cubemaps.GetBool() && CurrentViewID() == VIEW_MAIN )
	{
		GPUPROF_SCOPE( "ssgi" );
		// The combined path still invalidates temporal GI history. Copy the
		// scene after fog for glass and water, once, in ViewDrawForwardDeferred.
		s_bSceneHalfFresh = !combinedIBL && r_deferred_scene_half.GetBool() && CopySceneToSceneHalf( lightingView, true );
		if ( !combinedIBL && !s_bSceneHalfFresh )
			CopySceneToSceneCopy( lightingView );
		DeferredGI_Render( lightingView );
	}

	if ( bRadiosityEnabled )
		EndRadiosity( view );
#else
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushRenderTargetAndViewport( GetDefRT_Lightaccum() );

	if ( bResetLightAccum )
	{
		pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
		pRenderContext->ClearBuffers( true, false );
	}
	else
	{
		GPUPROF_SCOPE( "sun" );
		DrawLightPassFullscreen(
			GetDeferredManager()->GetDeferredMaterial( bDrawDebugShadow ? DEF_MAT_DEBUG_SHADOW_ORTHO : DEF_MAT_LIGHT_GLOBAL ),
			lightingView.width, lightingView.height );
	}

	pRenderContext.SafeRelease();

	{
		GPUPROF_SCOPE( "lamps" );
		CPUPROF_SCOPE( "lamps" );
		GetLightingManager()->RenderLights( lightingView, this );
	}

	if ( bRadiosityEnabled )
		EndRadiosity( view );

	pRenderContext.GetFrom( materials );
	pRenderContext->PopRenderTargetAndViewport();
#endif
}

static int GetSourceRadBufferIndex( const int index )
{
	Assert( index == 0 || index == 1 );

	const bool bFar = index == 1;
	const int iNumSteps = (bFar ? r_deferred_radiosity_propagate_far_count.GetInt() : r_deferred_radiosity_propagate_count.GetInt())
		+ (bFar ? r_deferred_radiosity_blur_far_count.GetInt() : r_deferred_radiosity_blur_count.GetInt());
	return ( iNumSteps % 2 == 0 ) ? 0 : 1;
}

void CDeferredViewRender::BeginRadiosity( const CViewSetup &view )
{
	Vector fwd;
	AngleVectors( view.angles, &fwd );

	float flAmtVertical = abs( DotProduct( fwd, Vector( 0, 0, 1 ) ) );
	flAmtVertical = RemapValClamped( flAmtVertical, 0, 1, 1, 0.5f );

	for ( int iCascade = 0; iCascade < 2; iCascade++ )
	{
		const bool bFar = iCascade == 1;
		const Vector gridSize( RADIOSITY_BUFFER_SAMPLES_XY, RADIOSITY_BUFFER_SAMPLES_XY,
								RADIOSITY_BUFFER_SAMPLES_Z );
		const Vector gridSizeHalf = gridSize / 2;
		const float gridStepSize = bFar ? RADIOSITY_BUFFER_GRID_STEP_SIZE_FAR
			: RADIOSITY_BUFFER_GRID_STEP_SIZE_CLOSE;
		const float flGridDistance = bFar ? RADIOSITY_BUFFER_GRID_STEP_DISTANCEMULT_FAR
			: RADIOSITY_BUFFER_GRID_STEP_DISTANCEMULT_CLOSE;

		Vector vecFwd;
		AngleVectors( view.angles, &vecFwd );

		m_vecRadiosityOrigin[iCascade] = view.origin
			+ vecFwd * gridStepSize * RADIOSITY_BUFFER_SAMPLES_XY * flGridDistance * flAmtVertical;

		for ( int i = 0; i < 3; i++ )
			m_vecRadiosityOrigin[iCascade][i] -= fmod( m_vecRadiosityOrigin[iCascade][i], gridStepSize );

		m_vecRadiosityOrigin[iCascade] -= gridSizeHalf * gridStepSize;

		const int iSourceBuffer = GetSourceRadBufferIndex( iCascade );
		static int iLastSourceBuffer[2] = { iSourceBuffer, GetSourceRadBufferIndex( 1 ) };

		const int clearSizeY = RADIOSITY_BUFFER_RES_Y / 2;
		const int clearOffset = (iCascade == 1) ? clearSizeY : 0;

		CMatRenderContextPtr pRenderContext( materials );

		pRenderContext->PushRenderTargetAndViewport( GetDefRT_RadiosityBuffer( iSourceBuffer ), NULL,
			0, clearOffset, RADIOSITY_BUFFER_RES_X, clearSizeY );
		pRenderContext->ClearColor3ub( 0, 0, 0 );
		pRenderContext->ClearBuffers( true, false );
		pRenderContext->PopRenderTargetAndViewport();

		if ( iLastSourceBuffer[iCascade] != iSourceBuffer )
		{
			iLastSourceBuffer[iCascade] = iSourceBuffer;

			pRenderContext->PushRenderTargetAndViewport( GetDefRT_RadiosityBuffer( 1 - iSourceBuffer ), NULL,
				0, clearOffset, RADIOSITY_BUFFER_RES_X, clearSizeY );
			pRenderContext->ClearColor3ub( 0, 0, 0 );
			pRenderContext->ClearBuffers( true, false );
			pRenderContext->PopRenderTargetAndViewport();

			pRenderContext->PushRenderTargetAndViewport( GetDefRT_RadiosityNormal( 1 - iSourceBuffer ), NULL,
				0, clearOffset, RADIOSITY_BUFFER_RES_X, clearSizeY );
			pRenderContext->ClearColor3ub( 127, 127, 127 );
			pRenderContext->ClearBuffers( true, false );
			pRenderContext->PopRenderTargetAndViewport();
		}

		pRenderContext->PushRenderTargetAndViewport( GetDefRT_RadiosityNormal( iSourceBuffer ), NULL,
			0, clearOffset, RADIOSITY_BUFFER_RES_X, clearSizeY );
		pRenderContext->ClearColor3ub( 127, 127, 127 );
		pRenderContext->ClearBuffers( true, false );
		pRenderContext->PopRenderTargetAndViewport();
	}

	UpdateRadiosityPosition();
}

void CDeferredViewRender::UpdateRadiosityPosition()
{
	struct defData_setupRadiosity
	{
	public:
		radiosityData_t data;

		static void Fire( defData_setupRadiosity d )
		{
			GetDeferredExt()->CommitRadiosityData( d.data );
		};
	};

	radiosityData_t radSetup;
	radSetup.vecOrigin[0] = m_vecRadiosityOrigin[0];
	radSetup.vecOrigin[1] = m_vecRadiosityOrigin[1];

	QUEUE_FIRE( CommitRadiosityData, radSetup );
}

void CDeferredViewRender::PerformRadiosityGlobal( const int iRadiosityCascade, const CViewSetup &view )
{
	const int iSourceBuffer = GetSourceRadBufferIndex( iRadiosityCascade );
	const int iOffsetY = (iRadiosityCascade == 1) ? RADIOSITY_BUFFER_RES_Y/2 : 0;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->SetFloatRenderingParameter( FLOAT_RENDERPARM_DEFERRED_RADIOSITY_CASCADE, (float)iRadiosityCascade );

	pRenderContext->PushRenderTargetAndViewport( GetDefRT_RadiosityBuffer( iSourceBuffer ), NULL,
		0, iOffsetY, RADIOSITY_BUFFER_VIEWPORT_SX, RADIOSITY_BUFFER_VIEWPORT_SY );
	pRenderContext->SetRenderTargetEx( 1, GetDefRT_RadiosityNormal( iSourceBuffer ) );

	pRenderContext->Bind( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_RADIOSITY_GLOBAL ) );
	GetRadiosityScreenGrid( iRadiosityCascade )->Draw();

	pRenderContext->PopRenderTargetAndViewport();
}

void CDeferredViewRender::EndRadiosity( const CViewSetup &view )
{
	const int iNumPropagateSteps[2] = { r_deferred_radiosity_propagate_count.GetInt(),
		r_deferred_radiosity_propagate_far_count.GetInt() };
	const int iNumBlurSteps[2] = { r_deferred_radiosity_blur_count.GetInt(),
		r_deferred_radiosity_blur_far_count.GetInt() };

	IMaterial *pPropagateMat[2] = {
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_RADIOSITY_PROPAGATE_0 ),
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_RADIOSITY_PROPAGATE_1 ),
	};

	IMaterial *pBlurMat[2] = {
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_RADIOSITY_BLUR_0 ),
		GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_RADIOSITY_BLUR_1 ),
	};

	for ( int iCascade = 0; iCascade < 2; iCascade++ )
	{
		bool bSecondDestBuffer = GetSourceRadBufferIndex( iCascade ) == 0;
		const int iOffsetY = (iCascade==1) ? RADIOSITY_BUFFER_RES_Y / 2 : 0;

		for ( int i = 0; i < iNumPropagateSteps[iCascade]; i++ )
		{
			const int index = bSecondDestBuffer ? 1 : 0;
			CMatRenderContextPtr pRenderContext( materials );
			pRenderContext->PushRenderTargetAndViewport( GetDefRT_RadiosityBuffer( index ), NULL,
				0, iOffsetY, RADIOSITY_BUFFER_VIEWPORT_SX, RADIOSITY_BUFFER_VIEWPORT_SY );
			pRenderContext->SetRenderTargetEx( 1, GetDefRT_RadiosityNormal( index ) );

			pRenderContext->Bind( pPropagateMat[ 1 - index ] );

			GetRadiosityScreenGrid( iCascade )->Draw();

			pRenderContext->PopRenderTargetAndViewport();
			bSecondDestBuffer = !bSecondDestBuffer;
		}

		for ( int i = 0; i < iNumBlurSteps[iCascade]; i++ )
		{
			const int index = bSecondDestBuffer ? 1 : 0;
			CMatRenderContextPtr pRenderContext( materials );
			pRenderContext->PushRenderTargetAndViewport( GetDefRT_RadiosityBuffer( index ), NULL,
				0, iOffsetY, RADIOSITY_BUFFER_VIEWPORT_SX, RADIOSITY_BUFFER_VIEWPORT_SY );
			pRenderContext->SetRenderTargetEx( 1, GetDefRT_RadiosityNormal( index ) );

			pRenderContext->Bind( pBlurMat[ 1 - index ] );

			GetRadiosityScreenGrid( iCascade )->Draw();

			pRenderContext->PopRenderTargetAndViewport();
			bSecondDestBuffer = !bSecondDestBuffer;
		}
	}

#if ( DEFCFG_DEFERRED_SHADING == 0 )
	DrawLightPassFullscreen( GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_RADIOSITY_BLEND ),
		view.width, view.height );
#endif
}

void CDeferredViewRender::DebugRadiosity( const CViewSetup &view )
{
#if 0
	Vector tmp[3] = { m_vecRadiosityOrigin[1],
		m_vecRadiosityOrigin[1],
		m_vecRadiosityOrigin[1] };

	const int directions[3][2] = {
		1, 2,
		0, 2,
		0, 1,
	};

	const Vector vecCross[3] = {
		Vector( 1, 0, 0 ),
		Vector( 0, 1, 0 ),
		Vector( 0, 0, 1 ),
	};

	const int iColors[3][3] = {
		255, 0, 0,
		0, 255, 0,
		0, 0, 255,
	};

	for ( int i = 0; i < 3; i++ )
	{
		for ( int x = 0; x < RADIOSITY_BUFFER_GRID_STEP_SIZE_FAR; x++ )
		{
			Vector tmp2 = tmp[i];

			for ( int y = 0; y < RADIOSITY_BUFFER_GRID_STEP_SIZE_FAR; y++ )
			{
				NDebugOverlay::Line( tmp2, tmp2 + vecCross[i] * RADIOSITY_BUFFER_GRID_STEP_DISTANCEMULT_FAR * RADIOSITY_BUFFER_GRID_STEP_SIZE_FAR,
					iColors[i][0], iColors[i][1], iColors[i][2], true, -1 );

				tmp2[ directions[i][1] ] += RADIOSITY_BUFFER_GRID_STEP_SIZE_FAR;
			}

			tmp[i][ directions[i][0] ] += RADIOSITY_BUFFER_GRID_STEP_SIZE_FAR;
		}
	}
#endif

	IMaterial *pMatDbgRadGrid = GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_RADIOSITY_DEBUG );

	if ( m_hRadiosityDebugMeshList[0].Count() == 0 )
	{
		for ( int iCascade = 0; iCascade < 2; iCascade++ )
		{
			const bool bFar = iCascade == 1;
			const float flGridSize = bFar ? RADIOSITY_BUFFER_GRID_STEP_SIZE_FAR : RADIOSITY_BUFFER_GRID_STEP_SIZE_CLOSE;
			const float flCubesize = flGridSize * 0.15f;
			const Vector directions[3] = {
				Vector( flGridSize, 0, 0 ),
				Vector( 0, flGridSize, 0 ),
				Vector( 0, 0, flGridSize ),
			};

			const float flUVOffsetY = bFar ? 0.5f : 0.0f;

			int nMaxVerts, nMaxIndices;
			CMatRenderContextPtr pRenderContext( materials );
			CMeshBuilder meshBuilder;

			IMesh *pMesh = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ),
				TEXTURE_GROUP_OTHER,
				pMatDbgRadGrid );
			m_hRadiosityDebugMeshList[iCascade].AddToTail( pMesh );

			IMesh *pMeshDummy = pRenderContext->GetDynamicMesh( true, NULL, NULL, pMatDbgRadGrid );
			pRenderContext->GetMaxToRender( pMeshDummy, false, &nMaxVerts, &nMaxIndices );
			pMeshDummy->Draw();

			int nMaxCubes = nMaxIndices / 36;
			if ( nMaxCubes > nMaxVerts / 24 )
				nMaxCubes = nMaxVerts / 24;

			int nRenderRemaining = nMaxCubes;
			meshBuilder.Begin( pMesh, MATERIAL_QUADS, nMaxCubes * 6 );

			const Vector2D flUVTexelSize( 1.0f / RADIOSITY_BUFFER_RES_X,
				1.0f / RADIOSITY_BUFFER_RES_Y );
			const Vector2D flUVTexelSizeHalf = flUVTexelSize * 0.5f;
			const Vector2D flUVGridSize =
				Vector2D( RADIOSITY_UVRATIO_X, RADIOSITY_UVRATIO_Y )
				* 1.0f / RADIOSITY_BUFFER_GRIDS_PER_AXIS;

			for ( int x = 0; x < RADIOSITY_BUFFER_SAMPLES_XY; x++ )
			for ( int y = 0; y < RADIOSITY_BUFFER_SAMPLES_XY; y++ )
			for ( int z = 0; z < RADIOSITY_BUFFER_SAMPLES_Z; z++ )
			{
				if ( nRenderRemaining <= 0 )
				{
					nRenderRemaining = nMaxCubes;
					meshBuilder.End();
					pMesh = pRenderContext->CreateStaticMesh( VERTEX_POSITION | VERTEX_TEXCOORD_SIZE( 0, 2 ),
								TEXTURE_GROUP_OTHER,
								GetDeferredManager()->GetDeferredMaterial( DEF_MAT_LIGHT_RADIOSITY_DEBUG ) );
					m_hRadiosityDebugMeshList[iCascade].AddToTail( pMesh );
					meshBuilder.Begin( pMesh, MATERIAL_QUADS, nMaxCubes * 6 );
				}

				int grid_x = z % RADIOSITY_BUFFER_GRIDS_PER_AXIS;
				int grid_y = z / RADIOSITY_BUFFER_GRIDS_PER_AXIS;

				float flUV[2] = {
					grid_x * flUVGridSize.x + x * flUVTexelSize.x + flUVTexelSizeHalf.x,
					grid_y * flUVGridSize.y + y * flUVTexelSize.y + flUVTexelSizeHalf.y + flUVOffsetY,
				};

				DrawCube( meshBuilder, directions[ 0 ] * x
					+ directions[ 1 ] * y
					+ directions[ 2 ] * z,
					flCubesize,
					flUV );

				nRenderRemaining--;
			}

			if ( nRenderRemaining != nMaxCubes )
				meshBuilder.End();
		}
	}

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( pMatDbgRadGrid );

	for ( int iCascade = 0; iCascade < 2; iCascade++ )
	{
		VMatrix pos;
		pos.SetupMatrixOrgAngles( m_vecRadiosityOrigin[iCascade], vec3_angle );

		pRenderContext->MatrixMode( MATERIAL_MODEL );
		pRenderContext->PushMatrix();
		pRenderContext->LoadMatrix( pos );

		for ( int i = 0; i < m_hRadiosityDebugMeshList[iCascade].Count(); i++ )
			m_hRadiosityDebugMeshList[iCascade][ i ]->Draw();

		pRenderContext->MatrixMode( MATERIAL_MODEL );
		pRenderContext->PopMatrix();
	}
}

void CDeferredViewRender::RenderCascadedShadows( const CViewSetup &view, const bool bEnableRadiosity, bool bRainMapUpdated )
{
	// Set minimal hardware depth bias for cascade shadow maps.
	// The receiver-side shader bias (Normal Offset + Slope Depth Bias) handles
	// shadow acne adaptively per-pixel, so we only need a tiny rasteriser bias
	// as a safety net against floating-point coincidence on perfectly flat surfaces.
	{
		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->SetShadowDepthBiasFactors( 0.5f, 0.000005f );
	}

	// HL2RPM: fit cascades to the current camera and only redraw what's needed.
	UpdateCascadeSplits( view.zNear, view.fov, view.m_flAspectRatio );
	const int iActiveCascades = GetActiveCascadeCount();

	// A hardware depth comparison needs no color writes. Only the PCSS
	// blocker search also reads unfiltered caster depth from tile zero.
	static ConVarRef pcss( "r_csm_pcss", true );
	const bool rawNear = !pcss.IsValid() || pcss.GetInt() != 0;
	static bool hadRawNear = false;
	if ( rawNear && !hadRawNear )
		s_CascadeUpdateState[0].bValid = false;
	hadRawNear = rawNear;

	Vector vecViewFwd;
	AngleVectors( view.angles, &vecViewFwd );
	const lightData_Global_t csmLight = s_bCsmLightStateValid ? s_csmLightState : GetActiveGlobalLightState();
	const Vector vecLightDir = csmLight.vecLight.AsVector3D();
	const bool bStormOvercast = r_csm_overcast_stagger.GetBool() && IsStormOvercastDiffusedSun( csmLight );
	bool bSetupVisDone = false;

	bool bDrawCascade[ SHADOW_NUM_CASCADES ] = { false };
	int iBestDistant = -1;
	float flBestDistantUrgency = -1.0f;
	for ( int i = 0; i < SHADOW_NUM_CASCADES; i++ )
	{
		CascadeUpdateState_t &st = s_CascadeUpdateState[i];
		if ( i >= iActiveCascades )
		{
			if ( !st.bZeroed )
			{
				shadowData_ortho_t zeroData;
				Q_memset( &zeroData, 0, sizeof( zeroData ) );
				zeroData.iRes_x = CSM_COMP_RES_X;
				zeroData.iRes_y = CSM_COMP_RES_Y;
				QUEUE_FIRE( CommitShadowData_Ortho, i, zeroData );
				st.bZeroed = true;
				st.bValid = false;
			}
			continue;
		}
		st.bZeroed = false;
		const cascade_t &cascade = GetCascadeInfo( i );
		const bool bDoRadiosity = bEnableRadiosity && cascade.bOutputRadiosityData;
		const bool bUrgent = ( i == 0 ) || bDoRadiosity || !st.bValid || !r_csm_stagger.GetBool()
			// The conservative receiver cone is finite. Invalidate all
			// affected cached tiles on a camera cut or sun direction jump.
			|| DotProduct( vecViewFwd, st.vecViewFwd ) < ( bStormOvercast ? 0.98f : 0.989f )
			|| DotProduct( vecLightDir, st.vecLightDir ) < 0.9994f
			|| view.origin.DistToSqr( st.vecViewPos ) > Square( Max( 64.0f, cascade.flSplitFar * 0.125f ) )
			|| fabsf( view.fov - st.flFov ) > 0.5f || fabsf( cascade.flSplitFar - st.flSplitFar ) > 1.0f;
		if ( bUrgent )
		{
			bDrawCascade[ i ] = bDoRadiosity || ShouldUpdateCascade( i, cascade, view, vecViewFwd, vecLightDir, bStormOvercast );
			continue;
		}
		if ( !ShouldUpdateCascade( i, cascade, view, vecViewFwd, vecLightDir, bStormOvercast ) )
			continue;
		// The top-down occlusion render and both sky filters already
		// draw the whole area. Defer a routine far update for one frame
		// only while it still covers the view. Cuts, large moves, lighting
		// changes, invalid tiles and nearby casters remain immediate.
		if ( bRainMapUpdated && i >= 2 && DotProduct( vecViewFwd, st.vecViewFwd ) > 0.994f &&
			DotProduct( vecLightDir, st.vecLightDir ) > 0.99996f &&
			( view.origin - st.vecViewPos ).LengthSqr() < cascade.flSplitFar * cascade.flSplitFar * 0.0009f &&
			gpGlobals->framecount - st.iLastFrame < 64 )
			continue;
		// Keep nearby Cascade 1 NPC shadows responsive immediately while budgeting remaining distant cascades (C1..C3)
		// to at most 1 overdue redraw per frame so turning >7 deg or sun_snap_move never stacks 4x 2048^2 in one frame.
		const float flUrgency = (float)( gpGlobals->framecount - st.iLastFrame ) / (float)Max( cascade.iUpdateInterval, 1 )
			+ (float)( SHADOW_NUM_CASCADES - i ) * 0.05f;
		if ( flUrgency > flBestDistantUrgency )
		{
			flBestDistantUrgency = flUrgency;
			iBestDistant = i;
		}
	}
	if ( iBestDistant >= 0 )
		bDrawCascade[ iBestDistant ] = true;

	for ( int i = 0; i < SHADOW_NUM_CASCADES; i++ )
	{
		if ( !bDrawCascade[ i ] )
			continue;
		static const char * const cascadeNames[] = { "csm0", "csm1", "csm2", "csm3" };
		GPUPROF_SCOPE( cascadeNames[Min( i, 3 )] );
		CascadeUpdateState_t &st = s_CascadeUpdateState[i];
		const cascade_t &cascade = GetCascadeInfo(i);
		const bool bDoRadiosity = bEnableRadiosity && cascade.bOutputRadiosityData;
		const int iRadTarget = cascade.iRadiosityCascadeTarget;

		// HL2RPM: only run ViewSetupVis when at least one cascade actually renders this frame
		// AND the engine world-list fallback is used (BuildLeafListsOnly enumerates leaves directly).
		if ( !bSetupVisDone )
		{
			bSetupVisDone = true;
			Vector vecTest;
			bool bSolid = false;
			const bool bNeedVis = !ShadowLeafListsUsable( true ) || !DeferredOcclusion_GetLeafBounds( 0, vecTest, vecTest, bSolid );
			if ( bNeedVis )
			{
				Vector origins[2] = { view.origin, view.origin + vecLightDir * 1024.0f };
				render->ViewSetupVis( r_csm_novis.GetBool(), 2, origins );
				m_bMainViewVisDirty = true;
			}
		}

		st.bValid = true;
		st.motionPending = false;
		st.iLastFrame = gpGlobals->framecount;
		st.vecViewPos = view.origin;
		st.vecViewFwd = vecViewFwd;
		st.vecLightDir = vecLightDir;
		st.flFov = view.fov;
		st.flSplitFar = cascade.flSplitFar;
		if ( i == 1 )
		{
			C_BasePlayer *local = C_BasePlayer::GetLocalPlayer();
			st.bHasPlayer = local && !local->IsDormant();
			if ( st.bHasPlayer ) st.vecPlayerFeet = local->GetAbsOrigin();
		}

#if CSM_USE_COMPOSITED_TARGET == 0
		int textureIndex = i;
#else
		int textureIndex = 0;
#endif

		CRefPtr<COrthoShadowView> pOrthoDepth = new COrthoShadowView( this, i, bDoRadiosity, bStormOvercast );
		// GetShadowNullRT_Ortho returns NULL on hardware that samples
		// the color texture instead of the depth attachment.
		ITexture *pOrthoColorRT = ( ( i == 0 && rawNear ) || bDoRadiosity || !GetShadowNullRT_Ortho() )
			? GetShadowColorRT_Ortho( textureIndex )
			: GetShadowNullRT_Ortho();
		pOrthoDepth->Setup( view, GetShadowDepthRT_Ortho( textureIndex ), pOrthoColorRT );
		if ( bDoRadiosity )
		{
			pOrthoDepth->SetRadiosityOutputEnabled( true );
			pOrthoDepth->SetupRadiosityTargets( GetRadiosityAlbedoRT_Ortho( textureIndex ),
				GetRadiosityNormalRT_Ortho( textureIndex ) );
		}
		AddViewToScene( pOrthoDepth );

		if ( bDoRadiosity )
			PerformRadiosityGlobal( iRadTarget, view );
	}

	// Restore hardware bias for spot-light shadow maps.
	// Reduced from (16.0, 0.00005) now that spot lights use a proper
	// receiver-side adaptive bias.  The old aggressive slope-scale of 16
	// was a caster-only workaround; it over-biased angled surfaces while
	// barely helping face-on geometry where the slope term is near-zero.
	// (2.0, 0.00001) acts as a thin safety-net without conflicting with
	// the receiver-side system.
	{
		CMatRenderContextPtr pRenderContext( materials );
		pRenderContext->SetShadowDepthBiasFactors( 2.0f, 0.00001f );
	}
}

bool CDeferredViewRender::RenderRainOcclusion( const CViewSetup &view )
{
	Vector vecCenter;
	float flSize = 8192.0f;
	if ( !WeatherRender_ShouldUpdateRainMap( view, vecCenter, flSize ) )
		return false;

	ITexture *pDepth = GetWeatherRT_RainMapDepth();
	ITexture *pDummy = GetWeatherRT_RainMapDummy();
	if ( !pDepth || !pDummy )
		return false;

	CRefPtr<CRainOcclusionView> pRainView = new CRainOcclusionView( this, vecCenter, flSize );
	pRainView->Setup( view, pDepth, pDummy );
	pRainView->AddExtraVisOrigin( view.origin );

	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( pLocal )
		pRainView->m_iShadowExcludeEntIndex = pLocal->entindex();

	// Everything inside the map's box must block rain, not only what the PVS of the
	// camera contains: brush entities and props over the player were missing, so the
	// ground under them got wet. (Shadow views build their lists from the engine's
	// current vis - m_bForceNoVis only affects CViewRender::SetupVis, which they don't
	// call; the main view sets up its own vis again before the composite.)
	render->ViewSetupVis( true, 1, &view.origin );
	m_bMainViewVisDirty = true;
	AddViewToScene( pRainView );
	return true;
}

static ConVar r_deferred_point_face_cull( "r_deferred_point_face_cull", "1", FCVAR_ARCHIVE,
	"HL2RPM: skip point-light cube shadow faces whose frustum pyramid lies outside the main camera frustum" );

// Exact convex 5-vertex pyramid test for cube face iFace (0..5 matching CPointLightCubeFaceShadowView::CalcShadowView)
static bool IsPointCubeFaceVisible( const Vector &vecLightPos, float flRadius, int iFace, const Frustum_t &mainFrustum )
{
	static const Vector s_faceFwd[6] = {
		Vector( 1, 0, 0 ), Vector( -1, 0, 0 ),
		Vector( 0, 1, 0 ), Vector( 0, -1, 0 ),
		Vector( 0, 0, 1 ), Vector( 0, 0, -1 ),
	};
	static const Vector s_faceRight[6] = {
		Vector( 0, -1, 0 ), Vector( 0, 1, 0 ),
		Vector( 1, 0, 0 ), Vector( -1, 0, 0 ),
		Vector( 0, -1, 0 ), Vector( 0, -1, 0 ),
	};
	static const Vector s_faceUp[6] = {
		Vector( 0, 0, 1 ), Vector( 0, 0, 1 ),
		Vector( 0, 0, 1 ), Vector( 0, 0, 1 ),
		Vector( -1, 0, 0 ), Vector( 1, 0, 0 ),
	};

	// 92 deg FOV -> tan(46 deg) = 1.036; generous 1.20x guard margin for PCF filter radius & receiver normal offset
	const float flR = Max( flRadius, 1.0f ) * 1.20f;
	const Vector vecCenter = vecLightPos + s_faceFwd[ iFace ] * flR;
	const Vector vecR = s_faceRight[ iFace ] * flR;
	const Vector vecU = s_faceUp[ iFace ] * flR;

	Vector verts[ 5 ];
	verts[ 0 ] = vecLightPos;
	verts[ 1 ] = vecCenter - vecR - vecU;
	verts[ 2 ] = vecCenter + vecR - vecU;
	verts[ 3 ] = vecCenter + vecR + vecU;
	verts[ 4 ] = vecCenter - vecR + vecU;

	for ( int p = 0; p < FRUSTUM_NUMPLANES; p++ )
	{
		const cplane_t *pPlane = mainFrustum.GetPlane( p );
		bool bAnyInside = false;
		for ( int v = 0; v < 5; v++ )
		{
			if ( DotProduct( verts[ v ], pPlane->normal ) >= pPlane->dist )
			{
				bAnyInside = true;
				break;
			}
		}
		if ( !bAnyInside )
			return false;
	}
	return true;
}

void CDeferredViewRender::DrawLightShadowView( const CViewSetup &view, int iDesiredShadowmap, def_light_t *l )
{
	GPUPROF_SCOPE( "lampshadow" );
	CPUPROF_SCOPE( "lampshadow" );
	CViewSetup setup;
	setup.origin = l->pos;
	setup.angles = l->ang;
	setup.m_bOrtho = false;
	setup.m_flAspectRatio = 1;
	setup.x = setup.y = 0;

	// (the views collect their casters from the leaves in their frustum, without the visibility data:
	// with the engine's world lists they needed what the camera and the light see set up first)
	if ( !ShadowLeafListsUsable( false ) )
	{
		CPUPROF_SCOPE( "ls_vis" );
		Vector origins[2] = { view.origin, l->pos };
		render->ViewSetupVis( false, 2, origins );
		m_bMainViewVisDirty = true;
	}

	switch ( l->iLighttype )
	{
	default:
		Assert( 0 );
		break;
	case DEFLIGHTTYPE_POINT:
		{
			if ( r_deferred_shadowpoint_legacy.GetBool() )
			{
				CRefPtr<CDualParaboloidShadowView> pDPView0 = new CDualParaboloidShadowView( this, l, false );
				pDPView0->Setup( setup, GetShadowDepthRT_DP( iDesiredShadowmap ), GetShadowColorRT_DP( iDesiredShadowmap ) );
				AddViewToScene( pDPView0 );

				CRefPtr<CDualParaboloidShadowView> pDPView1 = new CDualParaboloidShadowView( this, l, true );
				pDPView1->Setup( setup, GetShadowDepthRT_DP( iDesiredShadowmap ), GetShadowColorRT_DP( iDesiredShadowmap ) );
				AddViewToScene( pDPView1 );

				ITexture *pSample = GetShadowSampleRT_DP( iDesiredShadowmap );
				QUEUE_FIRE( CommitTexture_DualParaboloidDepth, iDesiredShadowmap, pSample );
			}
			else
			{
				// HL2RPM: acquire a cached 3x2 cube atlas from the pool if available.
				// Validate all 6 faces atomically: if all 6 match, skip drawing completely (0 GPU cost);
				// if any face changed, redraw all 6 faces cleanly so partial-rect NV_DST16 clears
				// never corrupt untouched sibling faces or leak light through walls.
				const int faceRes = GetShadowResolution_Point();
				const int iCache = DeferredShadowCache_AcquirePoint( l, faceRes );
				ITexture *pDepth = ( iCache >= 0 ) ? DeferredShadowCache_GetPointTexture( iCache ) : GetShadowDepthRT_DP( iDesiredShadowmap );
				ITexture *pDummy = GetShadowColorRT_DP( iDesiredShadowmap );

				if ( iCache >= 0 )
				{
					CRefPtr<CPointLightCubeFaceShadowView> pFaceViews[ 6 ];
					const CClientRenderablesList *pLists[ 6 ];
					for ( int face = 0; face < 6; face++ )
					{
						pFaceViews[ face ] = new CPointLightCubeFaceShadowView( this, l, face, iDesiredShadowmap );
						pFaceViews[ face ]->SetCacheEntry( iCache );
						pFaceViews[ face ]->Setup( setup, pDepth, pDummy );
						pFaceViews[ face ]->SetShadowPhase( CBaseShadowView::SHADOW_PHASE_SETUP_ONLY );
						AddViewToScene( pFaceViews[ face ] );
						pLists[ face ] = pFaceViews[ face ]->GetBuiltRenderablesList();
					}

					if ( !DeferredShadowCache_IsCurrentPointAllFaces( iCache, l, faceRes, pLists, l->IsHighPriorityShadow() ) )
					{
						for ( int face = 0; face < 6; face++ )
						{
							pFaceViews[ face ]->SetShadowPhase( CBaseShadowView::SHADOW_PHASE_EXECUTE_ONLY );
							AddViewToScene( pFaceViews[ face ] );
						}
					}
				}
				else
				{
					const bool bCullFaces = r_deferred_point_face_cull.GetBool() && ( CurrentViewID() == VIEW_MAIN );
					Frustum_t mainFrustum;
					if ( bCullFaces )
					{
						const float flAspect = ( view.m_flAspectRatio > 0.01f ) ? view.m_flAspectRatio
							: ( (float)Max( view.width, 1 ) / (float)Max( view.height, 1 ) );
						GeneratePerspectiveFrustum( view.origin, view.angles, view.zNear, view.zFar, view.fov, flAspect, mainFrustum );
					}
					for ( int face = 0; face < 6; face++ )
					{
						if ( bCullFaces && !IsPointCubeFaceVisible( l->pos, l->flRadius, face, mainFrustum ) )
							continue;
						CRefPtr<CPointLightCubeFaceShadowView> pFaceView =
							new CPointLightCubeFaceShadowView( this, l, face, iDesiredShadowmap );
						pFaceView->SetCacheEntry( -1 );
						pFaceView->Setup( setup, pDepth, pDummy );
						AddViewToScene( pFaceView );
					}
				}

				ITexture *pSample = ( iCache >= 0 ) ? pDepth : GetShadowSampleRT_DP( iDesiredShadowmap );
				QUEUE_FIRE( CommitTexture_DualParaboloidDepth, iDesiredShadowmap, pSample );
			}
		}
		break;
	case DEFLIGHTTYPE_SPOT:
		{
			// HL2RPM: a map of its own kept between frames if the pool has one free
			// (deferred_shadowcache.cpp); the light pass reads the slot - give it this lamp's map
			const int iCache = DeferredShadowCache_Acquire( l );
			ITexture *pDepth = ( iCache >= 0 ) ? DeferredShadowCache_GetTexture( iCache ) : GetShadowDepthRT_Proj( iDesiredShadowmap );

			const int iFullSpotRes = Max( 1, GetShadowResolution_Spot() );
			const int iAdaptive = l->GetActiveSpotShadowRes();
			const bool bAllowAdaptive = ( !l->HasCookie() && !l->HasVolumetrics() && !l->IsHighPriorityShadow() );
			const int iSpotRes = ( bAllowAdaptive && iAdaptive > 0 && iAdaptive < iFullSpotRes ) ? iAdaptive : iFullSpotRes;

			if ( iCache >= 0 && DeferredShadowCache_IsFrozenSpotCurrent( iCache, l, iSpotRes ) )
			{
				// Frozen background cached spot (#5..#12): skip shadow leaf/renderable build & rasterization completely.
				Vector fwd;
				AngleVectors( l->ang, &fwd );
				shadowData_proj_t data;
				data.vecForward.Init( fwd, 0.0f );
				data.vecOrigin.Init( l->pos, 1.0f );
				const float zNear = DEFLIGHT_SPOT_ZNEAR;
				const float zFar = Max( l->flRadius, zNear + 1.0f );
				const float res = (float)iSpotRes;
				const float tanHalfFov = tanf( DEG2RAD( l->GetFOV() ) * 0.5f );
				const float depthDerivScale = ( zNear * zFar ) / ( zFar - zNear );
				data.vecSlopeSettings.Init( ( 2.0f * tanHalfFov / res ) * depthDerivScale, tanHalfFov / res, zNear, zFar );
				QUEUE_FIRE( CommitShadowData_Proj, iDesiredShadowmap, data );
			}
			else
			{
				CRefPtr<CSpotLightShadowView> pProjView = new CSpotLightShadowView( this, l, iDesiredShadowmap );
				pProjView->SetCacheEntry( iCache );
				pProjView->Setup( setup, pDepth, GetShadowColorRT_Proj( iDesiredShadowmap ) );
				AddViewToScene( pProjView );
			}

			ITexture *pSample = ( iCache >= 0 ) ? pDepth : GetShadowSampleRT_Proj( iDesiredShadowmap );
			QUEUE_FIRE( CommitTexture_ProjectedDepth, iDesiredShadowmap, pSample );
		}
		break;
	}
}

void CDeferredViewRender::DrawViewModels( const CViewSetup &view, bool drawViewmodel, bool bGBuffer )
{
	VPROF( "CViewRender::DrawViewModel" );
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "%s", __FUNCTION__ );

#ifdef PORTAL //in portal, we'd like a copy of the front buffer without the gun in it for use with the depth doubler
	g_pPortalRender->UpdateDepthDoublerTexture( view );
#endif

	bool bShouldDrawPlayerViewModel = ShouldDrawViewModel( drawViewmodel );
	bool bShouldDrawToolViewModels = ToolsEnabled();

	CMatRenderContextPtr pRenderContext( materials );

	PIXEVENT( pRenderContext, "DrawViewModels" );

	// Restore the matrices
	pRenderContext->MatrixMode( MATERIAL_PROJECTION );
	pRenderContext->PushMatrix();

	CViewSetup viewModelSetup( view );
	viewModelSetup.zNear = view.zNearViewmodel;
	viewModelSetup.zFar = view.zFarViewmodel;
	viewModelSetup.fov = view.fovViewmodel;
	viewModelSetup.m_flAspectRatio = engine->GetScreenAspectRatio();

	ITexture *pRTColor = NULL;
	ITexture *pRTDepth = NULL;
	if( view.m_eStereoEye != STEREO_EYE_MONO )
	{
		pRTColor = g_pSourceVR->GetRenderTarget( (ISourceVirtualReality::VREye)(view.m_eStereoEye-1), ISourceVirtualReality::RT_Color );
		pRTDepth = g_pSourceVR->GetRenderTarget( (ISourceVirtualReality::VREye)(view.m_eStereoEye-1), ISourceVirtualReality::RT_Depth );
	}

	render->Push3DView( viewModelSetup, 0, pRTColor, GetFrustum(), pRTDepth );

	if ( bGBuffer )
	{
		// Pass unit depth scale so gbuffer_vs30 gets true distance before compressing viewmodel depth into [0.25, 2.4].
		CGBufferView::PushGBuffer( false, 1.0f, false );
	}
	else
	{
		DeferredSetRenderStage( pRenderContext,
#if DEFCFG_DEFERRED_SHADING == 1
			DEFERRED_RENDER_STAGE_FORWARD_ONLY
#else
			DEFERRED_RENDER_STAGE_COMPOSITION
#endif
		);
	}

#ifdef PORTAL //the depth range hack doesn't work well enough for the portal mod (and messing with the depth hack values makes some models draw incorrectly)
				//step up to a full depth clear if we're extremely close to a portal (in a portal environment)
	extern bool LocalPlayerIsCloseToPortal( void ); //defined in C_Portal_Player.cpp, abstracting to a single bool function to remove explicit dependence on c_portal_player.h/cpp, you can define the function as a "return true" in other build configurations at the cost of some perf
	bool bUseDepthHack = !LocalPlayerIsCloseToPortal();
	if( !bUseDepthHack )
		pRenderContext->ClearBuffers( false, true, false );
#else
	const bool bUseDepthHack = true;
#endif

	// FIXME: Add code to read the current depth range
	float depthmin = 0.0f;
	float depthmax = 1.0f;

	// HACK HACK:  Munge the depth range to prevent view model from poking into walls, etc.
	// Force clipped down range
	if( bUseDepthHack )
		pRenderContext->DepthRange( 0.0f, 0.1f );

	if ( bShouldDrawPlayerViewModel || bShouldDrawToolViewModels )
	{
		CUtlVector< IClientRenderable * > opaqueViewModelList( 32 );
		CUtlVector< IClientRenderable * > translucentViewModelList( 32 );

		ClientLeafSystem()->CollateViewModelRenderables( opaqueViewModelList, translucentViewModelList );

		if ( ToolsEnabled() && ( !bShouldDrawPlayerViewModel || !bShouldDrawToolViewModels ) )
		{
			int nOpaque = opaqueViewModelList.Count();
			for ( int i = nOpaque-1; i >= 0; --i )
			{
				IClientRenderable *pRenderable = opaqueViewModelList[ i ];
				bool bEntity = pRenderable->GetIClientUnknown()->GetBaseEntity();
				if ( ( bEntity && !bShouldDrawPlayerViewModel ) || ( !bEntity && !bShouldDrawToolViewModels ) )
				{
					opaqueViewModelList.FastRemove( i );
				}
			}

			int nTranslucent = translucentViewModelList.Count();
			for ( int i = nTranslucent-1; i >= 0; --i )
			{
				IClientRenderable *pRenderable = translucentViewModelList[ i ];
				bool bEntity = pRenderable->GetIClientUnknown()->GetBaseEntity();
				if ( ( bEntity && !bShouldDrawPlayerViewModel ) || ( !bEntity && !bShouldDrawToolViewModels ) )
				{
					translucentViewModelList.FastRemove( i );
				}
			}
		}

		if ( !bGBuffer && !UpdateRefractIfNeededByList( opaqueViewModelList ) )
		{
			UpdateRefractIfNeededByList( translucentViewModelList );
		}

		// Draw only opaque meshes (STUDIO_TWOPASS) into both G-buffer and composite so
		// translucent/additive parts (e.g. holographic sight glass & reticle) do not corrupt the
		// G-buffer behind the lens.

		// (the weapon's own effects - ViewModelDrawn - belong to the composite, see c_baseviewmodel.cpp)
		DeferredSetLocalBody( pRenderContext, 2 );
		extern bool g_bViewModelGBufferPass;
		g_bViewModelGBufferPass = bGBuffer;
		DrawRenderablesInList( opaqueViewModelList, STUDIO_TWOPASS );
		g_bViewModelGBufferPass = false;
		DeferredSetLocalBody( pRenderContext, 0 );
		if (!bGBuffer)
		{
			for ( int i = 0; i < opaqueViewModelList.Count(); ++i )
			{
				IClientRenderable *pRenderable = opaqueViewModelList[ i ];
				const model_t *pModel = pRenderable ? pRenderable->GetModel() : NULL;
				if ( pModel && ( modelinfo->IsTranslucent( pModel ) || modelinfo->IsTranslucentTwoPass( pModel ) )
					&& pRenderable->ShouldDraw() )
				{
					pRenderable->DrawModel( STUDIO_RENDER | STUDIO_TWOPASS | STUDIO_TRANSPARENCY );
				}
			}
			DrawRenderablesInList( translucentViewModelList, STUDIO_TRANSPARENCY );
		}
	}

	// Always restore DEFERRED_RENDER_STAGE_INVALID even when no viewmodel drew (thirdperson/dead/unarmed)!
	if ( !bGBuffer )
	{
		DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_INVALID );
	}

	// Reset the depth range to the original values
	if( bUseDepthHack )
		pRenderContext->DepthRange( depthmin, depthmax );

	if ( bGBuffer )
	{
		CGBufferView::PopGBuffer();
	}

	render->PopView( GetFrustum() );

	// Restore the matrices
	pRenderContext->MatrixMode( MATERIAL_PROJECTION );
	pRenderContext->PopMatrix();
}

static ConVar r_deferred_intro( "r_deferred_intro", "1", 0,
	"Composite script_intro camera layers with the map's blend modes" );

static ConVar r_deferred_moving_water_clip( "r_deferred_moving_water_clip", "1", 0,
	"Protect the edge of a moving water brush at eye level from near-plane clipping" );

// Static water gets its own surface intersection fix in the water views.
// A func_water_analog is an ordinary renderable outside the BSP water
// leaves. Fit the near plane to it only while crossing the top face.
static void FitMovingWaterClip( CViewSetup &view )
{
	if ( !r_deferred_moving_water_clip.GetBool() || view.m_bOrtho || view.m_bViewToProjectionOverride ||
		view.zNear <= 0.05f || g_pIntroData )
		return;
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	if ( !player || player->GetWaterLevel() < WL_Waist )
		return;
	static ConVarRef manual( "r_nearz" );
	if ( manual.IsValid() && manual.GetFloat() > 0.0f )
		return;

	trace_t tr;
	const Vector up( 0, 0, 16 );
	UTIL_TraceLine( view.origin + up, view.origin - up, MASK_SOLID_BRUSHONLY | CONTENTS_WATER,
		player, COLLISION_GROUP_NONE, &tr );
	if ( tr.startsolid || !( tr.contents & CONTENTS_WATER ) || tr.plane.normal.z < 0.999f ||
		!tr.m_pEnt || tr.m_pEnt->entindex() <= 0 || !tr.m_pEnt->IsBrushModel() ||
		!tr.m_pEnt->IsSolidFlagSet( FSOLID_VOLUME_CONTENTS ) )
		return;

	Vector forward, right, vertical;
	AngleVectors( view.angles, &forward, &right, &vertical );
	const float aspect = view.m_flAspectRatio > 0.0f ? view.m_flAspectRatio : (float)view.width / Max( 1, view.height );
	const float height = view.origin.z - tr.endpos.z;
	const float extent = tanf( DEG2RAD( view.fov * 0.5f ) ) * ( fabsf( right.z ) + fabsf( vertical.z ) / aspect );
	const float reach = extent + ( height < 0.0f ? forward.z : -forward.z );
	if ( reach > 0.001f )
	{
		// The trace stops just short of contact. Include the collision
		// epsilon even on the submerged side. The floor on the near
		// distance limits precision loss while the eye crosses the plane.
		const float fit = Max( 0.05f, ( fabsf( height ) - 0.04f ) / reach );
		view.zNear = Min( view.zNear, fit );
	}
	if ( r_deferred_water_debug.GetInt() > 1 )
	{
		static double nextLog;
		double now = Plat_FloatTime();
		if ( now >= nextLog )
		{
			Msg( "[water-edge] %.3f reach %.3f near %.3f\n", height, reach, view.zNear );
			nextLog = now + 0.25;
		}
	}
}

void CDeferredViewRender::RenderView( const CViewSetup &view, int nClearFlags, int whatToDraw )
{
	m_UnderWaterOverlayMaterial.Shutdown();					// underwater view will set

	CViewSetup worldView = view;

	// HL2RPM: frame profiler (r_hl2rpm_gpuprof) - the outermost view of the frame only
	static int s_nRenderViewDepth = 0;
	const bool bProfFrame = ( s_nRenderViewDepth++ == 0 );
	if ( bProfFrame )
	{
		s_bSceneHalfFresh = false;
		s_bVolumetricsPendingForPostFX = false;
	}

	CMatRenderContextPtr pRenderContext( materials );
	ITexture *saveRenderTarget = pRenderContext->GetRenderTarget();
	pRenderContext.SafeRelease(); // don't want to hold for long periods in case in a locking active share thread mode

	// HL2RPM: Refresh screen-sized deferred RTs BEFORE choosing pSceneRT and worldView dims
	// so video-mode / resolution changes take effect on the very first frame (zero mismatch frame).
	if ( bProfFrame && saveRenderTarget == NULL )
		ServiceDeferredRTRefresh();

	// HL2RPM: Linear FP16 HDR scene target (_rt_hl2rpm_scene, RGBA16F) for both 1.0x native and
	// <1.0x render scale; resolves via AgX/ACES tonemapping to the sRGB backbuffer before FXAA & HUD.
	ITexture *pSceneRT = NULL;
	bool bHDRScene = false;
	if ( bProfFrame && saveRenderTarget == NULL && !building_cubemaps.GetBool() && view.m_eStereoEye == STEREO_EYE_MONO )
	{
		if ( GetWeatherSystem()->SyncSunForMainView() )
		{
			InvalidateGlobalLighting();
			ResetCascadeDelay();
			WeatherRender_LightingCut();
			DeferredPostFX_LightingCut();
		}
		FitMovingWaterClip( worldView );
		if ( DeferredHDRScene_IsActive() && DeferredPostFX_IsActive() )
		{
			int iFrameW, iFrameH;
			DeferredRenderScale_GetFrameSize( iFrameW, iFrameH );
			ITexture *pCandidate = GetDefRT_Scene();
			if ( pCandidate && !pCandidate->IsError() && iFrameW >= 2 && iFrameH >= 2 )
			{
				pSceneRT = pCandidate;
				bHDRScene = true;
				worldView.x = 0;
				worldView.y = 0;
				worldView.width = iFrameW;
				worldView.height = iFrameH;
			}
		}
		else if ( DeferredRenderScale_IsActive() || r_deferred_aa.GetInt() >= 3 )
		{
			int iFrameW, iFrameH;
			DeferredRenderScale_GetFrameSize( iFrameW, iFrameH );
			// At native resolution the old LDR path drew straight to the
			// backbuffer, silently substituting FXAA for both TAA modes.
			ITexture *scene = GetDefRT_Scene();
			const bool nativeAA = r_deferred_aa.GetInt() >= 3 && iFrameW == view.width && iFrameH == view.height;
			if ( scene && !scene->IsError() && iFrameW >= 2 && iFrameH >= 2
				&& ( nativeAA || iFrameW < view.width || iFrameH < view.height ) )
			{
				pSceneRT = scene;
				worldView.x = 0;
				worldView.y = 0;
				worldView.width = iFrameW;
				worldView.height = iFrameH;
			}
		}
	}

	const bool bProbeCapture = bProfFrame && !saveRenderTarget && !building_cubemaps.GetBool() &&
		DeferredProbe_BeginFace( worldView, bHDRScene );
	CLightingEditor *pLightEditor = GetLightingEditor();

	if ( !bProbeCapture && pLightEditor->IsEditorActive() && !building_cubemaps.GetBool() )
		pLightEditor->GetEditorView( &worldView.origin, &worldView.angles );
	else
		pLightEditor->SetEditorView( &worldView.origin, &worldView.angles );

	// HL2RPM: Apply Halton(2,3) sub-pixel projection jitter for TAA (r_deferred_aa 3) on the main 3D view ONLY
	static bool s_bLastMainViewTAA = false;
	const bool bWantTAA = bProfFrame && saveRenderTarget == NULL && !building_cubemaps.GetBool()
		&& view.m_eStereoEye == STEREO_EYE_MONO && worldView.m_bDoBloomAndToneMapping
		&& ( r_deferred_aa.GetInt() >= 3 ) && ( pSceneRT != NULL )
		&& DeferredPostFX_CanDrawTAA( worldView.width, worldView.height, bHDRScene );
	int coveragePhase = 0;
	if ( bWantTAA )
	{
		coveragePhase = DeferredPostFX_ApplyTAAJitter( worldView );
	}
	else if ( bProfFrame && saveRenderTarget == NULL && s_bLastMainViewTAA )
	{
		DeferredPostFX_ResetTAA();
	}
	if ( bProfFrame && saveRenderTarget == NULL )
		s_bLastMainViewTAA = bWantTAA;

	m_CurrentView = worldView;

	if ( bProfFrame )
		GPUProf_FrameBegin();
	CCPUProfScope profRenderView( bProfFrame ? "renderview" : "renderview_nested" );

	C_BaseAnimating::AutoAllowBoneAccess boneaccess( true, true );
	VPROF( "CViewRender::RenderView" );
	tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "%s", __FUNCTION__ );

	g_pClientShadowMgr->AdvanceFrame();

	// A func_monitor reads _rt_Camera. Update it from the original, non-jittered
	// camera before binding the scaled main target. Composition is a small forward
	// pass, so an auxiliary camera never overwrites the main G-buffer or histories.
	static ConVarRef drawMonitors( "cl_drawmonitors" );
	if ( bProfFrame && !saveRenderTarget && !building_cubemaps.GetBool()
		&& !( whatToDraw & RENDERVIEW_SUPPRESSMONITORRENDERING ) && view.m_eStereoEye != STEREO_EYE_RIGHT
		&& drawMonitors.IsValid() && drawMonitors.GetBool() )
	{
		for ( C_PointCamera *camera = GetPointCameraList(); camera; camera = camera->m_pNext )
		{
			if ( !camera->IsActive() || camera->IsDormant() )
				continue;
			CPUPROF_SCOPE( "monitors" );
			GPUPROF_SCOPE( "monitors" );
			pRenderContext.GetFrom( materials );
			DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_COMPOSITION );
			pRenderContext.SafeRelease();
			DrawMonitors( view );
			pRenderContext.GetFrom( materials );
			DeferredSetRenderStage( pRenderContext, DEFERRED_RENDER_STAGE_INVALID );
			pRenderContext.SafeRelease();
			m_CurrentView = worldView;
			break;
		}
	}

	// Must be first
	render->SceneBegin();

#ifdef MAPBASE
	// Update map LUTs once from the player view. A nested monitor, reflection
	// or skybox must not reset the weights before the final LDR pass.
	if ( bProfFrame && !saveRenderTarget && !building_cubemaps.GetBool() )
		g_pColorCorrectionMgr->UpdateColorCorrection();
#endif

	pRenderContext.GetFrom( materials );
	pRenderContext->TurnOnToneMapping();
	pRenderContext.SafeRelease();

	// clear happens here probably
	extern ITexture *g_pMain3DViewTarget;
	g_pMain3DViewTarget = pSceneRT;
	SetupMain3DView( worldView, nClearFlags );
	g_pMain3DViewTarget = NULL;

	SetupCurrentView( worldView.origin, worldView.angles, VIEW_MAIN );

	unsigned int visFlags;
	SetupVis( worldView, visFlags, NULL );
	m_bMainViewVisDirty = false;

	{
		CPUPROF_SCOPE( "globals" );
		ProcessDeferredGlobals( worldView );
	}
	// HL2RPM: the occlusion buffer of the frame - before the lights are culled and the lists built
	{
		CPUPROF_SCOPE( "occlusion" );
		DeferredOcclusion_Setup( worldView );
	}
	{
		CPUPROF_SCOPE( "lightsetup" );
		GetLightingManager()->LightSetup( worldView );
	}

	// Force it to clear the framebuffer if they're in solid space.
	if ( ( nClearFlags & VIEW_CLEAR_COLOR ) == 0 )
	{
		if ( enginetrace->GetPointContents( worldView.origin ) == CONTENTS_SOLID )
		{
			nClearFlags |= VIEW_CLEAR_COLOR;
		}
	}

	// Force tone-mapping scale to neutral before the deferred pipeline.
	// The deferred system manages its own ambient / brightness through CDefLightGlobal
	// and does not rely on the engine's auto-exposure (cLightScale register c30).
	// Leaving the engine's auto-exposure active would multiply the composite output
	// by a frame-lagged HDR scalar, which is incorrect for the deferred pipeline and
	// causes the scene to go black at night.
	{
		CMatRenderContextPtr pRC( materials );
		pRC->SetToneMappingScaleLinear( Vector( 1.0f, 1.0f, 1.0f ) );
	}

	// Commit Linear FP16 HDR scene state so sky, aerial haze, mirrors and glass output linear HDR
	// into _rt_hl2rpm_scene (sub-views targeting 8-bit RTs temporarily toggle this off).
	s_bHDRSceneActive = bHDRScene;
	QUEUE_FIRE( CommitHDRSceneActive, bHDRScene );

	// Render world and all entities, particles, etc.
	{
		CMatRenderContextPtr pRC( materials );
		if ( coveragePhase && worldView.width < view.width )
		{
			const float ratio = (float)view.width / worldView.width;
			const int mip = clamp( RoundFloatToInt( logf( ratio ) * ( 256.0f / 0.69314718f ) ), 0, 256 );
			coveragePhase |= mip << 5;
		}
		pRC->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_COVERAGE, coveragePhase );
	}
	DeferredMotion_Enable( bWantTAA );
	const bool deferRain = ViewDrawSceneDeferred( worldView, nClearFlags, VIEW_MAIN, whatToDraw & RENDERVIEW_DRAWVIEWMODEL, bWantTAA );
	DeferredMotion_Enable( false );
	if ( coveragePhase )
	{
		CMatRenderContextPtr pRC( materials );
		pRC->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_COVERAGE, 0 );
	}

	// We can still use the 'current view' stuff set up in ViewDrawScene
	AllowCurrentViewAccess( true );

	// must happen before teardown
	pLightEditor->OnRender();

	GetLightingManager()->LightTearDown();

	engine->DrawPortals();

	DisableFog();

	// Finish scene
	render->SceneEnd();

	// Draw lightsources if enabled
	//render->DrawLights();

	RenderPlayerSprites();

	PixelVisibility_EndScene();

	// Prevent sound stutter if going slow
	engine->Sound_ExtraUpdate();

	#ifdef SHADEREDITOR
	g_ShaderEditorSystem->CustomPostRender();
	#endif

	// 0.5) Linear FP16 HDR Temporal Anti-Aliasing (TAA: Halton jitter + Catmull-Rom + YCoCg variance clip)
	//      Runs BEFORE Bloom & Tonemapping to eliminate geometric + specular aliasing & shimmer in HDR!
	const bool bAllowPost = bProfFrame && !building_cubemaps.GetBool() && worldView.m_bDoBloomAndToneMapping;
	if ( bProbeCapture )
		DeferredProbe_ReadFace( pSceneRT );
	ITexture *pPostSceneRT = pSceneRT;
	bool bTAARan = false;
	if ( bAllowPost && bWantTAA && pSceneRT )
	{
		GPUPROF_SCOPE( "taa" );
		CPUPROF_SCOPE( "taa" );
		ITexture *pTAAResolved = DeferredPostFX_DrawTAA( worldView, pSceneRT, bHDRScene );
		if ( pTAAResolved )
		{
			pPostSceneRT = pTAAResolved;
			bTAARan = true;
		}
	}

	// 1) Flicker-free Linear FP16 HDR Bokeh Depth of Field (runs on pSceneRT BEFORE tonemapping; main view only)
	if ( bAllowPost && !bTAARan )
	{
		GPUPROF_SCOPE( "dof" );
		DeferredPostFX_DrawDoF( worldView, bHDRScene );
	}
	else if ( bAllowPost && bTAARan && DeferredPostFX_WillDrawDoF() )
	{
		GPUPROF_SCOPE( "dof" );
		// The previous history is dead after resolve. Reuse it for DoF so
		// blurred colour and DoF alpha never overwrite next frame's depth.
		ITexture *pSpare = GetDefRT_TAAHist( pPostSceneRT == GetDefRT_TAAHist( 0 ) ? 1 : 0 );
		CViewSetup dofView = worldView;
		dofView.width = pPostSceneRT->GetActualWidth();
		dofView.height = pPostSceneRT->GetActualHeight();
		CMatRenderContextPtr pRC( materials );
		pRC->PushRenderTargetAndViewport( pSpare, 0, 0, dofView.width, dofView.height );
		if ( DeferredPostFX_DrawDoF( dofView, bHDRScene, pPostSceneRT ) )
			pPostSceneRT = pSpare;
		pRC->PopRenderTargetAndViewport();
	}

	if ( s_bHDRSceneActive )
	{
		s_bHDRSceneActive = false;
		const bool bHDROff = false;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROff );
	}

	// 2) Transition from pPostSceneRT (Linear FP16 HDR or scaled LDR) -> sRGB Backbuffer via
	//    Eye Adaptation + Karis HDR Bloom + Filmic Tonemapping (AgX / ACES / PBR Neutral)
	CViewSetup postView = worldView;
	if ( pPostSceneRT )
	{
		postView.x = view.x;
		postView.y = view.y;
		postView.width = view.width;
		postView.height = view.height;
	}

	const int iAAMode = bAllowPost ? r_deferred_aa.GetInt() : 0;
	const bool bSMAA = ( iAAMode == 2 );
	const bool bFXAA = ( iAAMode == 1 ) || ( iAAMode >= 3 && !bTAARan );
	const bool bPostFX = bAllowPost && DeferredPostFX_IsActive();
	// The directional filter samples the linear source at display resolution.
	// Preserve explicit AA modes and the edge visualization on the separate path.
	static ConVarRef upscale( "r_deferred_upscale" ), fxaaQuality( "r_deferred_fxaa_quality" );
	static ConVarRef fxaaDebug( "r_deferred_fxaa_debug" );
	DeferredResolve_t resolve = RESOLVE_DISPLAY;
	if ( bPostFX && pPostSceneRT && bHDRScene && worldView.width < view.width && worldView.height < view.height )
	{
		const int filter = upscale.GetInt();
		if ( iAAMode == 1 && filter == 3 && fxaaQuality.GetInt() <= 1 && !fxaaDebug.GetBool() )
			resolve = RESOLVE_DIRECTIONAL;
		else if ( bTAARan && ( filter == 1 || filter == 3 ) && iAAMode == 4 )
			resolve = RESOLVE_TEMPORAL;
	}
	const bool bDoPostFXAAOrCAS = bAllowPost && resolve == RESOLVE_DISPLAY &&
		( bFXAA || bSMAA || ( bPostFX && DeferredPostFX_WantsSharpen() ) );
	bool bColorCombined = false;
	bool bUpscalePushed = false;
	ITexture *pDirectFXAASource = NULL;
	if ( pPostSceneRT )
	{
		const int sw = bTAARan ? pPostSceneRT->GetActualWidth() : Max( 2, worldView.width );
		const int sh = bTAARan ? pPostSceneRT->GetActualHeight() : Max( 2, worldView.height );
		const int W = Max( 2, view.width ), H = Max( 2, view.height );
		CMatRenderContextPtr pRC( materials );

		if ( bPostFX )
		{
			GPUPROF_SCOPE( "postfx" );
			CPUPROF_SCOPE( "postfx" );
			// BloomPre (S/4 = 480x270) and Lum0 (16x9) sample finished pPostSceneRT directly (0 extra copies!)
			pRC->PushRenderTargetAndViewport( saveRenderTarget, view.x, view.y, W, H );
			bUpscalePushed = true;

			// HL2RPM: when FXAA/SMAA/CAS runs right after PostFX, render PostFX straight into a guaranteed 32-bit
			// RGBA8888 RT (_rt_hl2rpm_post_ldr, or _rt_FullFrameFB if already RGBA8/BGRA8) so post pass
			// avoids both a 1080p backbuffer copy AND 64-bit RGBA16 bandwidth, with valid alpha for packed luma!
			ITexture *pFB = NULL;
			if ( bDoPostFXAAOrCAS )
			{
				pFB = GetDefRT_PostLDR();
				if ( !pFB )
					pFB = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET );
			}
			if ( pFB && !pFB->IsError() && pFB->GetActualWidth() >= W && pFB->GetActualHeight() >= H )
			{
				CViewSetup fbView = postView;
				fbView.x = 0;
				fbView.y = 0;
				pRC->PushRenderTargetAndViewport( pFB, 0, 0, W, H );
				DeferredPostFX_Draw( fbView, pPostSceneRT, sw, sh, bHDRScene, bDoPostFXAAOrCAS, s_bVolumetricsPendingForPostFX, NULL );
				pRC->PopRenderTargetAndViewport();
				pDirectFXAASource = pFB;
			}
			else
			{
				const bool combine = bTAARan && bHDRScene && !bDoPostFXAAOrCAS &&
					!g_pIntroData && !saveRenderTarget && !mat_motion_blur_enabled.GetInt() &&
					!m_UnderWaterOverlayMaterial.IsValid() && g_SmokeFogOverlayAlpha <= 0.0f && CanCombineMapColorCorrection();
				bColorCombined = DeferredPostFX_Draw( postView, pPostSceneRT, sw, sh, bHDRScene,
					bDoPostFXAAOrCAS, s_bVolumetricsPendingForPostFX, NULL, resolve, combine );
			}
		}
		else
		{
			pRC->PushRenderTargetAndViewport( saveRenderTarget, view.x, view.y, W, H );
			bUpscalePushed = true;

			if ( pPostSceneRT->GetImageFormat() == IMAGE_FORMAT_RGBA16161616F )
			{
				// Never StretchRect RGBA16F directly to 8-bit backbuffer (D3DERR_INVALIDCALL)!
				Rect_t src = { 0, 0, sw, sh };
				Rect_t dst = { view.x, view.y, W, H };
				DeferredPostFX_BlitHDRToLDR( pRC, NULL, &src, &dst, pPostSceneRT );
			}
			else
			{
				Rect_t src = { 0, 0, sw, sh };
				Rect_t dst = { view.x, view.y, W, H };
				pRC->CopyTextureToRenderTargetEx( 0, pPostSceneRT, &src, &dst );
			}
		}
	}
	else if ( bPostFX )
	{
		GPUPROF_SCOPE( "postfx" );
		CPUPROF_SCOPE( "postfx" );
		DeferredPostFX_Draw( postView, NULL, 0, 0, false, bDoPostFXAAOrCAS );
	}

	// 3) Post-Tonemap Anti-Aliasing (r_deferred_aa: 2 = 3-pass SMAA 1x + edge-protected CAS w/ FXAA fallback,
	//    1 = crisp FXAA 3.11 Q29 + CAS, 0 = CAS sharpen only) at full native backbuffer resolution.
	bool bRanSMAA = false;
	if ( bDoPostFXAAOrCAS )
	{
		GPUPROF_SCOPE( "aa" );
		bRanSMAA = bSMAA && DeferredPostFX_DrawSMAA( postView, pDirectFXAASource );
		if ( !bRanSMAA )
			DrawDeferredFXAA( postView, bFXAA || bSMAA, pDirectFXAASource );
	}

	// The resolved HDR target is next frame's history. Draw on the
	// display surface after the final AA pass, before overlays and HUD.
	if ( deferRain && bTAARan )
	{
		GPUPROF_SCOPE( "rain" );
		WeatherRender_Rain( true );
	}

	if ( bProfFrame && !saveRenderTarget && worldView.m_eStereoEye == STEREO_EYE_MONO && !building_cubemaps.GetBool() )
	{
		s_nAAFrame = gpGlobals->framecount;
		s_nResolvedAA = bTAARan ? iAAMode : bRanSMAA ? 2 : ( bFXAA || bSMAA ) ? 1 : 0;
	}

	if ( bProfFrame && !saveRenderTarget && r_deferred_aa_info.GetBool() )
	{
		static float nextReport = 0.0f;
		if ( gpGlobals->realtime >= nextReport || gpGlobals->realtime + 1.0f < nextReport )
		{
			nextReport = gpGlobals->realtime + 1.0f;
			ITexture *history = GetDefRT_TAAHist( 0 );
			ITexture *spec = GetDefRT_Specular();
			const bool material16 = spec && spec->GetImageFormat() == IMAGE_FORMAT_RGBA16161616;
			// HDR wall tint also uses these bits when object motion is off.
			const bool motion16 = bTAARan && material16 && DeferredObjectMotion_IsActive();
			Msg( "[aa] requested=%d active=%d frame=%dx%d history=%dx%d depth=%d motion16=%d material16=%d\n",
				r_deferred_aa.GetInt(), s_nResolvedAA, worldView.width, worldView.height,
				history ? history->GetActualWidth() : 0, history ? history->GetActualHeight() : 0,
				GetDefRT_TAADepthPrev() ? 1 : 0, motion16 ? 1 : 0, material16 ? 1 : 0 );
			Msg( "[aa-cache] hist=%d%d depth=%d smaa=%d%d\n",
				materials->IsTextureLoaded( "_rt_hl2rpm_taa_hist0" ), materials->IsTextureLoaded( "_rt_hl2rpm_taa_hist1" ),
				materials->IsTextureLoaded( "_rt_hl2rpm_taa_depth_prev" ), materials->IsTextureLoaded( "_rt_hl2rpm_smaa_edges" ),
				materials->IsTextureLoaded( "_rt_hl2rpm_smaa_blend" ) );
		}
	}

	if ( g_pIntroData && bProfFrame && !saveRenderTarget && !building_cubemaps.GetBool() && r_deferred_intro.GetBool() )
	{
		GPUPROF_SCOPE( "intro" );
		CPUPROF_SCOPE( "intro" );
		render->SceneBegin();
		ViewDrawScene_Intro( postView, nClearFlags, *g_pIntroData );
		render->SceneEnd();
		SetupCurrentView( worldView.origin, worldView.angles, VIEW_MAIN );
	}

	// 4) Engine LDR screen-space effects on the sRGB backbuffer (motion blur, underwater warp,
	//    smoke overlay, color correction) - safe from D3D9 FP16->RGBA8 StretchRect mismatches.
	if ( !building_cubemaps.GetBool() && worldView.m_bDoBloomAndToneMapping )
	{
		if ( ( mat_motion_blur_enabled.GetInt() ) && ( g_pMaterialSystemHardwareConfig->GetDXSupportLevel() >= 90 ) )
		{
			GPUPROF_SCOPE( "motionblur" );
			pRenderContext.GetFrom( materials );
			{
				PIXEVENT( pRenderContext, "DoImageSpaceMotionBlur" );
				DoImageSpaceMotionBlur( postView );
			}
			pRenderContext.SafeRelease();
		}
	}

	GetClientModeNormal()->DoPostScreenSpaceEffects( &postView );

	if ( r_deferred_water_debug.GetBool() && m_UnderWaterOverlayMaterial.IsValid() )
	{
		static float s_flNextOverlayPrint = 0.0f;
		if ( gpGlobals->realtime >= s_flNextOverlayPrint )
		{
			s_flNextOverlayPrint = gpGlobals->realtime + 1.0f;
			Msg( "[water] underwater overlay %s\n", m_UnderWaterOverlayMaterial->GetName() );
		}
	}

	if ( m_UnderWaterOverlayMaterial.IsValid() )
	{
		GPUPROF_SCOPE( "water_warp" );
		CPUPROF_SCOPE( "water_warp" );
		DrawUnderwaterOverlay();
	}
	DrawSmokeFogOverlay();

	if ( !building_cubemaps.GetBool() && worldView.m_bDoBloomAndToneMapping )
	{
		GPUPROF_SCOPE( "enginepost" );
		CPUPROF_SCOPE( "enginepost" );
		pRenderContext.GetFrom( materials );
		{
			PIXEVENT( pRenderContext, "DoEnginePostProcessing" );

			bool bFlashlightIsOn = false;
			C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
			if ( pLocal )
			{
				bFlashlightIsOn = pLocal->IsEffectActive( EF_DIMLIGHT );
			}
			DoEnginePostProcessing( postView.x, postView.y, postView.width, postView.height, bFlashlightIsOn, false, bColorCombined );
		}
		pRenderContext.SafeRelease();
	}

	if ( bProfFrame && !saveRenderTarget && !building_cubemaps.GetBool() )
	{
		HL2RPMSaveClient_CaptureFrame( postView.x, postView.y, postView.width, postView.height );
		WeatherRender_SurfaceDebug( postView );
	}

	// HL2RPM: the view of a wounded man without the suit - red edges, vessels, clouding
	// (hl2rpm_vitals.cpp); on the finished frame, under the engine's fades and the HUD
	if ( !building_cubemaps.GetBool() && worldView.m_bDoBloomAndToneMapping )
		HL2RPM_Vitals_DrawScreenEffect( postView.x, postView.y, postView.width, postView.height );

	// Overlay screen fade on entire screen (see above: on the finished frame)
	{
		byte color[4];
		bool blend;
		vieweffects->GetFadeParams( &color[0], &color[1], &color[2], &color[3], &blend );
		IMaterial* pMaterial = blend ? m_ModulateSingleColor : m_TranslucentSingleColor;
		render->ViewDrawFade( color, pMaterial );
		PerformScreenOverlay( postView.x, postView.y, postView.width, postView.height );
	}

	// And here are the screen-space effects

	if ( IsPC() )
	{
		tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "GrabPreColorCorrectedFrame" );

		// Grab the pre-color corrected frame for editing purposes
		engine->GrabPreColorCorrectedFrame( postView.x, postView.y, postView.width, postView.height );
	}

	PerformScreenSpaceEffects( postView.x, postView.y, postView.width, postView.height );

	// (the back buffer pushed for the frame brought up to it)
	if ( bUpscalePushed )
	{
		CMatRenderContextPtr pRC( materials );
		pRC->PopRenderTargetAndViewport();
	}

	if ( g_pMaterialSystemHardwareConfig->GetHDRType() == HDR_TYPE_INTEGER )
	{
		pRenderContext.GetFrom( materials );
		pRenderContext->SetToneMappingScaleLinear(Vector(1,1,1));
		pRenderContext.SafeRelease();
	}

	CleanupMain3DView( worldView );

	pRenderContext = materials->GetRenderContext();
	pRenderContext->SetRenderTarget( saveRenderTarget );
	pRenderContext.SafeRelease();

	// HL2RPM: the model on the card of an item, for the window that paints after this
	if ( !building_cubemaps.GetBool() )
	{
		RPMItemPreview_Render();
		RPMLockpick_Render();
	}

	// Draw the overlay
	if ( m_bDrawOverlay )
	{
		tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "DrawOverlay" );

		// This allows us to be ok if there are nested overlay views
		const CViewSetup currentView = m_CurrentView;
		CViewSetup tempView = m_OverlayViewSetup;
		tempView.fov = ScaleFOVByWidthRatio( tempView.fov, tempView.m_flAspectRatio / ( 4.0f / 3.0f ) );
		tempView.m_bDoBloomAndToneMapping = false;	// FIXME: Hack to get Mark up and running
		m_bDrawOverlay = false;
		RenderView( tempView, m_OverlayClearFlags, m_OverlayDrawFlags );
		m_CurrentView = currentView;
	}

	if ( mat_viewportupscale.GetBool() && mat_viewportscale.GetFloat() < 1.0f )
	{
		#pragma warning(suppress: 4456)
		CMatRenderContextPtr pRenderContext( materials );

		ITexture	*pFullFrameFB1 = materials->FindTexture( "_rt_FullFrameFB1", TEXTURE_GROUP_RENDER_TARGET );
		IMaterial	*pCopyMaterial = materials->FindMaterial( "dev/upscale", TEXTURE_GROUP_OTHER );
		pCopyMaterial->IncrementReferenceCount();

		Rect_t	DownscaleRect, UpscaleRect;

		DownscaleRect.x = worldView.x;
		DownscaleRect.y = worldView.y;
		DownscaleRect.width = worldView.width;
		DownscaleRect.height = worldView.height;

		UpscaleRect.x = worldView.m_nUnscaledX;
		UpscaleRect.y = worldView.m_nUnscaledY;
		UpscaleRect.width = worldView.m_nUnscaledWidth;
		UpscaleRect.height = worldView.m_nUnscaledHeight;

		pRenderContext->CopyRenderTargetToTextureEx( pFullFrameFB1, 0, &DownscaleRect, &DownscaleRect );
		pRenderContext->DrawScreenSpaceRectangle( pCopyMaterial, UpscaleRect.x, UpscaleRect.y, UpscaleRect.width, UpscaleRect.height,
			DownscaleRect.x, DownscaleRect.y, DownscaleRect.x+DownscaleRect.width-1, DownscaleRect.y+DownscaleRect.height-1,
			pFullFrameFB1->GetActualWidth(), pFullFrameFB1->GetActualHeight() );

		pCopyMaterial->DecrementReferenceCount();
	}

	// if we're in VR mode we might need to override the render target
	if( UseVR() )
	{
		saveRenderTarget = g_pSourceVR->GetRenderTarget( (ISourceVirtualReality::VREye)(worldView.m_eStereoEye - 1), ISourceVirtualReality::RT_Color );
	}

	if ( bProfFrame )
		GPUProf_FrameEnd();
	s_nRenderViewDepth--;

	// Draw the 2D graphics at native full-screen postView resolution (not scaled 3D worldView!)
	render->Push2DView( postView, 0, saveRenderTarget, GetFrustum() );

	Render2DEffectsPreHUD( postView );

	if ( whatToDraw & RENDERVIEW_DRAWHUD )
	{
		VPROF_BUDGET( "VGui_DrawHud", VPROF_BUDGETGROUP_OTHER_VGUI );
		int viewWidth = worldView.m_nUnscaledWidth;
		int viewHeight = worldView.m_nUnscaledHeight;
		int viewActualWidth = worldView.m_nUnscaledWidth;
		int viewActualHeight = worldView.m_nUnscaledHeight;
		int viewX = worldView.m_nUnscaledX;
		int viewY = worldView.m_nUnscaledY;
		int viewFramebufferX = 0;
		int viewFramebufferY = 0;
		int viewFramebufferWidth = viewWidth;
		int viewFramebufferHeight = viewHeight;
		bool bClear = false;
		bool bPaintMainMenu = false;
		ITexture *pTexture = NULL;
		if( UseVR() )
		{
			if( g_ClientVirtualReality.ShouldRenderHUDInWorld() )
			{
				pTexture = materials->FindTexture( "_rt_gui", NULL, false );
				if( pTexture )
				{
					bPaintMainMenu = true;
					bClear = true;
					viewX = 0;
					viewY = 0;
					viewActualWidth = pTexture->GetActualWidth();
					viewActualHeight = pTexture->GetActualHeight();

					vgui::surface()->GetScreenSize( viewWidth, viewHeight );

					viewFramebufferX = 0;
					if( worldView.m_eStereoEye == STEREO_EYE_RIGHT && !saveRenderTarget )
						viewFramebufferX = viewFramebufferWidth;
					viewFramebufferY = 0;
				}
			}
			else
			{
				viewFramebufferX = worldView.m_eStereoEye == STEREO_EYE_RIGHT ? viewWidth : 0;
				viewFramebufferY = 0;
			}
		}

		// Get the render context out of materials to avoid some debug stuff.
		// WARNING THIS REQUIRES THE .SafeRelease below or it'll never release the ref
		pRenderContext = materials->GetRenderContext();

		// clear depth in the backbuffer before we push the render target
		if( bClear )
		{
			pRenderContext->ClearBuffers( false, true, true );
		}

		// constrain where VGUI can render to the view
		pRenderContext->PushRenderTargetAndViewport( pTexture, NULL, viewX, viewY, viewActualWidth, viewActualHeight );
		// If drawing off-screen, force alpha for that pass
		if (pTexture)
		{
			pRenderContext->OverrideAlphaWriteEnable( true, true );
		}

		// let vgui know where to render stuff for the forced-to-framebuffer panels
		if( UseVR() )
		{
			g_pMatSystemSurface->SetFullscreenViewportAndRenderTarget( viewFramebufferX, viewFramebufferY, viewFramebufferWidth, viewFramebufferHeight, saveRenderTarget );
		}

		// clear the render target if we need to
		if( bClear )
		{
			pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
			pRenderContext->ClearBuffers( true, false );
		}
		pRenderContext.SafeRelease();

		tmZone( TELEMETRY_LEVEL0, TMZF_NONE, "VGui_DrawHud", __FUNCTION__ );

		// paint the vgui screen
		VGui_PreRender();

		// Make sure the client .dll root panel is at the proper point before doing the "SolveTraverse" calls
		vgui::VPANEL root = enginevgui->GetPanel( PANEL_CLIENTDLL );
		if ( root != 0 )
		{
			vgui::ipanel()->SetSize( root, viewWidth, viewHeight );
		}
		// Same for client .dll tools
		root = enginevgui->GetPanel( PANEL_CLIENTDLL_TOOLS );
		if ( root != 0 )
		{
			vgui::ipanel()->SetSize( root, viewWidth, viewHeight );
		}

		// The crosshair, etc. needs to get at the current setup stuff
		AllowCurrentViewAccess( true );

		// Draw the in-game stuff based on the actual viewport being used
		render->VGui_Paint( PAINT_INGAMEPANELS );

		// maybe paint the main menu and cursor too if we're in stereo hud mode
		if( bPaintMainMenu )
			render->VGui_Paint( PAINT_UIPANELS | PAINT_CURSOR );

		AllowCurrentViewAccess( false );

		VGui_PostRender();

		g_pClientMode->PostRenderVGui();
		pRenderContext = materials->GetRenderContext();
		if (pTexture)
		{
			pRenderContext->OverrideAlphaWriteEnable( false, true );
		}
		pRenderContext->PopRenderTargetAndViewport();

		if ( UseVR() )
		{
			// figure out if we really want to draw the HUD based on freeze cam
			C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
			bool bInFreezeCam = ( pPlayer && pPlayer->GetObserverMode() == OBS_MODE_FREEZECAM );

			// draw the HUD after the view model so its "I'm closer" depth queues work right.
			if( !bInFreezeCam && g_ClientVirtualReality.ShouldRenderHUDInWorld() )
			{
				// Now we've rendered the HUD to its texture, actually get it on the screen.
				// Since we're drawing it as a 3D object, we need correctly set up frustum, etc.
				int ClearFlags = 0;
				SetupMain3DView( worldView, ClearFlags );

				// TODO - a bit of a shonky test - basically trying to catch the main menu, the briefing screen, the loadout screen, etc.
				bool bTranslucent = !g_pMatSystemSurface->IsCursorVisible();
				g_ClientVirtualReality.RenderHUDQuad( g_pClientMode->ShouldBlackoutAroundHUD(), bTranslucent );
				CleanupMain3DView( worldView );
			}
		}

		pRenderContext->Flush();
		pRenderContext.SafeRelease();
	}

	CDebugViewRender::Draw2DDebuggingInfo( postView );

	Render2DEffectsPostHUD( postView );

	// We can no longer use the 'current view' stuff set up in ViewDrawScene
	AllowCurrentViewAccess( false );

	if ( IsPC() )
	{
		CDebugViewRender::GenerateOverdrawForTesting();
	}

	render->PopView( GetFrustum() );
	FlushWorldLists();

	m_CurrentView = worldView;
}

void CDeferredViewRender::ProcessDeferredGlobals( const CViewSetup &view )
{
	VMatrix matPerspective, matView, matViewProj, screen2world;
	matView.Identity();
	matView.SetupMatrixOrgAngles( vec3_origin, view.angles );

	MatrixSourceToDeviceSpace( matView );

	#ifdef SHADEREDITOR
	g_ShaderEditorSystem->SetMainViewMatrix( matView );
	#endif

	matView = matView.Transpose3x3();
	Vector viewPosition;

	Vector3DMultiply( matView, view.origin, viewPosition );
	matView.SetTranslation( -viewPosition );
	// HL2RPM: the projection the engine builds for the view - off-center while TAA jitters it
	// (the deferred passes' rays and the main view's world -> screen matrix must follow)
	if ( view.m_bOffCenter )
	{
		MatrixBuildPerspectiveOffCenterX( matPerspective, view.fov, view.m_flAspectRatio,
			view.zNear, view.zFar, view.m_flOffCenterBottom, view.m_flOffCenterTop,
			view.m_flOffCenterLeft, view.m_flOffCenterRight );
	}
	else
	{
		MatrixBuildPerspectiveX( matPerspective, view.fov, view.m_flAspectRatio,
			view.zNear, view.zFar );
	}
	MatrixMultiply( matPerspective, matView, matViewProj );

	MatrixInverseGeneral( matViewProj, screen2world );

	GetLightingManager()->SetRenderConstants( screen2world, view );

	// The G-buffer stores forward distance. At unit depth a point in
	// device view space has z = -1. Solve for x and y directly, including
	// off-centre projections. Subtracting two large world positions at
	// zFar after a homogeneous divide amplifies the camera's rounding error.
	const Vector axisX( matView[0][0], matView[0][1], matView[0][2] );
	const Vector axisY( matView[1][0], matView[1][1], matView[1][2] );
	const Vector axisZ( matView[2][0], matView[2][1], matView[2][2] );
	const Vector rayRight = axisX * ( 1.0f / matPerspective[0][0] );
	const Vector rayUp = axisY * ( 1.0f / matPerspective[1][1] );
	const Vector rayCenter = rayRight * matPerspective[0][2] + rayUp * matPerspective[1][2] - axisZ;

	Vector fwd;
	AngleVectors( view.angles, &fwd );

	VMatrix frustumDeltas;
	frustumDeltas.Identity();
	frustumDeltas.SetBasisVectors( rayCenter, rayRight, rayUp );

	// HL2RPM: world -> screen texture coords of this (main) view (+ exact D3D9 half-texel center alignment!)
	{
		VMatrix matScaleBias;
		MatrixBuildScale( matScaleBias, 0.5f, -0.5f, 1.0f );
		matScaleBias[0][3] = 0.5f + 0.5f / (float)Max( view.width, 1 );
		matScaleBias[1][3] = 0.5f + 0.5f / (float)Max( view.height, 1 );
		VMatrix matWorldToScreenTex;
		MatrixMultiply( matScaleBias, matViewProj, matWorldToScreenTex );
		QUEUE_FIRE( CommitMainViewToScreenTex, matWorldToScreenTex );
		DeferredGI_SetMainViewMatrix( view.origin, fwd, matWorldToScreenTex );

		// Also build UNJITTERED world -> screen tex UV matrix for exact zero-swim TAA reprojection
		VMatrix matUnjitW2S = matWorldToScreenTex;
		if ( view.m_bOffCenter )
		{
			VMatrix matPerspUnjit, matVPUnjit;
			MatrixBuildPerspectiveX( matPerspUnjit, view.fov, view.m_flAspectRatio, view.zNear, view.zFar );
			MatrixMultiply( matPerspUnjit, matView, matVPUnjit );
			MatrixMultiply( matScaleBias, matVPUnjit, matUnjitW2S );
		}
		DeferredPostFX_SetTAAViewMatrices( view.origin, fwd, view.fov, matUnjitW2S );
	}

	const VMatrix matFrustumT = frustumDeltas.Transpose3x3();
	s_vecMainCommonOrigin = view.origin;
	s_vecMainCommonFwd = fwd;
	s_flMainCommonNear = view.zNear;
	s_flMainCommonFar = view.zFar;
	s_matMainCommonFrustum = matFrustumT;
	s_bMainCommonValid = true;
#if DEFCFG_BILATERAL_DEPTH_TEST
	VMatrix matWorldToCameraDepthTex;
	MatrixBuildScale( matWorldToCameraDepthTex, 0.5f, -0.5f, 1.0f );
	matWorldToCameraDepthTex[0][3] = matWorldToCameraDepthTex[1][3] = 0.5f;
	MatrixMultiply( matWorldToCameraDepthTex, matViewProj, matWorldToCameraDepthTex );
	s_matMainCommonWorldToDepthTex = matWorldToCameraDepthTex.Transpose();

	QUEUE_FIRE( CommitCommonData, view.origin, fwd, view.zNear, view.zFar, matFrustumT, s_matMainCommonWorldToDepthTex );
#else
	QUEUE_FIRE( CommitCommonData, view.origin, fwd, view.zNear, view.zFar, matFrustumT );
#endif
}

IMesh *CDeferredViewRender::GetRadiosityScreenGrid( const int iCascade )
{
	if ( m_pMesh_RadiosityScreenGrid[iCascade] == NULL )
	{
		Assert( m_pMesh_RadiosityScreenGrid[iCascade] == NULL );

		const bool bFar = iCascade == 1;

		m_pMesh_RadiosityScreenGrid[iCascade] = CreateRadiosityScreenGrid(
			Vector2D( 0, (bFar?0.5f:0) ),
			bFar ? RADIOSITY_BUFFER_GRID_STEP_SIZE_FAR : RADIOSITY_BUFFER_GRID_STEP_SIZE_CLOSE );
	}

	Assert( m_pMesh_RadiosityScreenGrid[iCascade] != NULL );

	return m_pMesh_RadiosityScreenGrid[iCascade];
}

IMesh *CDeferredViewRender::CreateRadiosityScreenGrid( const Vector2D &vecViewportBase,
	const float flWorldStepSize )
{
	VertexFormat_t format = VERTEX_POSITION
		| VERTEX_TEXCOORD_SIZE( 0, 4 )
		| VERTEX_TEXCOORD_SIZE( 1, 4 )
		| VERTEX_TANGENT_S;

	const float flTexelGridMargin = 1.5f / RADIOSITY_BUFFER_SAMPLES_XY;
	const float flTexelHalf[2] = { 0.5f / RADIOSITY_BUFFER_VIEWPORT_SX,
		0.5f / RADIOSITY_BUFFER_VIEWPORT_SY };

	const float flLocalCoordSingle = 1.0f / RADIOSITY_BUFFER_GRIDS_PER_AXIS;
	const float flLocalCoords[4][2] = {
		0, 0,
		flLocalCoordSingle, 0,
		flLocalCoordSingle, flLocalCoordSingle,
		0, flLocalCoordSingle,
	};

	CMatRenderContextPtr pRenderContext( materials );
	IMesh *pRet = pRenderContext->CreateStaticMesh(
		format, TEXTURE_GROUP_OTHER );

	CMeshBuilder meshBuilder;
	meshBuilder.Begin( pRet, MATERIAL_QUADS,
		RADIOSITY_BUFFER_GRIDS_PER_AXIS * RADIOSITY_BUFFER_GRIDS_PER_AXIS );

	float flGridOrigins[RADIOSITY_BUFFER_SAMPLES_Z][2];
	for ( int i = 0; i < RADIOSITY_BUFFER_SAMPLES_Z; i++ )
	{
		int x = i % RADIOSITY_BUFFER_GRIDS_PER_AXIS;
		int y = i / RADIOSITY_BUFFER_GRIDS_PER_AXIS;

		flGridOrigins[i][0] = x * flLocalCoordSingle + flTexelHalf[0];
		flGridOrigins[i][1] = y * flLocalCoordSingle + flTexelHalf[1];
	}

	const float flGridSize = flWorldStepSize * RADIOSITY_BUFFER_SAMPLES_XY;
	const float flLocalGridSize[4][2] = {
		0, 0,
		flGridSize, 0,
		flGridSize, flGridSize,
		0, flGridSize,
	};
	const float flLocalGridLimits[4][2] = {
		-flTexelGridMargin, -flTexelGridMargin,
		1 + flTexelGridMargin, -flTexelGridMargin,
		1 + flTexelGridMargin, 1 + flTexelGridMargin,
		-flTexelGridMargin, 1 + flTexelGridMargin,
	};

	for ( int x = 0; x < RADIOSITY_BUFFER_GRIDS_PER_AXIS; x++ )
	{
		for ( int y = 0; y < RADIOSITY_BUFFER_GRIDS_PER_AXIS; y++ )
		{
			const int iIndexLocal = x + y * RADIOSITY_BUFFER_GRIDS_PER_AXIS;
			const int iIndicesOne[2] = { Min( RADIOSITY_BUFFER_SAMPLES_Z - 1, iIndexLocal + 1 ), Max( 0, iIndexLocal - 1 ) };

			for ( int q = 0; q < 4; q++ )
			{
				meshBuilder.Position3f(
					(x * flLocalCoordSingle + flLocalCoords[q][0]) * 2 - flLocalCoordSingle * RADIOSITY_BUFFER_GRIDS_PER_AXIS,
					flLocalCoordSingle * RADIOSITY_BUFFER_GRIDS_PER_AXIS - (y * flLocalCoordSingle + flLocalCoords[q][1]) * 2,
					0 );

				meshBuilder.TexCoord4f( 0,
					(flGridOrigins[iIndexLocal][0] + flLocalCoords[q][0]) * RADIOSITY_UVRATIO_X + vecViewportBase.x,
					(flGridOrigins[iIndexLocal][1] + flLocalCoords[q][1]) * RADIOSITY_UVRATIO_Y + vecViewportBase.y,
					flLocalGridLimits[q][0],
					flLocalGridLimits[q][1] );

				meshBuilder.TexCoord4f( 1,
					(flGridOrigins[iIndicesOne[0]][0] + flLocalCoords[q][0]) * RADIOSITY_UVRATIO_X + vecViewportBase.x,
					(flGridOrigins[iIndicesOne[0]][1] + flLocalCoords[q][1]) * RADIOSITY_UVRATIO_Y + vecViewportBase.y,
					(flGridOrigins[iIndicesOne[1]][0] + flLocalCoords[q][0]) * RADIOSITY_UVRATIO_X + vecViewportBase.x,
					(flGridOrigins[iIndicesOne[1]][1] + flLocalCoords[q][1]) * RADIOSITY_UVRATIO_Y + vecViewportBase.y );

				meshBuilder.TangentS3f( flLocalGridSize[q][0],
					flLocalGridSize[q][1],
					iIndexLocal * flWorldStepSize );

				meshBuilder.AdvanceVertex();
			}
		}
	}

	meshBuilder.End();

	return pRet;
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CBaseWaterViewDeferred::CalcWaterEyeAdjustments( const VisibleFogVolumeInfo_t &fogInfo,
											 float &newWaterHeight, float &waterZAdjust, bool bSoftwareUserClipPlane )
{
	if( !bSoftwareUserClipPlane )
	{
		newWaterHeight = fogInfo.m_flWaterHeight;
		waterZAdjust = 0.0f;
		return;
	}

	newWaterHeight = fogInfo.m_flWaterHeight;
	float eyeToWaterZDelta = origin[2] - fogInfo.m_flWaterHeight;
	static ConVarRef r_eyewaterepsilon( "r_eyewaterepsilon" );
	float epsilon = r_eyewaterepsilon.IsValid() ? r_eyewaterepsilon.GetFloat() : 10.0f;
	waterZAdjust = 0.0f;
	if( fabs( eyeToWaterZDelta ) < epsilon )
	{
		if( eyeToWaterZDelta > 0 )
		{
			newWaterHeight = origin[2] - epsilon;
		}
		else
		{
			newWaterHeight = origin[2] + epsilon;
		}
		waterZAdjust = newWaterHeight - fogInfo.m_flWaterHeight;
	}

	//	Warning( "view.origin[2]: %f newWaterHeight: %f fogInfo.m_flWaterHeight: %f waterZAdjust: %f\n",
	//		( float )view.origin[2], newWaterHeight, fogInfo.m_flWaterHeight, waterZAdjust );
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CBaseWaterViewDeferred::CSoftwareIntersectionView::Setup( bool bAboveWater )
{
	BaseClass::Setup( *GetOuter() );

	m_DrawFlags = 0;
	m_DrawFlags = ( bAboveWater ) ? DF_RENDER_UNDERWATER : DF_RENDER_ABOVEWATER;
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CBaseWaterViewDeferred::CSoftwareIntersectionView::Draw()
{
	PushComposite();
	DrawSetup( GetOuter()->m_waterHeight, m_DrawFlags, GetOuter()->m_waterZAdjust );
	DrawExecute( GetOuter()->m_waterHeight, CurrentViewID(), GetOuter()->m_waterZAdjust );
	PopComposite();
}

//-----------------------------------------------------------------------------
// Draws the scene when the view point is above the level of the water
//-----------------------------------------------------------------------------
void CAboveWaterViewDeferred::Setup( const CViewSetup &view, bool bDrawSkybox, const VisibleFogVolumeInfo_t &fogInfo, const WaterRenderInfo_t& waterInfo )
{
	BaseClass::Setup( view );

	m_bSoftwareUserClipPlane = g_pMaterialSystemHardwareConfig->UseFastClipping();

	CalcWaterEyeAdjustments( fogInfo, m_waterHeight, m_waterZAdjust, m_bSoftwareUserClipPlane );

	// BROKEN STUFF!
	if ( m_waterZAdjust == 0.0f )
	{
		m_bSoftwareUserClipPlane = false;
	}

	m_DrawFlags = DF_RENDER_ABOVEWATER | DF_DRAW_ENTITITES;
	m_ClearFlags = VIEW_CLEAR_DEPTH;

#ifdef PORTAL
	if( g_pPortalRender->ShouldObeyStencilForClears() )
		m_ClearFlags |= VIEW_CLEAR_OBEY_STENCIL;
#endif

	if ( bDrawSkybox )
	{
		m_DrawFlags |= DF_DRAWSKYBOX;
	}

	if ( waterInfo.m_bDrawWaterSurface )
	{
		m_DrawFlags |= DF_RENDER_WATER;
	}
	if ( !waterInfo.m_bRefract && !waterInfo.m_bOpaqueWater )
	{
		m_DrawFlags |= DF_RENDER_UNDERWATER;
	}

	m_fogInfo = fogInfo;
	m_waterInfo = waterInfo;
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CAboveWaterViewDeferred::DrawWaterSubViewsOnly( bool &bSubViewsRan )
{
	if ( m_waterInfo.m_bReflect )
	{
		m_ReflectionView.Setup( m_waterInfo.m_bReflectEntities );
		m_pMainView->AddViewToScene( &m_ReflectionView );
		bSubViewsRan = true;
	}
	if ( m_waterInfo.m_bRefract )
	{
		m_RefractionView.Setup();
		m_pMainView->AddViewToScene( &m_RefractionView );
		bSubViewsRan = true;
	}
}

void CAboveWaterViewDeferred::Draw()
{
	VPROF( "CViewRender::ViewDrawScene_EyeAboveWater" );

	// eye is outside of water

	CMatRenderContextPtr pRenderContext( materials );

	// render the reflection
	if( m_waterInfo.m_bReflect )
	{
		m_ReflectionView.Setup( m_waterInfo.m_bReflectEntities );
		m_pMainView->AddViewToScene( &m_ReflectionView );
	}

	bool bViewIntersectsWater = false;

	// render refraction
	if ( m_waterInfo.m_bRefract )
	{
		m_RefractionView.Setup();
		m_pMainView->AddViewToScene( &m_RefractionView );

		if( !m_bSoftwareUserClipPlane )
		{
			bViewIntersectsWater = DoesViewPlaneIntersectWater( m_fogInfo.m_flWaterHeight, m_fogInfo.m_nVisibleFogVolume );
		}
	}
	else if ( !( m_DrawFlags & DF_DRAWSKYBOX ) )
	{
		m_ClearFlags |= VIEW_CLEAR_COLOR;
	}

#ifdef PORTAL
	if( g_pPortalRender->ShouldObeyStencilForClears() )
		m_ClearFlags |= VIEW_CLEAR_OBEY_STENCIL;
#endif

	// NOTE!!!!!  YOU CAN ONLY DO THIS IF YOU HAVE HARDWARE USER CLIP PLANES!!!!!!
	bool bHardwareUserClipPlanes = !g_pMaterialSystemHardwareConfig->UseFastClipping();
	if( bViewIntersectsWater && bHardwareUserClipPlanes )
	{
		// This is necessary to keep the non-water fogged world from drawing underwater in
		// the case where we want to partially see into the water.
		m_DrawFlags |= DF_CLIP_Z | DF_CLIP_BELOW;
	}

	// render the world
	PushComposite();
	DrawSetup( m_waterHeight, m_DrawFlags, m_waterZAdjust );
	EnableWorldFog();
	DrawExecute( m_waterHeight, CurrentViewID(), m_waterZAdjust );
	PopComposite();

	if ( m_waterInfo.m_bRefract )
	{
		if ( m_bSoftwareUserClipPlane )
		{
			m_SoftwareIntersectionView.Setup( true );
			m_SoftwareIntersectionView.Draw( );
		}
		else if ( bViewIntersectsWater )
		{
			m_IntersectionView.Setup();
			m_pMainView->AddViewToScene( &m_IntersectionView );
		}
	}
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CAboveWaterViewDeferred::CReflectionView::Setup( bool bReflectEntities )
{
	BaseClass::Setup( *GetOuter() );

	m_ClearFlags = VIEW_CLEAR_DEPTH;

	// NOTE: Clearing the color is unnecessary since we're drawing the skybox
	// and dest-alpha is never used in the reflection
	m_DrawFlags = DF_RENDER_REFLECTION | DF_CLIP_Z | DF_CLIP_BELOW |
		DF_RENDER_ABOVEWATER;

	// NOTE: This will cause us to draw the 2d skybox in the reflection
	// (which we want to do instead of drawing the 3d skybox)
	m_DrawFlags |= DF_DRAWSKYBOX;

	if( bReflectEntities )
	{
		m_DrawFlags |= DF_DRAW_ENTITITES;
	}
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CAboveWaterViewDeferred::CReflectionView::Draw()
{
	GPUPROF_SCOPE( "waterrefl" );
#ifdef PORTAL
	g_pPortalRender->WaterRenderingHandler_PreReflection();
#endif

	// Store off view origin and angles and set the new view
	const view_id_t nSaveViewID = CurrentViewID();
	const Vector vecSaveOrigin = CurrentViewOrigin();
	const QAngle angSaveAngles = CurrentViewAngles();
	SetupCurrentView( origin, angles, VIEW_REFLECTION );

	// Disable occlusion visualization in reflection
	static ConVarRef r_visocclusion( "r_visocclusion" );
	const int bVisOcclusion = r_visocclusion.IsValid() ? r_visocclusion.GetInt() : 0;
	if ( r_visocclusion.IsValid() )
		r_visocclusion.SetValue( 0 );

	PushComposite();

	DrawSetup( GetOuter()->m_fogInfo.m_flWaterHeight, m_DrawFlags, 0.0f, GetOuter()->m_fogInfo.m_nVisibleFogVolumeLeaf );

	// HL2RPM: the composite shaders take the lighting from the main view's light buffer;
	// in a reflection they have to find the reflected point there first (REFLECTVIEW).
	// The main camera's projection cannot be reused. The sky shader can
	// still sample the angular cloud cache with its reflected view ray.
	const bool bCloudsValid = WeatherRender_IsCloudTextureValid();
	if ( bCloudsValid )
		WeatherRender_SetCloudTextureValid( false );
	const bool bReflectionOn = true;
	QUEUE_FIRE( CommitReflectionView, bReflectionOn );
	const bool bSavedSkySkip = s_bMainViewSkySkipActive;
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = false;
		const bool bSkipOff = false;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOff );
	}
	const bool bSavedHDRScene = s_bHDRSceneActive;
	if ( bSavedHDRScene )
	{
		s_bHDRSceneActive = false;
		const bool bHDROff = false;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROff );
	}

	EnableWorldFog();
	DrawExecute( GetOuter()->m_fogInfo.m_flWaterHeight, VIEW_REFLECTION, 0.0f );

	if ( bSavedHDRScene )
	{
		s_bHDRSceneActive = true;
		const bool bHDROn = true;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROn );
	}
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = true;
		const bool bSkipOn = true;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOn );
	}
	const bool bReflectionOff = false;
	QUEUE_FIRE( CommitReflectionView, bReflectionOff );
	if ( bCloudsValid )
		WeatherRender_SetCloudTextureValid( true );

	PopComposite();

	if ( r_visocclusion.IsValid() )
		r_visocclusion.SetValue( bVisOcclusion );

#ifdef PORTAL
	// deal with stencil
	g_pPortalRender->WaterRenderingHandler_PostReflection();
#endif

	// finish off the view and restore the previous view.
	SetupCurrentView( vecSaveOrigin, angSaveAngles, nSaveViewID );

	// This is here for multithreading
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Flush();
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CAboveWaterViewDeferred::CRefractionView::Setup()
{
	BaseClass::Setup( *GetOuter() );

	m_ClearFlags = VIEW_CLEAR_COLOR | VIEW_CLEAR_DEPTH;

	m_DrawFlags = DF_RENDER_REFRACTION | DF_CLIP_Z |
		DF_RENDER_UNDERWATER | DF_FUDGE_UP |
		DF_DRAW_ENTITITES ;
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CAboveWaterViewDeferred::CRefractionView::Draw()
{
	GPUPROF_SCOPE( "waterrefr" );
#ifdef PORTAL
	g_pPortalRender->WaterRenderingHandler_PreRefraction();
#endif

	// Store off view origin and angles and set the new view
	int nSaveViewID = CurrentViewID();
	SetupCurrentView( origin, angles, VIEW_REFRACTION );

	PushComposite();

	DrawSetup( GetOuter()->m_waterHeight, m_DrawFlags, GetOuter()->m_waterZAdjust );

	SetFogVolumeState( GetOuter()->m_fogInfo, true );
	SetClearColorToFogColor();
	const bool bSavedSkySkip = s_bMainViewSkySkipActive;
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = false;
		const bool bSkipOff = false;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOff );
	}
	const bool bReflectionOn = true;
	QUEUE_FIRE( CommitReflectionView, bReflectionOn );
	const bool bSavedHDRScene = s_bHDRSceneActive;
	if ( bSavedHDRScene )
	{
		s_bHDRSceneActive = false;
		const bool bHDROff = false;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROff );
	}
	DrawExecute( GetOuter()->m_waterHeight, VIEW_REFRACTION, GetOuter()->m_waterZAdjust );
	if ( bSavedHDRScene )
	{
		s_bHDRSceneActive = true;
		const bool bHDROn = true;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROn );
	}
	const bool bReflectionOff = false;
	QUEUE_FIRE( CommitReflectionView, bReflectionOff );
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = true;
		const bool bSkipOn = true;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOn );
	}

	PopComposite();

#ifdef PORTAL
	// deal with stencil
	g_pPortalRender->WaterRenderingHandler_PostRefraction();
#endif

	// finish off the view.  restore the previous view.
	SetupCurrentView( origin, angles, ( view_id_t )nSaveViewID );

	// This is here for multithreading
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
	pRenderContext->Flush();
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CAboveWaterViewDeferred::CIntersectionView::Setup()
{
	BaseClass::Setup( *GetOuter() );
	m_DrawFlags = DF_RENDER_UNDERWATER | DF_CLIP_Z | DF_DRAW_ENTITITES;
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CAboveWaterViewDeferred::CIntersectionView::Draw()
{
	PushComposite();

	DrawSetup( GetOuter()->m_fogInfo.m_flWaterHeight, m_DrawFlags, 0 );

	SetFogVolumeState( GetOuter()->m_fogInfo, true );
	SetClearColorToFogColor( );
	DrawExecute( GetOuter()->m_fogInfo.m_flWaterHeight, VIEW_NONE, 0 );
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );

	PopComposite();
}


//-----------------------------------------------------------------------------
// Draws the scene when the view point is under the level of the water
//-----------------------------------------------------------------------------
void CUnderWaterViewDeferred::Setup( const CViewSetup &view, bool bDrawSkybox, const VisibleFogVolumeInfo_t &fogInfo, const WaterRenderInfo_t& waterInfo )
{
	BaseClass::Setup( view );

	m_bSoftwareUserClipPlane = g_pMaterialSystemHardwareConfig->UseFastClipping();

	CalcWaterEyeAdjustments( fogInfo, m_waterHeight, m_waterZAdjust, m_bSoftwareUserClipPlane );

	IMaterial *pWaterMaterial = fogInfo.m_pFogVolumeMaterial;
	SetUnderwaterOverlay( m_pMainView, pWaterMaterial );
	// NOTE: We're not drawing the 2d skybox under water since it's assumed to not be visible.

	// render the world underwater
	// Clear the color to get the appropriate underwater fog color
	m_DrawFlags = DF_FUDGE_UP | DF_RENDER_UNDERWATER | DF_DRAW_ENTITITES;
	m_ClearFlags = VIEW_CLEAR_DEPTH;

	if( !m_bSoftwareUserClipPlane )
	{
		m_DrawFlags |= DF_CLIP_Z;
	}
	if ( waterInfo.m_bDrawWaterSurface )
	{
		m_DrawFlags |= DF_RENDER_WATER;
	}
	if ( !waterInfo.m_bRefract && !waterInfo.m_bOpaqueWater )
	{
		m_DrawFlags |= DF_RENDER_ABOVEWATER;
	}

	m_fogInfo = fogInfo;
	m_waterInfo = waterInfo;
	m_bDrawSkybox = bDrawSkybox;
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CUnderWaterViewDeferred::DrawWaterSubViewsOnly( bool &bSubViewsRan )
{
	if ( m_waterInfo.m_bRefract )
	{
		m_RefractionView.Setup();
		m_pMainView->AddViewToScene( &m_RefractionView );
		bSubViewsRan = true;
	}
}

void CUnderWaterViewDeferred::Draw()
{
	// FIXME: The 3d skybox shouldn't be drawn when the eye is under water

	VPROF( "CViewRender::ViewDrawScene_EyeUnderWater" );

	CMatRenderContextPtr pRenderContext( materials );

	// render refraction (out of water)
	if ( m_waterInfo.m_bRefract )
	{
		m_RefractionView.Setup( );
		m_pMainView->AddViewToScene( &m_RefractionView );
	}

	if ( !m_waterInfo.m_bRefract )
	{
		SetFogVolumeState( m_fogInfo, true );
		unsigned char ucFogColor[3];
		pRenderContext->GetFogColor( ucFogColor );
		pRenderContext->ClearColor4ub( ucFogColor[0], ucFogColor[1], ucFogColor[2], 255 );
	}

	PushComposite();

	DrawSetup( m_waterHeight, m_DrawFlags, m_waterZAdjust );
	SetFogVolumeState( m_fogInfo, false );
	DrawExecute( m_waterHeight, CurrentViewID(), m_waterZAdjust );
	m_ClearFlags = 0;

	PopComposite();

	if( m_waterZAdjust != 0.0f && m_bSoftwareUserClipPlane && m_waterInfo.m_bRefract )
	{
		m_SoftwareIntersectionView.Setup( false );
		m_SoftwareIntersectionView.Draw( );
	}
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );

}



//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CUnderWaterViewDeferred::CRefractionView::Setup()
{
	BaseClass::Setup( *GetOuter() );
	// HL2RPM (Phase 2): render directly into _rt_WaterRefraction (DF_RENDER_REFRACTION)
	// instead of clearing and overwriting the active 3D scene RT (_rt_hl2rpm_scene)!
	m_DrawFlags = DF_RENDER_REFRACTION | DF_CLIP_Z |
		DF_CLIP_BELOW | DF_RENDER_ABOVEWATER |
		DF_DRAW_ENTITITES;

	m_ClearFlags = VIEW_CLEAR_COLOR | VIEW_CLEAR_DEPTH;
	if ( GetOuter()->m_bDrawSkybox )
	{
		m_DrawFlags |= DF_DRAWSKYBOX | DF_CLIP_SKYBOX;
	}
}


//-----------------------------------------------------------------------------
//
//-----------------------------------------------------------------------------
void CUnderWaterViewDeferred::CRefractionView::Draw()
{
	GPUPROF_SCOPE( "waterrefr" );
	const view_id_t nSaveViewID = CurrentViewID();
	const Vector vecSaveOrigin = CurrentViewOrigin();
	const QAngle angSaveAngles = CurrentViewAngles();
	SetupCurrentView( origin, angles, VIEW_REFRACTION );

	CMatRenderContextPtr pRenderContext( materials );
	SetFogVolumeState( GetOuter()->m_fogInfo, true );
	unsigned char ucFogColor[3];
	pRenderContext->GetFogColor( ucFogColor );
	pRenderContext->ClearColor4ub( ucFogColor[0], ucFogColor[1], ucFogColor[2], 255 );
	pRenderContext.SafeRelease();

	PushComposite();

	DrawSetup( GetOuter()->m_waterHeight, m_DrawFlags, GetOuter()->m_waterZAdjust );

	EnableWorldFog();
	const bool bSavedSkySkip = s_bMainViewSkySkipActive;
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = false;
		const bool bSkipOff = false;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOff );
	}
	const bool bReflectionOn = true;
	QUEUE_FIRE( CommitReflectionView, bReflectionOn );
	const bool bSavedHDRScene = s_bHDRSceneActive;
	if ( bSavedHDRScene )
	{
		s_bHDRSceneActive = false;
		const bool bHDROff = false;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROff );
	}
	DrawExecute( GetOuter()->m_waterHeight, VIEW_REFRACTION, GetOuter()->m_waterZAdjust );
	if ( bSavedHDRScene )
	{
		s_bHDRSceneActive = true;
		const bool bHDROn = true;
		QUEUE_FIRE( CommitHDRSceneActive, bHDROn );
	}
	const bool bReflectionOff = false;
	QUEUE_FIRE( CommitReflectionView, bReflectionOff );
	if ( bSavedSkySkip )
	{
		s_bMainViewSkySkipActive = true;
		const bool bSkipOn = true;
		QUEUE_FIRE( CommitMainViewSkySkip, bSkipOn );
	}

	PopComposite();

	SetupCurrentView( vecSaveOrigin, angSaveAngles, nSaveViewID );

	pRenderContext.GetFrom( materials );
	pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
	pRenderContext->Flush();
}
