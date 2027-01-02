//========= HL2RPM ============================================================//
//
// RPG state of the game (see hl2rpm_rpg.h). The state is one KeyValues tree, saved
// as text in its own save/restore block: new fields don't break old saves.
//
//=============================================================================//
#include "cbase.h"
#include "hl2rpm_rpg.h"
#include "hl2rpm_char.h"
#include "hl2rpm_world.h"
#include "hl2rpm_audio.h"
#include "hl2rpm_logic.h"
#include "ai_basenpc.h"
#include "hl2rpm_rpgdefs.h"
#include "hl2rpm_items.h"
#include "inventory_system.h"
#include "player.h"
#include "saverestore.h"
#include "saverestore_utlvector.h"
#include "isaverestore.h"
#include "timecycle/env_timecycle.h"
#include "filesystem.h"
#include "KeyValues.h"
#include "tier1/fmtstr.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static KeyValues *g_pRPMState = NULL;

static KeyValues *State()
{
	if ( !g_pRPMState )
		g_pRPMState = new KeyValues( "RPMState" );
	return g_pRPMState;
}

static void ResetState()
{
	if ( g_pRPMState )
		g_pRPMState->deleteThis();
	g_pRPMState = new KeyValues( "RPMState" );
}

namespace RPMState
{
	bool GetFlag( const char *name )
	{
		return State()->FindKey( "flags", true )->GetInt( name, 0 ) != 0;
	}

	void SetFlag( const char *name, bool on )
	{
		KeyValues *f = State()->FindKey( "flags", true );
		if ( on )
			f->SetInt( name, 1 );
		else if ( KeyValues *k = f->FindKey( name ) )
			f->RemoveSubKey( k ), k->deleteThis();
	}

	int GetVar( const char *name, int def )
	{
		return State()->FindKey( "vars", true )->GetInt( name, def );
	}

	void SetVar( const char *name, int value )
	{
		State()->FindKey( "vars", true )->SetInt( name, value );
	}

	KeyValues *Section( const char *name )
	{
		return State()->FindKey( name, true );
	}

	double GameHours()
	{
		KeyValues *c = State()->FindKey( "clock", true );
		return c->GetInt( "day", 0 ) * 24.0 + c->GetFloat( "hours", 0.0f );
	}

	int PlayerLevel( CBasePlayer *pPlayer )
	{
		return RPMChar::Level();
	}

	int PlayerSkill( CBasePlayer *pPlayer, const char *skill )
	{
		return RPMChar::Skill( skill );		// attributes, tag, points, perks (hl2rpm_char.cpp)
	}
}

// the day counter: the time of day wraps over midnight
class CRPMStateSystem : public CAutoGameSystemPerFrame
{
public:
	CRPMStateSystem() : CAutoGameSystemPerFrame( "CRPMStateSystem" ) {}

	virtual void LevelInitPreEntity()
	{
		if ( gpGlobals->eLoadType == MapLoad_NewGame )
			ResetState();
	}

	virtual void FrameUpdatePostEntityThink()
	{
		float h;
		if ( !WorldClock_GetHours( h ) )
			return;
		KeyValues *c = State()->FindKey( "clock", true );
		float last = c->GetFloat( "hours", -1.0f );
		if ( last >= 0.0f && h + 12.0f < last )		// went past midnight (not a jump backwards by a command)
			c->SetInt( "day", c->GetInt( "day", 0 ) + 1 );
		c->SetFloat( "hours", h );
	}
};
static CRPMStateSystem g_RPMStateSystem;

//-----------------------------------------------------------------------------
// Save / restore: the tree as text
//-----------------------------------------------------------------------------
static short RPMSTATE_SAVE_VERSION = 1;

class CRPMStateSaveRestoreBlockHandler : public CDefSaveRestoreBlockHandler
{
public:
	const char *GetBlockName() { return "RPMState"; }

	void WriteSaveHeaders( ISave *pSave )
	{
		pSave->WriteShort( &RPMSTATE_SAVE_VERSION );
	}

