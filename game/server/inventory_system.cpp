#include "cbase.h"
#include "hl2rpm_char.h"
#include "inventory_system.h"
#include "player.h"
#include "util.h"
#include "ammodef.h"
#include "items.h"
#include "baseviewmodel.h"
#include "recipientfilter.h"
#include "inventory_netmessages.h"
#include "usermessages.h"
#include "hl2_player.h"
#include "filesystem.h"
#include "KeyValues.h"
#include "isaverestore.h"
#include "hl2rpm_items.h"
#include "hl2rpm_weapons.h"
#include "hl2rpm_save_system.h"

extern ConVar quest_reward_debug;
CBaseEntity *RPMItem_SpawnInWorld( CBasePlayer *player, const char *id, int count );
bool RPMItem_FindDropPoint( CBasePlayer *player, CBaseEntity *pickup, Vector &pos );
static const char *GetModelForAmmoItem(const char *classname);
bool RPMItem_Use( CBasePlayer *pPlayer, const char *id, int slot );

// Wrapper entity for dropped inventory ammo: stores an explicit bullet count
// and model so pickups always grant the stored amount instead of the
// class-default amount.
class CInventoryDroppedAmmo : public CBaseAnimating
{
public:
    DECLARE_CLASS( CInventoryDroppedAmmo, CBaseAnimating );
    DECLARE_DATADESC();

    void Spawn( void )
    {
        Precache();
        SetModel( GetModelForAmmoItem( m_szClassname ) );
        BaseClass::Spawn();
        SetCollisionGroup( COLLISION_GROUP_WEAPON );
        SetMoveType( MOVETYPE_VPHYSICS );
        SetSolid( SOLID_VPHYSICS );
        if ( !VPhysicsInitNormal( SOLID_VPHYSICS, 0, false ) )
        {
            SetMoveType( MOVETYPE_FLYGRAVITY );
            SetSolid( SOLID_BBOX );
        }
    }

    int ObjectCaps( void ) { return (BaseClass::ObjectCaps() | FCAP_IMPULSE_USE); }

    void Precache( void )
    {
        const char *model = GetModelForAmmoItem( m_szClassname );
        if ( *model )
            PrecacheModel( model );
    }

    void Touch( CBaseEntity *pOther )
    {
        // Prevent automatic pickup on touch; pickups should occur via +use (E).
        // This avoids the engine auto-granting default amounts and breaking
        // the inventory-authoritative stored counts.
        return;
    }

    void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
    {
        CBasePlayer *player = ToBasePlayer( pActivator );
        if ( !player || !player->IsAlive() || IsMarkedForDeletion() ||
            m_iBullets <= 0 || !InventorySystem::IsAmmoItem( m_szClassname ) )
            return;

        const int count = m_iBullets;
        m_iBullets = 0;
        InventorySystem::AddItemToPlayerWithBullets( player, m_szClassname, count );
        InventorySystem::NotifyPlayerPickup( player, m_szClassname, count );
        UTIL_Remove( this );
    }

    int m_iBullets = 0;
    int m_iAmmoIndex = -1;
    char m_szClassname[64] = {};
};

LINK_ENTITY_TO_CLASS( item_inventory_dropped_ammo, CInventoryDroppedAmmo );

BEGIN_DATADESC( CInventoryDroppedAmmo )
    DEFINE_FIELD( m_iBullets, FIELD_INTEGER ),
    DEFINE_FIELD( m_iAmmoIndex, FIELD_INTEGER ),
    DEFINE_AUTO_ARRAY( m_szClassname, FIELD_CHARACTER ),
    // model is not persisted via datadesc here
END_DATADESC()

// Helper: choose a model string for an ammo classname so wrapper looks correct
static const char *GetModelForAmmoItem(const char *classname)
{
    const char *ammo = InventorySystem::GetAmmoTypeForItem(classname);
    if (!ammo) return "";
    if (!Q_stricmp(ammo, "SMG1"))
        return "models/items/boxmrounds.mdl";
    if (!Q_stricmp(ammo, "Pistol"))
        return "models/items/boxsrounds.mdl";
    if (!Q_stricmp(ammo, "AR2"))
        return "models/items/combine_rifle_cartridge01.mdl";
    if (!Q_stricmp(classname, "item_ammo_357") )
        return "models/items/357ammo.mdl";
    if (!Q_stricmp(classname, "item_ammo_357_large") )
        return "models/items/357ammobox.mdl";
    if (!Q_stricmp(classname, "item_ammo_crossbow"))
        return "models/items/crossbowrounds.mdl";
    if (!Q_stricmp(classname, "item_box_buckshot"))
        return "models/items/boxbuckshot.mdl";
    if (!Q_stricmp(classname, "item_rpg_round") || !Q_stricmp(classname, "item_ml_grenade"))
        return "models/weapons/w_missile_closed.mdl";
    if (!Q_stricmp(ammo, "SMG1_Grenade"))
        return "models/items/ar2_grenade.mdl";
    if (!Q_stricmp(ammo, "AR2AltFire"))
        return "models/items/combine_rifle_ammo01.mdl";
    return "";
}

// Server toggle: enable pickup into inventory via +use instead of default pickup
ConVar sv_inventory_enable("sv_inventory_enable", "1", FCVAR_NOTIFY, "Enable picking up weapons/items into inventory via +use");

ConVar sv_inventory_move_clip_to_inventory("sv_inventory_move_clip_to_inventory", "1", FCVAR_NONE, "Unload dropped magazines into the backpack. When off, rounds stay in the gun.");

ConVar sv_inventory_weight_enable("sv_inventory_weight_enable", "1", FCVAR_NOTIFY, "Enable inventory weight/encumbrance system");
ConVar sv_inventory_weight_max("sv_inventory_weight_max", "40.0", FCVAR_NOTIFY, "Max carry weight (kg)");
ConVar sv_inventory_weight_over_speed("sv_inventory_weight_over_speed", "60.0", FCVAR_NOTIFY, "Max speed when overencumbered");
ConVar sv_inventory_weight_over_toast("sv_inventory_weight_over_toast", "1", FCVAR_NONE, "Show toast when becoming overencumbered");
ConVar sv_inventory_weight_over_toast_sound("sv_inventory_weight_over_toast_sound", "friends/message.wav", FCVAR_NONE, "Toast sound when becoming overencumbered");
ConVar sv_inventory_weight_file("sv_inventory_weight_file", "scripts/inventory_weights.txt", FCVAR_NONE, "KeyValues weight table file (GAME path)");
ConVar sv_inventory_weight_default_item("sv_inventory_weight_default_item", "1.0", FCVAR_NONE, "Default kg per item_* entry");
ConVar sv_inventory_weight_default_weapon("sv_inventory_weight_default_weapon", "3.0", FCVAR_NONE, "Default kg per weapon_* entry");
ConVar sv_inventory_weight_default_other("sv_inventory_weight_default_other", "0.5", FCVAR_NONE, "Default kg per unknown classname entry");
ConVar sv_inventory_weight_default_bullet("sv_inventory_weight_default_bullet", "0.01", FCVAR_NONE, "Default kg per bullet for ammo items");
ConVar sv_inventory_weight_include_equipped_weapons("sv_inventory_weight_include_equipped_weapons", "1", FCVAR_NONE, "Include currently owned weapons in weight calculation");
ConVar sv_inventory_weight_include_equipped_suit("sv_inventory_weight_include_equipped_suit", "1", FCVAR_NONE, "Include equipped suit in weight calculation");

namespace InventorySystem
{


    static CUtlString EscapeForQuotedArg(const char *s);

    struct PlayerInv
    {
        int entIndex;
        CUtlVector<InvItem> items;
    };

    static CUtlVector<PlayerInv> g_PlayerInventories;

    struct EquippedSuitEntry
    {
        int entIndex;
        string_t suitClass;
    };
    static CUtlVector<EquippedSuitEntry> g_EquippedSuitByPlayer;

    static CUtlDict<float, int> g_WeightKgByClass;
    static bool g_bWeightTableLoaded = false;
    static void LoadInventoryWeightTable()
    {
        g_WeightKgByClass.RemoveAll();
        g_bWeightTableLoaded = true;

        KeyValues *pKV = new KeyValues("InventoryWeights");
        if (!pKV->LoadFromFile(filesystem, sv_inventory_weight_file.GetString(), "GAME"))
        {
            pKV->deleteThis();
            return;
        }

        for (KeyValues *pKey = pKV->GetFirstTrueSubKey(); pKey; pKey = pKey->GetNextTrueSubKey())
        {
            const float kg = pKey->GetFloat("kg", 0.0f);
            if (kg <= 0.0f)
                continue;
            g_WeightKgByClass.Insert(pKey->GetName(), kg);
        }

        pKV->deleteThis();
    }

    // Only pre-existing partial ammo packs need a side table. New packs save
    // their count on the entity, just as weapons already save both magazines.
    struct LegacyPack
    {
        EHANDLE entity;
        int bullets;
    };
    static CUtlVector<LegacyPack> g_LegacyPacks;

    void ClearDroppedAmmoState()
    {
        g_LegacyPacks.RemoveAll();
    }

    void SaveDroppedAmmoState(ISave *pSave)
    {
        for (int i = g_LegacyPacks.Count() - 1; i >= 0; --i)
        {
            CBaseEntity *ent = g_LegacyPacks[i].entity.Get();
            if (!ent || ent->IsMarkedForDeletion())
                g_LegacyPacks.FastRemove(i);
        }
        int count = g_LegacyPacks.Count();
        pSave->WriteInt(&count);
        for (int i = 0; i < count; ++i)
        {
            // Keep the original RPMDroppedAmmo layout for old saves.
            CBaseEntity *ent = g_LegacyPacks[i].entity.Get();
            bool isWeapon = false;
            int zero = 0, none = -1;
            pSave->WriteEntityPtr(&ent);
            pSave->WriteInt(&g_LegacyPacks[i].bullets);
            pSave->WriteBool(&isWeapon);
            pSave->WriteInt(&zero);
            pSave->WriteInt(&zero);
            pSave->WriteInt(&none);
            pSave->WriteInt(&zero);
        }
    }

