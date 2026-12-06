//========= HL2RPM ============================================================//
//
// The Fallout-style 3D lockpicking minigame (M6.5; server half is
// server/hl2rpm_lockpick.cpp). Renders custom 3D lock, rotating cylinder,
// flathead screwdriver tension wrench, and flexing/snapping bobby pin:
//   - Deferred mode: renders into _rt_hl2rpm_lockpick with the studio PBR
//     preview shader (hl2rpm_itempreview_ps30, guaranteed opaque alpha=1).
//   - Forward mode (-nodeferred): renders directly onto the backbuffer inside
//     Paint() with VIEW_CLEAR_DEPTH (100% solid opaque, native MSAA, immune to
//     stock VertexLitGeneric alpha-channel quirks and RT resize limits).
//
// rpm_lockpick_ui <token> <level> <skill> <sweet> <half> <hold> <pins> <force%> "<name>" "<difficulty>"
//   (from the server) opens it; rpm_lockpick_pins <token> <left> - the count after a break.
//
//=============================================================================//
#include "cbase.h"
#include "hl2rpm_ui.h"
#include "hl2rpm_items.h"
#include "iclientmode.h"
#include "engine/IEngineSound.h"
#include "c_baseanimating.h"
#include "view_shared.h"
#include "ivrenderview.h"
#include "engine/ivmodelinfo.h"
#include "engine/ivmodelrender.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/MaterialSystemUtil.h"
#include "deferred/cdeferred_manager_client.h"
#include "tier3/tier3.h"
#include "istudiorender.h"
#include "datacache/imdlcache.h"
#include "renderparm.h"
#include "model_types.h"
#include "filesystem.h"
#include "KeyValues.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include <vgui/ISurface.h>
#include <vgui/IInput.h>
#include <vgui_controls/Panel.h>
#include "tier1/fmtstr.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;
using namespace RPMUI;

static ConVar cl_rpm_lockpick_3d( "cl_rpm_lockpick_3d", "1", FCVAR_ARCHIVE, "HL2RPM: use 3D lockpicking models (0 = legacy 2D fallback)" );

#define LOCKPICK_RT_NAME	"_rt_hl2rpm_lockpick"
#define LOCKPICK_RT_SIZE	1024

#define MDL_LOCK_BODY		"models/hl2rpm/lockpick/lock_body.mdl"
#define MDL_LOCK_CYLINDER	"models/hl2rpm/lockpick/lock_cylinder.mdl"
#define MDL_LOCK_WRENCH		"models/hl2rpm/lockpick/lock_wrench.mdl"
#define MDL_LOCK_PIN		"models/hl2rpm/lockpick/lock_pin.mdl"
#define MDL_LOCK_PIN_STUB	"models/hl2rpm/lockpick/lock_pin_stub.mdl"
#define MDL_LOCK_PIN_SNAP	"models/hl2rpm/lockpick/lock_pin_snap.mdl"

static const float KEYHOLE_PIN_PIVOT_Z = 0.78f;

static bool IsRussian() { return !Q_stricmp( RPMItems::Language(), "russian" ); }
#define TR( en, ru ) ( IsRussian() ? ( ru ) : ( en ) )

static void PlaySnd( const char *s, float vol = 1.0f, int pitch = 100 )
{
	enginesound->EmitAmbientSound( s, vol, pitch );
}

static bool UseDeferredLockpickRT()
{
	return GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
}

//-----------------------------------------------------------------------------
// 3D Lockpick Render Stage
//-----------------------------------------------------------------------------
static CTextureReference s_texLockpick;

enum LockEntSlot_t
{
	LENT_BODY = 0,
	LENT_CYLINDER,
	LENT_WRENCH,
	LENT_PIN,
	LENT_PIN_STUB,
	LENT_PIN_SNAP,
	LENT_COUNT
};

static const char *s_pszLockModels[LENT_COUNT] =
{
	MDL_LOCK_BODY,
	MDL_LOCK_CYLINDER,
	MDL_LOCK_WRENCH,
	MDL_LOCK_PIN,
	MDL_LOCK_PIN_STUB,
	MDL_LOCK_PIN_SNAP,
};

struct Lockpick3DState_t
{
	// Frame request written by the UI panel
	int iFrame;
	int iReqSize;
	int iState;
	float flPin;			// 0..180 deg
	float flTurn;			// 0..1
	float flStress;			// 0..1
	float flShake;			// 0..1
	float flInsert;			// 0..1 slide-in animation
	float flStateElapsed;	// seconds in current state
	float flBreakPin;
	Vector vecSnapPos;
	QAngle angSnapRot;
	Vector vecRim;
	// Render state
	bool bDrawn;
	bool bMaterialDirty;
	int iDrawnSz;
	int iPinBendSeq;
	CHandle<C_BaseAnimating> hEnts[LENT_COUNT];
	// VGUI texture handle (Deferred RT path)
	int iTexture;
	IMaterial *pMaterial;
};

static Lockpick3DState_t s_3D;

void InitLockpickRT( IMaterialSystem *pMatSys )
{
	IMaterialSystem *pMS = pMatSys ? pMatSys : materials;
	if ( !pMS )
		return;
	s_texLockpick.Init( pMS->CreateNamedRenderTargetTextureEx2( LOCKPICK_RT_NAME, LOCKPICK_RT_SIZE, LOCKPICK_RT_SIZE,
		RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA8888, MATERIAL_RT_DEPTH_SEPARATE,
		TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET, 0 ) );
	s_3D.bDrawn = false;
	s_3D.iDrawnSz = 0;
	s_3D.bMaterialDirty = true;
}

void ShutdownLockpickRT()
{
	s_texLockpick.Shutdown();
	s_3D.bDrawn = false;
	s_3D.iDrawnSz = 0;
	s_3D.bMaterialDirty = true;
}

static bool HasLockpick3DModels()
{
	if ( !cl_rpm_lockpick_3d.GetBool() )
		return false;
	if ( UseDeferredLockpickRT() && !s_texLockpick.IsValid() )
		return false;
	for ( int i = 0; i < LENT_COUNT; i++ )
	{
		if ( !g_pFullFileSystem->FileExists( s_pszLockModels[i], "GAME" ) )
			return false;
	}
	return true;
}

