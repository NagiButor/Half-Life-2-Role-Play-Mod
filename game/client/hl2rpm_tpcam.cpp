//========= HL2RPM ============================================================//
//
// Third person like Fallout 4: V (toggle_view) switches between the eyes and an
// over-the-shoulder camera, smoothly; the camera keeps out of walls (a hull trace from
// the eyes), comes closer while aiming (attack2 / zoom) and when the space is tight.
// The engine's own third person mode is used underneath (the whole body and the head
// are drawn, the view model hidden, the player's animation state runs as for any
// player); only the camera position is ours (ClientModeShared::OverrideView).
//
// Convars: cl_rpm_tp (saved), cl_rpm_tp_dist / _side / _up / _aim_dist / _time, cl_rpm_tp_debug.
//
//=============================================================================//
#include "cbase.h"
#include "c_baseplayer.h"
#include "c_prop_vehicle.h"
#include "iclientvehicle.h"
#include "input.h"
#include "view_shared.h"
#include "in_buttons.h"
#include "usercmd.h"
#include "engine/ivdebugoverlay.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar cl_rpm_tp( "cl_rpm_tp", "0", FCVAR_ARCHIVE, "HL2RPM: third person view (V / toggle_view)" );
static ConVar cl_rpm_tp_dist( "cl_rpm_tp_dist", "88", FCVAR_ARCHIVE, "HL2RPM third person: distance behind the head" );
static ConVar cl_rpm_tp_side( "cl_rpm_tp_side", "19", FCVAR_ARCHIVE, "HL2RPM third person: over the right shoulder (negative - the left)" );
static ConVar cl_rpm_tp_up( "cl_rpm_tp_up", "9", FCVAR_ARCHIVE, "HL2RPM third person: above the eyes" );
static ConVar cl_rpm_tp_aim_dist( "cl_rpm_tp_aim_dist", "40", FCVAR_ARCHIVE, "HL2RPM third person: distance while aiming (attack2 / zoom)" );
static ConVar cl_rpm_tp_time( "cl_rpm_tp_time", "0.35", FCVAR_ARCHIVE, "HL2RPM third person: seconds to switch views" );
static ConVar cl_rpm_tp_debug( "cl_rpm_tp_debug", "0", 0, "HL2RPM third person: print the camera" );

// GTA-style rotatable third-person vehicle camera (toggled by V / toggle_view / vehicle_toggle_camera while driving)
ConVar cl_rpm_veh_tp( "cl_rpm_veh_tp", "0", FCVAR_ARCHIVE, "HL2RPM: GTA-style rotatable third-person vehicle camera (V while driving)" );
static ConVar cl_rpm_veh_tp_dist( "cl_rpm_veh_tp_dist", "220", FCVAR_ARCHIVE, "Vehicle third-person: base distance behind vehicle", true, 80.0f, true, 420.0f );
static ConVar cl_rpm_veh_tp_height( "cl_rpm_veh_tp_height", "36", FCVAR_ARCHIVE, "Vehicle third-person: pivot height above vehicle center", true, 10.0f, true, 120.0f );
static ConVar cl_rpm_veh_tp_pitch( "cl_rpm_veh_tp_pitch", "11", FCVAR_ARCHIVE, "Vehicle third-person: default downward look pitch (degrees)", true, -10.0f, true, 45.0f );
static ConVar cl_rpm_veh_tp_align_delay( "cl_rpm_veh_tp_align_delay", "1.2", FCVAR_ARCHIVE, "Vehicle third-person: seconds of idle mouse before smoothly centering behind car", true, 0.2f, true, 10.0f );
static ConVar cl_rpm_veh_tp_align_speed( "cl_rpm_veh_tp_align_speed", "4.0", FCVAR_ARCHIVE, "Vehicle third-person: auto-center speed while driving", true, 0.0f, true, 15.0f );

extern bool RPMSeat_IsSeatedClient();

static float s_flBlend = 0.0f;			// 0 - the eyes, 1 - over the shoulder
static float s_flDist = -1.0f;			// the distance actually used (smoothed: walls, aiming)
static double s_flLastTime = 0.0;

