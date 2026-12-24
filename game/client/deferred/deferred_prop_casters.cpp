// Static shadow geometry from installed models using the SDK studio interface.
#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/cdeferred_manager_client.h"
#include "clientleafsystem.h"
#include "materialsystem/itexture.h"
#include "engine/IStaticPropMgr.h"
#include "engine/ICollideable.h"
#include "datacache/imdlcache.h"
#include "istudiorender.h"
#include "ivrenderview.h"
#include "model_types.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imesh.h"
#include "tier1/utlmap.h"
#include "tier1/KeyValues.h"

#include "tier0/memdbgon.h"

namespace
{
struct StaticShape_t
{
	const model_t *model;
	int count;
	int skin;
};

static bool ExtractShape( const model_t *model, int skin, int lod, GetTriangles_Output_t &out )
{
	if ( !model || !g_pStudioRender || !mdlcache || modelinfo->GetModelType( model ) != mod_studio )
		return false;
	const MDLHandle_t handle = modelinfo->GetCacheHandle( model );
	if ( handle == MDLHANDLE_INVALID || !mdlcache->IsDataLoaded( handle, MDLCACHE_STUDIOHWDATA ) )
		return false;
	studiohdr_t *hdr = mdlcache->GetStudioHdr( handle );
	if ( !hdr || hdr->numbones != 1 || !( hdr->flags & STUDIOHDR_FLAGS_STATIC_PROP ) ||
		( hdr->flags & STUDIOHDR_FLAGS_DO_NOT_CAST_SHADOWS ) || hdr->numbodyparts != 1 ||
		skin < 0 || skin >= hdr->numskinfamilies )
		return false;

	studiohwdata_t *hw = mdlcache->GetHardwareData( handle );
	if ( !hw || hw->m_RootLOD < 0 || hw->m_RootLOD >= hw->m_NumLODs || !hw->m_pLODs )
		return false;
	const int last = hw->m_NumLODs - ( ( hdr->flags & STUDIOHDR_FLAGS_HASSHADOWLOD ) ? 2 : 1 );
	if ( last < hw->m_RootLOD )
		return false;
	DrawModelInfo_t info = {};
	info.m_pStudioHdr = hdr;
	info.m_pHardwareData = hw;
	info.m_Skin = skin;
	info.m_Lod = clamp( lod, hw->m_RootLOD, last );
	matrix3x4_t pose;
	SetIdentityMatrix( pose );
	g_pStudioRender->GetTriangles( info, &pose, out );
	return out.m_MaterialBatches.Count() > 0;
}

static int SortByFrequency( const StaticShape_t *a, const StaticShape_t *b ) { return b->count - a->count; }
}

