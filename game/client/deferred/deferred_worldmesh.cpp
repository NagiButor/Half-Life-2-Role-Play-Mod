//========= HL2RPM ============================================================//
//
// Purpose: The map's faces as static meshes of our own, for the shadow views.
//
// The engine draws the world of a view material by material, in the order its
// walk through the BSP met them, out of static meshes it keeps per vertex
// format - and starts a new entry of a list on its stack whenever the mesh
// changes from one material to the next: 127 entries, then "Too many vertex
// format changes in frame, whole world not rendered", and every material after
// that is NOT drawn in that view. Plain and bump mapped materials alternate all
// the way down such a list. The views that see all of a map - the sun's shadow
// cascades, the rain map - went over the limit on a map of 800 materials
// (map_v11): walls cast no shadow in the far cascades, and which walls changed
// with the order of the walk (the shadows of whole houses coming and going).
// (One vertex format for all brush materials made it worse: the engine fills
// its meshes first-fit, the small materials of the whole list go on topping up
// the first mesh while the others fill the next.)
//
// A shadow map needs no materials. The client reads the faces and the
// displacements of the world out of the .bsp itself and keeps them as static
// meshes on a grid: everything opaque with one brush material of the renderer
// (in a shadow view it draws its shadow pass - the depth with the bias of that
// view, both sides, the caster depth as color - exactly as the materials of
// the map did), each alpha tested material (fences, grates) with itself. A
// cascade is a few draw calls instead of several hundred, and all of the world
// is in it.
//
// Only in the shadow views (CBaseShadowView): the main view's G-buffer pass
// runs the same DrawExecute with its "depth" flag set.
//
//=============================================================================//

#include "cbase.h"
#include "deferred/deferred_shadow_receiver.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_worldmesh.h"
#include "weather/weather_render.h"

#include "bspfile.h"
#include "bspflags.h"
#include "mapentities_shared.h"
#include "filesystem.h"
#include "materialsystem/imesh.h"
#include "materialsystem/imaterialvar.h"
#include "tier1/KeyValues.h"
#include "tier1/utlmap.h"
#include "hl2rpm_crashdebug.h"

#include "tier0/memdbgon.h"

static ConVar r_deferred_shadow_worldmesh( "r_deferred_shadow_worldmesh", "2", FCVAR_ARCHIVE,
	"The world in the shadow maps comes from the renderer's own meshes of the map: 0 = from the engine's world lists (drops materials on maps with hundreds of them), 1 = the sun's cascades and the rain map, 2 = the lamps' shadows too" );
static ConVar r_deferred_shadow_solids( "r_deferred_shadow_solids", "1", 0,
	"Seal non-visible brush sides in sunlight and rain projections (0 = draw visible faces only)" );
static ConVar r_deferred_shadow_worldmesh_add( "r_deferred_shadow_worldmesh_add", "0", 0,
	"Dev: the engine's world on top of the meshes (for A/B)" );
static ConVar r_deferred_shadow_worldmesh_cull( "r_deferred_shadow_worldmesh_cull", "1", 0,
	"Dev: the cells of the world meshes outside a shadow view are skipped" );
static ConVar r_deferred_shadow_worldmesh_show( "r_deferred_shadow_worldmesh_show", "0", FCVAR_CHEAT,
	"Dev: draw the world meshes of the shadow maps into the main view as a wireframe (2 = solid)" );
static ConVar r_deferred_shadow_worldmesh_debug( "r_deferred_shadow_worldmesh_debug", "0", 0,
	"Dev: print what the shadow views drew of the world meshes, once a second" );

// the grid the meshes are cut on (units): a near cascade or a lamp touches a few cells
#define WORLDMESH_CELL			1024.0f
#define WORLDMESH_MAX_VERTS		32000
// DEFERRED_BRUSH shares one vertex declaration between its lightmapped
// G-buffer and depth snapshots. Supply both UV sets even for depth batches.
#define WORLDMESH_CASTER_FORMAT	( VERTEX_POSITION | VERTEX_NORMAL | VERTEX_TEXCOORD_SIZE( 0, 2 ) | VERTEX_TEXCOORD_SIZE( 1, 2 ) )

struct WMVertex_t
{
	Vector		vecPos;
	Vector		vecNormal;
	Vector2D	vecUV;
	Vector		vecS;
	Vector		vecT;
};

struct WMBatch_t
{
	int		iGroup;
	CUtlVector< WMVertex_t > verts;
	CUtlVector< unsigned short > indices;
};

struct WMMesh_t
{
	IMesh			*pMesh;
	IMaterial		*pMaterial;
	VertexFormat_t	fmt;	// what the mesh holds: the material's when it was built
	Vector			vecMins;
	Vector			vecMaxs;
	int				nTris;
	int				iGroup;
};

// what a face's vertices share
struct WMFaceBasis_t
{
	Vector	vecNormal;
	Vector	vecTangentS;
	Vector	vecTangentT;
	Vector	vecS;			// texels per unit
	Vector	vecT;
	float	flOffsetS;
	float	flOffsetT;
	float	flInvWidth;
	float	flInvHeight;

	void Set( WMVertex_t &v, const Vector &vecFlat ) const
	{
		v.vecNormal = vecNormal;
		v.vecS = vecTangentS;
		v.vecT = vecTangentT;
		v.vecUV.x = ( DotProduct( vecFlat, vecS ) + flOffsetS ) * flInvWidth;
		v.vecUV.y = ( DotProduct( vecFlat, vecT ) + flOffsetT ) * flInvHeight;
	}
};

static CUtlVector< WMMesh_t > s_Meshes;
// Watertight solid convex brush shadow hulls (from LUMP_BRUSHES/LUMP_BRUSHSIDES
// of dmodels[0], including SURF_NODRAW backsides, hidden end-caps & TOOLSBLOCKLIGHT, matching VRAD!)
static CUtlVector< WMMesh_t > s_ShadowHullMeshes;
// what a group is drawn with: [0] everything opaque (the material of our own), then one per
// alpha tested material of the map
enum
{
	GROUP_OPAQUE = 0,
	GROUP_FIRST_MATERIAL,
};
static CUtlVector< IMaterial * > s_GroupMaterials;
static CUtlVector< IMaterial * > s_GroupDepthMaterials;
static CUtlVector< IMaterial * > s_GroupSceneDepthMaterials;
static IMaterial *s_pCasterMaterial = NULL;
static IMaterial *s_pDepthWriteOpaque = NULL;
static IMaterial *s_pSceneDepthOpaque = NULL;
static int s_nDepthCloneGen = 0;
static bool s_bBuildTried = true;	// (no map yet)
static bool s_bReady = false;
// a material's vertex format isn't the one its mesh was built with any more (its shader was
// replaced after the map came up): the meshes are built anew
static bool s_bFormatChanged = false;
static float s_flNextRebuild = 0.0f;

static int s_nDebugViews = 0, s_nDebugMeshes = 0, s_nDebugTris = 0;

// the walls for the occlusion culling (the smallest face that counts, units^2)
#define WORLD_OCCLUDER_MIN_AREA 2048.0f
// (a triangle of a displacement: they come in hundreds, the frame's budget of walls takes the largest on screen)
#define WORLD_OCCLUDER_MIN_DISP_AREA 1024.0f
static CUtlVector< WorldOccluder_t > s_Occluders;
static unsigned int s_OccluderVersion;
static CUtlVector<Vector> s_PanoramaBase;

// Angle, not screen height: the stock sky camera scales and translates
// with the eye. White Forest and the trip to it share materials but mount
// those cards at different heights relative to their respective horizons.
float DeferredWorldMesh_PanoramaBase( const Vector &skyEye )
{
	float height = -1.0f;
	for ( int i = 0; i < s_PanoramaBase.Count(); ++i )
	{
		const Vector delta = s_PanoramaBase[i] - skyEye;
		const float sine = delta.z / Max( delta.Length(), 1.0f );
		// Disregard geometry in other BSP areas (e.g. cinematic rooms).
		if ( fabsf( sine ) < 0.25f )
			height = Max( height, sine );
	}
	return height > -1.0f ? height : 0.0f;
}

unsigned int DeferredWorldMesh_OccluderRevision() { return s_OccluderVersion; }

const WorldOccluder_t *DeferredWorldMesh_GetOccluders( int &nCount )
{
	nCount = s_Occluders.Count();
	return nCount ? s_Occluders.Base() : NULL;
}

int DeferredWorldMesh_Mode()
{
	return r_deferred_shadow_worldmesh.GetInt();
}

bool DeferredWorldMesh_AlsoEngine()
{
	return r_deferred_shadow_worldmesh_add.GetBool();
}

bool DeferredWorldMesh_IsReady()
{
	return s_bReady;
}

bool DeferredWorldMesh_ProjectBoundsInRegion(
	const Vector &regMins, const Vector &regMaxs,
	const Vector &axisR, const Vector &axisU, const Vector &axisF,
	const Vector &origin,
	float &outMinR, float &outMaxR,
	float &outMinU, float &outMaxU,
	float &outMinF, float &outMaxF )
{
	if ( !s_bReady )
		return false;

	float minR = FLT_MAX, maxR = -FLT_MAX;
	float minU = FLT_MAX, maxU = -FLT_MAX;
	float minF = FLT_MAX, maxF = -FLT_MAX;
	bool bAny = false;

	auto AccumList = [&]( const CUtlVector< WMMesh_t > &list )
	{
		for ( int i = 0; i < list.Count(); ++i )
		{
			const WMMesh_t &m = list[i];
			if ( m.vecMaxs.x < regMins.x || m.vecMins.x > regMaxs.x ||
				 m.vecMaxs.y < regMins.y || m.vecMins.y > regMaxs.y ||
				 m.vecMaxs.z < regMins.z || m.vecMins.z > regMaxs.z )
				continue;

			const Vector bMin( Max( m.vecMins.x, regMins.x ), Max( m.vecMins.y, regMins.y ), Max( m.vecMins.z, regMins.z ) );
			const Vector bMax( Min( m.vecMaxs.x, regMaxs.x ), Min( m.vecMaxs.y, regMaxs.y ), Min( m.vecMaxs.z, regMaxs.z ) );
			for ( int c = 0; c < 8; ++c )
			{
				const Vector pt(
					( c & 1 ) ? bMax.x : bMin.x,
					( c & 2 ) ? bMax.y : bMin.y,
					( c & 4 ) ? bMax.z : bMin.z );
				const Vector d = pt - origin;
				const float r = DotProduct( d, axisR );
				const float u = DotProduct( d, axisU );
				const float f = DotProduct( d, axisF );
				minR = Min( minR, r ); maxR = Max( maxR, r );
				minU = Min( minU, u ); maxU = Max( maxU, u );
				minF = Min( minF, f ); maxF = Max( maxF, f );
			}
			bAny = true;
		}
	};

	AccumList( s_ShadowHullMeshes );
	AccumList( s_Meshes );
	if ( !bAny )
		return false;

	outMinR = minR; outMaxR = maxR;
	outMinU = minU; outMaxU = maxU;
	outMinF = minF; outMaxF = maxF;
	return true;
}

