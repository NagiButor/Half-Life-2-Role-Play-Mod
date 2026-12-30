//========= HL2RPM ============================================================//
//
// Purpose: Pure 64-bit in-memory ISave & IRestore adapters backed by CUtlBuffer,
//          deduplicated string symbol table, PersistentId entity remap table,
//          ASLR-safe datamap_t member-function resolution, and DEFINE_PHYSPTR
//          skip guards so broken closed engine/vphysics save streams are never
//          invoked.
//
//=============================================================================//
#ifndef HL2RPM_SAVE_ADAPTER_H
#define HL2RPM_SAVE_ADAPTER_H
#pragma once

#include "isaverestore.h"
#include "saverestoretypes.h"
#include "tier1/utlbuffer.h"
#include "tier1/utldict.h"
#include "tier1/utlmap.h"
#include "tier1/utlstring.h"
#include "tier1/utlvector.h"
#include "hl2rpm_save_format.h"

class CBaseEntity;

//-----------------------------------------------------------------------------
// Deduplicated string symbol table (0 is always "")
//-----------------------------------------------------------------------------
class CRPMStringSymbolTable
{
public:
	CRPMStringSymbolTable();

	void		Reset();
	uint32		FindOrAdd( const char *pszStr );
	const char	*GetString( uint32 symbolId ) const;
	uint32		Count() const { return (uint32)m_Strings.Count(); }

	void		Serialize( CUtlBuffer &buf ) const;
	bool		Deserialize( CUtlBuffer &buf );

private:
	CUtlVector<CUtlString>	m_Strings;
	CUtlDict<uint32, int>	m_Lookup;
	// A per-snapshot cache for the same datamap names in many entities.
	// Values are symbol indices, not borrowed strings or entity pointers.
	enum { FIELD_CACHE = 8192 };
	CUtlVector<uint32> m_FieldCache;
};

//-----------------------------------------------------------------------------
// Bidirectional entity <-> PersistentId remap table (64-bit pointer safe)
//-----------------------------------------------------------------------------
class CRPMEntityRemapTable
{
public:
	CRPMEntityRemapTable();

	void		Reset();

	// Save-side registration & lookup
	void		RegisterSaveEntity( const CBaseEntity *pEnt, uint32 persistId );
	uint32		GetPersistIdForEntity( const CBaseEntity *pEnt ) const;
	uint32		GetPersistIdForEdict( const edict_t *pEdict ) const;

	// Restore-side registration & lookup
	void		RegisterRestoreEntity( uint32 persistId, CBaseEntity *pEnt );
	CBaseEntity	*ResolveEntity( uint32 persistId ) const;
	edict_t		*ResolveEdict( uint32 persistId ) const;

private:
	CUtlMap<uintptr_t, uint32>	m_PtrToId;
	CUtlMap<uint32, EHANDLE>	m_IdToHandle;
};

//-----------------------------------------------------------------------------
// Helper: returns true if pOps belongs to DEFINE_PHYSPTR / DEFINE_PHYSPTR_ARRAY
//-----------------------------------------------------------------------------
bool HL2RPMSave_IsPhysicsPtrOps( const ISaveRestoreOps *pOps );

//-----------------------------------------------------------------------------
// Startup/debug validation of 64-bit datamap_t descriptors
//-----------------------------------------------------------------------------
int HL2RPMSave_ValidateDataMapChain64( datamap_t *pLeafMap, bool bVerbose );

//-----------------------------------------------------------------------------
// CHL2RPMSaveAdapter : public ISave
//-----------------------------------------------------------------------------
class CHL2RPMSaveAdapter : public ISave
{
public:
	CHL2RPMSaveAdapter( CUtlBuffer *pBuffer, CRPMStringSymbolTable *pSymbols, const CRPMEntityRemapTable *pRemap );
	virtual ~CHL2RPMSaveAdapter();

	void SetLandmarkOffset( bool bUseLandmark, const Vector &vecLandmarkOrigin );
	void SetSavedTimeBase( float flCurtime, int nTickCount );
	void BeginEntity( CBaseEntity *entity );
	bool EndEntity();

	// ISave interface
	virtual void	StartLogging( const char *pszLogName ) override {}
	virtual void	EndLogging( void ) override {}
	virtual bool	IsAsync() override { return false; }

	virtual int		GetWritePos() const override;
	virtual void	SetWritePos( int pos ) override;

	virtual int		WriteAll( const void *pLeafObject, datamap_t *pLeafMap ) override;
	virtual int		WriteFields( const char *pname, const void *pBaseData, datamap_t *pMap, typedescription_t *pFields, int fieldCount ) override;

	virtual void	StartBlock( const char *pszBlockName ) override;
	virtual void	StartBlock() override;
	virtual void	EndBlock() override;