CON_COMMAND_F( r_deferred_shadow_models, "List the most frequent static prop shadow casters. [max models] [LOD]", FCVAR_CHEAT )
{
	if ( !engine->IsInGame() || !staticpropmgr || !modelinfo || !materials )
		return;
	const int limit = args.ArgC() >= 2 ? clamp( atoi( args[1] ), 0, 50 ) : 10;
	const int lod = args.ArgC() >= 3 ? clamp( atoi( args[2] ), 0, 7 ) : 1;
	CUtlVector<ICollideable *> statics;
	staticpropmgr->GetAllStaticProps( &statics );
	CUtlVector<StaticShape_t> models;
	int nRenderable = 0;
	for ( int i = 0; i < statics.Count(); ++i )
	{
		IClientUnknown *unk = statics[i] ? statics[i]->GetIClientUnknown() : NULL;
		IClientRenderable *r = unk ? unk->GetClientRenderable() : NULL;
		if ( !r || !r->GetModel() )
			continue;
		++nRenderable;
		int j;
		for ( j = 0; j < models.Count(); ++j )
			if ( models[j].model == r->GetModel() && models[j].skin == r->GetSkin() )
				break;
		if ( j == models.Count() )
		{
			StaticShape_t s = { r->GetModel(), 0, r->GetSkin() };
			models.AddToTail( s );
		}
		models[j].count++;
	}
	models.Sort( SortByFrequency );
	Msg( "[shadow-props] list=%d renderable=%d unique=%d\n", statics.Count(), nRenderable, models.Count() );
	MDLCACHE_CRITICAL_SECTION();
	for ( int i = 0; i < Min( limit, models.Count() ); ++i )
	{
		const StaticShape_t &s = models[i];
		const MDLHandle_t handle = modelinfo->GetCacheHandle( s.model );
		studiohdr_t *hdr = handle != MDLHANDLE_INVALID ? mdlcache->GetStudioHdr( handle ) : NULL;
		Msg( "[shadow-props] %s count=%d skin=%d flags=%x bones=%d\n", modelinfo->GetModelName( s.model ), s.count, s.skin,
			hdr ? hdr->flags : 0, hdr ? hdr->numbones : -1 );
		GetTriangles_Output_t out;
		if ( !ExtractShape( s.model, s.skin, lod, out ) )
			continue;
		for ( int j = 0; j < out.m_MaterialBatches.Count(); ++j )
		{
			const GetTriangles_MaterialBatch_t &batch = out.m_MaterialBatches[j];
			IMaterial *m = batch.m_pMaterial;
			if ( !m ) continue;
			Msg( "[shadow-props]   %s [%s] test=%d trans=%d v=%d i=%d\n", m->GetName(), m->GetShaderName(),
				m->IsAlphaTested() ? 1 : 0, m->IsTranslucent() ? 1 : 0,
				batch.m_Verts.Count(), batch.m_TriListIndices.Count() );
		}
	}
}


