//========= HL2RPM ============================================================//
//
// Purpose: Implementation of CRPMStringSymbolTable, CRPMEntityRemapTable,
//          CHL2RPMSaveAdapter (ISave), and CHL2RPMRestoreAdapter (IRestore).
//
//=============================================================================//
#include "cbase.h"
#include "hl2rpm_save_adapter.h"
#include "world.h"
#include "physics_saverestore.h"
#include "entityoutput.h"
#include "interval.h"
#include "model_types.h"
#include "engine/ivmodelinfo.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define RPM_RECORD_EXTENDED_SIZE_SENTINEL 0xFFFFu

//=============================================================================
// Physics pointer ops guard (DEFINE_PHYSPTR / DEFINE_PHYSPTR_ARRAY)
//=============================================================================
bool HL2RPMSave_IsPhysicsPtrOps( const ISaveRestoreOps *pOps )
{
	if ( !pOps )
		return false;

	for ( int i = 0; i < PIID_NUM_TYPES; ++i )
	{
		if ( pOps == GetPhysObjSaveRestoreOps( (PhysInterfaceId_t)i ) )
			return true;
	}
	return false;
}

//=============================================================================
// ASLR-safe 64-bit member function pointer lookup via datamap_t
//=============================================================================
static bool RPMIsNullMFP( const void *pMFPBytes )
{
	const uint8 *p = static_cast<const uint8 *>( pMFPBytes );
	for ( size_t i = 0; i < sizeof( inputfunc_t ); ++i )
	{
		if ( p[i] != 0 )
			return false;
	}
	return true;
}

static const char *RPMFunctionToName64( datamap_t *pMap, const void *pMFPBytes )
{
	if ( !pMFPBytes || RPMIsNullMFP( pMFPBytes ) )
		return "";

	for ( datamap_t *dmap = pMap; dmap != NULL; dmap = dmap->baseMap )
	{
		for ( int i = 0; i < dmap->dataNumFields; ++i )
		{
			const typedescription_t &td = dmap->dataDesc[i];
			if ( !( td.flags & FTYPEDESC_FUNCTIONTABLE ) )
				continue;

			if ( memcmp( pMFPBytes, &td.inputFunc, sizeof( inputfunc_t ) ) == 0 )
				return td.fieldName ? td.fieldName : "";
		}
	}
	return NULL;
}

static bool RPMFunctionFromName64( datamap_t *pMap, const char *pszName, void *pOutMFPBytes )
{
	memset( pOutMFPBytes, 0, sizeof( inputfunc_t ) );
	if ( !pszName || !pszName[0] )
		return true;

	if ( !Q_strcmp( pszName, "BADFUNCTIONPOINTER" ) )
		return false;

	for ( datamap_t *dmap = pMap; dmap != NULL; dmap = dmap->baseMap )
	{
		for ( int i = 0; i < dmap->dataNumFields; ++i )
		{
			const typedescription_t &td = dmap->dataDesc[i];
			if ( !( td.flags & FTYPEDESC_FUNCTIONTABLE ) || !td.fieldName )
				continue;

			if ( !Q_strcmp( pszName, td.fieldName ) )
			{
				memcpy( pOutMFPBytes, &td.inputFunc, sizeof( inputfunc_t ) );
				return true;
			}
		}
	}
	return false;
}

//=============================================================================
// 64-bit datamap_t validation helper
//=============================================================================
static int ExpectedElementSize64( fieldtype_t ft )
{
	switch ( ft )
	{
	case FIELD_FLOAT:				return sizeof( float );
	case FIELD_STRING:				return sizeof( string_t );
	case FIELD_VECTOR:				return sizeof( Vector );
	case FIELD_VECTOR2D:			return sizeof( Vector2D );
	case FIELD_QUATERNION:			return sizeof( Quaternion );
	case FIELD_INTEGER:				return sizeof( int );
	case FIELD_BOOLEAN:				return sizeof( bool );
	case FIELD_SHORT:				return sizeof( short );
	case FIELD_CHARACTER:			return sizeof( char );
	case FIELD_COLOR32:				return sizeof( color32 );
	case FIELD_CLASSPTR:			return sizeof( CBaseEntity * );
	case FIELD_EHANDLE:				return sizeof( EHANDLE );
	case FIELD_EDICT:				return sizeof( edict_t * );
	case FIELD_POSITION_VECTOR:		return sizeof( Vector );
	case FIELD_TIME:				return sizeof( float );
	case FIELD_TICK:				return sizeof( int );
	case FIELD_MODELNAME:			return sizeof( string_t );
	case FIELD_SOUNDNAME:			return sizeof( string_t );
	case FIELD_INPUT:				return sizeof( int );
	case FIELD_FUNCTION:			return sizeof( inputfunc_t );
	case FIELD_VMATRIX:				return sizeof( VMatrix );
	case FIELD_VMATRIX_WORLDSPACE:	return sizeof( VMatrix );
	case FIELD_MATRIX3X4_WORLDSPACE:return sizeof( matrix3x4_t );
	case FIELD_INTERVAL:			return sizeof( interval_t );
	case FIELD_MODELINDEX:			return sizeof( int );
	case FIELD_MATERIALINDEX:		return sizeof( int );
	default:						return 0;
	}
}

int HL2RPMSave_ValidateDataMapChain64( datamap_t *pLeafMap, bool bVerbose )
{
	int nMismatches = 0;
	for ( datamap_t *dmap = pLeafMap; dmap != NULL; dmap = dmap->baseMap )
	{
		for ( int i = 0; i < dmap->dataNumFields; ++i )
		{
			typedescription_t &td = dmap->dataDesc[i];
			if ( !( td.flags & FTYPEDESC_SAVE ) )
				continue;

			if ( td.fieldType == FIELD_EMBEDDED )
			{
				if ( td.td )
					nMismatches += HL2RPMSave_ValidateDataMapChain64( td.td, bVerbose );
				continue;
			}
			if ( td.fieldType == FIELD_CUSTOM || td.fieldType == FIELD_VOID )
				continue;

			const int elemBytes = ExpectedElementSize64( td.fieldType );
			if ( elemBytes > 0 && td.fieldSizeInBytes > 0 && td.fieldSizeInBytes != elemBytes * (int)td.fieldSize )
			{
				++nMismatches;
				if ( bVerbose )
				{
					DevWarning( "[hl2rpm_save] x64 datamap size mismatch in %s::%s (fieldType=%d expected=%d actual=%d)\n",
						dmap->dataClassName ? dmap->dataClassName : "?",
						td.fieldName ? td.fieldName : "?",
						(int)td.fieldType,
						elemBytes * (int)td.fieldSize,
						td.fieldSizeInBytes );
				}
			}
		}
	}
	return nMismatches;
}

//=============================================================================
// CRPMStringSymbolTable
//=============================================================================
CRPMStringSymbolTable::CRPMStringSymbolTable()
	: m_Lookup( k_eDictCompareTypeCaseSensitive )
{
	Reset();
}

void CRPMStringSymbolTable::Reset()
{
	m_Strings.RemoveAll();
	m_Lookup.RemoveAll();
	m_FieldCache.RemoveAll();
	m_Strings.AddToTail( CUtlString( "" ) );
	m_Lookup.Insert( "", 0u );
}

uint32 CRPMStringSymbolTable::FindOrAdd( const char *pszStr )
{
	if ( !pszStr || !pszStr[0] )
		return 0u;

	// Most callers are walking a datamap or writing a block tag. Hash
	// the address for locality but compare the owned text as the authority.
	// Save callbacks can and do reuse a scratch buffer for different keys.
	if ( !m_FieldCache.Count() )
	{
		m_FieldCache.SetCount( FIELD_CACHE );
		V_memset( m_FieldCache.Base(), 0, FIELD_CACHE * sizeof( uint32 ) );
	}
	const uintptr_t address = (uintptr_t)pszStr;
	uint32 &cached = m_FieldCache[( ( address >> 2 ) ^ ( address >> 16 ) ) & ( FIELD_CACHE - 1 )];
	if ( cached && !strcmp( m_Strings[cached].Get(), pszStr ) )
		return cached;

	const int idx = m_Lookup.Find( pszStr );
	if ( idx != m_Lookup.InvalidIndex() )
		cached = m_Lookup[idx];
	else
	{
		cached = (uint32)m_Strings.Count();
		m_Strings.AddToTail( CUtlString( pszStr ) );
		m_Lookup.Insert( pszStr, cached );
	}
	return cached;
}

const char *CRPMStringSymbolTable::GetString( uint32 symbolId ) const
{
	if ( symbolId >= (uint32)m_Strings.Count() )
		return "";
	return m_Strings[(int)symbolId].Get();
}

void CRPMStringSymbolTable::Serialize( CUtlBuffer &buf ) const
{
	const uint32 count = (uint32)m_Strings.Count();
	buf.PutUnsignedInt( count );
	for ( uint32 i = 0; i < count; ++i )
	{
		const char *s = m_Strings[(int)i].Get();
		const uint32 len = s ? (uint32)Q_strlen( s ) : 0u;
		buf.PutUnsignedInt( len );
		if ( len > 0 )
			buf.Put( s, (int)len );
	}
}

