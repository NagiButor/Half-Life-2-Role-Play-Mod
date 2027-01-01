#include "cbase.h"
#include "loot_container.h"
#include "filesystem.h"
#include "loot_system.h"
#include "in_buttons.h"
#include "player.h"
#include "hl2rpm_world.h"
#include "hl2rpm_rpg.h"
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS(func_loot_container, CFuncLootContainer);
LINK_ENTITY_TO_CLASS(prop_loot_container, CPropLootContainer);

BEGIN_DATADESC(CPropLootContainer)
	DEFINE_KEYFIELD(m_strLootItems, FIELD_STRING, "loot_items"),
	DEFINE_KEYFIELD(m_strLootDisplayName, FIELD_STRING, "loot_displayname"),
	DEFINE_KEYFIELD(m_strLootSoundOpen, FIELD_STRING, "loot_sound_open"),
	DEFINE_KEYFIELD(m_strLootSoundClose, FIELD_STRING, "loot_sound_close"),
	DEFINE_KEYFIELD(m_strLockKey, FIELD_STRING, "lock_key"),
	DEFINE_KEYFIELD(m_strLootOwner, FIELD_STRING, "owner"),
	DEFINE_KEYFIELD(m_iLockLevel, FIELD_INTEGER, "lock_level"),
	DEFINE_KEYFIELD(m_flRestockHours, FIELD_FLOAT, "restock_hours"),
	DEFINE_FIELD(m_iLid, FIELD_INTEGER),
	DEFINE_THINKFUNC(LidThink),
	DEFINE_FIELD(m_bLocked, FIELD_BOOLEAN),
	DEFINE_FIELD(m_strOriginalLoot, FIELD_STRING),
	DEFINE_FIELD(m_flLastRestock, FIELD_FLOAT),
	DEFINE_INPUTFUNC(FIELD_VOID, "Lock", InputLock),
	DEFINE_INPUTFUNC(FIELD_VOID, "Unlock", InputUnlock),
	DEFINE_OUTPUT(m_OnUnlocked, "OnUnlocked"),
	DEFINE_OUTPUT(m_OnLockedUse, "OnLockedUse"),
END_DATADESC()

// Keep the physical pose on the prop. Never deserialize a client window
// or open one just because a player returned to this map.
static int s_LastLidWindow = 0;
static const char *const s_LidThink = "RPMContainerLid";
extern ConVar sv_loot_debug;

bool CPropLootContainer::UsesLid()
{
	return LookupSequence("loot_open") >= 0 && LookupSequence("loot_close") >= 0;
}

bool CPropLootContainer::WithinReach(CBasePlayer *player) const
{
	if (!player || !player->IsAlive() || player->IsObserver())
		return false;
	Vector point;
	CollisionProp()->CalcNearestPoint(player->EyePosition(), &point);
	if (point.DistToSqr(player->EyePosition()) > Square(100.0f))
		return false;
	trace_t tr;
	UTIL_TraceLine(player->EyePosition(), point, MASK_SOLID, player, COLLISION_GROUP_NONE, &tr);
	return tr.fraction >= 0.999f || tr.m_pEnt == this ||
		(tr.m_pEnt && tr.m_pEnt->GetOwnerEntity() == this);
}

bool CPropLootContainer::CanTransfer(CBasePlayer *player)
{
	if (m_bLocked)
		return false;
	if (!UsesLid())
		return true;
	return m_iLid == LID_RAISED && m_iWindow > 0 && player == m_hReader.Get() && WithinReach(player);
}

void CPropLootContainer::ShowContents(CBasePlayer *player)
{
	m_iLid = LID_RAISED;
	m_hReader = player;
	if (s_LastLidWindow == INT_MAX)
		s_LastLidWindow = 0;
	m_iWindow = ++s_LastLidWindow;
	if (sv_loot_debug.GetBool())
		Msg("[lid] %s open id=%d cycle=%.3f\n", GetDebugName(), m_iWindow, GetCycle());
	OpenLootForPlayer(player, this);
	SetContextThink(&CPropLootContainer::LidThink, gpGlobals->curtime + .12f, s_LidThink);
}

void CPropLootContainer::ReleaseWindow()
{
	if (m_iWindow && m_hReader.Get())
		ReleaseLootWindow(m_hReader.Get(), this, m_iWindow);
	m_iWindow = 0;
	m_hReader = NULL;
}