    void RestoreDroppedAmmoState(IRestore *pRestore)
    {
        ClearDroppedAmmoState();
        int count = 0;
        pRestore->ReadInt(&count);
        if (count <= 0 || count > 4096)
            return;
        for (int i = 0; i < count; ++i)
        {
            CBaseEntity *ent = NULL;
            bool isWeapon = false;
            int bullets = 0, primary = 0, secondary = 0, oldAmmo = -1, oldReserve = 0;
            pRestore->ReadEntityPtr(&ent);
            pRestore->ReadInt(&bullets);
            pRestore->ReadBool(&isWeapon);
            pRestore->ReadInt(&primary);
            pRestore->ReadInt(&secondary);
            pRestore->ReadInt(&oldAmmo);
            pRestore->ReadInt(&oldReserve);
            if (!ent || ent->IsMarkedForDeletion())
                continue;
            if (!isWeapon && bullets > 0 && IsAmmoItem(ent->GetClassname()))
            {
                LegacyPack &pack = g_LegacyPacks[g_LegacyPacks.AddToTail()];
                pack.entity = ent;
                pack.bullets = bullets;
                continue;
            }

            // Old builds kept a second copy of an unloaded clip on the gun.
            // Those saves have no unload bit. Apply their server policy once
            // on import. Never copy back a previous owner's reserve.
            CBaseCombatWeapon *gun = dynamic_cast<CBaseCombatWeapon *>(ent);
            if (isWeapon && gun && !gun->GetOwner() && oldAmmo == gun->GetPrimaryAmmoType() &&
                sv_inventory_move_clip_to_inventory.GetBool() && AmmoItemForIndex(oldAmmo))
            {
                if (gun->UsesClipsForAmmo1() && primary > 0)
                    gun->m_iClip1 = 0;
                if (gun->UsesClipsForAmmo2() && secondary > 0)
                    gun->m_iClip2 = 0;
            }
        }
    }
    // Forward-declare helper used below
    static PlayerInv *FindOrCreateInventory(CBasePlayer *pPlayer);

    // Ammo item mapping structure
    struct AmmoItemInfo
    {
        const char *classname;
        const char *ammoType;
        int bulletsPerPickup;
    };

    // Table mapping item class names to ammo types and bullet counts
    static const AmmoItemInfo g_AmmoItemTable[] = {
        // Pistol ammo
        {"item_ammo_pistol", "Pistol", SIZE_AMMO_PISTOL},
        {"item_box_srounds", "Pistol", SIZE_AMMO_PISTOL},
        {"item_ammo_pistol_large", "Pistol", SIZE_AMMO_PISTOL_LARGE},
        {"item_large_box_srounds", "Pistol", SIZE_AMMO_PISTOL_LARGE},
        // SMG ammo
        {"item_ammo_smg1", "SMG1", SIZE_AMMO_SMG1},
        {"item_box_mrounds", "SMG1", SIZE_AMMO_SMG1},
        {"item_ammo_smg1_large", "SMG1", SIZE_AMMO_SMG1_LARGE},
        {"item_large_box_mrounds", "SMG1", SIZE_AMMO_SMG1_LARGE},
        // AR2 ammo
        {"item_ammo_ar2", "AR2", SIZE_AMMO_AR2},
        {"item_box_lrounds", "AR2", SIZE_AMMO_AR2},
        {"item_ammo_ar2_large", "AR2", SIZE_AMMO_AR2_LARGE},
        {"item_large_box_lrounds", "AR2", SIZE_AMMO_AR2_LARGE},
        // 357 ammo
        {"item_ammo_357", "357", SIZE_AMMO_357},
        {"item_ammo_357_large", "357", SIZE_AMMO_357_LARGE},
        // Crossbow ammo
        {"item_ammo_crossbow", "XBowBolt", SIZE_AMMO_CROSSBOW},
        // Buckshot (shotgun) ammo
        {"item_box_buckshot", "Buckshot", SIZE_AMMO_BUCKSHOT},
        // RPG ammo
        {"item_rpg_round", "RPG_Round", SIZE_AMMO_RPG_ROUND},
        {"item_ml_grenade", "RPG_Round", SIZE_AMMO_RPG_ROUND},
        // SMG grenade
        {"item_ammo_smg1_grenade", "SMG1_Grenade", SIZE_AMMO_SMG1_GRENADE},
        {"item_ar2_grenade", "SMG1_Grenade", SIZE_AMMO_SMG1_GRENADE},
        // AR2 alt fire
        {"item_ammo_ar2_altfire", "AR2AltFire", SIZE_AMMO_AR2_ALTFIRE},
        // Terminator
        {NULL, NULL, 0}
    };

    bool IsAmmoItem(const char *classname)
    {
        if (!classname) return false;
        for (int i = 0; g_AmmoItemTable[i].classname != NULL; ++i)
        {
            if (!Q_stricmp(classname, g_AmmoItemTable[i].classname))
                return true;
        }
        return false;
    }

    const char *GetAmmoTypeForItem(const char *classname)
    {
        if (!classname) return NULL;
        for (int i = 0; g_AmmoItemTable[i].classname != NULL; ++i)
        {
            if (!Q_stricmp(classname, g_AmmoItemTable[i].classname))
                return g_AmmoItemTable[i].ammoType;
        }
        return NULL;
    }

    int GetBulletsPerAmmoItem(const char *classname)
    {
        if (!classname) return 0;
        for (int i = 0; g_AmmoItemTable[i].classname != NULL; ++i)
        {
            if (!Q_stricmp(classname, g_AmmoItemTable[i].classname))
                return g_AmmoItemTable[i].bulletsPerPickup;
        }
        return 0;
    }

