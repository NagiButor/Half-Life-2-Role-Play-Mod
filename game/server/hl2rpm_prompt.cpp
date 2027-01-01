//========= HL2RPM ============================================================//
//
// The use prompt (M6): what USE would do with the thing under the crosshair -
// "[E] Talk / Guard", "[E] Search / Crate", "[E] Take / Health kit (0.5 kg)",
// "Locked (Lockpick 50)". Ten times a second the server looks at the use target
// of the player (CBasePlayer::FindUseEntity, as USE itself) and sends a change to
// the client: user message "RPMPrompt" (hl2rpm_prompthud.cpp paints it).
//
//   byte verb (RPMPromptVerb_t), byte flags (1 locked, 2 empty, 4 jammed, 8 somebody's - steal), short lock level,
//   string name, string key (the item that opens the lock), float weight
//
//=============================================================================//
#include "cbase.h"
#include "player.h"
#include "items.h"
#include "ai_basenpc.h"
#include "BasePropDoor.h"
#include "basetoggle.h"
#include "doors.h"
#include "loot_container.h"
#include "dialog_definitions.h"
#include "hl2rpm_world.h"
#include "hl2rpm_items.h"
#include "inventory_system.h"
#include "hl2rpm_logic.h"
#include "hl2rpm_prompt.h"
#include "hl2rpm_rpg.h"
#include "tier1/fmtstr.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern bool RPMLoot_DescribeTarget( CBaseEntity *pEnt, const char *&pszName, bool &bCorpse, bool &bEmpty );
extern const char *RPMLoot_GetOwner( CBaseEntity *pEnt );
extern const char *RPMItemEntity_GetItem( CBaseEntity *pEnt, int &count );

static ConVar rpm_prompt( "rpm_prompt", "1", FCVAR_GAMEDLL, "HL2RPM: send the use prompt (what USE does with the thing under the crosshair) to the client" );
static ConVar rpm_prompt_debug( "rpm_prompt_debug", "0", FCVAR_GAMEDLL, "HL2RPM: print every prompt sent to the client (entity, verb, name)" );

struct RPMPrompt_t
{
	int verb, flags, level;
	CUtlString name, key;
	float weight;
	bool operator==( const RPMPrompt_t &o ) const
	{
		return verb == o.verb && flags == o.flags && level == o.level && weight == o.weight && !Q_strcmp( name, o.name ) && !Q_strcmp( key, o.key );
	}
};

static bool CanTalkTo( CBasePlayer *pPlayer, CBaseEntity *pEnt )
{
	CAI_BaseNPC *pNPC = pEnt ? pEnt->MyNPCPointer() : NULL;
	if ( !pNPC || !pNPC->IsAlive() || pNPC->IRelationType( pPlayer ) == D_HT )
		return false;
	const char *tn = STRING( pEnt->GetEntityName() );
	return tn[0] && DialogDefinitions::FindDialogForEntity( tn ) && !DialogDefinitions::IsEntitySpoiled( tn );
}

// Used for both the HUD and the USE press. Standard Source targeting runs
// first, so a pickup on the counter or a usable door always has priority.
// Give an author-placed speaker a little more reach across a service hatch.
// Aim at the visible head or upper chest, never the feet behind a counter.
CBaseEntity *RPM_FindConversation( CBasePlayer *pPlayer, const Vector &eye, const Vector &forward )
{
	if ( !pPlayer->IsAlive() || pPlayer->IsInAVehicle() || pPlayer->GetUseEntity() )
		return NULL;

	const float reach = PLAYER_USE_RADIUS + 24.0f;
	// At arm's length, allow aiming just outside the shoulder. The
	// 24-unit miss limit below narrows the cone across a counter.
	const float minDot = 0.92388f; // 22.5 degrees
	float best = 1.0f;
	CBaseEntity *pBest = NULL;
	for ( CEntitySphereQuery nearNPC( eye, reach, FL_NPC ); nearNPC.GetCurrentEntity(); nearNPC.NextEntity() )
	{
		CBaseEntity *pEnt = nearNPC.GetCurrentEntity();
		if ( !pPlayer->IsUseableEntity( pEnt, 0 ) || !CanTalkTo( pPlayer, pEnt ) )
			continue;

		const Vector head = pEnt->EyePosition();
		const Vector targets[] = { head, head + 0.4f * ( pEnt->WorldSpaceCenter() - head ) };
		for ( int i = 0; i < ARRAYSIZE( targets ); ++i )
		{
			Vector dir = targets[i] - eye;
			const float dist = VectorNormalize( dir );
			const float dot = DotProduct( dir, forward );
			if ( dist > reach || dot < minDot || dist * dist * ( 1.0f - dot * dot ) > 24.0f * 24.0f )
				continue;
			const float score = 1.0f - dot + 0.012f * ( dist / reach );
			if ( score >= best )
				continue;

			trace_t tr;
			UTIL_TraceLine( eye, targets[i], MASK_SOLID | CONTENTS_DEBRIS | CONTENTS_PLAYERCLIP,
							pPlayer, COLLISION_GROUP_NONE, &tr );
			if ( tr.startsolid || tr.allsolid || ( tr.fraction < 1.0f && tr.m_pEnt != pEnt ) )
				continue;
			pBest = pEnt;
			best = score;
		}
	}
	return pBest;
}