static void ReleaseLockEntities()
{
	for ( int i = 0; i < LENT_COUNT; i++ )
	{
		C_BaseAnimating *pEnt = s_3D.hEnts[i].Get();
		if ( pEnt )
			pEnt->Remove();
		s_3D.hEnts[i] = NULL;
	}
	s_3D.iPinBendSeq = -1;
	s_3D.bDrawn = false;
}

static bool EnsureLockEntities()
{
	for ( int i = 0; i < LENT_COUNT; i++ )
	{
		if ( s_3D.hEnts[i].Get() )
			continue;

		const model_t *pModel = modelinfo->FindOrLoadModel( s_pszLockModels[i] );
		if ( !pModel || modelinfo->GetModelType( pModel ) != mod_studio )
		{
			DevWarning( "[lockpick 3d] failed to load %s\n", s_pszLockModels[i] );
			return false;
		}

		C_BaseAnimating *pEnt = new C_BaseAnimating;
		if ( !pEnt->InitializeAsClientEntity( NULL, RENDER_GROUP_OPAQUE_ENTITY ) )
		{
			pEnt->Remove();
			return false;
		}
		pEnt->AddEffects( EF_NODRAW );
		pEnt->SetModelPointer( pModel );
		pEnt->SetSequence( 0 );
		pEnt->SetPlaybackRate( 0.0f );
		pEnt->SetCycle( 0.0f );
		s_3D.hEnts[i] = pEnt;

		if ( i == LENT_PIN )
		{
			s_3D.iPinBendSeq = pEnt->LookupSequence( "bend" );
		}
	}
	return true;
}

static void SetupLockStudioLights( IMatRenderContext *pRenderContext )
{
	static Vector s_Ambient[6] =
	{
		Vector( 0.34f, 0.34f, 0.36f ), Vector( 0.34f, 0.34f, 0.36f ),
		Vector( 0.34f, 0.34f, 0.36f ), Vector( 0.34f, 0.34f, 0.36f ),
		Vector( 0.46f, 0.47f, 0.50f ), Vector( 0.18f, 0.17f, 0.16f ),
	};
	pRenderContext->SetLightingOrigin( vec3_origin );
	pRenderContext->SetAmbientLight( 0.34f, 0.34f, 0.36f );
	g_pStudioRender->SetAmbientLightColors( s_Ambient );

	LightDesc_t lights[3];
	lights[0].InitDirectional( Vector( 0.542f, -0.497f, -0.678f ), Vector( 1.45f, 1.38f, 1.26f ) );
	lights[1].InitDirectional( Vector( 0.703f, 0.703f, 0.100f ), Vector( 0.40f, 0.45f, 0.54f ) );
	lights[2].InitDirectional( Vector( -0.755f, 0.352f, -0.553f ), Vector( 0.62f, 0.66f, 0.76f ) );
	g_pStudioRender->SetLocalLights( 3, lights );
}