	void Save( ISave *pSave )
	{
		CUtlBuffer buf( 0, 0, CUtlBuffer::TEXT_BUFFER );
		State()->RecursiveSaveToFile( buf, 0 );
		int len = buf.TellPut();
		pSave->StartBlock( "RPMStateText" );
		pSave->WriteInt( &len );
		if ( len > 0 )
			pSave->WriteData( (const char *)buf.Base(), len );
		pSave->EndBlock();
	}

	void ReadRestoreHeaders( IRestore *pRestore )
	{
		short version;
		pRestore->ReadShort( &version );
		m_bDoLoad = ( version == RPMSTATE_SAVE_VERSION ) && ( gpGlobals->eLoadType == MapLoad_LoadGame );
	}

	void Restore( IRestore *pRestore, bool createPlayers )
	{
		if ( !m_bDoLoad )
			return;
		pRestore->StartBlock();
		int len = 0;
		pRestore->ReadInt( &len );
		ResetState();
		if ( len > 0 && len < 16 * 1024 * 1024 )
		{
			char *data = new char[len + 1];
			pRestore->ReadData( data, len, len );
			data[len] = 0;
			CUtlBuffer buf( data, len, CUtlBuffer::TEXT_BUFFER | CUtlBuffer::READ_ONLY );
			g_pRPMState->LoadFromBuffer( "RPMState", buf );
			delete[] data;
		}
		pRestore->EndBlock();
	}

private:
	bool m_bDoLoad = false;
};

static CRPMStateSaveRestoreBlockHandler g_RPMStateSaveRestore;

ISaveRestoreBlockHandler *GetRPMStateSaveRestoreBlockHandler()
{
	return &g_RPMStateSaveRestore;
}

//-----------------------------------------------------------------------------
// Loot lists: scripts/rpg/lootlists.txt
//-----------------------------------------------------------------------------
namespace RPMLoot
{
	static KeyValues *g_pLists = NULL;
	static long g_ListsTime = 0;

	static KeyValues *Lists()
	{
		long t = filesystem->GetFileTime( "scripts/rpg/lootlists.txt", "GAME" );
		if ( !g_pLists || t != g_ListsTime )
		{
			if ( g_pLists )
				g_pLists->deleteThis();
			g_pLists = new KeyValues( "LootLists" );
			g_pLists->LoadFromFile( filesystem, "scripts/rpg/lootlists.txt", "GAME" );
			g_ListsTime = t;
		}
		return g_pLists;
	}

	static void AddItem( CUtlString &out, const char *item, int count )
	{
		if ( count <= 0 || !item[0] )
			return;
		bool bStack = RPMItems::IsStackable( item ) || InventorySystem::IsAmmoItem( item );
		int n = bStack ? 1 : count;
		for ( int i = 0; i < n; i++ )
		{
			if ( !out.IsEmpty() )
				out.Append( ";" );
			out.Append( item );
			if ( bStack && count > 1 )
				out.Append( CFmtStr( ":%d", count ).Access() );
		}
	}