namespace
{
// The engine still decides which props are visible in each shadow view. A
// chunk contains N copies of a rigid mesh at consecutive index ranges. Draw
// adjacent visible instances together, with no false positives across PVS
// boundaries. Other passes keep their original materials and studio LODs.
static ConVar r_csm_static_batches( "r_csm_static_batches", "1", FCVAR_ARCHIVE,
	"Batch repeated rigid props for rain and far sun shadows (0 off, 1 C2+, 2 C1+)", true, 0, true, 2 );
static ConVar r_csm_static_debug( "r_csm_static_debug", "0", FCVAR_CHEAT, "Print static caster draw counts" );
static ConVar r_csm_static_lod( "r_csm_static_lod", "3", FCVAR_CHEAT,
	"LOD for distant rigid shadow casters, on the next level", true, 0, true, 5 );

struct Instance_t
{
	IClientRenderable *prop;
	int x, y, z;
};

static int CompareInstance( const Instance_t *a, const Instance_t *b )
{
	if ( a->y != b->y ) return a->y - b->y;
	if ( a->x != b->x ) return a->x - b->x;
	return a->z - b->z;
}

struct Chunk_t
{
	IMesh *mesh;
	IMaterial *material;
	int begin; // first instance in the visibility array
	int count;
	int stride; // indices per instance
};

const int kBatchBytes = 24 * 1024 * 1024;
const int kBatchVerts = 28000;
const int kBatchIndices = 60000;
static CUtlVector<Chunk_t> s_Chunks;
static CUtlVector<byte> s_Visible;
static CUtlMap<uintp, int> s_Index( DefLessFunc( uintp ) );
static bool s_Built;
static int s_Serial;

static void DropChunks( IMatRenderContext *rc, int first )
{
	while ( s_Chunks.Count() > first )
	{
		const Chunk_t &c = s_Chunks.Tail();
		if ( rc )
			rc->DestroyStaticMesh( c.mesh );
		c.material->DecrementReferenceCount();
		s_Chunks.RemoveMultipleFromTail( 1 );
	}
}

static void ClearChunks()
{
	if ( s_Chunks.Count() )
	{
		CMatRenderContextPtr rc( materials );
		DropChunks( rc, 0 );
	}
	s_Chunks.Purge();
	s_Visible.Purge();
	s_Index.Purge();
}

static IMaterialVar *PropVar( IMaterial *m, const char *name )
{
	bool found = false;
	IMaterialVar *v = m->FindVar( name, &found, false );
	return found && v && v->IsDefined() ? v : NULL;
}

static IMaterial *NewCaster( IMaterial *src )
{
	if ( !src || src->IsErrorMaterial() || src->IsTranslucent() || src->HasProxy()
		|| V_stricmp( src->GetShaderName(), "DEFERRED_MODEL" ) )
		return NULL;
	IMaterialVar *sway = PropVar( src, "$treesway" );

	const bool masked = src->IsAlphaTested();
	ITexture *tex = NULL;
	if ( masked )
	{
		IMaterialVar *base = PropVar( src, "$basetexture" );
		if ( !base || !base->IsTexture() || !( tex = base->GetTextureValue() ) || tex->IsError() )
			return NULL;
		IMaterialVar *transform = PropVar( src, "$basetexturetransform" );
		if ( transform && !transform->MatrixIsIdentity() )
			return NULL;
	}

	KeyValues *kv = new KeyValues( "DEFERRED_BRUSH" );
	if ( sway && sway->GetIntValue() > 0 )
		kv->SetInt( "$batchsway", sway->GetIntValue() );
	kv->SetString( "$basetexture", masked ? tex->GetName() : "white" );
	if ( masked )
	{
		kv->SetInt( "$alphatest", 1 );
		IMaterialVar *ref = PropVar( src, "$alphatestreference" );
		if ( ref && ref->GetFloatValue() > 0 )
			kv->SetFloat( "$alphatestreference", ref->GetFloatValue() );
	}
	IMaterialVar *leaf = PropVar( src, "$litface" );
	if ( leaf && leaf->GetIntValue() )
		kv->SetInt( "$litface", 1 );
	char name[72];
	V_snprintf( name, sizeof( name ), "__hl2rpm_prop_caster_%d", ++s_Serial );
	IMaterial *m = materials->CreateMaterial( name, kv );
	if ( !m || m->IsErrorMaterial() )
		return NULL;
	m->IncrementReferenceCount();
	return m;
}

// GetTriangles returns the full VVD vertex array even for a reduced LOD.
// Compact referenced vertices once, before replicating the mesh.
static bool BuildPart( IMatRenderContext *rc, const GetTriangles_MaterialBatch_t &part,
	const CUtlVector<Instance_t> &instances, int &remaining )
{
	const int vTotal = part.m_Verts.Count();
	const int ni = part.m_TriListIndices.Count();
	if ( ni <= 0 || ni % 3 || ni > kBatchIndices || vTotal < 1 || vTotal > 65535 )
		return false;
	CUtlVector<int> compact;
	CUtlVector<int> source;
	compact.SetCount( vTotal );
	for ( int i = 0; i < vTotal; ++i )
		compact[i] = -1;
	for ( int i = 0; i < ni; ++i )
	{
		const int idx = part.m_TriListIndices[i];
		if ( idx < 0 || idx >= vTotal )
			return false;
		if ( compact[idx] == -1 )
			compact[idx] = source.AddToTail( idx );
	}
	const int nv = source.Count();
	const int cap = Min( kBatchVerts / nv, kBatchIndices / ni );
	// Allow for a padded 48-byte stride as well as 16-bit indices.
	const int bytes = 48 * nv + 2 * ni;
	if ( cap <= 0 || remaining / bytes < instances.Count() )
		return false;
	IMaterial *caster = NewCaster( part.m_pMaterial );
	if ( !caster )
		return false;
	IMaterialVar *sway = PropVar( part.m_pMaterial, "$treesway" );
	const bool wind = sway && sway->GetIntValue() > 0;
	VertexFormat_t fmt = VERTEX_POSITION | VERTEX_NORMAL | VERTEX_TEXCOORD_SIZE( 0, 2 ) | VERTEX_TEXCOORD_SIZE( 1, 2 );
	if ( wind )
		fmt |= VERTEX_TEXCOORD_SIZE( 2, 2 );
	for ( int base = 0; base < instances.Count(); base += cap )
	{
		const int n = Min( cap, instances.Count() - base );
		IMesh *mesh = rc->CreateStaticMesh( fmt, TEXTURE_GROUP_STATIC_VERTEX_BUFFER_WORLD, caster );
		if ( !mesh )
		{
			caster->DecrementReferenceCount();
			return false;
		}
		CMeshBuilder mb;
		mb.Begin( mesh, MATERIAL_TRIANGLES, n * nv, n * ni );
		for ( int j = 0; j < n; ++j )
		{
			const matrix3x4_t &transform = instances[base+j].prop->RenderableToWorldTransform();
			const float phase = ( transform[0][3] * 0.0113f + transform[1][3] * 0.0171f +
				transform[2][3] * 0.0057f ) * 6.2831853f;
			for ( int i = 0; i < nv; ++i )
			{
				const GetTriangles_Vertex_t &v = part.m_Verts[source[i]];
				Vector pos, normal;
				VectorTransform( v.m_Position, transform, pos );
				VectorRotate( v.m_Normal, transform, normal );
				mb.Position3fv( pos.Base() );
				mb.Normal3fv( normal.Base() );
				mb.TexCoord2f( 0, v.m_TexCoord.x, v.m_TexCoord.y );
				if ( wind )
				{
					// The same phase, branch lever and trunk bend as TreeSway.
					// Only the individual leaf flutter is sub-texel in C2.
					const float h = Max( 0.0f, v.m_Position.z ) * 0.01f;
					const float r = v.m_Position.Length2D();
					const float branch = ( v.m_Position.x * 2.7f + v.m_Position.y * 4.1f ) / Max( r, 1.0f )
						+ v.m_Position.z * 0.013f + phase;
					mb.TexCoord2f( 1, phase, h * sqrtf( h ) );
					mb.TexCoord2f( 2, branch, clamp( ( r - 16.0f ) / 160.0f, 0.0f, 1.0f ) * r * 0.01f );
				}
				else
					mb.TexCoord2f( 1, 0, 0 );
				mb.AdvanceVertex();
			}
			for ( int i = 0; i < ni; ++i )
				mb.FastIndex( j * nv + compact[part.m_TriListIndices[i]] );
		}
		mb.End();
		caster->IncrementReferenceCount();
		Chunk_t chunk = { mesh, caster, s_Visible.Count() + base, n, ni };
		s_Chunks.AddToTail( chunk );
	}
	caster->DecrementReferenceCount();
	remaining -= bytes * instances.Count();
	return true;
}

static void BuildChunks()
{
	if ( !staticpropmgr || !modelinfo || !materials || !mdlcache )
		return;
	const double t = Plat_FloatTime();
	CUtlVector<ICollideable *> statics;
	staticpropmgr->GetAllStaticProps( &statics );
	CUtlMap<uintp, int> lookup( DefLessFunc( uintp ) );
	CUtlVector<StaticShape_t> shapes;
	CUtlVector<IClientRenderable *> all;
	for ( int i = 0; i < statics.Count(); ++i )
	{
		IClientUnknown *unk = statics[i] ? statics[i]->GetIClientUnknown() : NULL;
		IClientRenderable *r = unk ? unk->GetClientRenderable() : NULL;
		if ( !r || !r->GetModel() )
			continue;
		const uintp key = (uintp)r->GetModel();
		const int index = lookup.Find( key );
		if ( index == lookup.InvalidIndex() )
		{
			if ( shapes.Count() >= 16384 )
				continue;
			StaticShape_t shape = { r->GetModel(), 1, r->GetSkin() };
			lookup.Insert( key, shapes.AddToTail( shape ) );
		}
		else
		{
			StaticShape_t &shape = shapes[lookup[index]];
			if ( r->GetSkin() != shape.skin )
				continue;
			++shape.count;
		}
		all.AddToTail( r );
	}
	shapes.Sort( SortByFrequency );

	MDLCACHE_CRITICAL_SECTION();
	CMatRenderContextPtr rc( materials );
	int remaining = kBatchBytes;
	const int lod = r_csm_static_lod.GetInt();
	for ( int i = 0; i < Min( 96, shapes.Count() ); ++i )
	{
		const StaticShape_t &s = shapes[i];
		if ( s.count < 4 || remaining < 65536 )
			break;
		if ( s.count + s_Visible.Count() > 32768 )
			continue;
		GetTriangles_Output_t shape;
		if ( !ExtractShape( s.model, s.skin, lod, shape ) )
			continue;
		CUtlVector<Instance_t> instances;
		for ( int j = 0; j < all.Count(); ++j )
		{
			IClientRenderable *r = all[j];
			if ( r->GetModel() != s.model || r->GetSkin() != s.skin )
				continue;
			const Vector &pos = r->GetRenderOrigin();
			Instance_t entry = { r, (int)floorf( pos.x / 512 ), (int)floorf( pos.y / 512 ), (int)floorf( pos.z / 512 ) };
			instances.AddToTail( entry );
		}
		if ( instances.Count() != s.count )
			continue;
		instances.Sort( CompareInstance );
		const int first = s_Chunks.Count();
		int budget = remaining;
		// Publish a prop only once every material section is ready.
		// Unsupported sections keep the entire model in the engine list.
		for ( int j = 0; j < shape.m_MaterialBatches.Count(); ++j )
		{
			if ( !BuildPart( rc, shape.m_MaterialBatches[j], instances, budget ) )
			{
				DropChunks( rc, first );
				break;
			}
		}
		if ( s_Chunks.Count() == first )
			continue;
		remaining = budget;
		for ( int j = 0; j < instances.Count(); ++j )
			s_Index.Insert( (uintp)instances[j].prop, s_Visible.AddToTail( 0 ) );
	}
	Msg( "[shadow-props] %d/%d static, %d chunks at LOD %d, <=%.1f MiB, built in %.1f ms\n",
		s_Visible.Count(), all.Count(), s_Chunks.Count(), lod, ( kBatchBytes - remaining ) / 1048576.0f, ( Plat_FloatTime() - t ) * 1000.0 );
}

static bool s_WarmPending;
static ConVar r_csm_static_prewarm( "r_csm_static_prewarm", "1", FCVAR_NONE,
	"Prepare opaque props before first sun tile clear (0 off, 1 per model, 2 per instance)", true, 0, true, 2 );

class CDeferredCasterSystem : public CAutoGameSystemPerFrame
{
public:
	CDeferredCasterSystem() : CAutoGameSystemPerFrame( "DeferredStaticCasters" ) {}
	virtual void LevelInitPostEntity() { ClearChunks(); s_Built = false; s_WarmPending = true; }
	virtual void LevelShutdownPreEntity() { ClearChunks(); s_Built = true; s_WarmPending = false; }
	virtual void Shutdown() { ClearChunks(); }
	virtual void PreRender()
	{
		if ( s_Built || !r_csm_static_batches.GetInt() || !GetDeferredManager()
			|| !GetDeferredManager()->IsDeferredRenderingEnabled() || !engine->IsInGame() )
			return;
		s_Built = true;
		BuildChunks();
	}
};
static CDeferredCasterSystem s_CasterSystem;
}