// Shared 3D draw routine used by both Deferred (offscreen RT) and Forward (direct backbuffer)
static void DrawLockpickScene( int vx, int vy, int vw, int vh, ITexture *pRT, bool bDeferred )
{
	if ( vw < 16 || vh < 16 )
		return;

	MDLCACHE_CRITICAL_SECTION();

	if ( !EnsureLockEntities() )
		return;

	const float now = gpGlobals->realtime;
	const float shake = s_3D.flShake * ( sinf( now * 61.0f ) * 1.75f + sinf( now * 37.0f ) * 0.95f );
	const float rot = s_3D.flTurn * 90.0f + shake;
	const float rr = DEG2RAD( rot );

	// 1) Static lock housing (never rotates!)
	C_BaseAnimating *pBody = s_3D.hEnts[LENT_BODY].Get();
	pBody->SetAbsOrigin( vec3_origin );
	pBody->SetAbsAngles( vec3_angle );
	pBody->InvalidateBoneCache();

	// 2) Rotating brass cylinder (spins clockwise around keyhole axis +X)
	C_BaseAnimating *pCyl = s_3D.hEnts[LENT_CYLINDER].Get();
	pCyl->SetAbsOrigin( vec3_origin );
	pCyl->SetAbsAngles( QAngle( 0.0f, 0.0f, rot ) );
	pCyl->InvalidateBoneCache();

	// 3) Fallout flathead screwdriver turning with the cylinder
	C_BaseAnimating *pWrench = s_3D.hEnts[LENT_WRENCH].Get();
	const float wrenchRot = rot + shake * 0.45f;
	pWrench->SetAbsOrigin( vec3_origin );
	pWrench->SetAbsAngles( QAngle( 0.0f, 0.0f, wrenchRot ) );
	pWrench->InvalidateBoneCache();

	// Steady front-on Fallout camera (subtle 3D depth angle + tiny jam rattle only)
	const float camRattleY = s_3D.flShake * sinf( now * 73.0f ) * 0.12f;
	const float camRattleZ = s_3D.flShake * cosf( now * 59.0f ) * 0.09f;
	const Vector vecCamPos( -38.5f, -1.6f + camRattleY, 2.2f + camRattleZ );
	const Vector vecTarget( 0.0f, 0.0f, -0.50f );
	Vector vecFwd = vecTarget - vecCamPos;
	vecFwd.NormalizeInPlace();
	QAngle angCam;
	VectorAngles( vecFwd, angCam );

	CViewSetup view;
	view.x = vx;
	view.y = vy;
	view.width = vw;
	view.height = vh;
	view.m_bOrtho = false;
	view.m_flAspectRatio = (float)vw / (float)vh;
	view.fov = 34.5f;
	view.origin = vecCamPos;
	view.angles = angCam;
	view.zNear = 4.0f;
	view.zFar = 85.0f;

	CMatRenderContextPtr pRenderContext( materials );

	Frustum dummyFrustum;
	render->Push3DView( view, 0, pRT, dummyFrustum );

	if ( pRT )
	{
		pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
		pRenderContext->ClearBuffers( true, true );
	}
	else
	{
		// Forward direct-to-backbuffer: clear depth only so darkened world stays behind the lock
		pRenderContext->ClearBuffers( false, true );
	}

	pRenderContext->FogMode( MATERIAL_FOG_NONE );
	if ( bDeferred )
	{
		pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE, DEFERRED_RENDER_STAGE_PREVIEW );
		pRenderContext->SetVectorRenderingParameter( VECTOR_RENDERPARM_HL2RPM_PREVIEW_RIM, s_3D.vecRim * 0.55f );
	}

	SetupLockStudioLights( pRenderContext );
	modelrender->SuppressEngineLighting( true );
	const float white[3] = { 1.0f, 1.0f, 1.0f };
	render->SetColorModulation( white );
	render->SetBlend( 1.0f );

	pBody->DrawModel( STUDIO_RENDER );
	pCyl->DrawModel( STUDIO_RENDER );
	pWrench->DrawModel( STUDIO_RENDER );

	// 4) Bobby pin (unbroken flexing pin, or broken stub + flying snapped outer half)
	// State enum mirrors CRPMLockpickWindow: 0=ST_PLAY, 1=ST_BROKEN, 2=ST_OPEN, 3=ST_OUT
	if ( s_3D.iState == 1 )
	{
		const float brokeT = clamp( s_3D.flStateElapsed / 0.65f, 0.0f, 1.0f );
		const float pullOut = clamp( ( brokeT - 0.55f ) / 0.45f, 0.0f, 1.0f );
		const float stubRoll = ( s_3D.flBreakPin - 90.0f ) + rot;
		Vector stubPos( -pullOut * 3.0f, -KEYHOLE_PIN_PIVOT_Z * sinf( rr ), KEYHOLE_PIN_PIVOT_Z * cosf( rr ) );
		C_BaseAnimating *pStub = s_3D.hEnts[LENT_PIN_STUB].Get();
		pStub->SetAbsOrigin( stubPos );
		pStub->SetAbsAngles( QAngle( 0.0f, 0.0f, stubRoll ) );
		pStub->InvalidateBoneCache();
		pStub->DrawModel( STUDIO_RENDER );

		if ( brokeT < 0.95f )
		{
			C_BaseAnimating *pSnap = s_3D.hEnts[LENT_PIN_SNAP].Get();
			pSnap->SetAbsOrigin( s_3D.vecSnapPos );
			pSnap->SetAbsAngles( s_3D.angSnapRot );
			pSnap->InvalidateBoneCache();
			pSnap->DrawModel( STUDIO_RENDER );
		}
	}
	else if ( s_3D.iState != 3 )
	{
		C_BaseAnimating *pPin = s_3D.hEnts[LENT_PIN].Get();
		const float pinJitter = s_3D.flShake > 0.0f ? sinf( now * 53.0f ) * s_3D.flShake * 2.4f : 0.0f;
		const float pinRoll = ( s_3D.flPin - 90.0f ) + rot + pinJitter;

		// Smooth ease-out slide-in from -X when a new bobby pin is inserted
		const float ins = 1.0f - s_3D.flInsert;
		const float slideX = -ins * ins * 3.8f;
		Vector pinPos( slideX, -KEYHOLE_PIN_PIVOT_Z * sinf( rr ), KEYHOLE_PIN_PIVOT_Z * cosf( rr ) );

		pPin->SetAbsOrigin( pinPos );
		pPin->SetAbsAngles( QAngle( 0.0f, 0.0f, pinRoll ) );
		if ( s_3D.iPinBendSeq >= 0 )
		{
			pPin->SetSequence( s_3D.iPinBendSeq );
			pPin->SetPlaybackRate( 0.0f );
			pPin->SetCycle( clamp( s_3D.flStress, 0.0f, 1.0f ) );
		}
		pPin->InvalidateBoneCache();
		pPin->DrawModel( STUDIO_RENDER );
	}

	modelrender->SuppressEngineLighting( false );
	g_pStudioRender->SetLocalLights( 0, NULL );
	if ( bDeferred )
		pRenderContext->SetIntRenderingParameter( INT_RENDERPARM_DEFERRED_RENDER_STAGE, DEFERRED_RENDER_STAGE_INVALID );

	render->PopView( dummyFrustum );
}

//-----------------------------------------------------------------------------
// Main Lockpick Panel
//-----------------------------------------------------------------------------
class CRPMLockpickWindow : public Panel
{
	DECLARE_CLASS_SIMPLE( CRPMLockpickWindow, Panel );
public:
	enum State_t { ST_PLAY, ST_BROKEN, ST_OPEN, ST_OUT };

	CRPMLockpickWindow( Panel *parent ) : BaseClass( parent, "RPMLockpickWindow" )
	{
		SetPaintBackgroundEnabled( false );
		SetVisible( false );
		m_iToken = 0;
	}

	virtual void ApplySchemeSettings( IScheme *s )
	{
		BaseClass::ApplySchemeSettings( s );
		LoadFonts( s );
	}

	virtual void OnScreenSizeChanged( int iOldWide, int iOldTall )
	{
		BaseClass::OnScreenSizeChanged( iOldWide, iOldTall );
		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		SetBounds( 0, 0, sw, sh );
	}

	void Open( int token, int level, int skill, float sweet, float half, float hold, int pins, int force, const char *name, const char *diff )
	{
		m_iToken = token;
		m_iLevel = level;
		m_iSkill = skill;
		m_flSweet = sweet;
		m_flHalf = half;
		m_flHold = Max( 0.3f, hold );
		m_iPins = pins;
		m_iForce = force;
		m_Name = name;
		m_Diff = diff;
		NewPin();
		m_flPin = 90.0f;
		m_iState = ST_PLAY;
		m_flStateTime = m_flOpenTime = gpGlobals->realtime;
		m_bKeyTurn = m_bMouseTurn = m_bLeft = m_bRight = false;
		m_flLastThink = gpGlobals->realtime;
		m_flLastTick = 0;
		m_flTickPin = m_flPin;
		if ( !IsVisible() )
		{
			if ( g_pClientMode && g_pClientMode->GetViewport() && GetParent() != g_pClientMode->GetViewport() )
				SetParent( g_pClientMode->GetViewport() );
			int sw, sh;
			surface()->GetScreenSize( sw, sh );
			SetBounds( 0, 0, sw, sh );
			SetVisible( true );
			MakePopup();
			SetZPos( 1600 );
			SetKeyBoardInputEnabled( true );
			SetMouseInputEnabled( true );
			MoveToFront();
			RequestFocus();
			SetCursor( dc_none );
			// the pin starts in the middle: put the cursor there
			input()->SetCursorPos( sw / 2, sh / 2 );
			engine->ClientCmd_Unrestricted( "gameui_preventescapetoshow\n" );
		}
		PlaySnd( "physics/metal/metal_canister_impact_soft1.wav", 0.6f, 120 );
	}