	static void Roll( const char *id, CUtlString &out, int level, int depth )
	{
		KeyValues *l = depth < 5 ? Lists()->FindKey( id ) : NULL;
		if ( !l )
		{
			Warning( "RPMLoot: no loot list '%s'\n", id );
			return;
		}
		bool bOne = !Q_stricmp( l->GetString( "pick", "" ), "one" );
		CUtlVector<KeyValues *> ok;
		int total = 0;
		for ( KeyValues *e = l->GetFirstTrueSubKey(); e; e = e->GetNextTrueSubKey() )
		{
			if ( level < e->GetInt( "level", 0 ) )
				continue;
			if ( bOne )
			{
				ok.AddToTail( e );
				total += Max( 1, e->GetInt( "chance", 100 ) );
				continue;
			}
			if ( RandomInt( 1, 100 ) > e->GetInt( "chance", 100 ) )
				continue;
			ok.AddToTail( e );
		}
		if ( bOne && ok.Count() )
		{
			int r = RandomInt( 1, total );
			KeyValues *pick = ok[0];
			for ( int i = 0; i < ok.Count(); i++ )
			{
				r -= Max( 1, ok[i]->GetInt( "chance", 100 ) );
				if ( r <= 0 )
				{
					pick = ok[i];
					break;
				}
			}
			ok.RemoveAll();
			ok.AddToTail( pick );
		}
		for ( int i = 0; i < ok.Count(); i++ )
		{
			KeyValues *e = ok[i];
			const char *item = e->GetString( "item", "" );
			int lo = e->GetInt( "min", 1 ), hi = Max( lo, e->GetInt( "max", lo ) );
			int n = RandomInt( lo, hi );
			if ( !Q_strnicmp( item, "list:", 5 ) )
			{
				for ( int k = 0; k < n; k++ )
					Roll( item + 5, out, level, depth + 1 );
			}
			else
				AddItem( out, item, n );
		}
	}

	bool Resolve( const char *pszIn, CUtlString &out, CBasePlayer *pPlayer )
	{
		out.Clear();
		if ( !pszIn || !Q_stristr( pszIn, "list:" ) )
		{
			out = pszIn ? pszIn : "";
			return false;
		}
		int level = RPMState::PlayerLevel( pPlayer );
		CUtlStringList parts;
		V_SplitString( pszIn, ";", parts );
		for ( int i = 0; i < parts.Count(); i++ )
		{
			const char *p = parts[i];
			while ( *p == ' ' )
				p++;
			if ( !Q_strnicmp( p, "list:", 5 ) )
				Roll( p + 5, out, level, 0 );
			else if ( p[0] )
			{
				if ( !out.IsEmpty() )
					out.Append( ";" );
				out.Append( p );
			}
		}
		return true;
	}
}

//-----------------------------------------------------------------------------
// Locks
//-----------------------------------------------------------------------------
static bool PlayerHasItem( CBasePlayer *pPlayer, const char *item )
{
	CUtlVector<CUtlString> items;
	InventorySystem::GetInventoryItemStringsForPlayer( pPlayer, items );
	int n = Q_strlen( item );
	for ( int i = 0; i < items.Count(); i++ )
	{
		const char *s = items[i].Get();
		if ( !Q_strnicmp( s, item, n ) && ( s[n] == 0 || s[n] == ':' ) )
			return true;
	}
	return false;
}

//=============================================================================
// Theft (New Vegas): the owner of a container is an NPC or a faction
//=============================================================================
namespace RPMConduct
{
	static const RPMNPCDef_t *Resident( CBaseEntity *actor )
	{
		if ( !actor || actor->GetEntityName() == NULL_STRING )
			return NULL;
		const RPMNPCDef_t *def = RPMWorld::FindNPCDef( STRING( actor->GetEntityName() ) );
		return def && def->crimeRole != RPM_CRIME_NONE ? def : NULL;
	}

	int Trust( const char *id )
	{
		return id && id[0] ? clamp( RPMState::GetVar( CFmtStr( "trust.%s", id ) ), -100, 100 ) : 0;
	}

	static void LoseTrust( const char *id, int amount )
	{
		RPMState::SetVar( CFmtStr( "trust.%s", id ), Max( -100, Trust( id ) - amount ) );
	}

	static bool AvoidsPlayer( const RPMNPCDef_t *def )
	{
		const char *id = def->targetname.Get();
		return RPMState::GetFlag( CFmtStr( "attacked.%s", id ) ) ||
			RPMState::GetFlag( CFmtStr( "pursuing.%s", id ) ) || Trust( id ) <= -25 ||
			( def->faction.Length() && RPMState::Section( "rep_hostile" )->GetInt( def->faction.Get() ) );
	}