bool CRPMStringSymbolTable::Deserialize( CUtlBuffer &buf )
{
	m_Strings.RemoveAll();
	m_Lookup.RemoveAll();
	m_FieldCache.RemoveAll();

	if ( buf.GetBytesRemaining() < (int)sizeof( uint32 ) )
		return false;

	const uint32 count = buf.GetUnsignedInt();
	if ( count == 0 || count > 2000000u )
		return false;

	m_Strings.EnsureCapacity( (int)count );
	CUtlVector<char> scratch;
	for ( uint32 i = 0; i < count; ++i )
	{
		if ( buf.GetBytesRemaining() < (int)sizeof( uint32 ) )
			return false;
		const uint32 len = buf.GetUnsignedInt();
		if ( len > (uint32)buf.GetBytesRemaining() )
			return false;

		scratch.EnsureCount( (int)len + 1 );
		if ( len > 0 )
			buf.Get( scratch.Base(), (int)len );
		scratch[(int)len] = '\0';

		m_Strings.AddToTail( CUtlString( scratch.Base() ) );
		if ( m_Lookup.Find( scratch.Base() ) == m_Lookup.InvalidIndex() )
			m_Lookup.Insert( scratch.Base(), i );
	}
	return true;
}

//=============================================================================
// CRPMEntityRemapTable
//=============================================================================
CRPMEntityRemapTable::CRPMEntityRemapTable()
	: m_PtrToId( DefLessFunc( uintptr_t ) ),
	  m_IdToHandle( DefLessFunc( uint32 ) )
{
}

void CRPMEntityRemapTable::Reset()
{
	m_PtrToId.RemoveAll();
	m_IdToHandle.RemoveAll();
}

void CRPMEntityRemapTable::RegisterSaveEntity( const CBaseEntity *pEnt, uint32 persistId )
{
	if ( !pEnt )
		return;
	m_PtrToId.InsertOrReplace( reinterpret_cast<uintptr_t>( pEnt ), persistId );
}

uint32 CRPMEntityRemapTable::GetPersistIdForEntity( const CBaseEntity *pEnt ) const
{
	if ( !pEnt || pEnt == (const CBaseEntity *)(intptr_t)-1 )
		return RPM_PERSIST_ID_INVALID;

	// Compare strictly by raw pointer address — NEVER dereference pEnt or call virtual
	// methods on it, because FIELD_CLASSPTR slots in AI/game classes can hold non-NULL
	// sentinels ((CBaseEntity*)-1, AI_UNKNOWN_ENEMY) or stale pointers!
	if ( (const void *)pEnt == (const void *)GetWorldEntity() )
		return RPM_PERSIST_ID_WORLD;

	if ( gpGlobals )
	{
		for ( int i = 1; i <= gpGlobals->maxClients; ++i )
		{
			const CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
			if ( pPlayer && (const void *)pEnt == (const void *)pPlayer )
				return RPM_PERSIST_ID_PLAYER;
		}
	}

	unsigned short idx = m_PtrToId.Find( reinterpret_cast<uintptr_t>( pEnt ) );
	if ( idx != m_PtrToId.InvalidIndex() )
		return m_PtrToId.Element( idx );

	return RPM_PERSIST_ID_INVALID;
}

uint32 CRPMEntityRemapTable::GetPersistIdForEdict( const edict_t *pEdict ) const
{
	if ( !pEdict || pEdict == (const edict_t *)(intptr_t)-1 || !engine || !gpGlobals )
		return RPM_PERSIST_ID_INVALID;

	const edict_t *pBaseEdict = engine->PEntityOfEntIndex( 0 );
	if ( !pBaseEdict )
		return RPM_PERSIST_ID_INVALID;

	const int maxEnts = ( gpGlobals->maxEntities > 0 ) ? gpGlobals->maxEntities : MAX_EDICTS;
	const uintptr_t addr = reinterpret_cast<uintptr_t>( pEdict );
	const uintptr_t minAddr = reinterpret_cast<uintptr_t>( pBaseEdict );
	const uintptr_t maxAddr = reinterpret_cast<uintptr_t>( pBaseEdict + maxEnts );
	if ( addr < minAddr || addr >= maxAddr || ( ( addr - minAddr ) % sizeof( edict_t ) ) != 0 )
		return RPM_PERSIST_ID_INVALID;

	CBaseEntity *pEnt = CBaseEntity::Instance( const_cast<edict_t *>( pEdict ) );
	return GetPersistIdForEntity( pEnt );
}

void CRPMEntityRemapTable::RegisterRestoreEntity( uint32 persistId, CBaseEntity *pEnt )
{
	if ( persistId == RPM_PERSIST_ID_INVALID )
		return;
	EHANDLE hEnt = pEnt;
	m_IdToHandle.InsertOrReplace( persistId, hEnt );
}

CBaseEntity *CRPMEntityRemapTable::ResolveEntity( uint32 persistId ) const
{
	if ( persistId == RPM_PERSIST_ID_INVALID )
		return NULL;
	if ( persistId == RPM_PERSIST_ID_WORLD )
		return GetWorldEntity();
	if ( persistId == RPM_PERSIST_ID_PLAYER )
		return UTIL_GetLocalPlayer();

	unsigned short idx = m_IdToHandle.Find( persistId );
	if ( idx != m_IdToHandle.InvalidIndex() )
		return m_IdToHandle.Element( idx ).Get();

	return NULL;
}

edict_t *CRPMEntityRemapTable::ResolveEdict( uint32 persistId ) const
{
	CBaseEntity *pEnt = ResolveEntity( persistId );
	return pEnt ? pEnt->edict() : NULL;
}

//=============================================================================
// CHL2RPMSaveAdapter
//=============================================================================
CHL2RPMSaveAdapter::CHL2RPMSaveAdapter( CUtlBuffer *pBuffer, CRPMStringSymbolTable *pSymbols, const CRPMEntityRemapTable *pRemap )
	: m_Layouts( DefLessFunc( uintptr_t ) ),
	  m_pBuf( pBuffer ),
	  m_pSymbols( pSymbols ),
	  m_pRemap( pRemap ),
	  m_bUseLandmark( false ),
	  m_vecLandmarkOrigin( vec3_origin )
{
	m_GameInfo.levelInfo.time = gpGlobals ? gpGlobals->curtime : 0.0f;
}

void CHL2RPMSaveAdapter::SetLandmarkOffset( bool bUseLandmark, const Vector &vecLandmarkOrigin )
{
	m_bUseLandmark = bUseLandmark;
	m_vecLandmarkOrigin = vecLandmarkOrigin;
	m_GameInfo.levelInfo.fUseLandmark = bUseLandmark ? 1 : 0;
	m_GameInfo.levelInfo.vecLandmarkOffset = vec3_origin;
}

void CHL2RPMSaveAdapter::SetSavedTimeBase( float flCurtime, int nTickCount )
{
	m_GameInfo.levelInfo.time = flCurtime;
}

// Binary entity blobs are written to an owned, non-streaming CUtlBuffer.
// A typical map contains hundreds of thousands of very small records. Keep
// a byte cursor while the object calls ISave and commit the final size once.
// Save headers, transition/history records and external buffers use CUtlBuffer
// directly. Backpatch positions remain relative to byte zero of this entity.
void CHL2RPMSaveAdapter::BeginEntity( CBaseEntity *entity )
{
	// Append directly into the world record stream. ISave callbacks still
	// see offsets starting at zero and cannot seek into a preceding entity.
	m_BlockStack.RemoveAll();
	m_EntityBase = m_EntityPos = m_EntityEnd = m_pBuf->TellPut();
	m_GameInfo.SetCurrentEntityContext( entity );
}

bool CHL2RPMSaveAdapter::EndEntity()
{
	m_GameInfo.SetCurrentEntityContext( NULL );
	m_pBuf->SeekPut( CUtlBuffer::SEEK_HEAD, m_EntityEnd );
	m_EntityPos = -1;
	return m_pBuf->IsValid() && !m_BlockStack.Count();
}

inline void CHL2RPMSaveAdapter::PutBytes( const void *data, int size )
{
	if ( m_EntityPos < 0 )
	{
		m_pBuf->Put( data, size );
		return;
	}
	if ( size <= 0 ) return;
	if ( size >= INT_MAX - m_EntityPos )
		Error( "HL2RPM: entity snapshot exceeds binary buffer limit\n" );
	const int next = m_EntityPos + size;
	if ( next >= m_pBuf->Size() )
		m_pBuf->EnsureCapacity( next + 1 );
	byte *dst = static_cast<byte *>( m_pBuf->Base() ) + m_EntityPos;
	// Offsets need not be naturally aligned.
	switch ( size )
	{
	case 1:  *dst = *static_cast<const byte *>( data ); break;
	case 2:  memcpy( dst, data, 2 ); break;
	case 4:  memcpy( dst, data, 4 ); break;
	case 8:  memcpy( dst, data, 8 ); break;
	case 12: memcpy( dst, data, 12 ); break;
	default: memcpy( dst, data, size ); break;
	}
	m_EntityPos = next;
	if ( m_EntityEnd < next ) m_EntityEnd = next;
}

inline void CHL2RPMSaveAdapter::PutU32( uint32 value )
{
	PutBytes( &value, sizeof( value ) );
}

int CHL2RPMSaveAdapter::GetWritePos() const
{
	if ( m_EntityPos >= 0 )
		return m_EntityPos - m_EntityBase;
	return m_pBuf ? m_pBuf->TellPut() : 0;
}