void CPropLootContainer::ShutLid()
{
	ReleaseWindow();
	// Let the opening gesture reach its stop before reversing. Starting
	// a full close in the middle of the upward stroke would snap the lid.
	if (m_iLid != LID_RAISED)
		return;
	m_iLid = LID_CLOSING;
	PropSetAnim("loot_close");
	SetContextThink(&CPropLootContainer::LidThink, gpGlobals->curtime + .05f, s_LidThink);
	if (sv_loot_debug.GetBool())
		Msg("[lid] %s closing\n", GetDebugName());
}

void CPropLootContainer::CloseWindow(CBasePlayer *player, int id)
{
	if (id > 0 && id == m_iWindow && m_hReader.Get() == player)
		ShutLid();
}

void CPropLootContainer::LidThink()
{
	CBasePlayer *reader = m_hReader.Get();
	if (m_iLid == LID_RAISED)
	{
		if (!m_iWindow) // restored open, waiting for a fresh Use
			return;
		if (!CanTransfer(reader) || !IsCurrentLootTarget(reader, this))
		{
			ShutLid();
			return;
		}
		SetNextThink(gpGlobals->curtime + .12f, s_LidThink);
		return;
	}
	if (m_iLid == LID_SHUT)
		return;
	if (m_iLid == LID_OPENING && (m_bLocked || !WithinReach(reader)))
		m_hReader = NULL;
	if (GetCycle() < .999f && !IsSequenceFinished())
	{
		SetNextThink(gpGlobals->curtime + .05f, s_LidThink);
		return;
	}
	if (m_iLid == LID_CLOSING)
	{
		m_iLid = LID_SHUT;
		if (sv_loot_debug.GetBool())
			Msg("[lid] %s shut cycle=%.3f\n", GetDebugName(), GetCycle());
		return;
	}
	m_iLid = LID_RAISED;
	if (m_hReader.Get())
		ShowContents(m_hReader.Get());
	else
		ShutLid();
}

void CPropLootContainer::OnRestore()
{
	BaseClass::OnRestore();
	m_iWindow = 0;
	m_hReader = NULL;
	UpdateSupplies();
	if (!UsesLid())
		return;
	// Never replay sounds, trigger a second restock or seize the mouse.
	// Settle an interrupted movement at the matching end of its stroke.
	m_iLid = (m_iLid == LID_RAISED || m_iLid == LID_OPENING) ? LID_RAISED : LID_SHUT;
	PropSetAnim(m_iLid == LID_RAISED ? "loot_open" : "loot_close");
	SetCycle(1.f);
	SetPlaybackRate(0.f);
	SetContextThink(NULL, TICK_NEVER_THINK, s_LidThink);
	if (sv_loot_debug.GetBool())
		Msg("[lid] %s restored %s\n", GetDebugName(), m_iLid == LID_RAISED ? "open" : "shut");
}

void CPropLootContainer::UpdateOnRemove()
{
	ReleaseWindow();
	BaseClass::UpdateOnRemove();
}

void CPropLootContainer::UpgradeShell(const char *oldModel, const char *newModel)
{
	// A named, permanent world placement can replace its own obsolete
	// rigid shell. Do not call Spawn() or touch loot, lock, owner or timers.
	if (!oldModel[0] || !newModel[0] || Q_stricmp(STRING(GetModelName()), oldModel) ||
		!Q_stricmp(oldModel, newModel) || UsesLid() || !filesystem->FileExists(newModel, "GAME"))
		return;
	if (PrecacheModel(newModel) <= 0)
		return;
	VPhysicsDestroyObject();
	SetModel(newModel);
	ResetSequence(0);
	SetCycle(0.f);
	CreateVPhysics();
	UpdateSupplies();
	if (sv_loot_debug.GetBool())
		Msg("[lid] %s upgraded %s -> %s\n", GetDebugName(), oldModel, newModel);
}

void CPropLootContainer::InputLock(inputdata_t &inputdata)
{
	m_bLocked = true;
	ShutLid();
}

void CPropLootContainer::InputUnlock(inputdata_t &inputdata)
{
	m_bLocked = false;
}

void CPropLootContainer::Precache(void)
{
	BaseClass::Precache();
	if (m_strLootSoundOpen != NULL_STRING)
		PrecacheScriptSound(STRING(m_strLootSoundOpen));
	if (m_strLootSoundClose != NULL_STRING)
		PrecacheScriptSound(STRING(m_strLootSoundClose));
}