	// Restore the relationship, never the current whereabouts of an unseen player.
	bool ApplyMemory( CAI_BaseNPC *actor, CBasePlayer *player, const RPMNPCDef_t *def )
	{
		if ( !player || !def || def->crimeRole == RPM_CRIME_NONE || !AvoidsPlayer( def ) )
			return false;
		Disposition_t d = def->crimeRole == RPM_CRIME_GUARD ? D_HT : D_FR;
		if ( actor->IRelationType( player ) != d )
			actor->AddEntityRelationship( player, d, 105 );
		actor->SetRPMPlayerRelation();
		return true;
	}

	bool CanDeal( CBaseEntity *actor, CBasePlayer *player, bool notify )
	{
		if ( !actor || !player )
			return false;
		const RPMNPCDef_t *def = Resident( actor );
		if ( !def )
			return true;
		CAI_BaseNPC *npc = actor->MyNPCPointer();
		if ( !npc || !npc->IsAlive() || npc->IsMarkedForDeletion() || npc->GetHealth() <= 0 )
			return false;
		const Disposition_t relation = npc->IRelationType( player );
		if ( relation != D_HT && relation != D_FR && !AvoidsPlayer( def ) )
			return true;
		if ( notify )
		{
			const char *name = RPMWorld::GetNPCDisplayNameFor( actor );
			RPMLogic::Toast( player, "rep", CFmtStr( !Q_stricmp( RPMItems::Language(), "russian" ) ?
				"%s отказывается с вами говорить." : "%s refuses to speak to you.", name ), "" );
		}
		if ( RPMWorld::IsDebugEnabled() )
			Msg( "[conduct] refused %s trust=%d\n", def->targetname.Get(), Trust( def->targetname.Get() ) );
		return false;
	}

	bool CanContinue( const char *id, CBasePlayer *player )
	{
		// A radio or a scripted narrative dialog may have no physical speaker.
		const RPMNPCDef_t *def = RPMWorld::FindNPCDef( id );
		return !def || def->crimeRole == RPM_CRIME_NONE ||
			CanDeal( gEntList.FindEntityByName( NULL, id ), player );
	}

	// Seeing a person through an open door doesn't give a view of the desk
	// or victim behind the wall. Do both traces even at arm's length.
	static bool Saw( CAI_BaseNPC *witness, CBasePlayer *player, CBaseEntity *target )
	{
		const Vector eye = witness->EyePosition();
		if ( ( player->EyePosition() - eye ).LengthSqr() > 1200.0f * 1200.0f ||
			 ( target->WorldSpaceCenter() - eye ).LengthSqr() > 1200.0f * 1200.0f )
			return false;
		// The AI visibility cache is symmetric and can outlive a door
		// closing. Take a fresh trace in this direction for each incident.
		const bool facesPlayer = witness->FInViewCone( player );
		const bool facesTarget = target == witness || witness->FInViewCone( target );
		const bool seesPlayer = facesPlayer && witness->CBaseEntity::FVisible( player );
		const bool seesTarget = target == witness ||
			( seesPlayer && facesTarget && witness->CBaseEntity::FVisible( target ) );
		if ( RPMWorld::IsDebugEnabled() && witness->GetEntityName() != NULL_STRING )
		{
			const Vector dir = witness->EyeDirection2D();
			Msg( "[sight] %s facing=%.2f,%.2f cone=%d/%d visible=%d/%d\n",
				 STRING( witness->GetEntityName() ), dir.x, dir.y,
				 facesPlayer, facesTarget, seesPlayer, seesTarget );
		}
		return seesPlayer && seesTarget;
	}

	static void React( CAI_BaseNPC *actor, CBasePlayer *player, const RPMNPCDef_t *def )
	{
		if ( def->crimeRole == RPM_CRIME_GUARD )
			RPMState::SetFlag( CFmtStr( "pursuing.%s", def->targetname.Get() ), true );
		if ( !ApplyMemory( actor, player, def ) )
			return;
		actor->UpdateEnemyMemory( player, player->GetAbsOrigin() );
		actor->SetEnemy( player, true );
		actor->Wake( player );
	}