// The engine creates static prop render state lazily. A cold material in a
// new shadow frustum can stall both the game and render threads. Bound
// the initial upload on large maps, and let the normal path handle excess.
void DeferredWarmStaticCasters()
{
	if ( !s_WarmPending || !r_csm_static_prewarm.GetBool() || !staticpropmgr || !modelinfo )
		return;
	s_WarmPending = false;
	static ConVarRef draw( "r_drawstaticprops", true );
	if ( draw.IsValid() && !draw.GetBool() )
		return;
	const double begin = Plat_FloatTime();
	CUtlVector<ICollideable *> items;
	staticpropmgr->GetAllStaticProps( &items );
	const bool instances = r_csm_static_prewarm.GetInt() == 2;
	IClientRenderable *props[1536];
	const int budget = instances ? ARRAYSIZE( props ) : 192;
	int count = 0;
	CUtlMap<uintp, int> seen( DefLessFunc( uintp ) );
	for ( int i = 0; i < items.Count() && count < budget; ++i )
	{
		IClientUnknown *unk = items[i] ? items[i]->GetIClientUnknown() : NULL;
		IClientRenderable *r = unk ? unk->GetClientRenderable() : NULL;
		const model_t *model = r ? r->GetModel() : NULL;
		if ( !model || ( !instances && seen.Find( (uintp)model ) != seen.InvalidIndex() ) ||
			modelinfo->GetModelType( model ) != mod_studio || !r->ShouldDraw() || r->IsTransparent() || r->IsTwoPass() )
			continue;
		if ( !instances )
			seen.Insert( (uintp)model, count );
		props[count++] = r;
	}
	if ( !count )
		return;
	float color[3];
	render->GetColorModulation( color );
	const float blend = render->GetBlend();
	float one[3] = { 1, 1, 1 };
	render->SetBlend( 1 );
	render->SetColorModulation( one );
	// The deferred stage selects the depth shader, as in the main caster path.
	for ( int start = 0; start < count; start += 256 )
		staticpropmgr->DrawStaticProps( props + start, Min( 256, count - start ), false, false );
	render->SetBlend( blend );
	render->SetColorModulation( color );
	Msg( "[shadow-props] warmed %d props in %.2f ms\n", count, 1000.0 * ( Plat_FloatTime() - begin ) );
}