	void Close( const char *report )
	{
		if ( report && m_iToken )
			engine->ClientCmd_Unrestricted( CFmtStr( "rpm_lockpick_report %d %s\n", m_iToken, report ) );
		m_iToken = 0;
		if ( !IsVisible() )
			return;
		SetVisible( false );
		SetKeyBoardInputEnabled( false );
		SetMouseInputEnabled( false );
		engine->ClientCmd_Unrestricted( "gameui_allowescapetoshow\n" );
	}

	void SetPins( int token, int left )
	{
		if ( token != m_iToken )
			return;
		m_iPins = left;
	}

	//---------------------------------------------------------------------
	void NewPin()
	{
		m_flStress = 0.0f;
		m_flTurn = 0.0f;
		m_flShake = 0.0f;
		m_flInsertAnim = 0.0f;
		m_vecSnapPos.Init();
		m_vecSnapVel.Init();
		m_angSnapRot.Init();
		m_angSnapVel.Init();
	}

	// how far the cylinder may turn (0..1) with the pin at this angle
	float Allowed( float pin ) const
	{
		float d = fabsf( pin - m_flSweet );
		if ( d <= m_flHalf )
			return 1.0f;
		const float partial = 34.0f;
		float a = 1.0f - ( d - m_flHalf ) / partial;
		return Max( 0.04f, 0.85f * clamp( a, 0.0f, 1.0f ) );
	}

	bool Turning() const { return m_bKeyTurn || m_bMouseTurn; }

	virtual void OnThink()
	{
		float now = gpGlobals->realtime;
		float dt = clamp( now - m_flLastThink, 0.0f, 0.1f );
		m_flLastThink = now;

		if ( m_iState == ST_OPEN )
		{
			m_flTurn = Min( 1.0f, m_flTurn + dt * 3.0f );
			m_flShake = Max( 0.0f, m_flShake - dt * 6.0f );
			if ( now - m_flStateTime > 0.7f )
				Close( "open" );
			return;
		}
		if ( m_iState == ST_OUT )
		{
			if ( now - m_flStateTime > 1.6f )
				Close( NULL );
			return;
		}
		if ( m_iState == ST_BROKEN )
		{
			m_flTurn = Max( 0.0f, m_flTurn - dt * 4.0f );
			m_flShake = Max( 0.0f, m_flShake - dt * 6.0f );
			m_vecSnapVel.z -= 52.0f * dt;
			m_vecSnapPos += m_vecSnapVel * dt;
			m_angSnapRot += m_angSnapVel * dt;
			if ( now - m_flStateTime > 0.7f )
			{
				if ( m_iPins <= 0 )
				{
					m_iState = ST_OUT;
					m_flStateTime = now;
					PlaySnd( "doors/default_locked.wav", 0.7f );
				}
				else
				{
					m_iState = ST_PLAY;
					NewPin();
					PlaySnd( "physics/metal/metal_canister_impact_soft2.wav", 0.6f, 125 );
				}
			}
			return;
		}

		if ( m_flInsertAnim < 1.0f )
			m_flInsertAnim = Min( 1.0f, m_flInsertAnim + dt * 4.8f );

		// the pin: arrows
		if ( m_bLeft || m_bRight )
			m_flPin = clamp( m_flPin + ( m_bRight ? 70.0f : -70.0f ) * dt * ( Turning() ? 0.0f : 1.0f ), 0.0f, 180.0f );
		if ( fabsf( m_flPin - m_flTickPin ) > 9.0f && now - m_flLastTick > 0.06f && m_flTurn < 0.02f )
		{
			m_flTickPin = m_flPin;
			m_flLastTick = now;
			PlaySnd( "physics/metal/metal_computer_impact_soft1.wav", 0.12f, 160 + RandomInt( 0, 30 ) );
		}

		float allowed = Allowed( m_flPin );
		if ( Turning() )
		{
			if ( m_flTurn < 0.01f && m_flShake <= 0.0f )
				PlaySnd( "doors/door_latch3.wav", 0.25f, 140 );
			if ( m_flTurn < allowed )
			{
				m_flTurn = Min( allowed, m_flTurn + dt * 1.4f );
				m_flShake = Max( 0.0f, m_flShake - dt * 4.0f );
			}
			else if ( allowed < 1.0f )
			{
				m_flStress += dt / m_flHold;
				m_flShake = Min( 1.0f, m_flShake + dt * 6.0f );
				if ( now - m_flLastTick > 0.16f )
				{
					m_flLastTick = now;
					PlaySnd( "physics/metal/metal_solid_impact_soft2.wav", 0.35f, 120 + (int)( m_flStress * 60 ) + RandomInt( -6, 6 ) );
				}
				if ( m_flStress >= 1.0f )
				{
					m_iState = ST_BROKEN;
					m_flStateTime = now;
					m_iPins = Max( 0, m_iPins - 1 );
					m_flBreakPin = m_flPin;
					float rot = m_flTurn * 90.0f;
					float rr = DEG2RAD( rot );
					float pinRoll = ( m_flPin - 90.0f ) + rot;
					float pr = DEG2RAD( pinRoll );
					m_vecSnapPos.Init( 0.0f, -KEYHOLE_PIN_PIVOT_Z * sinf( rr ), KEYHOLE_PIN_PIVOT_Z * cosf( rr ) );
					m_angSnapRot.Init( 0.0f, 0.0f, pinRoll );
					m_vecSnapVel.Init( -8.0f, -sinf( pr ) * 8.5f + RandomFloat( -3.0f, 3.0f ), cosf( pr ) * 8.5f + 7.5f );
					m_angSnapVel.Init( RandomFloat( -260.0f, 260.0f ), RandomFloat( -320.0f, 320.0f ), RandomFloat( 240.0f, 460.0f ) * ( RandomInt( 0, 1 ) ? 1.0f : -1.0f ) );
					PlaySnd( "physics/metal/metal_computer_impact_bullet2.wav", 0.8f, 130 );
					if ( m_iToken )
						engine->ClientCmd_Unrestricted( CFmtStr( "rpm_lockpick_report %d broke\n", m_iToken ) );
				}
			}
			if ( m_flTurn >= 0.999f )
			{
				m_iState = ST_OPEN;
				m_flStateTime = now;
				PlaySnd( "doors/door_latch1.wav", 0.9f );
			}
		}
		else
		{
			if ( m_flTurn > 0.05f && m_flTurn - dt * 3.5f <= 0.05f )
				PlaySnd( "physics/metal/metal_canister_impact_soft3.wav", 0.25f, 140 );
			m_flTurn = Max( 0.0f, m_flTurn - dt * 3.5f );
			m_flShake = Max( 0.0f, m_flShake - dt * 5.0f );
		}
	}