void CPropLootContainer::Spawn(void)
{
	Precache();
	// solid by its collision model unless the mapper said otherwise
	if (GetSolid() == SOLID_NONE)
		SetSolid(SOLID_VPHYSICS);
	BaseClass::Spawn();
	m_bLocked = m_strLockKey != NULL_STRING || m_iLockLevel > 0;
	m_strOriginalLoot = m_strLootItems;
	m_flLastRestock = -1.0f;
	UpdateSupplies();
	m_iLid = LID_SHUT;
	m_iWindow = 0;
	m_hReader = NULL;
}

void CPropLootContainer::SetLootItems(const char *items)
{
	m_strLootItems = (items && items[0]) ? AllocPooledString(items) : NULL_STRING;
	UpdateSupplies();
}

// a container of the Creation Kit layer: its name in the game's language
const char *CPropLootContainer::GetLootDisplayName() const
{
	const char *psz = RPMWorld::GetRefString(const_cast<CPropLootContainer *>(this), "loot_displayname");
	if (psz && psz[0])
		return psz;
	return STRING(m_strLootDisplayName);
}

void CPropLootContainer::Use(CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value)
{
	CBasePlayer *pPlayer = ToBasePlayer(pActivator);
	if (!pPlayer || !pPlayer->IsAlive())
		return;
	const bool lid = UsesLid();
	if (lid && (IsLidBusy() || !WithinReach(pPlayer)))
		return;
	if (m_bLocked)
	{
		if (!RPMLock::TryOpen(this, pPlayer, STRING(m_strLockKey), m_iLockLevel))
		{
			m_OnLockedUse.FireOutput(pActivator, this);
			return;
		}
		m_bLocked = false;
		m_OnUnlocked.FireOutput(pActivator, this);
	}
	// restock: back to the original contents (lists rolled again) after the given game hours
	if (m_flRestockHours > 0.0f)
	{
		float now = (float)RPMState::GameHours();
		if (m_flLastRestock < 0.0f)
			m_flLastRestock = now;
		else if (now - m_flLastRestock >= m_flRestockHours)
		{
			SetLootItems(STRING(m_strOriginalLoot));
			m_flLastRestock = now;
		}
	}
	if (lid)
	{
		if (m_iLid == LID_RAISED)
		{
			ShowContents(pPlayer);
			return;
		}
		m_hReader = pPlayer;
		m_iLid = LID_OPENING;
		PropSetAnim("loot_open");
		SetContextThink(&CPropLootContainer::LidThink, gpGlobals->curtime + .05f, s_LidThink);
		if (sv_loot_debug.GetBool())
			Msg("[lid] %s opening\n", GetDebugName());
		return;
	}
	EmitSound("HL2Player.Use");
	OpenLootForPlayer(pPlayer, this);
}


BEGIN_DATADESC(CFuncLootContainer)
	DEFINE_KEYFIELD(m_strLootOwner, FIELD_STRING, "owner"),
	DEFINE_KEYFIELD(m_strLootItems, FIELD_STRING, "loot_items"),
	DEFINE_KEYFIELD(m_strLootDisplayName, FIELD_STRING, "loot_displayname"),
	DEFINE_KEYFIELD(m_strLootSoundOpen, FIELD_STRING, "loot_sound_open"),
	DEFINE_KEYFIELD(m_strLootSoundClose, FIELD_STRING, "loot_sound_close"),
END_DATADESC()

void CFuncLootContainer::Spawn(void)
{
	BaseClass::Spawn();
	InitTrigger();
	Precache();
	for (int i = 0; i <= MAX_PLAYERS; ++i)
		m_flNextUseAllowed[i] = 0.0f;
}

void CFuncLootContainer::Precache(void)
{
	BaseClass::Precache();
	const char *openSnd = GetLootSoundOpen();
	const char *closeSnd = GetLootSoundClose();
	if (openSnd && openSnd[0])
		PrecacheScriptSound(openSnd);
	if (closeSnd && closeSnd[0])
		PrecacheScriptSound(closeSnd);
}

const char *CFuncLootContainer::GetLootItems() const
{
	return STRING(m_strLootItems);
}

void CFuncLootContainer::SetLootItems(const char *items)
{
	if (!items || !items[0])
	{
		m_strLootItems = NULL_STRING;
		return;
	}
	m_strLootItems = AllocPooledString(items);
}

const char *CFuncLootContainer::GetLootDisplayName() const
{
	return STRING(m_strLootDisplayName);
}

const char *CFuncLootContainer::GetLootSoundOpen() const
{
	return STRING(m_strLootSoundOpen);
}

const char *CFuncLootContainer::GetLootSoundClose() const
{
	return STRING(m_strLootSoundClose);
}