void CHL2RPMSaveAdapter::SetWritePos( int pos )
{
	if ( m_EntityPos >= 0 )
	{
		// ISave callers normally backpatch a size, then return to the end.
		if ( pos < 0 || pos >= INT_MAX - m_EntityBase )
			Error( "HL2RPM: invalid entity snapshot position\n" );
		pos += m_EntityBase;
		if ( pos > m_EntityEnd )
		{
			m_pBuf->EnsureCapacity( pos + 1 );
			memset( static_cast<byte *>( m_pBuf->Base() ) + m_EntityEnd, 0, pos - m_EntityEnd );
			m_EntityEnd = pos;
		}
		m_EntityPos = pos;
	}
	else if ( m_pBuf )
		m_pBuf->SeekPut( CUtlBuffer::SEEK_HEAD, pos );
}

void CHL2RPMSaveAdapter::WriteRecordHeader( const char *pname, int byteSize )
{
	const uint32 sym = m_pSymbols->FindOrAdd( pname ? pname : "" );
	const uint32 sz = ( byteSize > 0 ) ? (uint32)byteSize : 0u;
	const uint32 header[] = { sym, sz };
	PutBytes( header, sizeof( header ) );
}

void CHL2RPMSaveAdapter::WriteNamedField( const char *pname, const void *pData, int byteSize )
{
	WriteRecordHeader( pname, byteSize );
	if ( byteSize > 0 && pData )
		PutBytes( pData, byteSize );
}

void CHL2RPMSaveAdapter::StartBlock( const char *pszBlockName )
{
	const uint32 sym = m_pSymbols->FindOrAdd( pszBlockName ? pszBlockName : "" );
	PutU32( sym );
	const int sizePos = GetWritePos();
	PutU32( 0u ); // 32-bit block payload size placeholder (>64KB safe)
	m_BlockStack.AddToTail( sizePos );
}

void CHL2RPMSaveAdapter::StartBlock()
{
	StartBlock( "" );
}

void CHL2RPMSaveAdapter::EndBlock()
{
	Assert( m_BlockStack.Count() > 0 );
	if ( m_BlockStack.Count() <= 0 )
		return;

	const int endPos = GetWritePos();
	const int sizePos = m_BlockStack[m_BlockStack.Count() - 1];
	m_BlockStack.Remove( m_BlockStack.Count() - 1 );

	const uint32 payloadBytes = (uint32)Max( 0, endPos - ( sizePos + (int)sizeof( uint32 ) ) );
	SetWritePos( sizePos );
	PutU32( payloadBytes );
	SetWritePos( endPos );
}

bool CHL2RPMSaveAdapter::ShouldSaveField( const void *pData, typedescription_t *pField ) const
{
	if ( !( pField->flags & FTYPEDESC_SAVE ) )
		return false;
	if ( pField->fieldType == FIELD_VOID )
		return false;
	if ( pField->fieldType == FIELD_CUSTOM )
	{
		if ( !pField->pSaveRestoreOps || HL2RPMSave_IsPhysicsPtrOps( pField->pSaveRestoreOps ) )
			return false;
	}
	if ( pField->fieldType == FIELD_EMBEDDED )
	{
		if ( !pField->td )
			return false;
		if ( ( pField->flags & FTYPEDESC_PTR ) && ( !pData || *( (const void *const *)pData ) == NULL ) )
			return false;
	}
	// Unconditionally save all other FTYPEDESC_SAVE fields (including 0/false/NULL/empty outputs)
	// so Spawn()-initialized BSP/dynamic fields are deterministically overwritten on restore.
	return true;
}

int CHL2RPMSaveAdapter::WriteAll( const void *pLeafObject, datamap_t *pLeafMap )
{
	if ( !pLeafObject || !pLeafMap )
		return 0;
	return DoWriteAll( pLeafObject, pLeafMap, pLeafMap );
}

// A datamap is shared by all instances of a class. Compile its static layout
// once per snapshot. Offsets and symbol IDs are cached, never field values.
// Variable-sized, custom and pointer-backed fields still pass through ISave.
struct CHL2RPMSaveAdapter::ClassLayout_t
{
	// Positive sizes copy the data directly. All other unclassified fields
	// pass through the normal ISave callbacks and validation.
	enum : int { STRING_ONE = -1, HANDLE_ONE = -2, EVENT_OUT = -3 };
	struct Field
	{
		typedescription_t *desc;
		int offset;
		uint32 symbol;
		int bytes;
	};
	uint32 name;
	CUtlVector<Field> fields;
};

CHL2RPMSaveAdapter::~CHL2RPMSaveAdapter()
{
	m_Layouts.PurgeAndDeleteElements();
}

static int BinaryFieldBytes( const typedescription_t &d )
{
	const int n = d.fieldSize;
	switch ( d.fieldType )
	{
	case FIELD_INTEGER: return n == 1 && d.fieldSizeInBytes == 8 ? 8 : 4 * n;
	case FIELD_FLOAT: case FIELD_TIME: case FIELD_TICK:
	case FIELD_COLOR32: case FIELD_INPUT: return 4 * n;
	case FIELD_BOOLEAN: case FIELD_CHARACTER: return n;
	case FIELD_SHORT: return 2 * n;
	case FIELD_VECTOR: case FIELD_POSITION_VECTOR: return sizeof( Vector ) * n;
	case FIELD_VECTOR2D: return sizeof( Vector2D ) * n;
	case FIELD_QUATERNION: return sizeof( Quaternion ) * n;
	case FIELD_INTERVAL: return sizeof( interval_t ) * n;
	case FIELD_VMATRIX: case FIELD_VMATRIX_WORLDSPACE: return sizeof( VMatrix ) * n;
	case FIELD_MATRIX3X4_WORLDSPACE: return sizeof( matrix3x4_t ) * n;
	default: return 0;
	}
}

int CHL2RPMSaveAdapter::WriteEntityClass( const void *object, datamap_t *leaf, datamap_t *map )
{
	const uintptr_t key = reinterpret_cast<uintptr_t>( map );
	const unsigned short index = m_Layouts.Find( key );
	ClassLayout_t *layout;
	if ( index != m_Layouts.InvalidIndex() )
		layout = m_Layouts[index];
	else
	{
		layout = new ClassLayout_t;
		m_Layouts.Insert( key, layout );
		layout->name = m_pSymbols->FindOrAdd( map->dataClassName );
		layout->fields.EnsureCapacity( map->dataNumFields );
		for ( int i = 0; i < map->dataNumFields; ++i )
		{
			typedescription_t &d = map->dataDesc[i];
			if ( !( d.flags & FTYPEDESC_SAVE ) || d.fieldType == FIELD_VOID )
				continue;
			ClassLayout_t::Field &field = layout->fields[layout->fields.AddToTail()];
			field.desc = &d;
			field.offset = d.fieldOffset[TD_OFFSET_NORMAL];
			field.bytes = BinaryFieldBytes( d );
			if ( d.fieldSize == 1 )
			{
				switch ( d.fieldType )
				{
				case FIELD_STRING:
				case FIELD_MODELNAME:
				case FIELD_SOUNDNAME:
					field.bytes = ClassLayout_t::STRING_ONE;
					break;
				case FIELD_EHANDLE:
					field.bytes = ClassLayout_t::HANDLE_ONE;
					break;
				case FIELD_CUSTOM:
					if ( d.pSaveRestoreOps && d.pSaveRestoreOps == eventFuncs )
						field.bytes = ClassLayout_t::EVENT_OUT;
					break;
				default:
					break;
				}
			}
			field.symbol = 0;
		}
	}
	PutU32( layout->name );
	const int countPos = m_EntityPos;
	PutU32( 0 );
	uint32 count = 0;
	for ( int i = 0; i < layout->fields.Count(); ++i )
	{
		ClassLayout_t::Field &f = layout->fields[i];
		void *data = (byte *)object + f.offset;
		int size = f.bytes;
		if ( size != 0 )
		{
			const void *payload = data;
			// Resolve the name only once, in wire order. Strings and handles
			// still need conversion on each entity, even in a cached layout.
			if ( !f.symbol )
				f.symbol = m_pSymbols->FindOrAdd( f.desc->fieldName );

			uint32 id;
			if ( size == ClassLayout_t::STRING_ONE )
			{
				const string_t &s = *static_cast<const string_t *>( data );
				const char *text = s == NULL_STRING ? "" : STRING( s );
				if ( !text ) text = "";
				size = *text ? Q_strlen( text ) + 1 : 1;
				payload = text;
			}
			else if ( size == ClassLayout_t::HANDLE_ONE )
			{
				const EHANDLE &handle = *static_cast<const EHANDLE *>( data );
				id = m_pRemap && handle.IsValid() ? m_pRemap->GetPersistIdForEntity( handle.Get() ) : RPM_PERSIST_ID_INVALID;
				size = sizeof( id );
				payload = &id;
			}
			else if ( size == ClassLayout_t::EVENT_OUT )
			{
				// An output must be present even if empty, so restoring it
				// can remove actions that were in the original map. Only a
				// void value without actions has an invariant payload.
				CBaseEntityOutput *output = static_cast<CBaseEntityOutput *>( data );
				const bool empty = !output->GetActionList() && output->ValueFieldType() == FIELD_VOID;
				if ( !empty || !m_EmptyOutput.Count() )
				{
					const int header = m_EntityPos;
					if ( WriteSingleField( f.desc->fieldName, data, leaf, f.desc ) )
					{
						++count;
						// Keep the actual encoded payload. Nested symbol IDs
						// depend on the current save's registration order.
						if ( empty && m_EntityPos - header > 8 )
							m_EmptyOutput.AddMultipleToTail( m_EntityPos - header - 8, (byte *)m_pBuf->Base() + header + 8 );
					}
					continue;
				}
				size = m_EmptyOutput.Count();
				payload = m_EmptyOutput.Base();
			}
			if ( size >= INT_MAX - m_EntityPos - 8 )
				Error( "HL2RPM: entity field exceeds snapshot limit\n" );
			const int next = m_EntityPos + 8 + size;
			if ( next >= m_pBuf->Size() )
				m_pBuf->EnsureCapacity( next + 1 );
			byte *out = (byte *)m_pBuf->Base() + m_EntityPos;
			memcpy( out, &f.symbol, 4 );
			memcpy( out + 4, &size, 4 );
			switch ( size )
			{
			case 1: out[8] = *(const byte *)payload; break;
			case 4: memcpy( out + 8, payload, 4 ); break;
			case 8: memcpy( out + 8, payload, 8 ); break;
			case 12: memcpy( out + 8, payload, 12 ); break;
			default: memcpy( out + 8, payload, size ); break;
			}
			m_EntityPos = next;
			if ( next > m_EntityEnd ) m_EntityEnd = next;
			++count;
		}
		else if ( ShouldSaveField( data, f.desc ) && WriteSingleField( f.desc->fieldName, data, leaf, f.desc ) )
			++count;
	}
	memcpy( static_cast<byte *>( m_pBuf->Base() ) + countPos, &count, sizeof( count ) );
	return 1;
}