template< class T >
static bool ReadLump( FileHandle_t hFile, const dheader_t &header, int iLump, CUtlVector< T > &out )
{
	const lump_t &lump = header.lumps[ iLump ];
	// (LZMA: console maps, "bspzip -repack -compress")
	// (these four bytes hold the uncompressed size of a compressed lump)
	const bool bCompressed = ( lump.uncompressedSize != 0 );
	if ( bCompressed || lump.filelen < 0 || ( lump.filelen % sizeof( T ) ) != 0 )
		return false;
	out.SetCount( lump.filelen / sizeof( T ) );
	if ( lump.filelen == 0 )
		return true;
	filesystem->Seek( hFile, lump.fileofs, FILESYSTEM_SEEK_HEAD );
	return filesystem->Read( out.Base(), lump.filelen, hFile ) == lump.filelen;
}

static void DestroyWorldMeshes()
{
	WeatherRender_ClearGlassShelters();
	if ( s_Meshes.Count() > 0 || s_ShadowHullMeshes.Count() > 0 )
	{
		CMatRenderContextPtr pRenderContext( materials );
		for ( int i = 0; i < s_Meshes.Count(); i++ )
		{
			if ( s_Meshes[i].pMesh )
				pRenderContext->DestroyStaticMesh( s_Meshes[i].pMesh );
		}
		s_Meshes.RemoveAll();
		for ( int i = 0; i < s_ShadowHullMeshes.Count(); i++ )
		{
			if ( s_ShadowHullMeshes[i].pMesh )
				pRenderContext->DestroyStaticMesh( s_ShadowHullMeshes[i].pMesh );
		}
		s_ShadowHullMeshes.RemoveAll();
	}
	// (the first is ours and outlives the map)
	for ( int i = GROUP_FIRST_MATERIAL; i < s_GroupMaterials.Count(); i++ )
		s_GroupMaterials[i]->DecrementReferenceCount();
	s_GroupMaterials.RemoveAll();
	for ( int i = GROUP_FIRST_MATERIAL; i < s_GroupDepthMaterials.Count(); i++ )
	{
		if ( s_GroupDepthMaterials[i] )
			s_GroupDepthMaterials[i]->DecrementReferenceCount();
	}
	s_GroupDepthMaterials.RemoveAll();
	for ( int i = GROUP_FIRST_MATERIAL; i < s_GroupSceneDepthMaterials.Count(); i++ )
	{
		if ( s_GroupSceneDepthMaterials[i] )
			s_GroupSceneDepthMaterials[i]->DecrementReferenceCount();
	}
	s_GroupSceneDepthMaterials.RemoveAll();
	s_nDepthCloneGen++;
	s_Occluders.Purge();
	s_PanoramaBase.Purge();
	++s_OccluderVersion;
	s_bReady = false;
}

static IMaterial *GetDepthWriteOpaqueMaterial()
{
	if ( !s_pDepthWriteOpaque )
	{
		KeyValues *pKV = new KeyValues( "SDK_DepthWrite" );
		pKV->SetInt( "$color_depth", 0 );
		pKV->SetInt( "$nocull", 1 );
		s_pDepthWriteOpaque = materials->CreateMaterial( "__hl2rpm_world_depthwrite_opaque", pKV );
		if ( s_pDepthWriteOpaque )
		{
			s_pDepthWriteOpaque->IncrementReferenceCount();
			s_pDepthWriteOpaque->Refresh();
		}
	}
	return ( s_pDepthWriteOpaque && !s_pDepthWriteOpaque->IsErrorMaterial() ) ? s_pDepthWriteOpaque : NULL;
}

static IMaterial *GetDepthWriteGroupMaterial( int iGroup )
{
	if ( iGroup < GROUP_FIRST_MATERIAL || iGroup >= s_GroupMaterials.Count() )
		return GetDepthWriteOpaqueMaterial();

	while ( s_GroupDepthMaterials.Count() < s_GroupMaterials.Count() )
		s_GroupDepthMaterials.AddToTail( NULL );

	if ( s_GroupDepthMaterials[ iGroup ] )
		return !s_GroupDepthMaterials[ iGroup ]->IsErrorMaterial() ? s_GroupDepthMaterials[ iGroup ] : NULL;

	IMaterial *pOrig = s_GroupMaterials[ iGroup ];
	if ( !pOrig || pOrig->IsErrorMaterial() )
		return GetDepthWriteOpaqueMaterial();

	const char *pszBaseTex = NULL;
	bool bFound = false;
	IMaterialVar *pBaseVar = pOrig->FindVar( "$basetexture", &bFound, false );
	if ( bFound && pBaseVar && pBaseVar->IsDefined() )
	{
		if ( pBaseVar->GetType() == MATERIAL_VAR_TYPE_TEXTURE )
		{
			ITexture *pTex = pBaseVar->GetTextureValue();
			if ( pTex && pTex->GetName() && pTex->GetName()[0] )
				pszBaseTex = pTex->GetName();
		}
		else if ( pBaseVar->GetType() == MATERIAL_VAR_TYPE_STRING )
		{
			pszBaseTex = pBaseVar->GetStringValue();
		}
	}

	if ( !pszBaseTex || !pszBaseTex[0] )
		return GetDepthWriteOpaqueMaterial();

	KeyValues *pKV = new KeyValues( "SDK_DepthWrite" );
	pKV->SetString( "$basetexture", pszBaseTex );
	pKV->SetInt( "$alphatest", 1 );
	pKV->SetInt( "$color_depth", 0 );

	IMaterialVar *pRefVar = pOrig->FindVar( "$alphatestreference", &bFound, false );
	if ( bFound && pRefVar && pRefVar->IsDefined() && pRefVar->GetFloatValue() > 0.0f )
		pKV->SetFloat( "$alphatestreference", pRefVar->GetFloatValue() );
	else
		pKV->SetFloat( "$alphatestreference", 0.5f );

	if ( pOrig->GetMaterialVarFlag( MATERIAL_VAR_NOCULL ) )
		pKV->SetInt( "$nocull", 1 );

	char szName[96];
	Q_snprintf( szName, sizeof( szName ), "__hl2rpm_world_dw_at_%d_%d", s_nDepthCloneGen, iGroup );
	IMaterial *pClone = materials->CreateMaterial( szName, pKV );
	if ( pClone )
	{
		pClone->IncrementReferenceCount();
		pClone->Refresh();
	}
	s_GroupDepthMaterials[ iGroup ] = pClone;
	return ( pClone && !pClone->IsErrorMaterial() ) ? pClone : NULL;
}

static IMaterial *GetSceneDepthOpaqueMaterial()
{
	if ( !s_pSceneDepthOpaque )
	{
		KeyValues *pKV = new KeyValues( "SDK_DepthWrite" );
		pKV->SetInt( "$color_depth", 1 );
		pKV->SetInt( "$nocull", 1 );
		s_pSceneDepthOpaque = materials->CreateMaterial( "__hl2rpm_world_scenedepth_opaque", pKV );
		if ( s_pSceneDepthOpaque )
		{
			s_pSceneDepthOpaque->IncrementReferenceCount();
			s_pSceneDepthOpaque->Refresh();
		}
	}
	return ( s_pSceneDepthOpaque && !s_pSceneDepthOpaque->IsErrorMaterial() ) ? s_pSceneDepthOpaque : NULL;
}

static IMaterial *GetSceneDepthGroupMaterial( int iGroup )
{
	if ( iGroup < GROUP_FIRST_MATERIAL || iGroup >= s_GroupMaterials.Count() )
		return GetSceneDepthOpaqueMaterial();

	while ( s_GroupSceneDepthMaterials.Count() < s_GroupMaterials.Count() )
		s_GroupSceneDepthMaterials.AddToTail( NULL );

	if ( s_GroupSceneDepthMaterials[ iGroup ] )
		return !s_GroupSceneDepthMaterials[ iGroup ]->IsErrorMaterial() ? s_GroupSceneDepthMaterials[ iGroup ] : NULL;

	IMaterial *pOrig = s_GroupMaterials[ iGroup ];
	if ( !pOrig || pOrig->IsErrorMaterial() )
		return GetSceneDepthOpaqueMaterial();

	const char *pszBaseTex = NULL;
	bool bFound = false;
	IMaterialVar *pBaseVar = pOrig->FindVar( "$basetexture", &bFound, false );
	if ( bFound && pBaseVar && pBaseVar->IsDefined() )
	{
		if ( pBaseVar->GetType() == MATERIAL_VAR_TYPE_TEXTURE )
		{
			ITexture *pTex = pBaseVar->GetTextureValue();
			if ( pTex && pTex->GetName() && pTex->GetName()[0] )
				pszBaseTex = pTex->GetName();
		}
		else if ( pBaseVar->GetType() == MATERIAL_VAR_TYPE_STRING )
		{
			pszBaseTex = pBaseVar->GetStringValue();
		}
	}

	if ( !pszBaseTex || !pszBaseTex[0] )
		return GetSceneDepthOpaqueMaterial();

	KeyValues *pKV = new KeyValues( "SDK_DepthWrite" );
	pKV->SetString( "$basetexture", pszBaseTex );
	pKV->SetInt( "$alphatest", 1 );
	pKV->SetInt( "$color_depth", 1 );

	IMaterialVar *pRefVar = pOrig->FindVar( "$alphatestreference", &bFound, false );
	if ( bFound && pRefVar && pRefVar->IsDefined() && pRefVar->GetFloatValue() > 0.0f )
		pKV->SetFloat( "$alphatestreference", pRefVar->GetFloatValue() );
	else
		pKV->SetFloat( "$alphatestreference", 0.5f );

	if ( pOrig->GetMaterialVarFlag( MATERIAL_VAR_NOCULL ) )
		pKV->SetInt( "$nocull", 1 );

	char szName[96];
	Q_snprintf( szName, sizeof( szName ), "__hl2rpm_world_sd_at_%d_%d", s_nDepthCloneGen, iGroup );
	IMaterial *pClone = materials->CreateMaterial( szName, pKV );
	if ( pClone )
	{
		pClone->IncrementReferenceCount();
		pClone->Refresh();
	}
	s_GroupSceneDepthMaterials[ iGroup ] = pClone;
	return ( pClone && !pClone->IsErrorMaterial() ) ? pClone : NULL;
}