	virtual void	WriteShort( const short *value, int count = 1 ) override;
	virtual void	WriteInt( const int *value, int count = 1 ) override;
	virtual void	WriteBool( const bool *value, int count = 1 ) override;
	virtual void	WriteFloat( const float *value, int count = 1 ) override;
	virtual void	WriteData( const char *pdata, int size ) override;
	virtual void	WriteString( const char *pstring ) override;
	virtual void	WriteString( const string_t *stringId, int count = 1 ) override;
	virtual void	WriteVector( const Vector &value ) override;
	virtual void	WriteVector( const Vector *value, int count = 1 ) override;
	virtual void	WriteQuaternion( const Quaternion &value ) override;
	virtual void	WriteQuaternion( const Quaternion *value, int count = 1 ) override;

	virtual void	WriteShort( const char *pname, const short *value, int count = 1 ) override;
	virtual void	WriteInt( const char *pname, const int *value, int count = 1 ) override;
	virtual void	WriteBool( const char *pname, const bool *value, int count = 1 ) override;
	virtual void	WriteFloat( const char *pname, const float *value, int count = 1 ) override;
	virtual void	WriteData( const char *pname, int size, const char *pdata ) override;
	virtual void	WriteString( const char *pname, const char *pstring ) override;
	virtual void	WriteString( const char *pname, const string_t *stringId, int count = 1 ) override;
	virtual void	WriteVector( const char *pname, const Vector &value ) override;
	virtual void	WriteVector( const char *pname, const Vector *value, int count = 1 ) override;
	virtual void	WriteQuaternion( const char *pname, const Quaternion &value ) override;
	virtual void	WriteQuaternion( const char *pname, const Quaternion *value, int count = 1 ) override;

	virtual void	WriteTime( const char *pname, const float *value, int count = 1 ) override;
	virtual void	WriteTick( const char *pname, const int *value, int count = 1 ) override;
	virtual void	WritePositionVector( const char *pname, const Vector &value ) override;
	virtual void	WritePositionVector( const char *pname, const Vector *value, int count = 1 ) override;
	virtual void	WriteFunction( datamap_t *pMap, const char *pname, inputfunc_t **value, int count = 1 ) override;

	virtual void	WriteTime( const float *value, int count = 1 ) override;
	virtual void	WriteTick( const int *value, int count = 1 ) override;
	virtual void	WritePositionVector( const Vector &value ) override;
	virtual void	WritePositionVector( const Vector *value, int count = 1 ) override;

	virtual void	WriteEntityPtr( const char *pname, CBaseEntity **ppEntity, int count = 1 ) override;
	virtual void	WriteEdictPtr( const char *pname, edict_t **ppEdict, int count = 1 ) override;
	virtual void	WriteEHandle( const char *pname, const EHANDLE *pEHandle, int count = 1 ) override;

	virtual void	WriteEntityPtr( CBaseEntity **ppEntity, int count = 1 ) override;
	virtual void	WriteEdictPtr( edict_t **ppEdict, int count = 1 ) override;
	virtual void	WriteEHandle( const EHANDLE *pEHandle, int count = 1 ) override;

	virtual CGameSaveRestoreInfo *GetGameSaveRestoreInfo() override { return &m_GameInfo; }

private:
	struct ClassLayout_t;
	CUtlMap<uintptr_t, ClassLayout_t *> m_Layouts;
	// Captured from eventFuncs, scoped to one snapshot and its symbol table.
	CUtlVector<byte> m_EmptyOutput;
	int		WriteEntityClass( const void *object, datamap_t *leaf, datamap_t *map );
	int		DoWriteAll( const void *pLeafObject, datamap_t *pLeafMap, datamap_t *pCurMap );
	bool	ShouldSaveField( const void *pData, typedescription_t *pField ) const;
	bool	WriteSingleField( const char *pname, void *pData, datamap_t *pRootMap, typedescription_t *pField );
	void	PutBytes( const void *data, int size );
	void	PutU32( uint32 value );
	int		m_EntityBase = 0;
	int		m_EntityPos = -1;
	int		m_EntityEnd = 0;
	void	WriteRecordHeader( const char *pname, int byteSize );
	void	WriteNamedField( const char *pname, const void *pData, int byteSize );

	CUtlBuffer					*m_pBuf;
	CRPMStringSymbolTable		*m_pSymbols;
	const CRPMEntityRemapTable	*m_pRemap;
	CUtlVector<int>				m_BlockStack;
	CGameSaveRestoreInfo		m_GameInfo;
	bool						m_bUseLandmark;
	Vector						m_vecLandmarkOrigin;
};