int CHL2RPMSaveAdapter::DoWriteAll( const void *pLeafObject, datamap_t *pLeafMap, datamap_t *pCurMap )
{
	if ( pCurMap->baseMap )
	{
		if ( !DoWriteAll( pLeafObject, pLeafMap, pCurMap->baseMap ) )
			return 0;
	}
	if ( m_EntityPos >= 0 && !m_bUseLandmark )
		return WriteEntityClass( pLeafObject, pLeafMap, pCurMap );
	return WriteFields( pCurMap->dataClassName, pLeafObject, pLeafMap, pCurMap->dataDesc, pCurMap->dataNumFields );
}

int CHL2RPMSaveAdapter::WriteFields( const char *pname, const void *pBaseData, datamap_t *pMap, typedescription_t *pFields, int fieldCount )
{
	const uint32 classSym = m_pSymbols->FindOrAdd( pname ? pname : "" );
	PutU32( classSym );

	const int countPos = GetWritePos();
	PutU32( 0 );

	int savedCount = 0;
	for ( int i = 0; i < fieldCount; ++i )
	{
		typedescription_t *pField = &pFields[i];
		void *pFieldData = (char *)pBaseData + pField->fieldOffset[TD_OFFSET_NORMAL];
		if ( !ShouldSaveField( pFieldData, pField ) )
			continue;

		if ( WriteSingleField( pField->fieldName, pFieldData, pMap, pField ) )
			++savedCount;
	}

	const int endPos = GetWritePos();
	SetWritePos( countPos );
	PutU32( savedCount );
	SetWritePos( endPos );
	return 1;
}

bool CHL2RPMSaveAdapter::WriteSingleField( const char *pname, void *pData, datamap_t *pRootMap, typedescription_t *pField )
{
	switch ( pField->fieldType )
	{
	case FIELD_FLOAT:
		WriteFloat( pname, (const float *)pData, pField->fieldSize );
		return true;

	case FIELD_STRING:
	case FIELD_MODELNAME:
	case FIELD_SOUNDNAME:
		WriteString( pname, (const string_t *)pData, pField->fieldSize );
		return true;

	case FIELD_VECTOR:
		WriteVector( pname, (const Vector *)pData, pField->fieldSize );
		return true;

	case FIELD_VECTOR2D:
		WriteNamedField( pname, pData, (int)pField->fieldSize * (int)sizeof( Vector2D ) );
		return true;

	case FIELD_QUATERNION:
		WriteQuaternion( pname, (const Quaternion *)pData, pField->fieldSize );
		return true;

	case FIELD_INTEGER:
		if ( pField->fieldSize == 1 && pField->fieldSizeInBytes == (int)sizeof( int64 ) )
		{
			// Gracefully preserve full 64-bit intp fields accidentally declared as FIELD_INTEGER (e.g. m_taskFailureCode)
			WriteNamedField( pname, pData, sizeof( int64 ) );
		}
		else
		{
			WriteInt( pname, (const int *)pData, pField->fieldSize );
		}
		return true;

	case FIELD_BOOLEAN:
		WriteBool( pname, (const bool *)pData, pField->fieldSize );
		return true;

	case FIELD_SHORT:
		WriteShort( pname, (const short *)pData, pField->fieldSize );
		return true;

	case FIELD_CHARACTER:
		WriteData( pname, (int)pField->fieldSize, (const char *)pData );
		return true;

	case FIELD_COLOR32:
		WriteData( pname, 4 * (int)pField->fieldSize, (const char *)pData );
		return true;

	case FIELD_EMBEDDED:
	{
		StartBlock( pname );
		int nCount = pField->fieldSize;
		char *pElem = (char *)( ( !( pField->flags & FTYPEDESC_PTR ) ) ? pData : *( (void **)pData ) );
		// In Source's DEFINE_EMBEDDED* macros (including DEFINE_EMBEDDED_ARRAY / DEFINE_EMBEDDED_AUTO_ARRAY),
		// fieldSizeInBytes is ALWAYS sizeof(elem[0]) (single-element stride), never count * sizeof(elem[0]).
		const int stride = pField->fieldSizeInBytes;
		for ( int i = 0; i < nCount; ++i )
		{
			WriteAll( pElem, pField->td );
			pElem += stride;
		}
		EndBlock();
		return true;
	}

	case FIELD_CUSTOM:
	{
		StartBlock( pname );
		SaveRestoreFieldInfo_t fieldInfo =
		{
			pData,
			( (char *)pData ) - pField->fieldOffset[TD_OFFSET_NORMAL],
			pField
		};
		pField->pSaveRestoreOps->Save( fieldInfo, this );
		EndBlock();
		return true;
	}

	case FIELD_CLASSPTR:
		WriteEntityPtr( pname, (CBaseEntity **)pData, pField->fieldSize );
		return true;

	case FIELD_EDICT:
		WriteEdictPtr( pname, (edict_t **)pData, pField->fieldSize );
		return true;

	case FIELD_EHANDLE:
		WriteEHandle( pname, (const EHANDLE *)pData, pField->fieldSize );
		return true;

	case FIELD_POSITION_VECTOR:
		WritePositionVector( pname, (const Vector *)pData, pField->fieldSize );
		return true;

	case FIELD_TIME:
		WriteTime( pname, (const float *)pData, pField->fieldSize );
		return true;

	case FIELD_TICK:
		WriteTick( pname, (const int *)pData, pField->fieldSize );
		return true;

	case FIELD_MODELINDEX:
	{
		const int *pIndices = (const int *)pData;
		CUtlVector<string_t> names;
		names.SetCount( pField->fieldSize );
		for ( int i = 0; i < pField->fieldSize; ++i )
		{
			const model_t *pModel = ( pIndices[i] > 0 ) ? modelinfo->GetModel( pIndices[i] ) : NULL;
			names[i] = pModel ? AllocPooledString( modelinfo->GetModelName( pModel ) ) : NULL_STRING;
		}
		WriteString( pname, names.Base(), pField->fieldSize );
		return true;
	}

	case FIELD_MATERIALINDEX:
	{
		const int *pIndices = (const int *)pData;
		CUtlVector<string_t> names;
		names.SetCount( pField->fieldSize );
		for ( int i = 0; i < pField->fieldSize; ++i )
		{
			const char *pszMat = ( pIndices[i] > 0 ) ? GetMaterialNameFromIndex( pIndices[i] ) : NULL;
			names[i] = ( pszMat && pszMat[0] ) ? MAKE_STRING( pszMat ) : NULL_STRING;
		}
		WriteString( pname, names.Base(), pField->fieldSize );
		return true;
	}

	case FIELD_FUNCTION:
		WriteFunction( pRootMap, pname, (inputfunc_t **)(char *)pData, pField->fieldSize );
		return true;

	case FIELD_VMATRIX:
		WriteNamedField( pname, pData, (int)pField->fieldSize * (int)sizeof( VMatrix ) );
		return true;

	case FIELD_VMATRIX_WORLDSPACE:
	{
		const VMatrix *pSrc = (const VMatrix *)pData;
		CUtlVector<VMatrix> tmp;
		tmp.SetCount( pField->fieldSize );
		for ( int i = 0; i < pField->fieldSize; ++i )
		{
			tmp[i] = pSrc[i];
			if ( m_bUseLandmark )
				tmp[i].SetTranslation( pSrc[i].GetTranslation() - m_vecLandmarkOrigin );
		}
		WriteNamedField( pname, tmp.Base(), (int)pField->fieldSize * (int)sizeof( VMatrix ) );
		return true;
	}

	case FIELD_MATRIX3X4_WORLDSPACE:
	{
		const matrix3x4_t *pSrc = (const matrix3x4_t *)pData;
		CUtlVector<matrix3x4_t> tmp;
		tmp.SetCount( pField->fieldSize );
		for ( int i = 0; i < pField->fieldSize; ++i )
		{
			tmp[i] = pSrc[i];
			if ( m_bUseLandmark )
			{
				Vector pos;
				MatrixGetColumn( pSrc[i], 3, pos );
				pos -= m_vecLandmarkOrigin;
				MatrixSetColumn( pos, 3, tmp[i] );
			}
		}
		WriteNamedField( pname, tmp.Base(), (int)pField->fieldSize * (int)sizeof( matrix3x4_t ) );
		return true;
	}

	case FIELD_INTERVAL:
		WriteNamedField( pname, pData, (int)pField->fieldSize * (int)sizeof( interval_t ) );
		return true;

	case FIELD_INPUT:
		WriteInt( pname, (const int *)pData, pField->fieldSize );
		return true;

	default:
		DevWarning( "[hl2rpm_save] Unsupported fieldType %d on %s\n", (int)pField->fieldType, pname ? pname : "?" );
		return false;
	}
}

