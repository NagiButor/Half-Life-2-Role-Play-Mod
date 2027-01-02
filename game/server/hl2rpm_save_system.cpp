//========= HL2RPM ============================================================//
//
// Purpose: Implementation of CHL2RPMSaveSystem — standalone deterministic x64
//          Save/Load & Level-Transition Engine for HL2RPM.
//
//=============================================================================//
#include "cbase.h"
#include "hl2rpm_save_system.h"
#include "hl2rpm_door_checkpoint.h"
#include "BasePropDoor.h"
#include "doors.h"
#include "hl2rpm_save_io.h"
#include "tier0/threadtools.h"
#include "hl2rpm_save_physics.h"
#include "world.h"
#include "physconstraint.h"
#include "filesystem.h"
#include "checksum_crc.h"
#include "tier1/fmtstr.h"
#include "KeyValues.h"
#include "globalstate.h"
#include "eventqueue.h"
#include "TemplateEntities.h"
#include "ai_saverestore.h"
#include "ai_basenpc.h"
#include "hl2/ai_behavior_rpmroutine.h"
#include "ai_responsesystem.h"
#include "achievement_saverestore.h"
#include "vscript_shared.h"
#include "player.h"
#include "hl2_player.h"
#include "basecombatweapon.h"
#include "ammodef.h"
#include "vehicle_base.h"
#include "iservervehicle.h"
#include "triggers.h"
#include "saverestore_utlvector.h"
#include "hl2rpm_rpg.h"
#include "hl2rpm_char.h"
#include "hl2rpm_world.h"
#include "hl2rpm_meridian_cell.h"
#include "hl2rpm_logic.h"
#include "hl2rpm_weapons.h"
#include "quest_system.h"
#include "inventory_system.h"
#include "dialog_definitions.h"
#include "loot_container.h"
#include "timecycle/env_timecycle.h"
#include "weather/env_weather.h"
#include "deferred/deferred_shared_common.h"
#include "decals.h"
#include <time.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern bool g_bHL2RPMRestoringLevel;
extern ISaveRestoreBlockHandler *GetRPMStateSaveRestoreBlockHandler();
extern ISaveRestoreBlockHandler *GetCommentarySaveRestoreBlockHandler();
extern ISaveRestoreBlockHandler *GetEventQueueSaveRestoreBlockHandler();

static ConVar sv_rpm_save_debug( "sv_rpm_save_debug", "0", FCVAR_GAMEDLL, "HL2RPM: verbose logging for x64 custom save/load & transitions" );

// Copy the live state on one server tick. Only owned byte buffers cross the
// thread boundary. No entity, engine interface or mounted filesystem access
// is allowed in the worker.
static ConVar sv_rpm_save_background( "sv_rpm_save_background", "1", FCVAR_GAMEDLL,
	"Write saves from active gameplay on a worker. Menu saves wait for completion." );

// One immutable snapshot per visited map. The session and pending saves
// hold references on the game thread, including an unconfirmed checkpoint
// that can outlive replacement of the cache entry. The worker only sees
// const spans and never participates in reference counting.
class RPMCachedMap
{
	int m_Refs;
	CUtlBuffer m_Data;
	~RPMCachedMap() {}
public:
	struct Prefix
	{
		char name[64];
		uint32 bytes;
	};
	const Prefix &Info() const { return m_Prefix; }
	const void *Data() const { return m_Data.Base(); }

	RPMCachedMap( const char *name, CUtlBuffer &bytes ) : m_Refs( 1 )
	{
		COMPILE_TIME_ASSERT( sizeof( Prefix ) == 68 );
		V_memset( &m_Prefix, 0, sizeof( m_Prefix ) );
		V_strncpy( m_Prefix.name, name, sizeof( m_Prefix.name ) );
		m_Prefix.bytes = bytes.TellMaxPut();
		m_Data.Swap( bytes );
	}
	void AddRef() { ++m_Refs; }
	void Release() { if ( --m_Refs == 0 ) delete this; }

private:
	Prefix m_Prefix;
};

// A slot can write these directly after the map header and symbols.
// Inter-level cache entries still request a contiguous .rpmhl1 image.
struct RPMWorldParts
{
	CUtlBuffer records, tail;
};

namespace
{
struct SnapshotJob_t
{
	RPMSaveFileHeader_t header;
	RPMSaveChunkDesc_t directory[5];
	CUtlBuffer chunks[4];
	RPMWorldParts world;
	CUtlVector<RPMSaveBlock> blocks;
	CUtlVector<RPMCachedMap *> cells;
	uint32 historyCount = 0;

	void Block( const void *data, unsigned size )
	{
		if ( size )
		{
			const RPMSaveBlock block = { data, size };
			blocks.AddToTail( block );
		}
	}
	~SnapshotJob_t()
	{
		FOR_EACH_VEC( cells, i ) cells[i]->Release();
	}
	char gameDir[MAX_PATH], slot[128];
	unsigned long error;
	double packMS, writeMS;
	CInterlockedInt finished;
	unsigned capture = 0;
	bool promote = false;
	bool confirmed = false;
};

SnapshotJob_t *s_saveJob = NULL;
SnapshotJob_t *s_danger = NULL;
ThreadHandle_t s_saveThread = NULL;
unsigned s_capture = 0;

static void ForgetUnconfirmed()
{
	delete s_danger;
	s_danger = NULL;
}

static uintp WriteSnapshot( void *arg )
{
	SnapshotJob_t &job = *static_cast<SnapshotJob_t *>( arg );
	const double start = Plat_FloatTime();
	if ( !job.promote )
	{
		CRC32_t checksum;
		CRC32_Init( &checksum );
		FOR_EACH_VEC( job.blocks, i )
			CRC32_ProcessBuffer( &checksum, job.blocks[i].data, (int)job.blocks[i].bytes );
		CRC32_Final( &checksum );
		job.header.payloadCRC32 = checksum;
	}
	const bool rotate = !V_stricmp( job.slot, "quick" ) || !V_stricmp( job.slot, "autosave" );
	const double packed = Plat_FloatTime();
	job.error = RPMWriteSnapshot( job.gameDir, job.slot, rotate, &job.header, sizeof( job.header ),
		job.blocks.Base(), job.blocks.Count(), job.promote );
	job.packMS = 1000 * ( packed - start );
	job.writeMS = 1000 * ( Plat_FloatTime() - packed );
	job.finished = 1;
	return 0;
}

static bool FinishSnapshot( bool wait, bool notify = true );

static bool SubmitSnapshot( bool asynchronous, bool notify = true )
{
	s_saveJob->finished = 0;
	if ( asynchronous )
		s_saveThread = CreateSimpleThread( WriteSnapshot, s_saveJob );
	if ( s_saveThread )
		return true;
	WriteSnapshot( s_saveJob );
	return FinishSnapshot( true, notify );
}

// A safety timer may only promote bytes saved on this map in this session,
// never a stale file left by a death or mounted via another MOD search path.
// Changing flags leaves the payload and its CRC intact.
static bool PublishConfirmed( bool asynchronous, bool notify )
{
	if ( !s_danger || s_saveJob ) return false;
	s_saveJob = s_danger;
	s_danger = NULL;
	s_saveJob->promote = true;
	s_saveJob->header.flags &= ~RPMSAVE_FLAG_DANGEROUS;
	V_strncpy( s_saveJob->slot, "autosave", sizeof( s_saveJob->slot ) );
	return SubmitSnapshot( asynchronous, notify );
}

// A load, slot mutation or shutdown is a barrier. No background file job
// may outlive the game DLL, race a restore or publish an older generation.
static bool FinishSnapshot( bool wait, bool notify )
{
	if ( !s_saveJob )
		return true;
	if ( !wait && !s_saveJob->finished )
		return false;
	if ( s_saveThread )
	{
		if ( !ThreadJoin( s_saveThread ) )
			Error( "Could not join HL2RPM checkpoint worker\n" );
		ReleaseThreadHandle( s_saveThread );
		s_saveThread = NULL;
	}
	SnapshotJob_t &job = *s_saveJob;
	s_saveJob = NULL;
	const bool ok = !job.error;
	if ( sv_rpm_save_debug.GetBool() )
		Msg( "[rpm-write] %s bytes=%llu history=%u pack=%.2f io=%.2f result=%lu\n", job.slot,
			(unsigned long long)( sizeof( job.header ) + job.header.payloadBytes ), job.historyCount, job.packMS, job.writeMS, job.error );
	if ( !ok )
	{
		Warning( "[hl2rpm_save] Failed to publish '%s' (OS error %lu). Previous save retained.\n",
			job.slot, job.error );
		if ( notify && UTIL_GetLocalPlayer() )
			ClientPrint( UTIL_GetLocalPlayer(), HUD_PRINTCENTER, RPMLogic::IsRussian()
				? "Ошибка записи сохранения" : "Save failed" );
	}
	else if ( job.header.flags & RPMSAVE_FLAG_DANGEROUS )
	{
		ForgetUnconfirmed();
		s_danger = &job;
		return !job.confirmed || PublishConfirmed( !wait && sv_rpm_save_background.GetBool(), notify );
	}
	else if ( notify )
	{
		if ( CBasePlayer *player = UTIL_GetLocalPlayer() )
			engine->ClientCommand( player->edict(), "rpm_save_capture_thumb \"%s\" %u %u\n", job.slot, job.header.flags, job.capture );
	}
	delete &job;
	return ok;
}
}
static CHL2RPMSaveSystem g_HL2RPMSaveSystem;

CHL2RPMSaveSystem *HL2RPMSaveSystem()
{
	return &g_HL2RPMSaveSystem;
}

//-----------------------------------------------------------------------------
// Path / Name sanitization helpers
//-----------------------------------------------------------------------------
static void SanitizeSaveSlotName( const char *pszIn, char *pszOut, int maxLen )
{
	if ( !pszIn || !pszIn[0] )
	{
		Q_strncpy( pszOut, "quick", maxLen );
		return;
	}

	char temp[MAX_PATH];
	Q_FileBase( pszIn, temp, sizeof( temp ) );
	int outIdx = 0;
	for ( int i = 0; temp[i] && outIdx < maxLen - 1; ++i )
	{
		const char c = temp[i];
		if ( ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) ||
			 ( c >= '0' && c <= '9' ) || c == '_' || c == '-' )
		{
			pszOut[outIdx++] = c;
		}
		else if ( c == ' ' )
		{
			pszOut[outIdx++] = '_';
		}
	}
	pszOut[outIdx] = '\0';
	if ( !pszOut[0] )
		Q_strncpy( pszOut, "save01", maxLen );
}

static void NormalizeBareMapName( const char *pszIn, char *pszOut, int maxLen )
{
	if ( !pszIn || !pszIn[0] )
	{
		pszOut[0] = '\0';
		return;
	}
	Q_FileBase( pszIn, pszOut, maxLen );
	Q_strlower( pszOut );
}

static void EnsureSaveDirectories()
{
	filesystem->CreateDirHierarchy( HL2RPM_SAVE_DIR, "MOD" );
	filesystem->CreateDirHierarchy( HL2RPM_SAVE_SESSION_DIR, "MOD" );
}

//-----------------------------------------------------------------------------
// Console command callbacks (intercepting engine save/load/reload/autosave/changelevel2)
//-----------------------------------------------------------------------------
static void CC_RPMSaveOverride( const CCommand &args )
{
	const char *pszSlot = ( args.ArgC() >= 2 ) ? args[1] : "quick";
	uint32 flags = ( !Q_stricmp( pszSlot, "quick" ) ) ? RPMSAVE_FLAG_QUICKSAVE : RPMSAVE_FLAG_NONE;
	const char *pszTitle = ( args.ArgC() >= 3 ) ? args[2] : NULL;
	HL2RPMSaveSystem()->SaveGameToSlot( pszSlot, flags, pszTitle );
}

static void CC_RPMLoadOverride( const CCommand &args )
{
	const char *pszSlot = ( args.ArgC() >= 2 ) ? args[1] : "quick";
	HL2RPMSaveSystem()->BeginLoadGameFromSlot( pszSlot );
}

static void CC_RPMReloadOverride( const CCommand &args )
{
	HL2RPMSaveSystem()->ReloadMostRecentSaveOrRestart();
}

static void CC_RPMAutoSaveOverride( const CCommand &args )
{
	HL2RPMSaveSystem()->PerformAutoSave( false );
}

static void CC_RPMAutoSaveDangerousOverride( const CCommand &args )
{
	HL2RPMSaveSystem()->PerformAutoSave( true );
}

static void CC_RPMAutoSaveDangerousSafeOverride( const CCommand &args )
{
	HL2RPMSaveSystem()->CommitDangerousAutoSave();
}

static void CC_RPMChangeLevel2Override( const CCommand &args )
{
	if ( args.ArgC() < 2 )
		return;
	const char *pszNextMap = args[1];
	const char *pszLandmark = ( args.ArgC() >= 3 ) ? args[2] : "";
	HL2RPMSaveSystem()->BeginLevelTransition( pszNextMap, pszLandmark, NULL );
}

CON_COMMAND_F( rpm_save, "HL2RPM x64: save game to SAVE/<slot>.rpmsav", FCVAR_GAMEDLL )
{
	CC_RPMSaveOverride( args );
}

CON_COMMAND_F( rpm_load, "HL2RPM x64: load game from SAVE/<slot>.rpmsav", FCVAR_GAMEDLL )
{
	CC_RPMLoadOverride( args );
}

CON_COMMAND( rpm_save_delete, "HL2RPM x64: delete SAVE/<slot>.rpmsav and .tga" )
{
	if ( args.ArgC() >= 2 )
		HL2RPMSaveSystem()->DeleteSaveSlot( args[1] );
}

CON_COMMAND( rpm_save_newgame_reset, "HL2RPM x64: clear session map cache before starting a new game" )
{
	HL2RPMSaveSystem()->ResetSessionForNewGame();
}

CON_COMMAND( rpm_save_list, "HL2RPM x64: list all .rpmsav slots in SAVE/" )
{
	FinishSnapshot( true );
	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
	int count = 0;
	for ( const char *pszFile = filesystem->FindFirstEx( "SAVE/*.rpmsav", "MOD", &hFind );
		  pszFile != NULL;
		  pszFile = filesystem->FindNext( hFind ) )
	{
		char relPath[MAX_PATH];
		Q_snprintf( relPath, sizeof( relPath ), "SAVE/%s", pszFile );
		FileHandle_t fh = filesystem->Open( relPath, "rb", "MOD" );
		if ( fh != FILESYSTEM_INVALID_HANDLE )
		{
			RPMSaveFileHeader_t hdr;
			memset( &hdr, 0, sizeof( hdr ) );
			if ( filesystem->Read( &hdr, sizeof( hdr ), fh ) == (int)sizeof( hdr ) &&
				 memcmp( hdr.magic, HL2RPM_SAVE_MAGIC_STR, 8 ) == 0 )
			{
				Msg( "  [%2d] %-24s map=%-22s lvl=%d hp=%d/%d day=%d %.1fh title='%s'\n",
					++count, pszFile, hdr.mapName, hdr.playerLevel, hdr.playerHealth, hdr.playerMaxHealth,
					hdr.worldDay, hdr.worldHours, hdr.saveTitle );
			}
			filesystem->Close( fh );
		}
	}
	if ( hFind != FILESYSTEM_INVALID_FIND_HANDLE )
		filesystem->FindClose( hFind );
	Msg( "[hl2rpm_save] %d save slot(s) found.\n", count );
}

CON_COMMAND_F( rpm_save_test, "HL2RPM x64: run 64-bit datamap & roundtrip save serialization self-check", FCVAR_GAMEDLL )
{
	int nChecked = 0, nMismatches = 0;
	for ( CBaseEntity *pEnt = gEntList.FirstEnt(); pEnt != NULL; pEnt = gEntList.NextEnt( pEnt ) )
	{
		if ( datamap_t *dmap = pEnt->GetDataDescMap() )
		{
			nMismatches += HL2RPMSave_ValidateDataMapChain64( dmap, true );
			++nChecked;
		}
	}
	const char *pszTestSlot = ( args.ArgC() >= 2 ) ? args[1] : "_autotest";
	const bool bSaved = HL2RPMSaveSystem()->SaveGameToSlot( pszTestSlot, RPMSAVE_FLAG_NONE, "Autotest" ) && FinishSnapshot( true );
	Msg( "[hl2rpm_save] Self-test: %d live entities validated (%d datamap size warnings), save '%s' = %s\n",
		nChecked, nMismatches, pszTestSlot, bSaved ? "OK" : "FAILED" );
}

//=============================================================================
// CHL2RPMSaveSystem implementation
//=============================================================================
CHL2RPMSaveSystem::CHL2RPMSaveSystem()
	: CAutoGameSystemPerFrame( "CHL2RPMSaveSystem" ),
	  m_SessionMapCache( k_eDictCompareTypeCaseInsensitive ),
	  m_flAccumulatedPlaytimeSec( 0.0f ),
	  m_flLastPlaytimeStamp( 0.0 ),
	  m_bCapturedBSPEntitiesThisLevel( false ),
	  m_ePendingMode( PENDING_NONE ),
	  m_eActiveRestore( RESTORE_NONE ),
	  m_bTransitionTargetWasVisited( false ),
	  m_bAwaitingPlayerSpawn( false ),
	  m_bAIDisabledWaitingForPlayer( false ),
	  m_nPostTransitionAutoSaveTicks( -1 )
{
	memset( &m_PendingPlayerState, 0, sizeof( m_PendingPlayerState ) );
}

CHL2RPMSaveSystem::~CHL2RPMSaveSystem()
{
	FinishSnapshot( true, false );
	ForgetUnconfirmed();
	for ( int i = m_SessionMapCache.First(); i != m_SessionMapCache.InvalidIndex(); i = m_SessionMapCache.Next( i ) )
		m_SessionMapCache[i]->Release();
	m_SessionMapCache.RemoveAll();
}

bool CHL2RPMSaveSystem::Init()
{
	EnsureSaveDirectories();
	InstallCommandOverrides();
	RegisterExtraMapSaveRestoreCallbacks(
		"RPMPlayerRels",
		&CHL2RPMSaveSystem::SaveNPCPlayerRelationsCallback,
		&CHL2RPMSaveSystem::RestoreNPCPlayerRelationsCallback );
	RegisterExtraMapSaveRestoreCallbacks(
		"RPMDecals",
		&CHL2RPMSaveSystem::SaveMapDecalsCallback,
		&CHL2RPMSaveSystem::RestoreMapDecalsCallback );
	return true;
}

void CHL2RPMSaveSystem::SaveNPCPlayerRelationsCallback( ISave *pSave )
{
	if ( !pSave )
		return;

	CBasePlayer *pPlayer = UTIL_GetLocalPlayer();
	struct Entry_t
	{
		EHANDLE hNPC;
		int disp;
		int prio;
	};
	CUtlVector<Entry_t> entries;

	if ( pPlayer )
	{
		CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
		const int nAIs = g_AI_Manager.NumAIs();
		for ( int i = 0; i < nAIs; ++i )
		{
			CAI_BaseNPC *pNPC = ppAIs[i];
			if ( !pNPC || !pNPC->IsAlive() )
				continue;

			const Disposition_t curDisp = pNPC->IRelationType( pPlayer );
			const int curPrio = pNPC->IRelationPriority( pPlayer );
			const Disposition_t defDisp = CBaseCombatCharacter::GetDefaultRelationshipDisposition( pNPC->Classify(), pPlayer->Classify() );
			const int defPrio = CBaseCombatCharacter::GetDefaultRelationshipPriority( pNPC->Classify(), pPlayer->Classify() );

			if ( pNPC->HasRPMPlayerRelation() || curDisp != defDisp || curPrio != defPrio )
			{
				Entry_t &e = entries[entries.AddToTail()];
				e.hNPC = pNPC;
				e.disp = (int)curDisp;
				e.prio = curPrio;
			}
		}
	}

	int count = entries.Count();
	pSave->WriteInt( &count );
	for ( int i = 0; i < count; ++i )
	{
		pSave->WriteEHandle( &entries[i].hNPC );
		pSave->WriteInt( &entries[i].disp );
		pSave->WriteInt( &entries[i].prio );
	}
}

void CHL2RPMSaveSystem::RestoreNPCPlayerRelationsCallback( IRestore *pRestore )
{
	g_HL2RPMSaveSystem.m_PendingPlayerRelations.RemoveAll();
	if ( !pRestore )
		return;

	const int count = clamp( pRestore->ReadInt(), 0, 4096 );
	for ( int i = 0; i < count; ++i )
	{
		PendingPlayerRelation_t rel;
		pRestore->ReadEHandle( &rel.hNPC );
		rel.disposition = pRestore->ReadInt();
		rel.priority = pRestore->ReadInt();
		if ( rel.hNPC.Get() != NULL )
			g_HL2RPMSaveSystem.m_PendingPlayerRelations.AddToTail( rel );
	}
}

//-----------------------------------------------------------------------------
// Runtime Gameplay Decal Recording & Map Persistence ('RPMDecals')
//-----------------------------------------------------------------------------
static const int kMaxSavedDecalsPerMap = 2048;

bool CHL2RPMSaveSystem::CanRecordRuntimeDecal() const
{
	if ( !m_bCapturedBSPEntitiesThisLevel || g_bHL2RPMRestoringLevel )
		return false;
	if ( !decalsystem || !gpGlobals || gpGlobals->maxClients > 1 )
		return false;
	return true;
}

void CHL2RPMSaveSystem::AppendRecordedDecal( const ActiveMapDecal_t &entry )
{
	if ( entry.decalMaterial.IsEmpty() )
		return;

	// Deduplicate identical sub-half-unit decal hits in recent window
	const int count = m_ActiveMapDecals.Count();
	const int checkFrom = Max( 0, count - 8 );
	for ( int i = count - 1; i >= checkFrom; --i )
	{
		const ActiveMapDecal_t &prev = m_ActiveMapDecals[i];
		if ( prev.kind == entry.kind &&
			 prev.hEntity == entry.hEntity &&
			 prev.hitbox == entry.hitbox &&
			 !Q_stricmp( prev.decalMaterial.Get(), entry.decalMaterial.Get() ) &&
			 prev.vecPos.DistToSqr( entry.vecPos ) <= ( 0.25f * 0.25f ) )
		{
			return;
		}
	}

	if ( m_ActiveMapDecals.Count() >= kMaxSavedDecalsPerMap )
	{
		int evictIdx = 0;
		for ( int i = 0; i < m_ActiveMapDecals.Count(); ++i )
		{
			if ( !( m_ActiveMapDecals[i].flags & HL2RPM_DECAL_FLAG_PERMANENT ) )
			{
				evictIdx = i;
				break;
			}
		}
		m_ActiveMapDecals.Remove( evictIdx );
	}

	m_ActiveMapDecals.AddToTail( entry );
}

void CHL2RPMSaveSystem::RecordWorldDecal( const Vector &vecPos, int decalIndex, int flags )
{
	if ( !CanRecordRuntimeDecal() || decalIndex < 0 )
		return;

	const char *pszMat = decalsystem->GetDecalNameForIndex( decalIndex );
	if ( !pszMat || !pszMat[0] )
		return;

	ActiveMapDecal_t d;
	d.kind = RPM_DECAL_WORLD;
	d.hEntity = NULL;
	d.vecPos = vecPos;
	d.vecStart = vecPos;
	d.angRotation = vec3_angle;
	d.flDistance = 0.0f;
	d.hitbox = 0;
	d.flags = flags;
	d.decalMaterial = pszMat;
	AppendRecordedDecal( d );
}