void DeferredDrawStaticCasters( CClientRenderablesList &list, int cascade, bool rain )
{
	const int mode = r_csm_static_batches.GetInt();
	if ( !mode || !s_Chunks.Count() || ( !rain && cascade < ( 3 - mode ) ) )
		return;
	static ConVarRef r_drawstaticprops( "r_drawstaticprops" );
	if ( r_drawstaticprops.IsValid() && !r_drawstaticprops.GetBool() )
		return;
	V_memset( s_Visible.Base(), 0, s_Visible.Count() );
	int taken = 0;
	for ( int g = RENDER_GROUP_OPAQUE_STATIC_HUGE; g <= RENDER_GROUP_OPAQUE_STATIC; g += 2 )
	{
		CClientRenderablesList::CEntry *entries = list.m_RenderGroups[g];
		int keep = 0;
		for ( int i = 0; i < list.m_RenderGroupCounts[g]; ++i )
		{
			const int index = s_Index.Find( (uintp)entries[i].m_pRenderable );
			if ( index == s_Index.InvalidIndex() || entries[i].m_TwoPass )
				entries[keep++] = entries[i];
			else
			{
				s_Visible[s_Index[index]] = 1;
				++taken;
			}
		}
		list.m_RenderGroupCounts[g] = keep;
	}
	if ( !taken )
		return;
	CMatRenderContextPtr rc( materials );
	rc->MatrixMode( MATERIAL_MODEL );
	rc->PushMatrix();
	rc->LoadIdentity();
	IMaterial *bound = NULL;
	int draws = 0, tris = 0;
	for ( int i = 0; i < s_Chunks.Count(); ++i )
	{
		const Chunk_t &c = s_Chunks[i];
		int pos = 0;
		while ( pos < c.count )
		{
			if ( !s_Visible[c.begin + pos] )
			{
				++pos;
				continue;
			}
			const int start = pos++;
			while ( pos < c.count && s_Visible[c.begin + pos] )
				++pos;
			if ( bound != c.material )
			{
				bound = c.material;
				rc->Bind( bound );
			}
			c.mesh->Draw( start * c.stride, ( pos - start ) * c.stride );
			++draws;
			tris += ( pos - start ) * c.stride / 3;
		}
	}
	rc->PopMatrix();
	if ( r_csm_static_debug.GetBool() )
	{
		static float next[5];
		float &time = next[clamp( cascade + 1, 0, 4 )];
		if ( gpGlobals->realtime >= time || time > gpGlobals->realtime + 1.0f )
		{
			Msg( "[shadow-props] C%d: %d props, %d draws, %d triangles\n", cascade, taken, draws, tris );
			time = gpGlobals->realtime + 1.0f;
		}
	}
}