void CHL2RPMSaveAdapter::WriteShort( const short *value, int count )
{
	if ( count > 0 )
		PutBytes( value, count * (int)sizeof( short ) );
}

void CHL2RPMSaveAdapter::WriteInt( const int *value, int count )
{
	if ( count > 0 )
		PutBytes( value, count * (int)sizeof( int ) );
}

void CHL2RPMSaveAdapter::WriteBool( const bool *value, int count )
{
	if ( count > 0 )
		PutBytes( value, count * (int)sizeof( bool ) );
}

void CHL2RPMSaveAdapter::WriteFloat( const float *value, int count )
{
	if ( count > 0 )
		PutBytes( value, count * (int)sizeof( float ) );
}

void CHL2RPMSaveAdapter::WriteData( const char *pdata, int size )
{
	if ( size > 0 && pdata )
		PutBytes( pdata, size );
}

void CHL2RPMSaveAdapter::WriteString( const char *pstring )
{
	const char *s = pstring ? pstring : "";
	PutBytes( s, Q_strlen( s ) + 1 );
}

void CHL2RPMSaveAdapter::WriteString( const string_t *stringId, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		const char *s = ( stringId && stringId[i] != NULL_STRING ) ? STRING( stringId[i] ) : "";
		if ( !s )
			s = "";
		PutBytes( s, Q_strlen( s ) + 1 );
	}
}

void CHL2RPMSaveAdapter::WriteVector( const Vector &value )
{
	PutBytes( &value, sizeof( Vector ) );
}

void CHL2RPMSaveAdapter::WriteVector( const Vector *value, int count )
{
	if ( count > 0 )
		PutBytes( value, count * (int)sizeof( Vector ) );
}

void CHL2RPMSaveAdapter::WriteQuaternion( const Quaternion &value )
{
	PutBytes( &value, sizeof( Quaternion ) );
}

void CHL2RPMSaveAdapter::WriteQuaternion( const Quaternion *value, int count )
{
	if ( count > 0 )
		PutBytes( value, count * (int)sizeof( Quaternion ) );
}

void CHL2RPMSaveAdapter::WriteShort( const char *pname, const short *value, int count )
{
	WriteNamedField( pname, value, count * (int)sizeof( short ) );
}

void CHL2RPMSaveAdapter::WriteInt( const char *pname, const int *value, int count )
{
	WriteNamedField( pname, value, count * (int)sizeof( int ) );
}

void CHL2RPMSaveAdapter::WriteBool( const char *pname, const bool *value, int count )
{
	WriteNamedField( pname, value, count * (int)sizeof( bool ) );
}

void CHL2RPMSaveAdapter::WriteFloat( const char *pname, const float *value, int count )
{
	WriteNamedField( pname, value, count * (int)sizeof( float ) );
}

void CHL2RPMSaveAdapter::WriteData( const char *pname, int size, const char *pdata )
{
	WriteNamedField( pname, pdata, size );
}

void CHL2RPMSaveAdapter::WriteString( const char *pname, const char *pstring )
{
	const char *s = pstring ? pstring : "";
	WriteNamedField( pname, s, Q_strlen( s ) + 1 );
}

void CHL2RPMSaveAdapter::WriteString( const char *pname, const string_t *stringId, int count )
{
	if ( count == 1 )
	{
		WriteString( pname, stringId && *stringId != NULL_STRING ? STRING( *stringId ) : "" );
		return;
	}
	int totalBytes = 0;
	for ( int i = 0; i < count; ++i )
	{
		const char *s = ( stringId && stringId[i] != NULL_STRING ) ? STRING( stringId[i] ) : "";
		totalBytes += ( s ? Q_strlen( s ) : 0 ) + 1;
	}
	WriteRecordHeader( pname, totalBytes );
	WriteString( stringId, count );
}

void CHL2RPMSaveAdapter::WriteVector( const char *pname, const Vector &value )
{
	WriteNamedField( pname, &value, sizeof( Vector ) );
}

void CHL2RPMSaveAdapter::WriteVector( const char *pname, const Vector *value, int count )
{
	WriteNamedField( pname, value, count * (int)sizeof( Vector ) );
}

void CHL2RPMSaveAdapter::WriteQuaternion( const char *pname, const Quaternion &value )
{
	WriteNamedField( pname, &value, sizeof( Quaternion ) );
}

void CHL2RPMSaveAdapter::WriteQuaternion( const char *pname, const Quaternion *value, int count )
{
	WriteNamedField( pname, value, count * (int)sizeof( Quaternion ) );
}

void CHL2RPMSaveAdapter::WriteTime( const float *value, int count )
{
	WriteFloat( value, count );
}

void CHL2RPMSaveAdapter::WriteTime( const char *pname, const float *value, int count )
{
	WriteFloat( pname, value, count );
}

void CHL2RPMSaveAdapter::WriteTick( const int *value, int count )
{
	WriteInt( value, count );
}

void CHL2RPMSaveAdapter::WriteTick( const char *pname, const int *value, int count )
{
	WriteInt( pname, value, count );
}

void CHL2RPMSaveAdapter::WritePositionVector( const Vector &value )
{
	Vector v = m_bUseLandmark ? ( value - m_vecLandmarkOrigin ) : value;
	WriteVector( v );
}

void CHL2RPMSaveAdapter::WritePositionVector( const Vector *value, int count )
{
	for ( int i = 0; i < count; ++i )
		WritePositionVector( value[i] );
}

void CHL2RPMSaveAdapter::WritePositionVector( const char *pname, const Vector &value )
{
	Vector v = m_bUseLandmark ? ( value - m_vecLandmarkOrigin ) : value;
	WriteVector( pname, v );
}

void CHL2RPMSaveAdapter::WritePositionVector( const char *pname, const Vector *value, int count )
{
	WriteRecordHeader( pname, count * (int)sizeof( Vector ) );
	WritePositionVector( value, count );
}

void CHL2RPMSaveAdapter::WriteFunction( datamap_t *pMap, const char *pname, inputfunc_t **value, int count )
{
	// Note: 'value' points to the entity member slot holding inputfunc_t bytes (count == 1).
	const void *pMFPBytes = (const void *)value;
	const char *pszFuncName = RPMFunctionToName64( pMap, pMFPBytes );
	if ( !pszFuncName )
	{
		DevWarning( "[hl2rpm_save] Unregistered member function in %s::%s (saving NULL)\n",
			pMap && pMap->dataClassName ? pMap->dataClassName : "?",
			pname ? pname : "?" );
		pszFuncName = "";
	}
	WriteString( pname, pszFuncName );
}

void CHL2RPMSaveAdapter::WriteEntityPtr( CBaseEntity **ppEntity, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		uint32 id = m_pRemap ? m_pRemap->GetPersistIdForEntity( ppEntity[i] ) : RPM_PERSIST_ID_INVALID;
		PutU32( id );
	}
}

void CHL2RPMSaveAdapter::WriteEntityPtr( const char *pname, CBaseEntity **ppEntity, int count )
{
	WriteRecordHeader( pname, count * (int)sizeof( uint32 ) );
	WriteEntityPtr( ppEntity, count );
}

void CHL2RPMSaveAdapter::WriteEdictPtr( edict_t **ppEdict, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		uint32 id = m_pRemap ? m_pRemap->GetPersistIdForEdict( ppEdict[i] ) : RPM_PERSIST_ID_INVALID;
		PutU32( id );
	}
}

void CHL2RPMSaveAdapter::WriteEdictPtr( const char *pname, edict_t **ppEdict, int count )
{
	WriteRecordHeader( pname, count * (int)sizeof( uint32 ) );
	WriteEdictPtr( ppEdict, count );
}

void CHL2RPMSaveAdapter::WriteEHandle( const EHANDLE *pEHandle, int count )
{
	for ( int i = 0; i < count; ++i )
	{
		const CBaseEntity *pEnt = pEHandle[i].Get();
		uint32 id = m_pRemap ? m_pRemap->GetPersistIdForEntity( pEnt ) : RPM_PERSIST_ID_INVALID;
		PutU32( id );
	}
}

void CHL2RPMSaveAdapter::WriteEHandle( const char *pname, const EHANDLE *pEHandle, int count )
{
	WriteRecordHeader( pname, count * (int)sizeof( uint32 ) );
	WriteEHandle( pEHandle, count );
}