	//---------------------------------------------------------------------
	virtual void OnCursorMoved( int x, int y )
	{
		if ( m_iState != ST_PLAY || Turning() )
			return;
		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		// the screen from 15 % to 85 % = the pin from 0 to 180 degrees
		float f = ( (float)x / Max( 1, sw ) - 0.15f ) / 0.7f;
		m_flPin = clamp( f, 0.0f, 1.0f ) * 180.0f;
	}

	virtual void OnMousePressed( MouseCode code )
	{
		if ( code == MOUSE_LEFT )
			m_bMouseTurn = true;
		else if ( code == MOUSE_RIGHT )
			Close( "cancel" );
	}

	virtual void OnMouseReleased( MouseCode code )
	{
		if ( code == MOUSE_LEFT )
			m_bMouseTurn = false;
	}

	virtual void OnKeyCodePressed( KeyCode code )
	{
		switch ( code )
		{
		case KEY_A: case KEY_D: case KEY_SPACE: m_bKeyTurn = true; return;
		case KEY_LEFT: m_bLeft = true; return;
		case KEY_RIGHT: m_bRight = true; return;
		case KEY_F:
			if ( m_iState == ST_PLAY )
			{
				PlaySnd( "physics/metal/metal_grenade_impact_hard2.wav", 0.8f, 90 );
				Close( "force" );
			}
			return;
		case KEY_TAB: case KEY_E:
			Close( "cancel" );
			return;
		default:
			break;
		}
		BaseClass::OnKeyCodePressed( code );
	}

	virtual void OnKeyCodeReleased( KeyCode code )
	{
		switch ( code )
		{
		case KEY_A: case KEY_D: case KEY_SPACE: m_bKeyTurn = false; return;
		case KEY_LEFT: m_bLeft = false; return;
		case KEY_RIGHT: m_bRight = false; return;
		default:
			break;
		}
		BaseClass::OnKeyCodeReleased( code );
	}

	virtual void OnKeyCodeTyped( KeyCode code )
	{
		if ( code == KEY_ESCAPE )
		{
			Close( "cancel" );
			engine->ClientCmd_Unrestricted( "gameui_hide\n" );
			engine->ClientCmd_Unrestricted( "wait;gameui_hide\n" );
			return;
		}
		BaseClass::OnKeyCodeTyped( code );
	}

	// test hook (rpm_lockpick_key): key name, "pin <deg>"
	void Simulate( const char *what, const char *arg )
	{
		if ( !Q_stricmp( what, "pin" ) )
			m_flPin = clamp( (float)atof( arg ), 0.0f, 180.0f );
		else if ( !Q_stricmp( what, "off" ) )
			m_flPin = clamp( m_flSweet + ( m_flSweet > 90.0f ? -1.0f : 1.0f ) * (float)atof( arg ), 0.0f, 180.0f );
		else if ( !Q_stricmp( what, "turn" ) )
			m_bKeyTurn = atoi( arg ) != 0;
		else if ( !Q_stricmp( what, "force" ) )
			OnKeyCodePressed( KEY_F );
		else if ( !Q_stricmp( what, "esc" ) )
			OnKeyCodeTyped( KEY_ESCAPE );
	}

	//---------------------------------------------------------------------
	virtual void Paint()
	{
		// Keep panel synced with live window resizes
		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		if ( GetWide() != sw || GetTall() != sh )
			SetBounds( 0, 0, sw, sh );

		const Palette_t &p = Pal();
		float now = gpGlobals->realtime;
		float a = Ramp( m_flOpenTime, 0.25f );

		if ( HasLockpick3DModels() )
		{
			Paint3D( p, sw, sh, a, now );
			return;
		}

		PaintLegacy2D( p, sw, sh, a, now );
	}

