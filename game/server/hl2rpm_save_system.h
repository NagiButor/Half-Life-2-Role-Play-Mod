//========= HL2RPM ============================================================//
//
// Purpose: Master server-side x64 Save/Load & Level-Transition System
//          (CHL2RPMSaveSystem).
//
// Owns:
//  - Self-contained .rpmsav slot files (header + CRC32 + SYMB/GLOB/WRLD/PLYR/HIST)
//  - Per-map .rpmhl1 world-state snapshots & active playthrough map cache
//  - Initial BSP entity table & tombstone tracking
//  - 8-stage deterministic world, entity, physics, AI, event queue, VScript,
//    and player restoration
//  - Deterministic trigger_changelevel / changelevel2 replacement
//  - Interception of save, load, reload, autosave, autosavedangerous,
//    autosavedangerousissafe, and changelevel2 commands
//
//=============================================================================//
#ifndef HL2RPM_SAVE_SYSTEM_H
#define HL2RPM_SAVE_SYSTEM_H
#pragma once

#include "igamesystem.h"
#include "tier1/utlbuffer.h"
#include "tier1/utldict.h"
#include "tier1/utlstring.h"
#include "tier1/utlvector.h"
#include "hl2rpm_save_format.h"
#include "hl2rpm_save_adapter.h"

// Read the real changelevel endpoints when quoting a scheduled ride.
bool RPMBoardingLink( CBaseEntity *trigger, const char *&map, const char *&landmark );

struct RPMWorldParts;
class RPMCachedMap;
class CBaseEntity;
class CBasePlayer;
class CBaseTrigger;
namespace RPMCheckpoint { struct Door; }
class ConCommand;

class CHL2RPMSaveSystem : public CAutoGameSystemPerFrame
{
public:
	CHL2RPMSaveSystem();
	virtual ~CHL2RPMSaveSystem();

	virtual const char *Name() override { return "CHL2RPMSaveSystem"; }

	// IGameSystem lifecycle
	virtual bool Init() override;
	virtual void Shutdown() override;
	virtual void LevelInitPreEntity() override;
	virtual void LevelInitPostEntity() override;
	virtual void LevelShutdownPostEntity() override;
	virtual void FrameUpdatePostEntityThink() override;

	// Surgical hooks for gameinterface.cpp (Phase 2C wiring)
	void OnLevelInitBegin( const char *pszMapName, bool &bInOutLoadGame );
	void OnPreParseMapEntities();
	void OnPostParseMapEntities();
	void OnServerActivatePost();
	void OnClientActivePost( CBasePlayer *pPlayer );

	// Save / Load / Reload / Autosave operations
	bool SaveGameToSlot( const char *pszSlotName, uint32 saveFlags = RPMSAVE_FLAG_NONE, const char *pszCustomTitle = NULL );
	bool BeginLoadGameFromSlot( const char *pszSlotName );
	bool ReloadMostRecentSaveOrRestart();
	bool PerformAutoSave( bool bDangerous = false );
	bool CommitDangerousAutoSave();
	bool DeleteSaveSlot( const char *pszSlotName );
	void ResetSessionForNewGame();

	// Deterministic level transition (replaces broken engine changelevel2 / .HL1)
	bool CheckStreetExit( const char *nextMap, const char *landmark ) const;
	bool BeginLevelTransition( const char *pszNextMap, const char *pszLandmarkName, CBaseEntity *pChangeLevelTrigger = NULL, int expectedArrival = 0 );

	// Runtime gameplay decal recording (blood splatters, bullet impacts, scorch marks, triggered decals)
	void RecordWorldDecal( const Vector &vecPos, int decalIndex, int flags = 0 );
	void RecordEntityOrStaticPropDecal( const Vector &vecPos, const Vector &vecStart, int entIndex, int hitbox, int decalIndex, int flags = 0 );
	void RecordProjectedDecal( const Vector &vecPos, const QAngle &angles, float flDistance, int decalIndex );
	void RecordImpactDecal( trace_t *pTrace, int iDamageType, const char *pCustomImpactName );