//=============================================================================
// CHL2RPMRestoreAdapter
//=============================================================================
CHL2RPMRestoreAdapter::CHL2RPMRestoreAdapter( CUtlBuffer *pBuffer, const CRPMStringSymbolTable *pSymbols, const CRPMEntityRemapTable *pRemap )
	: m_pBuf( pBuffer ),
	  m_pSymbols( pSymbols ),
	  m_pRemap( pRemap ),
	  m_flSavedCurtime( 0.0f ),
	  m_flTargetCurtime( 0.0f ),
	  m_nSavedTick( 0 ),
	  m_nTargetTick( 0 ),
	  m_bUseLandmark( false ),
	  m_vecLandmarkTarget( vec3_origin ),
	  m_bPrecache( true ),
	  m_bKeepHammerID( false ),
	  m_bKeepBrushModel( false ),
	  m_nLastRecordSize( 0 ),
	  m_nLastRecordSymbol( 0 )
{
}

void CHL2RPMRestoreAdapter::SetTimeRebase( float flSavedCurtime, float flTargetCurtime, int nSavedTick, int nTargetTick )
{
	m_flSavedCurtime = flSavedCurtime;
	m_flTargetCurtime = flTargetCurtime;
	m_nSavedTick = nSavedTick;
	m_nTargetTick = nTargetTick;
	m_GameInfo.levelInfo.time = flTargetCurtime;
}

void CHL2RPMRestoreAdapter::SetLandmarkOffset( bool bUseLandmark, const Vector &vecLandmarkTarget )
{
	m_bUseLandmark = bUseLandmark;
	m_vecLandmarkTarget = vecLandmarkTarget;
	m_GameInfo.levelInfo.fUseLandmark = bUseLandmark ? 1 : 0;
	m_GameInfo.levelInfo.vecLandmarkOffset = bUseLandmark ? vecLandmarkTarget : vec3_origin;
}

int CHL2RPMRestoreAdapter::GetReadPos() const
{
	return m_pBuf ? m_pBuf->TellGet() : 0;
}

void CHL2RPMRestoreAdapter::SetReadPos( int pos )
{
	if ( m_pBuf )
		m_pBuf->SeekGet( CUtlBuffer::SEEK_HEAD, pos );
}

int CHL2RPMRestoreAdapter::BytesLeft() const
{
	return m_pBuf ? Max( 0, m_pBuf->GetBytesRemaining() ) : 0;
}

void CHL2RPMRestoreAdapter::RawReadBytes( void *pDest, int nBytes )
{
	if ( nBytes <= 0 || !pDest )
		return;
	const int avail = BytesLeft();
	const int toRead = Min( nBytes, avail );
	if ( toRead > 0 )
		m_pBuf->Get( pDest, toRead );
	if ( toRead < nBytes )
		memset( (char *)pDest + toRead, 0, nBytes - toRead );
}

void CHL2RPMRestoreAdapter::RawSkipBytes( int nBytes )
{
	if ( nBytes <= 0 || !m_pBuf )
		return;
	const int target = Min( m_pBuf->TellMaxPut(), GetReadPos() + nBytes );
	SetReadPos( target );
}

void CHL2RPMRestoreAdapter::ReadHeader( SaveRestoreRecordHeader_t *pheader )
{
	uint32 sym = 0, byteSize = 0;
	RawReadBytes( &sym, sizeof( sym ) );
	RawReadBytes( &byteSize, sizeof( byteSize ) );
	m_nLastRecordSymbol = sym;
	m_nLastRecordSize = (int)byteSize;
	if ( pheader )
	{
		pheader->symbol = (uint16)Min( sym, (uint32)0xFFFEu );
		pheader->size = (uint16)Min( byteSize, (uint32)0xFFFEu );
	}
}

int CHL2RPMRestoreAdapter::SkipHeader()
{
	ReadHeader( NULL );
	return m_nLastRecordSize;
}

const char *CHL2RPMRestoreAdapter::StringFromHeaderSymbol( int symbol )
{
	if ( !m_pSymbols || symbol < 0 )
		return "";
	return m_pSymbols->GetString( (uint32)symbol );
}

void CHL2RPMRestoreAdapter::StartBlock( SaveRestoreRecordHeader_t *pHeader )
{
	ReadHeader( pHeader );
	m_BlockEndStack.AddToTail( GetReadPos() + m_nLastRecordSize );
}

void CHL2RPMRestoreAdapter::StartBlock( char szBlockName[SIZE_BLOCK_NAME_BUF] )
{
	ReadHeader( NULL );
	m_BlockEndStack.AddToTail( GetReadPos() + m_nLastRecordSize );
	if ( szBlockName )
		Q_strncpy( szBlockName, m_pSymbols ? m_pSymbols->GetString( m_nLastRecordSymbol ) : "", SIZE_BLOCK_NAME_BUF );
}

void CHL2RPMRestoreAdapter::StartBlock()
{
	StartBlock( (SaveRestoreRecordHeader_t *)NULL );
}

void CHL2RPMRestoreAdapter::EndBlock()
{
	Assert( m_BlockEndStack.Count() > 0 );
	if ( m_BlockEndStack.Count() <= 0 )
		return;

	const int endPos = m_BlockEndStack[m_BlockEndStack.Count() - 1];
	m_BlockEndStack.Remove( m_BlockEndStack.Count() - 1 );
	SetReadPos( endPos );
}

void CHL2RPMRestoreAdapter::EmptyFields( void *pBaseData, typedescription_t *pFields, int fieldcount )
{
	// Because CHL2RPMSaveAdapter writes all FTYPEDESC_SAVE fields unconditionally,
	// we MUST NOT wipe DEFINE_PHYSPTR pointers created by Spawn(), and we only reset
	// custom fields that have safe MakeEmpty semantics.
	for ( int i = 0; i < fieldcount; ++i )
	{
		typedescription_t *pField = &pFields[i];
		if ( !( pField->flags & FTYPEDESC_SAVE ) )
			continue;
		if ( pField->fieldType == FIELD_CUSTOM && HL2RPMSave_IsPhysicsPtrOps( pField->pSaveRestoreOps ) )
			continue;
	}
}

int CHL2RPMRestoreAdapter::ReadAll( void *pLeafObject, datamap_t *pLeafMap )
{
	if ( !pLeafObject || !pLeafMap )
		return 0;
	return DoReadAll( pLeafObject, pLeafMap, pLeafMap );
}

int CHL2RPMRestoreAdapter::DoReadAll( void *pLeafObject, datamap_t *pLeafMap, datamap_t *pCurMap )
{
	if ( pCurMap->baseMap )
	{
		if ( !DoReadAll( pLeafObject, pLeafMap, pCurMap->baseMap ) )
			return 0;
	}
	return ReadFields( pCurMap->dataClassName, pLeafObject, pLeafMap, pCurMap->dataDesc, pCurMap->dataNumFields );
}

typedescription_t *CHL2RPMRestoreAdapter::FindFieldDesc( const char *pszName, typedescription_t *pFields, int fieldCount, int *pCookie )
{
	if ( !pszName || !pszName[0] || fieldCount <= 0 )
		return NULL;

	int idx = *pCookie;
	if ( idx < 0 || idx >= fieldCount )
		idx = 0;

	for ( int i = 0; i < fieldCount; ++i )
	{
		typedescription_t *pCandidate = &pFields[idx];
		idx = ( idx + 1 ) % fieldCount;
		if ( pCandidate->fieldName && !Q_stricmp( pCandidate->fieldName, pszName ) )
		{
			*pCookie = idx;
			return pCandidate;
		}
	}
	return NULL;
}

int CHL2RPMRestoreAdapter::ReadFields( const char *pname, void *pBaseData, datamap_t *pMap, typedescription_t *pFields, int fieldcount )
{
	if ( BytesLeft() < (int)( sizeof( uint32 ) + sizeof( int ) ) )
		return 0;

	const int startPos = GetReadPos();
	uint32 savedClassSym = 0;
	RawReadBytes( &savedClassSym, sizeof( savedClassSym ) );
	const char *pszSavedClass = m_pSymbols ? m_pSymbols->GetString( savedClassSym ) : "";
	if ( pname && pname[0] && Q_stricmp( pszSavedClass, pname ) != 0 )
	{
		DevWarning( "[hl2rpm_save] ReadFields class mismatch: expected '%s', got '%s'\n", pname, pszSavedClass );
		SetReadPos( startPos );
		return 0;
	}

	const int nSavedFields = ReadInt();
	int cookie = 0;
	for ( int i = 0; i < nSavedFields; ++i )
	{
		ReadHeader( NULL );
		const uint32 fieldSym = m_nLastRecordSymbol;
		const int recordBytes = m_nLastRecordSize;
		const int payloadStartPos = GetReadPos();
		const int payloadEndPos = payloadStartPos + recordBytes;

		const char *pszFieldName = m_pSymbols ? m_pSymbols->GetString( fieldSym ) : "";
		// CBaseEntity::Restore precaches the model immediately. Never let
		// an old *N select another piece of the new BSP, even transiently.
		if ( m_bKeepHammerID && !Q_strcmp( pszSavedClass, "CBaseEntity" ) &&
			 ( !Q_strcmp( pszFieldName, "m_iHammerID" ) ||
			   ( m_bKeepBrushModel && !Q_strcmp( pszFieldName, "m_ModelName" ) ) ) )
		{
			SetReadPos( payloadEndPos );
			continue;
		}
		typedescription_t *pField = FindFieldDesc( pszFieldName, pFields, fieldcount, &cookie );
		if ( pField && ( pField->flags & FTYPEDESC_SAVE ) &&
			 !( pField->fieldType == FIELD_CUSTOM && HL2RPMSave_IsPhysicsPtrOps( pField->pSaveRestoreOps ) ) )
		{
			if ( pField->fieldType == FIELD_EMBEDDED || pField->fieldType == FIELD_CUSTOM )
			{
				m_BlockEndStack.AddToTail( payloadEndPos );
				ReadSingleField( recordBytes, (char *)pBaseData + pField->fieldOffset[TD_OFFSET_NORMAL], pMap, pField );
				EndBlock();
			}
			else
			{
				ReadSingleField( recordBytes, (char *)pBaseData + pField->fieldOffset[TD_OFFSET_NORMAL], pMap, pField );
				if ( GetReadPos() != payloadEndPos )
					SetReadPos( payloadEndPos );
			}
		}
		else
		{
			SetReadPos( payloadEndPos );
		}
	}
	return 1;
}