	void Paint3D( const Palette_t &p, int sw, int sh, float a, float now )
	{
		// Fallout-style darkened live 3D world behind the floating 3D lock
		Rect( 0, 0, sw, sh, Color( 0, 0, 0, (int)( 145 * a ) ) );

		// Responsive layout that adapts cleanly to small/resized windows
		int margin = Sc( 18 );
		int topW = Min( Sc( 560 ), Max( 220, sw - margin * 2 ) );
		int topH = Sc( 68 );
		int topX = ( sw - topW ) / 2;
		int topY = margin;

		int botW = Min( Sc( 600 ), Max( 240, sw - margin * 2 ) );
		int botH = Sc( 84 );
		int botX = ( sw - botW ) / 2;
		int botY = sh - botH - margin;

		int availH = Max( 160, botY - ( topY + topH ) - Sc( 16 ) );
		int stageSz = clamp( Min( sw - margin * 2, availH + Sc( 44 ) ), 160, Sc( 680 ) );
		// Keep stage inside screen bounds even on tiny windows
		stageSz = Min( stageSz, Min( sw, sh ) );
		int sx = clamp( ( sw - stageSz ) / 2, 0, Max( 0, sw - stageSz ) );
		int sy = clamp( topY + topH + ( availH - stageSz ) / 2 + (int)( ( 1.0f - a ) * Sc( 16 ) ), 0, Max( 0, sh - stageSz ) );

		// Publish current lock state
		s_3D.iFrame = gpGlobals->framecount;
		s_3D.iReqSize = stageSz;
		s_3D.iState = m_iState;
		s_3D.flPin = m_flPin;
		s_3D.flTurn = m_flTurn;
		s_3D.flStress = m_flStress;
		s_3D.flShake = m_flShake;
		s_3D.flInsert = m_flInsertAnim;
		s_3D.flStateElapsed = now - m_flStateTime;
		s_3D.flBreakPin = m_flBreakPin;
		s_3D.vecSnapPos = m_vecSnapPos;
		s_3D.angSnapRot = m_angSnapRot;
		s_3D.vecRim.Init( p.accent.r() / 255.0f, p.accent.g() / 255.0f, p.accent.b() / 255.0f );

		if ( UseDeferredLockpickRT() )
		{
			// Deferred mode: blit the supersampled studio-lit PBR render target
			if ( s_3D.bDrawn && s_3D.iDrawnSz > 0 && s_texLockpick.IsValid() )
			{
				if ( !s_3D.pMaterial )
				{
					KeyValues *pKV = new KeyValues( "UnlitGeneric" );
					pKV->SetString( "$basetexture", LOCKPICK_RT_NAME );
					pKV->SetInt( "$translucent", 1 );
					pKV->SetInt( "$vertexcolor", 1 );
					pKV->SetInt( "$vertexalpha", 1 );
					pKV->SetInt( "$ignorez", 1 );
					pKV->SetInt( "$nofog", 1 );
					s_3D.pMaterial = materials->CreateMaterial( "__hl2rpm_lockpick_rt", pKV );
					s_3D.pMaterial->IncrementReferenceCount();
					s_3D.iTexture = surface()->CreateNewTextureID( true );
					s_3D.bMaterialDirty = true;
				}
				if ( s_3D.bMaterialDirty )
				{
					g_pMatSystemSurface->DrawSetTextureMaterial( s_3D.iTexture, s_3D.pMaterial );
					s_3D.bMaterialDirty = false;
				}
				const float rtW = (float)Max( 1, s_texLockpick->GetActualWidth() );
				const float rtH = (float)Max( 1, s_texLockpick->GetActualHeight() );
				surface()->DrawSetTexture( s_3D.iTexture );
				surface()->DrawSetColor( 255, 255, 255, (int)( 255 * a ) );
				surface()->DrawTexturedSubRect( sx, sy, sx + stageSz, sy + stageSz, 0.0f, 0.0f,
					s_3D.iDrawnSz / rtW, s_3D.iDrawnSz / rtH );
			}
		}
		else
		{
			// Forward mode (-nodeferred): draw 3D models directly into the backbuffer
			// (100% solid opaque with zero stock-shader alpha-channel ghosting, and native MSAA!)
			CMatRenderContextPtr pRC( materials );
			int vpx = 0, vpy = 0, vpw = sw, vph = sh;
			pRC->GetViewport( vpx, vpy, vpw, vph );
			int px = sx, py = sy;
			LocalToScreen( px, py );
			DrawLockpickScene( px + vpx, py + vpy, stageSz, stageSz, NULL, false );
		}

		// Compact Fallout-style top header strip
		Plate( topX, topY, topW, topH, (int)( 185 * a ) );
		FrameBox( topX, topY, topW, topH, Sc( 10 ), (int)( 210 * a ) );
		int pad = Sc( 20 );
		Spaced( F_TAB, topX + pad, topY + Sc( 10 ), Fade( p.accent, a ), TR( "Lockpick", "Взлом замка" ), Sc( 3 ), true );
		Text( F_TEXT, topX + topW - pad, topY + Sc( 13 ), Fade( p.text, a ), m_Name.Get(), false, 2, topW / 2 );
		bool bLow = m_iSkill < m_iLevel;
		Text( F_SMALL, topX + pad, topY + Sc( 42 ), Fade( p.dim, a ),
			CFmtStr( "%s: %s (%d)", TR( "Difficulty", "Сложность" ), m_Diff.Get(), m_iLevel ) );
		Text( F_SMALL, topX + topW - pad, topY + Sc( 42 ), Fade( bLow ? p.bad : p.good, a ),
			CFmtStr( "%s %d", TR( "Lockpick", "Взлом" ), m_iSkill ), false, 2 );

		// Dynamic status banner floating cleanly above the bottom strip
		const char *state = NULL;
		Color sc = p.accent;
		if ( m_iState == ST_OPEN )
			state = TR( "UNLOCKED", "ОТКРЫТО" ), sc = p.good;
		else if ( m_iState == ST_BROKEN )
			state = TR( "The pin broke", "Шпилька сломалась" ), sc = p.bad;
		else if ( m_iState == ST_OUT )
			state = TR( "No bobby pins left", "Шпильки кончились" ), sc = p.bad;
		else if ( m_flShake > 0.3f )
			state = TR( "The pin is bending!", "Шпилька гнётся!" ), sc = Fade( p.bad, 0.6f + 0.4f * sinf( now * 20.0f ) );
		if ( state )
			Spaced( F_TEXT, sw / 2, botY - Sc( 30 ), Fade( sc, a ), state, Sc( 2 ), true, 1 );

		// Compact Fallout-style bottom HUD strip
		Plate( botX, botY, botW, botH, (int)( 185 * a ) );
		FrameBox( botX, botY, botW, botH, Sc( 10 ), (int)( 210 * a ) );
		int bx = botX + pad, by = botY + Sc( 12 );
		Text( F_TEXT, bx, by, Fade( p.text, a ), CFmtStr( "%s: %d", TR( "Bobby pins", "Шпильки" ), m_iPins ) );
		Text( F_TEXT, botX + botW - pad, by, Fade( p.dim, a ), CFmtStr( "[F] %s %d%%", TR( "Force", "Силой" ), m_iForce ), false, 2 );
		by += Sc( 30 );
		Line( bx, by, botW - pad * 2, Fade( p.faint, a ) );
		by += Sc( 9 );
		Text( F_SMALL, sw / 2, by, Fade( p.grey, a ),
			TR( "Mouse / Arrows — pin   •   Hold A / D / LMB — turn lock   •   Esc — leave",
				"Мышь / стрелки — шпилька   •   Удерживайте A / D / ЛКМ — поворот   •   Esc — выход" ), false, 1, botW - pad * 2 );
	}