// FindUseEntity drives both the HUD and +use. The short 32-unit hull sweeps
// can touch a weapon well outside the view, including one around a corner.
// Keep direct hits (e.g. the far end of a pipe) and the radius assist for
// small items, but only accept an assisted pickup in sight and near the aim.
static bool IsLoosePickup( CBaseEntity *pEnt )
{
	return !pEnt->GetOwnerEntity() && ( pEnt->IsBaseCombatWeapon() ||
		FClassnameIs( pEnt, "item_rpm" ) || FClassnameIs( pEnt, "item_inventory_dropped_ammo" ) || dynamic_cast<CItem *>( pEnt ) );
}

bool RPM_CanUseTarget( CBasePlayer *pPlayer, CBaseEntity *pEnt, const Vector &eye, const Vector &forward, bool directHit )
{
	// A hull sweep can start inside the bounds of a bystander behind
	// the camera. Reserve assisted dialogue for RPM_FindConversation,
	// which checks facing and a clear line of sight to the speaker.
	if ( !directHit && pEnt->IsNPC() && CanTalkTo( pPlayer, pEnt ) )
		return false;
	if ( !IsLoosePickup( pEnt ) )
		return true;
	if ( pEnt->IsEffectActive( EF_NODRAW ) )
		return false;
	if ( directHit )
		return true;

	// A dropped weapon's axis-aligned pickup box can put WorldSpaceCenter()
	// inside the shelf. Test the rotated model centre and its pivot instead.
	Vector centre;
	VectorTransform( pEnt->CollisionProp()->OBBCenter(), pEnt->EntityToWorldTransform(), centre );
	for ( int i = 0; i < 2; ++i )
	{
		const Vector &point = i == 0 ? centre : pEnt->GetAbsOrigin();
		const Vector delta = point - eye;
		const float along = DotProduct( delta, forward );
		const float lengthSq = delta.LengthSqr();
		if ( along <= 0.0f || along * along < 0.5f * lengthSq || lengthSq - along * along > 24.0f * 24.0f )
			continue;

		trace_t tr;
		UTIL_TraceLine( eye, point, MASK_SOLID, pPlayer, COLLISION_GROUP_NONE, &tr );
		if ( !tr.startsolid && ( tr.fraction == 1.0f || tr.m_pEnt == pEnt ) )
			return true;
	}
	return false;
}