    int GetInventoryAmmoCount(CBasePlayer *pPlayer, const char *ammoTypeName)
    {
        if (!pPlayer || !ammoTypeName) return 0;
        int idx = pPlayer->entindex();
        int totalBullets = 0;

        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex != idx) continue;
            for (int j = 0; j < g_PlayerInventories[i].items.Count(); ++j)
            {
                const char *itemClass = g_PlayerInventories[i].items[j].classname.Get();
                const char *itemAmmoType = GetAmmoTypeForItem(itemClass);
                if (itemAmmoType && !Q_stricmp(itemAmmoType, ammoTypeName))
                {
                    totalBullets += g_PlayerInventories[i].items[j].bullets;
                }
            }
            break;
        }
        return totalBullets;
    }

    int ConsumeInventoryAmmo(CBasePlayer *pPlayer, const char *ammoTypeName, int amount)
    {
        if (!pPlayer || !ammoTypeName || amount <= 0) return 0;
        int idx = pPlayer->entindex();
        int consumed = 0;

        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex != idx) continue;

            // Process items in reverse order so we can safely remove/modify
            for (int j = g_PlayerInventories[i].items.Count() - 1; j >= 0 && consumed < amount; --j)
            {
                const char *itemClass = g_PlayerInventories[i].items[j].classname.Get();
                const char *itemAmmoType = GetAmmoTypeForItem(itemClass);
                if (itemAmmoType && !Q_stricmp(itemAmmoType, ammoTypeName))
                {
                    int &bulletsInItem = g_PlayerInventories[i].items[j].bullets;
                    int need = amount - consumed;
                    if (bulletsInItem <= need)
                    {
                        DevMsg("Inventory: consuming %d bullets from pack '%s' (had %d) -> removing pack\n", bulletsInItem, itemClass, bulletsInItem);
                        consumed += bulletsInItem;
                        // remove this empty pack
                        g_PlayerInventories[i].items.Remove(j);
                    }
                    else
                    {
                        DevMsg("Inventory: consuming %d bullets from pack '%s' (had %d) -> remaining %d\n", need, itemClass, bulletsInItem, bulletsInItem - need);
                        bulletsInItem -= need;
                        consumed += need;
                        break;
                    }
                }
            }
            break;
        }
        DevMsg("Inventory: total consumed %d bullets of type %s for player %d\n", consumed, ammoTypeName ? ammoTypeName : "(null)", idx);
        return consumed;
    }

    void SyncPlayerAmmoWithInventory(CBasePlayer *pPlayer)
    {
        if (!pPlayer) return;
        
        // Get ammo counts for each ammo type from inventory
        static const char *ammoTypes[] = {
            "Pistol", "SMG1", "AR2", "357", "XBowBolt", 
            "Buckshot", "RPG_Round", "SMG1_Grenade", "AR2AltFire", NULL
        };

        for (int i = 0; ammoTypes[i] != NULL; ++i)
        {
                int invCount = GetInventoryAmmoCount(pPlayer, ammoTypes[i]);
            int ammoIndex = GetAmmoDef()->Index(ammoTypes[i]);
            if (ammoIndex >= 0)
            {
                // Set player's ammo reserve to match inventory bullets
                pPlayer->SetAmmoCount(invCount, ammoIndex);
            }
        }
    }

    // Add a weapon entry into the player's inventory with explicit clip/reserve state
    void AddWeaponToPlayer(CBasePlayer *pPlayer, const char *itemName, int clip1, int clip2, int reserveAmmoIndex, int reserveAmmoCount)
    {
        if (!pPlayer || !itemName || !itemName[0]) return;
        PlayerInv *inv = FindOrCreateInventory(pPlayer);
        if (!inv) return;
        InvItem it;
        it.classname = itemName;
        it.bullets = 0;
        it.isWeapon = true;
        it.weaponClip1 = clip1;
        it.weaponClip2 = clip2;
        it.reserveAmmoIndex = reserveAmmoIndex;
        it.reserveAmmoCount = reserveAmmoCount;
        inv->items.AddToTail(it);
    }

    static PlayerInv *FindOrCreateInventory(CBasePlayer *pPlayer)
    {
        if (!pPlayer) return NULL;
        int pidx = pPlayer->entindex();
        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex == pidx)
                return &g_PlayerInventories[i];
        }
        // Add a default element and initialize in-place to avoid copying
        int newIndex = g_PlayerInventories.AddToTail();
        g_PlayerInventories[newIndex].entIndex = pidx;
        return &g_PlayerInventories[newIndex];
    }

    void SetEquippedSuitClass(CBasePlayer *pPlayer, const char *suitClassname)
    {
        if (!pPlayer)
            return;

        const int idx = pPlayer->entindex();
        for (int i = 0; i < g_EquippedSuitByPlayer.Count(); ++i)
        {
            if (g_EquippedSuitByPlayer[i].entIndex == idx)
            {
                g_EquippedSuitByPlayer[i].suitClass = suitClassname && suitClassname[0] ? AllocPooledString(suitClassname) : NULL_STRING;
                return;
            }
        }

        int newIndex = g_EquippedSuitByPlayer.AddToTail();
        g_EquippedSuitByPlayer[newIndex].entIndex = idx;
        g_EquippedSuitByPlayer[newIndex].suitClass = suitClassname && suitClassname[0] ? AllocPooledString(suitClassname) : NULL_STRING;
    }

    const char *GetEquippedSuitClass(CBasePlayer *pPlayer)
    {
        if (!pPlayer)
            return "";

        const int idx = pPlayer->entindex();
        for (int i = 0; i < g_EquippedSuitByPlayer.Count(); ++i)
        {
            if (g_EquippedSuitByPlayer[i].entIndex == idx)
            {
                return g_EquippedSuitByPlayer[i].suitClass != NULL_STRING ? STRING(g_EquippedSuitByPlayer[i].suitClass) : "";
            }
        }

        return "";
    }

    void ClearEquippedSuitClass(CBasePlayer *pPlayer)
    {
        SetEquippedSuitClass(pPlayer, NULL);
    }

    static float GetClassUnitWeightKg(const char *classname, bool bAmmoUnit)
    {
        if (!classname || !classname[0])
            return 0.0f;

        // HL2RPM: the item database (Creation Kit) decides, then the old weight table
        const RPMItemDef_t *pDef = RPMItems::Find(classname);
        if (pDef && pDef->weight >= 0.0f)
            return pDef->weight;
        if (!pDef && RPMItems::IsBuiltin(classname))
            return 0.0f;    // the built-in currency weighs nothing (a project without an item database)

        if (!g_bWeightTableLoaded)
            LoadInventoryWeightTable();

        int found = g_WeightKgByClass.Find(classname);
        if (found != g_WeightKgByClass.InvalidIndex())
            return g_WeightKgByClass[found];

        if (bAmmoUnit)
            return sv_inventory_weight_default_bullet.GetFloat();

        if (!Q_strnicmp(classname, "weapon_", 7))
            return sv_inventory_weight_default_weapon.GetFloat();
        if (!Q_strnicmp(classname, "item_", 5))
            return sv_inventory_weight_default_item.GetFloat();
        return sv_inventory_weight_default_other.GetFloat();
    }

    const char *GetLooseAmmo(CBaseEntity *entity, int &count)
    {
        if (!entity || entity->IsMarkedForDeletion())
            return NULL;
        CInventoryDroppedAmmo *pack = dynamic_cast<CInventoryDroppedAmmo *>(entity);
        if (pack && pack->m_iBullets > 0)
        {
            count = pack->m_iBullets;
            return pack->m_szClassname;
        }

        const char *name = entity->GetClassname();
        if (!IsAmmoItem(name))
            return NULL;
        count = GetBulletsPerAmmoItem(name);
        for (int i = 0; i < g_LegacyPacks.Count(); ++i)
            if (g_LegacyPacks[i].entity.Get() == entity)
                count = g_LegacyPacks[i].bullets;
        return name;
    }

    float GetPickupWeightKg(const char *classname, int count)
    {
        return GetClassUnitWeightKg(classname, IsAmmoItem(classname)) * Max(1, count);
    }

    float GetPlayerInventoryWeight(CBasePlayer *pPlayer)
    {
        if (!pPlayer)
            return 0.0f;

        float total = 0.0f;
        PlayerInv *inv = FindOrCreateInventory(pPlayer);
        if (inv)
        {
            for (int i = 0; i < inv->items.Count(); ++i)
            {
                const InvItem &it = inv->items[i];
                const char *cls = it.classname.Get();
                if (IsAmmoItem(cls))
                {
                    const int bullets = Max(0, it.bullets);
                    total += GetClassUnitWeightKg(cls, true) * (float)bullets;
                }
                else if (RPMItems::IsStackable(cls))
                {
                    total += GetClassUnitWeightKg(cls, false) * (float)Max(1, it.bullets);
                }
                else
                {
                    total += GetClassUnitWeightKg(cls, false);
                }
            }
        }

        if (sv_inventory_weight_include_equipped_weapons.GetBool())
        {
            for (int i = 0; i < pPlayer->WeaponCount(); ++i)
            {
                CBaseCombatWeapon *pWeap = pPlayer->GetWeapon(i);
                if (!pWeap)
                    continue;
                total += GetClassUnitWeightKg(pWeap->GetClassname(), false);
            }
        }

        if (sv_inventory_weight_include_equipped_suit.GetBool() && pPlayer->IsSuitEquipped())
        {
            const char *suitClass = GetEquippedSuitClass(pPlayer);
            if (!suitClass || !suitClass[0])
                suitClass = "item_suit";
            total += GetClassUnitWeightKg(suitClass, false);
        }

        return total;
    }

    float GetPlayerMaxCarryWeight(CBasePlayer *pPlayer)
    {
        // HL2RPM: the carry weight of the character (Strength, perks; hl2rpm_char.cpp);
        // sv_inventory_weight_max set to something else than its default overrides it
        if (Q_strcmp(sv_inventory_weight_max.GetString(), sv_inventory_weight_max.GetDefault()))
            return sv_inventory_weight_max.GetFloat();
        return RPMChar::CarryWeight();
    }

    bool IsPlayerOverencumbered(CBasePlayer *pPlayer)
    {
        if (!sv_inventory_weight_enable.GetBool())
            return false;
        const float maxW = GetPlayerMaxCarryWeight(pPlayer);
        if (maxW <= 0.0f)
            return false;
        return GetPlayerInventoryWeight(pPlayer) > maxW;
    }

    struct OverencumberedEntry
    {
        int entIndex;
        bool over;
    };
    static CUtlVector<OverencumberedEntry> g_OverencumberedState;

    bool UpdateOverencumberedState(CBasePlayer *pPlayer, bool bOverencumbered)
    {
        if (!pPlayer)
            return false;

        bool bPrev = false;
        const int idx = pPlayer->entindex();
        for (int i = 0; i < g_OverencumberedState.Count(); ++i)
        {
            if (g_OverencumberedState[i].entIndex != idx)
                continue;
            bPrev = g_OverencumberedState[i].over;
            g_OverencumberedState[i].over = bOverencumbered;
            goto done_update;
        }
        {
            int newIndex = g_OverencumberedState.AddToTail();
            g_OverencumberedState[newIndex].entIndex = idx;
            g_OverencumberedState[newIndex].over = bOverencumbered;
        }
    done_update:

        if (bOverencumbered && !bPrev && sv_inventory_weight_over_toast.GetBool())
        {
            CUtlString msg = EscapeForQuotedArg("You are overencumbered");
            engine->ClientCommand(pPlayer->edict(), UTIL_VarArgs("ui_toast \"inventory\" \"%s\" \"%s\"\n", msg.Get(), sv_inventory_weight_over_toast_sound.GetString()));
        }
        return bPrev;
    }

    void AddItemToPlayer(CBasePlayer *pPlayer, const char *itemName)
    {
        if (!pPlayer || !itemName || !itemName[0]) return;
        if (quest_reward_debug.GetBool())
            DevMsg("Inventory: AddItemToPlayer player=%d item='%s'\n", pPlayer->entindex(), itemName);
        PlayerInv *inv = FindOrCreateInventory(pPlayer);
        if (!inv) return;
        if (RPMItems::IsStackable(itemName))
        {
            AddItemToPlayerWithBullets(pPlayer, itemName, 1);
            return;
        }
        InvItem it;
        it.classname = itemName;
        if (IsAmmoItem(itemName))
            it.bullets = GetBulletsPerAmmoItem(itemName);
        else
            it.bullets = 0;
        it.isWeapon = false;
        it.weaponClip1 = 0;
        it.weaponClip2 = 0;
        it.reserveAmmoIndex = -1;
        it.reserveAmmoCount = 0;
        inv->items.AddToTail(it);
        
        // If an ammo item was added, sync player's ammo counts
        if (IsAmmoItem(itemName))
        {
            SyncPlayerAmmoWithInventory(pPlayer);
        }
    }

    void DebugDumpPlayerInventory(CBasePlayer *pPlayer)
    {
        if (!pPlayer) return;
        int idx = pPlayer->entindex();
        DevMsg("Inventory: DebugDump for player %s (ent=%d):\n", pPlayer->GetPlayerName(), idx);
        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex != idx) continue;
            for (int j = 0; j < g_PlayerInventories[i].items.Count(); ++j)
            {
                DevMsg("  - %s : %d bullets\n", g_PlayerInventories[i].items[j].classname.Get(), g_PlayerInventories[i].items[j].bullets);
            }
            return;
        }
        DevMsg("  (no inventory entries)\n");
    }

    // Add an item with an explicit bullets count (used when picking up dropped packs)
    void AddItemToPlayerWithBullets(CBasePlayer *pPlayer, const char *itemName, int bullets)
    {
        if (!pPlayer || !itemName || !itemName[0]) return;
        if (quest_reward_debug.GetBool())
            DevMsg("Inventory: AddItemToPlayerWithBullets player=%d item='%s' bullets=%d\n", pPlayer->entindex(), itemName, bullets);
        PlayerInv *inv = FindOrCreateInventory(pPlayer);
        if (!inv) return;
        // If an existing ammo entry of the same classname exists, stack bullets
        // (and the count of a stackable item of the database: money)
        if (IsAmmoItem(itemName) || RPMItems::IsStackable(itemName))
        {
            for (int i = 0; i < inv->items.Count(); ++i)
            {
                if (!Q_stricmp(inv->items[i].classname.Get(), itemName))
                {
                    inv->items[i].bullets += bullets;
                    DevMsg("Inventory: stacked %d bullets into existing '%s' for player %d (new total=%d)\n", bullets, itemName, pPlayer->entindex(), inv->items[i].bullets);
                    // Sync player's ammo display
                    SyncPlayerAmmoWithInventory(pPlayer);
                    return;
                }
            }
        }

        // No existing entry found (or not an ammo item) - create a new entry
        InvItem it;
        it.classname = itemName;
        if (IsAmmoItem(itemName) || RPMItems::IsStackable(itemName))
            it.bullets = bullets;
        else
            it.bullets = 0;
        it.isWeapon = false;
        it.weaponClip1 = 0;
        it.weaponClip2 = 0;
        it.reserveAmmoIndex = -1;
        it.reserveAmmoCount = 0;
        inv->items.AddToTail(it);
        DevMsg("Inventory: AddItemToPlayerWithBullets added '%s' with %d bullets for player %d\n", itemName, it.bullets, pPlayer->entindex());
        if (IsAmmoItem(itemName))
        {
            SyncPlayerAmmoWithInventory(pPlayer);
        }
    }

    int CountItem(CBasePlayer *pPlayer, const char *itemName)
    {
        if (!pPlayer || !itemName || !itemName[0]) return 0;
        PlayerInv *inv = FindOrCreateInventory(pPlayer);
        if (!inv) return 0;
        const bool stack = IsAmmoItem(itemName) || RPMItems::IsStackable(itemName);
        int n = 0;
        for (int i = 0; i < inv->items.Count(); ++i)
            if (!Q_stricmp(inv->items[i].classname.Get(), itemName))
                n += stack ? Max(0, inv->items[i].bullets) : 1;
        return n;
    }

    int TakeItems(CBasePlayer *pPlayer, const char *itemName, int count, int slot)
    {
        if (!pPlayer || !itemName || !itemName[0] || count <= 0) return 0;
        PlayerInv *inv = FindOrCreateInventory(pPlayer);
        if (!inv) return 0;
        const bool stack = IsAmmoItem(itemName) || RPMItems::IsStackable(itemName);
        int taken = 0;
        if (slot >= 0 && !inv->items.IsValidIndex(slot))
            return 0;
        const int last = slot >= 0 ? slot : inv->items.Count() - 1;
        for (int i = last; i >= Max(slot, 0) && taken < count; --i)
        {
            if (Q_stricmp(inv->items[i].classname.Get(), itemName))
                continue;
            if (stack && inv->items[i].bullets > count - taken)
            {
                inv->items[i].bullets -= count - taken;
                taken = count;
                break;
            }
            taken += stack ? Max(0, inv->items[i].bullets) : 1;
            inv->items.Remove(i);
        }
        if (IsAmmoItem(itemName))
            SyncPlayerAmmoWithInventory(pPlayer);
        return taken;
    }

    int RemoveItemFromPlayer(CBasePlayer *pPlayer, const char *itemName)
    {
        if (!pPlayer || !itemName || !itemName[0]) return -1;
        bool wasAmmo = IsAmmoItem(itemName);
        int idx = pPlayer->entindex();
        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex != idx) continue;
                // Iterate in reverse so we remove the most-recently added matching pack
                for (int j = g_PlayerInventories[i].items.Count() - 1; j >= 0; --j)
                {
                    if (!Q_stricmp(g_PlayerInventories[i].items[j].classname.Get(), itemName))
                    {
                        int bullets = g_PlayerInventories[i].items[j].bullets;
                        DevMsg("Inventory: RemoveItemFromPlayer removing '%s' with %d bullets for player %d\n", itemName, bullets, idx);
                        g_PlayerInventories[i].items.Remove(j);
                        // If ammo was removed, sync player's ammo counts
                        if (wasAmmo)
                        {
                            SyncPlayerAmmoWithInventory(pPlayer);
                        }
                        // Return remaining bullets stored in removed item (or 0 for non-ammo)
                        return bullets;
                    }
                }
        }
        return -1;
    }

    // Sorted menus send the original inventory slot, optionally with the
    // displayed quantity and magazine. Reject a stale row without touching
    // another item. Older scripts with only a classname still select the last.
    static int CommandSlot(PlayerInv *inv, const CCommand &args)
    {
        const char *item = args.Arg(1);
        if (args.ArgC() < 3)
        {
            for (int i = inv->items.Count() - 1; i >= 0; --i)
                if (!Q_stricmp(inv->items[i].classname.Get(), item))
                    return i;
            return -1;
        }
        const int slot = atoi(args.Arg(2));
        if (!inv->items.IsValidIndex(slot))
            return -1;
        const InvItem &entry = inv->items[slot];
        if (Q_stricmp(entry.classname.Get(), item))
            return -1;
        if (args.ArgC() >= 4 && (IsAmmoItem(item) || RPMItems::IsStackable(item)) &&
            entry.bullets != atoi(args.Arg(3)))
            return -1;
        if (args.ArgC() >= 5 && entry.weaponClip1 != atoi(args.Arg(4)))
            return -1;
        return slot;
    }

    // Helper to escape for quoted arg (small duplicate of dialog helper)
    static CUtlString EscapeForQuotedArg(const char *s)
    {
        CUtlString out;
        if (!s) return out;
        for (const char *p = s; *p; ++p)
        {
            if (*p == '\\' || *p == '"')
            {
                out.Append("\\");
            }
            char tmp[2] = { *p, '\0' };
            out.Append(tmp);
        }
        return out;
    }

    void SendInventoryToPlayer(CBasePlayer *pPlayer)
    {
        if (!pPlayer)
            return;

        CUtlVector<CUtlString> items;
        GetInventoryItemStringsForPlayer(pPlayer, items);
        if (quest_reward_debug.GetBool())
            DevMsg("Inventory: SendInventoryToPlayer player=%d itemStrings=%d\n", pPlayer->entindex(), items.Count());

        CSingleUserRecipientFilter user(pPlayer);
        user.MakeReliable();

        UserMessageBegin(user, "Inventory_Update");
        WRITE_BYTE(kInventoryUpdate_InventoryBegin);
        MessageEnd();

        for (int i = 0; i < items.Count(); ++i)
        {
            UserMessageBegin(user, "Inventory_Update");
            WRITE_BYTE(kInventoryUpdate_InventoryAdd);
            WRITE_STRING(items[i].Get());
            MessageEnd();
        }

        UserMessageBegin(user, "Inventory_Update");
        WRITE_BYTE(kInventoryUpdate_InventoryEnd);
        MessageEnd();

        UserMessageBegin(user, "Inventory_Update");
        WRITE_BYTE(kInventoryUpdate_InventoryWeight);
        WRITE_FLOAT(GetPlayerInventoryWeight(pPlayer));
        WRITE_FLOAT(GetPlayerMaxCarryWeight(pPlayer));
        WRITE_BYTE(IsPlayerOverencumbered(pPlayer) ? 1 : 0);
        MessageEnd();
    }

    void GetInventoryItemStringsForPlayer(CBasePlayer *pPlayer, CUtlVector<CUtlString> &outItems)
    {
        outItems.RemoveAll();
        if (!pPlayer)
            return;
        int idx = pPlayer->entindex();
        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex != idx)
                continue;
            for (int j = 0; j < g_PlayerInventories[i].items.Count(); ++j)
            {
                const InvItem &it = g_PlayerInventories[i].items[j];
                char buf[256];
                if (it.isWeapon)
                {
                    Q_snprintf(buf, sizeof(buf), "%s:%d:%d:%d:%d:%d",
                        it.classname.Get(),
                        it.bullets,
                        it.weaponClip1,
                        it.weaponClip2,
                        it.reserveAmmoIndex,
                        it.reserveAmmoCount);
                }
                else
                {
                    Q_snprintf(buf, sizeof(buf), "%s:%d", it.classname.Get(), it.bullets);
                }
                outItems.AddToTail(CUtlString(buf));
            }
            break;
        }
    }

    CUtlString GetInventoryPayloadForPlayer(CBasePlayer *pPlayer)
    {
        CUtlString payload;
        if (!pPlayer) return payload;
        int idx = pPlayer->entindex();
        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex != idx) continue;
            for (int j = 0; j < g_PlayerInventories[i].items.Count(); ++j)
            {
                if (payload.Get()[0]) payload.Append(";");
                payload.Append(g_PlayerInventories[i].items[j].classname.Get());
                char numbuf[128];
                Q_snprintf(numbuf, sizeof(numbuf), ":%d", g_PlayerInventories[i].items[j].bullets);
                payload.Append(numbuf);
                if (g_PlayerInventories[i].items[j].isWeapon)
                {
                    Q_snprintf(numbuf, sizeof(numbuf), ":%d:%d:%d:%d",
                              g_PlayerInventories[i].items[j].weaponClip1,
                              g_PlayerInventories[i].items[j].weaponClip2,
                              g_PlayerInventories[i].items[j].reserveAmmoIndex,
                              g_PlayerInventories[i].items[j].reserveAmmoCount);
                    payload.Append(numbuf);
                }
            }
            break;
        }
        return payload;
    }

    int ConsumeDroppedAmmoForEntity(CBaseEntity *entity)
    {
        for (int i = 0; i < g_LegacyPacks.Count(); ++i)
        {
            if (g_LegacyPacks[i].entity.Get() == entity)
            {
                int bullets = g_LegacyPacks[i].bullets;
                g_LegacyPacks.FastRemove(i);
                return bullets;
            }
        }
        return 0;
    }

    // Each ammo type's first table entry is the normal-sized pack.
    const char *AmmoItemForIndex(int index)
    {
        if (index < 0)
            return NULL;
        const Ammo_t *ammo = GetAmmoDef()->GetAmmoOfIndex(index);
        if (!ammo || !ammo->pName)
            return NULL;
        for (int i = 0; g_AmmoItemTable[i].classname; ++i)
            if (!Q_stricmp(ammo->pName, g_AmmoItemTable[i].ammoType))
                return g_AmmoItemTable[i].classname;
        return NULL;
    }

    static bool StoreRounds(CBasePlayer *player, int index, int bullets)
    {
        const char *pack = AmmoItemForIndex(index);
        if (!pack || bullets <= 0)
            return false;
        AddItemToPlayerWithBullets(player, pack, bullets);
        return true;
    }

    void UnloadDroppedWeapon(CBasePlayer *player, CBaseCombatWeapon *weapon)
    {
        if (!player || !weapon || !sv_inventory_move_clip_to_inventory.GetBool())
            return;

        if (weapon->UsesClipsForAmmo1() &&
            StoreRounds(player, weapon->GetPrimaryAmmoType(), weapon->Clip1()))
            weapon->m_iClip1 = 0;
        if (weapon->UsesClipsForAmmo2() &&
            StoreRounds(player, weapon->GetSecondaryAmmoType(), weapon->Clip2()))
            weapon->m_iClip2 = 0;
    }

    static int TakeMagazine(CBasePlayer *player, int index, int count, int capacity)
    {
        if (capacity <= 0 || count <= 0)
            return 0;
        // NPC loot and stock map weapons can carry more rounds than fit.
        if (count > capacity && StoreRounds(player, index, count - capacity))
            return capacity;
        return count;
    }

    void TakeWorldWeapon(CBasePlayer *player, CBaseCombatWeapon *weapon)
    {
        const int primary = weapon->GetPrimaryAmmoType();
        const int clip1 = TakeMagazine(player, primary, weapon->Clip1(), weapon->GetMaxClip1());
        const int clip2 = TakeMagazine(player, weapon->GetSecondaryAmmoType(), weapon->Clip2(), weapon->GetMaxClip2());
        int reserve = -1, rounds = 0;
        if (!weapon->UsesClipsForAmmo1() && primary >= 0)
        {
            reserve = primary;
            rounds = Max(0, weapon->GetPrimaryAmmoCount());
            if (AmmoItemForIndex(primary))
            {
                StoreRounds(player, primary, rounds);
                rounds = player->GetAmmoCount(primary);
            }
        }
        AddWeaponToPlayer(player, weapon->GetClassname(), clip1, clip2, reserve, rounds);
    }

    const char *GetFriendlyItemName(const char *classname)
    {
        return classname && classname[0] ? RPMItems::Name(classname) : "(unknown)";
    }

    void NotifyPlayerPickup(CBasePlayer *pPlayer, const char *itemName)
    {
        NotifyPlayerPickup(pPlayer, itemName, 1);
    }

    void NotifyPlayerPickup(CBasePlayer *pPlayer, const char *itemName, int count)
    {
        if (!pPlayer || !itemName) 
        {
            DevMsg("Inventory: NotifyPlayerPickup - invalid player or item\n");
            return;
        }

        if (count < 1) count = 1;
        
        DevMsg("Inventory: NotifyPlayerPickup called for player %s, item %s\n", pPlayer->GetPlayerName(), itemName);
        
        // Get friendly display name for the item
        const char *friendlyName = GetFriendlyItemName(itemName);
        if (!friendlyName || !friendlyName[0])
            friendlyName = itemName;
        
        DevMsg("Inventory: sending pickup notification '%s'\n", friendlyName);

        CUtlString msg = EscapeForQuotedArg(UTIL_VarArgs("PICKUP|%s|%d", friendlyName, count));
        engine->ClientCommand(pPlayer->edict(), UTIL_VarArgs("ui_toast \"pickup\" \"%s\" \"\"", msg.Get()));
    }

    void NotifyPlayerReward(CBasePlayer *pPlayer, const char *itemName, int count)
    {
        if (!pPlayer || !itemName) 
        {
            DevMsg("Inventory: NotifyPlayerReward - invalid player or item\n");
            return;
        }

        if (count < 1) count = 1;

        const char *friendlyName = GetFriendlyItemName(itemName);
        if (!friendlyName || !friendlyName[0])
            friendlyName = itemName;

        CUtlString msg = EscapeForQuotedArg(UTIL_VarArgs("REWARD|%s|%d", friendlyName, count));
        engine->ClientCommand(pPlayer->edict(), UTIL_VarArgs("ui_toast \"reward\" \"%s\" \"\"", msg.Get()));
    }


    // -----------------------------------------------------------------------
    // HL2RPM: the inventory is part of the save game; it survives changelevels
    // and is cleared by a new game (it used to live forever in this process and
    // was lost on quit)
    // -----------------------------------------------------------------------
    void PrintInventory(CBasePlayer *pPlayer)
    {
        const int idx = pPlayer->entindex();
        const char *pszSuit = GetEquippedSuitClass(pPlayer);
        Msg("[inventory] player %d, suit '%s', weight %.1f kg\n", idx, pszSuit ? pszSuit : "", GetPlayerInventoryWeight(pPlayer));
        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex != idx)
                continue;
            for (int j = 0; j < g_PlayerInventories[i].items.Count(); ++j)
            {
                const InvItem &it = g_PlayerInventories[i].items[j];
                Msg("[inventory]   %s  bullets %d  weapon %d  clip %d/%d\n", it.classname.Get(), it.bullets, it.isWeapon ? 1 : 0, it.weaponClip1, it.weaponClip2);
            }
        }
    }

    void ClearInventoryState()
    {
        g_PlayerInventories.RemoveAll();
        g_EquippedSuitByPlayer.RemoveAll();
    }

    static const int INVENTORY_SAVE_VERSION = 1;

    void SaveInventoryState(ISave *pSave)
    {
        int nVersion = INVENTORY_SAVE_VERSION;
        pSave->WriteInt(&nVersion);
        int nInv = g_PlayerInventories.Count();
        pSave->WriteInt(&nInv);
        for (int i = 0; i < nInv; ++i)
        {
            PlayerInv &inv = g_PlayerInventories[i];
            pSave->WriteInt(&inv.entIndex);
            int nItems = inv.items.Count();
            pSave->WriteInt(&nItems);
            for (int j = 0; j < nItems; ++j)
            {
                InvItem &it = inv.items[j];
                pSave->WriteString(it.classname.Get() ? it.classname.Get() : "");
                pSave->WriteInt(&it.bullets);
                int iWeapon = it.isWeapon ? 1 : 0;
                pSave->WriteInt(&iWeapon);
                pSave->WriteInt(&it.weaponClip1);
                pSave->WriteInt(&it.weaponClip2);
                pSave->WriteInt(&it.reserveAmmoIndex);
                pSave->WriteInt(&it.reserveAmmoCount);
            }
        }
        int nSuits = g_EquippedSuitByPlayer.Count();
        pSave->WriteInt(&nSuits);
        for (int i = 0; i < nSuits; ++i)
        {
            pSave->WriteInt(&g_EquippedSuitByPlayer[i].entIndex);
            pSave->WriteString(g_EquippedSuitByPlayer[i].suitClass != NULL_STRING ? STRING(g_EquippedSuitByPlayer[i].suitClass) : "");
        }
    }

    void RestoreInventoryState(IRestore *pRestore)
    {
        ClearInventoryState();
        if (pRestore->ReadInt() != INVENTORY_SAVE_VERSION)
            return;
        const int nInv = pRestore->ReadInt();
        for (int i = 0; i < nInv; ++i)
        {
            int idx = g_PlayerInventories.AddToTail();
            PlayerInv &inv = g_PlayerInventories[idx];
            inv.entIndex = pRestore->ReadInt();
            const int nItems = pRestore->ReadInt();
            for (int j = 0; j < nItems; ++j)
            {
                char szClass[256];
                pRestore->ReadString(szClass, sizeof(szClass), 0);
                int k = inv.items.AddToTail();
                InvItem &it = inv.items[k];
                it.classname = szClass;
                it.bullets = pRestore->ReadInt();
                it.isWeapon = pRestore->ReadInt() != 0;
                it.weaponClip1 = pRestore->ReadInt();
                it.weaponClip2 = pRestore->ReadInt();
                it.reserveAmmoIndex = pRestore->ReadInt();
                it.reserveAmmoCount = pRestore->ReadInt();
            }
        }
        const int nSuits = pRestore->ReadInt();
        for (int i = 0; i < nSuits; ++i)
        {
            int k = g_EquippedSuitByPlayer.AddToTail();
            g_EquippedSuitByPlayer[k].entIndex = pRestore->ReadInt();
            char szSuit[256];
            pRestore->ReadString(szSuit, sizeof(szSuit), 0);
            g_EquippedSuitByPlayer[k].suitClass = szSuit[0] ? AllocPooledString(szSuit) : NULL_STRING;
        }
    }

}