static IMaterial *GetCasterMaterial()
{
	if ( !s_pCasterMaterial )
	{
		// a brush material of the renderer: in a shadow view it draws its shadow pass, as the
		// materials of the map do
		KeyValues *pKV = new KeyValues( "DEFERRED_BRUSH" );
		pKV->SetString( "$basetexture", "white" );
		s_pCasterMaterial = materials->CreateMaterial( "__hl2rpm_world_caster", pKV );
		if ( s_pCasterMaterial )
			s_pCasterMaterial->IncrementReferenceCount();
	}
	return ( s_pCasterMaterial && !s_pCasterMaterial->IsErrorMaterial() ) ? s_pCasterMaterial : NULL;
}

// -1 = casts nothing, -3 = opaque shadow batch only (unverified/unprecached: never a CPU software occluder),
//  0 = verified precached opaque (shadow caster + occluder), > 0 = the group of its alpha tested material
static int ClassifyMaterial( const char *pszName )
{
	IMaterial *pMat = materials->FindMaterial( pszName, TEXTURE_GROUP_WORLD, false );
	if ( !pMat || pMat->IsErrorMaterial() || !pMat->IsPrecached() )
		return -3;	// never bake missing/error/unprecached grates, fences, or glass into software occluders
	if ( pMat->IsTranslucent() || pMat->GetMaterialVarFlag( MATERIAL_VAR_NO_DRAW ) )
		return -1;
	const char *pszShader = pMat->GetShaderName();
	if ( pszShader && ( V_stristr( pszShader, "Water" ) || V_stristr( pszShader, "Refract" ) ) )
		return -1;
	if ( !pMat->IsAlphaTested() )
		return 0;

	int iGroup = s_GroupMaterials.Find( pMat );
	if ( iGroup < GROUP_FIRST_MATERIAL )
	{
		pMat->IncrementReferenceCount();
		iGroup = s_GroupMaterials.AddToTail( pMat );
	}
	return iGroup;
}

static WMBatch_t *GetBatch( CUtlVector< WMBatch_t * > &batches, CUtlMap< uint64, int, int > &lookup,
	int iGroup, const Vector &vecCenter, int nVerts )
{
	const int iCellX = (int)floorf( vecCenter.x / WORLDMESH_CELL ) + 4096;
	const int iCellY = (int)floorf( vecCenter.y / WORLDMESH_CELL ) + 4096;
	const uint64 key = ( (uint64)iGroup << 40 ) | ( (uint64)( iCellX & 0xFFFFF ) << 20 ) | (uint64)( iCellY & 0xFFFFF );

	const int idx = lookup.Find( key );
	if ( idx != lookup.InvalidIndex() )
	{
		WMBatch_t *pBatch = batches[ lookup[ idx ] ];
		if ( pBatch->verts.Count() + nVerts <= WORLDMESH_MAX_VERTS )
			return pBatch;
		// full: it stays in the list as it is, the cell goes on in a new one
		lookup.RemoveAt( idx );
	}

	WMBatch_t *pBatch = new WMBatch_t;
	pBatch->iGroup = iGroup;
	lookup.Insert( key, batches.AddToTail( pBatch ) );
	return pBatch;
}

static IMesh *CreateMesh( IMatRenderContext *pRenderContext, IMaterial *pMat, VertexFormat_t fmt, const WMBatch_t &batch )
{
	IMesh *pMesh = pRenderContext->CreateStaticMesh( fmt, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_WORLD, pMat );
	if ( !pMesh )
		return NULL;

	// (an alpha tested material asks for whatever its other passes read - tangents, a color,
	// lightmap coordinates: its mesh has to hold them, the shadow pass reads none of it)
	const bool bNormal = ( fmt & VERTEX_NORMAL ) != 0;
	const bool bColor = ( fmt & VERTEX_COLOR ) != 0;
	const bool bTangentS = ( fmt & VERTEX_TANGENT_S ) != 0;
	const bool bTangentT = ( fmt & VERTEX_TANGENT_T ) != 0;
	int nTexCoordSize[ VERTEX_MAX_TEXTURE_COORDINATES ];
	for ( int t = 0; t < VERTEX_MAX_TEXTURE_COORDINATES; t++ )
		nTexCoordSize[t] = TexCoordSize( t, fmt );

	CMeshBuilder meshBuilder;
	meshBuilder.Begin( pMesh, MATERIAL_TRIANGLES, batch.verts.Count(), batch.indices.Count() );
	for ( int i = 0; i < batch.verts.Count(); i++ )
	{
		const WMVertex_t &v = batch.verts[i];
		meshBuilder.Position3fv( v.vecPos.Base() );
		if ( bNormal )
			meshBuilder.Normal3fv( v.vecNormal.Base() );
		if ( bColor )
			meshBuilder.Color4ub( 255, 255, 255, 255 );
		if ( bTangentS )
			meshBuilder.TangentS3fv( v.vecS.Base() );
		if ( bTangentT )
			meshBuilder.TangentT3fv( v.vecT.Base() );
		for ( int t = 0; t < VERTEX_MAX_TEXTURE_COORDINATES; t++ )
		{
			const float flU = ( t == 0 ) ? v.vecUV.x : 0.0f;
			const float flV = ( t == 0 ) ? v.vecUV.y : 0.0f;
			switch ( nTexCoordSize[t] )
			{
			case 1: meshBuilder.TexCoord1f( t, flU ); break;
			case 2: meshBuilder.TexCoord2f( t, flU, flV ); break;
			case 3: meshBuilder.TexCoord3f( t, flU, flV, 0.0f ); break;
			case 4: meshBuilder.TexCoord4f( t, flU, flV, 0.0f, 0.0f ); break;
			}
		}
		meshBuilder.AdvanceVertex();
	}
	for ( int i = 0; i < batch.indices.Count(); i++ )
		meshBuilder.FastIndex( batch.indices[i] );
	meshBuilder.End();
	return pMesh;
}

static int __cdecl CompareMeshes( const WMMesh_t *pA, const WMMesh_t *pB )
{
	// the opaque faces first (most of the world: one Bind for all of them), then by material
	const bool bCasterA = ( pA->pMaterial == s_pCasterMaterial ), bCasterB = ( pB->pMaterial == s_pCasterMaterial );
	if ( bCasterA != bCasterB )
		return bCasterA ? -1 : 1;
	if ( pA->pMaterial != pB->pMaterial )
		return ( pA->pMaterial < pB->pMaterial ) ? -1 : 1;
	return 0;
}

struct WMVec3d_t
{
	double x, y, z;
};