static void Describe( CBasePlayer *pPlayer, CBaseEntity *pEnt, RPMPrompt_t &p )
{
	p.verb = PV_NONE;
	p.flags = p.level = 0;
	p.weight = 0.0f;
	p.name.Clear();
	p.key.Clear();
	if ( !pEnt )
		return;

	// Normal conversations retain priority. A silent resident may have
	// a physical action on the same entity found by the actual USE trace.
	if ( pEnt->IsNPC() )
	{
		if ( !CanTalkTo( pPlayer, pEnt ) )
		{
			const char *action = RPMLogic::ResidentAction( pPlayer, pEnt );
			if ( action && action[0] )
			{
				p.verb = PV_NPC_ACTION;
				p.key = action;
				p.name = RPMWorld::GetNPCDisplayNameFor( pEnt );
			}
			return;
		}
		if ( !RPMConduct::CanDeal( pEnt, pPlayer ) )
			return;
		const char *tn = STRING( pEnt->GetEntityName() );
		p.verb = PV_TALK;
		const char *n = DialogDefinitions::GetDisplayNameForEntity( tn );
		if ( !n || !n[0] )
			n = RPMWorld::GetNPCDisplayNameFor( pEnt );
		p.name = n ? n : "";
		return;
	}

	// corpses and containers
	const char *pszName = "";
	bool bCorpse = false, bEmpty = false;
	if ( RPMLoot_DescribeTarget( pEnt, pszName, bCorpse, bEmpty ) )
	{
		CPropLootContainer *pBox = dynamic_cast<CPropLootContainer *>( pEnt );
		// Use is unavailable during a stroke. A saved open container
		// is searchable without a second "open" gesture.
		if ( pBox && pBox->IsLidBusy() )
			return;
		p.verb = ( bCorpse || ( pBox && pBox->IsLidRaised() ) ) ? PV_SEARCH : PV_OPEN;
		p.name = pszName;
		if ( bEmpty )
			p.flags |= 2;
		if ( pBox && pBox->IsLootLocked() )
		{
			p.flags |= 1;
			p.level = pBox->GetLockLevel();
			p.key = pBox->GetLockKey()[0] ? RPMItems::Name( pBox->GetLockKey() ) : "";
			if ( RPMLock::IsJammed( pEnt ) )
				p.flags |= 4;
		}
		// somebody's (not locked): "Steal", the owner in the key field
		const char *pszOwner = RPMLoot_GetOwner( pEnt );
		if ( pszOwner[0] && !( p.flags & 1 ) )
		{
			p.flags |= 8;
			p.key = RPMTheft::OwnerName( pszOwner );
		}
		return;
	}

	// doors
	CBasePropDoor *pDoor = dynamic_cast<CBasePropDoor *>( pEnt );
	if ( pDoor )
	{
		p.verb = pDoor->IsDoorOpen() || pDoor->IsDoorOpening() ? PV_CLOSE_DOOR : PV_OPEN_DOOR;
		if ( pDoor->IsDoorLocked() )
		{
			p.flags |= 1;
			p.level = pDoor->GetRPMLockLevel();
			p.key = pDoor->GetRPMKey()[0] ? RPMItems::Name( pDoor->GetRPMKey() ) : "";
			if ( RPMLock::IsJammed( pEnt ) )
				p.flags |= 4;
		}
		return;
	}

	// Map interlocks stay keyless unless the author fitted an RPG lock.
	CBaseDoor *brush = dynamic_cast<CBaseDoor *>( pEnt );
	if ( brush && brush->HasSpawnFlags( SF_DOOR_PUSE ) )
	{
		const bool canClose = brush->HasSpawnFlags( SF_DOOR_NO_AUTO_RETURN );
		const bool open = brush->m_toggle_state == TS_AT_TOP || brush->m_toggle_state == TS_GOING_UP;
		if ( open && !canClose )
			return;
		p.verb = open ? PV_CLOSE_DOOR : PV_OPEN_DOOR;
		if ( brush->m_bLocked )
		{
			p.flags |= 1;
			p.level = brush->m_iRPMLockLevel;
			if ( brush->m_iszRPMKey != NULL_STRING )
				p.key = RPMItems::Name( STRING( brush->m_iszRPMKey ) );
			if ( p.level > 0 && RPMLock::IsJammed( pEnt ) )
				p.flags |= 4;
		}
		return;
	}

	int count = 1;
	const char *pszItem = RPMItemEntity_GetItem( pEnt, count );
	if ( !pszItem )
		pszItem = InventorySystem::GetLooseAmmo( pEnt, count );
	if ( !pszItem && ( !Q_strnicmp( pEnt->GetClassname(), "weapon_", 7 ) || !Q_strnicmp( pEnt->GetClassname(), "item_", 5 ) ) && !pEnt->GetOwnerEntity() )
		pszItem = pEnt->GetClassname();
	if ( pszItem )
	{
		if ( pEnt->IsEffectActive( EF_NODRAW ) )
			return;
		if ( !IsLoosePickup( pEnt ) )
		{
			trace_t tr;
			UTIL_TraceLine( pPlayer->EyePosition(), pEnt->WorldSpaceCenter(), MASK_SOLID_BRUSHONLY, pPlayer, COLLISION_GROUP_NONE, &tr );
			if ( tr.fraction < 1.0f || tr.startsolid )
				return;
		}
		p.verb = PV_TAKE;
		p.name = RPMItems::Name( pszItem );
		p.weight = InventorySystem::GetPickupWeightKg( pszItem, count );
		if ( count > 1 )
			p.name.Append( CFmtStr( " (%d)", count ) );
		return;
	}

	// terminals: "Use / <title>"
	if ( FClassnameIs( pEnt, "rpm_terminal" ) )
	{
		extern const char *RPMTerminal_GetTitle( CBaseEntity *pEnt );
		p.verb = PV_USE;
		p.name = RPMTerminal_GetTitle( pEnt );
		return;
	}

	// anything else that reacts to USE (buttons, levers)
	if ( pEnt->ObjectCaps() & ( FCAP_IMPULSE_USE | FCAP_CONTINUOUS_USE | FCAP_ONOFF_USE | FCAP_DIRECTIONAL_USE ) )
	{
		if ( FClassnameIs( pEnt, "func_button" ) || FClassnameIs( pEnt, "func_rot_button" ) || FClassnameIs( pEnt, "momentary_rot_button" )
			|| FClassnameIs( pEnt, "func_door" ) || FClassnameIs( pEnt, "func_door_rotating" ) )
		{
			// A control can carry a label without becoming a readable
			// paper. Keep reach and visibility on the physical use target.
			const char *control = pEnt->GetContextValue( "rpm_control" );
			const char *paper = pEnt->GetContextValue( "rpm_document" );
			p.verb = PV_USE;
			if ( control && control[0] )
				p.name = control;
			else if ( paper && paper[0] )
			{
				p.verb = PV_READ;
				p.name = paper;
			}
		}
	}
}