void CHL2RPMSaveSystem::RecordEntityOrStaticPropDecal(
	const Vector &vecPos,
	const Vector &vecStart,
	int entIndex,
	int hitbox,
	int decalIndex,
	int flags )
{
	if ( !CanRecordRuntimeDecal() || decalIndex < 0 )
		return;

	const char *pszMat = decalsystem->GetDecalNameForIndex( decalIndex );
	if ( !pszMat || !pszMat[0] )
		return;

	if ( entIndex <= 0 )
	{
		ActiveMapDecal_t d;
		d.kind = ( hitbox > 0 ) ? RPM_DECAL_STATICPROP : RPM_DECAL_WORLD;
		d.hEntity = NULL;
		d.vecPos = vecPos;
		d.vecStart = vecStart;
		d.angRotation = vec3_angle;
		d.flDistance = 0.0f;
		d.hitbox = ( hitbox > 0 ) ? hitbox : 0;
		d.flags = flags;
		d.decalMaterial = pszMat;
		AppendRecordedDecal( d );
		return;
	}

	CBaseEntity *pEnt = UTIL_EntityByIndex( entIndex );
	if ( !pEnt || pEnt->IsMarkedForDeletion() || pEnt->IsPlayer() )
		return;

	if ( pEnt->IsWorld() )
	{
		RecordEntityOrStaticPropDecal( vecPos, vecStart, 0, hitbox, decalIndex, flags );
		return;
	}

	pEnt->CalcAbsolutePosition();
	Vector localPos, localStart;
	VectorITransform( vecPos, pEnt->EntityToWorldTransform(), localPos );
	VectorITransform( vecStart, pEnt->EntityToWorldTransform(), localStart );

	ActiveMapDecal_t d;
	d.kind = RPM_DECAL_ENTITY;
	d.hEntity = pEnt;
	d.vecPos = localPos;
	d.vecStart = localStart;
	d.angRotation = vec3_angle;
	d.flDistance = 0.0f;
	d.hitbox = hitbox;
	d.flags = flags;
	d.decalMaterial = pszMat;
	AppendRecordedDecal( d );
}

void CHL2RPMSaveSystem::RecordProjectedDecal( const Vector &vecPos, const QAngle &angles, float flDistance, int decalIndex )
{
	if ( !CanRecordRuntimeDecal() || decalIndex < 0 )
		return;

	const char *pszMat = decalsystem->GetDecalNameForIndex( decalIndex );
	if ( !pszMat || !pszMat[0] )
		return;

	ActiveMapDecal_t d;
	d.kind = RPM_DECAL_PROJECTED;
	d.hEntity = NULL;
	d.vecPos = vecPos;
	d.vecStart = vecPos;
	d.angRotation = angles;
	d.flDistance = flDistance;
	d.hitbox = 0;
	d.flags = 0;
	d.decalMaterial = pszMat;
	AppendRecordedDecal( d );
}

void CHL2RPMSaveSystem::RecordImpactDecal( trace_t *pTrace, int iDamageType, const char *pCustomImpactName )
{
	if ( !CanRecordRuntimeDecal() || !pTrace || pTrace->fraction >= 1.0f )
		return;
	if ( pTrace->surface.flags & SURF_SKY )
		return;

	// Only record custom impact effects that actually place a surface decal via Impact()
	if ( pCustomImpactName && pCustomImpactName[0] )
	{
		const bool bPlacesImpactDecal =
			!Q_stricmp( pCustomImpactName, "Impact" ) ||
			!Q_stricmp( pCustomImpactName, "ImpactJeep" ) ||
			!Q_stricmp( pCustomImpactName, "ImpactGauss" ) ||
			!Q_stricmp( pCustomImpactName, "AirboatGunImpact" ) ||
			!Q_stricmp( pCustomImpactName, "HelicopterImpact" ) ||
			!Q_stricmp( pCustomImpactName, "ImpactGunship" ) ||
			!Q_stricmp( pCustomImpactName, "GunshipImpact" );
		if ( !bPlacesImpactDecal )
			return;
	}

	CBaseEntity *pEntity = pTrace->m_pEnt;
	if ( !pEntity || !UTIL_IsValidEntity( pEntity ) || pEntity->IsPlayer() )
		return;

	const surfacedata_t *pSurf = physprops ? physprops->GetSurfaceData( pTrace->surface.surfaceProps ) : NULL;
	const int iMaterial = pSurf ? pSurf->game.material : CHAR_TEX_CONCRETE;

	const char *pszDecalGroup = pEntity->DamageDecal( iDamageType, iMaterial );
	if ( !pszDecalGroup || !pszDecalGroup[0] )
		return;

	pszDecalGroup = decalsystem->TranslateDecalForGameMaterial( pszDecalGroup, (unsigned char)iMaterial );
	if ( !pszDecalGroup || !pszDecalGroup[0] )
		return;

	const int decalIndex = decalsystem->GetDecalIndexForName( pszDecalGroup );
	if ( decalIndex < 0 )
		return;

	RecordEntityOrStaticPropDecal( pTrace->endpos, pTrace->startpos, pEntity->entindex(), pTrace->hitbox, decalIndex, 0 );
}

void CHL2RPMSaveSystem::SaveMapDecalsCallback( ISave *pSave )
{
	if ( !pSave )
		return;

	CUtlVector<int> validIndices;
	const CUtlVector<ActiveMapDecal_t> &list = g_HL2RPMSaveSystem.m_ActiveMapDecals;
	validIndices.EnsureCapacity( list.Count() );

	for ( int i = 0; i < list.Count(); ++i )
	{
		const ActiveMapDecal_t &d = list[i];
		if ( d.decalMaterial.IsEmpty() )
			continue;
		if ( d.kind == RPM_DECAL_ENTITY )
		{
			CBaseEntity *pEnt = d.hEntity.Get();
			if ( !pEnt || pEnt->IsMarkedForDeletion() )
				continue;
			if ( g_HL2RPMSaveSystem.m_LastWorldRemap.GetPersistIdForEntity( pEnt ) == RPM_PERSIST_ID_INVALID )
				continue;
		}
		validIndices.AddToTail( i );
	}

	int version = 1;
	int count = validIndices.Count();
	pSave->WriteInt( &version );
	pSave->WriteInt( &count );

	for ( int k = 0; k < count; ++k )
	{
		const ActiveMapDecal_t &d = list[validIndices[k]];
		int kindInt = (int)d.kind;
		EHANDLE hEnt = d.hEntity;
		Vector angVec( d.angRotation.x, d.angRotation.y, d.angRotation.z );
		float flDist = d.flDistance;
		int hitbox = d.hitbox;
		int flags = d.flags;

		pSave->WriteInt( &kindInt );
		pSave->WriteEHandle( &hEnt );
		pSave->WriteVector( d.vecPos );
		pSave->WriteVector( d.vecStart );
		pSave->WriteVector( angVec );
		pSave->WriteFloat( &flDist );
		pSave->WriteInt( &hitbox );
		pSave->WriteInt( &flags );
		pSave->WriteString( d.decalMaterial.Get() );
	}
}

void CHL2RPMSaveSystem::RestoreMapDecalsCallback( IRestore *pRestore )
{
	g_HL2RPMSaveSystem.m_ActiveMapDecals.RemoveAll();
	if ( !pRestore )
		return;

	const int version = pRestore->ReadInt();
	if ( version != 1 )
		return;

	const int count = clamp( pRestore->ReadInt(), 0, kMaxSavedDecalsPerMap * 2 );
	for ( int i = 0; i < count; ++i )
	{
		ActiveMapDecal_t d;
		const int kindInt = pRestore->ReadInt();
		d.kind = (RPMSavedDecalKind_t)clamp( kindInt, (int)RPM_DECAL_WORLD, (int)RPM_DECAL_PROJECTED );
		pRestore->ReadEHandle( &d.hEntity );
		pRestore->ReadVector( &d.vecPos, 1 );
		pRestore->ReadVector( &d.vecStart, 1 );
		Vector angVec = vec3_origin;
		pRestore->ReadVector( &angVec, 1 );
		d.angRotation.Init( angVec.x, angVec.y, angVec.z );
		d.flDistance = 0.0f;
		pRestore->ReadFloat( &d.flDistance, 1 );
		d.hitbox = pRestore->ReadInt();
		d.flags = pRestore->ReadInt();

		char szMat[96];
		szMat[0] = '\0';
		pRestore->ReadString( szMat, sizeof( szMat ), 0 );
		d.decalMaterial = szMat;

		if ( d.decalMaterial.IsEmpty() )
			continue;
		if ( d.kind == RPM_DECAL_ENTITY && d.hEntity.Get() == NULL )
			continue;
		if ( g_HL2RPMSaveSystem.m_ActiveMapDecals.Count() < kMaxSavedDecalsPerMap )
			g_HL2RPMSaveSystem.m_ActiveMapDecals.AddToTail( d );
	}
}

void CHL2RPMSaveSystem::StageResolvedDecalsForClient()
{
	EnsureSaveDirectories();
	if ( filesystem->FileExists( HL2RPM_RESTORE_DECALS_REL, "MOD" ) )
		filesystem->RemoveFile( HL2RPM_RESTORE_DECALS_REL, "MOD" );
	if ( filesystem->FileExists( HL2RPM_RESTORE_SHELLS_REL, "MOD" ) )
		filesystem->RemoveFile( HL2RPM_RESTORE_SHELLS_REL, "MOD" );

	// Stage saved spent shell casings from the loaded slot for client replay
	if ( m_eActiveRestore == RESTORE_SAVE_GAME && !m_PendingLoadSlot.IsEmpty() )
	{
		CFmtStr shellsSrc( "SAVE/%s%s", m_PendingLoadSlot.Get(), HL2RPM_SHELLS_EXT );
		CUtlBuffer shellsBuf;
		if ( filesystem->ReadFile( shellsSrc.Access(), "MOD", shellsBuf ) && shellsBuf.TellMaxPut() > 0 )
		{
			filesystem->WriteFile( HL2RPM_RESTORE_SHELLS_REL, "MOD", shellsBuf );
			if ( sv_rpm_save_debug.GetBool() )
			{
				Msg( "[hl2rpm_save] Staged saved shell casings from '%s' (%d bytes).\n",
					shellsSrc.Access(), shellsBuf.TellMaxPut() );
			}
		}
		m_PendingLoadSlot.Clear();
	}

	if ( m_ActiveMapDecals.Count() <= 0 )
		return;

	CUtlVector<RPMClientReplayDecal_t> outRecords;
	outRecords.EnsureCapacity( m_ActiveMapDecals.Count() );

	for ( int i = 0; i < m_ActiveMapDecals.Count(); ++i )
	{
		const ActiveMapDecal_t &d = m_ActiveMapDecals[i];
		if ( d.decalMaterial.IsEmpty() )
			continue;

		RPMClientReplayDecal_t rec;
		memset( &rec, 0, sizeof( rec ) );
		rec.kind = (uint8)d.kind;
		rec.hitbox = d.hitbox;
		rec.flags = d.flags;
		rec.vecPos[0] = d.vecPos.x;
		rec.vecPos[1] = d.vecPos.y;
		rec.vecPos[2] = d.vecPos.z;
		rec.vecStart[0] = d.vecStart.x;
		rec.vecStart[1] = d.vecStart.y;
		rec.vecStart[2] = d.vecStart.z;
		rec.angRotation[0] = d.angRotation.x;
		rec.angRotation[1] = d.angRotation.y;
		rec.angRotation[2] = d.angRotation.z;
		rec.flDistance = d.flDistance;
		Q_strncpy( rec.material, d.decalMaterial.Get(), sizeof( rec.material ) );

		if ( d.kind == RPM_DECAL_ENTITY )
		{
			CBaseEntity *pEnt = d.hEntity.Get();
			if ( !pEnt || pEnt->IsMarkedForDeletion() || pEnt->entindex() <= 0 )
				continue;
			rec.entIndex = pEnt->entindex();
		}
		else
		{
			rec.entIndex = 0;
		}

		outRecords.AddToTail( rec );
	}

	if ( outRecords.Count() <= 0 )
		return;

	CUtlBuffer outBuf;
	outBuf.PutUnsignedInt( HL2RPM_DECALS_REPLAY_MAGIC );
	outBuf.PutUnsignedInt( 1u );
	outBuf.PutUnsignedInt( (uint32)outRecords.Count() );
	outBuf.Put( outRecords.Base(), outRecords.Count() * (int)sizeof( RPMClientReplayDecal_t ) );

	filesystem->WriteFile( HL2RPM_RESTORE_DECALS_REL, "MOD", outBuf );

	if ( sv_rpm_save_debug.GetBool() )
	{
		Msg( "[hl2rpm_save] Staged %d saved decal(s) for client replay.\n", outRecords.Count() );
	}
}

void CHL2RPMSaveSystem::Shutdown()
{
	FinishSnapshot( true, false );
	ForgetUnconfirmed();
	RemoveCommandOverrides();
	for ( int i = m_SessionMapCache.First(); i != m_SessionMapCache.InvalidIndex(); i = m_SessionMapCache.Next( i ) )
		m_SessionMapCache[i]->Release();
	m_SessionMapCache.RemoveAll();
}

void CHL2RPMSaveSystem::InstallCommandOverrides()
{
	if ( !g_pCVar || m_CmdOverrides.Count() > 0 )
		return;

	struct OverrideSpec_t
	{
		const char *pszName;
		FnCommandCallback_t fn;
		const char *pszHelp;
	};
	static const OverrideSpec_t s_Specs[] =
	{
		{ "save",						&CC_RPMSaveOverride,					"HL2RPM x64: save current game state" },
		{ "load",						&CC_RPMLoadOverride,					"HL2RPM x64: load saved game state" },
		{ "reload",						&CC_RPMReloadOverride,					"HL2RPM x64: reload most recent save" },
		{ "autosave",					&CC_RPMAutoSaveOverride,				"HL2RPM x64: perform autosave" },
		{ "autosavedangerous",			&CC_RPMAutoSaveDangerousOverride,		"HL2RPM x64: perform dangerous autosave" },
		{ "autosavedangerousissafe",	&CC_RPMAutoSaveDangerousSafeOverride,	"HL2RPM x64: commit dangerous autosave" },
		{ "changelevel2",				&CC_RPMChangeLevel2Override,			"HL2RPM x64: transition to another level preserving world state" },
	};

	for ( int i = 0; i < ARRAYSIZE( s_Specs ); ++i )
	{
		CmdOverride_t ov;
		ov.pOldEngineCmd = g_pCVar->FindCommand( s_Specs[i].pszName );
		if ( ov.pOldEngineCmd )
			g_pCVar->UnregisterConCommand( ov.pOldEngineCmd );

		ov.pOurCmd = new ConCommand( s_Specs[i].pszName, s_Specs[i].fn, s_Specs[i].pszHelp, FCVAR_SERVER_CAN_EXECUTE );
		if ( !ov.pOurCmd->IsRegistered() )
			g_pCVar->RegisterConCommand( ov.pOurCmd );

		m_CmdOverrides.AddToTail( ov );
	}
}

void CHL2RPMSaveSystem::RemoveCommandOverrides()
{
	if ( !g_pCVar )
		return;

	for ( int i = m_CmdOverrides.Count() - 1; i >= 0; --i )
	{
		CmdOverride_t &ov = m_CmdOverrides[i];
		if ( ov.pOurCmd )
		{
			g_pCVar->UnregisterConCommand( ov.pOurCmd );
			delete ov.pOurCmd;
		}
		if ( ov.pOldEngineCmd )
			g_pCVar->RegisterConCommand( ov.pOldEngineCmd );
	}
	m_CmdOverrides.RemoveAll();
}

void CHL2RPMSaveSystem::RegisterExtraMapSaveRestoreCallbacks(
	const char *pszTag,
	FnExtraSaveCallback_t fnSave,
	FnExtraRestoreCallback_t fnRestore )
{
	if ( !pszTag || !pszTag[0] )
		return;
	for ( int i = 0; i < m_ExtraMapCallbacks.Count(); ++i )
	{
		if ( !Q_stricmp( m_ExtraMapCallbacks[i].tag.Get(), pszTag ) )
		{
			m_ExtraMapCallbacks[i].fnSave = fnSave;
			m_ExtraMapCallbacks[i].fnRestore = fnRestore;
			return;
		}
	}
	ExtraCallbackEntry_t &e = m_ExtraMapCallbacks[m_ExtraMapCallbacks.AddToTail()];
	e.tag = pszTag;
	e.fnSave = fnSave;
	e.fnRestore = fnRestore;
}

void CHL2RPMSaveSystem::EnforceSingleplayerServerConVars()
{
	if ( !gpGlobals || gpGlobals->maxClients > 1 || !g_pCVar )
		return;

	static const struct { const char *name; float val; } s_SPServerVars[] =
	{
		{ "sv_pausable",				1.0f },
		{ "sv_minupdaterate",			67.0f },
		{ "sv_maxupdaterate",			100.0f },
		{ "sv_mincmdrate",				67.0f },
		{ "sv_maxcmdrate",				100.0f },
		{ "sv_client_min_interp_ratio",	0.0f },
		{ "sv_client_max_interp_ratio",	1.0f },
	};
	for ( int i = 0; i < ARRAYSIZE( s_SPServerVars ); ++i )
	{
		if ( ConVar *pVar = g_pCVar->FindVar( s_SPServerVars[i].name ) )
			pVar->SetValue( s_SPServerVars[i].val );
	}
}

//-----------------------------------------------------------------------------
// Level lifecycle & hooks
//-----------------------------------------------------------------------------
void CHL2RPMSaveSystem::OnLevelInitBegin( const char *pszMapName, bool &bInOutLoadGame )
{
	EnforceSingleplayerServerConVars();
	m_PreParseEntityPtrs.RemoveAll();
	m_InitialBSPEntities.RemoveAll();
	m_ActiveMapDecals.RemoveAll();
	if ( filesystem && filesystem->FileExists( HL2RPM_RESTORE_DECALS_REL, "MOD" ) )
		filesystem->RemoveFile( HL2RPM_RESTORE_DECALS_REL, "MOD" );
	if ( filesystem && filesystem->FileExists( HL2RPM_RESTORE_SHELLS_REL, "MOD" ) )
		filesystem->RemoveFile( HL2RPM_RESTORE_SHELLS_REL, "MOD" );
	m_bCapturedBSPEntitiesThisLevel = false;
	m_eActiveRestore = RESTORE_NONE;
	m_bAwaitingPlayerSpawn = false;
	m_nPostTransitionAutoSaveTicks = -1;

	char szBareMap[64];
	NormalizeBareMapName( pszMapName, szBareMap, sizeof( szBareMap ) );

	if ( m_ePendingMode == PENDING_LOAD_SAVE )
	{
		char szExpectedMap[64];
		NormalizeBareMapName( m_PendingTargetMap.Get(), szExpectedMap, sizeof( szExpectedMap ) );
		if ( !szExpectedMap[0] || !Q_stricmp( szBareMap, szExpectedMap ) )
		{
			m_eActiveRestore = RESTORE_SAVE_GAME;
			// Keep bInOutLoadGame = false so CServerGameDLL::LevelInit parses fresh BSP entities
			// via MapEntity_ParseAllEntities() and NEVER calls broken engine->LoadGameState()!
			gpGlobals->eLoadType = MapLoad_LoadGame;
			g_bHL2RPMRestoringLevel = true;
		}
		else
		{
			m_ePendingMode = PENDING_NONE;
		}
	}
	else if ( m_ePendingMode == PENDING_TRANSITION )
	{
		char szExpectedMap[64];
		NormalizeBareMapName( m_PendingTargetMap.Get(), szExpectedMap, sizeof( szExpectedMap ) );
		if ( !szExpectedMap[0] || !Q_stricmp( szBareMap, szExpectedMap ) )
		{
			m_eActiveRestore = RESTORE_TRANSITION;
			gpGlobals->eLoadType = MapLoad_Transition;

			// Check if target map was previously visited in this playthrough
			m_PendingWorldChunk.Purge();
			int cacheIdx = m_SessionMapCache.Find( szBareMap );
			if ( cacheIdx != m_SessionMapCache.InvalidIndex() )
			{
				const RPMCachedMap &cached = *m_SessionMapCache[cacheIdx];
				m_PendingWorldChunk.Put( cached.Data(), cached.Info().bytes );
				m_bTransitionTargetWasVisited = true;
			}
			else if ( LoadMapBlobFromSessionDisk( szBareMap, m_PendingWorldChunk ) )
			{
				m_bTransitionTargetWasVisited = true;
			}
			else
			{
				m_bTransitionTargetWasVisited = false;
			}

			g_bHL2RPMRestoringLevel = m_bTransitionTargetWasVisited;
		}
		else
		{
			m_ePendingMode = PENDING_NONE;
		}
	}
	else if ( gpGlobals->eLoadType == MapLoad_NewGame )
	{
		// Fresh New Game clears session map cache
		ResetSessionForNewGame();
	}
}

void CHL2RPMSaveSystem::LevelInitPreEntity()
{
	EnforceSingleplayerServerConVars();

	// Fallback if OnLevelInitBegin wasn't wired yet: enforce eLoadType & g_bHL2RPMRestoringLevel here
	if ( m_ePendingMode == PENDING_LOAD_SAVE && m_eActiveRestore == RESTORE_NONE )
	{
		bool bDummy = false;
		OnLevelInitBegin( STRING( gpGlobals->mapname ), bDummy );
	}
	else if ( m_ePendingMode == PENDING_TRANSITION && m_eActiveRestore == RESTORE_NONE )
	{
		bool bDummy = false;
		OnLevelInitBegin( STRING( gpGlobals->mapname ), bDummy );
	}
}

void CHL2RPMSaveSystem::OnPreParseMapEntities()
{
	m_PreParseEntityPtrs.RemoveAll();
	for ( CBaseEntity *pEnt = gEntList.FirstEnt(); pEnt != NULL; pEnt = gEntList.NextEnt( pEnt ) )
	{
		m_PreParseEntityPtrs.AddToTail( reinterpret_cast<uintptr_t>( pEnt ) );
	}
}

void CHL2RPMSaveSystem::OnPostParseMapEntities()
{
	m_InitialBSPEntities.RemoveAll();
	int orderIdx = 0;
	for ( CBaseEntity *pEnt = gEntList.FirstEnt(); pEnt != NULL; pEnt = gEntList.NextEnt( pEnt ) )
	{
		if ( pEnt->IsWorld() || pEnt->IsPlayer() )
			continue;
		if ( pEnt->ObjectCaps() & FCAP_DONT_SAVE )
			continue;
		if ( HL2RPMSaveSystem()->m_PreParseEntityPtrs.HasElement( reinterpret_cast<uintptr_t>( pEnt ) ) )
			continue;

		InitialBSPEntry_t entry;
		entry.hammerId = pEnt->m_iHammerID;
		entry.spawnOrderIndex = orderIdx++;
		const Vector &orig = pEnt->GetAbsOrigin();
		entry.qOriginX = RPMQuantizeCoordHalfUnit( orig.x );
		entry.qOriginY = RPMQuantizeCoordHalfUnit( orig.y );
		entry.qOriginZ = RPMQuantizeCoordHalfUnit( orig.z );
		entry.classname = pEnt->GetClassname();
		entry.initialModel = ( pEnt->GetModelName() != NULL_STRING ) ? STRING( pEnt->GetModelName() ) : "";
		entry.hEntity = pEnt;
		m_InitialBSPEntities.AddToTail( entry );
	}
	m_bCapturedBSPEntitiesThisLevel = true;

	// Spawn CK transition landmarks early on unvisited maps so landmark lookup succeeds
	if ( m_eActiveRestore == RESTORE_TRANSITION && !m_bTransitionTargetWasVisited )
	{
		RPMWorld::SpawnTransitionsEarly();
	}
}

void CHL2RPMSaveSystem::LevelInitPostEntity()
{
	if ( !m_bCapturedBSPEntitiesThisLevel )
		OnPostParseMapEntities();
	m_flLastPlaytimeStamp = Plat_FloatTime();
}