static void BuildWatertightBrushShadowHulls(
	const CUtlVector< dmodel_t > &models,
	const CUtlVector< dnode_t > &nodes,
	const CUtlVector< unsigned short > &leafFirstBrush,
	const CUtlVector< unsigned short > &leafNumBrushes,
	const CUtlVector< unsigned short > &leafbrushes,
	const CUtlVector< dbrush_t > &brushes,
	const CUtlVector< dbrushside_t > &brushsides,
	const CUtlVector< dplane_t > &planes,
	const CUtlVector< texinfo_t > &texinfos,
	const CUtlVector< dtexdata_t > &texdatas,
	const CUtlVector< int > &stringTable,
	const CUtlVector< char > &stringData,
	CUtlVector< int > &texdataGroup,
	CUtlVector< WMBatch_t * > &hullBatches,
	CUtlMap< uint64, int, int > &hullLookup,
	int &nOutBrushes,
	int &nOutHullFaces )
{
	nOutBrushes = 0;
	nOutHullFaces = 0;

	if ( brushes.Count() == 0 || brushsides.Count() == 0 || leafbrushes.Count() == 0 || leafFirstBrush.Count() == 0 )
		return;

	// Walk each model once. Only worldspawn contributes permanent
	// opaque shadows. Keep window solids local to their owning brush
	// model so a moving or broken panel does not leave stale shelter.
	CUtlVector< int > owners, nodeOwner;
	owners.SetCount( brushes.Count() );
	nodeOwner.SetCount( nodes.Count() );
	memset( owners.Base(), 0xff, owners.Count() * sizeof( int ) );
	if ( nodeOwner.Count() )
		memset( nodeOwner.Base(), 0xff, nodeOwner.Count() * sizeof( int ) );
	CUtlVector< int > nodeStack;
	for ( int m = 0; m < models.Count(); ++m )
	{
		nodeStack.AddToTail( models[m].headnode );
		while ( nodeStack.Count() > 0 )
		{
			const int index = nodeStack.Tail();
			nodeStack.Remove( nodeStack.Count() - 1 );
			if ( index < 0 )
			{
				const int leaf = ~index;
				if ( leaf >= leafFirstBrush.Count() || leaf >= leafNumBrushes.Count() )
					continue;
				const int first = leafFirstBrush[leaf];
				const int end = Min( first + (int)leafNumBrushes[leaf], leafbrushes.Count() );
				for ( int k = first; k < end; ++k )
				{
					const int brush = leafbrushes[k];
					if ( brush < owners.Count() && owners[brush] < 0 )
						owners[brush] = m;
				}
			}
			else if ( index < nodes.Count() && nodeOwner[index] < 0 )
			{
				nodeOwner[index] = m;
				nodeStack.AddToTail( nodes[index].children[0] );
				nodeStack.AddToTail( nodes[index].children[1] );
			}
		}
	}

	// Reusable clipping buffers (double precision prevents sliver/gap precision errors at large map coords)
	WMVec3d_t polyA[ 64 ];
	WMVec3d_t polyB[ 64 ];
	CUtlVector< int > geomSides;

	for ( int iBrush = 0; iBrush < brushes.Count(); iBrush++ )
	{
		if ( owners[iBrush] < 0 )
			continue;

		const dbrush_t &br = brushes[ iBrush ];
		if ( br.numsides < 4 || br.firstside < 0 || br.firstside + br.numsides > brushsides.Count() )
			continue;

		// Glass shelters water but transmits skylight. Grates, trigger
		// volumes, player clips and water surfaces remain permeable.
		const bool glass = ( br.contents & CONTENTS_WINDOW ) != 0 &&
			!( br.contents & ( CONTENTS_GRATE | CONTENTS_WATER | CONTENTS_SLIME | CONTENTS_PLAYERCLIP ) );
		if ( !glass && ( owners[iBrush] != 0 || !( br.contents & ( CONTENTS_SOLID | CONTENTS_OPAQUE ) ) ||
			( br.contents & ( CONTENTS_WINDOW | CONTENTS_GRATE | CONTENTS_TRANSLUCENT ) ) ) )
			continue;

		geomSides.RemoveAll();
		bool bHasOpaqueVisibleSide = false;
		bool bIsBlockLight = false;
		bool bHasAlphaOrTransSide = false;

		for ( int s = 0; s < br.numsides; s++ )
		{
			const dbrushside_t &bs = brushsides[ br.firstside + s ];
			if ( bs.bevel != 0 || bs.planenum >= planes.Count() )
				continue;
			geomSides.AddToTail( br.firstside + s );
			if ( glass )
				continue;

			if ( bs.texinfo < 0 || bs.texinfo >= texinfos.Count() )
				continue;

			const texinfo_t &ti = texinfos[ bs.texinfo ];
			const char *pszMatName = NULL;
			if ( ti.texdata >= 0 && ti.texdata < texdatas.Count() )
			{
				const dtexdata_t &td = texdatas[ ti.texdata ];
				if ( td.nameStringTableID >= 0 && td.nameStringTableID < stringTable.Count() )
				{
					const int iOffset = stringTable[ td.nameStringTableID ];
					if ( iOffset >= 0 && iOffset < stringData.Count() )
						pszMatName = &stringData[ iOffset ];
				}
			}

			if ( pszMatName && V_stristr( pszMatName, "toolsblocklight" ) != NULL )
			{
				bIsBlockLight = true;
				continue;
			}

			if ( ( ti.flags & ( SURF_WARP | SURF_TRANS ) ) != 0 )
			{
				bHasAlphaOrTransSide = true;
				continue;
			}

			if ( ( ti.flags & ( SURF_SKY | SURF_SKY2D | SURF_NODRAW | SURF_HINT | SURF_SKIP | SURF_TRIGGER ) ) != 0 )
				continue;

			if ( ti.texdata >= 0 && ti.texdata < texdatas.Count() )
			{
				int &iTexGroup = texdataGroup[ ti.texdata ];
				if ( iTexGroup == -2 )
				{
					iTexGroup = -3;
					if ( pszMatName )
						iTexGroup = ClassifyMaterial( pszMatName );
				}
				if ( iTexGroup == -1 || iTexGroup >= GROUP_FIRST_MATERIAL )
					bHasAlphaOrTransSide = true;
				else
					bHasOpaqueVisibleSide = true;
			}
		}

		if ( geomSides.Count() < 4 || ( !glass && ( bHasAlphaOrTransSide || ( !bHasOpaqueVisibleSide && !bIsBlockLight ) ) ) )
			continue;

		bool bEmittedBrush = false;
		const int nGeom = geomSides.Count();

		for ( int i = 0; i < nGeom; i++ )
		{
			const dbrushside_t &sideI = brushsides[ geomSides[ i ] ];
			// Never emit SURF_SKY/SURF_SKY2D sides; KEEP all SURF_NODRAW backsides, end-caps & TOOLSBLOCKLIGHT!
			if ( sideI.texinfo >= 0 && sideI.texinfo < texinfos.Count() )
			{
				if ( ( texinfos[ sideI.texinfo ].flags & ( SURF_SKY | SURF_SKY2D ) ) != 0 )
					continue;
			}

			const dplane_t &plI = planes[ sideI.planenum ];
			const double nx = plI.normal.x, ny = plI.normal.y, nz = plI.normal.z;
			const double nLen = sqrt( nx * nx + ny * ny + nz * nz );
			if ( nLen < 1e-6 )
				continue;
			const double invLen = 1.0 / nLen;
			const double Nx = nx * invLen, Ny = ny * invLen, Nz = nz * invLen;
			const double DistI = plI.dist * invLen;

			// Orthonormal basis (U, V) on plane I
			double rx = 0.0, ry = 0.0, rz = 1.0;
			if ( fabs( Nz ) > 0.9 )
			{
				rx = 1.0; ry = 0.0; rz = 0.0;
			}
			double ux = ry * Nz - rz * Ny;
			double uy = rz * Nx - rx * Nz;
			double uz = rx * Ny - ry * Nx;
			const double uLen = sqrt( ux * ux + uy * uy + uz * uz );
			if ( uLen < 1e-6 )
				continue;
			ux /= uLen; uy /= uLen; uz /= uLen;

			const double vx = Ny * uz - Nz * uy;
			const double vy = Nz * ux - Nx * uz;
			const double vz = Nx * uy - Ny * ux;

			const double ox = Nx * DistI, oy = Ny * DistI, oz = Nz * DistI;
			const double kMaxCoord = 65536.0;
			polyA[0] = { ox - ux * kMaxCoord - vx * kMaxCoord, oy - uy * kMaxCoord - vy * kMaxCoord, oz - uz * kMaxCoord - vz * kMaxCoord };
			polyA[1] = { ox + ux * kMaxCoord - vx * kMaxCoord, oy + uy * kMaxCoord - vy * kMaxCoord, oz + uz * kMaxCoord - vz * kMaxCoord };
			polyA[2] = { ox + ux * kMaxCoord + vx * kMaxCoord, oy + uy * kMaxCoord + vy * kMaxCoord, oz + uz * kMaxCoord + vz * kMaxCoord };
			polyA[3] = { ox - ux * kMaxCoord + vx * kMaxCoord, oy - uy * kMaxCoord + vy * kMaxCoord, oz - uz * kMaxCoord + vz * kMaxCoord };

			WMVec3d_t *pIn = polyA;
			WMVec3d_t *pOut = polyB;
			int nVerts = 4;

			// Sutherland-Hodgman clip against every other side plane of the convex brush
			const double kEps = 0.01;
			for ( int j = 0; j < nGeom && nVerts >= 3; j++ )
			{
				if ( j == i )
					continue;
				const dplane_t &plJ = planes[ brushsides[ geomSides[ j ] ].planenum ];
				const double jx = plJ.normal.x, jy = plJ.normal.y, jz = plJ.normal.z, jd = plJ.dist;

				int nOut = 0;
				WMVec3d_t prev = pIn[ nVerts - 1 ];
				double dPrev = prev.x * jx + prev.y * jy + prev.z * jz - jd;
				bool bPrevIn = ( dPrev <= kEps );

				for ( int k = 0; k < nVerts; k++ )
				{
					const WMVec3d_t cur = pIn[ k ];
					const double dCur = cur.x * jx + cur.y * jy + cur.z * jz - jd;
					const bool bCurIn = ( dCur <= kEps );

					if ( bCurIn )
					{
						if ( !bPrevIn && nOut < 64 )
						{
							const double denom = dPrev - dCur;
							const double t = ( fabs( denom ) > 1e-9 ) ? clamp( dPrev / denom, 0.0, 1.0 ) : 0.0;
							pOut[ nOut++ ] = {
								prev.x + ( cur.x - prev.x ) * t,
								prev.y + ( cur.y - prev.y ) * t,
								prev.z + ( cur.z - prev.z ) * t
							};
						}
						if ( nOut < 64 )
							pOut[ nOut++ ] = cur;
					}
					else if ( bPrevIn && nOut < 64 )
					{
						const double denom = dPrev - dCur;
						const double t = ( fabs( denom ) > 1e-9 ) ? clamp( dPrev / denom, 0.0, 1.0 ) : 0.0;
						pOut[ nOut++ ] = {
							prev.x + ( cur.x - prev.x ) * t,
							prev.y + ( cur.y - prev.y ) * t,
							prev.z + ( cur.z - prev.z ) * t
						};
					}

					prev = cur;
					dPrev = dCur;
					bPrevIn = bCurIn;
				}

				WMVec3d_t *pTmp = pIn;
				pIn = pOut;
				pOut = pTmp;
				nVerts = nOut;
			}

			if ( nVerts < 3 )
				continue;

			// Deduplicate tiny sliver vertices and check non-degenerate area
			WMVertex_t verts[ 64 ];
			int nClean = 0;
			Vector vecCenter( 0.0f, 0.0f, 0.0f );
			const Vector vecN( (float)Nx, (float)Ny, (float)Nz );
			const Vector vecS( (float)ux, (float)uy, (float)uz );
			const Vector vecT( (float)vx, (float)vy, (float)vz );

			for ( int k = 0; k < nVerts; k++ )
			{
				const Vector pos( (float)pIn[k].x, (float)pIn[k].y, (float)pIn[k].z );
				if ( nClean > 0 && pos.DistToSqr( verts[ nClean - 1 ].vecPos ) < 0.01f )
					continue;
				WMVertex_t &v = verts[ nClean++ ];
				v.vecPos = pos;
				v.vecNormal = vecN;
				v.vecUV.Init( 0.0f, 0.0f );
				v.vecS = vecS;
				v.vecT = vecT;
				vecCenter += pos;
			}
			if ( nClean >= 3 && verts[0].vecPos.DistToSqr( verts[ nClean - 1 ].vecPos ) < 0.01f )
			{
				vecCenter -= verts[ nClean - 1 ].vecPos;
				nClean--;
			}
			if ( nClean < 3 )
				continue;

			vecCenter /= (float)nClean;
			Vector vecCross( 0.0f, 0.0f, 0.0f );
			for ( int k = 1; k < nClean - 1; k++ )
				vecCross += CrossProduct( verts[k].vecPos - verts[0].vecPos, verts[k + 1].vecPos - verts[0].vecPos );
			if ( vecCross.LengthSqr() < 0.04f )
				continue;

			if ( glass )
			{
				// Rotation may make a local side face upward later.
				if ( owners[iBrush] != 0 || vecN.z > 0.001f )
					for ( int k = 1; k < nClean - 1; ++k )
						WeatherRender_AddGlassShelter( owners[iBrush], verts[0].vecPos,
							verts[k].vecPos, verts[k + 1].vecPos );
				continue;
			}
			WMBatch_t *pBatch = GetBatch( hullBatches, hullLookup, GROUP_OPAQUE, vecCenter, nClean );
			const int iBase = pBatch->verts.Count();
			pBatch->verts.AddMultipleToTail( nClean, verts );
			for ( int k = 1; k < nClean - 1; k++ )
			{
				pBatch->indices.AddToTail( (unsigned short)iBase );
				pBatch->indices.AddToTail( (unsigned short)( iBase + k ) );
				pBatch->indices.AddToTail( (unsigned short)( iBase + k + 1 ) );
			}
			nOutHullFaces++;
			bEmittedBrush = true;
		}

		if ( bEmittedBrush )
			nOutBrushes++;
	}
}