void CHL2RPMRestoreAdapter::ReadSingleField( int nRecordBytes, void *pDest, datamap_t *pRootMap, typedescription_t *pField )
{
	switch ( pField->fieldType )
	{
	case FIELD_FLOAT:
		ReadFloat( (float *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_STRING:
		ReadString( (string_t *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_MODELNAME:
	case FIELD_SOUNDNAME:
	{
		string_t *pStr = (string_t *)pDest;
		const int nRead = ReadString( pStr, pField->fieldSize, nRecordBytes );
		if ( m_bPrecache )
		{
			for ( int i = 0; i < nRead; ++i )
			{
				if ( pStr[i] == NULL_STRING )
					continue;
				const char *psz = STRING( pStr[i] );
				if ( !psz || !psz[0] )
					continue;
				if ( pField->fieldType == FIELD_MODELNAME )
					CBaseEntity::PrecacheModel( psz );
				else
					CBaseEntity::PrecacheScriptSound( psz );
			}
		}
		break;
	}

	case FIELD_VECTOR:
		ReadVector( (Vector *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_VECTOR2D:
		ReadData( (char *)pDest, (int)pField->fieldSize * (int)sizeof( Vector2D ), nRecordBytes );
		break;

	case FIELD_QUATERNION:
		ReadQuaternion( (Quaternion *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_INTEGER:
		if ( pField->fieldSize == 1 && pField->fieldSizeInBytes == (int)sizeof( int64 ) && nRecordBytes == (int)sizeof( int64 ) )
			ReadData( (char *)pDest, sizeof( int64 ), nRecordBytes );
		else
			ReadInt( (int *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_BOOLEAN:
		ReadBool( (bool *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_SHORT:
		// CBaseEntity::m_nModelIndex is declared FIELD_SHORT ("modelindex") rather than FIELD_MODELINDEX,
		// and server model precache order on load differs from a fresh map when SpawnLayer is skipped.
		// Consume the saved short so existing .rpmsav streams stay 100% aligned without clobbering the
		// live precache index (Stage 4 resolves m_nModelIndex deterministically from m_ModelName).
		if ( pField->fieldName && !Q_strcmp( pField->fieldName, "m_nModelIndex" ) )
		{
			short dummy[16];
			ReadShort( dummy, Min( (int)pField->fieldSize, (int)ARRAYSIZE( dummy ) ), nRecordBytes );
		}
		else
		{
			ReadShort( (short *)pDest, pField->fieldSize, nRecordBytes );
		}
		break;

	case FIELD_CHARACTER:
		ReadData( (char *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_COLOR32:
		ReadData( (char *)pDest, 4 * (int)pField->fieldSize, nRecordBytes );
		break;

	case FIELD_EMBEDDED:
	{
		int nCount = pField->fieldSize;
		char *pElem = (char *)( ( !( pField->flags & FTYPEDESC_PTR ) ) ? pDest : *( (void **)pDest ) );
		if ( pElem && pField->td )
		{
			// In DEFINE_EMBEDDED* (including DEFINE_EMBEDDED_ARRAY), fieldSizeInBytes is always sizeof(elem[0]).
			const int stride = pField->fieldSizeInBytes;
			for ( int i = 0; i < nCount; ++i )
			{
				ReadAll( pElem, pField->td );
				pElem += stride;
			}
		}
		break;
	}

	case FIELD_CUSTOM:
	{
		if ( HL2RPMSave_IsPhysicsPtrOps( pField->pSaveRestoreOps ) )
			break;

		// Clear BSP-parsed CBaseEntityOutput action chains before restoring saved outputs
		// so FireOnce outputs that already fired never resurrect!
		if ( pField->pSaveRestoreOps == eventFuncs )
		{
			CBaseEntityOutput *pOut = (CBaseEntityOutput *)pDest;
			for ( int i = 0; i < pField->fieldSize; ++i )
				pOut[i].DeleteAllElements();
		}

		SaveRestoreFieldInfo_t fieldInfo =
		{
			pDest,
			( (char *)pDest ) - pField->fieldOffset[TD_OFFSET_NORMAL],
			pField
		};
		pField->pSaveRestoreOps->MakeEmpty( fieldInfo );
		pField->pSaveRestoreOps->Restore( fieldInfo, this );
		break;
	}

	case FIELD_CLASSPTR:
		ReadEntityPtr( (CBaseEntity **)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_EDICT:
		ReadEdictPtr( (edict_t **)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_EHANDLE:
		ReadEHandle( (EHANDLE *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_POSITION_VECTOR:
		ReadPositionVector( (Vector *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_TIME:
		ReadTime( (float *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_TICK:
		ReadTick( (int *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_MODELINDEX:
	{
		int *pModelIndex = (int *)pDest;
		CUtlVector<string_t> names;
		names.SetCount( pField->fieldSize );
		const int nRead = ReadString( names.Base(), pField->fieldSize, nRecordBytes );
		for ( int i = 0; i < nRead; ++i )
		{
			if ( names[i] == NULL_STRING || !STRING( names[i] )[0] )
			{
				pModelIndex[i] = -1;
				continue;
			}
			if ( m_bPrecache )
				pModelIndex[i] = CBaseEntity::PrecacheModel( STRING( names[i] ) );
			else
				pModelIndex[i] = modelinfo->GetModelIndex( STRING( names[i] ) );
		}
		break;
	}

	case FIELD_MATERIALINDEX:
	{
		int *pMatIndex = (int *)pDest;
		CUtlVector<string_t> names;
		names.SetCount( pField->fieldSize );
		const int nRead = ReadString( names.Base(), pField->fieldSize, nRecordBytes );
		for ( int i = 0; i < nRead; ++i )
		{
			if ( names[i] == NULL_STRING || !STRING( names[i] )[0] )
			{
				pMatIndex[i] = 0;
				continue;
			}
			if ( m_bPrecache )
				PrecacheMaterial( STRING( names[i] ) );
			pMatIndex[i] = GetMaterialIndex( STRING( names[i] ) );
		}
		break;
	}

	case FIELD_FUNCTION:
		ReadFunction( pRootMap, (inputfunc_t **)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_VMATRIX:
		ReadVMatrix( (VMatrix *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_VMATRIX_WORLDSPACE:
		ReadVMatrixWorldspace( (VMatrix *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_MATRIX3X4_WORLDSPACE:
		ReadMatrix3x4Worldspace( (matrix3x4_t *)pDest, pField->fieldSize, nRecordBytes );
		break;

	case FIELD_INTERVAL:
		ReadData( (char *)pDest, (int)pField->fieldSize * (int)sizeof( interval_t ), nRecordBytes );
		break;

	case FIELD_INPUT:
		ReadInt( (int *)pDest, pField->fieldSize, nRecordBytes );
		break;

	default:
		RawSkipBytes( nRecordBytes );
		break;
	}
}

short CHL2RPMRestoreAdapter::ReadShort( void )
{
	short v = 0;
	RawReadBytes( &v, sizeof( v ) );
	return v;
}

int CHL2RPMRestoreAdapter::ReadShort( short *pValue, int count, int nBytesAvailable )
{
	const int want = count * (int)sizeof( short );
	const int actual = ( nBytesAvailable > 0 ) ? Min( want, nBytesAvailable ) : want;
	RawReadBytes( pValue, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	return actual / (int)sizeof( short );
}

int CHL2RPMRestoreAdapter::ReadInt( void )
{
	int v = 0;
	RawReadBytes( &v, sizeof( v ) );
	return v;
}

int CHL2RPMRestoreAdapter::ReadInt( int *pValue, int count, int nBytesAvailable )
{
	const int want = count * (int)sizeof( int );
	const int actual = ( nBytesAvailable > 0 ) ? Min( want, nBytesAvailable ) : want;
	RawReadBytes( pValue, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	return actual / (int)sizeof( int );
}

int CHL2RPMRestoreAdapter::ReadBool( bool *pValue, int count, int nBytesAvailable )
{
	const int want = count * (int)sizeof( bool );
	const int actual = ( nBytesAvailable > 0 ) ? Min( want, nBytesAvailable ) : want;
	RawReadBytes( pValue, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	return actual / (int)sizeof( bool );
}

int CHL2RPMRestoreAdapter::ReadFloat( float *pValue, int count, int nBytesAvailable )
{
	const int want = count * (int)sizeof( float );
	const int actual = ( nBytesAvailable > 0 ) ? Min( want, nBytesAvailable ) : want;
	RawReadBytes( pValue, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	return actual / (int)sizeof( float );
}

int CHL2RPMRestoreAdapter::ReadData( char *pData, int size, int nBytesAvailable )
{
	const int actual = ( nBytesAvailable > 0 ) ? Min( size, nBytesAvailable ) : size;
	RawReadBytes( pData, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	return actual;
}

void CHL2RPMRestoreAdapter::ReadString( char *pDest, int nSizeDest, int nBytesAvailable )
{
	if ( !pDest || nSizeDest <= 0 )
	{
		if ( nBytesAvailable > 0 )
			RawSkipBytes( nBytesAvailable );
		return;
	}

	if ( nBytesAvailable > 0 )
	{
		const int copyLen = Min( nSizeDest - 1, nBytesAvailable );
		RawReadBytes( pDest, copyLen );
		pDest[copyLen] = '\0';
		if ( nBytesAvailable > copyLen )
			RawSkipBytes( nBytesAvailable - copyLen );
	}
	else
	{
		int pos = 0;
		while ( BytesLeft() > 0 )
		{
			char c = 0;
			RawReadBytes( &c, 1 );
			if ( pos < nSizeDest - 1 )
				pDest[pos++] = c;
			if ( c == '\0' )
				break;
		}
		pDest[Min( pos, nSizeDest - 1 )] = '\0';
	}
}

int CHL2RPMRestoreAdapter::ReadString( string_t *pString, int count, int nBytesAvailable )
{
	const int startPos = GetReadPos();
	const int endLimit = ( nBytesAvailable > 0 ) ? ( startPos + nBytesAvailable ) : INT_MAX;
	CUtlVector<char> scratch;
	scratch.EnsureCapacity( 256 );

	int nRead = 0;
	for ( int i = 0; i < count; ++i )
	{
		if ( GetReadPos() >= endLimit || BytesLeft() <= 0 )
		{
			pString[i] = NULL_STRING;
			continue;
		}

		scratch.RemoveAll();
		while ( GetReadPos() < endLimit && BytesLeft() > 0 )
		{
			char c = 0;
			RawReadBytes( &c, 1 );
			scratch.AddToTail( c );
			if ( c == '\0' )
				break;
		}
		if ( scratch.Count() == 0 || scratch[scratch.Count() - 1] != '\0' )
			scratch.AddToTail( '\0' );

		pString[i] = scratch[0] ? AllocPooledString( scratch.Base() ) : NULL_STRING;
		++nRead;
	}

	if ( nBytesAvailable > 0 && GetReadPos() < endLimit )
		SetReadPos( endLimit );

	return nRead;
}

int CHL2RPMRestoreAdapter::ReadVector( Vector *pValue )
{
	RawReadBytes( pValue, sizeof( Vector ) );
	return 1;
}

int CHL2RPMRestoreAdapter::ReadVector( Vector *pValue, int count, int nBytesAvailable )
{
	const int want = count * (int)sizeof( Vector );
	const int actual = ( nBytesAvailable > 0 ) ? Min( want, nBytesAvailable ) : want;
	RawReadBytes( pValue, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	return actual / (int)sizeof( Vector );
}

int CHL2RPMRestoreAdapter::ReadQuaternion( Quaternion *pValue )
{
	RawReadBytes( pValue, sizeof( Quaternion ) );
	return 1;
}

int CHL2RPMRestoreAdapter::ReadQuaternion( Quaternion *pValue, int count, int nBytesAvailable )
{
	const int want = count * (int)sizeof( Quaternion );
	const int actual = ( nBytesAvailable > 0 ) ? Min( want, nBytesAvailable ) : want;
	RawReadBytes( pValue, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	return actual / (int)sizeof( Quaternion );
}

int CHL2RPMRestoreAdapter::ReadTime( float *pValue, int count, int nBytesAvailable )
{
	const int nRead = ReadFloat( pValue, count, nBytesAvailable );
	const float dt = m_flTargetCurtime - m_flSavedCurtime;
	for ( int i = 0; i < nRead; ++i )
	{
		if ( pValue[i] != 0.0f && pValue[i] != INVALID_TIME )
			pValue[i] += dt;
	}
	return nRead;
}

int CHL2RPMRestoreAdapter::ReadTick( int *pValue, int count, int nBytesAvailable )
{
	const int nRead = ReadInt( pValue, count, nBytesAvailable );
	const int dTick = m_nTargetTick - m_nSavedTick;
	for ( int i = 0; i < nRead; ++i )
	{
		if ( pValue[i] != TICK_NEVER_THINK && pValue[i] > 0 )
		{
			pValue[i] += dTick;
			if ( pValue[i] < 1 )
				pValue[i] = 1;
		}
	}
	return nRead;
}

int CHL2RPMRestoreAdapter::ReadPositionVector( Vector *pValue )
{
	RawReadBytes( pValue, sizeof( Vector ) );
	if ( m_bUseLandmark )
		*pValue += m_vecLandmarkTarget;
	return 1;
}

int CHL2RPMRestoreAdapter::ReadPositionVector( Vector *pValue, int count, int nBytesAvailable )
{
	const int nRead = ReadVector( pValue, count, nBytesAvailable );
	if ( m_bUseLandmark )
	{
		for ( int i = 0; i < nRead; ++i )
			pValue[i] += m_vecLandmarkTarget;
	}
	return nRead;
}

int CHL2RPMRestoreAdapter::ReadFunction( datamap_t *pMap, inputfunc_t **pValue, int count, int nBytesAvailable )
{
	char szFuncName[256];
	ReadString( szFuncName, sizeof( szFuncName ), nBytesAvailable );
	if ( !RPMFunctionFromName64( pMap, szFuncName, (void *)pValue ) )
	{
		DevWarning( "[hl2rpm_save] Failed to resolve function '%s' on %s\n",
			szFuncName,
			pMap && pMap->dataClassName ? pMap->dataClassName : "?" );
	}
	return 1;
}

int CHL2RPMRestoreAdapter::ReadEntityPtr( CBaseEntity **ppEntity, int count, int nBytesAvailable )
{
	const int startPos = GetReadPos();
	for ( int i = 0; i < count; ++i )
	{
		uint32 id = RPM_PERSIST_ID_INVALID;
		if ( BytesLeft() >= (int)sizeof( id ) )
			RawReadBytes( &id, sizeof( id ) );
		ppEntity[i] = m_pRemap ? m_pRemap->ResolveEntity( id ) : NULL;
	}
	const int consumed = GetReadPos() - startPos;
	if ( nBytesAvailable > consumed )
		RawSkipBytes( nBytesAvailable - consumed );
	return count;
}

int CHL2RPMRestoreAdapter::ReadEdictPtr( edict_t **ppEdict, int count, int nBytesAvailable )
{
	const int startPos = GetReadPos();
	for ( int i = 0; i < count; ++i )
	{
		uint32 id = RPM_PERSIST_ID_INVALID;
		if ( BytesLeft() >= (int)sizeof( id ) )
			RawReadBytes( &id, sizeof( id ) );
		ppEdict[i] = m_pRemap ? m_pRemap->ResolveEdict( id ) : NULL;
	}
	const int consumed = GetReadPos() - startPos;
	if ( nBytesAvailable > consumed )
		RawSkipBytes( nBytesAvailable - consumed );
	return count;
}

int CHL2RPMRestoreAdapter::ReadEHandle( EHANDLE *pEHandle, int count, int nBytesAvailable )
{
	const int startPos = GetReadPos();
	for ( int i = 0; i < count; ++i )
	{
		uint32 id = RPM_PERSIST_ID_INVALID;
		if ( BytesLeft() >= (int)sizeof( id ) )
			RawReadBytes( &id, sizeof( id ) );
		pEHandle[i] = m_pRemap ? m_pRemap->ResolveEntity( id ) : NULL;
	}
	const int consumed = GetReadPos() - startPos;
	if ( nBytesAvailable > consumed )
		RawSkipBytes( nBytesAvailable - consumed );
	return count;
}

int CHL2RPMRestoreAdapter::ReadVMatrix( VMatrix *pValue, int count, int nBytesAvailable )
{
	const int want = count * (int)sizeof( VMatrix );
	const int actual = ( nBytesAvailable > 0 ) ? Min( want, nBytesAvailable ) : want;
	RawReadBytes( pValue, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	return actual / (int)sizeof( VMatrix );
}

int CHL2RPMRestoreAdapter::ReadVMatrixWorldspace( VMatrix *pValue, int count, int nBytesAvailable )
{
	const int nRead = ReadVMatrix( pValue, count, nBytesAvailable );
	if ( m_bUseLandmark )
	{
		for ( int i = 0; i < nRead; ++i )
			pValue[i].SetTranslation( pValue[i].GetTranslation() + m_vecLandmarkTarget );
	}
	return nRead;
}

int CHL2RPMRestoreAdapter::ReadMatrix3x4Worldspace( matrix3x4_t *pValue, int nElems, int nBytesAvailable )
{
	const int want = nElems * (int)sizeof( matrix3x4_t );
	const int actual = ( nBytesAvailable > 0 ) ? Min( want, nBytesAvailable ) : want;
	RawReadBytes( pValue, actual );
	if ( nBytesAvailable > actual )
		RawSkipBytes( nBytesAvailable - actual );
	const int nRead = actual / (int)sizeof( matrix3x4_t );
	if ( m_bUseLandmark )
	{
		for ( int i = 0; i < nRead; ++i )
		{
			Vector pos;
			MatrixGetColumn( pValue[i], 3, pos );
			pos += m_vecLandmarkTarget;
			MatrixSetColumn( pos, 3, pValue[i] );
		}
	}
	return nRead;
}