void CHL2RPMSaveSystem::LevelShutdownPostEntity()
{
	FinishSnapshot( true, false );
	ForgetUnconfirmed();
	if ( m_bAIDisabledWaitingForPlayer )
	{
		if ( ConVar *pAIDisabled = g_pCVar ? g_pCVar->FindVar( "ai_disabled" ) : NULL )
			pAIDisabled->SetValue( 0 );
		m_bAIDisabledWaitingForPlayer = false;
	}
	m_PreParseEntityPtrs.RemoveAll();
	m_InitialBSPEntities.RemoveAll();
	m_bCapturedBSPEntitiesThisLevel = false;
}

// A single pending connection in the local single-player session. The save
// format stays unchanged. A normal map load must never consume the handoff.
struct MeridianTransition
{
	bool active, clock, weather;
	int arrivalMinute;
	float hour, scale, dayLength;
	Vector2D landmark;
};
static MeridianTransition s_CellTransition;

// Discrete interiors opt in with an rpm_d_* landmark and a matching
// info_target named <landmark>_entry on each side. Keep ordinary HL2
// changelevels continuous, including entities crossing their PVS.
static bool IsInteriorLink( const char *landmark )
{
	return landmark && !Q_strnicmp( landmark, "rpm_d_", 6 );
}

// Walking routes use continuous landmark coordinates. Unlike room
// doors, they have no _entry offset. Keep stock HL2 transitions intact.
static bool IsStreetLink( const char *name )
{
	return name && !Q_strnicmp( name, "rpm_t", 5 ) && name[5] >= '0' && name[5] <= '9';
}

static bool StreetExitReady( const char *destination, const char *landmark, bool reciprocal )
{
	if ( reciprocal && engine->IsMapValid( CFmtStr( "maps/%s.bsp", destination ) ) )
		return true;

	Warning( "[meridian] Closed route %s to %s (%s)\n", landmark, destination,
		reciprocal ? "missing or invalid map" : "missing reciprocal link" );
	return false;
}

bool CHL2RPMSaveSystem::CheckStreetExit( const char *nextMap, const char *landmark ) const
{
	if ( !IsStreetLink( landmark ) )
		return true;

	MeridianCell cell;
	char destination[64];
	NormalizeBareMapName( nextMap, destination, sizeof( destination ) );
	return StreetExitReady( destination, landmark,
		cell.Load( STRING( gpGlobals->mapname ), landmark, destination ) );
}

static CBaseEntity *InteriorEntry( const char *landmark )
{
	CFmtStr name( "%s_entry", landmark );
	CBaseEntity *entry = NULL;
	while ( ( entry = gEntList.FindEntityByName( entry, name.Access() ) ) != NULL )
		if ( FClassnameIs( entry, "info_target" ) )
			return entry;
	return NULL;
}

