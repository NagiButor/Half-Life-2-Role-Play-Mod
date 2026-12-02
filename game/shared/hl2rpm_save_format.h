//========= HL2RPM ============================================================//
//
// Purpose: Binary container & world-delta structures for the standalone x64
//          HL2RPM Save/Load & Level-Transition System (hl2rpm_save_system).
//
// Shared between server.dll (serializer/restorer) and client.dll (fast header
// browser, thumbnail capture, Main/Pause Menu Save & Load pages).
//
//=============================================================================//
#ifndef HL2RPM_SAVE_FORMAT_H
#define HL2RPM_SAVE_FORMAT_H
#pragma once

#include "tier0/basetypes.h"
#include "tier0/dbg.h"

#define HL2RPM_SAVE_DIR				"SAVE"
#define HL2RPM_SAVE_SESSION_DIR		"SAVE/_session"
#define HL2RPM_SAVE_EXT				".rpmsav"
#define HL2RPM_MAPSTATE_EXT			".rpmhl1"
#define HL2RPM_PAUSE_THUMB_REL		"SAVE/_pause_thumb.tga"
#define HL2RPM_RESTORE_DECALS_REL	"SAVE/_session/_restore_decals.bin"
#define HL2RPM_DECALS_REPLAY_MAGIC	MAKE_RPMSAVE_FOURCC( 'D', 'E', 'C', 'L' )
#define HL2RPM_DECAL_FLAG_PERMANENT	0x01
#define HL2RPM_SHELLS_EXT			".rpmshells"
#define HL2RPM_RESTORE_SHELLS_REL	"SAVE/_session/_restore_shells.bin"
#define HL2RPM_SHELLS_REPLAY_MAGIC	MAKE_RPMSAVE_FOURCC( 'S', 'H', 'L', 'L' )

#define HL2RPM_SAVE_MAGIC_STR		"RPMSAV01"
#define HL2RPM_MAPSTATE_MAGIC_STR	"RPMHL101"
#define HL2RPM_SAVE_FORMAT_VERSION	1u
#define HL2RPM_MAPSTATE_VERSION		1u

#define HL2RPM_THUMB_WIDTH			512
#define HL2RPM_THUMB_HEIGHT			288

#define MAKE_RPMSAVE_FOURCC( a, b, c, d ) \
	( (uint32)(uint8)(a) | ( (uint32)(uint8)(b) << 8 ) | ( (uint32)(uint8)(c) << 16 ) | ( (uint32)(uint8)(d) << 24 ) )

enum RPMSaveChunkFourCC_t : uint32
{
	RPMSAVE_CHUNK_SYMB = MAKE_RPMSAVE_FOURCC( 'S', 'Y', 'M', 'B' ),
	RPMSAVE_CHUNK_GLOB = MAKE_RPMSAVE_FOURCC( 'G', 'L', 'O', 'B' ),
	RPMSAVE_CHUNK_WRLD = MAKE_RPMSAVE_FOURCC( 'W', 'R', 'L', 'D' ),
	RPMSAVE_CHUNK_PLYR = MAKE_RPMSAVE_FOURCC( 'P', 'L', 'Y', 'R' ),
	RPMSAVE_CHUNK_HIST = MAKE_RPMSAVE_FOURCC( 'H', 'I', 'S', 'T' ),
};

enum RPMSaveFlags_t : uint32
{
	RPMSAVE_FLAG_NONE		= 0,
	RPMSAVE_FLAG_AUTOSAVE	= ( 1u << 0 ),
	RPMSAVE_FLAG_QUICKSAVE	= ( 1u << 1 ),
	RPMSAVE_FLAG_DANGEROUS	= ( 1u << 2 ),
	RPMSAVE_FLAG_TRANSITION	= ( 1u << 3 ),
};

enum RPMEntityKind_t : uint8
{
	RPM_ENTKIND_WORLDSPAWN		= 0,
	RPM_ENTKIND_BSP_ORIGINAL	= 1,
	RPM_ENTKIND_DYNAMIC_SPAWNED	= 2,
};

enum RPMDynamicSpawnTier_t : uint8
{
	RPM_SPAWNTIER_ANCHOR_ENV	= 0,	// Logical, templates, brushes, deferred lights, timecycle, weather
	RPM_SPAWNTIER_PROPS_ITEMS	= 1,	// Props, containers, rpm_item, rpm_terminal, ragdolls, vehicles
	RPM_SPAWNTIER_WEAPONS		= 2,	// World & owned weapons, wearables
	RPM_SPAWNTIER_NPCS			= 3,	// CAI_BaseNPC subclasses, rpm_spawner
	RPM_SPAWNTIER_CONSTRAINTS	= 4,	// Dynamic CPhysConstraint & physics controllers
	RPM_SPAWNTIER_COUNT			= 5,
};