// Server-side command handlers
static void CC_Inventory_Request(const CCommand &args)
{
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer) return;
    InventorySystem::SendInventoryToPlayer(pPlayer);
}
static ConCommand inventory_request_cc("inventory_request", CC_Inventory_Request, "Request inventory (client->server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

static void CC_Inventory_UIOpen(const CCommand &args)
{
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer) return;
    const bool bOpen = (args.ArgC() >= 2) ? (atoi(args.Arg(1)) != 0) : false;
    pPlayer->SetInventoryUIOpen(bOpen);
}
static ConCommand inventory_ui_open_cc("inventory_ui_open", CC_Inventory_UIOpen, "Set inventory UI open state (client->server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

static void CC_Inventory_Use(const CCommand &args)
{
    if (args.ArgC() < 2) return;
    const char *item = args.Arg(1);
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer || !pPlayer->IsAlive()) return;
    const int slot = InventorySystem::CommandSlot(InventorySystem::FindOrCreateInventory(pPlayer), args);
    if (slot < 0 || RPMItem_Use(pPlayer, item, slot))
    {
        InventorySystem::SendInventoryToPlayer(pPlayer);
        return;
    }

    // AMMO ITEMS CANNOT BE USED - they can only be picked up and dropped
    // Ammo is automatically synced with weapon ammo counts
    if (InventorySystem::IsAmmoItem(item))
    {
        DevMsg("Inventory: cannot use ammo item %s - ammo is automatically synced with weapons\n", item);
        // Just refresh the inventory panel, don't consume the item
        InventorySystem::SendInventoryToPlayer(pPlayer);
        return;
    }
    
    DevMsg("Inventory: player %s used item %s\n", pPlayer->GetPlayerName(), item);
    const bool entryIsWeapon = !Q_strnicmp(item, "weapon_", 7);
    InventorySystem::InvItem poppedItem;
    if (!InventorySystem::PopInventoryEntryAtIndex(pPlayer, slot, poppedItem))
    {
        InventorySystem::SendInventoryToPlayer(pPlayer);
        return;
    }

    // HL2RPM: one weapon at a time - the one in the hands goes back into the inventory. What the player
    // carries in ammo doesn't change: a weapon comes with its magazine, not with its default ammo.
    int ammoBefore[MAX_AMMO_SLOTS];
    if (entryIsWeapon)
    {
        RPMWeapons::StowAll(pPlayer, NULL);
        for (int i = 0; i < MAX_AMMO_SLOTS; ++i)
            ammoBefore[i] = pPlayer->GetAmmoCount(i);
    }

    // Prefer giving the item/weapon directly to the player so it is added to
    // their loadout immediately. `GiveNamedItem` handles weapons and many
    // items correctly. For generic items that return a world entity, parent
    // it to the player so it follows them (and becomes usable/touchable).
    CBaseEntity *pGiven = pPlayer->GiveNamedItem(item);
    if (pGiven)
    {
        DevMsg("inventory_use: GiveNamedItem returned ent %d (classname=%s)\n", pGiven->entindex(), pGiven->GetClassname() ? pGiven->GetClassname() : "(null)");
        if (pGiven->IsBaseCombatWeapon())
        {
            // Weapon was created/given to the player. Ensure it's equipped.
            CBaseCombatWeapon *pWeap = dynamic_cast<CBaseCombatWeapon*>(pGiven);
            if (pWeap)
            {
                // (GiveNamedItem has normally equipped it by its touch: a second Weapon_Equip took a second slot)
                if (pWeap->GetOwner() != pPlayer)
                    pPlayer->Weapon_Equip(pWeap);
                // GiveNamedItem may add default ammunition. Only the stored
                // magazine belongs to a clip-fed weapon. Reserve is shared.
                if (entryIsWeapon)
                {
                    if (pWeap->UsesClipsForAmmo1())
                        pWeap->m_iClip1 = poppedItem.weaponClip1;
                    if (pWeap->UsesClipsForAmmo2())
                        pWeap->m_iClip2 = poppedItem.weaponClip2;
                    const int primary = pWeap->GetPrimaryAmmoType();
                    for (int i = 0; i < MAX_AMMO_SLOTS; ++i)
                        pPlayer->SetAmmoCount(ammoBefore[i], i);
                    // The rocket stack belongs to the player even if the
                    // launcher was a bare quest reward. A frag entry, on
                    // the other hand, represents the grenades themselves.
                    if (!pWeap->UsesClipsForAmmo1() && primary >= 0 && !InventorySystem::AmmoItemForIndex(primary))
                    {
                        const int count = poppedItem.reserveAmmoIndex == primary
                            ? poppedItem.reserveAmmoCount : pWeap->GetDefaultClip1();
                        pPlayer->SetAmmoCount(Max(0, count), primary);
                    }
                }
                else
                {
                    // Ensure player's ammo reserve matches inventory (so reload uses inventory)
                    InventorySystem::SyncPlayerAmmoWithInventory(pPlayer);
                    // If weapon uses clips, keep the clip empty so reserve shows in inventory
                    if (pWeap->UsesClipsForAmmo1())
                    {
                        pWeap->m_iClip1 = 0;
                    }
                    if (pWeap->UsesClipsForAmmo2())
                    {
                        pWeap->m_iClip2 = 0;
                    }
                }
                // Ensure viewmodel is created and visible immediately after equip
                pPlayer->CreateViewModel();
                CBaseViewModel *vm = pPlayer->GetViewModel();
                if (vm)
                {
                    vm->RemoveEffects( EF_NODRAW );
                }
            }
        }
        else
        {
            // Non-weapon: for world "item_" entities (health, battery, etc.)
            // spawn them in front of the player and leave their touch enabled
            // so the player immediately picks them up and receives the effect.
            if (Q_strnicmp(item, "item_", 5) == 0)
            {
                Vector forward;
                AngleVectors(pPlayer->EyeAngles(), &forward);
                Vector spawnPos = pPlayer->EyePosition() + forward * 48.0f;
                QAngle ang = pPlayer->GetAbsAngles();
                pGiven->SetAbsOrigin(spawnPos);
                pGiven->SetAbsVelocity(pPlayer->GetAbsVelocity());
                pGiven->SetAbsAngles(ang);
                pGiven->AddSpawnFlags(SF_ITEM_ALWAYS_TOUCHABLE);
                // leave touch enabled so MyTouch() will trigger
            }
            else
            {
                // Fallback: parent to player but disable its touch so it won't be
                // automatically picked up by touching; inventory commands control pickup.
                pGiven->SetParent(pPlayer);
                pGiven->SetTouch(NULL);
                pGiven->SetUse(NULL);
            }
        }
    }
    else if (entryIsWeapon)
    {
        // A missing/failed weapon entity must not consume the stored gun.
        InventorySystem::FindOrCreateInventory(pPlayer)->items.AddToTail(poppedItem);
    }
    else
    {
        // Fallback: create a world entity and parent it to the player so it
        // behaves like other inventory items if GiveNamedItem failed.
        DevMsg("inventory_use: GiveNamedItem failed for %s, falling back to spawn\n", item);
        Vector forward;
        AngleVectors(pPlayer->EyeAngles(), &forward);
        Vector spawnPos = pPlayer->EyePosition() + forward * 48.0f;
        QAngle ang = pPlayer->GetAbsAngles();

        CBaseEntity *pEnt = CBaseEntity::Create(item, spawnPos, ang);
        if (pEnt)
        {
            pEnt->SetAbsVelocity(pPlayer->GetAbsVelocity());
            // If this is an item_ entity, place it in front of the player
            // and leave touch enabled so it will immediately apply (use).
            if (Q_strnicmp(item, "item_", 5) == 0)
            {
                pEnt->SetAbsOrigin(spawnPos);
                pEnt->AddSpawnFlags(SF_ITEM_ALWAYS_TOUCHABLE);
                // leave touch enabled
            }
            else
            {
                pEnt->SetParent(pPlayer);
                pEnt->SetTouch(NULL);
                pEnt->SetUse(NULL);
            }
        }
    }

    // Update client view
    InventorySystem::SendInventoryToPlayer(pPlayer);
}
static ConCommand inventory_use_cc("inventory_use", CC_Inventory_Use, "Use inventory item (server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

// Place the actual item before committing the inventory change. In particular,
// never equip a second gun just to discard it: doing so can grant default
// ammo, replace the active weapon or merge it with a gun of the same class.
static CBaseEntity *SpawnInventoryDrop(CBasePlayer *player, const InventorySystem::InvItem &entry)
{
    const char *id = entry.classname.Get();
    if (RPMItems::IsGeneric(id))
        return RPMItem_SpawnInWorld(player, id, Max(1, entry.bullets));

    const bool ammo = InventorySystem::IsAmmoItem(id);
    if (ammo && (entry.bullets <= 0 || !*GetModelForAmmoItem(id)))
        return NULL;
    CBaseEntity *object = CreateEntityByName(ammo ? "item_inventory_dropped_ammo" : id);
    if (!object)
        return NULL;
    if (ammo)
    {
        CInventoryDroppedAmmo *pack = static_cast<CInventoryDroppedAmmo *>(object);
        pack->m_iBullets = entry.bullets;
        pack->m_iAmmoIndex = GetAmmoDef()->Index(InventorySystem::GetAmmoTypeForItem(id));
        Q_strncpy(pack->m_szClassname, id, sizeof(pack->m_szClassname));
    }
    object->AddSpawnFlags(SF_NORESPAWN);
    object->SetAbsOrigin(player->EyePosition());
    object->SetAbsAngles(QAngle(0, player->EyeAngles().y, 0));
    if (DispatchSpawn(object) < 0)
        return NULL;

    object->SetTouch(NULL);
    CBaseCombatWeapon *gun = dynamic_cast<CBaseCombatWeapon *>(object);
    Vector pos;
    if ((!gun && !ammo && !dynamic_cast<CItem *>(object)) ||
        !RPMItem_FindDropPoint(player, object, pos))
    {
        UTIL_Remove(object);
        return NULL;
    }
    if (gun)
    {
        if (gun->UsesClipsForAmmo1())
            gun->m_iClip1 = entry.weaponClip1;
        else if (InventorySystem::AmmoItemForIndex(gun->GetPrimaryAmmoType()))
            gun->SetPrimaryAmmoCount(0);
        else if (entry.reserveAmmoIndex >= 0 && entry.reserveAmmoIndex == gun->GetPrimaryAmmoType())
            gun->SetPrimaryAmmoCount(entry.reserveAmmoCount);
        if (gun->UsesClipsForAmmo2())
            gun->m_iClip2 = entry.weaponClip2;
        gun->SetRemoveable(false);
    }
    object->Teleport(&pos, NULL, &vec3_origin);
    return object;
}

static void CC_Inventory_Drop(const CCommand &args)
{
    if (args.ArgC() < 2) return;
    const char *item = args.Arg(1);
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer || !pPlayer->IsAlive()) return;

    // Quest items stay with the player.
    const RPMItemDef_t *pRpmDef = RPMItems::Find(item);
    if (pRpmDef && pRpmDef->quest)
    {
        bool ru = !Q_stricmp(RPMItems::Language(), "russian");
        CUtlString msg = InventorySystem::EscapeForQuotedArg(ru ? "Это нужно для задания" : "You need this for a quest");
        engine->ClientCommand(pPlayer->edict(), UTIL_VarArgs("ui_toast \"inventory\" \"%s\" \"\"\n", msg.Get()));
        return;
    }

    InventorySystem::PlayerInv *inv = InventorySystem::FindOrCreateInventory(pPlayer);
    const bool equipped = args.ArgC() >= 3 && !Q_stricmp(args.Arg(2), "equipped");
    CBaseCombatWeapon *held = equipped ? RPMWeapons::Equipped(pPlayer) : NULL;
    const int slot = equipped ? -1 : InventorySystem::CommandSlot(inv, args);
    InventorySystem::InvItem entry;
    if (equipped)
    {
        if (!RPMWeapons::Describe(pPlayer, held, entry) || Q_stricmp(item, entry.classname.Get()))
        {
            InventorySystem::SendInventoryToPlayer(pPlayer);
            return;
        }
    }
    else if (slot >= 0)
        entry = inv->items[slot];
    else
    {
        InventorySystem::SendInventoryToPlayer(pPlayer);
        return;
    }

    CBaseEntity *object = SpawnInventoryDrop(pPlayer, entry);
    if (!object)
    {
        const bool ru = !Q_stricmp(RPMItems::Language(), "russian");
        engine->ClientCommand(pPlayer->edict(), "ui_toast \"inventory\" \"%s\" \"\"\n",
            ru ? "Нет места для предмета" : "No room to put this down");
        InventorySystem::SendInventoryToPlayer(pPlayer);
        return;
    }
    if (held)
        RPMWeapons::Detach(pPlayer, held);
    else
        inv->items.Remove(slot);
    if (InventorySystem::IsAmmoItem(item))
        InventorySystem::SyncPlayerAmmoWithInventory(pPlayer);
    if (object->IsBaseCombatWeapon())
        InventorySystem::UnloadDroppedWeapon(pPlayer, static_cast<CBaseCombatWeapon *>(object));

    const int droppedBullets = entry.bullets;
    {
        const char *friendlyName = InventorySystem::GetFriendlyItemName(item);
        if (!friendlyName || !friendlyName[0])
            friendlyName = item;
        const bool ru = !Q_stricmp(RPMItems::Language(), "russian");
        const char *single = ru ? "Выброшено %s" : "Dropped %s";
        const char *stack = ru ? "Выброшено %s (x%d)" : "Dropped %s (x%d)";
        CUtlString msg = InventorySystem::EscapeForQuotedArg(
            droppedBullets > 1 ? UTIL_VarArgs(stack, friendlyName, droppedBullets)
                                        : UTIL_VarArgs(single, friendlyName));
        engine->ClientCommand(pPlayer->edict(), UTIL_VarArgs("ui_toast \"inventory\" \"%s\" \"friends/message.wav\"", msg.Get()));
    }

    InventorySystem::SendInventoryToPlayer(pPlayer);
}
static ConCommand inventory_drop_cc("inventory_drop", CC_Inventory_Drop, "Drop inventory item into world (server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

// Keep the legacy command, using the same target and transfer as +use.
static void CC_Inventory_Pickup(const CCommand &args)
{
    CBasePlayer *player = UTIL_GetCommandClient();
    if (!player || !player->IsAlive() || !sv_inventory_enable.GetBool() || args.ArgC() < 2)
        return;
    CBaseEntity *ent = player->FindUseEntity();
    if (!ent || ent->entindex() != atoi(args.Arg(1)) || ent->IsMarkedForDeletion() ||
        ent->GetOwnerEntity() || ent->IsEffectActive(EF_NODRAW))
        return;
    if (!ent->IsBaseCombatWeapon() && !dynamic_cast<CItem *>(ent) &&
        !FClassnameIs(ent, "item_inventory_dropped_ammo") && !FClassnameIs(ent, "item_rpm"))
        return;
    ent->Use(player, player, USE_TOGGLE, 0);
    InventorySystem::SendInventoryToPlayer(player);
}
static ConCommand inventory_pickup_cc("inventory_pickup", CC_Inventory_Pickup, "Pick up world entity into inventory (server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

// Stack two matching ammo entries together (client requests stack via drag)
static void CC_Inventory_Stack(const CCommand &args)
{
    if (args.ArgC() < 2) return;
    const char *item = args.Arg(1);
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer) return;

    // Only handle ammo-like items
    if (!InventorySystem::IsAmmoItem(item))
    {
        DevMsg("Inventory: stack request for non-ammo '%s' ignored\n", item);
        return;
    }

    // A drag may refer to stale indices after an inventory refresh. Validate
    // both ends before removing anything (including the item at the source).
    InventorySystem::PlayerInv *inv = InventorySystem::FindOrCreateInventory(pPlayer);
    int src = -1, dst = -1;
    if (args.ArgC() >= 4)
    {
        src = atoi(args.Arg(2));
        dst = atoi(args.Arg(3));
    }
    else
    {
        for (int i = inv->items.Count() - 1; i >= 0; --i)
        {
            if (Q_stricmp(inv->items[i].classname.Get(), item)) continue;
            if (src < 0) src = i;
            else { dst = i; break; }
        }
    }
    if (src != dst && inv->items.IsValidIndex(src) && inv->items.IsValidIndex(dst) &&
        !Q_stricmp(inv->items[src].classname.Get(), item) &&
        !Q_stricmp(inv->items[dst].classname.Get(), item))
    {
        inv->items[dst].bullets += inv->items[src].bullets;
        inv->items.Remove(src);
        InventorySystem::SyncPlayerAmmoWithInventory(pPlayer);
    }
    InventorySystem::SendInventoryToPlayer(pPlayer);
}

    // Remove inventory entry at a specific slot index (server-side ordering must match serialization order)
    bool InventorySystem::PopInventoryEntryAtIndex(CBasePlayer *pPlayer, int slotIndex, InvItem &outItem)
    {
        if (!pPlayer) return false;
        int idx = pPlayer->entindex();
        for (int i = 0; i < g_PlayerInventories.Count(); ++i)
        {
            if (g_PlayerInventories[i].entIndex != idx) continue;
            if (slotIndex < 0 || slotIndex >= g_PlayerInventories[i].items.Count()) return false;
            outItem = g_PlayerInventories[i].items[slotIndex];
            g_PlayerInventories[i].items.Remove(slotIndex);
            if (IsAmmoItem(outItem.classname.Get()))
                SyncPlayerAmmoWithInventory(pPlayer);
            return true;
        }
        return false;
    }
static ConCommand inventory_stack_cc("inventory_stack", CC_Inventory_Stack, "Stack two matching ammo inventory entries (server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

static bool IsAnyStackableNonWeapon(const InventorySystem::InvItem &it)
{
    return !it.isWeapon && InventorySystem::IsAmmoItem(it.classname.Get());
}

static int GetSortGroupForInvItem(const InventorySystem::InvItem &it)
{
    if (it.isWeapon) return 0;
    if (InventorySystem::IsAmmoItem(it.classname.Get())) return 1;
    return 2;
}

static int __cdecl InventorySortComparator(const void *a, const void *b)
{
    const InventorySystem::InvItem *ia = (const InventorySystem::InvItem*)a;
    const InventorySystem::InvItem *ib = (const InventorySystem::InvItem*)b;
    int ga = GetSortGroupForInvItem(*ia);
    int gb = GetSortGroupForInvItem(*ib);
    if (ga != gb) return ga - gb;
    return Q_stricmp(ia->classname.Get(), ib->classname.Get());
}

static void CC_Inventory_Sort(const CCommand &args)
{
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer) return;

    int idx = pPlayer->entindex();
    for (int i = 0; i < InventorySystem::g_PlayerInventories.Count(); ++i)
    {
        if (InventorySystem::g_PlayerInventories[i].entIndex != idx)
            continue;

        CUtlVector<InventorySystem::InvItem> out;
        CUtlDict<int, int> mapIndexByKey;

        for (int j = 0; j < InventorySystem::g_PlayerInventories[i].items.Count(); ++j)
        {
            const InventorySystem::InvItem &src = InventorySystem::g_PlayerInventories[i].items[j];
            if (IsAnyStackableNonWeapon(src))
            {
                CUtlString key = src.classname;
                int found = mapIndexByKey.Find(key.Get());
                if (found != mapIndexByKey.InvalidIndex())
                {
                    int outIndex = mapIndexByKey[found];
                    out[outIndex].bullets += src.bullets;
                    continue;
                }
                int outIndex = out.AddToTail(src);
                mapIndexByKey.Insert(key.Get(), outIndex);
                continue;
            }
            out.AddToTail(src);
        }

        if (out.Count() > 1)
            qsort(out.Base(), out.Count(), sizeof(InventorySystem::InvItem), InventorySortComparator);

        InventorySystem::g_PlayerInventories[i].items.RemoveAll();
        for (int k = 0; k < out.Count(); ++k)
            InventorySystem::g_PlayerInventories[i].items.AddToTail(out[k]);

        InventorySystem::SyncPlayerAmmoWithInventory(pPlayer);
        InventorySystem::SendInventoryToPlayer(pPlayer);
        return;
    }
}
static ConCommand inventory_sort_cc("inventory_sort", CC_Inventory_Sort, "Sort and stack inventory items (server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

static void CC_Inventory_Weight_Reload(const CCommand &args)
{
    InventorySystem::LoadInventoryWeightTable();
}
static ConCommand inventory_weight_reload_cc("inventory_weight_reload", CC_Inventory_Weight_Reload, "Reload inventory weight table (server)", FCVAR_GAMEDLL);

static void CC_Inventory_Unequip_Suit(const CCommand &args)
{
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer)
        return;

    if (!pPlayer->IsSuitEquipped())
        return;

    const char *suitClass = InventorySystem::GetEquippedSuitClass(pPlayer);
    if (!suitClass || !suitClass[0])
        suitClass = "item_suit";

    CHL2_Player *pHL2Player = dynamic_cast<CHL2_Player*>(pPlayer);
    if (pHL2Player)
    {
        pHL2Player->FlashlightTurnOff();
        pHL2Player->StopZooming();
        pHL2Player->StopSprinting();
    }

    pPlayer->RemoveSuit();

    {
        CSingleUserRecipientFilter filter(pPlayer);
        UserMessageBegin(filter, "CombineSuit");
        WRITE_BYTE(0);
        MessageEnd();
    }

    InventorySystem::ClearEquippedSuitClass(pPlayer);
    InventorySystem::AddItemToPlayer(pPlayer, suitClass);
    InventorySystem::SendInventoryToPlayer(pPlayer);
}
static ConCommand inventory_unequip_suit_cc("inventory_unequip_suit", CC_Inventory_Unequip_Suit, "Unequip current suit into inventory (server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

static void CC_Inventory_Grab(const CCommand &args)
{
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer)
        return;

    CBaseEntity *pUseEntity = pPlayer->GetUseEntity();
    if (pUseEntity && pUseEntity->ClassMatches("player_pickup"))
    {
        pPlayer->ClearUseEntity();
        return;
    }

    CBaseEntity *pTarget = pPlayer->FindUseEntity();
    if (pTarget)
    {
        if (pTarget->ClassMatches("item_*") || pTarget->ClassMatches("weapon_*") || pTarget->ClassMatches("prop_physics*"))
            pPlayer->PickupObject(pTarget);
        else if (pTarget->ClassMatches("prop_ragdoll*"))
        {
            extern ConVar physcannon_maxmass;
            if (CBasePlayer::CanPickupObject(pTarget, physcannon_maxmass.GetFloat(), 0))
                pPlayer->PickupObject(pTarget, false);
        }
        return;
    }

    Vector forward;
    pPlayer->EyeVectors(&forward);
    trace_t tr;
    const int contentsMask = MASK_SOLID | CONTENTS_DEBRIS | CONTENTS_PLAYERCLIP;
    UTIL_TraceHull(pPlayer->EyePosition(), pPlayer->EyePosition() + forward * PLAYER_USE_RADIUS,
        -Vector(16, 16, 16), Vector(16, 16, 16), contentsMask, pPlayer, COLLISION_GROUP_NONE, &tr);

    pTarget = tr.m_pEnt;
    if (!pTarget)
        return;

    if ((tr.endpos - tr.startpos).Length() > PLAYER_USE_RADIUS)
        return;

    if (!pTarget->ClassMatches("prop_physics*") && !pTarget->ClassMatches("prop_ragdoll*"))
        return;

    if (pTarget->ClassMatches("prop_physics*"))
    {
        pPlayer->PickupObject(pTarget);
        return;
    }

    extern ConVar physcannon_maxmass;
    if (!CBasePlayer::CanPickupObject(pTarget, physcannon_maxmass.GetFloat(), 0))
        return;
    pPlayer->PickupObject(pTarget, false);
}
static ConCommand inventory_grab_cc("inventory_grab", CC_Inventory_Grab, "Toggle carrying item/weapon in hands (server)", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

static void CC_Inventory_Split(const CCommand &args)
{
    if (args.ArgC() < 3) return;
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer) return;

    int slotIndex = atoi(args.Arg(1));
    int amount = atoi(args.Arg(2));
    if (amount <= 0) return;

    int idx = pPlayer->entindex();
    for (int i = 0; i < InventorySystem::g_PlayerInventories.Count(); ++i)
    {
        if (InventorySystem::g_PlayerInventories[i].entIndex != idx)
            continue;

        if (slotIndex < 0 || slotIndex >= InventorySystem::g_PlayerInventories[i].items.Count())
            return;
        InventorySystem::InvItem &src = InventorySystem::g_PlayerInventories[i].items[slotIndex];
        if (src.isWeapon || (args.ArgC() >= 4 && Q_stricmp(src.classname.Get(), args.Arg(3))) ||
            (args.ArgC() >= 5 && src.bullets != atoi(args.Arg(4))))
        {
            InventorySystem::SendInventoryToPlayer(pPlayer);
            return;
        }
        // HL2RPM: ammo and the stacks of the item database (tokens, bobby pins, rations)
        if (!InventorySystem::IsAmmoItem(src.classname.Get()) && !RPMItems::IsStackable(src.classname.Get()))
            return;

        if (src.bullets <= 1)
            return;

        if (amount >= src.bullets)
            amount = src.bullets - 1;
        if (amount <= 0)
            return;

        src.bullets -= amount;
        InventorySystem::InvItem out = src;
        out.bullets = amount;
        InventorySystem::g_PlayerInventories[i].items.InsertAfter(slotIndex, out);

        InventorySystem::SyncPlayerAmmoWithInventory(pPlayer);
        InventorySystem::SendInventoryToPlayer(pPlayer);
        return;
    }
}
static ConCommand inventory_split_cc("inventory_split", CC_Inventory_Split, "Split an ammo / item stack at slot: inventory_split <slot> <amount>", FCVAR_GAMEDLL | FCVAR_CLIENTCMD_CAN_EXECUTE);

// Server testing commands
static void CC_Inventory_Add(const CCommand &args)
{
    if (args.ArgC() < 2) { DevMsg("Usage: inventory_add <itemname>\n"); return; }
    const char *item = args.Arg(1);
    // find first player
    CBasePlayer *pPlayer = UTIL_PlayerByIndex(1);
    if (!pPlayer) { DevMsg("No player at index 1\n"); return; }
    InventorySystem::AddItemToPlayer(pPlayer, item);
    DevMsg("Added item %s to player %s\n", item, pPlayer->GetPlayerName());
}
static ConCommand inventory_add_cc("inventory_add", CC_Inventory_Add, "Add item to player 1 (server)", FCVAR_GAMEDLL);

static void CC_Inventory_Force(const CCommand &args)
{
    // Force open inventory for player 1
    CBasePlayer *pPlayer = UTIL_PlayerByIndex(1);
    if (!pPlayer) { DevMsg("No player at index 1\n"); return; }
    InventorySystem::SendInventoryToPlayer(pPlayer);
}
static ConCommand inventory_force_cc("inventory_force", CC_Inventory_Force, "Force open inventory for player 1 (server)", FCVAR_GAMEDLL);

// Scan the current map for `weapon_*` and `item_*` entities and disable their touch
// functions so they won't be automatically picked up by players walking over them.
static void Inventory_ScanMapEntities()
{
    int maxEdicts = gEntList.NumberOfEdicts();
    for (int i = 1; i <= maxEdicts; ++i)
    {
        CBaseEntity *pEnt = UTIL_EntityByIndex(i);
        if (!pEnt) continue;
        const char *classname = pEnt->GetClassname();
        if (!classname) continue;
        if (Q_strnicmp(classname, "weapon_", 7) == 0 || Q_strnicmp(classname, "item_", 5) == 0)
        {
            pEnt->SetTouch(NULL);
        }
    }
}

// Console command to run the scan manually
static void CC_Inventory_ScanMap(const CCommand &args)
{
    Inventory_ScanMapEntities();
    DevMsg("Inventory: scanned map and disabled automatic pickup for weapon_/item_ entities.\n");
}
static ConCommand inventory_scan_map_cc("inventory_scan_map", CC_Inventory_ScanMap, "Scan map and disable automatic pickup for weapon_/item_ entities (server)", FCVAR_GAMEDLL);

// Auto-run after entities are created on level init
class CInventoryMapScanner : public CAutoGameSystem
{
public:
    CInventoryMapScanner() : CAutoGameSystem("CInventoryMapScanner") {}
    virtual void LevelInitPostEntity() OVERRIDE
    {
        Inventory_ScanMapEntities();
    }
};

static CInventoryMapScanner g_InventoryMapScanner;

// ---------------------------------------------------------------------------
// HL2RPM: inventory save/restore block and new-game reset
// ---------------------------------------------------------------------------
#include "isaverestore.h"

class CInventorySaveRestoreBlockHandler : public CDefSaveRestoreBlockHandler
{
public:
    const char *GetBlockName() { return "HL2RPMInventory"; }

    void Save(ISave *pSave)
    {
        pSave->StartBlock("Inventory");
        InventorySystem::SaveInventoryState(pSave);
        pSave->EndBlock();
    }

    void PreRestore()
    {
        m_bDoLoad = false;
        if (gpGlobals->eLoadType == MapLoad_LoadGame)
            InventorySystem::ClearInventoryState();
    }

    void WriteSaveHeaders(ISave *pSave)
    {
        short nVersion = 1;
        pSave->WriteShort(&nVersion);
    }

    void ReadRestoreHeaders(IRestore *pRestore)
    {
        short nVersion;
        pRestore->ReadShort(&nVersion);
        // a changelevel restores the level's old data: the inventory in memory is newer
        m_bDoLoad = (nVersion == 1) && (gpGlobals->eLoadType == MapLoad_LoadGame);
    }

    void Restore(IRestore *pRestore, bool fCreatePlayers)
    {
        if (!m_bDoLoad)
            return;
        pRestore->StartBlock();
        InventorySystem::RestoreInventoryState(pRestore);
        pRestore->EndBlock();
    }

private:
    bool m_bDoLoad;
};

static CInventorySaveRestoreBlockHandler g_InventorySaveRestoreBlockHandler;

ISaveRestoreBlockHandler *GetInventorySaveRestoreBlockHandler()
{
    return &g_InventorySaveRestoreBlockHandler;
}

class CInventoryNewGameReset : public CAutoGameSystem
{
public:
    CInventoryNewGameReset() : CAutoGameSystem("CInventoryNewGameReset") {}
    virtual bool Init() OVERRIDE
    {
        HL2RPMSaveSystem()->RegisterExtraMapSaveRestoreCallbacks(
            "RPMDroppedAmmo",
            &InventorySystem::SaveDroppedAmmoState,
            &InventorySystem::RestoreDroppedAmmoState );
        return true;
    }
    virtual void LevelInitPreEntity() OVERRIDE
    {
        InventorySystem::ClearDroppedAmmoState();
        if (gpGlobals->eLoadType == MapLoad_NewGame || gpGlobals->eLoadType == MapLoad_Background)
            InventorySystem::ClearInventoryState();
    }
};
static CInventoryNewGameReset g_InventoryNewGameReset;

// HL2RPM: print the local player's inventory (tests, save/load checks)
static void CC_Inventory_Dump(const CCommand &args)
{
    CBasePlayer *pPlayer = UTIL_GetCommandClient();
    if (!pPlayer)
        pPlayer = UTIL_PlayerByIndex(1);
    if (pPlayer)
        InventorySystem::PrintInventory(pPlayer);
}
static ConCommand inventory_dump_cc("inventory_dump", CC_Inventory_Dump, "Print the player's inventory", FCVAR_GAMEDLL);
