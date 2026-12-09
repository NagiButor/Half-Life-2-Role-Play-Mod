//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include "c_prop_vehicle.h"
#include "c_vehicle_jeep.h"
#include "movevars_shared.h"
#include "view.h"
#include "flashlighteffect.h"
#include "c_baseplayer.h"
#include "c_te_effect_dispatch.h"
#include "hl2_vehicle_radar.h"
#include "usermessages.h"
#include "hud_radar.h"
#include "deferred/deferred_shared_common.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//=============================================================================
//
// Client-side Episodic Jeep (Jalopy) Class
//
class C_PropJeepEpisodic : public C_PropJeep
{

	DECLARE_CLASS( C_PropJeepEpisodic, C_PropJeep );

public:
	DECLARE_CLIENTCLASS();

public:
	C_PropJeepEpisodic();
	virtual ~C_PropJeepEpisodic();

	virtual void UpdateOnRemove( void );
	void OnEnteredVehicle( C_BasePlayer *pPlayer );
	void Simulate( void );

private:
	void UpdateDeferredLights( void );
	void DestroyDeferredLights( void );
	void DestroyLightSlot( def_light_t *&pLight );

public:
	int		m_iNumRadarContacts;
	Vector	m_vecRadarContactPos[ RADAR_MAX_CONTACTS ];
	int		m_iRadarContactType[ RADAR_MAX_CONTACTS ];
	bool	m_bHazardBlinkOn;
	bool	m_bBraking;

private:
	def_light_t *m_pFrontLight[2];
	def_light_t *m_pRearLight[2];
	float		m_flHeadlightFade;
	float		m_flHazardFade;
	float		m_flBrakeFade;
};
C_PropJeepEpisodic *g_pJalopy = NULL;

IMPLEMENT_CLIENTCLASS_DT( C_PropJeepEpisodic, DT_CPropJeepEpisodic, CPropJeepEpisodic )
	//CNetworkVar( int, m_iNumRadarContacts );
	RecvPropInt( RECVINFO(m_iNumRadarContacts) ),

	//CNetworkArray( Vector, m_vecRadarContactPos, RADAR_MAX_CONTACTS );
	RecvPropArray( RecvPropVector(RECVINFO(m_vecRadarContactPos[0])), m_vecRadarContactPos ),

	//CNetworkArray( int, m_iRadarContactType, RADAR_MAX_CONTACTS );
	RecvPropArray( RecvPropInt( RECVINFO(m_iRadarContactType[0] ) ), m_iRadarContactType ),

	RecvPropBool( RECVINFO( m_bHazardBlinkOn ) ),
	RecvPropBool( RECVINFO( m_bBraking ) ),