// Persistent entity identifier inside a single map snapshot:
//   0xFFFFFFFFu = NULL / invalid entity
//   0           = worldspawn (entindex 0)
//   0x7FFFFFFEu = local player sentinel (entindex 1)
//   1..N        = map/dynamic entities
#define RPM_PERSIST_ID_INVALID	0xFFFFFFFFu
#define RPM_PERSIST_ID_WORLD	0u
#define RPM_PERSIST_ID_PLAYER	0x7FFFFFFEu

#pragma pack( push, 1 )

// Fixed 384-byte header at offset 0 of every .rpmsav file.
// Readable directly by CRPMMainMenu / Save-Load browser without decompressing chunks.
struct RPMSaveFileHeader_t
{
	char	magic[8];				// "RPMSAV01"
	uint32	formatVersion;			// HL2RPM_SAVE_FORMAT_VERSION
	uint32	flags;					// RPMSaveFlags_t bitmask
	uint64	saveTimestampUTC;		// Unix epoch seconds (time(NULL))
	float	totalPlaytimeSec;		// Cumulative playthrough seconds
	int32	worldDay;				// RPMWorld day counter (>= 1)
	float	worldHours;				// Time of day 0..24
	int32	playerLevel;			// Character RPG level
	int32	playerHealth;			// Current HP
	int32	playerMaxHealth;		// Max HP
	int32	playerArmor;			// Current suit/armor points
	int32	suitTheme;				// RPMUI::Theme_t worn suit
	uint32	chunkCount;				// Number of RPMSaveChunkDesc_t entries following header
	uint32	payloadCRC32;			// CRC32 over all bytes after RPMSaveFileHeader_t
	uint64	payloadBytes;			// Total bytes after RPMSaveFileHeader_t
	char	mapName[64];			// Bare BSP name, e.g. "d1_trainstation_01"
	char	locationName[64];		// Localized zone / chapter name (UTF-8)
	char	activeQuest[64];		// Localized tracked quest title (UTF-8)
	char	playerName[32];			// Character name (UTF-8)
	char	saveTitle[64];			// User or system label (UTF-8)
	uint8	reserved[24];			// Reserved for future header fields (zeroed)
};
COMPILE_TIME_ASSERT( sizeof( RPMSaveFileHeader_t ) == 384 );

struct RPMSaveChunkDesc_t
{
	uint32	fourCC;
	uint32	version;
	uint64	offset;					// Byte offset from start of file
	uint64	byteSize;				// Byte length of chunk payload
};
COMPILE_TIME_ASSERT( sizeof( RPMSaveChunkDesc_t ) == 24 );

// Per-map .rpmhl1 header (used both in standalone _session/<map>.rpmhl1 files and in 'WRLD'/'HIST')
struct RPMMapStateHeader_t
{
	char	magic[8];				// "RPMHL101"
	uint32	version;				// HL2RPM_MAPSTATE_VERSION
	char	mapName[64];			// Bare BSP name
	float	savedCurtime;			// gpGlobals->curtime when snapshot was taken
	int32	savedTickCount;			// gpGlobals->tickcount when snapshot was taken
	uint32	tombstoneCount;			// Removed BSP entities
	uint32	entityCount;			// Saved non-player entities (worldspawn + BSP + dynamic)
	uint32	symbolTableOffset;		// Offset within map blob to local string symbol table
	uint32	symbolTableBytes;
	uint32	entityTableOffset;
	uint32	physicsBlockOffset;
	uint32	aiBlockOffset;
	uint32	eventQueueOffset;
	uint32	vscriptBlockOffset;
	uint32	reserved[4];
};
COMPILE_TIME_ASSERT( sizeof( RPMMapStateHeader_t ) == 136 );

// Deterministic BSP entity identity recorded immediately after MapEntity_ParseAllEntities
struct RPMEntityMatchKey_t
{
	int32	hammerId;				// m_iHammerID (primary key when != 0)
	int32	spawnOrderIndex;		// Deterministic parse index within BSP lump
	int32	qOriginX;				// Half-unit quantized initial origin (floor(x * 2 + 0.5))
	int32	qOriginY;
	int32	qOriginZ;
	uint32	classnameSym;			// Symbol index in map symbol table
	uint32	initialModelSym;		// Initial model / brush "*N" symbol index
};
COMPILE_TIME_ASSERT( sizeof( RPMEntityMatchKey_t ) == 28 );