class CRPMPromptSystem : public CAutoGameSystemPerFrame
{
public:
	CRPMPromptSystem() : CAutoGameSystemPerFrame( "CRPMPromptSystem" ) { m_flNext = 0.0f; Reset(); }

	void Reset()
	{
		m_Last.verb = -1;
		m_Last.flags = m_Last.level = 0;
		m_Last.weight = 0.0f;
	}

	virtual void LevelInitPostEntity() { Reset(); m_flNext = 0.0f; }

	virtual void FrameUpdatePostEntityThink()
	{
		if ( gpGlobals->curtime < m_flNext )
			return;
		m_flNext = gpGlobals->curtime + 0.1f;
		CBasePlayer *pPlayer = UTIL_GetLocalPlayer();
		if ( !pPlayer )
			return;
		RPMPrompt_t p;
		CBaseEntity *pUse = NULL;
		// seated: E stands up first (hl2_player.cpp) - so no "take" of a note lying next to the body
		extern bool RPMSeat_IsSeated( CBasePlayer *pPlayer );
		if ( rpm_prompt.GetBool() && pPlayer->IsAlive() && !pPlayer->IsInAVehicle() && !pPlayer->GetUseEntity() && !RPMSeat_IsSeated( pPlayer ) )
			pUse = pPlayer->FindUseEntity();
		Describe( pPlayer, pUse, p );
		// Override only the exact entity the next USE press will address.
		const char *choice, *detail;
		if ( pUse && RPMLogic::PendingUsePrompt( pPlayer, pUse, choice, detail ) )
		{
			Describe( pPlayer, NULL, p );
			p.verb = detail[0] ? PV_BOARD : PV_CONFIRM;
			p.name = choice;
			p.key = detail;
		}
		// furniture markers: sit / lie / lean, or stand up while seated (hl2rpm_seat.cpp)
		extern bool RPMSeat_Describe( CBasePlayer *pPlayer, int &verb, CUtlString &name );
		int seatVerb = 0;
		CUtlString seatName;
		if ( rpm_prompt.GetBool() && ( p.verb == PV_NONE || p.verb == PV_USE ) && RPMSeat_Describe( pPlayer, seatVerb, seatName ) )
		{
			Describe( pPlayer, NULL, p );
			p.verb = seatVerb;
			p.name = seatName;
		}
		if ( p == m_Last )
			return;
		m_Last = p;
		if ( rpm_prompt_debug.GetBool() )
			Msg( "[prompt] %s -> verb %d flags %d level %d '%s' key '%s' %.2f kg\n", pUse ? pUse->GetDebugName() : "(none)",
				p.verb, p.flags, p.level, p.name.Get(), p.key.Get(), p.weight );
		CSingleUserRecipientFilter filter( pPlayer );
		filter.MakeReliable();
		UserMessageBegin( filter, "RPMPrompt" );
		WRITE_BYTE( p.verb );
		WRITE_BYTE( p.flags );
		WRITE_SHORT( p.level );
		WRITE_STRING( p.name.Get() );
		WRITE_STRING( p.key.Get() );
		WRITE_FLOAT( p.weight );
		MessageEnd();
	}

	float m_flNext;
	RPMPrompt_t m_Last;
};

static CRPMPromptSystem g_RPMPromptSystem;