static bool BuildWorldMeshes()
{
	// (engine->GetLevelName() cuts the name of a long map short)
	const char *pszLevel = UTIL_GetLevelFileName();
	if ( !pszLevel || !pszLevel[0] )
		return false;

	if ( !GetCasterMaterial() )
	{
		Warning( "[worldmesh] no depth material: the engine draws the world into the shadow maps\n" );
		return false;
	}

	RPM_CRUMB( "worldmesh: build %s", pszLevel );
	const double flStart = Plat_FloatTime();

	const FileHandle_t hFile = filesystem->Open( pszLevel, "rb", "GAME" );
	if ( !hFile )
	{
		Warning( "[worldmesh] can't open %s: the engine draws the world into the shadow maps\n", pszLevel );
		return false;
	}

	dheader_t header;
	bool bOk = filesystem->Read( &header, sizeof( header ), hFile ) == sizeof( header )
		&& header.ident == IDBSPHEADER && header.version >= MINBSPVERSION && header.version <= 21;

	CUtlVector< dmodel_t > models;
	CUtlVector< dface_t > faces;
	CUtlVector< int > surfedges;
	CUtlVector< dedge_t > edges;
	CUtlVector< dvertex_t > vertexes;
	CUtlVector< dplane_t > planes;
	CUtlVector< texinfo_t > texinfos;
	CUtlVector< dtexdata_t > texdatas;
	CUtlVector< int > stringTable;
	CUtlVector< char > stringData;
	CUtlVector< ddispinfo_t > dispinfos;
	CUtlVector< CDispVert > dispverts;
	CUtlVector< dnode_t > nodes;
	CUtlVector< unsigned short > leafFirstBrush;
	CUtlVector< unsigned short > leafNumBrushes;
	CUtlVector< unsigned short > leafbrushes;
	CUtlVector< dbrush_t > brushes;
	CUtlVector< dbrushside_t > brushsides;

	if ( bOk )
	{
		bOk = ReadLump( hFile, header, LUMP_MODELS, models )
			&& ReadLump( hFile, header, LUMP_FACES, faces )
			&& ReadLump( hFile, header, LUMP_SURFEDGES, surfedges )
			&& ReadLump( hFile, header, LUMP_EDGES, edges )
			&& ReadLump( hFile, header, LUMP_VERTEXES, vertexes )
			&& ReadLump( hFile, header, LUMP_PLANES, planes )
			&& ReadLump( hFile, header, LUMP_TEXINFO, texinfos )
			&& ReadLump( hFile, header, LUMP_TEXDATA, texdatas )
			&& ReadLump( hFile, header, LUMP_TEXDATA_STRING_TABLE, stringTable )
			&& ReadLump( hFile, header, LUMP_TEXDATA_STRING_DATA, stringData )
			&& ReadLump( hFile, header, LUMP_DISPINFO, dispinfos )
			&& ReadLump( hFile, header, LUMP_DISP_VERTS, dispverts );
		// (a map compiled for HDR only: the geometry of the two face lumps is the same)
		if ( bOk && faces.Count() == 0 )
			bOk = ReadLump( hFile, header, LUMP_FACES_HDR, faces );

		// Optional watertight solid brush shadow hull lumps (dmodels[0] convex brushes incl. SURF_NODRAW & TOOLSBLOCKLIGHT)
		if ( bOk )
		{
			bool bBrushLumpsOk = ReadLump( hFile, header, LUMP_NODES, nodes )
				&& ReadLump( hFile, header, LUMP_LEAFBRUSHES, leafbrushes )
				&& ReadLump( hFile, header, LUMP_BRUSHES, brushes )
				&& ReadLump( hFile, header, LUMP_BRUSHSIDES, brushsides );
			if ( bBrushLumpsOk )
			{
				if ( header.lumps[ LUMP_LEAFS ].version == 0 )
				{
					CUtlVector< dleaf_version_0_t > leafs0;
					if ( ReadLump( hFile, header, LUMP_LEAFS, leafs0 ) )
					{
						leafFirstBrush.SetCount( leafs0.Count() );
						leafNumBrushes.SetCount( leafs0.Count() );
						for ( int i = 0; i < leafs0.Count(); i++ )
						{
							leafFirstBrush[i] = leafs0[i].firstleafbrush;
							leafNumBrushes[i] = leafs0[i].numleafbrushes;
						}
					}
				}
				else
				{
					CUtlVector< dleaf_t > leafs1;
					if ( ReadLump( hFile, header, LUMP_LEAFS, leafs1 ) )
					{
						leafFirstBrush.SetCount( leafs1.Count() );
						leafNumBrushes.SetCount( leafs1.Count() );
						for ( int i = 0; i < leafs1.Count(); i++ )
						{
							leafFirstBrush[i] = leafs1[i].firstleafbrush;
							leafNumBrushes[i] = leafs1[i].numleafbrushes;
						}
					}
				}
			}
		}
	}
	filesystem->Close( hFile );
	const double flRead = Plat_FloatTime();

	if ( !bOk || models.Count() < 1 || faces.Count() == 0 )
	{
		Warning( "[worldmesh] can't read the faces of %s: the engine draws the world into the shadow maps\n", pszLevel );
		return false;
	}
	if ( stringData.Count() > 0 )
		stringData[ stringData.Count() - 1 ] = 0;

	s_GroupMaterials.AddToTail( s_pCasterMaterial );

	// what each texture of the map is: -2 = not looked at yet
	CUtlVector< int > texdataGroup;
	texdataGroup.SetCount( texdatas.Count() );
	for ( int i = 0; i < texdataGroup.Count(); i++ )
		texdataGroup[i] = -2;

	CUtlVector< WMBatch_t * > batches;
	CUtlMap< uint64, int, int > lookup( DefLessFunc( uint64 ) );
	CUtlVector< WMVertex_t > poly;
	int nFaces = 0, nDisps = 0, nSkipped = 0, nBadDisps = 0;

	// the occluders: which face each edge of the map belongs to, per wall (plane and side) - an
	// edge two faces of one wall share is no silhouette
	s_Occluders.RemoveAll();
	s_PanoramaBase.RemoveAll();
	++s_OccluderVersion;
	CUtlVector< int > occluderEdges;		// the map edges of each occluder's sides, in order
	CUtlVector< int > occluderEdgeStart;	// per occluder: where its edges start in occluderEdges
	CUtlVector< int > occluderEdgeSides;	// per side of each occluder (in order): how many edges it is made of
	CUtlVector< int > occluderPlane;		// per occluder: plane * 2 + side
	// ( plane, side, edge ) -> faces using it. Int indices: the default unsigned short ones hold
	// 65535 entries, and a big map has more edges ("CUtlRBTree overflow!" - the game closed while
	// loading rpm_trainstation_testoptimization with 89 000 edges)
	CUtlMap< uint64, int, int > edgeUse( DefLessFunc( uint64 ) );

	// A translucent mountain panorama may belong to a brush entity.
	// Its vertices and texture planes are in model space. Apply the
	// brush transform only after checking the original material UV.
	auto AddPanoramaEdge = [&]( const dface_t &face, const texinfo_t &ti, const matrix3x4_t *toWorld )
	{
		if ( ti.texdata >= 0 && ti.texdata < texdatas.Count() && ( ti.flags & SURF_TRANS ) && s_PanoramaBase.Count() < 256 )
		{
			const dtexdata_t &t = texdatas[ti.texdata];
			const int name = t.nameStringTableID;
			const int off = name >= 0 && name < stringTable.Count() ? stringTable[name] : -1;
			if ( off >= 0 && off < stringData.Count() && t.height > 0 &&
				V_stristr( &stringData[off], "nature/mountainrange_far_" ) )
			{
				const float *v = ti.textureVecsTexelsPerWorldUnits[1];
				for ( int k = 0; k < face.numedges && s_PanoramaBase.Count() < 256; ++k )
				{
					const int se = surfedges[face.firstedge+k];
					if ( se <= -edges.Count() || se >= edges.Count() )
						continue;
					const int idx = edges[abs( se )].v[se >= 0 ? 0 : 1];
					if ( idx >= vertexes.Count() )
						continue;
					const Vector &p = vertexes[idx].point;
					const float uv = ( v[0] * p.x + v[1] * p.y + v[2] * p.z + v[3] ) / t.height;
					if ( fabsf( uv - floorf( uv + 0.5f ) ) < 0.012f )
					{
						Vector worldPos;
						if ( toWorld )
							VectorTransform( p, *toWorld, worldPos );
						else
							worldPos = p;
						s_PanoramaBase.AddToTail( worldPos );
					}
				}
			}
		}
	};

	// Work only on models with these surfaces. Usually the strips are
	// part of worldspawn. Episode Two also ships a translated func_brush.
	CUtlVector<int> backdropModels;
	for ( int m = 1; m < models.Count(); ++m )
	{
		const dmodel_t &model = models[m];
		if ( model.firstface < 0 || model.numfaces <= 0 || model.firstface > faces.Count() - model.numfaces )
			continue;
		for ( int i = 0; i < model.numfaces; ++i )
		{
			const int idx = faces[model.firstface+i].texinfo;
			if ( idx < 0 || idx >= texinfos.Count() )
				continue;
			const texinfo_t &ti = texinfos[idx];
			if ( !( ti.flags & SURF_TRANS ) || ti.texdata < 0 || ti.texdata >= texdatas.Count() )
				continue;
			const int name = texdatas[ti.texdata].nameStringTableID;
			const int off = name >= 0 && name < stringTable.Count() ? stringTable[name] : -1;
			if ( off >= 0 && off < stringData.Count() && V_stristr( &stringData[off], "nature/mountainrange_far_" ) )
			{
				backdropModels.AddToTail( m );
				break;
			}
		}
	}
	if ( backdropModels.Count() )
	{
		char token[MAPKEY_MAXLENGTH];
		for ( const char *p = engine->GetMapEntitiesString(); p; p = MapEntity_SkipToNextEntity( p, token ) )
		{
			p = MapEntity_ParseToken( p, token );
			if ( !p || token[0] != '{' )
				break;
			if ( !MapEntity_ExtractValue( p, "model", token ) || token[0] != '*' )
				continue;
			const int m = V_atoi( token + 1 );
			if ( backdropModels.Find( m ) < 0 )
				continue;
			Vector origin( 0, 0, 0 );
			QAngle angles( 0, 0, 0 );
			if ( MapEntity_ExtractValue( p, "origin", token ) ) UTIL_StringToVector( origin.Base(), token );
			if ( MapEntity_ExtractValue( p, "angles", token ) ) UTIL_StringToVector( angles.Base(), token );
			matrix3x4_t tx;
			AngleMatrix( angles, origin, tx );
			const dmodel_t &model = models[m];
			for ( int i = 0; i < model.numfaces; ++i )
			{
				const dface_t &f = faces[model.firstface+i];
				if ( f.texinfo < 0 || f.texinfo >= texinfos.Count() || f.numedges < 3 ||
					f.firstedge < 0 || f.firstedge > surfedges.Count() - f.numedges )
					continue;
				AddPanoramaEdge( f, texinfos[f.texinfo], &tx );
			}
		}
	}

	const dmodel_t &world = models[0];
	const int iLastFace = Min( world.firstface + world.numfaces, faces.Count() );
	for ( int iFace = Max( world.firstface, 0 ); iFace < iLastFace; iFace++ )
	{
		const dface_t &face = faces[ iFace ];
		if ( face.numedges < 3 || face.texinfo < 0 || face.texinfo >= texinfos.Count()
			|| face.firstedge < 0 || face.firstedge + face.numedges > surfedges.Count()
			|| face.planenum >= planes.Count() )
			continue;

		const texinfo_t &ti = texinfos[ face.texinfo ];

		if ( ti.flags & SURF_TRANS )
			AddPanoramaEdge( face, ti, NULL );
		if ( ( ti.flags & ( SURF_SKY | SURF_SKY2D | SURF_NODRAW | SURF_HINT | SURF_SKIP | SURF_TRIGGER | SURF_WARP | SURF_TRANS ) ) != 0
			|| ti.texdata < 0 || ti.texdata >= texdatas.Count() )
		{
			nSkipped++;
			continue;
		}

		const dtexdata_t &td = texdatas[ ti.texdata ];
		int &iTexGroup = texdataGroup[ ti.texdata ];
		if ( iTexGroup == -2 )
		{
			iTexGroup = -3;
			if ( td.nameStringTableID >= 0 && td.nameStringTableID < stringTable.Count() )
			{
				const int iOffset = stringTable[ td.nameStringTableID ];
				if ( iOffset >= 0 && iOffset < stringData.Count() )
					iTexGroup = ClassifyMaterial( &stringData[ iOffset ] );
			}
		}
		if ( iTexGroup == -1 )
		{
			nSkipped++;
			continue;
		}
		const bool bAllowOccluder = ( iTexGroup == 0 );
		const int iGroup = ( iTexGroup >= GROUP_FIRST_MATERIAL ) ? iTexGroup : GROUP_OPAQUE;

		// the corners of the face
		poly.RemoveAll();
		bool bBad = false;
		for ( int k = 0; k < face.numedges && !bBad; k++ )
		{
			const int iSurfEdge = surfedges[ face.firstedge + k ];
			const int iEdge = abs( iSurfEdge );
			if ( iEdge >= edges.Count() )
			{
				bBad = true;
				break;
			}
			const int iVertex = edges[ iEdge ].v[ iSurfEdge >= 0 ? 0 : 1 ];
			if ( iVertex >= vertexes.Count() )
			{
				bBad = true;
				break;
			}
			WMVertex_t &v = poly[ poly.AddToTail() ];
			v.vecPos = vertexes[ iVertex ].point;
		}
		if ( bBad )
			continue;

		WMFaceBasis_t basis;
		// (planenum is the face's own plane - vbsp writes it so; side only says it is turned away
		// from the plane of the node that holds the face. Flipped by side, half the walls of a
		// map faced away from the eye and were never occluders.)
		basis.vecNormal = planes[ face.planenum ].normal;
		basis.vecS.Init( ti.textureVecsTexelsPerWorldUnits[0][0], ti.textureVecsTexelsPerWorldUnits[0][1], ti.textureVecsTexelsPerWorldUnits[0][2] );
		basis.vecT.Init( ti.textureVecsTexelsPerWorldUnits[1][0], ti.textureVecsTexelsPerWorldUnits[1][1], ti.textureVecsTexelsPerWorldUnits[1][2] );
		basis.flOffsetS = ti.textureVecsTexelsPerWorldUnits[0][3];
		basis.flOffsetT = ti.textureVecsTexelsPerWorldUnits[1][3];
		basis.flInvWidth = 1.0f / (float)Max( td.width, 1 );
		basis.flInvHeight = 1.0f / (float)Max( td.height, 1 );
		basis.vecTangentS = basis.vecS;
		basis.vecTangentT = basis.vecT;
		VectorNormalize( basis.vecTangentS );
		VectorNormalize( basis.vecTangentT );

		if ( face.dispinfo >= 0 )
		{
			// A displacement: the face is its base quad, cut into ( 2^power + 1 )^2 points; each
			// moved along its own vector. The first corner is the one at the start position.
			if ( face.numedges != 4 || face.dispinfo >= dispinfos.Count() )
			{
				nBadDisps++;
				continue;
			}
			const ddispinfo_t &disp = dispinfos[ face.dispinfo ];
			const int nSide = ( 1 << disp.power ) + 1;
			if ( disp.power < 2 || disp.power > 4 || disp.m_iDispVertStart < 0
				|| disp.m_iDispVertStart + nSide * nSide > dispverts.Count() )
			{
				nBadDisps++;
				continue;
			}

			int iStart = 0;
			float flBest = FLT_MAX;
			for ( int k = 0; k < 4; k++ )
			{
				const float flDist = poly[k].vecPos.DistToSqr( disp.startPosition );
				if ( flDist < flBest )
				{
					flBest = flDist;
					iStart = k;
				}
			}
			Vector vecCorner[4];
			for ( int k = 0; k < 4; k++ )
				vecCorner[k] = poly[ ( k + iStart ) & 3 ].vecPos;

			const Vector vecCenter = ( vecCorner[0] + vecCorner[1] + vecCorner[2] + vecCorner[3] ) * 0.25f;
			WMBatch_t *pBatch = GetBatch( batches, lookup, iGroup, vecCenter, nSide * nSide );
			const int iBase = pBatch->verts.Count();

			const float flInv = 1.0f / (float)( nSide - 1 );
			for ( int i = 0; i < nSide; i++ )
			{
				const Vector vecEnd0 = vecCorner[0] + ( vecCorner[1] - vecCorner[0] ) * ( i * flInv );
				const Vector vecEnd1 = vecCorner[3] + ( vecCorner[2] - vecCorner[3] ) * ( i * flInv );
				for ( int j = 0; j < nSide; j++ )
				{
					const Vector vecFlat = vecEnd0 + ( vecEnd1 - vecEnd0 ) * ( j * flInv );
					const CDispVert &dv = dispverts[ disp.m_iDispVertStart + i * nSide + j ];
					WMVertex_t &v = pBatch->verts[ pBatch->verts.AddToTail() ];
					v.vecPos = vecFlat + dv.m_vVector * dv.m_flDist;
					basis.Set( v, vecFlat );
				}
			}
			// two triangles per cell, the diagonal turning from cell to cell (as the engine cuts them)
			for ( int i = 0; i < nSide - 1; i++ )
			{
				for ( int j = 0; j < nSide - 1; j++ )
				{
					const int ndx = i * nSide + j;
					const unsigned short a = (unsigned short)( iBase + ndx );
					const unsigned short b = (unsigned short)( iBase + ndx + nSide );
					const unsigned short c = (unsigned short)( iBase + ndx + nSide + 1 );
					const unsigned short d = (unsigned short)( iBase + ndx + 1 );
					if ( ndx & 1 )
					{
						pBatch->indices.AddToTail( a ); pBatch->indices.AddToTail( b ); pBatch->indices.AddToTail( d );
						pBatch->indices.AddToTail( d ); pBatch->indices.AddToTail( b ); pBatch->indices.AddToTail( c );
					}
					else
					{
						pBatch->indices.AddToTail( a ); pBatch->indices.AddToTail( b ); pBatch->indices.AddToTail( c );
						pBatch->indices.AddToTail( a ); pBatch->indices.AddToTail( c ); pBatch->indices.AddToTail( d );
					}
				}
			}

			// HL2RPM: the triangles of an opaque displacement are walls for the occlusion culling
			// too (the hills of an open map). Its edges inside the grid are seams; a triangle hides
			// only from its front - the side of the base face (it is drawn one-sided).
			if ( bAllowOccluder && iGroup == GROUP_OPAQUE )
			{
				#define DISP_POS( i, j ) pBatch->verts[ iBase + ( i ) * nSide + ( j ) ].vecPos
				Vector vecSum( 0, 0, 0 );
				for ( int i = 0; i < nSide - 1; i++ )
					for ( int j = 0; j < nSide - 1; j++ )
						vecSum += CrossProduct( DISP_POS( i + 1, j ) - DISP_POS( i, j ), DISP_POS( i, j + 1 ) - DISP_POS( i, j ) );
				const float flSign = ( DotProduct( vecSum, basis.vecNormal ) >= 0.0f ) ? 1.0f : -1.0f;
				for ( int i = 0; i < nSide - 1; i++ )
				{
					for ( int j = 0; j < nSide - 1; j++ )
					{
						const Vector &a = DISP_POS( i, j ), &b = DISP_POS( i + 1, j ), &c = DISP_POS( i + 1, j + 1 ), &d = DISP_POS( i, j + 1 );
						const bool bInAB = j > 0, bInBC = i + 1 < nSide - 1, bInCD = j + 1 < nSide - 1, bInDA = i > 0;
						const Vector *pTris[2][3];
						unsigned int nInner[2];
						if ( ( i * nSide + j ) & 1 )
						{
							pTris[0][0] = &a; pTris[0][1] = &b; pTris[0][2] = &d;	// a-b, b-d (the diagonal), d-a
							nInner[0] = ( bInAB ? 1u : 0u ) | 2u | ( bInDA ? 4u : 0u );
							pTris[1][0] = &d; pTris[1][1] = &b; pTris[1][2] = &c;	// d-b (the diagonal), b-c, c-d
							nInner[1] = 1u | ( bInBC ? 2u : 0u ) | ( bInCD ? 4u : 0u );
						}
						else
						{
							pTris[0][0] = &a; pTris[0][1] = &b; pTris[0][2] = &c;	// a-b, b-c, c-a (the diagonal)
							nInner[0] = ( bInAB ? 1u : 0u ) | ( bInBC ? 2u : 0u ) | 4u;
							pTris[1][0] = &a; pTris[1][1] = &c; pTris[1][2] = &d;	// a-c (the diagonal), c-d, d-a
							nInner[1] = 1u | ( bInCD ? 2u : 0u ) | ( bInDA ? 4u : 0u );
						}
						for ( int t = 0; t < 2; t++ )
						{
							const Vector &p0 = *pTris[t][0], &p1 = *pTris[t][1], &p2 = *pTris[t][2];
							Vector vecN = CrossProduct( p1 - p0, p2 - p0 );
							const float flTriArea = VectorNormalize( vecN ) * 0.5f;
							if ( flTriArea < WORLD_OCCLUDER_MIN_DISP_AREA )
								continue;
							WorldOccluder_t &occ = s_Occluders[ s_Occluders.AddToTail() ];
							occ.nVerts = 3;
							occ.vecVerts[0] = p0; occ.vecVerts[1] = p1; occ.vecVerts[2] = p2;
							VectorMin( p0, p1, occ.vecMins );
							VectorMin( occ.vecMins, p2, occ.vecMins );
							VectorMax( p0, p1, occ.vecMaxs );
							VectorMax( occ.vecMaxs, p2, occ.vecMaxs );
							occ.vecCenter = ( p0 + p1 + p2 ) / 3.0f;
							occ.vecNormal = vecN * flSign;
							occ.flArea = flTriArea;
							occ.nInnerEdges = nInner[t];
							// (no wall seams to look up: -1)
							occluderPlane.AddToTail( -1 );
							occluderEdgeStart.AddToTail( occluderEdges.Count() );
							for ( int k = 0; k < 3; k++ )
								occluderEdgeSides.AddToTail( 0 );
						}
					}
				}
				#undef DISP_POS
			}
			nDisps++;
			continue;
		}

		Vector vecCenter( 0, 0, 0 );
		for ( int k = 0; k < poly.Count(); k++ )
		{
			basis.Set( poly[k], poly[k].vecPos );
			vecCenter += poly[k].vecPos;
		}
		vecCenter /= (float)poly.Count();

		// a wall for the occlusion culling: verified precached opaque, flat, large
		if ( bAllowOccluder && iGroup == GROUP_OPAQUE )
		{
			Vector vecCross( 0, 0, 0 );
			for ( int k = 1; k < poly.Count() - 1; k++ )
				vecCross += CrossProduct( poly[k].vecPos - poly[0].vecPos, poly[k + 1].vecPos - poly[0].vecPos );
			const float flArea = vecCross.Length() * 0.5f;
			const int iPlaneSide = face.planenum * 2 + ( face.side ? 1 : 0 );

			// every edge of the face counts towards the seams of its wall
			for ( int k = 0; k < poly.Count(); k++ )
			{
				const uint64 key = ( (uint64)iPlaneSide << 32 ) | (uint64)(unsigned int)abs( surfedges[ face.firstedge + k ] );
				const int idx = edgeUse.Find( key );
				if ( idx == edgeUse.InvalidIndex() )
					edgeUse.Insert( key, 1 );
				else
					edgeUse[ idx ]++;
			}

			// The corners on a straight side go: vbsp puts one wherever another brush meets the
			// side (t-junctions), and a long wall had dozens - more than an occluder holds. A
			// corner is dropped only where that does not make the wall larger than it is (a
			// convex one, or one off the side by less than a hair). A side made of several edges
			// is a seam only if all of them are.
			int nCorners = poly.Count();
			int iCorner[ 64 ];
			int nSideEdges[ 64 ];		// the edges from corner k to the next one kept
			bool bOccluder = nCorners <= 64 && flArea >= WORLD_OCCLUDER_MIN_AREA;
			if ( bOccluder )
			{
				for ( int k = 0; k < nCorners; k++ )
				{
					iCorner[k] = k;
					nSideEdges[k] = 1;
				}
				const Vector vecTurn = vecCross;	// (the winding's own normal: its turns are convex this way)
				bool bDropped = true;
				while ( bDropped && nCorners > 3 )
				{
					bDropped = false;
					for ( int k = 0; k < nCorners && nCorners > 3; k++ )
					{
						const Vector &a = poly[ iCorner[ ( k + nCorners - 1 ) % nCorners ] ].vecPos;
						const Vector &b = poly[ iCorner[k] ].vecPos;
						const Vector &c = poly[ iCorner[ ( k + 1 ) % nCorners ] ].vecPos;
						const Vector vecAC = c - a;
						const float flLen = vecAC.Length();
						if ( flLen < 0.01f )
							continue;
						const Vector vecTurnB = CrossProduct( b - a, c - b );
						const float flOff = vecTurnB.Length() / flLen;	// how far b is from the line a-c
						const bool bConvex = DotProduct( vecTurnB, vecTurn ) >= 0.0f;
						if ( !( ( bConvex && flOff <= 0.3f ) || flOff <= 0.02f ) || DotProduct( b - a, c - b ) <= 0.0f )
							continue;
						// the side before b takes over b's
						const int iPrev = ( k + nCorners - 1 ) % nCorners;
						nSideEdges[ iPrev ] += nSideEdges[k];
						for ( int m = k; m < nCorners - 1; m++ )
						{
							iCorner[m] = iCorner[ m + 1 ];
							nSideEdges[m] = nSideEdges[ m + 1 ];
						}
						nCorners--;
						k--;
						bDropped = true;
					}
				}
				bOccluder = nCorners <= WORLD_OCCLUDER_MAX_VERTS;
			}
			if ( bOccluder )
			{
				WorldOccluder_t &occ = s_Occluders[ s_Occluders.AddToTail() ];
				occ.nVerts = nCorners;
				occ.vecMins.Init( FLT_MAX, FLT_MAX, FLT_MAX );
				occ.vecMaxs.Init( -FLT_MAX, -FLT_MAX, -FLT_MAX );
				occ.vecCenter = vecCenter;
				occ.vecNormal = basis.vecNormal;
				occ.flArea = flArea;
				occ.nInnerEdges = 0;
				occluderPlane.AddToTail( iPlaneSide );
				occluderEdgeStart.AddToTail( occluderEdges.Count() );
				for ( int k = 0; k < nCorners; k++ )
				{
					occ.vecVerts[k] = poly[ iCorner[k] ].vecPos;
					VectorMin( occ.vecMins, occ.vecVerts[k], occ.vecMins );
					VectorMax( occ.vecMaxs, occ.vecVerts[k], occ.vecMaxs );
					occluderEdgeSides.AddToTail( nSideEdges[k] );
					for ( int m = 0; m < nSideEdges[k]; m++ )
						occluderEdges.AddToTail( abs( surfedges[ face.firstedge + ( iCorner[k] + m ) % poly.Count() ] ) );
				}
			}
		}

		WMBatch_t *pBatch = GetBatch( batches, lookup, iGroup, vecCenter, poly.Count() );
		const int iBase = pBatch->verts.Count();
		pBatch->verts.AddMultipleToTail( poly.Count(), poly.Base() );
		for ( int k = 1; k < poly.Count() - 1; k++ )
		{
			pBatch->indices.AddToTail( (unsigned short)iBase );
			pBatch->indices.AddToTail( (unsigned short)( iBase + k ) );
			pBatch->indices.AddToTail( (unsigned short)( iBase + k + 1 ) );
		}
		nFaces++;
	}

	for ( int i = 0, iSide = 0; i < s_Occluders.Count(); i++ )
	{
		WorldOccluder_t &occ = s_Occluders[i];
		if ( occluderPlane[i] < 0 )
		{
			// (a triangle of a displacement: its seams are known already)
			iSide += occ.nVerts;
			continue;
		}
		int iEdge = occluderEdgeStart[i];
		for ( int k = 0; k < occ.nVerts; k++, iSide++ )
		{
			bool bInner = true;
			for ( int m = 0; m < occluderEdgeSides[ iSide ]; m++, iEdge++ )
			{
				const uint64 key = ( (uint64)occluderPlane[i] << 32 ) | (uint64)(unsigned int)occluderEdges[ iEdge ];
				const int idx = edgeUse.Find( key );
				if ( idx == edgeUse.InvalidIndex() || edgeUse[ idx ] <= 1 )
					bInner = false;
			}
			if ( bInner )
				occ.nInnerEdges |= ( 1u << k );
		}
	}

	const double flFaces = Plat_FloatTime();

	// Build watertight solid brush shadow hulls (closing SURF_NODRAW backsides, touching end-caps & TOOLSBLOCKLIGHT)
	CUtlVector< WMBatch_t * > hullBatches;
	CUtlMap< uint64, int, int > hullLookup( DefLessFunc( uint64 ) );
	int nHullBrushes = 0, nHullFaces = 0;
	BuildWatertightBrushShadowHulls(
		models, nodes, leafFirstBrush, leafNumBrushes, leafbrushes,
		brushes, brushsides, planes, texinfos, texdatas, stringTable, stringData,
		texdataGroup, hullBatches, hullLookup, nHullBrushes, nHullFaces );

	// the meshes (with the queued material system the render thread may be at work: wait for it)
	int nVerts = 0, nTris = 0;
	int nHullTris = 0;
	{
		const MaterialLock_t hLock = materials->Lock();
		CMatRenderContextPtr pRenderContext( materials );
		for ( int i = 0; i < batches.Count(); i++ )
		{
			const WMBatch_t &batch = *batches[i];
			if ( batch.verts.Count() < 3 || batch.indices.Count() < 3 )
				continue;

			WMMesh_t mesh;
			mesh.pMaterial = s_GroupMaterials[ batch.iGroup ];
			mesh.iGroup = batch.iGroup;
			// Our material: what the shadow pass of a brush material reads. An alpha tested
			// material is drawn as itself and has to find all it asks for in its mesh. (A material
			// has no format before it is loaded, and a mesh of the format "nothing" can't be
			// locked: Error() and out.)
			mesh.fmt = ( batch.iGroup < GROUP_FIRST_MATERIAL ) ? WORLDMESH_CASTER_FORMAT
				: ( mesh.pMaterial->GetVertexFormat() & ~VERTEX_FORMAT_COMPRESSED );
			if ( !( mesh.fmt & VERTEX_POSITION ) )
				continue;
			mesh.pMesh = CreateMesh( pRenderContext, mesh.pMaterial, mesh.fmt, batch );
			if ( !mesh.pMesh )
				continue;
			ClearBounds( mesh.vecMins, mesh.vecMaxs );
			for ( int k = 0; k < batch.verts.Count(); k++ )
				AddPointToBounds( batch.verts[k].vecPos, mesh.vecMins, mesh.vecMaxs );
			mesh.nTris = batch.indices.Count() / 3;
			nVerts += batch.verts.Count();
			nTris += mesh.nTris;

			s_Meshes.AddToTail( mesh );
		}
		for ( int i = 0; i < hullBatches.Count(); i++ )
		{
			const WMBatch_t &batch = *hullBatches[i];
			if ( batch.verts.Count() < 3 || batch.indices.Count() < 3 )
				continue;

			WMMesh_t mesh;
			mesh.pMaterial = s_pCasterMaterial;
			mesh.iGroup = GROUP_OPAQUE;
			mesh.fmt = WORLDMESH_CASTER_FORMAT;
			mesh.pMesh = CreateMesh( pRenderContext, mesh.pMaterial, mesh.fmt, batch );
			if ( !mesh.pMesh )
				continue;
			ClearBounds( mesh.vecMins, mesh.vecMaxs );
			for ( int k = 0; k < batch.verts.Count(); k++ )
				AddPointToBounds( batch.verts[k].vecPos, mesh.vecMins, mesh.vecMaxs );
			mesh.nTris = batch.indices.Count() / 3;
			nHullTris += mesh.nTris;

			s_ShadowHullMeshes.AddToTail( mesh );
		}
		pRenderContext.SafeRelease();
		materials->Unlock( hLock );
	}
	batches.PurgeAndDeleteElements();
	hullBatches.PurgeAndDeleteElements();
	// by material: the opaque ones (the depth material) first - one Bind for all of them
	s_Meshes.Sort( CompareMeshes );

	if ( s_Meshes.Count() == 0 )
	{
		Warning( "[worldmesh] %s: no faces made it into a mesh: the engine draws the world into the shadow maps\n", pszLevel );
		DestroyWorldMeshes();
		return false;
	}

	const double flEnd = Plat_FloatTime();
	Msg( "[worldmesh] %s: %d faces + %d displacements (%d skipped%s) -> %d meshes, %d vertices, %d triangles, %d alpha tested materials, %d occluders; hulls: %d brushes / %d sides -> %d meshes (%d tris); %.0f ms (file %.0f, faces %.0f, meshes %.0f)\n",
		pszLevel, nFaces, nDisps, nSkipped, nBadDisps ? ", some displacements unreadable" : "",
		s_Meshes.Count(), nVerts, nTris, s_GroupMaterials.Count() - GROUP_FIRST_MATERIAL, s_Occluders.Count(),
		nHullBrushes, nHullFaces, s_ShadowHullMeshes.Count(), nHullTris,
		( flEnd - flStart ) * 1000.0,
		( flRead - flStart ) * 1000.0, ( flFaces - flRead ) * 1000.0, ( flEnd - flFaces ) * 1000.0 );
	return true;
}