	// A threat made face to face is not damage. Keep this account
	// independent: no fake bullet, no self-defence exemption on a later
	// attack, and no remote witnesses merely because they share a faction.
	bool Threaten( CBaseEntity *target, CBasePlayer *player )
	{
		const RPMNPCDef_t *def = Resident( target );
		CAI_BaseNPC *victim = def ? target->MyNPCPointer() : NULL;
		if ( !player || !victim || !victim->IsAlive() || victim->GetHealth() <= 0 ||
			victim->IsMarkedForDeletion() || !player->IsAlive() ||
			( player->EyePosition() - victim->EyePosition() ).LengthSqr() > 192.0f * 192.0f ||
			!player->FVisible( victim ) )
			return false;

		const char *id = def->targetname.Get();
		CFmtStr act( "threatened.%s", id );
		if ( RPMState::GetFlag( act ) )
			return false;
		RPMState::SetFlag( act, true );
		LoseTrust( id, 45 );
		React( victim, player, def );
		int seen = 0;
		CAI_BaseNPC **actors = g_AI_Manager.AccessAIs();
		for ( int i = 0; i < g_AI_Manager.NumAIs(); ++i )
		{
			CAI_BaseNPC *w = actors[i];
			if ( !w || w == victim || !w->IsAlive() || w->GetHealth() <= 0 || w->IsMarkedForDeletion() )
				continue;
			// Reading a threat takes both a view of the exchange and
			// earshot. Apply the tighter limit before either visibility trace.
			if ( ( w->EyePosition() - player->EyePosition() ).LengthSqr() > 256.0f * 256.0f )
				continue;
			const RPMNPCDef_t *observer = Resident( w );
			if ( !observer || !Saw( w, player, victim ) )
				continue;
			const char *who = observer->targetname.Get();
			RPMState::SetFlag( CFmtStr( "heard_threat.%s.%s", who, id ), true );
			LoseTrust( who, 15 );
			React( w, player, observer );
			++seen;
			if ( RPMWorld::IsDebugEnabled() )
				Msg( "[conduct] heard %s victim=%s trust=%d\n", who, id, Trust( who ) );
		}
		if ( seen && def->faction.Length() )
			RPMChar::AddFactionRep( player, def->faction.Get(), -Max( 0, (int)RPMRPG::Rule( "rep_theft" ) ) );
		if ( RPMWorld::IsDebugEnabled() )
			Msg( "[conduct] threatened %s witnesses=%d trust=%d\n", id, seen, Trust( id ) );
		return true;
	}

	bool Damage( CAI_BaseNPC *victim, CBasePlayer *player, bool lostHealth )
	{
		const RPMNPCDef_t *def = Resident( victim );
		if ( !def || !player )
			return false;
		if ( !lostHealth )
			return true;
		const char *id = def->targetname.Get();
		CFmtStr attacked( "attacked.%s", id );
		const bool first = !RPMState::GetFlag( attacked );
		// Do not retroactively classify the next shot as self-defence once
		// an officer retaliates. An enemy who attacked first is different.
		if ( first && victim->IRelationType( player ) == D_HT )
			return true;
		const bool lethal = victim->GetHealth() <= 0;
		if ( first )
		{
			RPMState::SetFlag( attacked, true );
			LoseTrust( id, 75 );
		}
		if ( !lethal && ( first || victim->GetEnemy() != player ) )
			React( victim, player, def );

		int seen = 0;
		const int severity = lethal ? 2 : 1;
		CAI_BaseNPC **actors = g_AI_Manager.AccessAIs();
		for ( int i = 0; i < g_AI_Manager.NumAIs(); ++i )
		{
			CAI_BaseNPC *w = actors[i];
			if ( !w || w == victim || !w->IsAlive() || w->GetHealth() <= 0 || w->IsMarkedForDeletion() )
				continue;
			const RPMNPCDef_t *observer = Resident( w );
			if ( !observer )
				continue;
			const char *who = observer->targetname.Get();
			CFmtStr key( "saw.%s.%s", who, id );
			int previous = RPMState::GetVar( key );
			if ( previous >= severity || !Saw( w, player, victim ) )
				continue;
			// Keep independent accounts. Repeated pellets or a later shot
			// can upgrade a report but never charge for the same harm twice.
			RPMState::SetVar( key, severity );
			LoseTrust( who, ( lethal ? 55 : 30 ) - ( previous ? 30 : 0 ) );
			React( w, player, observer );
			++seen;
			if ( RPMWorld::IsDebugEnabled() )
				Msg( "[conduct] witness %s victim=%s severity=%d trust=%d\n", who, id, severity, Trust( who ) );
		}
		// A survivor remembers being hurt. Public standing requires a
		// separate observer who can identify both people at this instant.
		const char *faction = def->faction.Get();
		if ( seen && faction[0] )
		{
			CFmtStr key( "reported.%s", id );
			const int paid = RPMState::GetVar( key );
			const int penalty = Max( 0, (int)RPMRPG::Rule( "rep_kill" ) );
			const int cost = lethal ? penalty : penalty * 2 / 5;
			if ( cost > paid )
			{
				RPMState::SetVar( key, cost );
				RPMChar::AddFactionRep( player, faction, paid - cost );
			}
		}
		if ( RPMWorld::IsDebugEnabled() )
			Msg( "[conduct] %s %s hp=%d new_witnesses=%d trust=%d\n", lethal ? "killed" : "hurt", id,
				victim->GetHealth(), seen, Trust( id ) );
		return true;
	}
}