// GTA vehicle orbit camera state
static float s_flVehBlend = 0.0f;
static float s_flVehDist = -1.0f;
static bool s_bVehOrbitInit = false;
static QAngle s_angVehOrbit( 11.0f, 0.0f, 0.0f );
static QAngle s_angVehLastCmd( 0.0f, 0.0f, 0.0f );
static bool s_bVehLastCmdValid = false;
static double s_flVehLastMouseTime = 0.0;
static Vector s_vecVehPivot( 0, 0, 0 );
static Vector s_vecVehPrevOrigin( 0, 0, 0 );
static float s_flVehVelAccumTime = 0.0f;
static float s_flVehHorizSpeedRaw = 0.0f;
static float s_flVehFwdSpeedRaw = 0.0f;
static float s_flVehSpeedSmooth = 0.0f;
static float s_flVehFwdSpeedSmooth = 0.0f;
static float s_flVehCollDist = -1.0f;
static bool s_bVehPrevOriginValid = false;
static EHANDLE s_hVehLastEnt;

class CTraceFilterVehicleCam : public CTraceFilterSimple
{
public:
	CTraceFilterVehicleCam( const IHandleEntity *pPlayer, const IHandleEntity *pVehicle )
		: CTraceFilterSimple( pPlayer, COLLISION_GROUP_NONE ), m_pVehicle( pVehicle ) {}

	virtual bool ShouldHitEntity( IHandleEntity *pHandleEntity, int contentsMask )
	{
		if ( pHandleEntity == m_pVehicle )
			return false;
		C_BaseEntity *pEnt = EntityFromEntityHandle( pHandleEntity );
		if ( pEnt && m_pVehicle )
		{
			C_BaseEntity *pVehEnt = EntityFromEntityHandle( const_cast<IHandleEntity *>( m_pVehicle ) );
			if ( pVehEnt && ( pEnt == pVehEnt || pEnt->GetMoveParent() == pVehEnt ) )
				return false;
		}
		return CTraceFilterSimple::ShouldHitEntity( pHandleEntity, contentsMask );
	}

private:
	const IHandleEntity *m_pVehicle;
};

static bool GetVehicleForwardYaw( C_BaseEntity *pVehEnt, float &flOutYaw )
{
	if ( !pVehEnt )
		return false;

	C_BaseAnimating *pAnim = pVehEnt->GetBaseAnimating();
	if ( pAnim )
	{
		const int iEye = pAnim->LookupAttachment( "vehicle_driver_eyes" );
		if ( iEye > 0 )
		{
			Vector vEyePos;
			QAngle aEyeAng;
			if ( pAnim->GetAttachment( iEye, vEyePos, aEyeAng ) )
			{
				Vector vFwd;
				AngleVectors( aEyeAng, &vFwd );
				if ( vFwd.Length2DSqr() > 1e-4f )
				{
					flOutYaw = RAD2DEG( atan2f( vFwd.y, vFwd.x ) );
					return true;
				}
			}
		}
	}

	Vector vFwd;
	AngleVectors( pVehEnt->GetRenderAngles(), &vFwd );
	flOutYaw = RAD2DEG( atan2f( vFwd.y, vFwd.x ) );
	return true;
}

static bool VehicleThirdPersonAllowed( C_BasePlayer *pPlayer, C_BaseEntity **ppOutVehEnt = NULL )
{
	if ( !pPlayer || !pPlayer->IsAlive() || !pPlayer->IsInAVehicle() || pPlayer->GetObserverMode() != OBS_MODE_NONE )
		return false;

	IClientVehicle *pVeh = pPlayer->GetVehicle();
	if ( !pVeh )
		return false;

	C_BaseEntity *pVehEnt = pVeh->GetVehicleEnt();
	if ( !pVehEnt )
		return false;

	C_PropVehicleDriveable *pDrive = dynamic_cast<C_PropVehicleDriveable *>( pVehEnt );
	if ( pDrive && pDrive->IsRunningEnterExitAnim() )
		return false;

	if ( ppOutVehEnt )
		*ppOutVehEnt = pVehEnt;
	return true;
}