//-----------------------------------------------------------------------------
// CHL2RPMRestoreAdapter : public IRestore
//-----------------------------------------------------------------------------
class CHL2RPMRestoreAdapter : public IRestore
{
public:
	CHL2RPMRestoreAdapter( CUtlBuffer *pBuffer, const CRPMStringSymbolTable *pSymbols, const CRPMEntityRemapTable *pRemap );
	virtual ~CHL2RPMRestoreAdapter() {}

	void SetTimeRebase( float flSavedCurtime, float flTargetCurtime, int nSavedTick, int nTargetTick );
	void SetLandmarkOffset( bool bUseLandmark, const Vector &vecLandmarkTarget );
	void SetPrecacheMode( bool bPrecache ) { m_bPrecache = bPrecache; }
	void KeepMapIdentity( bool brush ) { m_bKeepHammerID = true; m_bKeepBrushModel = brush; }

	// Extended size from most recent ReadHeader/SkipHeader (>64KB safe)
	int GetLastRecordSize() const { return m_nLastRecordSize; }

	// IRestore interface
	virtual int		GetReadPos() const override;
	virtual void	SetReadPos( int pos ) override;

	virtual int		ReadAll( void *pLeafObject, datamap_t *pLeafMap ) override;
	virtual int		ReadFields( const char *pname, void *pBaseData, datamap_t *pMap, typedescription_t *pFields, int fieldcount = 1 ) override;
	virtual void	EmptyFields( void *pBaseData, typedescription_t *pFields, int fieldcount = 1 ) override;

	virtual void	StartBlock( SaveRestoreRecordHeader_t *pHeader ) override;
	virtual void	StartBlock( char szBlockName[SIZE_BLOCK_NAME_BUF] ) override;
	virtual void	StartBlock() override;
	virtual void	EndBlock() override;

	virtual void	ReadHeader( SaveRestoreRecordHeader_t *pheader ) override;
	virtual int		SkipHeader() override;
	virtual const char *StringFromHeaderSymbol( int symbol ) override;

	virtual short	ReadShort( void ) override;
	virtual int		ReadShort( short *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadInt( int *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadInt( void ) override;
	virtual int		ReadBool( bool *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadFloat( float *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadData( char *pData, int size, int nBytesAvailable ) override;
	virtual void	ReadString( char *pDest, int nSizeDest, int nBytesAvailable ) override;
	virtual int		ReadString( string_t *pString, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadVector( Vector *pValue ) override;
	virtual int		ReadVector( Vector *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadQuaternion( Quaternion *pValue ) override;
	virtual int		ReadQuaternion( Quaternion *pValue, int count = 1, int nBytesAvailable = 0 ) override;

	virtual int		ReadTime( float *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadTick( int *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadPositionVector( Vector *pValue ) override;
	virtual int		ReadPositionVector( Vector *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadFunction( datamap_t *pMap, inputfunc_t **pValue, int count = 1, int nBytesAvailable = 0 ) override;

	virtual int		ReadEntityPtr( CBaseEntity **ppEntity, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadEdictPtr( edict_t **ppEdict, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadEHandle( EHANDLE *pEHandle, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadVMatrix( VMatrix *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadVMatrixWorldspace( VMatrix *pValue, int count = 1, int nBytesAvailable = 0 ) override;
	virtual int		ReadMatrix3x4Worldspace( matrix3x4_t *pValue, int nElems = 1, int nBytesAvailable = 0 ) override;

	virtual bool	GetPrecacheMode( void ) override { return m_bPrecache; }
	virtual CGameSaveRestoreInfo *GetGameSaveRestoreInfo() override { return &m_GameInfo; }

private:
	int					DoReadAll( void *pLeafObject, datamap_t *pLeafMap, datamap_t *pCurMap );
	typedescription_t	*FindFieldDesc( const char *pszName, typedescription_t *pFields, int fieldCount, int *pCookie );
	void				ReadSingleField( int nRecordBytes, void *pDest, datamap_t *pRootMap, typedescription_t *pField );
	void				RawReadBytes( void *pDest, int nBytes );
	void				RawSkipBytes( int nBytes );
	int					BytesLeft() const;

	CUtlBuffer					*m_pBuf;
	const CRPMStringSymbolTable	*m_pSymbols;
	const CRPMEntityRemapTable	*m_pRemap;
	CUtlVector<int>				m_BlockEndStack;
	CGameSaveRestoreInfo		m_GameInfo;
	float						m_flSavedCurtime;
	float						m_flTargetCurtime;
	int							m_nSavedTick;
	int							m_nTargetTick;
	bool						m_bUseLandmark;
	Vector						m_vecLandmarkTarget;
	bool						m_bPrecache;
	bool						m_bKeepHammerID;
	bool						m_bKeepBrushModel;
	int							m_nLastRecordSize;
	uint32						m_nLastRecordSymbol;
};

#endif // HL2RPM_SAVE_ADAPTER_H