namespace RPMTheft
{
	const char *OwnerName( const char *pszOwner )
	{
		if ( !pszOwner || !pszOwner[0] )
			return "";
		const char *n = RPMWorld::GetNPCDisplayName( pszOwner );
		if ( n && n[0] )
			return n;
		n = RPMWorld::FactionName( pszOwner );
		return n && n[0] ? n : pszOwner;
	}

	// the faction behind the owner: the faction itself, or the faction of the owner NPC
	static const char *OwnerFaction( const char *pszOwner )
	{
		// A dead or off-shift shopkeeper still has neighbours.
		const RPMNPCDef_t *def = RPMWorld::FindNPCDef( pszOwner );
		if ( def && def->faction.Length() )
			return def->faction.Get();
		CBaseEntity *pOwner = gEntList.FindEntityByName( NULL, pszOwner );
		CAI_BaseNPC *pNPC = pOwner ? pOwner->MyNPCPointer() : NULL;
		if ( pNPC )
			return pNPC->GetFactionTag();
		return pszOwner;
	}

	void OnTake( CBasePlayer *pPlayer, CBaseEntity *pContainer, const char *pszOwner, bool breakIn )
	{
		if ( !pPlayer || !pContainer || !pszOwner || !pszOwner[0] )
			return;
		// once per container in a few seconds (take all, several items in a row)
		static EHANDLE s_hLast;
		static float s_flLast = -100.0f;
		if ( s_hLast.Get() == pContainer && gpGlobals->curtime >= s_flLast && gpGlobals->curtime - s_flLast < 5.0f )
			return;
		const char *pszFaction = OwnerFaction( pszOwner );
		bool bSeen = false;
		CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
		for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
		{
			CAI_BaseNPC *pNPC = ppAIs[i];
			if ( !pNPC || !pNPC->IsAlive() )
				continue;
			const bool bOwner = pNPC->GetEntityName() != NULL_STRING && !Q_stricmp( STRING( pNPC->GetEntityName() ), pszOwner );
			const char *pszTag = pNPC->GetFactionTag();
			const bool bFaction = pszFaction && pszFaction[0] && pszTag && pszTag[0] && !Q_stricmp( pszTag, pszFaction );
			const RPMNPCDef_t *def = RPMConduct::Resident( pNPC );
			if ( !bOwner && !bFaction && ( !def || def->crimeRole != RPM_CRIME_GUARD ) )
				continue;
			if ( !RPMConduct::Saw( pNPC, pPlayer, pContainer ) )
				continue;
			bSeen = true;
			RPMAudio::Bark( pNPC, "theft" );
			if ( def )
			{
				const char *who = def->targetname.Get();
				RPMState::SetFlag( CFmtStr( "theft.%s", who ), true );
				RPMConduct::LoseTrust( who, bOwner ? 35 : 15 );
				RPMConduct::React( pNPC, pPlayer, def );
			}
			else
				pNPC->AddEntityRelationship( pPlayer, D_HT, 50 );
			DevMsg( "RPMTheft: %s saw the player steal from %s\n", pNPC->GetDebugName(), pContainer->GetDebugName() );
		}
		if ( !bSeen )
			return;
		s_hLast = pContainer;
		s_flLast = gpGlobals->curtime;
		const bool ru = !Q_stricmp( RPMItems::Language(), "russian" );
		const char *warning = breakIn ? ( ru ? "Взлом заметили!" : "You were seen breaking in!" ) :
			( ru ? "Кражу заметили!" : "Your theft was seen!" );
		RPMLogic::Toast( pPlayer, "rep", warning, "hl2rpm/ui/relations_ruined_or_bad_karma.wav" );
		if ( pszFaction && pszFaction[0] && RPMWorld::FactionName( pszFaction )[0] )
			RPMChar::AddFactionRep( pPlayer, pszFaction, -(int)RPMRPG::Rule( "rep_theft" ) );
	}
}