	void PaintLegacy2D( const Palette_t &p, int sw, int sh, float a, float now )
	{
		Rect( 0, 0, sw, sh, Color( 0, 0, 0, (int)( 150 * a ) ) );

		int w = Sc( 600 ), h = Sc( 660 );
		int x = ( sw - w ) / 2, y = ( sh - h ) / 2 + (int)( ( 1.0f - a ) * Sc( 20 ) );
		Plate( x, y, w, h, (int)( 240 * a ) );
		FrameBox( x, y, w, h, -1, (int)( 255 * a ) );

		int hx = x + Sc( 28 ), hy = y + Sc( 20 );
		Spaced( F_TAB, hx, hy, Fade( p.accent, a ), TR( "Lockpick", "Взлом замка" ), Sc( 3 ), true );
		Text( F_TEXT, x + w - Sc( 28 ), hy + Sc( 4 ), Fade( p.text, a ), m_Name.Get(), false, 2, w / 2 );
		hy += Sc( 40 );
		Line( hx, hy, w - Sc( 56 ), Fade( p.faint, a ) );
		hy += Sc( 10 );
		bool bLow = m_iSkill < m_iLevel;
		Text( F_SMALL, hx, hy, Fade( p.dim, a ), CFmtStr( "%s: %s (%d)", TR( "Difficulty", "Сложность" ), m_Diff.Get(), m_iLevel ) );
		Text( F_SMALL, x + w - Sc( 28 ), hy, Fade( bLow ? p.bad : p.good, a ), CFmtStr( "%s %d", TR( "Lockpick", "Взлом" ), m_iSkill ), false, 2 );

		float cx = x + w * 0.5f, cy = y + Sc( 330 );
		float R = (float)Sc( 170 );
		PaintLock2D( cx, cy, R, a, now );

		int ly = (int)( cy + R + Sc( 34 ) );
		const char *state = NULL;
		Color sc = p.accent;
		if ( m_iState == ST_OPEN )
			state = TR( "UNLOCKED", "ОТКРЫТО" ), sc = p.good;
		else if ( m_iState == ST_BROKEN )
			state = TR( "The pin broke", "Шпилька сломалась" ), sc = p.bad;
		else if ( m_iState == ST_OUT )
			state = TR( "No bobby pins left", "Шпильки кончились" ), sc = p.bad;
		else if ( m_flShake > 0.3f )
			state = TR( "The pin is bending!", "Шпилька гнётся!" ), sc = Fade( p.bad, 0.6f + 0.4f * sinf( now * 20.0f ) );
		if ( state )
			Spaced( F_TEXT, (int)cx, ly, Fade( sc, a ), state, Sc( 2 ), true, 1 );
		ly += Sc( 36 );

		Text( F_TEXT, hx, ly, Fade( p.text, a ), CFmtStr( "%s: %d", TR( "Bobby pins", "Шпильки" ), m_iPins ) );
		Text( F_TEXT, x + w - Sc( 28 ), ly, Fade( p.dim, a ), CFmtStr( "[F] %s %d%%", TR( "Force", "Силой" ), m_iForce ), false, 2 );
		ly += Sc( 34 );
		Line( hx, ly, w - Sc( 56 ), Fade( p.faint, a ) );
		ly += Sc( 10 );
		Wrap( F_SMALL, hx, ly, w - Sc( 56 ), Fade( p.grey, a ),
			TR( "Mouse or arrows - move the pin. Hold A / D / left button - turn the lock. Esc - leave.",
				"Мышь или стрелки — шпилька. Удерживайте A / D / левую кнопку — поворот замка. Esc — выйти." ), 2 );
	}

	void PaintLock2D( float cx, float cy, float R, float a, float now )
	{
		const Palette_t &p = Pal();
		float shake = m_flShake * ( sinf( now * 61.0f ) * 1.6f + sinf( now * 37.0f ) * 0.9f );
		float rot = m_flTurn * 90.0f + shake;
		float rr = DEG2RAD( rot );

		Disc( cx, cy, R * 1.08f, Color( 24, 22, 18, (int)( 255 * a ) ), 56 );
		Ring( cx, cy, R * 1.02f, R * 1.08f, Fade( p.dim, a * 0.8f ), 56 );
		Ring( cx, cy, R * 0.9f, R * 0.93f, Fade( p.faint, a ), 56 );
		for ( int i = 0; i <= 12; i++ )
		{
			float t = DEG2RAD( 180.0f + i * 15.0f );
			float r0 = R * ( i % 3 ? 0.95f : 0.94f ), r1 = R * 1.0f;
			ThickLine( cx + cosf( t ) * r0, cy + sinf( t ) * r0, cx + cosf( t ) * r1, cy + sinf( t ) * r1, i % 3 ? 1.0f : 2.0f, Fade( p.faint, a * 1.6f ) );
		}

		float cr = R * 0.62f;
		Disc( cx, cy, cr, Color( 46, 41, 32, (int)( 255 * a ) ), 48 );
		Ring( cx, cy, cr * 0.96f, cr, Fade( p.accent, a * 0.55f ), 48 );
		for ( int i = 0; i < 5; i++ )
		{
			float t = rr + DEG2RAD( -90.0f + ( i - 2 ) * 16.0f );
			Disc( cx + cosf( t ) * cr * 0.8f, cy + sinf( t ) * cr * 0.8f, cr * 0.05f, Fade( p.dim, a * 0.7f ), 10 );
		}
		float ux = -sinf( rr ), uy = cosf( rr );
		float vx = cosf( rr ), vy = sinf( rr );
		Color hole( 6, 6, 5, (int)( 255 * a ) );
		Disc( cx - ux * cr * 0.12f, cy - uy * cr * 0.12f, cr * 0.13f, hole, 20 );
		Quad( cx - ux * cr * 0.1f - vx * cr * 0.06f, cy - uy * cr * 0.1f - vy * cr * 0.06f, cx - ux * cr * 0.1f + vx * cr * 0.06f, cy - uy * cr * 0.1f + vy * cr * 0.06f,
			cx + ux * cr * 0.34f + vx * cr * 0.1f, cy + uy * cr * 0.34f + vy * cr * 0.1f, cx + ux * cr * 0.34f - vx * cr * 0.1f, cy + uy * cr * 0.34f - vy * cr * 0.1f, hole );

		Color steel( 150, 150, 158, (int)( 255 * a ) );
		float wx0 = cx + ux * cr * 0.26f, wy0 = cy + uy * cr * 0.26f;
		float wx1 = cx + ux * R * 1.2f, wy1 = cy + uy * R * 1.2f;
		ThickLine( wx0, wy0, wx1, wy1, R * 0.06f, steel );
		ThickLine( wx1 - vx * R * 0.03f, wy1 - vy * R * 0.03f, wx1 + vx * R * 0.3f, wy1 + vy * R * 0.3f, R * 0.06f, steel );
		ThickLine( wx0 + vx * 1.0f, wy0 + vy * 1.0f, wx1 + vx * 1.0f, wy1 + vy * 1.0f, 1.5f, Color( 220, 220, 228, (int)( 160 * a ) ) );

		if ( m_iState == ST_OUT )
			return;
		float brokeT = m_iState == ST_BROKEN ? clamp( ( now - m_flStateTime ) / 0.5f, 0.0f, 1.0f ) : 0.0f;
		float pinA = m_flPin + ( m_flShake > 0.0f ? sinf( now * 53.0f ) * m_flShake * 2.5f : 0.0f );
		float t = DEG2RAD( 180.0f + pinA );
		float dx = cosf( t ), dy = sinf( t );
		float nx = -dy, ny = dx;
		float bend = m_flStress * 0.22f;
		int stressR = (int)( 210 + 45 * m_flStress ), stressG = (int)( 205 - 130 * m_flStress ), stressB = (int)( 190 - 140 * m_flStress );
		Color pin( stressR, stressG, stressB, (int)( 255 * a * ( 1.0f - brokeT ) ) );
		float r0 = R * 0.05f, r1 = R * 1.3f;
		if ( m_iState == ST_BROKEN )
		{
			float fall = brokeT * R * 0.6f;
			ThickLine( cx + dx * r0, cy + dy * r0, cx + dx * R * 0.5f, cy + dy * R * 0.5f, R * 0.035f, pin );
			ThickLine( cx + dx * R * 0.6f, cy + dy * R * 0.6f + fall, cx + dx * r1, cy + dy * r1 + fall * 1.4f, R * 0.035f, pin );
			return;
		}
		float mx = cx + dx * R * 0.25f + nx * bend * R, my = cy + dy * R * 0.25f + ny * bend * R;
		ThickLine( cx + dx * r0 + nx * bend * R * 1.6f, cy + dy * r0 + ny * bend * R * 1.6f, mx, my, R * 0.035f, pin );
		ThickLine( mx, my, cx + dx * r1, cy + dy * r1, R * 0.035f, pin );
		ThickLine( cx + dx * r1, cy + dy * r1, cx + dx * ( r1 + R * 0.08f ) + nx * R * 0.05f, cy + dy * ( r1 + R * 0.08f ) + ny * R * 0.05f, R * 0.035f, pin );
		ThickLine( cx + dx * R * 0.6f + nx * 1.0f, cy + dy * R * 0.6f + ny * 1.0f, cx + dx * r1 + nx * 1.0f, cy + dy * r1 + ny * 1.0f, 1.0f, Color( 255, 255, 255, (int)( 120 * a ) ) );
	}

private:
	int m_iToken, m_iLevel, m_iSkill, m_iPins, m_iForce;
	float m_flSweet, m_flHalf, m_flHold;
	CUtlString m_Name, m_Diff;
	int m_iState;
	float m_flStateTime, m_flOpenTime, m_flLastThink, m_flLastTick, m_flTickPin;
	float m_flPin, m_flTurn, m_flStress, m_flShake, m_flInsertAnim, m_flBreakPin;
	Vector m_vecSnapPos, m_vecSnapVel;
	QAngle m_angSnapRot, m_angSnapVel;
	bool m_bKeyTurn, m_bMouseTurn, m_bLeft, m_bRight;
};