// Saved rigid-body state for a single IPhysicsObject (normal entity, ragdoll bone, or vehicle wheel)
struct RPMPhysicsRigidState_t
{
	float	worldMatrix[3][4];		// Exact 3x4 world transform (GetPositionMatrix)
	float	velocity[3];			// Linear velocity
	float	angVelocity[3];			// Angular impulse / velocity
	float	mass;					// Object mass
	uint32	gameFlags;				// FVPHYSICS_* flags (excluding transient player-held bit)
	uint32	contents;				// Collision contents mask
	int32	materialIndex;			// Surfaceprop material index
	int32	boneOrSubIndex;			// Ragdoll list index or wheel index
	uint8	bMotionEnabled;
	uint8	bCollisionsEnabled;
	uint8	bGravityEnabled;
	uint8	bDragEnabled;
	uint8	bAsleep;
	uint8	reserved[7];
};
COMPILE_TIME_ASSERT( sizeof( RPMPhysicsRigidState_t ) == 104 );

// Saved constraint state for CPhysConstraint subclasses (bypasses broken vphysics.dll stream)
struct RPMConstraintSavedState_t
{
	uint32	entityPersistId;
	uint8	bWasBroken;				// 1 if m_pConstraint == NULL at save time
	uint8	bIsActive;				// breakableParams.isActive
	uint8	bHasTransforms;			// GetConstraintTransform succeeded
	uint8	bIsDynamicConstraint;	// 1 if entity was dynamically spawned (not in BSP)
	float	constraintToRef[3][4];
	float	constraintToAttached[3][4];
	float	refObjMatrixAtSave[3][4];
	float	attObjMatrixAtSave[3][4];
};
COMPILE_TIME_ASSERT( sizeof( RPMConstraintSavedState_t ) == 200 );

enum RPMSavedDecalKind_t : uint8
{
	RPM_DECAL_WORLD			= 0,	// Worldspawn brush (entity == 0, hitbox == 0)
	RPM_DECAL_STATICPROP	= 1,	// Static prop (entity == 0, hitbox > 0)
	RPM_DECAL_ENTITY		= 2,	// Brush or studio entity (persistId > 0, entity-local ray)
	RPM_DECAL_PROJECTED		= 3,	// Dynamic projected decal (origin + angles + distance)
};

// Resolved decal record staged by server OnClientActivePost for lossless client replay
struct RPMClientReplayDecal_t
{
	uint8	kind;					// RPMSavedDecalKind_t
	uint8	reserved[3];
	int32	entIndex;				// 0 for world/staticprop/projected, live server entindex for ENTITY
	int32	hitbox;					// static prop index + 1 (STATICPROP) or studio hitbox
	int32	flags;					// FDECAL_* flags (0 or FDECAL_PERMANENT = 0x01)
	float	vecPos[3];				// World pos (WORLD/STATICPROP/PROJECTED) or Entity-local pos (ENTITY)
	float	vecStart[3];			// World ray start (WORLD/STATICPROP) or Entity-local ray start (ENTITY)
	float	angRotation[3];			// Projected decal angles
	float	flDistance;				// Projected decal distance
	char	material[96];			// Exact VMT decal material path (e.g. "decals/blood1_subrect")
};
COMPILE_TIME_ASSERT( sizeof( RPMClientReplayDecal_t ) == 152 );

// Saved client-side spent brass / shotgun shell casing (C_LocalTempEntity)
struct RPMSavedShell_t
{
	float	vecOrigin[3];
	float	angAngles[3];
	float	vecVelocity[3];
	float	vecAngVelocity[3];
	float	flRemainingLife;
	int32	flags;
	int32	hitSound;
	int32	skin;
	int32	body;
	float	renderAmt;
	char	modelName[128];
};
COMPILE_TIME_ASSERT( sizeof( RPMSavedShell_t ) == 200 );

#pragma pack( pop )

inline int32 RPMQuantizeCoordHalfUnit( float v )
{
	return (int32)( v >= 0.0f ? ( v * 2.0f + 0.5f ) : ( v * 2.0f - 0.5f ) );
}

#endif // HL2RPM_SAVE_FORMAT_H