	// State queries for world / deferred / RPG subsystems
	bool IsRestoringSaveGame() const { return m_eActiveRestore == RESTORE_SAVE_GAME; }
	bool IsRestoringVisitedMapState() const { return m_eActiveRestore == RESTORE_SAVE_GAME || ( m_eActiveRestore == RESTORE_TRANSITION && m_bTransitionTargetWasVisited ); }
	bool HasPendingRestore() const { return m_ePendingMode != PENDING_NONE; }

	// Extensible callback hook for Phase 2C integration (e.g. RPMLogic::s_Pending, g_DroppedAmmoMap)
	typedef void (*FnExtraSaveCallback_t)( ISave *pSave );
	typedef void (*FnExtraRestoreCallback_t)( IRestore *pRestore );
	void RegisterExtraMapSaveRestoreCallbacks( const char *pszTag, FnExtraSaveCallback_t fnSave, FnExtraRestoreCallback_t fnRestore );

private:
	enum PendingMode_t
	{
		PENDING_NONE = 0,
		PENDING_LOAD_SAVE,
		PENDING_TRANSITION,
	};

	enum ActiveRestore_t
	{
		RESTORE_NONE = 0,
		RESTORE_SAVE_GAME,
		RESTORE_TRANSITION,
	};

	struct InitialBSPEntry_t
	{
		int32		hammerId;
		int32		spawnOrderIndex;
		int32		qOriginX;
		int32		qOriginY;
		int32		qOriginZ;
		CUtlString	classname;
		CUtlString	initialModel;
		EHANDLE		hEntity;
	};

	struct SavedWeaponEntry_t
	{
		CUtlString	classname;
		int			subType;
		int			clip1;
		int			clip2;
		int			primaryAmmoType;
		int			secondaryAmmoType;
		bool		bIsActive;
		bool		bIsLast;
		CUtlBuffer	datamapBlob;
	};

	struct SavedPlayerBlob_t
	{
		Vector		origin;
		QAngle		absAngles;
		QAngle		eyeAngles;
		Vector		velocity;
		QAngle		punchAngle;
		QAngle		punchAngleVel;
		int			health;
		int			maxHealth;
		int			armorValue;
		float		suitPower;
		bool		bWearingSuit;
		int			suitTheme;
		bool		bFlashlightOn;
		bool		bDucked;
		bool		bWeaponHolstered;
		int			flags;
		int			fov;
		uint32		vehiclePersistId;
		int			vehicleRole;
		int			ammo[MAX_AMMO_TYPES];
		CUtlVector<SavedWeaponEntry_t> weapons;
	};

	struct TransitionCarriedEnt_t
	{
		CUtlString	classname;
		CUtlString	modelName;
		CUtlString	targetName;
		int			spawnFlags;
		int			skin;
		int			body;
		Vector		offsetFromLandmark;
		QAngle		angles;
		CUtlBuffer	entityDataBlob;
		CUtlBuffer	physicsBlob;
	};

	// Internal serialization helpers
	void EnforceSingleplayerServerConVars();
	void InstallCommandOverrides();
	void RemoveCommandOverrides();

	bool WriteGlobalChunk( CUtlBuffer &outBuf );
	bool RestoreGlobalChunk( CUtlBuffer &inBuf );

	bool WriteCurrentMapState( CUtlBuffer &outBuf, const CUtlVector<EHANDLE> *pExcludeCarried = NULL,
		RPMWorldParts *separate = NULL );
	bool RestoreMapState( CUtlBuffer &inBuf );

	bool WritePlayerStateToStruct( CBasePlayer *pPlayer, SavedPlayerBlob_t &outPlayer, const CRPMEntityRemapTable *pMapRemap );
	void SerializePlayerStruct( const SavedPlayerBlob_t &inPlayer, CUtlBuffer &outBuf );
	bool DeserializePlayerStruct( CUtlBuffer &inBuf, SavedPlayerBlob_t &outPlayer );
	void ApplyPlayerStructToLivePlayer( CBasePlayer *pPlayer, const SavedPlayerBlob_t &inPlayer );

	bool ReadHistoryChunk( CUtlBuffer &inBuf );

	void SaveMapBlobToSessionDisk( const char *pszMapName, const CUtlBuffer &blob );
	bool LoadMapBlobFromSessionDisk( const char *pszMapName, CUtlBuffer &outBlob );
	void ClearSessionDiskCache();