static CRPMLockpickWindow *s_pLockpick = NULL;

static CRPMLockpickWindow *Window()
{
	if ( !s_pLockpick )
	{
		s_pLockpick = new CRPMLockpickWindow( g_pClientMode ? g_pClientMode->GetViewport() : NULL );
		s_pLockpick->InvalidateLayout( false, true );
	}
	return s_pLockpick;
}

bool RPMLockpick_IsOpen()
{
	return s_pLockpick && s_pLockpick->IsVisible();
}

//-----------------------------------------------------------------------------
// Called from viewrender_deferred.cpp after the main 3D scene (Deferred mode)
//-----------------------------------------------------------------------------
void RPMLockpick_Render()
{
	const bool bActive = RPMLockpick_IsOpen() && ( gpGlobals->framecount - s_3D.iFrame <= 2 ) && HasLockpick3DModels();
	if ( !bActive )
	{
		if ( s_3D.hEnts[0].Get() && gpGlobals->framecount - s_3D.iFrame > 240 )
			ReleaseLockEntities();
		return;
	}

	// Forward mode draws directly inside Paint3D() for solid opaque output
	if ( !UseDeferredLockpickRT() || !s_texLockpick.IsValid() )
		return;

	const int rtW = s_texLockpick->GetActualWidth();
	const int rtH = s_texLockpick->GetActualHeight();
	int bbW = rtW, bbH = rtH;
	materials->GetBackBufferDimensions( bbW, bbH );
	const int maxDim = Min( Min( rtW, rtH ), Min( bbW, bbH ) );
	const int rw = clamp( s_3D.iReqSize * 2, 128, Max( 128, maxDim ) );

	DrawLockpickScene( 0, 0, rw, rw, s_texLockpick, true );
	s_3D.iDrawnSz = rw;
	s_3D.bDrawn = true;
}

CON_COMMAND_F( rpm_lockpick_ui, "HL2RPM (internal): open the lockpicking minigame (sent by the server)", FCVAR_CLIENTDLL )
{
	if ( args.ArgC() < 11 )
		return;
	Window()->Open( atoi( args[1] ), atoi( args[2] ), atoi( args[3] ), (float)atof( args[4] ), (float)atof( args[5] ), (float)atof( args[6] ),
		atoi( args[7] ), atoi( args[8] ), args[9], args[10] );
}

CON_COMMAND_F( rpm_lockpick_pins, "HL2RPM (internal): bobby pins left (sent by the server)", FCVAR_CLIENTDLL )
{
	if ( args.ArgC() < 3 || !s_pLockpick )
		return;
	s_pLockpick->SetPins( atoi( args[1] ), atoi( args[2] ) );
}

CON_COMMAND_F( rpm_lockpick_key, "HL2RPM: drive the lockpicking minigame from the console (tests): pin <deg> | off <deg from the sweet spot> | turn 0|1 | force | esc", FCVAR_CHEAT )
{
	if ( args.ArgC() < 2 || !RPMLockpick_IsOpen() )
		return;
	s_pLockpick->Simulate( args[1], args.ArgC() > 2 ? args[2] : "" );
}