namespace RPMLock
{
	bool TryOpen( CBaseEntity *pEnt, CBasePlayer *pPlayer, const char *pszKey, int iLevel, const char *lockOwner )
	{
		if ( !pPlayer )
			return false;
		// the lockpicking minigame has just opened it
		if ( RPMLock::TakePass( pEnt ) )
		{
			RPMTheft::OnTake( pPlayer, pEnt, lockOwner, true );
			return true;
		}
		bool ru = !Q_stricmp( RPMItems::Language(), "russian" );
		if ( pszKey && pszKey[0] && PlayerHasItem( pPlayer, pszKey ) )
		{
			engine->ClientCommand( pPlayer->edict(), "ui_toast \"inventory\" \"%s: %s\" \"doors/default_locked.wav\"\n",
				ru ? "Открыто ключом" : "Unlocked with", RPMItems::Name( pszKey ) );
			return true;
		}
		char id[160];
		RPMLock::LockId( pEnt, id, sizeof( id ) );
		if ( RPMState::Section( "unlocked" )->GetInt( id, 0 ) )
			return true;
		// a failed "force" jammed it
		if ( RPMLock::IsJammed( pEnt ) )
		{
			char msg[256];
			if ( pszKey && pszKey[0] )
				Q_snprintf( msg, sizeof( msg ), ru ? "Замок заклинило. Нужен ключ: %s" : "The lock is jammed. Requires: %s", RPMItems::Name( pszKey ) );
			else
				Q_strncpy( msg, ru ? "Замок заклинило" : "The lock is jammed", sizeof( msg ) );
			engine->ClientCommand( pPlayer->edict(), "ui_toast \"inventory\" \"%s\" \"doors/default_locked.wav\"\n", msg );
			return false;
		}
		if ( iLevel > 0 && iLevel <= 100 )
		{
			static ConVarRef rpm_lockpick( "rpm_lockpick" );
			if ( !rpm_lockpick.IsValid() || rpm_lockpick.GetBool() )
			{
				// the minigame (or a message why not); the lock opens later from there
				RPMLock::StartMinigame( pEnt, pPlayer, iLevel );
				return false;
			}
			if ( RPMState::PlayerSkill( pPlayer, "lockpick" ) >= iLevel )
			{
				engine->ClientCommand( pPlayer->edict(), "ui_toast \"inventory\" \"%s\" \"doors/latchunlocked1.wav\"\n",
					ru ? "Замок взломан" : "Lock picked" );
				RPMLock::GrantPicked( pEnt, pPlayer, iLevel );
				RPMState::Section( "unlocked" )->SetInt( id, 1 );
				RPMTheft::OnTake( pPlayer, pEnt, lockOwner, true );
				return true;
			}
		}
		char msg[256];
		if ( pszKey && pszKey[0] && iLevel > 0 && iLevel <= 100 )
			Q_snprintf( msg, sizeof( msg ), ru ? "Заперто. Нужен ключ: %s или Взлом %d" : "Locked. Requires: %s or Lockpick %d", RPMItems::Name( pszKey ), iLevel );
		else if ( pszKey && pszKey[0] )
			Q_snprintf( msg, sizeof( msg ), ru ? "Заперто. Нужен ключ: %s" : "Locked. Requires: %s", RPMItems::Name( pszKey ) );
		else if ( iLevel > 0 && iLevel <= 100 )
			Q_snprintf( msg, sizeof( msg ), ru ? "Заперто. Взлом %d" : "Locked. Lockpick %d", iLevel );
		else
			Q_strncpy( msg, ru ? "Заперто" : "Locked", sizeof( msg ) );
		engine->ClientCommand( pPlayer->edict(), "ui_toast \"inventory\" \"%s\" \"doors/default_locked.wav\"\n", msg );
		return false;
	}
}