static bool InteriorLanding( CBasePlayer *player, CBaseEntity *entry, Vector &landing )
{
	// Find a standing hull on the destination floor after restoring the
	// room. Loose props or a wandering resident may now occupy the mark.
	const Vector origin = entry->GetAbsOrigin();
	const Vector mins = VEC_HULL_MIN;
	const Vector maxs = VEC_HULL_MAX;
	Vector front, right;
	AngleVectors( QAngle( 0, entry->GetAbsAngles().y, 0 ), &front, &right, NULL );
	const Vector2D choices[] = {
		Vector2D( 0, 0 ), Vector2D( 40, 0 ), Vector2D( 0, 40 ), Vector2D( 0, -40 ),
		Vector2D( 40, 40 ), Vector2D( 40, -40 ), Vector2D( 80, 0 ),
		Vector2D( 72, 32 ), Vector2D( 72, -32 )
	};
	for ( int i = 0; i < ARRAYSIZE( choices ); ++i )
	{
		const Vector spot = origin + front * choices[i].x + right * choices[i].y;
		trace_t tr;
		if ( i )
		{
			// Never recover through a wall, railing or closed gate.
			const Vector lift( 0, 0, 32 );
			UTIL_TraceLine( origin + lift, spot + lift, MASK_PLAYERSOLID_BRUSHONLY, player, COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
			if ( tr.startsolid || tr.fraction < 1.0f )
				continue;
		}
		UTIL_TraceHull( spot, spot - Vector( 0, 0, 22 ), mins, maxs, MASK_PLAYERSOLID,
			player, COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
		if ( !tr.startsolid && !tr.allsolid && tr.fraction < 1.0f && tr.plane.normal.z >= 0.7f )
		{
			landing = tr.endpos + Vector( 0, 0, 0.1f );
			return true;
		}
	}
	return false;
}

static void MeridianPrintPosition( const char *event, const Vector &local, CBasePlayer *player )
{
	MeridianCell cell;
	const char *map = STRING( gpGlobals->mapname );
	if ( !cell.Load( map ) )
	{
		Msg( "[meridian] %s has no cell in scripts/meridian_cells.txt\n", map );
		return;
	}
	const float x = local.x + cell.origin.x, y = local.y + cell.origin.y;
	const CEnvWeather *weather = GetWeatherEntity();
	const CEnvTimecycle *tc = GetTimecycle();
	CBaseCombatWeapon *weapon = player ? player->GetActiveWeapon() : NULL;
	Msg( "[meridian] %s %s local=%.2f,%.2f,%.2f global=%.2f,%.2f m=%.3f,%.3f hour=%.3f preset=%d hp=%d weapon=%s\n",
		event, map, local.x, local.y, local.z, x, y, x / cell.unitsPerMeter, y / cell.unitsPerMeter,
		tc ? tc->GetTimeOfDayHours() : -1.0f, weather ? weather->GetTargetPreset() : -1,
		player ? player->GetHealth() : -1, weapon ? weapon->GetClassname() : "-" );
}

CON_COMMAND( rpm_worldpos, "Print local Hammer coordinates and City-27 position in world units and metres" )
{
	CBasePlayer *player = UTIL_GetLocalPlayer();
	if ( player )
		MeridianPrintPosition( "player", player->GetAbsOrigin(), player );
}

void CHL2RPMSaveSystem::OnServerActivatePost()
{
	if ( m_eActiveRestore == RESTORE_NONE )
		return;

	const double tStart = Plat_FloatTime();
	const bool bOldAllowPrecache = CBaseEntity::IsPrecacheAllowed();
	CBaseEntity::SetAllowPrecache( true );

	if ( m_eActiveRestore == RESTORE_SAVE_GAME )
	{
		s_CellTransition.active = false;
		// Stage 1: Restore Global & RPG state ('GLOB')
		m_PendingGlobalChunk.SeekGet( CUtlBuffer::SEEK_HEAD, 0 );
		if ( !RestoreGlobalChunk( m_PendingGlobalChunk ) )
			Warning( "[hl2rpm_save] Warning: global RPG chunk restore reported an error.\n" );

		// Stages 2..7: Restore full World, Entities, Physics, Constraints, AI, EventQueue, VScript ('WRLD')
		m_PendingWorldChunk.SeekGet( CUtlBuffer::SEEK_HEAD, 0 );
		if ( !RestoreMapState( m_PendingWorldChunk ) )
			Warning( "[hl2rpm_save] Warning: world map chunk restore reported an error.\n" );

		m_bAwaitingPlayerSpawn = true;
	}
	else if ( m_eActiveRestore == RESTORE_TRANSITION )
	{
		if ( m_bTransitionTargetWasVisited && m_PendingWorldChunk.TellMaxPut() > 0 )
		{
			m_PendingWorldChunk.SeekGet( CUtlBuffer::SEEK_HEAD, 0 );
			RestoreMapState( m_PendingWorldChunk );

			// Ensure world clock & weather on revisited map advance to the current cross-map time/weather
			if ( CEnvTimecycle *pTC = GetTimecycle() )
				pTC->OnRestore();
			if ( CEnvWeather *pW = GetWeatherEntity() )
				pW->OnRestore();
		}

		// Find target landmark on incoming map & merge FCAP_ACROSS_TRANSITION carried entities
		Vector vecNewLandmark = vec3_origin;
		bool bFoundLandmark = false;
		if ( !m_PendingLandmarkName.IsEmpty() )
		{
			for ( CBaseEntity *pLM = gEntList.FindEntityByName( NULL, m_PendingLandmarkName.Get() );
				  pLM != NULL;
				  pLM = gEntList.FindEntityByName( pLM, m_PendingLandmarkName.Get() ) )
			{
				if ( FClassnameIs( pLM, "info_landmark" ) || FClassnameIs( pLM, "info_target" ) )
				{
					vecNewLandmark = pLM->GetAbsOrigin();
					bFoundLandmark = true;
					break;
				}
			}
			// Check CK rpmlm_<landmark> fallback
			if ( !bFoundLandmark )
			{
				CFmtStr ckLandmark( "rpmlm_%s", m_PendingLandmarkName.Get() );
				if ( CBaseEntity *pCKLM = gEntList.FindEntityByName( NULL, ckLandmark.Access() ) )
				{
					vecNewLandmark = pCKLM->GetAbsOrigin();
					bFoundLandmark = true;
				}
			}
		}

		if ( bFoundLandmark && m_PendingTransitionCarried.Count() > 0 )
		{
			SpawnTransitionCarriedEntities( vecNewLandmark, m_PendingTransitionSymbols );
		}

		if ( bFoundLandmark )
		{
			m_PendingPlayerState.origin += vecNewLandmark;
		}
		if ( s_CellTransition.active && bFoundLandmark )
		{
			MeridianCell cell;
			if ( cell.Load( STRING( gpGlobals->mapname ) ) )
			{
				const Vector2D anchor( vecNewLandmark.x + cell.origin.x, vecNewLandmark.y + cell.origin.y );
				const float error = ( anchor - s_CellTransition.landmark ).Length();
				if ( error > 0.5f )
					Warning( "[meridian] %s mismatch %.2f HU, check anchors.csv\n", m_PendingLandmarkName.Get(), error );
				if ( s_CellTransition.clock && GetTimecycle() )
					GetTimecycle()->ResumeCellClock( s_CellTransition.hour, s_CellTransition.scale, s_CellTransition.dayLength );
				if ( s_CellTransition.weather && GetWeatherEntity() )
					GetWeatherEntity()->ResumeCellWeather();
				if ( !IsInteriorLink( m_PendingLandmarkName.Get() ) )
					MeridianPrintPosition( "enter", m_PendingPlayerState.origin, NULL );
			}
		}
		s_CellTransition.active = false;

		m_bAwaitingPlayerSpawn = true;
	}

	g_bHL2RPMRestoringLevel = false;
	m_ePendingMode = PENDING_NONE;

	// Hold AI frozen during loopback client connect until CServerGameClients::ClientActive
	// finishes pPlayer->Spawn() and OnClientActivePost() restores player + NPC relationships!
	CBasePlayer *pReadyPlayer = UTIL_GetLocalPlayer();
	if ( pReadyPlayer && pReadyPlayer->GetMoveType() != MOVETYPE_NONE )
	{
		OnClientActivePost( pReadyPlayer );
	}
	else if ( ConVar *pAIDisabled = g_pCVar ? g_pCVar->FindVar( "ai_disabled" ) : NULL )
	{
		if ( !pAIDisabled->GetBool() )
		{
			pAIDisabled->SetValue( 1 );
			m_bAIDisabledWaitingForPlayer = true;
		}
	}

	if ( sv_rpm_save_debug.GetBool() )
	{
		Msg( "[hl2rpm_save] World restore completed in %.1f ms (awaitingPlayer=%d)\n",
			( Plat_FloatTime() - tStart ) * 1000.0, m_bAwaitingPlayerSpawn ? 1 : 0 );
	}

	CBaseEntity::SetAllowPrecache( bOldAllowPrecache );
}

void CHL2RPMSaveSystem::OnClientActivePost( CBasePlayer *pPlayer )
{
	if ( !m_bAwaitingPlayerSpawn || !pPlayer )
		return;

	m_bAwaitingPlayerSpawn = false;

	const bool bOldAllowPrecache = CBaseEntity::IsPrecacheAllowed();
	CBaseEntity::SetAllowPrecache( true );

	// Stage restored map decals BEFORE ApplyPlayerStructToLivePlayer sends rpm_save_client_restored!
	StageResolvedDecalsForClient();

	if ( m_eActiveRestore == RESTORE_TRANSITION && IsInteriorLink( m_PendingLandmarkName.Get() ) )
	{
		CBaseEntity *entry = InteriorEntry( m_PendingLandmarkName.Get() );
		Vector point;
		if ( entry && InteriorLanding( pPlayer, entry, point ) )
		{
			m_PendingPlayerState.origin = point;
			m_PendingPlayerState.absAngles.Init( 0, entry->GetAbsAngles().y, 0 );
			m_PendingPlayerState.eyeAngles = m_PendingPlayerState.absAngles;
			if ( sv_rpm_save_debug.GetBool() )
				Msg( "[meridian] entry %s at %.1f %.1f %.1f yaw %.1f\n",
					m_PendingLandmarkName.Get(), point.x, point.y, point.z, m_PendingPlayerState.eyeAngles.y );
		}
		else
		{
			Warning( "[meridian] %s entry blocked or missing, using the local player start\n", m_PendingLandmarkName.Get() );
			m_PendingPlayerState.origin = pPlayer->GetAbsOrigin();
			m_PendingPlayerState.absAngles = pPlayer->GetAbsAngles();
			m_PendingPlayerState.eyeAngles = pPlayer->EyeAngles();
		}
		m_PendingPlayerState.velocity.Init();
		MeridianPrintPosition( "enter", m_PendingPlayerState.origin, NULL );
	}

	// 1. Restore exact saved player position, angles, health, suit, weapons, and ammo
	//    AFTER ::ClientActive -> pPlayer->Spawn() (EntSelectSpawnPoint) has completed!
	ApplyPlayerStructToLivePlayer( pPlayer, m_PendingPlayerState );

	// 2. Rebind NPC -> Player dispositions while AI is still frozen!
	//    During RestoreMapState() in ServerActivate, UTIL_GetLocalPlayer() was NULL so
	//    EHANDLE(pPlayer) inside m_Relationship resolved to NULL while m_bRPMPlayerRelation
	//    remained true, causing Combine/CP to fall back to class D_HT and attack on load.
	{
		CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
		const int nAIs = g_AI_Manager.NumAIs();
		for ( int i = 0; i < nAIs; ++i )
		{
			CAI_BaseNPC *pNPC = ppAIs[i];
			if ( !pNPC || !pNPC->IsAlive() )
				continue;

			pNPC->RemoveEntityRelationship( pPlayer );
			pNPC->ClearRPMPlayerRelation();
		}

		// Re-apply Creation Kit NPC / faction dispositions toward the live player
		RPMWorld::ReapplyPlayerRelationsOnRestore();

		// Re-apply any per-NPC player relationship overrides saved in 'RPMPlayerRels'
		// (e.g. if the player had previously provoked or befriended a specific NPC)
		for ( int i = 0; i < m_PendingPlayerRelations.Count(); ++i )
		{
			const PendingPlayerRelation_t &pr = m_PendingPlayerRelations[i];
			CAI_BaseNPC *pNPC = dynamic_cast<CAI_BaseNPC *>( pr.hNPC.Get() );
			if ( pNPC && pNPC->IsAlive() )
			{
				pNPC->AddEntityRelationship( pPlayer, (Disposition_t)pr.disposition, pr.priority );
				pNPC->SetRPMPlayerRelation();
			}
		}

		// Ensure non-hostile NPCs do not retain a stale combat target on the player
		for ( int i = 0; i < nAIs; ++i )
		{
			CAI_BaseNPC *pNPC = ppAIs[i];
			if ( !pNPC || !pNPC->IsAlive() )
				continue;
			const Disposition_t disp = pNPC->IRelationType( pPlayer );
			if ( disp != D_HT && disp != D_FR && pNPC->GetEnemy() == pPlayer )
			{
				pNPC->SetEnemy( NULL );
			}
		}
	}

	CBaseEntity::SetAllowPrecache( bOldAllowPrecache );

	// 3. Now that player state and NPC dispositions are 100% bound, unfreeze AI!
	if ( m_bAIDisabledWaitingForPlayer )
	{
		if ( ConVar *pAIDisabled = g_pCVar ? g_pCVar->FindVar( "ai_disabled" ) : NULL )
			pAIDisabled->SetValue( 0 );
		m_bAIDisabledWaitingForPlayer = false;
	}

	if ( m_eActiveRestore == RESTORE_TRANSITION )
	{
		if ( !m_PendingLandmarkName.IsEmpty() )
			RPMWorld::NoteArrival( m_PendingLandmarkName.Get() );
		m_nPostTransitionAutoSaveTicks = 12; // ~180 ms after arrival so client renders 1 frame for thumbnail
	}

	// Commit arrival once the player is live. A slot load never replays
	// an arrival event, including the autosave taken immediately after it.
	const bool crossing = m_eActiveRestore == RESTORE_TRANSITION && IsInteriorLink( m_PendingLandmarkName.Get() );
	m_eActiveRestore = RESTORE_NONE;
	const int arrival = s_CellTransition.arrivalMinute;
	s_CellTransition.arrivalMinute = 0;
	m_PendingGlobalChunk.Purge();
	m_PendingWorldChunk.Purge();
	m_PendingTransitionCarried.RemoveAll();
	m_PendingPlayerRelations.RemoveAll();
	if ( crossing )
		RPMLogic::NoteArrival( pPlayer, m_PendingLandmarkName.Get(), arrival );
}

void CHL2RPMSaveSystem::FrameUpdatePostEntityThink()
{
	FinishSnapshot( false );
	const double now = Plat_FloatTime();
	if ( m_flLastPlaytimeStamp > 0.0 && engine && !engine->IsPaused() )
	{
		const double dt = clamp( now - m_flLastPlaytimeStamp, 0.0, 0.25 );
		m_flAccumulatedPlaytimeSec += (float)dt;
	}
	m_flLastPlaytimeStamp = now;

	// Fallback if player became active without ClientActive firing first
	if ( m_bAwaitingPlayerSpawn )
	{
		CBasePlayer *pPlayer = UTIL_GetLocalPlayer();
		if ( pPlayer && pPlayer->GetMoveType() != MOVETYPE_NONE )
			OnClientActivePost( pPlayer );
	}

	// Post-transition automatic save
	if ( m_nPostTransitionAutoSaveTicks >= 0 )
	{
		if ( --m_nPostTransitionAutoSaveTicks < 0 )
		{
			if ( CBasePlayer *pPlayer = UTIL_GetLocalPlayer() )
			{
				if ( pPlayer->IsAlive() )
					PerformAutoSave( false );
			}
		}
	}
}

//-----------------------------------------------------------------------------
// Global & RPG State Serialization ('GLOB')
//-----------------------------------------------------------------------------
bool CHL2RPMSaveSystem::WriteGlobalChunk( CUtlBuffer &outBuf )
{
	CRPMStringSymbolTable syms;
	CUtlBuffer payload;
	CHL2RPMSaveAdapter save( &payload, &syms, &m_LastWorldRemap );

	// 1. Playtime & GlobalEntity list
	payload.PutFloat( m_flAccumulatedPlaytimeSec );
	const int nGlobals = GlobalEntity_GetNumGlobals();
	payload.PutInt( nGlobals );
	for ( int i = 0; i < nGlobals; ++i )
	{
		save.WriteString( GlobalEntity_GetName( i ) );
		save.WriteString( GlobalEntity_GetMap( i ) );
		const int st = (int)GlobalEntity_GetState( i );
		const int ctr = GlobalEntity_GetCounter( i );
		payload.PutInt( st );
		payload.PutInt( ctr );
	}

	// 2. Cross-level World Clock & Weather (persists even when saved inside an interior map!)
	bool bClockValid = false;
	float flHours = 12.0f, flScale = 10.0f, flDayLen = 8640.0f;
	WorldClock_GetSnapshot( bClockValid, flHours, flScale, flDayLen );
	payload.PutUnsignedChar( bClockValid ? 1u : 0u );
	payload.PutFloat( flHours );
	payload.PutFloat( flScale );
	payload.PutFloat( flDayLen );

	bool bWeatherValid = false, bWeatherAuto = true;
	int iWeatherPreset = 0;
	float flWindYaw = 0.0f, flSecToNext = 0.0f;
	WorldWeather_GetSnapshot( bWeatherValid, iWeatherPreset, bWeatherAuto, flWindYaw, flSecToNext );
	payload.PutUnsignedChar( bWeatherValid ? 1u : 0u );
	payload.PutInt( iWeatherPreset );
	payload.PutUnsignedChar( bWeatherAuto ? 1u : 0u );
	payload.PutFloat( flWindYaw );
	payload.PutFloat( flSecToNext );

	// 3. RPMState (KeyValues master RPG tree), Quests, Inventory, Dialog, ResponseSystem, Achievements
	ISaveRestoreBlockHandler *pHandlers[] =
	{
		GetRPMStateSaveRestoreBlockHandler(),
		GetDialogSaveRestoreBlockHandler(),
		GetDefaultResponseSystemSaveRestoreBlockHandler(),
		GetAchievementSaveRestoreBlockHandler(),
	};

	for ( int i = 0; i < ARRAYSIZE( pHandlers ); ++i )
	{
		ISaveRestoreBlockHandler *pH = pHandlers[i];
		save.StartBlock( pH ? pH->GetBlockName() : "Empty" );
		if ( pH )
		{
			pH->PreSave( NULL );
			pH->WriteSaveHeaders( &save );
			pH->Save( &save );
			pH->PostSave();
		}
		save.EndBlock();
	}

	save.StartBlock( "HL2RPMQuests" );
	QuestSystem().SaveState( &save );
	save.EndBlock();

	save.StartBlock( "HL2RPMInventory" );
	InventorySystem::SaveInventoryState( &save );
	save.EndBlock();

	// Write symbol table + payload into outBuf
	syms.Serialize( outBuf );
	const uint32 payloadLen = (uint32)payload.TellMaxPut();
	outBuf.PutUnsignedInt( payloadLen );
	if ( payloadLen > 0 )
		outBuf.Put( payload.Base(), (int)payloadLen );
	return true;
}

bool CHL2RPMSaveSystem::RestoreGlobalChunk( CUtlBuffer &inBuf )
{
	CRPMStringSymbolTable syms;
	if ( !syms.Deserialize( inBuf ) )
		return false;

	if ( inBuf.GetBytesRemaining() < (int)sizeof( uint32 ) )
		return false;
	const uint32 payloadLen = inBuf.GetUnsignedInt();
	if ( payloadLen > (uint32)inBuf.GetBytesRemaining() )
		return false;

	CUtlBuffer payload( inBuf.PeekGet(), (int)payloadLen, CUtlBuffer::READ_ONLY );
	inBuf.SeekGet( CUtlBuffer::SEEK_CURRENT, (int)payloadLen );

	CHL2RPMRestoreAdapter restore( &payload, &syms, &m_LastWorldRemap );
	restore.SetTimeRebase( gpGlobals->curtime, gpGlobals->curtime, gpGlobals->tickcount, gpGlobals->tickcount );

	m_flAccumulatedPlaytimeSec = payload.GetFloat();

	ResetGlobalState();
	const int nGlobals = payload.GetInt();
	for ( int i = 0; i < nGlobals; ++i )
	{
		char szName[128], szMap[64];
		restore.ReadString( szName, sizeof( szName ), 0 );
		restore.ReadString( szMap, sizeof( szMap ), 0 );
		const int st = payload.GetInt();
		const int ctr = payload.GetInt();
		const int idx = GlobalEntity_Add( szName, szMap, (GLOBALESTATE)st );
		GlobalEntity_SetCounter( idx, ctr );
	}

	const bool bClockValid = payload.GetUnsignedChar() != 0;
	const float flHours = payload.GetFloat();
	const float flScale = payload.GetFloat();
	const float flDayLen = payload.GetFloat();
	WorldClock_SetSnapshot( bClockValid, flHours, flScale, flDayLen );

	const bool bWeatherValid = payload.GetUnsignedChar() != 0;
	const int iWeatherPreset = payload.GetInt();
	const bool bWeatherAuto = payload.GetUnsignedChar() != 0;
	const float flWindYaw = payload.GetFloat();
	const float flSecToNext = payload.GetFloat();
	WorldWeather_SetSnapshot( bWeatherValid, iWeatherPreset, bWeatherAuto, flWindYaw, flSecToNext );

	ISaveRestoreBlockHandler *pHandlers[] =
	{
		GetRPMStateSaveRestoreBlockHandler(),
		GetDialogSaveRestoreBlockHandler(),
		GetDefaultResponseSystemSaveRestoreBlockHandler(),
		GetAchievementSaveRestoreBlockHandler(),
	};

	for ( int i = 0; i < ARRAYSIZE( pHandlers ); ++i )
	{
		ISaveRestoreBlockHandler *pH = pHandlers[i];
		restore.StartBlock();
		if ( pH )
		{
			pH->PreRestore();
			pH->ReadRestoreHeaders( &restore );
			pH->Restore( &restore, false );
			pH->PostRestore();
		}
		restore.EndBlock();
	}

	restore.StartBlock();
	QuestSystem().RestoreState( &restore );
	restore.EndBlock();

	restore.StartBlock();
	InventorySystem::RestoreInventoryState( &restore );
	restore.EndBlock();

	return true;
}

//-----------------------------------------------------------------------------
// Entity classification & filtering for map snapshots
//-----------------------------------------------------------------------------
bool CHL2RPMSaveSystem::ShouldSkipMapEntityOnSave( CBaseEntity *pEnt )
{
	if ( !pEnt || pEnt->IsMarkedForDeletion() )
		return true;
	if ( pEnt->IsWorld() || pEnt->IsPlayer() )
		return true;
	if ( pEnt->ObjectCaps() & FCAP_DONT_SAVE )
		return true;
	if ( dynamic_cast<CGameRulesProxy *>( pEnt ) != NULL )
		return true;

	const char *pszClass = pEnt->GetClassname();
	if ( !pszClass || !pszClass[0] )
		return true;

	// Skip transient client/player/helper/singleton entities recreated automatically on every CWorld::Precache or parent Activate()
	if ( !Q_stricmp( pszClass, "predicted_viewmodel" ) ||
		 !Q_stricmp( pszClass, "viewmodel" ) ||
		 !Q_stricmp( pszClass, "hand_viewmodel" ) ||
		 !Q_stricmp( pszClass, "entity_blocker" ) ||
		 !Q_stricmp( pszClass, "spotlight_end" ) ||
		 !Q_stricmp( pszClass, "info_node_link" ) ||
		 !Q_stricmp( pszClass, "player_manager" ) ||
		 !Q_stricmp( pszClass, "team_manager" ) ||
		 !Q_stricmp( pszClass, "vote_controller" ) ||
		 !Q_stricmp( pszClass, "bodyque" ) ||
		 !Q_stricmp( pszClass, "hl2_gamerules" ) ||
		 !Q_stricmp( pszClass, "singleplay_gamerules" ) ||
		 !Q_stricmp( pszClass, "multiplay_gamerules" ) ||
		 !Q_stricmp( pszClass, "soundent" ) ||
		 !Q_stricmp( pszClass, "ai_network" ) ||
		 !Q_stricmp( pszClass, "event_queue_saveload_proxy" ) ||
		 !Q_stricmp( pszClass, "rpm_seat_actor" ) ||
		 !Q_stricmp( pszClass, "scene_manager" ) )
	{
		return true;
	}

	// Among pre-BSP entities spawned during CWorld::Precache, ONLY CDeferredManagerServer's
	// auto-converted lights/sky/weather (skipped on restore via g_bHL2RPMRestoringLevel)
	// should be saved as dynamic entities; all other pre-BSP singletons recreate themselves.
	if ( HL2RPMSaveSystem()->m_PreParseEntityPtrs.HasElement( reinterpret_cast<uintptr_t>( pEnt ) ) )
	{
		if ( Q_stricmp( pszClass, "light_deferred" ) != 0 &&
			 // Static lamp entities retire after packing. Revisited maps
			 // restore this container instead of rerunning BSP conversion.
			 Q_stricmp( pszClass, "deferred_light_container" ) != 0 &&
			 Q_stricmp( pszClass, "light_deferred_global" ) != 0 &&
			 Q_stricmp( pszClass, "env_timecycle" ) != 0 &&
			 Q_stricmp( pszClass, "env_weather" ) != 0 )
		{
			return true;
		}
	}

	// Skip weapons/wearables currently owned by the local player (saved in 'PLYR' chunk!)
	if ( CBaseEntity *pOwner = pEnt->GetOwnerEntity() )
	{
		if ( pOwner->IsPlayer() && ( dynamic_cast<CBaseCombatWeapon *>( pEnt ) != NULL ) )
			return true;
	}
	if ( CBaseCombatWeapon *pWep = dynamic_cast<CBaseCombatWeapon *>( pEnt ) )
	{
		if ( pWep->GetOwner() && pWep->GetOwner()->IsPlayer() )
			return true;
	}

	return false;
}

RPMDynamicSpawnTier_t CHL2RPMSaveSystem::ClassifyDynamicSpawnTier( CBaseEntity *pEnt )
{
	if ( dynamic_cast<CPhysConstraint *>( pEnt ) != NULL ||
		 Q_strnicmp( pEnt->GetClassname(), "phys_", 5 ) == 0 )
	{
		return RPM_SPAWNTIER_CONSTRAINTS;
	}
	if ( pEnt->MyNPCPointer() != NULL || !Q_stricmp( pEnt->GetClassname(), "rpm_spawner" ) )
	{
		return RPM_SPAWNTIER_NPCS;
	}
	if ( dynamic_cast<CBaseCombatWeapon *>( pEnt ) != NULL )
	{
		return RPM_SPAWNTIER_WEAPONS;
	}
	if ( !Q_strnicmp( pEnt->GetClassname(), "prop_", 5 ) ||
		 !Q_stricmp( pEnt->GetClassname(), "physics_prop_ragdoll" ) ||
		 !Q_stricmp( pEnt->GetClassname(), "loot_container" ) ||
		 !Q_stricmp( pEnt->GetClassname(), "rpm_item" ) ||
		 !Q_stricmp( pEnt->GetClassname(), "rpm_terminal" ) )
	{
		return RPM_SPAWNTIER_PROPS_ITEMS;
	}
	return RPM_SPAWNTIER_ANCHOR_ENV;
}

// A sliding shutter can move with its frame between revisions. Use the
// *new* travel limits, owner and lock difficulty. Do not replay I/O or
// sounds. A checkpoint taken in flight settles at the intended stop.
static bool RestoreShiftedSlider( CBaseEntity *target, const RPMCheckpoint::Door &saved )
{
	CBaseDoor *shutter = dynamic_cast<CBaseDoor *>( target );
	if ( !shutter || shutter->IsRotatingDoor() || shutter->GetMoveParent() ||
		 !shutter->HasSpawnFlags( SF_DOOR_NO_AUTO_RETURN ) )
		return false;
	const bool open = saved.state == TS_AT_TOP || saved.state == TS_GOING_UP;
	if ( !open && saved.state != TS_AT_BOTTOM && saved.state != TS_GOING_DOWN )
		return false;
	shutter->m_bLocked = saved.locked;
	shutter->m_toggle_state = open ? TS_AT_TOP : TS_AT_BOTTOM;
	shutter->SetToggleState( shutter->m_toggle_state );
	shutter->UpdateAreaPortals( open );
	if ( sv_rpm_save_debug.GetBool() )
		Msg( "[hl2rpm_save] Refit shutter %s, open=%d locked=%d\n", saved.name, (int)open, (int)saved.locked );
	return true;
}

CBaseEntity *CHL2RPMSaveSystem::MatchInitialBSPEntity(
	const RPMEntityMatchKey_t &key,
	const CRPMStringSymbolTable &syms,
	CUtlVector<bool> &usedMask,
	const RPMCheckpoint::Door *door, bool *rehung, const char *brushName )
{
	const char *pszClass = syms.GetString( key.classnameSym );
	const char *pszModel = syms.GetString( key.initialModelSym );

	// A door is a fixed map fixture. A generated Hammer ID can be reused
	// by a different door after a rebuild. Match the original anchor and
	// model first, then allow only a unique named match to move a hinge.
	// Tombstones have no name and cannot remove a relocated fixture.
	if ( !Q_stricmp( pszClass, "prop_door_rotating" ) )
	{
		int same = -1, named = -1, names = 0;
		for ( int i = 0; i < m_InitialBSPEntities.Count(); ++i )
		{
			const InitialBSPEntry_t &cand = m_InitialBSPEntities[i];
			CBaseEntity *entity = cand.hEntity.Get();
			if ( !entity || Q_stricmp( cand.classname.Get(), pszClass ) ||
				 Q_stricmp( cand.initialModel.Get(), pszModel ) )
				continue;
			if ( door )
			{
				if ( entity->GetEntityName() == NULL_STRING || Q_stricmp( STRING( entity->GetEntityName() ), door->name ) )
					continue;
				++names;
				named = i;
			}
			if ( usedMask[i] || abs( cand.qOriginX - key.qOriginX ) > 2 ||
				 abs( cand.qOriginY - key.qOriginY ) > 2 || abs( cand.qOriginZ - key.qOriginZ ) > 2 )
				continue;
			if ( same < 0 || i == key.spawnOrderIndex )
				same = i;
			if ( key.hammerId && cand.hammerId == key.hammerId )
			{
				same = i;
				break;
			}
		}
		if ( same >= 0 )
		{
			usedMask[same] = true;
			return m_InitialBSPEntities[same].hEntity.Get();
		}
		if ( !door || !rehung || names != 1 || usedMask[named] )
			return NULL;
		CBasePropDoor *target = dynamic_cast<CBasePropDoor *>( m_InitialBSPEntities[named].hEntity.Get() );
		if ( !target || !target->RestoreRehungDoor( door->state, door->locked, door->backward ) )
			return NULL;
		*rehung = true;
		usedMask[named] = true;
		if ( sv_rpm_save_debug.GetBool() )
			Msg( "[hl2rpm_save] Rehung door %s, state=%d locked=%d\n", door->name, door->state, (int)door->locked );
		return target;
	}

	// The City 27 tools renumber entities and inline brush models on a new
	// compile. A reused Hammer ID may now identify an entirely different
	// kitchen, bed, or trigger. Use initial placement, never the position
	// of the object when saved (e.g. a chair the player carried upstairs).
	if ( !Q_strnicmp( STRING( gpGlobals->mapname ), "c27_", 4 ) )
	{
		const bool brush = pszModel[0] == '*';
		const bool slider = door && !Q_stricmp( pszClass, "func_door" );
		const bool dressing = !Q_stricmp( pszClass, "prop_dynamic" ) || !Q_stricmp( pszClass, "prop_dynamic_override" );
		int best = -1, bestScore = -1, named = -1, names = 0;
		bool ambiguous = false;
		for ( int i = 0; i < m_InitialBSPEntities.Count(); ++i )
		{
			const InitialBSPEntry_t &cand = m_InitialBSPEntities[i];
			if ( !cand.hEntity.Get() || Q_stricmp( cand.classname.Get(), pszClass ) )
				continue;

			const bool sameModel = !Q_stricmp( cand.initialModel.Get(), pszModel );
			const bool sameID = key.hammerId && key.hammerId == cand.hammerId;
			if ( brush )
			{
				if ( cand.initialModel.Get()[0] != '*' )
					continue;
				if ( brushName )
				{
					const string_t name = cand.hEntity->GetEntityName();
					if ( name == NULL_STRING || Q_stricmp( STRING( name ), brushName ) )
						continue;
					++names;
					named = i;
				}
				// An unnamed trigger at the origin has no spatial identity.
				// Require the original indices before using a tombstone.
				else if ( !key.qOriginX && !key.qOriginY && !key.qOriginZ && !( sameID && sameModel ) )
					continue;
			}
			else if ( !sameModel )
				continue;

			// Count all names before checking usage. Consuming one leaf of
			// a double door cannot make its partner a unique shifted target.
			if ( usedMask[i] )
				continue;
			if ( slider && door->haveEnd )
			{
				// A stop may move while the closed position remains fixed.
				// Replaying the old destination can bury the handle in a wall.
				CBaseDoor *shutter = dynamic_cast<CBaseDoor *>( cand.hEntity.Get() );
				if ( shutter && shutter->HasSpawnFlags( SF_DOOR_NO_AUTO_RETURN ) &&
					 !shutter->GetMoveParent() && !VectorsAreEqual( shutter->m_vecPosition2,
						Vector( door->slideEnd[0], door->slideEnd[1], door->slideEnd[2] ), 0.01f ) )
					continue;
			}

			// Preserve sub-unit placement edits on anonymous fixed dressing.
			// Props the player can move still match at their original anchor.
			const bool fixed = dressing && cand.hEntity->GetEntityName() == NULL_STRING &&
				!cand.hEntity->GetMoveParent();
			const int score = RPMCheckpoint::FixtureScore( key.qOriginX, key.qOriginY, key.qOriginZ,
				cand.qOriginX, cand.qOriginY, cand.qOriginZ, sameID, i == key.spawnOrderIndex, fixed || slider );
			if ( score < 0 )
				continue;
			if ( score > bestScore )
			{
				best = i;
				bestScore = score;
				ambiguous = false;
			}
			else if ( score == bestScore )
				ambiguous = true;
		}
		if ( best < 0 && slider && rehung && names == 1 && !usedMask[named] &&
			 RestoreShiftedSlider( m_InitialBSPEntities[named].hEntity.Get(), *door ) )
		{
			*rehung = true;
			usedMask[named] = true;
			return m_InitialBSPEntities[named].hEntity.Get();
		}
		if ( best < 0 || ambiguous )
			return NULL;
		usedMask[best] = true;
		const InitialBSPEntry_t &match = m_InitialBSPEntities[best];
		if ( brush && sv_rpm_save_debug.GetBool() && Q_stricmp( pszModel, match.initialModel.Get() ) )
			Msg( "[hl2rpm_save] Rebound brush %s %s %s -> %s\n", pszClass, brushName ? brushName : "", pszModel, match.initialModel.Get() );
		return match.hEntity.Get();
	}

	// Pass 1: Exact HammerID + classname match
	if ( key.hammerId != 0 )
	{
		for ( int i = 0; i < m_InitialBSPEntities.Count(); ++i )
		{
			if ( usedMask[i] )
				continue;
			const InitialBSPEntry_t &cand = m_InitialBSPEntities[i];
			if ( cand.hammerId == key.hammerId && cand.hEntity.Get() != NULL &&
				 !Q_stricmp( cand.classname.Get(), pszClass ) )
			{
				usedMask[i] = true;
				return cand.hEntity.Get();
			}
		}
	}

	// Pass 2: Exact spawnOrderIndex + classname + initialModel + quantized origin
	if ( key.spawnOrderIndex >= 0 && key.spawnOrderIndex < m_InitialBSPEntities.Count() && !usedMask[key.spawnOrderIndex] )
	{
		const InitialBSPEntry_t &cand = m_InitialBSPEntities[key.spawnOrderIndex];
		if ( cand.hEntity.Get() != NULL &&
			 !Q_stricmp( cand.classname.Get(), pszClass ) &&
			 !Q_stricmp( cand.initialModel.Get(), pszModel ) &&
			 abs( cand.qOriginX - key.qOriginX ) <= 2 &&
			 abs( cand.qOriginY - key.qOriginY ) <= 2 &&
			 abs( cand.qOriginZ - key.qOriginZ ) <= 2 )
		{
			usedMask[key.spawnOrderIndex] = true;
			return cand.hEntity.Get();
		}
	}

	// Pass 3: Scan all unused initial BSP entities by classname + model + quantized initial origin
	for ( int i = 0; i < m_InitialBSPEntities.Count(); ++i )
	{
		if ( usedMask[i] )
			continue;
		const InitialBSPEntry_t &cand = m_InitialBSPEntities[i];
		if ( cand.hEntity.Get() != NULL &&
			 !Q_stricmp( cand.classname.Get(), pszClass ) &&
			 !Q_stricmp( cand.initialModel.Get(), pszModel ) &&
			 abs( cand.qOriginX - key.qOriginX ) <= 2 &&
			 abs( cand.qOriginY - key.qOriginY ) <= 2 &&
			 abs( cand.qOriginZ - key.qOriginZ ) <= 2 )
		{
			usedMask[i] = true;
			return cand.hEntity.Get();
		}
	}

	return NULL;
}

//-----------------------------------------------------------------------------
// Full Per-Map World State Serialization ('WRLD' / .rpmhl1)
//-----------------------------------------------------------------------------
bool CHL2RPMSaveSystem::WriteCurrentMapState( CUtlBuffer &outBuf, const CUtlVector<EHANDLE> *pExcludeCarried,
	RPMWorldParts *separate )
{
	const double startWrite = Plat_FloatTime();
	HL2RPMSavePhysics::ForceDropPlayerCarriedObjects();

	CRPMStringSymbolTable syms;
	m_LastWorldRemap.Reset();

	// Map InitialBSPEntities by live CBaseEntity* for O(1) lookup, and collect tombstones
	CUtlMap<uintptr_t, int> liveBSPMap( DefLessFunc( uintptr_t ) );
	CUtlVector<RPMEntityMatchKey_t> tombstones;

	for ( int i = 0; i < m_InitialBSPEntities.Count(); ++i )
	{
		const InitialBSPEntry_t &bsp = m_InitialBSPEntities[i];
		CBaseEntity *pLive = bsp.hEntity.Get();
		bool bExcludedForTransition = false;
		if ( pLive && pExcludeCarried )
		{
			for ( int e = 0; e < pExcludeCarried->Count(); ++e )
			{
				if ( ( *pExcludeCarried )[e].Get() == pLive )
				{
					bExcludedForTransition = true;
					break;
				}
			}
		}

		if ( !pLive || pLive->IsMarkedForDeletion() || bExcludedForTransition )
		{
			RPMEntityMatchKey_t tk;
			tk.hammerId = bsp.hammerId;
			tk.spawnOrderIndex = bsp.spawnOrderIndex;
			tk.qOriginX = bsp.qOriginX;
			tk.qOriginY = bsp.qOriginY;
			tk.qOriginZ = bsp.qOriginZ;
			tk.classnameSym = syms.FindOrAdd( bsp.classname.Get() );
			tk.initialModelSym = syms.FindOrAdd( bsp.initialModel.Get() );
			tombstones.AddToTail( tk );
		}
		else
		{
			liveBSPMap.InsertOrReplace( reinterpret_cast<uintptr_t>( pLive ), i );
		}
	}

	struct PendingEntSave_t
	{
		uint32					persistId;
		CBaseEntity				*pEnt;
		RPMEntityKind_t			kind;
		RPMDynamicSpawnTier_t	tier;
		int						bspIndex;
	};

	CUtlVector<PendingEntSave_t> saveList;
	CUtlVector<PendingEntSave_t> tierBuckets[RPM_SPAWNTIER_COUNT];

	// PersistId 0: worldspawn
	if ( CBaseEntity *pWorld = GetWorldEntity() )
	{
		PendingEntSave_t ws = { RPM_PERSIST_ID_WORLD, pWorld, RPM_ENTKIND_WORLDSPAWN, RPM_SPAWNTIER_ANCHOR_ENV, -1 };
		saveList.AddToTail( ws );
		m_LastWorldRemap.RegisterSaveEntity( pWorld, RPM_PERSIST_ID_WORLD );
	}

	// Partition surviving BSP entities vs dynamically spawned entities (sorted into 5 dependency tiers)
	uint32 nextPersistId = 1u;
	for ( CBaseEntity *pEnt = gEntList.FirstEnt(); pEnt != NULL; pEnt = gEntList.NextEnt( pEnt ) )
	{
		if ( ShouldSkipMapEntityOnSave( pEnt ) )
			continue;

		if ( pExcludeCarried )
		{
			bool bSkip = false;
			for ( int e = 0; e < pExcludeCarried->Count(); ++e )
			{
				if ( ( *pExcludeCarried )[e].Get() == pEnt )
				{
					bSkip = true;
					break;
				}
			}
			if ( bSkip )
				continue;
		}

		unsigned short bspMapIdx = liveBSPMap.Find( reinterpret_cast<uintptr_t>( pEnt ) );
		if ( bspMapIdx != liveBSPMap.InvalidIndex() )
		{
			PendingEntSave_t item;
			item.persistId = nextPersistId++;
			item.pEnt = pEnt;
			item.kind = RPM_ENTKIND_BSP_ORIGINAL;
			item.tier = RPM_SPAWNTIER_ANCHOR_ENV;
			item.bspIndex = liveBSPMap.Element( bspMapIdx );
			saveList.AddToTail( item );
			m_LastWorldRemap.RegisterSaveEntity( pEnt, item.persistId );
		}
		else
		{
			PendingEntSave_t item;
			item.persistId = 0; // assigned in tier order below
			item.pEnt = pEnt;
			item.kind = RPM_ENTKIND_DYNAMIC_SPAWNED;
			item.tier = ClassifyDynamicSpawnTier( pEnt );
			item.bspIndex = -1;
			tierBuckets[item.tier].AddToTail( item );
		}
	}

	for ( int t = 0; t < RPM_SPAWNTIER_COUNT; ++t )
	{
		for ( int k = 0; k < tierBuckets[t].Count(); ++k )
		{
			PendingEntSave_t item = tierBuckets[t][k];
			item.persistId = nextPersistId++;
			saveList.AddToTail( item );
			m_LastWorldRemap.RegisterSaveEntity( item.pEnt, item.persistId );
		}
	}

	const double startEntities = Plat_FloatTime();
	// Serialize entity records into entBuf
	CUtlBuffer entBuf;
	CUtlVector<RPMSavePhysicsTarget_t> physTargets;
	physTargets.EnsureCapacity( saveList.Count() );
	// Reuse the binary buffer and ISave adapter across this entity table.
	// In particular CGameSaveRestoreInfo constructs a 1024-bucket index.
	// The adapter keeps all offsets relative to the current entity.
	CHL2RPMSaveAdapter entSave( &entBuf, &syms, &m_LastWorldRemap );
	entBuf.EnsureCapacity( Min( saveList.Count(), 8192 ) * 3072 );

	for ( int i = 0; i < saveList.Count(); ++i )
	{
		const PendingEntSave_t &item = saveList[i];
		CBaseEntity *pEnt = item.pEnt;

		pEnt->CalcAbsolutePosition();
		(void)pEnt->GetAbsVelocity();

		entBuf.PutUnsignedInt( item.persistId );
		entBuf.PutUnsignedChar( (uint8)item.kind );
		entBuf.PutUnsignedChar( (uint8)item.tier );

		if ( item.kind == RPM_ENTKIND_BSP_ORIGINAL )
		{
			const InitialBSPEntry_t &bsp = m_InitialBSPEntities[item.bspIndex];
			RPMEntityMatchKey_t mk;
			mk.hammerId = bsp.hammerId;
			mk.spawnOrderIndex = bsp.spawnOrderIndex;
			mk.qOriginX = bsp.qOriginX;
			mk.qOriginY = bsp.qOriginY;
			mk.qOriginZ = bsp.qOriginZ;
			mk.classnameSym = syms.FindOrAdd( bsp.classname.Get() );
			mk.initialModelSym = syms.FindOrAdd( bsp.initialModel.Get() );
			entBuf.Put( &mk, sizeof( mk ) );
		}
		else if ( item.kind == RPM_ENTKIND_DYNAMIC_SPAWNED )
		{
			// Essential spawn header so DispatchSpawn() creates the exact model, ragdoll, physics & keys
			entBuf.PutUnsignedInt( syms.FindOrAdd( pEnt->GetClassname() ) );
			entBuf.PutUnsignedInt( syms.FindOrAdd( pEnt->GetModelName() != NULL_STRING ? STRING( pEnt->GetModelName() ) : "" ) );
			entBuf.PutUnsignedInt( syms.FindOrAdd( pEnt->GetEntityName() != NULL_STRING ? STRING( pEnt->GetEntityName() ) : "" ) );
			entBuf.PutInt( pEnt->GetSpawnFlags() );
			const Vector &orig = pEnt->GetAbsOrigin();
			const QAngle &ang = pEnt->GetAbsAngles();
			entBuf.Put( &orig, sizeof( Vector ) );
			entBuf.Put( &ang, sizeof( QAngle ) );

			int skin = 0, body = 0;
			if ( CBaseAnimating *pAnim = pEnt->GetBaseAnimating() )
			{
				skin = pAnim->m_nSkin;
				body = pAnim->m_nBody;
			}
			entBuf.PutInt( skin );
			entBuf.PutInt( body );
		}

		// Serialize entity datamap via virtual pEnt->Save(entSave)
		const int lengthOffset = entBuf.TellPut();
		entBuf.PutUnsignedInt( 0u );
		entSave.BeginEntity( pEnt );
		entSave.SetSavedTimeBase( gpGlobals->curtime, gpGlobals->tickcount );
		pEnt->Save( entSave );

		if ( !entSave.EndEntity() )
		{
			Warning( "[hl2rpm_save] Invalid entity data for %s. Checkpoint cancelled.\n", pEnt->GetClassname() );
			return false;
		}
		const uint32 blobLen = (uint32)( entBuf.TellPut() - lengthOffset - sizeof( uint32 ) );
		memcpy( static_cast<byte *>( entBuf.Base() ) + lengthOffset, &blobLen, sizeof( blobLen ) );

		if ( item.kind != RPM_ENTKIND_WORLDSPAWN )
		{
			RPMSavePhysicsTarget_t pt = { item.persistId, pEnt, item.kind == RPM_ENTKIND_DYNAMIC_SPAWNED };
			physTargets.AddToTail( pt );
		}
	}

	const double startPhysics = Plat_FloatTime();
	// Physics & Constraints block
	CUtlBuffer physBuf;
	HL2RPMSavePhysics::WritePhysicsBlock( physBuf, physTargets, false, vec3_origin );
	const double startCallbacks = Plat_FloatTime();

	// AI block (Squads + Enemies + Templates)
	CUtlBuffer aiBuf;
	{
		CHL2RPMSaveAdapter aiSave( &aiBuf, &syms, &m_LastWorldRemap );
		ISaveRestoreBlockHandler *pAI = GetAISaveRestoreBlockHandler();
		aiSave.StartBlock( "AI" );
		if ( pAI )
		{
			pAI->PreSave( NULL );
			pAI->WriteSaveHeaders( &aiSave );
			pAI->Save( &aiSave );
			pAI->PostSave();
		}
		aiSave.EndBlock();

		ISaveRestoreBlockHandler *pTemplates = GetTemplateSaveRestoreBlockHandler();
		aiSave.StartBlock( "Templates" );
		if ( pTemplates )
		{
			pTemplates->PreSave( NULL );
			pTemplates->WriteSaveHeaders( &aiSave );
			pTemplates->Save( &aiSave );
			pTemplates->PostSave();
		}
		aiSave.EndBlock();
	}

	// EventQueue block
	CUtlBuffer evBuf;
	{
		CHL2RPMSaveAdapter evSave( &evBuf, &syms, &m_LastWorldRemap );
		evSave.SetSavedTimeBase( gpGlobals->curtime, gpGlobals->tickcount );
		ISaveRestoreBlockHandler *pEV = GetEventQueueSaveRestoreBlockHandler();
		evSave.StartBlock( "EventQueue" );
		if ( pEV )
		{
			pEV->PreSave( NULL );
			pEV->WriteSaveHeaders( &evSave );
			pEV->Save( &evSave );
			pEV->PostSave();
		}
		evSave.EndBlock();

		// Optional Phase 2C registered map callbacks (e.g. RPMLogic::s_Pending, g_DroppedAmmoMap)
		const uint32 nExtra = (uint32)m_ExtraMapCallbacks.Count();
		evBuf.PutUnsignedInt( nExtra );
		for ( uint32 x = 0; x < nExtra; ++x )
		{
			evSave.StartBlock( m_ExtraMapCallbacks[(int)x].tag.Get() );
			if ( m_ExtraMapCallbacks[(int)x].fnSave )
				m_ExtraMapCallbacks[(int)x].fnSave( &evSave );
			evSave.EndBlock();
		}
	}

	// VScript block
	CUtlBuffer vsBuf;
	{
		CHL2RPMSaveAdapter vsSave( &vsBuf, &syms, &m_LastWorldRemap );
		ISaveRestoreBlockHandler *pVS = GetVScriptSaveRestoreBlockHandler();
		vsSave.StartBlock( "VScriptServer" );
		if ( pVS )
		{
			pVS->PreSave( NULL );
			pVS->WriteSaveHeaders( &vsSave );
			pVS->Save( &vsSave );
			pVS->PostSave();
		}
		vsSave.EndBlock();
	}

	// Symbol table buffer
	CUtlBuffer symBuf;
	syms.Serialize( symBuf );

	const double startAssemble = Plat_FloatTime();
	// Assemble RPMMapStateHeader_t + sections
	RPMMapStateHeader_t hdr;
	memset( &hdr, 0, sizeof( hdr ) );
	memcpy( hdr.magic, HL2RPM_MAPSTATE_MAGIC_STR, 8 );
	hdr.version = HL2RPM_MAPSTATE_VERSION;
	NormalizeBareMapName( STRING( gpGlobals->mapname ), hdr.mapName, sizeof( hdr.mapName ) );
	hdr.savedCurtime = gpGlobals->curtime;
	hdr.savedTickCount = gpGlobals->tickcount;
	hdr.tombstoneCount = (uint32)tombstones.Count();
	hdr.entityCount = (uint32)saveList.Count();

	const int baseOffset = outBuf.TellPut();
	outBuf.Put( &hdr, sizeof( hdr ) );

	// Tombstones immediately follow header
	if ( tombstones.Count() > 0 )
		outBuf.Put( tombstones.Base(), tombstones.Count() * (int)sizeof( RPMEntityMatchKey_t ) );

	hdr.symbolTableOffset = (uint32)( outBuf.TellPut() - baseOffset );
	hdr.symbolTableBytes = (uint32)symBuf.TellMaxPut();
	if ( hdr.symbolTableBytes > 0 )
		outBuf.Put( symBuf.Base(), (int)hdr.symbolTableBytes );

	hdr.entityTableOffset = (uint32)( outBuf.TellPut() - baseOffset );
	if ( separate )
		separate->records.Swap( entBuf );
	else if ( entBuf.TellMaxPut() > 0 )
		outBuf.Put( entBuf.Base(), entBuf.TellMaxPut() );

	CUtlBuffer &tail = separate ? separate->tail : outBuf;
	const int delta = separate ? (int)hdr.entityTableOffset + separate->records.TellMaxPut() : -baseOffset;
	hdr.physicsBlockOffset = (uint32)( tail.TellPut() + delta );
	if ( physBuf.TellMaxPut() > 0 )
		tail.Put( physBuf.Base(), physBuf.TellMaxPut() );

	hdr.aiBlockOffset = (uint32)( tail.TellPut() + delta );
	if ( aiBuf.TellMaxPut() > 0 )
		tail.Put( aiBuf.Base(), aiBuf.TellMaxPut() );

	hdr.eventQueueOffset = (uint32)( tail.TellPut() + delta );
	if ( evBuf.TellMaxPut() > 0 )
		tail.Put( evBuf.Base(), evBuf.TellMaxPut() );

	hdr.vscriptBlockOffset = (uint32)( tail.TellPut() + delta );
	if ( vsBuf.TellMaxPut() > 0 )
		tail.Put( vsBuf.Base(), vsBuf.TellMaxPut() );

	const int endOffset = outBuf.TellPut();
	outBuf.SeekPut( CUtlBuffer::SEEK_HEAD, baseOffset );
	outBuf.Put( &hdr, sizeof( hdr ) );
	outBuf.SeekPut( CUtlBuffer::SEEK_HEAD, endOffset );

	if ( sv_rpm_save_debug.GetBool() )
		Msg( "[rpm-snapshot] count=%d prepare=%.2f entities=%.2f physics=%.2f callbacks=%.2f assemble=%.2f\n",
			saveList.Count(), 1000 * (startEntities - startWrite), 1000 * (startPhysics - startEntities),
			1000 * (startCallbacks - startPhysics), 1000 * (startAssemble - startCallbacks),
			1000 * (Plat_FloatTime() - startAssemble) );
	return true;
}

// Vehicles create the chassis and controller in Spawn. A restored car cannot
// wait for the regular Restore pass to receive its VehicleScript: the engine
// skips physics pointer fields on purpose. Read only the two construction keys
// from the version-1 entity records, without invoking custom restore handlers
// or resolving entity references before the complete ID table exists.
static bool SpawnSavedVehicle( CPropVehicle *car, const void *data, int length, const CRPMStringSymbolTable &symbols )
{
	const char *script = NULL;
	unsigned int type = car->GetVehicleType();
	CUtlBuffer blob( data, length, CUtlBuffer::READ_ONLY );
	while ( blob.GetBytesRemaining() >= 8 )
	{
		const char *className = symbols.GetString( blob.GetUnsignedInt() );
		const int fields = blob.GetInt();
		if ( fields < 0 || fields > blob.GetBytesRemaining() / 8 )
			return false;
		const bool vehicle = !V_stricmp( className, "CPropVehicle" );
		for ( int i = 0; i < fields; ++i )
		{
			if ( blob.GetBytesRemaining() < 8 ) return false;
			const char *name = symbols.GetString( blob.GetUnsignedInt() );
			const uint32 bytes = blob.GetUnsignedInt();
			if ( bytes > (uint32)blob.GetBytesRemaining() ) return false;
			const void *raw = blob.PeekGet();
			if ( vehicle && !V_stricmp( name, "m_vehicleScript" ) && bytes > 1 &&
				bytes <= MAX_PATH && ((const char *)raw)[bytes-1] == 0 )
				script = (const char *)raw;
			if ( vehicle && !V_stricmp( name, "m_nVehicleType" ) && bytes == sizeof( type ) )
				memcpy( &type, raw, bytes );
			blob.SeekGet( CUtlBuffer::SEEK_CURRENT, (int)bytes );
		}
		if ( vehicle ) break;
	}
	if ( !script || !script[0] || ( type != VEHICLE_TYPE_CAR_WHEELS && type != VEHICLE_TYPE_CAR_RAYCAST &&
		type != VEHICLE_TYPE_JETSKI_RAYCAST && type != VEHICLE_TYPE_AIRBOAT_RAYCAST ) )
		return false;
	car->SetVehicleType( type );
	car->KeyValue( "VehicleScript", script );
	if ( DispatchSpawn( car ) < 0 || car->IsMarkedForDeletion() || !car->GetPhysics()->GetVehicle() )
		return false;
	if ( sv_rpm_save_debug.GetBool() )
		Msg( "[rpm-vehicle] %s script=%s type=%u controller=ready\n", car->GetClassname(), script, type );
	return true;
}

// A momentary control comes to rest on load. Its throw, parent, cord,
// collision and output connections belong to this BSP. Replaying old
// datamaps can silently detach a lever or fire obsolete I/O. Keep the
// persistent ID remap, quest state, carried items and all ordinary doors.
// A transient relay also serializes its output list and refire latch.
// Only marked controls are rebuilt. Persistent puzzle relays and branches
// must retain their saved values.
static bool MapOwnsMomentaryMotion( CBaseEntity *entity )
{
#ifdef MAPBASE
	if ( !entity || entity->GetEntityName() == NULL_STRING ||
		!entity->HasContext( "rpm_motion", "momentary" ) )
		return false;
	const char *classname = entity->GetClassname();
	return FStrEq( classname, "func_button" ) || FStrEq( classname, "func_door_rotating" ) ||
		FStrEq( classname, "prop_dynamic" ) || FStrEq( classname, "prop_dynamic_override" ) ||
		FStrEq( classname, "move_rope" ) || FStrEq( classname, "keyframe_rope" ) ||
		FStrEq( classname, "logic_relay" ) || FStrEq( classname, "logic_branch" );
#else
	return false;
#endif
}

bool CHL2RPMSaveSystem::RestoreMapState( CUtlBuffer &inBuf )
{
	const int baseOffset = inBuf.TellGet();
	if ( inBuf.GetBytesRemaining() < (int)sizeof( RPMMapStateHeader_t ) )
		return false;

	RPMMapStateHeader_t hdr;
	inBuf.Get( &hdr, sizeof( hdr ) );
	if ( memcmp( hdr.magic, HL2RPM_MAPSTATE_MAGIC_STR, 8 ) != 0 || hdr.version != HL2RPM_MAPSTATE_VERSION )
	{
		Warning( "[hl2rpm_save] Invalid map state header.\n" );
		return false;
	}

	// Read tombstones
	CUtlVector<RPMEntityMatchKey_t> tombstones;
	if ( hdr.tombstoneCount > 0 )
	{
		tombstones.SetCount( (int)hdr.tombstoneCount );
		inBuf.Get( tombstones.Base(), (int)( hdr.tombstoneCount * sizeof( RPMEntityMatchKey_t ) ) );
	}

	// Read symbol table
	inBuf.SeekGet( CUtlBuffer::SEEK_HEAD, baseOffset + (int)hdr.symbolTableOffset );
	CRPMStringSymbolTable syms;
	if ( !syms.Deserialize( inBuf ) )
	{
		Warning( "[hl2rpm_save] Failed to deserialize map symbol table.\n" );
		return false;
	}

	m_LastWorldRemap.Reset();
	m_PendingPlayerRelations.RemoveAll();
	m_ActiveMapDecals.RemoveAll();
	CUtlVector<bool> usedBSP;
	usedBSP.SetCount( m_InitialBSPEntities.Count() );
	for ( int i = 0; i < usedBSP.Count(); ++i )
		usedBSP[i] = false;

	const bool city = !Q_strnicmp( STRING( gpGlobals->mapname ), "c27_", 4 );

	// Stage 2: Apply BSP Tombstones (remove dead NPCs, looted items, broken props, fired triggers)
	for ( int t = 0; t < tombstones.Count(); ++t )
	{
		if ( CBaseEntity *pDeadBSP = MatchInitialBSPEntity( tombstones[t], syms, usedBSP ) )
		{
			if ( CPhysConstraint *pC = dynamic_cast<CPhysConstraint *>( pDeadBSP ) )
				pC->Deactivate();
			UTIL_RemoveImmediate( pDeadBSP );
		}
	}

	// Stage 3: Parse entity records, match surviving BSP entities, and instantiate dynamic entities in 5 tiers!
	struct RestoredEntRecord_t
	{
		uint32					persistId;
		RPMEntityKind_t			kind;
		RPMDynamicSpawnTier_t	tier;
		bool					bSkippedDispatchSpawn;
		CBaseEntity				*pEnt;
		const void				*pBlobPtr;
		uint32					blobLen;
	};
	CUtlVector<RestoredEntRecord_t> records;
	records.EnsureCapacity( (int)hdr.entityCount );

	inBuf.SeekGet( CUtlBuffer::SEEK_HEAD, baseOffset + (int)hdr.entityTableOffset );
	for ( uint32 i = 0; i < hdr.entityCount; ++i )
	{
		RestoredEntRecord_t rec;
		RPMEntityMatchKey_t mk = {};
		rec.persistId = inBuf.GetUnsignedInt();
		rec.kind = (RPMEntityKind_t)inBuf.GetUnsignedChar();
		rec.tier = (RPMDynamicSpawnTier_t)inBuf.GetUnsignedChar();
		rec.bSkippedDispatchSpawn = false;
		rec.pEnt = NULL;

		if ( rec.kind == RPM_ENTKIND_WORLDSPAWN )
		{
			rec.pEnt = GetWorldEntity();
		}
		else if ( rec.kind == RPM_ENTKIND_BSP_ORIGINAL )
		{
			inBuf.Get( &mk, sizeof( mk ) );
		}
		else if ( rec.kind == RPM_ENTKIND_DYNAMIC_SPAWNED )
		{
			const uint32 classSym = inBuf.GetUnsignedInt();
			const uint32 modelSym = inBuf.GetUnsignedInt();
			const uint32 nameSym = inBuf.GetUnsignedInt();
			const int spawnFlags = inBuf.GetInt();
			Vector orig;
			QAngle ang;
			inBuf.Get( &orig, sizeof( Vector ) );
			inBuf.Get( &ang, sizeof( QAngle ) );
			const int skin = inBuf.GetInt();
			const int body = inBuf.GetInt();

			const char *pszClass = syms.GetString( classSym );
			const char *pszModel = syms.GetString( modelSym );
			const char *pszName = syms.GetString( nameSym );

			auto InitDynamicEntityProps = [&]( CBaseEntity *pTarget )
			{
				pTarget->SetAbsOrigin( orig );
				pTarget->SetAbsAngles( ang );
				pTarget->AddSpawnFlags( spawnFlags );
				if ( pszName && pszName[0] )
					pTarget->SetName( AllocPooledString( pszName ) );
				if ( pszModel && pszModel[0] )
				{
					CBaseEntity::PrecacheModel( pszModel );
					pTarget->SetModelName( AllocPooledString( pszModel ) );
					// CNPC_Citizen::Spawn() -> SelectModel() randomizes m_ModelName unless citizentype == 4 (CT_UNIQUE),
					// which previously locked m_pStudioHdr to the wrong gender/model before CAI_BaseNPC::Restore()!
					if ( FClassnameIs( pTarget, "npc_citizen" ) )
					{
						pTarget->KeyValue( "citizentype", "4" );
						pTarget->KeyValue( "model", pszModel );
					}
				}
				if ( CBaseAnimating *pAnim = pTarget->GetBaseAnimating() )
				{
					pAnim->m_nSkin = skin;
					pAnim->m_nBody = body;
				}
			};

			CBaseEntity *pCreated = CreateEntityByName( pszClass );
			if ( pCreated )
			{
				InitDynamicEntityProps( pCreated );

				// Logical entities (logic_*, CBaseFilter, CPhysConstraint, etc.), ai_relationship,
				// and ambient_generic do not create VPhysics objects in Spawn(), and several
				// self-remove via UTIL_Remove(this) if Spawn() runs before datamap keyfields are restored!
				const bool bDeferSpawnInit =
					( dynamic_cast<CLogicalEntity *>( pCreated ) != NULL ) ||
					FClassnameIs( pCreated, "ambient_generic" ) ||
					FClassnameIs( pCreated, "ai_relationship" ) ||
					FClassnameIs( pCreated, "ai_class_relationship" );

				if ( CPropVehicle *car = dynamic_cast<CPropVehicle *>( pCreated ) )
				{
					// The next word is the byte count shared by all three entity kinds.
					uint32 bytes = 0;
					if ( inBuf.GetBytesRemaining() >= 4 )
						memcpy( &bytes, inBuf.PeekGet(), 4 );
					if ( bytes && bytes <= (uint32)( inBuf.GetBytesRemaining() - 4 ) &&
						SpawnSavedVehicle( car, inBuf.PeekGet( 4 ), (int)bytes, syms ) )
						rec.pEnt = car;
					else
					{
						Warning( "[hl2rpm_save] Could not rebuild physics for '%s' (%s)\n", pszName, pszClass );
						if ( !car->IsMarkedForDeletion() ) UTIL_Remove( car );
					}
				}
				else if ( bDeferSpawnInit )
				{
					rec.bSkippedDispatchSpawn = true;
					rec.pEnt = pCreated;
				}
				else
				{
					DispatchSpawn( pCreated );
					if ( pCreated->IsMarkedForDeletion() )
					{
						// Universal safety net: if Spawn() called UTIL_Remove(this) due to unpopulated
						// keyfields, leave the doomed shell untouched on g_DeleteList and create a clean
						// unspawned instance that will initialize via Restore() -> Precache() -> Activate() -> OnRestore()!
						CBaseEntity *pFallback = CreateEntityByName( pszClass );
						if ( pFallback )
						{
							InitDynamicEntityProps( pFallback );
							rec.bSkippedDispatchSpawn = true;
							rec.pEnt = pFallback;
						}
					}
					else
					{
						rec.pEnt = pCreated;
					}
				}
			}
		}

		rec.blobLen = inBuf.GetUnsignedInt();
		if ( !inBuf.IsValid() || rec.blobLen > (uint32)inBuf.GetBytesRemaining() )
			return false;
		rec.pBlobPtr = ( rec.blobLen > 0 ) ? inBuf.PeekGet() : NULL;
		inBuf.SeekGet( CUtlBuffer::SEEK_CURRENT, (int)rec.blobLen );

		if ( rec.kind == RPM_ENTKIND_BSP_ORIGINAL )
		{
			RPMCheckpoint::Door door = {};
			const char *classname = syms.GetString( mk.classnameSym );
			const bool swing = !Q_stricmp( classname, "prop_door_rotating" ) &&
				RPMCheckpoint::ReadDoor( rec.pBlobPtr, rec.blobLen, syms, door );
			const bool slider = city && !Q_stricmp( classname, "func_door" ) &&
				RPMCheckpoint::ReadSlider( rec.pBlobPtr, rec.blobLen, syms, door );
			const char *brushName = NULL;
			if ( city && syms.GetString( mk.initialModelSym )[0] == '*' )
				brushName = slider ? door.name : RPMCheckpoint::ReadTargetName( rec.pBlobPtr, rec.blobLen, syms );

			bool rehung = false;
			rec.pEnt = MatchInitialBSPEntity( mk, syms, usedBSP, ( swing || slider ) ? &door : NULL, &rehung, brushName );
			const bool momentary = city && MapOwnsMomentaryMotion( rec.pEnt );
			if ( momentary && sv_rpm_save_debug.GetBool() )
				Msg( "[hl2rpm_save] Using map controls for %s %s\n", rec.pEnt->GetClassname(),
					STRING( rec.pEnt->GetEntityName() ) );
			if ( rehung || momentary )
				rec.pBlobPtr = NULL; // Keep the new map's geometry, I/O and motion data.
		}

		if ( rec.pEnt && !rec.pEnt->IsMarkedForDeletion() )
			m_LastWorldRemap.RegisterRestoreEntity( rec.persistId, rec.pEnt );

		records.AddToTail( rec );
	}

	// Stage 4: Restore all entity datamaps (all EHANDLEs resolve cleanly via m_LastWorldRemap!)
	for ( int i = 0; i < records.Count(); ++i )
	{
		RestoredEntRecord_t &rec = records[i];
		if ( !rec.pEnt || rec.pEnt->IsMarkedForDeletion() || !rec.pBlobPtr || rec.blobLen == 0 )
			continue;

		// Detach any Spawn()-assigned ground link before Restore() re-applies saved m_hGroundEntity
		if ( rec.kind != RPM_ENTKIND_WORLDSPAWN )
			rec.pEnt->SetGroundEntity( NULL );

		CUtlBuffer entBlob( rec.pBlobPtr, (int)rec.blobLen, CUtlBuffer::READ_ONLY );
		CHL2RPMRestoreAdapter entRestore( &entBlob, &syms, &m_LastWorldRemap );
		entRestore.SetTimeRebase( hdr.savedCurtime, gpGlobals->curtime, hdr.savedTickCount, gpGlobals->tickcount );
		if ( city && rec.kind == RPM_ENTKIND_BSP_ORIGINAL )
			entRestore.KeepMapIdentity( rec.pEnt->GetModelName() != NULL_STRING &&
				STRING( rec.pEnt->GetModelName() )[0] == '*' );
		rec.pEnt->Restore( entRestore );

		// Ensure restored m_iEFlags never carries a stale EFL_KILLME bit without g_DeleteList
		rec.pEnt->RemoveEFlags( EFL_KILLME );

		// Refresh gEntList's targetname hash table & deterministic m_nModelIndex after Restore()
		if ( rec.kind != RPM_ENTKIND_WORLDSPAWN )
		{
			string_t restoredName = rec.pEnt->GetEntityName();
			rec.pEnt->SetName( restoredName );

			if ( rec.pEnt->GetModelName() != NULL_STRING )
			{
				const char *pszRestoredModel = STRING( rec.pEnt->GetModelName() );
				if ( pszRestoredModel && pszRestoredModel[0] )
				{
					const int resolvedModelIdx = ( pszRestoredModel[0] == '*' )
						? modelinfo->GetModelIndex( pszRestoredModel )
						: CBaseEntity::PrecacheModel( pszRestoredModel );
					if ( resolvedModelIdx > 0 && rec.pEnt->GetModelIndex() != resolvedModelIdx )
					{
						rec.pEnt->SetModelIndex( resolvedModelIdx );
					}
				}
			}
		}
	}

	// Stage 5a: Activate dynamic non-constraint entities & call OnRestore() across restored entities
	for ( int i = 0; i < records.Count(); ++i )
	{
		RestoredEntRecord_t &rec = records[i];
		if ( !rec.pEnt || rec.pEnt->IsMarkedForDeletion() || rec.kind == RPM_ENTKIND_WORLDSPAWN )
			continue;

		if ( rec.bSkippedDispatchSpawn && !FClassnameIs( rec.pEnt, "ambient_generic" ) )
		{
			rec.pEnt->Precache();
		}

		if ( rec.kind == RPM_ENTKIND_DYNAMIC_SPAWNED && dynamic_cast<CPhysConstraint *>( rec.pEnt ) == NULL )
		{
			rec.pEnt->Activate();
		}
		else if ( rec.kind == RPM_ENTKIND_BSP_ORIGINAL )
		{
			// If a Hammer-placed CDeferredLight was switched on/off, refresh its networked flags
			if ( dynamic_cast<CDeferredLight *>( rec.pEnt ) != NULL )
				rec.pEnt->Activate();
		}

		rec.pEnt->OnRestore();
	}

	// Stage 5b & 5c: Restore rigid bodies, ragdolls, vehicles, shadow pushers & reconcile CPhysConstraints
	inBuf.SeekGet( CUtlBuffer::SEEK_HEAD, baseOffset + (int)hdr.physicsBlockOffset );
	HL2RPMSavePhysics::RestorePhysicsBlock( inBuf, m_LastWorldRemap, false, vec3_origin );

	// Stage 6: Restore AI Squads, Enemy Memories & Point Templates
	inBuf.SeekGet( CUtlBuffer::SEEK_HEAD, baseOffset + (int)hdr.aiBlockOffset );
	{
		CHL2RPMRestoreAdapter aiRestore( &inBuf, &syms, &m_LastWorldRemap );
		aiRestore.SetTimeRebase( hdr.savedCurtime, gpGlobals->curtime, hdr.savedTickCount, gpGlobals->tickcount );

		ISaveRestoreBlockHandler *pAI = GetAISaveRestoreBlockHandler();
		aiRestore.StartBlock();
		if ( pAI )
		{
			pAI->PreRestore();
			pAI->ReadRestoreHeaders( &aiRestore );
			pAI->Restore( &aiRestore, false );
			pAI->PostRestore();
		}
		aiRestore.EndBlock();

		ISaveRestoreBlockHandler *pTemplates = GetTemplateSaveRestoreBlockHandler();
		aiRestore.StartBlock();
		if ( pTemplates )
		{
			pTemplates->PreRestore();
			pTemplates->ReadRestoreHeaders( &aiRestore );
			pTemplates->Restore( &aiRestore, false );
			pTemplates->PostRestore();
		}
		aiRestore.EndBlock();
	}

	// Stage 6b: Resynchronize NPC studio sequences, ground-speed playback & daily routines
	// so restored NPCs never glide in sequence 0 ("ragdoll" reference pose) after load.
	{
		CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
		const int nAIs = g_AI_Manager.NumAIs();
		for ( int i = 0; i < nAIs; ++i )
		{
			CAI_BaseNPC *pNPC = ppAIs[i];
			if ( !pNPC || pNPC->IsMarkedForDeletion() || !pNPC->IsAlive() || !pNPC->GetModelPtr() )
				continue;

			int seq = pNPC->GetSequence();
			const char *pszSeqName = ( seq >= 0 && pNPC->IsValidSequence( seq ) ) ? pNPC->GetSequenceName( seq ) : "";
			const bool bInRagdollRefPose = ( seq == 0 && pszSeqName && !Q_stricmp( pszSeqName, "ragdoll" ) );

			if ( seq < 0 || !pNPC->IsValidSequence( seq ) || bInRagdollRefPose )
			{
				Activity targetAct = pNPC->GetActivity();
				if ( targetAct <= ACT_RESET )
					targetAct = ACT_IDLE;

				int newSeq = pNPC->SelectWeightedSequence( targetAct );
				if ( newSeq <= 0 && targetAct != ACT_IDLE )
					newSeq = pNPC->SelectWeightedSequence( ACT_IDLE );
				if ( newSeq <= 0 )
					newSeq = pNPC->LookupSequence( "idle_subtle" );
				if ( newSeq <= 0 )
					newSeq = pNPC->LookupSequence( "Idle01" );

				if ( newSeq > 0 && pNPC->IsValidSequence( newSeq ) )
				{
					pNPC->SetSequence( newSeq );
					pNPC->ResetSequenceInfo();
				}
			}
			else
			{
				const float flSavedCycle = pNPC->GetCycle();
				const float flSavedRate = pNPC->GetPlaybackRate();
				pNPC->ResetSequenceInfo();
				pNPC->SetCycle( flSavedCycle );
				if ( flSavedRate > 0.0f )
					pNPC->SetPlaybackRate( flSavedRate );
			}

			// Strip stale transient animation overlay gestures whose m_flLayerAnimtime (FIELD_FLOAT)
			// was not rebased across load, preventing random stray gestures/poses on restored citizens.
			pNPC->RemoveAllGestures();

			CAI_RPMRoutineBehavior *pRoutine = NULL;
			if ( pNPC->GetBehavior( &pRoutine ) && pRoutine )
			{
				pRoutine->OnSaveSystemRestore();
			}
		}
	}

	// Restore EventQueue (rebased pending I/O events)
	inBuf.SeekGet( CUtlBuffer::SEEK_HEAD, baseOffset + (int)hdr.eventQueueOffset );
	{
		CHL2RPMRestoreAdapter evRestore( &inBuf, &syms, &m_LastWorldRemap );
		evRestore.SetTimeRebase( hdr.savedCurtime, gpGlobals->curtime, hdr.savedTickCount, gpGlobals->tickcount );

		g_EventQueue.Clear();
		ISaveRestoreBlockHandler *pEV = GetEventQueueSaveRestoreBlockHandler();
		evRestore.StartBlock();
		if ( pEV )
		{
			pEV->PreRestore();
			pEV->ReadRestoreHeaders( &evRestore );
			pEV->Restore( &evRestore, false );
			pEV->PostRestore();
		}
		evRestore.EndBlock();

		// HL2RPM: Strip any stale ChangeLevel events captured mid-ServiceEvents() during BeginLevelTransition
		// so returning to a visited map never replays an old door transition or crashes before player spawn.
		g_EventQueue.CancelEventsByInputName( "ChangeLevel" );

		if ( inBuf.GetBytesRemaining() >= (int)sizeof( uint32 ) &&
			 inBuf.TellGet() < baseOffset + (int)hdr.vscriptBlockOffset )
		{
			const uint32 nExtra = inBuf.GetUnsignedInt();
			for ( uint32 x = 0; x < nExtra; ++x )
			{
				char szTag[SIZE_BLOCK_NAME_BUF];
				evRestore.StartBlock( szTag );
				for ( int k = 0; k < m_ExtraMapCallbacks.Count(); ++k )
				{
					if ( !Q_stricmp( m_ExtraMapCallbacks[k].tag.Get(), szTag ) && m_ExtraMapCallbacks[k].fnRestore )
					{
						m_ExtraMapCallbacks[k].fnRestore( &evRestore );
						break;
					}
				}
				evRestore.EndBlock();
			}
		}
	}

	// Stage 7: Restore VScript scopes
	inBuf.SeekGet( CUtlBuffer::SEEK_HEAD, baseOffset + (int)hdr.vscriptBlockOffset );
	{
		CHL2RPMRestoreAdapter vsRestore( &inBuf, &syms, &m_LastWorldRemap );
		vsRestore.SetTimeRebase( hdr.savedCurtime, gpGlobals->curtime, hdr.savedTickCount, gpGlobals->tickcount );

		ISaveRestoreBlockHandler *pVS = GetVScriptSaveRestoreBlockHandler();
		vsRestore.StartBlock();
		if ( pVS )
		{
			pVS->PreRestore();
			pVS->ReadRestoreHeaders( &vsRestore );
			pVS->Restore( &vsRestore, false );
			pVS->PostRestore();
		}
		vsRestore.EndBlock();
	}

	return true;
}

//-----------------------------------------------------------------------------
// Player State Serialization & Restoration ('PLYR')
//-----------------------------------------------------------------------------
bool CHL2RPMSaveSystem::WritePlayerStateToStruct( CBasePlayer *pPlayer, SavedPlayerBlob_t &outPlayer, const CRPMEntityRemapTable *pMapRemap )
{
	if ( !pPlayer )
		return false;

	outPlayer.weapons.RemoveAll();
	outPlayer.origin = pPlayer->GetAbsOrigin();
	outPlayer.absAngles = pPlayer->GetAbsAngles();
	outPlayer.eyeAngles = pPlayer->EyeAngles();
	outPlayer.velocity = pPlayer->GetAbsVelocity();
	outPlayer.punchAngle = pPlayer->GetPunchAngle();
	outPlayer.punchAngleVel = pPlayer->m_Local.m_vecPunchAngleVel;
	outPlayer.health = pPlayer->GetHealth();
	outPlayer.maxHealth = pPlayer->GetMaxHealth();
	outPlayer.armorValue = pPlayer->ArmorValue();
	outPlayer.bWearingSuit = pPlayer->IsSuitEquipped();
	outPlayer.suitTheme = pPlayer->m_Local.m_iSuitTheme;
	outPlayer.bDucked = ( pPlayer->GetFlags() & FL_DUCKING ) != 0;
	outPlayer.bWeaponHolstered = RPMWeapons::IsAway( pPlayer );
	outPlayer.flags = pPlayer->GetFlags();
	outPlayer.fov = pPlayer->GetFOV();

	CHL2_Player *pHL2 = dynamic_cast<CHL2_Player *>( pPlayer );
	outPlayer.suitPower = pHL2 ? pHL2->SuitPower_GetCurrentPercentage() : 100.0f;
	outPlayer.bFlashlightOn = pHL2 ? ( pHL2->FlashlightIsOn() != 0 ) : pPlayer->IsEffectActive( EF_DIMLIGHT );

	outPlayer.vehiclePersistId = RPM_PERSIST_ID_INVALID;
	outPlayer.vehicleRole = VEHICLE_ROLE_DRIVER;
	if ( pPlayer->IsInAVehicle() && pPlayer->GetVehicleEntity() && pMapRemap )
	{
		outPlayer.vehiclePersistId = pMapRemap->GetPersistIdForEntity( pPlayer->GetVehicleEntity() );
	}

	for ( int a = 0; a < MAX_AMMO_TYPES; ++a )
		outPlayer.ammo[a] = pPlayer->GetAmmoCount( a );

	CBaseCombatWeapon *pActive = pPlayer->GetActiveWeapon();
	CBaseCombatWeapon *pLast = pPlayer->Weapon_GetLast();

	CRPMStringSymbolTable wepSyms;
	for ( int w = 0; w < pPlayer->WeaponCount(); ++w )
	{
		CBaseCombatWeapon *pWep = pPlayer->GetWeapon( w );
		if ( !pWep )
			continue;

		SavedWeaponEntry_t &we = outPlayer.weapons[outPlayer.weapons.AddToTail()];
		we.classname = pWep->GetClassname();
		we.subType = pWep->GetSubType();
		we.clip1 = pWep->m_iClip1;
		we.clip2 = pWep->m_iClip2;
		we.primaryAmmoType = pWep->GetPrimaryAmmoType();
		we.secondaryAmmoType = pWep->GetSecondaryAmmoType();
		we.bIsActive = ( pWep == pActive );
		we.bIsLast = ( pWep == pLast );

		wepSyms.Reset();
		CUtlBuffer rawWep;
		CHL2RPMSaveAdapter wepSave( &rawWep, &wepSyms, pMapRemap );
		wepSave.SetSavedTimeBase( gpGlobals->curtime, gpGlobals->tickcount );
		pWep->Save( wepSave );

		wepSyms.Serialize( we.datamapBlob );
		we.datamapBlob.PutFloat( gpGlobals->curtime );
		we.datamapBlob.PutInt( gpGlobals->tickcount );
		we.datamapBlob.PutUnsignedInt( (uint32)rawWep.TellMaxPut() );
		if ( rawWep.TellMaxPut() > 0 )
			we.datamapBlob.Put( rawWep.Base(), rawWep.TellMaxPut() );
	}
	return true;
}

void CHL2RPMSaveSystem::SerializePlayerStruct( const SavedPlayerBlob_t &inPlayer, CUtlBuffer &outBuf )
{
	outBuf.Put( &inPlayer.origin, sizeof( Vector ) );
	outBuf.Put( &inPlayer.absAngles, sizeof( QAngle ) );
	outBuf.Put( &inPlayer.eyeAngles, sizeof( QAngle ) );
	outBuf.Put( &inPlayer.velocity, sizeof( Vector ) );
	outBuf.Put( &inPlayer.punchAngle, sizeof( QAngle ) );
	outBuf.Put( &inPlayer.punchAngleVel, sizeof( QAngle ) );
	outBuf.PutInt( inPlayer.health );
	outBuf.PutInt( inPlayer.maxHealth );
	outBuf.PutInt( inPlayer.armorValue );
	outBuf.PutFloat( inPlayer.suitPower );
	outBuf.PutUnsignedChar( inPlayer.bWearingSuit ? 1u : 0u );
	outBuf.PutInt( inPlayer.suitTheme );
	outBuf.PutUnsignedChar( inPlayer.bFlashlightOn ? 1u : 0u );
	outBuf.PutUnsignedChar( inPlayer.bDucked ? 1u : 0u );
	outBuf.PutUnsignedChar( inPlayer.bWeaponHolstered ? 1u : 0u );
	outBuf.PutInt( inPlayer.flags );
	outBuf.PutInt( inPlayer.fov );
	outBuf.PutUnsignedInt( inPlayer.vehiclePersistId );
	outBuf.PutInt( inPlayer.vehicleRole );
	outBuf.Put( inPlayer.ammo, sizeof( inPlayer.ammo ) );

	const uint32 wepCount = (uint32)inPlayer.weapons.Count();
	outBuf.PutUnsignedInt( wepCount );
	for ( uint32 i = 0; i < wepCount; ++i )
	{
		const SavedWeaponEntry_t &we = inPlayer.weapons[(int)i];
		const char *pszCls = we.classname.Get();
		const uint32 clsLen = (uint32)Q_strlen( pszCls );
		outBuf.PutUnsignedInt( clsLen );
		if ( clsLen > 0 )
			outBuf.Put( pszCls, (int)clsLen );

		outBuf.PutInt( we.subType );
		outBuf.PutInt( we.clip1 );
		outBuf.PutInt( we.clip2 );
		outBuf.PutInt( we.primaryAmmoType );
		outBuf.PutInt( we.secondaryAmmoType );
		outBuf.PutUnsignedChar( we.bIsActive ? 1u : 0u );
		outBuf.PutUnsignedChar( we.bIsLast ? 1u : 0u );

		const uint32 blobLen = (uint32)we.datamapBlob.TellMaxPut();
		outBuf.PutUnsignedInt( blobLen );
		if ( blobLen > 0 )
			outBuf.Put( we.datamapBlob.Base(), (int)blobLen );
	}
}

bool CHL2RPMSaveSystem::DeserializePlayerStruct( CUtlBuffer &inBuf, SavedPlayerBlob_t &outPlayer )
{
	outPlayer.weapons.RemoveAll();
	if ( inBuf.GetBytesRemaining() < 64 )
		return false;

	inBuf.Get( &outPlayer.origin, sizeof( Vector ) );
	inBuf.Get( &outPlayer.absAngles, sizeof( QAngle ) );
	inBuf.Get( &outPlayer.eyeAngles, sizeof( QAngle ) );
	inBuf.Get( &outPlayer.velocity, sizeof( Vector ) );
	inBuf.Get( &outPlayer.punchAngle, sizeof( QAngle ) );
	inBuf.Get( &outPlayer.punchAngleVel, sizeof( QAngle ) );
	outPlayer.health = inBuf.GetInt();
	outPlayer.maxHealth = inBuf.GetInt();
	outPlayer.armorValue = inBuf.GetInt();
	outPlayer.suitPower = inBuf.GetFloat();
	outPlayer.bWearingSuit = inBuf.GetUnsignedChar() != 0;
	outPlayer.suitTheme = inBuf.GetInt();
	outPlayer.bFlashlightOn = inBuf.GetUnsignedChar() != 0;
	outPlayer.bDucked = inBuf.GetUnsignedChar() != 0;
	outPlayer.bWeaponHolstered = inBuf.GetUnsignedChar() != 0;
	outPlayer.flags = inBuf.GetInt();
	outPlayer.fov = inBuf.GetInt();
	outPlayer.vehiclePersistId = inBuf.GetUnsignedInt();
	outPlayer.vehicleRole = inBuf.GetInt();
	inBuf.Get( outPlayer.ammo, sizeof( outPlayer.ammo ) );

	const uint32 wepCount = inBuf.GetUnsignedInt();
	if ( wepCount > 128u )
		return false;

	for ( uint32 i = 0; i < wepCount; ++i )
	{
		SavedWeaponEntry_t &we = outPlayer.weapons[outPlayer.weapons.AddToTail()];
		const uint32 clsLen = inBuf.GetUnsignedInt();
		if ( clsLen > 256u || clsLen > (uint32)inBuf.GetBytesRemaining() )
			return false;
		char szCls[260];
		if ( clsLen > 0 )
			inBuf.Get( szCls, (int)clsLen );
		szCls[clsLen] = '\0';
		we.classname = szCls;

		we.subType = inBuf.GetInt();
		we.clip1 = inBuf.GetInt();
		we.clip2 = inBuf.GetInt();
		we.primaryAmmoType = inBuf.GetInt();
		we.secondaryAmmoType = inBuf.GetInt();
		we.bIsActive = inBuf.GetUnsignedChar() != 0;
		we.bIsLast = inBuf.GetUnsignedChar() != 0;

		const uint32 blobLen = inBuf.GetUnsignedInt();
		if ( blobLen > (uint32)inBuf.GetBytesRemaining() )
			return false;
		if ( blobLen > 0 )
		{
			we.datamapBlob.Put( inBuf.PeekGet(), (int)blobLen );
			inBuf.SeekGet( CUtlBuffer::SEEK_CURRENT, (int)blobLen );
		}
	}
	return true;
}

void CHL2RPMSaveSystem::ApplyPlayerStructToLivePlayer( CBasePlayer *pPlayer, const SavedPlayerBlob_t &inPlayer )
{
	if ( !pPlayer )
		return;

	// If game was saved while seated on CRPMSeatActor, ensure normal walk state
	pPlayer->RemoveEffects( EF_NODRAW );
	pPlayer->RemoveSolidFlags( FSOLID_NOT_SOLID );
	pPlayer->SetMoveType( MOVETYPE_WALK );
	engine->ClientCommand( pPlayer->edict(), "rpm_seat_cam 0\n" );

	// Restore suit, vitals, and armor
	if ( inPlayer.bWearingSuit )
		pPlayer->EquipSuit( false );
	else
		pPlayer->RemoveSuit();

	pPlayer->m_Local.m_iSuitTheme = inPlayer.suitTheme;
	pPlayer->SetMaxHealth( Max( 1, inPlayer.maxHealth ) );
	pPlayer->SetHealth( Max( 1, inPlayer.health ) );
	pPlayer->SetArmorValue( Max( 0, inPlayer.armorValue ) );
	pPlayer->pl.deadflag = false;

	if ( CHL2_Player *pHL2 = dynamic_cast<CHL2_Player *>( pPlayer ) )
	{
		pHL2->SuitPower_SetCharge( inPlayer.suitPower );
		if ( inPlayer.bFlashlightOn && !pHL2->FlashlightIsOn() )
			pHL2->FlashlightTurnOn();
		else if ( !inPlayer.bFlashlightOn && pHL2->FlashlightIsOn() )
			pHL2->FlashlightTurnOff();
	}

	// Restore crouch hull state before teleporting so ducked spaces don't clip ceiling
	if ( inPlayer.bDucked )
	{
		pPlayer->AddFlag( FL_DUCKING );
		pPlayer->m_Local.m_bDucked = true;
		pPlayer->m_Local.m_bDucking = false;
		pPlayer->SetCollisionBounds( VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX );
		pPlayer->SetViewOffset( VEC_DUCK_VIEW );
	}
	else
	{
		pPlayer->RemoveFlag( FL_DUCKING );
		pPlayer->m_Local.m_bDucked = false;
		pPlayer->m_Local.m_bDucking = false;
		pPlayer->SetCollisionBounds( VEC_HULL_MIN, VEC_HULL_MAX );
		pPlayer->SetViewOffset( VEC_VIEW );
	}

	// Strip default spawn items & rebuild saved weapons + ammo
	RPMWeapons::SetBusy( true );
	pPlayer->RemoveAllItems( false );
	for ( int a = 0; a < MAX_AMMO_TYPES; ++a )
		pPlayer->SetAmmoCount( inPlayer.ammo[a], a );

	CBaseCombatWeapon *pActiveWep = NULL;
	CBaseCombatWeapon *pLastWep = NULL;

	for ( int i = 0; i < inPlayer.weapons.Count(); ++i )
	{
		const SavedWeaponEntry_t &we = inPlayer.weapons[i];
		CBaseEntity *pCreated = CreateEntityByName( we.classname.Get() );
		CBaseCombatWeapon *pWep = dynamic_cast<CBaseCombatWeapon *>( pCreated );
		if ( !pWep )
		{
			if ( pCreated )
				UTIL_RemoveImmediate( pCreated );
			continue;
		}

		pWep->SetAbsOrigin( inPlayer.origin );
		DispatchSpawn( pWep );

		// Restore weapon custom fields (e.g. firemode, attachments, reload state)
		if ( we.datamapBlob.TellMaxPut() > 0 )
		{
			CUtlBuffer wb( we.datamapBlob.Base(), we.datamapBlob.TellMaxPut(), CUtlBuffer::READ_ONLY );
			CRPMStringSymbolTable wepSyms;
			if ( wepSyms.Deserialize( wb ) && wb.GetBytesRemaining() >= (int)( sizeof( float ) + sizeof( int ) + sizeof( uint32 ) ) )
			{
				const float savedWepTime = wb.GetFloat();
				const int savedWepTick = wb.GetInt();
				const uint32 rawLen = wb.GetUnsignedInt();
				if ( rawLen > 0 && rawLen <= (uint32)wb.GetBytesRemaining() )
				{
					CUtlBuffer rawBuf( wb.PeekGet(), (int)rawLen, CUtlBuffer::READ_ONLY );
					CHL2RPMRestoreAdapter wepRestore( &rawBuf, &wepSyms, &m_LastWorldRemap );
					wepRestore.SetTimeRebase( savedWepTime, gpGlobals->curtime, savedWepTick, gpGlobals->tickcount );
					pWep->Restore( wepRestore );
				}
			}
		}

		pWep->SetSubType( we.subType );
		pWep->m_iClip1 = we.clip1;
		pWep->m_iClip2 = we.clip2;
		pPlayer->Weapon_Equip( pWep );
		pWep->OnRestore();

		if ( we.bIsActive )
			pActiveWep = pWep;
		if ( we.bIsLast )
			pLastWep = pWep;
	}

	// Re-apply exact ammo counts (Weapon_Equip may add default pickup ammo)
	for ( int a = 0; a < MAX_AMMO_TYPES; ++a )
		pPlayer->SetAmmoCount( inPlayer.ammo[a], a );

	if ( pLastWep )
		pPlayer->Weapon_SetLast( pLastWep );
	if ( pActiveWep )
		pPlayer->Weapon_Switch( pActiveWep );
	RPMWeapons::SetBusy( false );

	if ( inPlayer.bWeaponHolstered )
		RPMWeapons::PutAway( pPlayer );

	// Position, velocity & client viewangles (SnapEyeAngles sets pl.fixangle = FIXANGLE_ABSOLUTE)
	pPlayer->Teleport( &inPlayer.origin, &inPlayer.absAngles, &inPlayer.velocity );
	pPlayer->SnapEyeAngles( inPlayer.eyeAngles );
	pPlayer->SetPunchAngle( inPlayer.punchAngle );
	pPlayer->m_Local.m_vecPunchAngleVel = inPlayer.punchAngleVel;

	// Re-enter vehicle if saved while driving
	if ( inPlayer.vehiclePersistId != RPM_PERSIST_ID_INVALID )
	{
		if ( CBaseEntity *pVehEnt = m_LastWorldRemap.ResolveEntity( inPlayer.vehiclePersistId ) )
		{
			if ( IServerVehicle *pServerVeh = pVehEnt->GetServerVehicle() )
				pPlayer->GetInVehicle( pServerVeh, inPlayer.vehicleRole );
		}
	}

	// Re-bind any NPC enemy/target pointers & sync full RPG HUD to client
	QuestSystem().SendQuestLogToPlayer( pPlayer );
	QuestSystem().ForceMarkers();
	InventorySystem::SyncPlayerAmmoWithInventory( pPlayer );
	engine->ClientCommand( pPlayer->edict(), "rpm_save_client_restored\n" );
}

//-----------------------------------------------------------------------------
// Visited-Maps History Archive ('HIST') & Session Disk Mirror
//-----------------------------------------------------------------------------
void CHL2RPMSaveSystem::SaveMapBlobToSessionDisk( const char *pszMapName, const CUtlBuffer &blob )
{
	EnsureSaveDirectories();
	char szBare[64];
	NormalizeBareMapName( pszMapName, szBare, sizeof( szBare ) );
	if ( !szBare[0] )
		return;

	char szPath[MAX_PATH];
	Q_snprintf( szPath, sizeof( szPath ), "%s/%s%s", HL2RPM_SAVE_SESSION_DIR, szBare, HL2RPM_MAPSTATE_EXT );
	FileHandle_t fh = filesystem->Open( szPath, "wb", "MOD" );
	if ( fh != FILESYSTEM_INVALID_HANDLE )
	{
		if ( blob.TellMaxPut() > 0 )
			filesystem->Write( blob.Base(), blob.TellMaxPut(), fh );
		filesystem->Close( fh );
	}
}

bool CHL2RPMSaveSystem::LoadMapBlobFromSessionDisk( const char *pszMapName, CUtlBuffer &outBlob )
{
	char szBare[64];
	NormalizeBareMapName( pszMapName, szBare, sizeof( szBare ) );
	if ( !szBare[0] )
		return false;

	char szPath[MAX_PATH];
	Q_snprintf( szPath, sizeof( szPath ), "%s/%s%s", HL2RPM_SAVE_SESSION_DIR, szBare, HL2RPM_MAPSTATE_EXT );
	return filesystem->ReadFile( szPath, "MOD", outBlob );
}

void CHL2RPMSaveSystem::ClearSessionDiskCache()
{
	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
	CUtlVector<CUtlString> toDelete;
	for ( const char *f = filesystem->FindFirstEx( "SAVE/_session/*.rpmhl1", "MOD", &hFind );
		  f != NULL;
		  f = filesystem->FindNext( hFind ) )
	{
		toDelete.AddToTail( CUtlString( CFmtStr( "%s/%s", HL2RPM_SAVE_SESSION_DIR, f ).Access() ) );
	}
	if ( hFind != FILESYSTEM_INVALID_FIND_HANDLE )
		filesystem->FindClose( hFind );

	for ( int i = 0; i < toDelete.Count(); ++i )
		filesystem->RemoveFile( toDelete[i].Get(), "MOD" );

	if ( filesystem->FileExists( HL2RPM_RESTORE_DECALS_REL, "MOD" ) )
		filesystem->RemoveFile( HL2RPM_RESTORE_DECALS_REL, "MOD" );
	if ( filesystem->FileExists( HL2RPM_RESTORE_SHELLS_REL, "MOD" ) )
		filesystem->RemoveFile( HL2RPM_RESTORE_SHELLS_REL, "MOD" );
}

void CHL2RPMSaveSystem::ResetSessionForNewGame()
{
	FinishSnapshot( true, false );
	ForgetUnconfirmed();
	for ( int i = m_SessionMapCache.First(); i != m_SessionMapCache.InvalidIndex(); i = m_SessionMapCache.Next( i ) )
		m_SessionMapCache[i]->Release();
	m_SessionMapCache.RemoveAll();
	m_ActiveMapDecals.RemoveAll();
	m_PendingLoadSlot.Clear();
	ClearSessionDiskCache();
	m_flAccumulatedPlaytimeSec = 0.0f;
	m_ePendingMode = PENDING_NONE;
	m_PendingGlobalChunk.Purge();
	m_PendingWorldChunk.Purge();
	m_PendingTransitionCarried.RemoveAll();
}

static bool IsCheckpointMapName( const char *name, size_t capacity )
{
	if ( !name[0] ) return false;
	for ( size_t i = 0; i < capacity; ++i )
	{
		if ( !name[i] ) return true;
		if ( (unsigned char)name[i] < 32 || strchr( "\\/\";:.<>|?*", name[i] ) )
			return false;
	}
	return false;
}

bool CHL2RPMSaveSystem::ReadHistoryChunk( CUtlBuffer &inBuf )
{
	// Do not clear the current playthrough until every visited cell fits
	// in this history chunk. The preflight reads only the fixed headers.
	CUtlBuffer check( inBuf.PeekGet(), inBuf.GetBytesRemaining(), CUtlBuffer::READ_ONLY );
	if ( check.GetBytesRemaining() < 4 ) return false;
	const uint32 cells = check.GetUnsignedInt();
	if ( cells > 1024u ) return false;
	CUtlDict<bool, int> names;
	for ( uint32 i = 0; i < cells; ++i )
	{
		if ( check.GetBytesRemaining() < 68 ) return false;
		char map[64];
		check.Get( map, sizeof( map ) );
		const uint32 bytes = check.GetUnsignedInt();
		if ( !IsCheckpointMapName( map, sizeof( map ) ) || names.Find( map ) != names.InvalidIndex() ||
			bytes < sizeof( RPMMapStateHeader_t ) || bytes > (uint32)check.GetBytesRemaining() ||
			memcmp( check.PeekGet(), HL2RPM_MAPSTATE_MAGIC_STR, 8 ) )
			return false;
		names.Insert( map, true );
		check.SeekGet( CUtlBuffer::SEEK_CURRENT, (int)bytes );
	}

	for ( int i = m_SessionMapCache.First(); i != m_SessionMapCache.InvalidIndex(); i = m_SessionMapCache.Next( i ) )
		m_SessionMapCache[i]->Release();
	m_SessionMapCache.RemoveAll();
	ClearSessionDiskCache();

	if ( inBuf.GetBytesRemaining() < (int)sizeof( uint32 ) )
		return false;

	const uint32 count = inBuf.GetUnsignedInt();
	if ( count > 1024u )
		return false;

	for ( uint32 i = 0; i < count; ++i )
	{
		if ( inBuf.GetBytesRemaining() < 64 + (int)sizeof( uint32 ) )
			return false;

		char fixedName[64];
		inBuf.Get( fixedName, sizeof( fixedName ) );
		fixedName[sizeof( fixedName ) - 1] = '\0';

		const uint32 blobBytes = inBuf.GetUnsignedInt();
		if ( blobBytes > (uint32)inBuf.GetBytesRemaining() )
			return false;

		CUtlBuffer data( 0, (int)blobBytes, 0 );
		if ( blobBytes > 0 )
		{
			data.Put( inBuf.PeekGet(), (int)blobBytes );
			inBuf.SeekGet( CUtlBuffer::SEEK_CURRENT, (int)blobBytes );
		}

		char szBare[64];
		NormalizeBareMapName( fixedName, szBare, sizeof( szBare ) );
		if ( szBare[0] )
		{
			SaveMapBlobToSessionDisk( szBare, data );
			m_SessionMapCache.Insert( szBare, new RPMCachedMap( szBare, data ) );
		}
	}
	return true;
}

//-----------------------------------------------------------------------------
// Save / Load / Reload / Autosave Entry Points
//-----------------------------------------------------------------------------
bool CHL2RPMSaveSystem::SaveGameToSlot( const char *pszSlotName, uint32 saveFlags, const char *pszCustomTitle )
{
	FinishSnapshot( true );
	CBasePlayer *pPlayer = UTIL_GetLocalPlayer();
	if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->pl.deadflag )
	{
		DevMsg( "[hl2rpm_save] Cannot save while dead or before player spawns.\n" );
		return false;
	}

	EnsureSaveDirectories();

	char szSlot[128];
	SanitizeSaveSlotName( pszSlotName, szSlot, sizeof( szSlot ) );
	if ( !V_stricmp( szSlot, "autosavedangerous" ) || !V_stricmp( szSlot, "autosave" ) )
		ForgetUnconfirmed();

	const double startWorld = Plat_FloatTime();
	CUtlBuffer chunkWrld, chunkGlob, chunkPlyr, chunkSymb;
	CRPMStringSymbolTable headerSyms;
	headerSyms.Serialize( chunkSymb );

	RPMWorldParts world;
	if ( !WriteCurrentMapState( chunkWrld, NULL, &world ) )
		return false;
	const double startGlobals = Plat_FloatTime();
	if ( !WriteGlobalChunk( chunkGlob ) )
		return false;

	SavedPlayerBlob_t playerState;
	if ( !WritePlayerStateToStruct( pPlayer, playerState, &m_LastWorldRemap ) )
		return false;
	SerializePlayerStruct( playerState, chunkPlyr );

	char szBareMap[64];
	NormalizeBareMapName( STRING( gpGlobals->mapname ), szBareMap, sizeof( szBareMap ) );

	const double startPack = Plat_FloatTime();

	// Populate rich 384-byte RPMSaveFileHeader_t for instant UI browsing
	RPMSaveFileHeader_t hdr;
	memset( &hdr, 0, sizeof( hdr ) );
	memcpy( hdr.magic, HL2RPM_SAVE_MAGIC_STR, 8 );
	hdr.formatVersion = HL2RPM_SAVE_FORMAT_VERSION;
	hdr.flags = saveFlags;
	hdr.saveTimestampUTC = (uint64)time( NULL );
	hdr.totalPlaytimeSec = m_flAccumulatedPlaytimeSec;
	// The clock stores elapsed midnights. The player starts on Day 1.
	hdr.worldDay = clamp( RPMState::Section( "clock" )->GetInt( "day", 0 ), 0, INT_MAX - 1 ) + 1;
	hdr.worldHours = RPMWorld::GetHours();
	hdr.playerLevel = Max( 1, RPMChar::Level() );
	hdr.playerHealth = pPlayer->GetHealth();
	hdr.playerMaxHealth = pPlayer->GetMaxHealth();
	hdr.playerArmor = pPlayer->ArmorValue();
	hdr.suitTheme = pPlayer->m_Local.m_iSuitTheme;
	Q_strncpy( hdr.mapName, szBareMap, sizeof( hdr.mapName ) );

	// Resolve current CK location zone name if inside one
	hdr.locationName[0] = '\0';
	for ( int z = 0; z < RPMWorld::ZoneCount(); ++z )
	{
		if ( RPMWorld::IsInZone( z, pPlayer->GetAbsOrigin() ) )
		{
			if ( KeyValues *pZK = RPMWorld::ZoneKeys( z ) )
			{
				const char *pszLoc = RPMLogic::Localized( pZK, "display_name" );
				if ( pszLoc && pszLoc[0] )
				{
					Q_strncpy( hdr.locationName, pszLoc, sizeof( hdr.locationName ) );
					break;
				}
			}
		}
	}
	if ( !hdr.locationName[0] )
		Q_strncpy( hdr.locationName, szBareMap, sizeof( hdr.locationName ) );

	// Resolve tracked quest title
	const char *pszTrackedId = RPMState::Section( "player" )->GetString( "tracked", "" );
	if ( pszTrackedId && pszTrackedId[0] )
	{
		if ( const QuestDef *pQ = QuestSystem().FindQuestDef( pszTrackedId ) )
			Q_strncpy( hdr.activeQuest, pQ->title.Get(), sizeof( hdr.activeQuest ) );
	}
	Q_strncpy( hdr.playerName, RPMState::Section( "player" )->GetString( "name", "Citizen" ), sizeof( hdr.playerName ) );

	if ( pszCustomTitle && pszCustomTitle[0] )
		Q_strncpy( hdr.saveTitle, pszCustomTitle, sizeof( hdr.saveTitle ) );
	else if ( saveFlags & RPMSAVE_FLAG_QUICKSAVE )
		Q_strncpy( hdr.saveTitle, RPMLogic::IsRussian() ? "Быстрое сохранение" : "Quicksave", sizeof( hdr.saveTitle ) );
	else if ( saveFlags & RPMSAVE_FLAG_AUTOSAVE )
		Q_strncpy( hdr.saveTitle, RPMLogic::IsRussian() ? "Автосохранение" : "Autosave", sizeof( hdr.saveTitle ) );
	else
		Q_strncpy( hdr.saveTitle, hdr.locationName, sizeof( hdr.saveTitle ) );

	// Assemble directory + chunks
	// History remains the last chunk of the original v1 layout. No second
	// buffer containing the complete world history is allocated per save.
	CUtlVector<RPMCachedMap *> cells;
	uint64 historySize = sizeof( uint32 );
	for ( int i = m_SessionMapCache.First(); i != m_SessionMapCache.InvalidIndex(); i = m_SessionMapCache.Next( i ) )
	{
		RPMCachedMap *cell = m_SessionMapCache[i];
		if ( !V_stricmp( cell->Info().name, szBareMap ) )
			continue;
		cells.AddToTail( cell );
		historySize += sizeof( RPMCachedMap::Prefix ) + (uint64)cell->Info().bytes;
	}
	if ( cells.Count() > 1024 ) return false;

	CUtlBuffer *pChunks[4] = { &chunkSymb, &chunkGlob, &chunkWrld, &chunkPlyr };
	const uint32 chunkIDs[5] = { RPMSAVE_CHUNK_SYMB, RPMSAVE_CHUNK_GLOB, RPMSAVE_CHUNK_WRLD, RPMSAVE_CHUNK_PLYR, RPMSAVE_CHUNK_HIST };
	hdr.chunkCount = 5u;

	RPMSaveChunkDesc_t dir[5];
	uint64 runningOffset = sizeof( RPMSaveFileHeader_t ) + sizeof( dir );
	for ( int c = 0; c < 5; ++c )
	{
		dir[c].fourCC = chunkIDs[c];
		dir[c].version = 1u;
		dir[c].offset = runningOffset;
		dir[c].byteSize = c < ARRAYSIZE( pChunks ) ? (uint64)pChunks[c]->TellMaxPut() : historySize;
		if ( chunkIDs[c] == RPMSAVE_CHUNK_WRLD )
			dir[c].byteSize += (uint64)world.records.TellMaxPut() + world.tail.TellMaxPut();
		runningOffset += dir[c].byteSize;
	}

	if ( runningOffset >= INT_MAX )
		return false;
	SnapshotJob_t &job = *( s_saveJob = new SnapshotJob_t );
	job.finished = 0;
	job.header = hdr;
	job.header.payloadBytes = runningOffset - sizeof( hdr );
	V_memcpy( job.directory, dir, sizeof( dir ) );
	job.Block( job.directory, sizeof( job.directory ) );
	for ( int i = 0; i < ARRAYSIZE( pChunks ); ++i )
	{
		job.chunks[i].Swap( *pChunks[i] );
		job.Block( job.chunks[i].Base(), job.chunks[i].TellMaxPut() );
		if ( chunkIDs[i] == RPMSAVE_CHUNK_WRLD )
		{
			job.world.records.Swap( world.records );
			job.world.tail.Swap( world.tail );
			job.Block( job.world.records.Base(), job.world.records.TellMaxPut() );
			job.Block( job.world.tail.Base(), job.world.tail.TellMaxPut() );
		}
	}
	job.cells.Swap( cells );
	job.historyCount = job.cells.Count();
	job.Block( &job.historyCount, sizeof( job.historyCount ) );
	FOR_EACH_VEC( job.cells, i )
	{
		RPMCachedMap *cell = job.cells[i];
		cell->AddRef();
		job.Block( &cell->Info(), sizeof( RPMCachedMap::Prefix ) );
		job.Block( cell->Data(), cell->Info().bytes );
	}
	char gameDir[MAX_PATH];
	engine->GetGameDir( gameDir, sizeof( gameDir ) );
	V_MakeAbsolutePath( job.gameDir, sizeof( job.gameDir ), gameDir );
	V_strncpy( job.slot, szSlot, sizeof( job.slot ) );

	const bool background = sv_rpm_save_background.GetBool() && !engine->IsPaused();
	if ( !engine->IsPaused() )
	{
		// Ask for the current client frame and casings before disk I/O.
		// The client holds them until this generation has been published.
		if ( ++s_capture > INT_MAX ) s_capture = 1;
		job.capture = s_capture;
		engine->ClientCommand( pPlayer->edict(), "rpm_save_stage %u %u\n", job.capture, saveFlags );
	}
	const bool ok = SubmitSnapshot( background );
	if ( sv_rpm_save_debug.GetBool() )
		Msg( "[rpm-slot] %s world=%.2f global=%.2f handoff=%.2f async=%d\n", szSlot,
			1000 * ( startGlobals - startWorld ), 1000 * ( startPack - startGlobals ),
			1000 * ( Plat_FloatTime() - startPack ), (int)( s_saveThread != NULL ) );
	return ok;
}

// Source consumes progress_enable once per map. In-game doors, quickload
// and death reload do not go through the New Game or Load menu actions.
// A listen server shares the command buffer with the local GameUI.
static void EnableLocalLoadingScreen()
{
	if ( !engine->IsDedicatedServer() )
		engine->ServerCommand( "progress_enable\n" );
}

bool CHL2RPMSaveSystem::BeginLoadGameFromSlot( const char *pszSlotName )
{
	FinishSnapshot( true );
	char szSlot[128];
	SanitizeSaveSlotName( pszSlotName, szSlot, sizeof( szSlot ) );

	char szFileRel[MAX_PATH];
	Q_snprintf( szFileRel, sizeof( szFileRel ), "%s/%s%s", HL2RPM_SAVE_DIR, szSlot, HL2RPM_SAVE_EXT );

	CUtlBuffer fileBuf;
	if ( !filesystem->ReadFile( szFileRel, "MOD", fileBuf ) )
	{
		Warning( "[hl2rpm_save] Save file '%s' not found.\n", szFileRel );
		return false;
	}

	if ( fileBuf.TellMaxPut() < (int)sizeof( RPMSaveFileHeader_t ) )
	{
		Warning( "[hl2rpm_save] Save file '%s' is truncated.\n", szFileRel );
		return false;
	}

	RPMSaveFileHeader_t hdr;
	fileBuf.Get( &hdr, sizeof( hdr ) );
	if ( memcmp( hdr.magic, HL2RPM_SAVE_MAGIC_STR, 8 ) != 0 || hdr.formatVersion != HL2RPM_SAVE_FORMAT_VERSION )
	{
		Warning( "[hl2rpm_save] Save file '%s' has unsupported magic/version.\n", szFileRel );
		return false;
	}

	const int remainingBytes = fileBuf.GetBytesRemaining();
	if ( !IsCheckpointMapName( hdr.mapName, sizeof( hdr.mapName ) ) ||
		(uint64)remainingBytes < hdr.payloadBytes || !hdr.chunkCount || hdr.chunkCount > 32u ||
		hdr.payloadBytes < hdr.chunkCount * sizeof( RPMSaveChunkDesc_t ) )
	{
		Warning( "[hl2rpm_save] Save file '%s' payload size mismatch.\n", szFileRel );
		return false;
	}

	const CRC32_t actualCRC = CRC32_ProcessSingleBuffer( fileBuf.PeekGet(), (int)hdr.payloadBytes );
	if ( actualCRC != hdr.payloadCRC32 )
	{
		Warning( "[hl2rpm_save] Save file '%s' failed CRC32 integrity check!\n", szFileRel );
		return false;
	}

	CUtlVector<RPMSaveChunkDesc_t> dir;
	dir.SetCount( (int)hdr.chunkCount );
	fileBuf.Get( dir.Base(), (int)( hdr.chunkCount * sizeof( RPMSaveChunkDesc_t ) ) );

	// The payload length in the header is the validated range. Reject
	// truncated/overlapping chunks before touching any existing world state.
	const uint64 dataStart = sizeof( hdr ) + dir.Count() * sizeof( RPMSaveChunkDesc_t );
	const uint64 end = sizeof( hdr ) + hdr.payloadBytes;
	bool hasWorld = false, hasPlayer = false, hasGlobal = false;
	for ( int i = 0; i < dir.Count(); ++i )
	{
		const RPMSaveChunkDesc_t &chunk = dir[i];
		if ( chunk.offset < dataStart || chunk.offset > end || chunk.byteSize > end - chunk.offset )
			return false;
		for ( int j = 0; j < i; ++j )
		{
			if ( chunk.fourCC == dir[j].fourCC || ( chunk.offset < dir[j].offset + dir[j].byteSize &&
				dir[j].offset < chunk.offset + chunk.byteSize ) )
				return false;
		}
		if ( chunk.fourCC == RPMSAVE_CHUNK_WRLD ) hasWorld = chunk.byteSize >= sizeof( RPMMapStateHeader_t );
		if ( chunk.fourCC == RPMSAVE_CHUNK_PLYR ) hasPlayer = chunk.byteSize > 0;
		if ( chunk.fourCC == RPMSAVE_CHUNK_GLOB ) hasGlobal = chunk.byteSize > 0;
	}
	if ( !hasWorld || !hasPlayer || !hasGlobal ) return false;

	m_PendingGlobalChunk.Purge();
	m_PendingWorldChunk.Purge();

	const uint8 *pRawFile = (const uint8 *)fileBuf.Base();

	for ( uint32 c = 0; c < hdr.chunkCount; ++c )
	{
		const RPMSaveChunkDesc_t &cd = dir[(int)c];
		const void *pChunkData = pRawFile + cd.offset;
		if ( cd.fourCC == RPMSAVE_CHUNK_GLOB )
		{
			m_PendingGlobalChunk.Put( pChunkData, (int)cd.byteSize );
		}
		else if ( cd.fourCC == RPMSAVE_CHUNK_WRLD )
		{
			m_PendingWorldChunk.Put( pChunkData, (int)cd.byteSize );
		}
		else if ( cd.fourCC == RPMSAVE_CHUNK_PLYR )
		{
			CUtlBuffer plyrBuf( pChunkData, (int)cd.byteSize, CUtlBuffer::READ_ONLY );
			if ( !DeserializePlayerStruct( plyrBuf, m_PendingPlayerState ) )
				return false;
		}
		else if ( cd.fourCC == RPMSAVE_CHUNK_HIST )
		{
			CUtlBuffer histBuf( pChunkData, (int)cd.byteSize, CUtlBuffer::READ_ONLY );
			if ( !ReadHistoryChunk( histBuf ) ) return false;
		}
	}

	m_ePendingMode = PENDING_LOAD_SAVE;
	m_PendingLoadSlot = szSlot;
	m_PendingTargetMap = hdr.mapName;

	// Ensure server is unpaused and issue clean 'map <mapName>'
	engine->SetPausedForced( false, -1.0f );
	EnableLocalLoadingScreen();
	engine->ServerCommand( CFmtStr( "unpause nomsg\ndeathmatch 0\n%smap \"%s\"\n",
		gpGlobals->maxClients == 1 ? "" : "maxplayers 1\n", hdr.mapName ).Access() );
	return true;
}

bool CHL2RPMSaveSystem::ReloadMostRecentSaveOrRestart()
{
	FinishSnapshot( true );
	FileFindHandle_t hFind = FILESYSTEM_INVALID_FIND_HANDLE;
	uint64 bestTimestamp = 0;
	char szBestSlot[128] = "";

	for ( const char *pszFile = filesystem->FindFirstEx( "SAVE/*.rpmsav", "MOD", &hFind );
		  pszFile != NULL;
		  pszFile = filesystem->FindNext( hFind ) )
	{
		// Skip unvalidated dangerous autosaves
		if ( !Q_stricmp( pszFile, "autosavedangerous.rpmsav" ) )
			continue;

		char szRel[MAX_PATH];
		Q_snprintf( szRel, sizeof( szRel ), "SAVE/%s", pszFile );
		FileHandle_t fh = filesystem->Open( szRel, "rb", "MOD" );
		if ( fh != FILESYSTEM_INVALID_HANDLE )
		{
			RPMSaveFileHeader_t hdr;
			if ( filesystem->Read( &hdr, sizeof( hdr ), fh ) == (int)sizeof( hdr ) &&
				 memcmp( hdr.magic, HL2RPM_SAVE_MAGIC_STR, 8 ) == 0 &&
				 hdr.saveTimestampUTC >= bestTimestamp )
			{
				bestTimestamp = hdr.saveTimestampUTC;
				Q_StripExtension( pszFile, szBestSlot, sizeof( szBestSlot ) );
			}
			filesystem->Close( fh );
		}
	}
	if ( hFind != FILESYSTEM_INVALID_FIND_HANDLE )
		filesystem->FindClose( hFind );

	if ( szBestSlot[0] )
		return BeginLoadGameFromSlot( szBestSlot );

	// No saves exist yet in this playthrough: cleanly restart the current map
	const char *pszCurMap = STRING( gpGlobals->mapname );
	if ( pszCurMap && pszCurMap[0] )
	{
		engine->SetPausedForced( false, -1.0f );
		EnableLocalLoadingScreen();
		engine->ServerCommand( CFmtStr( "map %s\n", pszCurMap ).Access() );
		return true;
	}
	return false;
}

bool CHL2RPMSaveSystem::PerformAutoSave( bool bDangerous )
{
	if ( bDangerous )
		return SaveGameToSlot( "autosavedangerous", RPMSAVE_FLAG_AUTOSAVE | RPMSAVE_FLAG_DANGEROUS, NULL );
	return SaveGameToSlot( "autosave", RPMSAVE_FLAG_AUTOSAVE, NULL );
}

bool CHL2RPMSaveSystem::CommitDangerousAutoSave()
{
	if ( s_saveJob && ( s_saveJob->header.flags & RPMSAVE_FLAG_DANGEROUS ) )
	{
		// Only the main thread reads or writes confirmed. If the worker
		// fails, the existing autosave still must not be replaced.
		s_saveJob->confirmed = true;
		return true;
	}
	if ( !s_danger ) return false;
	FinishSnapshot( true );
	return PublishConfirmed( sv_rpm_save_background.GetBool() && !engine->IsPaused(), true );
}

bool CHL2RPMSaveSystem::DeleteSaveSlot( const char *pszSlotName )
{
	FinishSnapshot( true );
	char szSlot[128];
	SanitizeSaveSlotName( pszSlotName, szSlot, sizeof( szSlot ) );
	if ( !V_stricmp( szSlot, "autosavedangerous" ) ) ForgetUnconfirmed();
	CFmtStr savPath( "SAVE/%s.rpmsav", szSlot );
	CFmtStr tgaPath( "SAVE/%s.tga", szSlot );
	CFmtStr shlPath( "SAVE/%s%s", szSlot, HL2RPM_SHELLS_EXT );
	const bool bExists = filesystem->FileExists( savPath.Access(), "MOD" );
	if ( bExists )
		filesystem->RemoveFile( savPath.Access(), "MOD" );
	if ( filesystem->FileExists( tgaPath.Access(), "MOD" ) )
		filesystem->RemoveFile( tgaPath.Access(), "MOD" );
	if ( filesystem->FileExists( shlPath.Access(), "MOD" ) )
		filesystem->RemoveFile( shlPath.Access(), "MOD" );
	return bExists;
}

//-----------------------------------------------------------------------------
// Deterministic Level Transition (replaces changelevel2 / .HL1)
//-----------------------------------------------------------------------------
void CHL2RPMSaveSystem::CollectTransitionCarriedEntities(
	const char *pszLandmarkName,
	const Vector &vecLandmarkOrigin,
	CUtlVector<EHANDLE> &outHandles,
	CUtlVector<TransitionCarriedEnt_t> &outCarried,
	CRPMStringSymbolTable &transitionSyms )
{
	outHandles.RemoveAll();
	outCarried.RemoveAll();
	transitionSyms.Reset();

	if ( !pszLandmarkName || !pszLandmarkName[0] )
		return;

	// Collect all trigger_transition brush volumes sharing the landmark's targetname
	CUtlVector<CBaseTrigger *> transitionVolumes;
	for ( CBaseEntity *pTrig = gEntList.FindEntityByName( NULL, pszLandmarkName );
		  pTrig != NULL;
		  pTrig = gEntList.FindEntityByName( pTrig, pszLandmarkName ) )
	{
		if ( FClassnameIs( pTrig, "trigger_transition" ) )
		{
			if ( CBaseTrigger *pBT = dynamic_cast<CBaseTrigger *>( pTrig ) )
				transitionVolumes.AddToTail( pBT );
		}
	}

	for ( CBaseEntity *pEnt = gEntList.FirstEnt(); pEnt != NULL; pEnt = gEntList.NextEnt( pEnt ) )
	{
		if ( ShouldSkipMapEntityOnSave( pEnt ) )
			continue;

		const int caps = pEnt->ObjectCaps();
		if ( !( caps & FCAP_ACROSS_TRANSITION ) || ( caps & FCAP_DONT_SAVE ) )
			continue;

		const char *pszClass = pEnt->GetClassname();
		if ( !pszClass || !pszClass[0] )
			continue;

		// Never carry world brushes, triggers, logical entities, or fixed map fixtures
		if ( pEnt->IsBSPModel() ||
			 dynamic_cast<CBaseTrigger *>( pEnt ) != NULL ||
			 dynamic_cast<CLogicalEntity *>( pEnt ) != NULL )
		{
			continue;
		}

		// Restrict cross-level carrying to genuinely portable dynamic entities
		// (NPCs, loose weapons/items, vehicles, ragdolls, movable VPhysics props),
		// never static overlap fixtures (env_*, light_*, info_*, ambient_generic, doors, terminals, etc.)!
		const bool bIsPortable =
			( pEnt->MyNPCPointer() != NULL ) ||
			( dynamic_cast<CBaseCombatWeapon *>( pEnt ) != NULL ) ||
			( pEnt->GetServerVehicle() != NULL ) ||
			( Q_strnicmp( pszClass, "prop_physics", 12 ) == 0 ) ||
			( !Q_stricmp( pszClass, "prop_ragdoll" ) ) ||
			( !Q_stricmp( pszClass, "physics_prop_ragdoll" ) ) ||
			( Q_strnicmp( pszClass, "item_", 5 ) == 0 ) ||
			( !Q_stricmp( pszClass, "rpm_item" ) ) ||
			( !Q_stricmp( pszClass, "weapon_striderbuster" ) ) ||
			( Q_strnicmp( pszClass, "grenade_", 8 ) == 0 ) ||
			( pEnt->GetMoveType() == MOVETYPE_VPHYSICS &&
			  Q_strnicmp( pszClass, "prop_door", 9 ) != 0 &&
			  Q_strnicmp( pszClass, "prop_dynamic", 12 ) != 0 &&
			  Q_stricmp( pszClass, "rpm_terminal" ) != 0 &&
			  Q_stricmp( pszClass, "loot_container" ) != 0 );

		if ( !bIsPortable )
			continue;

		// Must be inside at least one trigger_transition volume (or within 512u of landmark if mapper placed none)
		bool bInside = false;
		const Vector center = pEnt->WorldSpaceCenter();
		if ( transitionVolumes.Count() > 0 )
		{
			for ( int v = 0; v < transitionVolumes.Count(); ++v )
			{
				if ( transitionVolumes[v]->PointIsWithin( center ) )
				{
					bInside = true;
					break;
				}
			}
		}
		else
		{
			bInside = ( center.DistToSqr( vecLandmarkOrigin ) <= ( 384.0f * 384.0f ) );
		}

		if ( !bInside )
			continue;

		outHandles.AddToTail( pEnt );

		TransitionCarriedEnt_t &ce = outCarried[outCarried.AddToTail()];
		ce.classname = pEnt->GetClassname();
		ce.modelName = ( pEnt->GetModelName() != NULL_STRING ) ? STRING( pEnt->GetModelName() ) : "";
		ce.targetName = ( pEnt->GetEntityName() != NULL_STRING ) ? STRING( pEnt->GetEntityName() ) : "";
		ce.spawnFlags = pEnt->GetSpawnFlags();
		ce.skin = pEnt->GetBaseAnimating() ? pEnt->GetBaseAnimating()->m_nSkin : 0;
		ce.body = pEnt->GetBaseAnimating() ? pEnt->GetBaseAnimating()->m_nBody : 0;
		ce.offsetFromLandmark = pEnt->GetAbsOrigin() - vecLandmarkOrigin;
		ce.angles = pEnt->GetAbsAngles();

		CHL2RPMSaveAdapter entSave( &ce.entityDataBlob, &transitionSyms, NULL );
		entSave.SetLandmarkOffset( true, vecLandmarkOrigin );
		entSave.SetSavedTimeBase( gpGlobals->curtime, gpGlobals->tickcount );
		ce.entityDataBlob.PutFloat( gpGlobals->curtime );
		ce.entityDataBlob.PutInt( gpGlobals->tickcount );
		pEnt->Save( entSave );

		CUtlVector<RPMSavePhysicsTarget_t> singlePhys;
		RPMSavePhysicsTarget_t pt = { 1u, pEnt, true };
		singlePhys.AddToTail( pt );
		HL2RPMSavePhysics::WritePhysicsBlock( ce.physicsBlob, singlePhys, true, vecLandmarkOrigin );
	}
}

void CHL2RPMSaveSystem::SpawnTransitionCarriedEntities( const Vector &vecNewLandmarkOrigin, const CRPMStringSymbolTable &transitionSyms )
{
	for ( int i = 0; i < m_PendingTransitionCarried.Count(); ++i )
	{
		TransitionCarriedEnt_t &ce = m_PendingTransitionCarried[i];
		const Vector targetPos = vecNewLandmarkOrigin + ce.offsetFromLandmark;

		// On an unvisited target map, if the mapper placed an identical overlap-corridor prop
		// at the exact same landmark-relative spot, remove the untouched BSP twin before spawning the carried one.
		if ( !m_bTransitionTargetWasVisited )
		{
			for ( int b = 0; b < m_InitialBSPEntities.Count(); ++b )
			{
				CBaseEntity *pBspEnt = m_InitialBSPEntities[b].hEntity.Get();
				if ( !pBspEnt || pBspEnt->IsMarkedForDeletion() )
					continue;
				if ( Q_stricmp( m_InitialBSPEntities[b].classname.Get(), ce.classname.Get() ) != 0 )
					continue;
				if ( !ce.modelName.IsEmpty() && Q_stricmp( m_InitialBSPEntities[b].initialModel.Get(), ce.modelName.Get() ) != 0 )
					continue;
				if ( pBspEnt->GetAbsOrigin().DistToSqr( targetPos ) <= ( 4.0f * 4.0f ) )
				{
					UTIL_RemoveImmediate( pBspEnt );
					break;
				}
			}
		}

		CBaseEntity *pCreated = CreateEntityByName( ce.classname.Get() );
		if ( !pCreated )
			continue;

		pCreated->SetAbsOrigin( targetPos );
		pCreated->SetAbsAngles( ce.angles );
		pCreated->AddSpawnFlags( ce.spawnFlags );
		if ( !ce.targetName.IsEmpty() )
			pCreated->SetName( AllocPooledString( ce.targetName.Get() ) );
		if ( !ce.modelName.IsEmpty() )
		{
			CBaseEntity::PrecacheModel( ce.modelName.Get() );
			pCreated->SetModelName( AllocPooledString( ce.modelName.Get() ) );
			if ( FClassnameIs( pCreated, "npc_citizen" ) )
			{
				pCreated->KeyValue( "citizentype", "4" );
				pCreated->KeyValue( "model", ce.modelName.Get() );
			}
		}
		if ( CBaseAnimating *pAnim = pCreated->GetBaseAnimating() )
		{
			pAnim->m_nSkin = ce.skin;
			pAnim->m_nBody = ce.body;
		}
		const bool bDeferCarriedSpawn =
			( dynamic_cast<CLogicalEntity *>( pCreated ) != NULL ) ||
			FClassnameIs( pCreated, "ambient_generic" );
		if ( CPropVehicle *car = dynamic_cast<CPropVehicle *>( pCreated ) )
		{
			const int prefix = sizeof( float ) + sizeof( int );
			const int len = ce.entityDataBlob.TellMaxPut() - prefix;
			if ( len <= 0 || !SpawnSavedVehicle( car, (const byte *)ce.entityDataBlob.Base() + prefix, len, transitionSyms ) )
			{
				Warning( "[hl2rpm_save] Vehicle transfer failed for %s\n", ce.classname.Get() );
				if ( !car->IsMarkedForDeletion() ) UTIL_Remove( car );
				continue;
			}
		}
		else if ( !bDeferCarriedSpawn )
		{
			DispatchSpawn( pCreated );
			if ( pCreated->IsMarkedForDeletion() )
				continue;
		}

		if ( ce.entityDataBlob.TellMaxPut() > (int)( sizeof( float ) + sizeof( int ) ) )
		{
			CUtlBuffer rb( ce.entityDataBlob.Base(), ce.entityDataBlob.TellMaxPut(), CUtlBuffer::READ_ONLY );
			const float savedTime = rb.GetFloat();
			const int savedTick = rb.GetInt();
			CHL2RPMRestoreAdapter restore( &rb, &transitionSyms, NULL );
			restore.SetTimeRebase( savedTime, gpGlobals->curtime, savedTick, gpGlobals->tickcount );
			restore.SetLandmarkOffset( true, vecNewLandmarkOrigin );
			pCreated->Restore( restore );
		}

		pCreated->Activate();
		pCreated->OnRestore();
		if ( pCreated->GetModelName() != NULL_STRING )
		{
			const char *pszMdl = STRING( pCreated->GetModelName() );
			if ( pszMdl && pszMdl[0] && pszMdl[0] != '*' )
			{
				const int idx = CBaseEntity::PrecacheModel( pszMdl );
				if ( idx > 0 && pCreated->GetModelIndex() != idx )
					pCreated->SetModelIndex( idx );
			}
		}

		if ( ce.physicsBlob.TellMaxPut() > 0 )
		{
			CRPMEntityRemapTable singleRemap;
			singleRemap.RegisterRestoreEntity( 1u, pCreated );
			CUtlBuffer pb( ce.physicsBlob.Base(), ce.physicsBlob.TellMaxPut(), CUtlBuffer::READ_ONLY );
			HL2RPMSavePhysics::RestorePhysicsBlock( pb, singleRemap, true, vecNewLandmarkOrigin );
		}
	}
}

bool CHL2RPMSaveSystem::BeginLevelTransition( const char *pszNextMap, const char *pszLandmarkName, CBaseEntity *pChangeLevelTrigger, int expectedArrival )
{
	FinishSnapshot( true );
	if ( !pszNextMap || !pszNextMap[0] )
		return false;

	CBasePlayer *pPlayer = UTIL_GetLocalPlayer();
	if ( !pPlayer || !pPlayer->IsAlive() )
		return false;

	if ( HasPendingRestore() )
		return false;
	char szCurBare[64], szNextBare[64];
	NormalizeBareMapName( STRING( gpGlobals->mapname ), szCurBare, sizeof( szCurBare ) );
	NormalizeBareMapName( pszNextMap, szNextBare, sizeof( szNextBare ) );

	MeridianCell cell;
	MeridianService service;
	const bool linked = cell.Load( szCurBare, pszLandmarkName, szNextBare, &service );
	// Also cover direct changelevel2 requests that never touch a trigger.
	if ( IsStreetLink( pszLandmarkName ) && !StreetExitReady( szNextBare, pszLandmarkName, linked ) )
		return false;

	const bool interior = IsInteriorLink( pszLandmarkName );
	if ( interior )
	{
		// A one-way/missing cell record would silently lose the clock and
		// weather hand-off. Fail here, before dropping props or saving.
		if ( !linked || !InteriorEntry( pszLandmarkName ) )
		{
			Warning( "[meridian] Missing reciprocal link or %s_entry for %s -> %s\n",
				pszLandmarkName, szCurBare, szNextBare );
			return false;
		}
		if ( !engine->IsMapValid( CFmtStr( "maps/%s.bsp", szNextBare ) ) )
		{
			Warning( "[meridian] Unavailable interior maps/%s.bsp\n", szNextBare );
			return false;
		}
	}

	// Recheck the timetable at the transition itself. A dialog may have
	// stayed open, a map may be missing or an input may have been delayed.
	// Never consume any game time or mutate the source on refusal.
	int arrival = 0;
	if ( service.minutes )
	{
		const int due = service.interval ? 0 : RPMState::GetVar( service.departure );
		const double now = RPMState::GameHours() * 60.0 + 0.0001;
		float hours;
		arrival = service.Arrival( now, due );
		if ( !arrival || !RPMState::GetFlag( service.ticket ) || !WorldClock_GetHours( hours ) )
		{
			Warning( "[meridian] Service %s unavailable or already departed\n", pszLandmarkName );
			return false;
		}
	}

	if ( expectedArrival && expectedArrival != arrival )
	{
		RPMLogic::Toast( pPlayer, "ui", RPMLogic::IsRussian() ?
			"Поезд ушёл. Проверьте время следующего рейса." : "Train departed. Check the next departure.", "" );
		return false;
	}

	HL2RPMSavePhysics::ForceDropPlayerCarriedObjects();

	// Sync world clock & weather into cross-level static snapshots before leaving
	if ( CEnvWeather *pW = GetWeatherEntity() )
		pW->StoreWorldWeather();

	// Locate outgoing landmark on current map
	Vector vecOldLandmark = pPlayer->GetAbsOrigin();
	if ( pszLandmarkName && pszLandmarkName[0] )
	{
		for ( CBaseEntity *pLM = gEntList.FindEntityByName( NULL, pszLandmarkName );
			  pLM != NULL;
			  pLM = gEntList.FindEntityByName( pLM, pszLandmarkName ) )
		{
			if ( FClassnameIs( pLM, "info_landmark" ) || FClassnameIs( pLM, "info_target" ) )
			{
				vecOldLandmark = pLM->GetAbsOrigin();
				break;
			}
		}
	}

	// Capture FCAP_ACROSS_TRANSITION entities (and exclude them from outgoing map snapshot so they don't duplicate!)
	CUtlVector<EHANDLE> carriedHandles;
	if ( interior )
	{
		// Bags on the counter and everyone waiting by the door belong to
		// this room. Keep them in its snapshot. Inventory is saved below.
		m_PendingTransitionCarried.RemoveAll();
		m_PendingTransitionSymbols.Reset();
	}
	else
	{
		CollectTransitionCarriedEntities( pszLandmarkName, vecOldLandmark, carriedHandles, m_PendingTransitionCarried, m_PendingTransitionSymbols );
	}

	// Save outgoing map snapshot into m_SessionMapCache + SAVE/_session/<curMap>.rpmhl1
	CUtlBuffer outgoing;
	if ( !WriteCurrentMapState( outgoing, &carriedHandles ) )
	{
		m_PendingTransitionCarried.RemoveAll();
		Warning( "[hl2rpm_save] Could not capture source map. Transition cancelled.\n" );
		return false;
	}

	// A cancelled crossing must not start any journeys. The old map
	// blob stays a snapshot of the moment before the party split.
	if ( interior )
		RPMLogic::NoteMapLeave( pPlayer, szNextBare, InteriorEntry( pszLandmarkName ) );

	SaveMapBlobToSessionDisk( szCurBare, outgoing );
	RPMCachedMap *pOutgoingBlob = new RPMCachedMap( szCurBare, outgoing );
	int existingIdx = m_SessionMapCache.Find( szCurBare );
	if ( existingIdx != m_SessionMapCache.InvalidIndex() )
	{
		m_SessionMapCache[existingIdx]->Release();
		m_SessionMapCache[existingIdx] = pOutgoingBlob;
	}
	else
	{
		m_SessionMapCache.Insert( szCurBare, pOutgoingBlob );
	}

	// Capture player state with origin stored relative to vecOldLandmark
	WritePlayerStateToStruct( pPlayer, m_PendingPlayerState, NULL );
	m_PendingPlayerState.origin -= vecOldLandmark;
	m_PendingPlayerState.vehiclePersistId = RPM_PERSIST_ID_INVALID; // Unless vehicle transition is explicitly wired

	m_ePendingMode = PENDING_TRANSITION;
	m_PendingTargetMap = szNextBare;
	m_PendingLandmarkName = pszLandmarkName ? pszLandmarkName : "";
	s_CellTransition.active = linked;
	s_CellTransition.arrivalMinute = arrival;
	if ( s_CellTransition.active )
	{
		WorldClock_GetSnapshot( s_CellTransition.clock, s_CellTransition.hour, s_CellTransition.scale, s_CellTransition.dayLength );
		s_CellTransition.weather = GetWeatherEntity() != NULL;
		if ( s_CellTransition.weather )
			GetWeatherEntity()->SnapshotCellWeather();
		s_CellTransition.landmark.Init( vecOldLandmark.x + cell.origin.x, vecOldLandmark.y + cell.origin.y );
		s_CellTransition.landmark += service.offset;
		MeridianPrintPosition( "leave", pPlayer->GetAbsOrigin(), pPlayer );
	}

	if ( sv_rpm_save_debug.GetBool() )
	{
		Msg( "[hl2rpm_save] Transition '%s' -> '%s' via landmark '%s' (carried=%d)\n",
			szCurBare, szNextBare, m_PendingLandmarkName.Get(), m_PendingTransitionCarried.Count() );
	}

	// Use standard MP-clean 'changelevel <nextMap>' (keeps loopback client connected, bypasses broken .HL1!)
	EnableLocalLoadingScreen();
	engine->ServerCommand( CFmtStr( "changelevel %s\n", szNextBare ).Access() );
	return true;
}