	CBaseEntity *MatchInitialBSPEntity( const RPMEntityMatchKey_t &key, const CRPMStringSymbolTable &syms, CUtlVector<bool> &usedMask,
		const RPMCheckpoint::Door *door = NULL, bool *rehung = NULL, const char *brushName = NULL );
	static bool ShouldSkipMapEntityOnSave( CBaseEntity *pEnt );
	static RPMDynamicSpawnTier_t ClassifyDynamicSpawnTier( CBaseEntity *pEnt );

	void CollectTransitionCarriedEntities(
		const char *pszLandmarkName,
		const Vector &vecLandmarkOrigin,
		CUtlVector<EHANDLE> &outHandles,
		CUtlVector<TransitionCarriedEnt_t> &outCarried,
		CRPMStringSymbolTable &transitionSyms );
	void SpawnTransitionCarriedEntities( const Vector &vecNewLandmarkOrigin, const CRPMStringSymbolTable &transitionSyms );

	struct CmdOverride_t
	{
		ConCommand *pOldEngineCmd;
		ConCommand *pOurCmd;
	};
	CUtlVector<CmdOverride_t>			m_CmdOverrides;

	struct ExtraCallbackEntry_t
	{
		CUtlString				tag;
		FnExtraSaveCallback_t	fnSave;
		FnExtraRestoreCallback_t fnRestore;
	};
	CUtlVector<ExtraCallbackEntry_t>	m_ExtraMapCallbacks;

	CUtlVector<uintptr_t>				m_PreParseEntityPtrs;
	CUtlVector<InitialBSPEntry_t>		m_InitialBSPEntities;
	bool								m_bCapturedBSPEntitiesThisLevel;

	// Session cache of visited maps (<bareMapName> -> .rpmhl1 bytes)
	CUtlDict<RPMCachedMap *, int>			m_SessionMapCache;

	// Playtime tracking
	float								m_flAccumulatedPlaytimeSec;
	double								m_flLastPlaytimeStamp;

	// Pending load / transition state across engine map change
	PendingMode_t						m_ePendingMode;
	ActiveRestore_t						m_eActiveRestore;
	CUtlString							m_PendingLoadSlot;
	CUtlString							m_PendingTargetMap;
	CUtlString							m_PendingLandmarkName;
	bool								m_bTransitionTargetWasVisited;

	CUtlBuffer							m_PendingGlobalChunk;
	CUtlBuffer							m_PendingWorldChunk;
	SavedPlayerBlob_t					m_PendingPlayerState;
	CRPMStringSymbolTable				m_PendingTransitionSymbols;
	CUtlVector<TransitionCarriedEnt_t>	m_PendingTransitionCarried;

	static void SaveNPCPlayerRelationsCallback( ISave *pSave );
	static void RestoreNPCPlayerRelationsCallback( IRestore *pRestore );

	static void SaveMapDecalsCallback( ISave *pSave );
	static void RestoreMapDecalsCallback( IRestore *pRestore );

	struct ActiveMapDecal_t
	{
		RPMSavedDecalKind_t	kind;
		EHANDLE				hEntity;
		Vector				vecPos;			// World pos (WORLD/STATICPROP/PROJECTED) or Entity-local pos (ENTITY)
		Vector				vecStart;		// World start (WORLD/STATICPROP) or Entity-local start (ENTITY)
		QAngle				angRotation;
		float				flDistance;
		int					hitbox;
		int					flags;
		CUtlString			decalMaterial;
	};
	CUtlVector<ActiveMapDecal_t>		m_ActiveMapDecals;

	bool CanRecordRuntimeDecal() const;
	void AppendRecordedDecal( const ActiveMapDecal_t &entry );
	void StageResolvedDecalsForClient();

	struct PendingPlayerRelation_t
	{
		EHANDLE			hNPC;
		int				disposition;
		int				priority;
	};
	CUtlVector<PendingPlayerRelation_t>	m_PendingPlayerRelations;

	CRPMEntityRemapTable				m_LastWorldRemap;
	bool								m_bAwaitingPlayerSpawn;
	bool								m_bAIDisabledWaitingForPlayer;
	int									m_nPostTransitionAutoSaveTicks;
};

CHL2RPMSaveSystem *HL2RPMSaveSystem();

#endif // HL2RPM_SAVE_SYSTEM_H