bool DeferredWorldMesh_DrawShadowCasters( const CDeferredShadowReceivers *pReceivers, bool bOrtho )
{
	// (built ahead of the frame's views - CDeferredWorldMeshSystem::PreRender)
	if ( !s_bReady )
		return false;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();
	pRenderContext->LoadIdentity();

	IMaterial *pBound = NULL;
	int nMeshes = 0, nTris = 0;
	const bool bCull = r_deferred_shadow_worldmesh_cull.GetBool();
	// A light-space depth test against only the visible BSP faces is
	// effectively testing against the *inside* of a roof. PCF and bias
	// expose the wall/roof join. Include closed solids in the same draw
	// list, under the same receiver/frustum culling and opaque material.
	// Local lights still use the original face list.
	const int nHulls = ( bOrtho && r_deferred_shadow_solids.GetBool() ) ? s_ShadowHullMeshes.Count() : 0;
	for ( int i = 0; i < nHulls + s_Meshes.Count(); ++i )
	{
		const WMMesh_t &mesh = i < nHulls ? s_ShadowHullMeshes[i] : s_Meshes[i - nHulls];

		if ( bCull && engine->CullBox( mesh.vecMins, mesh.vecMaxs ) )
			continue;
		if ( pReceivers && pReceivers->Cull( mesh.vecMins, mesh.vecMaxs ) )
			continue;
		if ( pBound != mesh.pMaterial )
		{
			// (a mesh that lacks what its material asks for is not drawn at all)
			if ( mesh.pMaterial != s_pCasterMaterial
				&& ( mesh.pMaterial->GetVertexFormat() & ~VERTEX_FORMAT_COMPRESSED ) != mesh.fmt )
			{
				s_bFormatChanged = true;
				continue;
			}
			pRenderContext->Bind( mesh.pMaterial );
			pBound = mesh.pMaterial;
		}
		mesh.pMesh->Draw();
		nMeshes++;
		nTris += mesh.nTris;
	}

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();

	if ( r_deferred_shadow_worldmesh_debug.GetBool() )
	{
		s_nDebugViews++;
		s_nDebugMeshes += nMeshes;
		s_nDebugTris += nTris;
		static float s_flNext = 0.0f;
		if ( gpGlobals->realtime > s_flNext || gpGlobals->realtime < s_flNext - 2.0f )
		{
			s_flNext = gpGlobals->realtime + 1.0f;
			Msg( "[worldmesh] %d shadow views in the last second: %.1f of %d meshes, %.0f triangles a view\n",
				s_nDebugViews, (float)s_nDebugMeshes / s_nDebugViews, nHulls + s_Meshes.Count(), (float)s_nDebugTris / s_nDebugViews );
			s_nDebugViews = s_nDebugMeshes = s_nDebugTris = 0;
		}
	}
	return true;
}