END_RECV_TABLE()

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void __MsgFunc_UpdateJalopyRadar(bf_read &msg) 
{
	// Radar code here!
	if( !GetHudRadar() )
		return;

	// Sometimes we update more quickly when we need to track something in high resolution.
	// Usually we do not, so default to false.
	GetHudRadar()->m_bUseFastUpdate = false;

	for( int i = 0 ; i < g_pJalopy->m_iNumRadarContacts ; i++ )
	{
		if( g_pJalopy->m_iRadarContactType[i] == RADAR_CONTACT_DOG )
		{
			GetHudRadar()->m_bUseFastUpdate = true;
			break;
		}
	}

	float flContactTimeToLive;

	if( GetHudRadar()->m_bUseFastUpdate )
	{
		flContactTimeToLive = RADAR_UPDATE_FREQUENCY_FAST;
	}
	else
	{
		flContactTimeToLive = RADAR_UPDATE_FREQUENCY;
	}

	for( int i = 0 ; i < g_pJalopy->m_iNumRadarContacts ; i++ )
	{
		GetHudRadar()->AddRadarContact( g_pJalopy->m_vecRadarContactPos[i], g_pJalopy->m_iRadarContactType[i], flContactTimeToLive );	
	}
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
C_PropJeepEpisodic::C_PropJeepEpisodic()
{
	if( g_pJalopy == NULL )
	{
		usermessages->HookMessage( "UpdateJalopyRadar", __MsgFunc_UpdateJalopyRadar );
	}

	g_pJalopy = this;

	m_bHazardBlinkOn = false;
	m_bBraking = false;
	m_pFrontLight[0] = NULL;
	m_pFrontLight[1] = NULL;
	m_pRearLight[0] = NULL;
	m_pRearLight[1] = NULL;
	m_flHeadlightFade = 0.0f;
	m_flHazardFade = 0.0f;
	m_flBrakeFade = 0.0f;
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
C_PropJeepEpisodic::~C_PropJeepEpisodic()
{
	DestroyDeferredLights();

	if ( g_pJalopy == this )
	{
		g_pJalopy = NULL;
	}
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
void C_PropJeepEpisodic::UpdateOnRemove( void )
{
	DestroyDeferredLights();

	if ( g_pJalopy == this )
	{
		g_pJalopy = NULL;
	}

	BaseClass::UpdateOnRemove();
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
void C_PropJeepEpisodic::DestroyLightSlot( def_light_t *&pLight )
{
	if ( pLight != NULL )
	{
		if ( GetLightingManager() != NULL )
		{
			GetLightingManager()->RemoveLight( pLight );
		}
		delete pLight;
		pLight = NULL;
	}
}

//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
void C_PropJeepEpisodic::DestroyDeferredLights( void )
{
	for ( int i = 0; i < 2; i++ )
	{
		DestroyLightSlot( m_pFrontLight[i] );
		DestroyLightSlot( m_pRearLight[i] );
	}
}

//-----------------------------------------------------------------------------
// Purpose: HL2RPM - Realistic deferred headlights (F), exit hazard blinkers,
//          and rear brake/running taillights anchored at the actual lamp lenses
//-----------------------------------------------------------------------------
void C_PropJeepEpisodic::UpdateDeferredLights( void )
{
	if ( !GetDeferredManager() || !GetDeferredManager()->IsDeferredRenderingEnabled()
		|| !GetLightingManager() || IsDormant() || IsEffectActive( EF_NODRAW ) )
	{
		DestroyDeferredLights();
		m_flHeadlightFade = 0.0f;
		m_flHazardFade = 0.0f;
		m_flBrakeFade = 0.0f;
		return;
	}

	const float dt = clamp( gpGlobals->frametime, 0.0f, 0.1f );
	const bool bHeadOn = IsHeadlightOn();
	const bool bHazardOn = m_bHazardBlinkOn;
	const bool bBrakeOn = m_bBraking;

	m_flHeadlightFade = Approach( bHeadOn ? 1.0f : 0.0f, m_flHeadlightFade, dt * ( bHeadOn ? 12.0f : 16.0f ) );
	m_flHazardFade = Approach( bHazardOn ? 1.0f : 0.0f, m_flHazardFade, dt * ( bHazardOn ? 14.0f : 10.0f ) );
	m_flBrakeFade = Approach( bBrakeOn ? 1.0f : 0.0f, m_flBrakeFade, dt * ( bBrakeOn ? 22.0f : 14.0f ) );

	if ( m_flHeadlightFade <= 0.005f && m_flHazardFade <= 0.005f && m_flBrakeFade <= 0.005f )
	{
		DestroyDeferredLights();
		return;
	}

	static const char *s_szFrontAttach[2] = { "headlight_l", "headlight_r" };
	static const char *s_szRearAttach[2] = { "rearlight_l", "rearlight_r" };

	Vector posHead[2], posRear[2];
	QAngle angDummy;
	bool bHaveAllAttach = true;

	for ( int i = 0; i < 2; i++ )
	{
		int iFront = LookupAttachment( s_szFrontAttach[i] );
		int iRear = LookupAttachment( s_szRearAttach[i] );
		if ( iFront > 0 && GetAttachment( iFront, posHead[i], angDummy )
			&& iRear > 0 && GetAttachment( iRear, posRear[i], angDummy ) )
		{
			continue;
		}
		bHaveAllAttach = false;
		break;
	}

	Vector vecCarFwd, vecCarRight, vecCarUp;
	if ( bHaveAllAttach )
	{
		const Vector vecFrontMid = 0.5f * ( posHead[0] + posHead[1] );
		const Vector vecRearMid = 0.5f * ( posRear[0] + posRear[1] );
		vecCarFwd = vecFrontMid - vecRearMid;
		if ( VectorNormalize( vecCarFwd ) < 1e-3f )
		{
			GetVectors( &vecCarFwd, &vecCarRight, &vecCarUp );
		}
		else
		{
			vecCarRight = posHead[1] - posHead[0];
			if ( VectorNormalize( vecCarRight ) < 1e-3f )
			{
				VectorVectors( vecCarFwd, vecCarRight, vecCarUp );
			}
			else
			{
				vecCarUp = CrossProduct( vecCarRight, vecCarFwd );
				VectorNormalize( vecCarUp );
				vecCarRight = CrossProduct( vecCarFwd, vecCarUp );
				VectorNormalize( vecCarRight );
			}
		}
	}
	else
	{
		GetVectors( &vecCarFwd, &vecCarRight, &vecCarUp );
		const Vector vecOrigin = GetAbsOrigin();
		posHead[0] = vecOrigin + vecCarFwd * 84.0f - vecCarRight * 28.0f + vecCarUp * 32.0f;
		posHead[1] = vecOrigin + vecCarFwd * 84.0f + vecCarRight * 28.0f + vecCarUp * 32.0f;
		posRear[0] = vecOrigin - vecCarFwd * 84.0f - vecCarRight * 28.0f + vecCarUp * 34.0f;
		posRear[1] = vecOrigin - vecCarFwd * 84.0f + vecCarRight * 28.0f + vecCarUp * 34.0f;
	}

	static ConVarRef flashlightShadows( "r_flashlightdepthtexture" );
	static ConVarRef flashlightVolumetrics( "r_flashlightvolumetrics" );
	const bool bAllowShadows = !flashlightShadows.IsValid() || flashlightShadows.GetBool();
	const bool bAllowVolumetrics = flashlightVolumetrics.IsValid() && flashlightVolumetrics.GetBool();
	const int nSelfEntIndex = entindex();

	// -------------------------------------------------------------------------
	// Front lamps: dual warm-halogen headlights (F) OR wide amber exit hazards
	// -------------------------------------------------------------------------
	for ( int i = 0; i < 2; i++ )
	{
		const float flSide = ( i == 0 ) ? -1.0f : 1.0f;

		if ( m_flHeadlightFade > 0.005f )
		{
			bool bCreated = false;
			if ( m_pFrontLight[i] == NULL )
			{
				m_pFrontLight[i] = new def_light_t();
				GetLightingManager()->AddLight( m_pFrontLight[i] );
				bCreated = true;
			}

			def_light_t *pLight = m_pFrontLight[i];
			const Vector vecOldPos = pLight->pos;
			const QAngle angOld = pLight->ang;
			const uint8 iOldType = pLight->iLighttype;
			const float flOldRadius = pLight->flRadius;
			const float flOldOuter = pLight->flSpotCone_Outer;
			const uint16 iOldFlags = pLight->iFlags;

			if ( !pLight->HasCookie() || !pLight->IsCookieReady() )
			{
				ITexture *pTex = materials->FindTexture( "effects/flashlight001", TEXTURE_GROUP_OTHER );
				if ( pTex && !IsErrorTexture( pTex ) )
				{
					pLight->SetCookie( new CDefCookieTexture( pTex ) );
					pLight->iFlags |= DEFLIGHT_COOKIE_ENABLED;
				}
			}

			Vector vecDir = vecCarFwd - vecCarUp * 0.095f + vecCarRight * ( flSide * 0.055f );
			VectorNormalize( vecDir );

			QAngle angSpot;
			VectorAngles( vecDir, vecCarUp, angSpot );

			pLight->pos = posHead[i] + vecCarFwd * 5.0f;
			pLight->ang = angSpot;
			pLight->col_diffuse = Vector( 2.40f, 1.96f, 1.38f ) * m_flHeadlightFade;
			pLight->col_ambient.Init();
			pLight->flRadius = 1650.0f;
			pLight->flFalloffPower = 1.55f;
			pLight->flSpotCone_Outer = SPOT_DEGREE_TO_RAD( 72.0f );
			pLight->flSpotCone_Inner = SPOT_DEGREE_TO_RAD( 26.0f );
			pLight->iLighttype = DEFLIGHTTYPE_SPOT;
			pLight->iVisible_Dist = 2048;
			pLight->iVisible_Range = 2048;
			pLight->iShadow_Dist = 1800;
			pLight->iShadow_Range = 1800;
			pLight->iShadowExcludeEntIndex = nSelfEntIndex;
			pLight->iFlags |= DEFLIGHT_ENABLED;

			if ( bAllowShadows )
				pLight->iFlags |= DEFLIGHT_SHADOW_ENABLED;
			else
				pLight->iFlags &= ~DEFLIGHT_SHADOW_ENABLED;

			if ( bAllowVolumetrics )
				pLight->iFlags |= DEFLIGHT_VOLUMETRICS_ENABLED;
			else
				pLight->iFlags &= ~DEFLIGHT_VOLUMETRICS_ENABLED;

			const bool bMeshDirty = bCreated
				|| iOldType != pLight->iLighttype
				|| fabsf( pLight->flRadius - flOldRadius ) > 0.5f
				|| fabsf( pLight->flSpotCone_Outer - flOldOuter ) > 1e-4f
				|| ( ( pLight->iFlags ^ iOldFlags ) & DEFLIGHT_VOLUMETRICS_ENABLED ) != 0;
			const bool bXFormDirty = bMeshDirty
				|| vecOldPos.DistToSqr( pLight->pos ) > 1e-4f
				|| fabsf( AngleDiff( angOld.x, pLight->ang.x ) ) > 1e-3f
				|| fabsf( AngleDiff( angOld.y, pLight->ang.y ) ) > 1e-3f
				|| fabsf( AngleDiff( angOld.z, pLight->ang.z ) ) > 1e-3f;
			if ( bMeshDirty )
				pLight->MakeDirtyAll();
			else if ( bXFormDirty )
				pLight->MakeDirtyXForms();
		}
		else if ( m_flHazardFade > 0.005f )
		{
			bool bCreated = false;
			if ( m_pFrontLight[i] == NULL )
			{
				m_pFrontLight[i] = new def_light_t();
				GetLightingManager()->AddLight( m_pFrontLight[i] );
				bCreated = true;
			}

			def_light_t *pLight = m_pFrontLight[i];
			const Vector vecOldPos = pLight->pos;
			const QAngle angOld = pLight->ang;
			const uint8 iOldType = pLight->iLighttype;
			const float flOldRadius = pLight->flRadius;
			const float flOldOuter = pLight->flSpotCone_Outer;
			const uint16 iOldFlags = pLight->iFlags;

			if ( pLight->HasCookie() )
			{
				pLight->ClearCookie();
			}
			pLight->iFlags &= ~( DEFLIGHT_COOKIE_ENABLED | DEFLIGHT_SHADOW_ENABLED | DEFLIGHT_VOLUMETRICS_ENABLED );
			pLight->iFlags |= DEFLIGHT_ENABLED;

			Vector vecDir = vecCarFwd - vecCarUp * 0.28f + vecCarRight * ( flSide * 0.22f );
			VectorNormalize( vecDir );

			QAngle angSpot;
			VectorAngles( vecDir, vecCarUp, angSpot );

			pLight->pos = posHead[i] + vecCarFwd * 3.0f;
			pLight->ang = angSpot;
			pLight->col_diffuse = Vector( 2.35f, 1.22f, 0.10f ) * m_flHazardFade;
			pLight->col_ambient.Init();
			pLight->flRadius = 240.0f;
			pLight->flFalloffPower = 1.85f;
			pLight->flSpotCone_Outer = SPOT_DEGREE_TO_RAD( 134.0f );
			pLight->flSpotCone_Inner = SPOT_DEGREE_TO_RAD( 24.0f );
			pLight->iLighttype = DEFLIGHTTYPE_SPOT;
			pLight->iVisible_Dist = 1200;
			pLight->iVisible_Range = 600;
			pLight->iShadow_Dist = 0;
			pLight->iShadow_Range = 0;
			pLight->iShadowExcludeEntIndex = nSelfEntIndex;

			const bool bMeshDirty = bCreated
				|| iOldType != pLight->iLighttype
				|| fabsf( pLight->flRadius - flOldRadius ) > 0.5f
				|| fabsf( pLight->flSpotCone_Outer - flOldOuter ) > 1e-4f
				|| ( ( pLight->iFlags ^ iOldFlags ) & DEFLIGHT_VOLUMETRICS_ENABLED ) != 0;
			const bool bXFormDirty = bMeshDirty
				|| vecOldPos.DistToSqr( pLight->pos ) > 1e-4f
				|| fabsf( AngleDiff( angOld.x, pLight->ang.x ) ) > 1e-3f
				|| fabsf( AngleDiff( angOld.y, pLight->ang.y ) ) > 1e-3f
				|| fabsf( AngleDiff( angOld.z, pLight->ang.z ) ) > 1e-3f;
			if ( bMeshDirty )
				pLight->MakeDirtyAll();
			else if ( bXFormDirty )
				pLight->MakeDirtyXForms();
		}
		else
		{
			DestroyLightSlot( m_pFrontLight[i] );
		}
	}

	// -------------------------------------------------------------------------
	// Rear lamps: brake lights (crimson), exit hazard blinkers, or running taillights
	// -------------------------------------------------------------------------
	const Vector colBrake = Vector( 2.65f, 0.08f, 0.02f ) * m_flBrakeFade;
	const Vector colHazardRear = Vector( 2.25f, 0.07f, 0.02f ) * m_flHazardFade;
	const Vector colRunning = Vector( 0.78f, 0.035f, 0.012f ) * m_flHeadlightFade;

	Vector vecRearColor(
		Max( colBrake.x, Max( colHazardRear.x, colRunning.x ) ),
		Max( colBrake.y, Max( colHazardRear.y, colRunning.y ) ),
		Max( colBrake.z, Max( colHazardRear.z, colRunning.z ) ) );

	const bool bRearActive = ( vecRearColor.x > 0.01f );
	const float flRearRadius = ( m_flBrakeFade > 0.005f ) ? 245.0f
		: ( m_flHazardFade > 0.005f ) ? 225.0f
		: 135.0f;

	for ( int i = 0; i < 2; i++ )
	{
		if ( !bRearActive )
		{
			DestroyLightSlot( m_pRearLight[i] );
			continue;
		}

		bool bCreated = false;
		if ( m_pRearLight[i] == NULL )
		{
			m_pRearLight[i] = new def_light_t();
			GetLightingManager()->AddLight( m_pRearLight[i] );
			bCreated = true;
		}

		def_light_t *pLight = m_pRearLight[i];
		const Vector vecOldPos = pLight->pos;
		const QAngle angOld = pLight->ang;
		const uint8 iOldType = pLight->iLighttype;
		const float flOldRadius = pLight->flRadius;
		const float flOldOuter = pLight->flSpotCone_Outer;

		const float flSide = ( i == 0 ) ? -1.0f : 1.0f;
		Vector vecDir = -vecCarFwd - vecCarUp * 0.28f + vecCarRight * ( flSide * 0.18f );
		VectorNormalize( vecDir );

		QAngle angSpot;
		VectorAngles( vecDir, vecCarUp, angSpot );

		pLight->pos = posRear[i] - vecCarFwd * 3.0f;
		pLight->ang = angSpot;
		pLight->col_diffuse = vecRearColor;
		pLight->col_ambient.Init();
		pLight->flRadius = flRearRadius;
		pLight->flFalloffPower = 1.85f;
		pLight->flSpotCone_Outer = SPOT_DEGREE_TO_RAD( 136.0f );
		pLight->flSpotCone_Inner = SPOT_DEGREE_TO_RAD( 26.0f );
		pLight->iLighttype = DEFLIGHTTYPE_SPOT;
		pLight->iVisible_Dist = 1400;
		pLight->iVisible_Range = 700;
		pLight->iShadow_Dist = 0;
		pLight->iShadow_Range = 0;
		pLight->iShadowExcludeEntIndex = nSelfEntIndex;
		pLight->iFlags &= ~( DEFLIGHT_COOKIE_ENABLED | DEFLIGHT_SHADOW_ENABLED | DEFLIGHT_VOLUMETRICS_ENABLED );
		pLight->iFlags |= DEFLIGHT_ENABLED;

		const bool bMeshDirty = bCreated
			|| iOldType != pLight->iLighttype
			|| fabsf( pLight->flRadius - flOldRadius ) > 0.5f
			|| fabsf( pLight->flSpotCone_Outer - flOldOuter ) > 1e-4f;
		const bool bXFormDirty = bMeshDirty
			|| vecOldPos.DistToSqr( pLight->pos ) > 1e-4f
			|| fabsf( AngleDiff( angOld.x, pLight->ang.x ) ) > 1e-3f
			|| fabsf( AngleDiff( angOld.y, pLight->ang.y ) ) > 1e-3f
			|| fabsf( AngleDiff( angOld.z, pLight->ang.z ) ) > 1e-3f;
		if ( bMeshDirty )
			pLight->MakeDirtyAll();
		else if ( bXFormDirty )
			pLight->MakeDirtyXForms();
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void C_PropJeepEpisodic::Simulate( void )
{
	// Keep trying to hook to the radar.
	if( GetHudRadar() != NULL )
	{
		// This is not our ideal long-term solution. This will only work if you only have 
		// one jalopy in a given level. The Jalopy and the Radar Screen are currently both
		// assumed to be singletons. This is appropriate for EP2, however. (sjb)
		GetHudRadar()->SetVehicle( this );
	}

	BaseClass::Simulate();

	UpdateDeferredLights();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void C_PropJeepEpisodic::OnEnteredVehicle( C_BasePlayer *pPlayer )
{
	BaseClass::OnEnteredVehicle( pPlayer );
}