void RPMTP_ToggleVehicleView()
{
	cl_rpm_veh_tp.SetValue( cl_rpm_veh_tp.GetBool() ? 0 : 1 );
}

static void ToggleView()
{
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( pPlayer && pPlayer->IsInAVehicle() )
	{
		RPMTP_ToggleVehicleView();
		return;
	}
	cl_rpm_tp.SetValue( cl_rpm_tp.GetBool() ? 0 : 1 );
}
static ConCommand toggle_view( "toggle_view", ToggleView, "HL2RPM: first / third person (Fallout 4 on foot, GTA orbit in vehicle)" );
static ConCommand rpm_thirdperson( "rpm_thirdperson", ToggleView, "HL2RPM: first / third person (the same as toggle_view)" );
static ConCommand vehicle_toggle_camera( "vehicle_toggle_camera", RPMTP_ToggleVehicleView, "HL2RPM: toggle GTA-style third-person vehicle camera (V)" );

static void VehicleCamOrbitCmd( const CCommand &args )
{
	if ( args.ArgC() < 2 )
		return;
	s_angVehOrbit.y = anglemod( atof( args[1] ) );
	if ( args.ArgC() >= 3 )
		s_angVehOrbit.x = clamp( (float)atof( args[2] ), -15.0f, 55.0f );
	s_angVehOrbit.z = 0.0f;
	s_bVehOrbitInit = true;
	s_flVehLastMouseTime = Plat_FloatTime();
}
static ConCommand vehicle_cam_orbit( "vehicle_cam_orbit", VehicleCamOrbitCmd, "Set vehicle third-person orbit yaw [pitch]" );

bool RPMTP_IsVehicleThirdPersonActive()
{
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	return cl_rpm_veh_tp.GetBool() && VehicleThirdPersonAllowed( pPlayer );
}

void RPMTP_VehicleUpdateAngles( C_BasePlayer *pLocalPlayer, C_BaseEntity *pVehEnt, CUserCmd *pCmd )
{
	if ( !pLocalPlayer || !pVehEnt || !pCmd )
		return;

	if ( !s_bVehOrbitInit || s_hVehLastEnt.Get() != pVehEnt )
	{
		float flVehYaw = 0.0f;
		GetVehicleForwardYaw( pVehEnt, flVehYaw );
		s_angVehOrbit.Init( cl_rpm_veh_tp_pitch.GetFloat(), anglemod( flVehYaw ), 0.0f );
		s_bVehOrbitInit = true;
		s_hVehLastEnt = pVehEnt;
		s_bVehLastCmdValid = false;
	}

	if ( s_bVehLastCmdValid )
	{
		const float flDYaw = AngleDiff( pCmd->viewangles.y, s_angVehLastCmd.y );
		const float flDPitch = AngleDiff( pCmd->viewangles.x, s_angVehLastCmd.x );
		if ( fabsf( flDYaw ) > 1e-4f || fabsf( flDPitch ) > 1e-4f || pCmd->mousedx != 0 || pCmd->mousedy != 0 )
		{
			s_angVehOrbit.y = anglemod( s_angVehOrbit.y + flDYaw );
			s_angVehOrbit.x = clamp( s_angVehOrbit.x + flDPitch, -15.0f, 55.0f );
			s_angVehOrbit.z = 0.0f;
			s_flVehLastMouseTime = Plat_FloatTime();
		}
	}

	// Keep pCmd->viewangles centered at (0,0,0) when the vehicle has no mounted gun so Source's
	// ApplyMouse never hits pitch poles (+-89 deg) or first-person RestrictView yaw clamps.
	// If the vehicle has a gun (e.g. Buggy tau cannon), map world orbit angles into vehicle-local space.
	C_PropVehicleDriveable *pDrive = dynamic_cast<C_PropVehicleDriveable *>( pVehEnt );
	if ( pDrive && pDrive->HasGun() )
	{
		matrix3x4_t worldToVeh;
		MatrixInvert( pVehEnt->EntityToWorldTransform(), worldToVeh );
		matrix3x4_t orbitWorld, orbitLocal;
		AngleMatrix( s_angVehOrbit, orbitWorld );
		ConcatTransforms( worldToVeh, orbitWorld, orbitLocal );
		QAngle localAng;
		MatrixAngles( orbitLocal, localAng );
		pCmd->viewangles = localAng;
	}
	else
	{
		pCmd->viewangles.Init( 0.0f, 0.0f, 0.0f );
	}

	s_angVehLastCmd = pCmd->viewangles;
	s_bVehLastCmdValid = true;
}