bool DeferredWorldMesh_DrawShadowCasters_DepthWrite()
{
	if ( !s_bReady )
		return false;

	IMaterial *pOpaqueMat = GetDepthWriteOpaqueMaterial();
	if ( !pOpaqueMat )
		return false;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();
	pRenderContext->LoadIdentity();

	IMaterial *pBound = NULL;
	int nMeshes = 0, nTris = 0;
	const bool bCull = r_deferred_shadow_worldmesh_cull.GetBool();

	// 1. Watertight closed solid brush shadow hulls (incl. SURF_NODRAW backsides, end-caps & TOOLSBLOCKLIGHT)
	for ( int i = 0; i < s_ShadowHullMeshes.Count(); i++ )
	{
		const WMMesh_t &mesh = s_ShadowHullMeshes[i];
		if ( bCull && engine->CullBox( mesh.vecMins, mesh.vecMaxs ) )
			continue;
		if ( pBound != pOpaqueMat )
		{
			pRenderContext->Bind( pOpaqueMat );
			pBound = pOpaqueMat;
		}
		mesh.pMesh->Draw();
		nMeshes++;
		nTris += mesh.nTris;
	}

	// 2. Displacements, alpha-tested fences/grates & visible world faces
	for ( int i = 0; i < s_Meshes.Count(); i++ )
	{
		const WMMesh_t &mesh = s_Meshes[i];
		if ( bCull && engine->CullBox( mesh.vecMins, mesh.vecMaxs ) )
			continue;
		IMaterial *pDrawMat = ( mesh.iGroup < GROUP_FIRST_MATERIAL )
			? pOpaqueMat
			: GetDepthWriteGroupMaterial( mesh.iGroup );
		if ( !pDrawMat )
			continue;
		if ( pBound != pDrawMat )
		{
			pRenderContext->Bind( pDrawMat );
			pBound = pDrawMat;
		}
		mesh.pMesh->Draw();
		nMeshes++;
		nTris += mesh.nTris;
	}

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();

	if ( r_deferred_shadow_worldmesh_debug.GetBool() )
	{
		s_nDebugViews++;
		s_nDebugMeshes += nMeshes;
		s_nDebugTris += nTris;
		static float s_flNext = 0.0f;
		if ( gpGlobals->realtime > s_flNext || gpGlobals->realtime < s_flNext - 2.0f )
		{
			s_flNext = gpGlobals->realtime + 1.0f;
			Msg( "[worldmesh] %d depthwrite shadow views in the last second: %.1f of %d meshes, %.0f triangles a view\n",
				s_nDebugViews, (float)s_nDebugMeshes / s_nDebugViews, s_Meshes.Count(), (float)s_nDebugTris / s_nDebugViews );
			s_nDebugViews = s_nDebugMeshes = s_nDebugTris = 0;
		}
	}
	return true;
}