//-----------------------------------------------------------------------------
// Console
//-----------------------------------------------------------------------------
CON_COMMAND( rpm_flag, "HL2RPM: rpm_flag <name> [0|1] - show or set a world flag" )
{
	if ( args.ArgC() < 2 )
		return;
	if ( args.ArgC() >= 3 )
		RPMState::SetFlag( args[1], atoi( args[2] ) != 0 );
	Msg( "flag %s = %d\n", args[1], RPMState::GetFlag( args[1] ) ? 1 : 0 );
}

CON_COMMAND( rpm_var, "HL2RPM: rpm_var <name> [value] - show or set a world variable" )
{
	if ( args.ArgC() < 2 )
		return;
	if ( args.ArgC() >= 3 )
		RPMState::SetVar( args[1], atoi( args[2] ) );
	Msg( "var %s = %d\n", args[1], RPMState::GetVar( args[1] ) );
}

CON_COMMAND( rpm_state_dump, "HL2RPM: print the RPG state (flags, variables, clock, player)" )
{
	CUtlBuffer buf( 0, 0, CUtlBuffer::TEXT_BUFFER );
	State()->RecursiveSaveToFile( buf, 0 );
	buf.PutChar( 0 );
	Msg( "%s\nRPMState: game time %.1f h (%d complete days)\n", (const char *)buf.Base(), RPMState::GameHours(), (int)( RPMState::GameHours() / 24.0 ) );
}

CON_COMMAND( rpm_loot_roll, "HL2RPM: rpm_loot_roll <list id> - roll a loot list and print what drops (test)" )
{
	if ( args.ArgC() < 2 )
		return;
	CUtlString out;
	RPMLoot::Resolve( CFmtStr( "list:%s", args[1] ), out, UTIL_GetLocalPlayer() );
	Msg( "loot: %s\n", out.Get() );
}

CON_COMMAND_F( rpm_give, "HL2RPM: rpm_give <item id> [count] - put items of the database into the player's inventory (test)", FCVAR_CHEAT )
{
	CBasePlayer *pPlayer = UTIL_GetCommandClient();
	if ( !pPlayer || args.ArgC() < 2 )
		return;
	int n = args.ArgC() > 2 ? Max( 1, atoi( args[2] ) ) : 1;
	if ( RPMItems::IsStackable( args[1] ) || InventorySystem::IsAmmoItem( args[1] ) )
		InventorySystem::AddItemToPlayerWithBullets( pPlayer, args[1], n );
	else
		for ( int i = 0; i < n; i++ )
			InventorySystem::AddItemToPlayer( pPlayer, args[1] );
	Msg( "rpm_give: %s x%d (now %d)\n", args[1], n, InventorySystem::CountItem( pPlayer, args[1] ) );
}