static bool ThirdPersonAllowed( C_BasePlayer *pPlayer )
{
	if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->IsInAVehicle() || pPlayer->GetObserverMode() != OBS_MODE_NONE )
		return false;
	if ( RPMSeat_IsSeatedClient() )
		return false;
	return true;
}

// called from ClientModeShared::OverrideView after the stock camera (before the seat / terminal cameras)
void RPMTP_OverrideView( CViewSetup *pSetup )
{
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	const double now = Plat_FloatTime();
	float dt = (float)( now - s_flLastTime );
	s_flLastTime = now;
	dt = clamp( dt, 0.0f, 0.1f );

	// ---- GTA-style rotatable third-person vehicle camera ----
	if ( pPlayer && pPlayer->IsInAVehicle() )
	{
		// Keep on-foot third-person off inside vehicles so standing player model never clips the roof
		s_flBlend = 0.0f;
		s_flDist = -1.0f;
		if ( ::input->CAM_IsThirdPerson() != 0 )
			::input->CAM_ToFirstPerson();

		C_BaseEntity *pVehEnt = NULL;
		const bool bVehAllowed = VehicleThirdPersonAllowed( pPlayer, &pVehEnt );
		const bool bWantVeh = cl_rpm_veh_tp.GetBool() && bVehAllowed;

		const float flBlendSpeed = 1.0f / MAX( 0.05f, 0.25f );
		s_flVehBlend = Approach( bWantVeh ? 1.0f : 0.0f, s_flVehBlend, dt * flBlendSpeed );

		if ( !bVehAllowed || !pVehEnt || s_flVehBlend <= 0.001f )
		{
			if ( !bVehAllowed )
			{
				s_bVehOrbitInit = false;
				s_bVehLastCmdValid = false;
				s_bVehPrevOriginValid = false;
				s_flVehVelAccumTime = 0.0f;
				s_flVehHorizSpeedRaw = 0.0f;
				s_flVehFwdSpeedRaw = 0.0f;
				s_flVehSpeedSmooth = 0.0f;
				s_flVehFwdSpeedSmooth = 0.0f;
			}
			s_flVehDist = -1.0f;
			s_flVehCollDist = -1.0f;
			return;
		}

		float flVehYaw = 0.0f;
		GetVehicleForwardYaw( pVehEnt, flVehYaw );

		// Use the vehicle's interpolated render transform (exact same matrix as the rendered mesh)
		// so the camera never fights quantized 66.7 Hz server snapshots against variable render FPS.
		const Vector vecVehOrigin = pVehEnt->GetRenderOrigin();
		Vector vecCenterWorld = vecVehOrigin;
		if ( pVehEnt->CollisionProp() )
		{
			matrix3x4_t matRender;
			AngleMatrix( pVehEnt->GetRenderAngles(), vecVehOrigin, matRender );
			VectorTransform( pVehEnt->CollisionProp()->OBBCenter(), matRender, vecCenterWorld );
		}
		else
		{
			vecCenterWorld = pVehEnt->WorldSpaceCenter();
		}
		const Vector vecRawPivot = vecCenterWorld + Vector( 0.0f, 0.0f, cl_rpm_veh_tp_height.GetFloat() );

		if ( !s_bVehOrbitInit || s_hVehLastEnt.Get() != pVehEnt )
		{
			s_angVehOrbit.Init( cl_rpm_veh_tp_pitch.GetFloat(), anglemod( flVehYaw ), 0.0f );
			s_vecVehPivot = vecRawPivot;
			s_vecVehPrevOrigin = vecVehOrigin;
			s_flVehVelAccumTime = 0.0f;
			s_flVehHorizSpeedRaw = 0.0f;
			s_flVehFwdSpeedRaw = 0.0f;
			s_flVehSpeedSmooth = 0.0f;
			s_flVehFwdSpeedSmooth = 0.0f;
			s_flVehDist = -1.0f;
			s_flVehCollDist = -1.0f;
			s_bVehPrevOriginValid = true;
			s_bVehOrbitInit = true;
			s_hVehLastEnt = pVehEnt;
			s_flVehLastMouseTime = now - 10.0;
		}

		const float flSimDt = clamp( gpGlobals->frametime, 0.0f, 0.1f );
		const Vector vecVehFwd2D( cosf( DEG2RAD( flVehYaw ) ), sinf( DEG2RAD( flVehYaw ) ), 0.0f );

		// Replicated server VPhysics speed (MPH -> u/s: 1 mph = 17.6 u/s) is immune to client
		// per-frame dt / tickrate aliasing that previously pumped camera distance and FOV back & forth.
		C_PropVehicleDriveable *pDrive = dynamic_cast<C_PropVehicleDriveable *>( pVehEnt );

		// Measure signed heading velocity over a >= 0.10s window (avoids 0 vs 2x snapshot beat noise)
		if ( s_bVehPrevOriginValid )
		{
			s_flVehVelAccumTime += flSimDt;
			if ( s_flVehVelAccumTime >= 0.10f )
			{
				const Vector vecDelta = vecVehOrigin - s_vecVehPrevOrigin;
				if ( vecDelta.LengthSqr() <= ( 3500.0f * s_flVehVelAccumTime ) * ( 3500.0f * s_flVehVelAccumTime ) )
				{
					const Vector vecAvgVel = vecDelta / s_flVehVelAccumTime;
					s_flVehHorizSpeedRaw = vecAvgVel.Length2D();
					s_flVehFwdSpeedRaw = vecAvgVel.x * vecVehFwd2D.x + vecAvgVel.y * vecVehFwd2D.y;
				}
				else
				{
					s_flVehHorizSpeedRaw = 0.0f;
					s_flVehFwdSpeedRaw = 0.0f;
				}
				s_vecVehPrevOrigin = vecVehOrigin;
				s_flVehVelAccumTime = 0.0f;
			}
		}
		else
		{
			s_vecVehPrevOrigin = vecVehOrigin;
			s_flVehVelAccumTime = 0.0f;
			s_bVehPrevOriginValid = true;
		}

		const float flTargetSpeed = pDrive ? ( fabsf( (float)pDrive->GetSpeed() ) * 17.6f ) : s_flVehHorizSpeedRaw;
		if ( flSimDt > 0.0f )
		{
			s_flVehSpeedSmooth = Lerp( 1.0f - expf( -flSimDt * 3.0f ), s_flVehSpeedSmooth, flTargetSpeed );
			s_flVehFwdSpeedSmooth = Lerp( 1.0f - expf( -flSimDt * 5.0f ), s_flVehFwdSpeedSmooth, s_flVehFwdSpeedRaw );
		}

		// GTA V auto-center behind car heading while driving forward after mouse idle delay
		const float flAlignSpeed = cl_rpm_veh_tp_align_speed.GetFloat();
		if ( flAlignSpeed > 0.01f && s_flVehFwdSpeedSmooth > 45.0f && ( now - s_flVehLastMouseTime ) > cl_rpm_veh_tp_align_delay.GetFloat() )
		{
			const float flSpeedFactor = clamp( ( s_flVehFwdSpeedSmooth - 45.0f ) / 260.0f, 0.25f, 1.0f );
			const float flAlpha = 1.0f - expf( -dt * flAlignSpeed * flSpeedFactor );
			s_angVehOrbit.y = anglemod( s_angVehOrbit.y + AngleDiff( flVehYaw, s_angVehOrbit.y ) * flAlpha );
			s_angVehOrbit.x = Approach( cl_rpm_veh_tp_pitch.GetFloat(), s_angVehOrbit.x, dt * 18.0f * flSpeedFactor );
		}
		s_angVehOrbit.z = 0.0f;

		// Lock horizontal XY directly to the interpolated vehicle chassis (zero velocity-dependent
		// exponential lag / forward-backward rubber-banding when frame times fluctuate!).
		// Gently damp small vertical Z road bumps while clamping deviation to +-6u on hills.
		if ( ( vecRawPivot - s_vecVehPivot ).LengthSqr() > ( 256.0f * 256.0f ) )
		{
			s_vecVehPivot = vecRawPivot;
		}
		else
		{
			s_vecVehPivot.x = vecRawPivot.x;
			s_vecVehPivot.y = vecRawPivot.y;
			const float flDampedZ = Lerp( 1.0f - expf( -dt * 20.0f ), s_vecVehPivot.z, vecRawPivot.z );
			s_vecVehPivot.z = clamp( flDampedZ, vecRawPivot.z - 6.0f, vecRawPivot.z + 6.0f );
		}

		// Smooth speed pullback + separate wall-collision pull-in/ease-out (no forward/back oscillation)
		const float flWantDist = cl_rpm_veh_tp_dist.GetFloat() + clamp( s_flVehSpeedSmooth * 0.040f, 0.0f, 24.0f );
		if ( s_flVehDist < 0.0f )
			s_flVehDist = flWantDist;
		else
			s_flVehDist = Lerp( 1.0f - expf( -dt * 4.0f ), s_flVehDist, flWantDist );

		Vector vecCamFwd;
		AngleVectors( s_angVehOrbit, &vecCamFwd );
		const Vector vecDesiredCam = s_vecVehPivot - vecCamFwd * s_flVehDist;

		const Vector vecHull( 7.0f, 7.0f, 7.0f );
		trace_t tr;
		CTraceFilterVehicleCam filter( pPlayer, pVehEnt );
		UTIL_TraceHull( s_vecVehPivot, vecDesiredCam, -vecHull, vecHull, MASK_SOLID_BRUSHONLY | CONTENTS_SOLID, &filter, &tr );

		const float flClearDist = ( tr.fraction < 1.0f )
			? MAX( 32.0f, ( s_vecVehPivot - tr.endpos ).Length() )
			: s_flVehDist;
		if ( s_flVehCollDist < 0.0f || flClearDist < s_flVehCollDist )
			s_flVehCollDist = flClearDist; // pull inward immediately so camera never clips walls
		else
			s_flVehCollDist = Lerp( 1.0f - expf( -dt * 6.0f ), s_flVehCollDist, flClearDist );

		const Vector vecCam = s_vecVehPivot - vecCamFwd * s_flVehCollDist;

		// Smooth blend between first-person cockpit and GTA third-person orbit
		const float t = SimpleSpline( s_flVehBlend );
		pSetup->origin = Lerp( t, pSetup->origin, vecCam );
		pSetup->angles.x = pSetup->angles.x + AngleDiff( s_angVehOrbit.x, pSetup->angles.x ) * t;
		pSetup->angles.y = anglemod( pSetup->angles.y + AngleDiff( s_angVehOrbit.y, pSetup->angles.y ) * t );
		pSetup->angles.z = pSetup->angles.z * ( 1.0f - t );
		pSetup->fov += clamp( s_flVehSpeedSmooth * 0.008f, 0.0f, 6.0f ) * t;

		if ( cl_rpm_tp_debug.GetBool() )
			DevMsg( "[veh_tp] blend %.2f dist %.1f coll %.1f spd %.0f fwd %.0f fov %.2f orbit (%.1f %.1f)\n",
				s_flVehBlend, s_flVehDist, s_flVehCollDist, s_flVehSpeedSmooth, s_flVehFwdSpeedSmooth, pSetup->fov, s_angVehOrbit.x, s_angVehOrbit.y );
		return;
	}

	// Reset vehicle orbit state cleanly on exit
	s_flVehBlend = 0.0f;
	s_flVehDist = -1.0f;
	s_flVehCollDist = -1.0f;
	s_flVehVelAccumTime = 0.0f;
	s_flVehHorizSpeedRaw = 0.0f;
	s_flVehFwdSpeedRaw = 0.0f;
	s_flVehSpeedSmooth = 0.0f;
	s_flVehFwdSpeedSmooth = 0.0f;
	s_bVehOrbitInit = false;
	s_bVehLastCmdValid = false;
	s_bVehPrevOriginValid = false;
	s_hVehLastEnt = NULL;

	// ---- On-foot Fallout 4 over-the-shoulder third-person camera ----
	const bool bWant = cl_rpm_tp.GetBool() && ThirdPersonAllowed( pPlayer );
	const float speed = 1.0f / MAX( 0.05f, cl_rpm_tp_time.GetFloat() );
	s_flBlend = Approach( bWant ? 1.0f : 0.0f, s_flBlend, dt * speed );

	// the engine's third person (body drawn, view model hidden) while any part of the camera is out of the head
	const bool bEngineTP = s_flBlend > 0.001f;
	if ( bEngineTP != ( ::input->CAM_IsThirdPerson() != 0 ) )
	{
		if ( bEngineTP )
			::input->CAM_ToThirdPerson();
		else
			::input->CAM_ToFirstPerson();
	}
	if ( !pPlayer || s_flBlend <= 0.001f )
	{
		s_flDist = -1.0f;
		return;
	}

	// the eyes and where they look (the stock third person moved pSetup->origin already)
	QAngle ang;
	engine->GetViewAngles( ang );
	Vector eye = pPlayer->EyePosition();
	Vector fwd, right, up;
	AngleVectors( ang, &fwd, &right, &up );

	const bool bAim = ( pPlayer->m_nButtons & ( IN_ATTACK2 | IN_ZOOM ) ) != 0;
	float want = bAim ? cl_rpm_tp_aim_dist.GetFloat() : cl_rpm_tp_dist.GetFloat();
	if ( s_flDist < 0.0f )
		s_flDist = want;
	s_flDist = Approach( want, s_flDist, dt * 220.0f );

	// the shoulder first (sideways and up from the eyes), then back - each a hull trace, so the camera
	// never ends inside a wall and never looks through one
	const float t = SimpleSpline( s_flBlend );
	Vector shoulder = eye + right * ( cl_rpm_tp_side.GetFloat() * t ) + up * ( cl_rpm_tp_up.GetFloat() * t );
	const Vector hull( 5, 5, 5 );
	trace_t tr;
	UTIL_TraceHull( eye, shoulder, -hull, hull, MASK_SOLID, pPlayer, COLLISION_GROUP_NONE, &tr );
	shoulder = tr.endpos;
	Vector back = shoulder - fwd * ( s_flDist * t );
	UTIL_TraceHull( shoulder, back, -hull, hull, MASK_SOLID, pPlayer, COLLISION_GROUP_NONE, &tr );
	Vector cam = tr.endpos;
	if ( tr.fraction < 1.0f )
	{
		// pressed against a wall: keep that distance (no sudden jumps back when it opens up)
		const float got = ( shoulder - cam ).Length() / MAX( 0.01f, t );
		s_flDist = MIN( s_flDist, got );
	}

	pSetup->origin = cam;
	pSetup->angles = ang;
	if ( cl_rpm_tp_debug.GetBool() )
		DevMsg( "[tp] blend %.2f dist %.1f cam %.1f %.1f %.1f\n", s_flBlend, s_flDist, cam.x, cam.y, cam.z );
}

bool RPMTP_IsActive()
{
	return s_flBlend > 0.001f || s_flVehBlend > 0.001f;
}