bool DeferredWorldMesh_DrawSceneDepth()
{
	if ( !s_bReady )
		return false;

	IMaterial *pOpaqueMat = GetSceneDepthOpaqueMaterial();
	if ( !pOpaqueMat )
		return false;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();
	pRenderContext->LoadIdentity();

	IMaterial *pBound = NULL;
	const bool bCull = r_deferred_shadow_worldmesh_cull.GetBool();
	for ( int i = 0; i < s_Meshes.Count(); i++ )
	{
		const WMMesh_t &mesh = s_Meshes[i];
		if ( bCull && engine->CullBox( mesh.vecMins, mesh.vecMaxs ) )
			continue;
		IMaterial *pDrawMat = ( mesh.iGroup < GROUP_FIRST_MATERIAL )
			? pOpaqueMat
			: GetSceneDepthGroupMaterial( mesh.iGroup );
		if ( !pDrawMat )
			continue;
		if ( pBound != pDrawMat )
		{
			pRenderContext->Bind( pDrawMat );
			pBound = pDrawMat;
		}
		mesh.pMesh->Draw();
	}

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();
	return true;
}

// Dev: what the shadow maps get, seen from the player's camera
void DeferredWorldMesh_DebugDraw()
{
	const int iShow = r_deferred_shadow_worldmesh_show.GetInt();
	if ( iShow <= 0 || !s_bReady )
		return;

	static IMaterial *s_pWire = NULL, *s_pSolid = NULL;
	if ( !s_pWire )
	{
		s_pWire = materials->FindMaterial( "debug/debugwireframe", TEXTURE_GROUP_OTHER );
		s_pSolid = materials->FindMaterial( "debug/debugdrawflat", TEXTURE_GROUP_OTHER );
	}
	IMaterial *pMat = ( iShow >= 2 ) ? s_pSolid : s_pWire;
	if ( !pMat || pMat->IsErrorMaterial() )
		return;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();
	pRenderContext->LoadIdentity();
	pRenderContext->Bind( pMat );
	for ( int i = 0; i < s_Meshes.Count(); i++ )
	{
		if ( !engine->CullBox( s_Meshes[i].vecMins, s_Meshes[i].vecMaxs ) )
			s_Meshes[i].pMesh->Draw();
	}
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();
}

class CDeferredWorldMeshSystem : public CAutoGameSystemPerFrame
{
public:
	CDeferredWorldMeshSystem() : CAutoGameSystemPerFrame( "CDeferredWorldMeshSystem" ) {}

	virtual void LevelInitPostEntity()
	{
		DestroyWorldMeshes();
		s_bBuildTried = false;
		s_bFormatChanged = false;
	}

	virtual void LevelShutdownPreEntity()
	{
		// (the materials of the map are let go of here: held any longer they outlive the map)
		DestroyWorldMeshes();
		s_bBuildTried = true;
	}

	// ahead of the frame's views, not in the middle of one
	virtual void PreRender()
	{
		if ( DeferredWorldMesh_Mode() <= 0 || !engine->IsInGame() )
			return;

		if ( s_bFormatChanged && s_bBuildTried && gpGlobals->realtime > s_flNextRebuild )
		{
			DestroyWorldMeshes();
			s_bBuildTried = false;
		}
		if ( !s_bBuildTried )
		{
			s_bBuildTried = true;
			s_bFormatChanged = false;
			s_flNextRebuild = gpGlobals->realtime + 2.0f;
			s_bReady = BuildWorldMeshes();
			// Early views can populate the overhead texture from the engine
			// before the closed casters exist. Do not reuse it for 15 seconds.
			if ( s_bReady )
				WeatherRender_InvalidateRainMap();
		}
	}

	virtual void Shutdown()
	{
		DestroyWorldMeshes();
		if ( s_pCasterMaterial )
		{
			s_pCasterMaterial->DecrementReferenceCount();
			s_pCasterMaterial = NULL;
		}
		if ( s_pDepthWriteOpaque )
		{
			s_pDepthWriteOpaque->DecrementReferenceCount();
			s_pDepthWriteOpaque = NULL;
		}
		if ( s_pSceneDepthOpaque )
		{
			s_pSceneDepthOpaque->DecrementReferenceCount();
			s_pSceneDepthOpaque = NULL;
		}
	}
};
static CDeferredWorldMeshSystem s_DeferredWorldMeshSystem;
