// Ambient contact for objects that could not be in VRAD's lightmaps.
// Project conservative screen rectangles, then evaluate the blocker against
// real G-buffer positions. No traces, shadow textures or per-entity draws.
#include "cbase.h"
#include "c_baseanimating.h"
#include "c_baseplayer.h"
#include "c_props.h"
#include "deferred/deferred_shared_common.h"
#include "clientleafsystem.h"
#include "view_shared.h"
#include "deferred/deferred_ssao.h"
#include "materialsystem/imesh.h"
#include "materialsystem/MaterialSystemUtil.h"
#include "materialsystem/imaterial.h"
#include "tier1/KeyValues.h"
#include "tier0/memdbgon.h"

namespace
{
	struct Contact_t
	{
		Vector4D region; // Left, bottom, right, top in normalized device coordinates.
		Vector4D relative;
		Vector4D axes;
		Vector4D support;
	};

	Contact_t s_Contacts[72];
	int s_Count = 0;
	int s_Frame = -1;
	CMaterialReference s_Shadow;
	static ConVar r_deferred_ground_debug( "r_deferred_ground_debug", "0", FCVAR_NONE,
		"1 reports visible contacts, -1 isolates the original movable set for timing" );

	bool ClipRegion( const VMatrix &m, const Vector &center, const Vector &extent, Vector4D &bounds )
	{
		// Project only the part in front of the near plane, including the
		// intersections along all twelve box edges. Large vehicles that
		// cross the eye plane should not cover the entire AO target.
		const float nearZ = 1.0f;
		float x0 = 1, y0 = 1, x1 = -1, y1 = -1;
		auto extend = [&]( const Vector &p )
		{
			const float u = p.x / p.z;
			const float v = p.y / p.z;
			x0 = Min( x0, u ); y0 = Min( y0, v );
			x1 = Max( x1, u ); y1 = Max( y1, v );
		};
		Vector corners[8]; // clip x, y, w
		int visible = 0;
		for ( int i = 0; i < 8; ++i )
		{
			const float x = center.x + ( i & 1 ? extent.x : -extent.x );
			const float y = center.y + ( i & 2 ? extent.y : -extent.y );
			const float z = center.z + ( i & 4 ? extent.z : -extent.z );
			Vector &p = corners[i];
			p.Init( m[0][0]*x + m[0][1]*y + m[0][2]*z + m[0][3],
				m[1][0]*x + m[1][1]*y + m[1][2]*z + m[1][3],
				m[3][0]*x + m[3][1]*y + m[3][2]*z + m[3][3] );
			if ( p.z >= nearZ )
			{
				++visible;
				extend( p );
			}
		}
		if ( !visible )
			return false;
		if ( visible < 8 )
		{
			for ( int i = 0; i < 8; ++i )
			{
				const Vector &a = corners[i];
				if ( a.z < nearZ )
					continue;
				for ( int bit = 1; bit <= 4; bit <<= 1 )
				{
					const Vector &b = corners[i ^ bit];
					if ( b.z >= nearZ )
						continue;
					const float t = ( a.z - nearZ ) / ( a.z - b.z );
					extend( Vector( a.x + t * ( b.x - a.x ), a.y + t * ( b.y - a.y ), nearZ ) );
				}
			}
		}
		bounds.Init( Max( -1.0f, x0 ), Max( -1.0f, y0 ), Min( 1.0f, x1 ), Min( 1.0f, y1 ) );
		return bounds.z > bounds.x && bounds.w > bounds.y;
	}

	void AddContact( const CViewSetup &view, const VMatrix &matrix, const Vector &origin, Vector axis, Vector up,
		float sizeX, float sizeY, float height, float weight )
	{
		if ( s_Count >= ARRAYSIZE( s_Contacts ) || weight <= 0.005f )
			return;
		axis.z = 0;
		if ( VectorNormalize( axis ) < 0.01f )
			axis.Init( 1, 0, 0 );
		const Vector relative = origin - view.origin;
		const float halfX = fabsf( axis.x ) * sizeX + fabsf( axis.y ) * sizeY;
		const float halfY = fabsf( axis.y ) * sizeX + fabsf( axis.x ) * sizeY;
		const Vector extent( halfX, halfY, ( height + halfX * fabsf( up.x ) + halfY * fabsf( up.y ) ) / up.z );
		Contact_t &shadow = s_Contacts[s_Count];
		if ( !ClipRegion( matrix, origin, extent, shadow.region ) )
			return;
		shadow.relative.Init( relative.x, relative.y, relative.z, weight );
		shadow.axes.Init( axis.x / sizeX, axis.y / sizeX, -axis.y / sizeY, axis.x / sizeY );
		shadow.support.Init( up.x, up.y, up.z, 1.0f / height );
		++s_Count;
	}

	// A non-solid prop_dynamic can still rest on the floor. Collect these
	// separately so a room full of furniture never displaces an actor or
	// a suspension contact. Keep the nearest candidates in fixed storage.
	struct Fixtures
	{
		C_BaseEntity *entities[24];
		float distances[24];
		int count, farthest;

		void Offer( C_BaseEntity *ent, const Vector &eye )
		{
			const float d = ent->GetRenderOrigin().DistToSqr( eye );
			if ( d > 1080.0f * 1080.0f || r_deferred_ground_debug.GetInt() < 0 )
				return;
			ClientClass *type = ent->GetClientClass();
			if ( !type || type->m_pRecvTable != C_DynamicProp::m_pClassRecvTable )
				return;
			if ( count < ARRAYSIZE( entities ) )
			{
				entities[count] = ent;
				distances[count] = d;
				if ( d > distances[farthest] ) farthest = count;
				++count;
			}
			else if ( d < distances[farthest] )
			{
				entities[farthest] = ent;
				distances[farthest] = d;
				for ( int i = 0; i < count; ++i )
					if ( distances[i] > distances[farthest] ) farthest = i;
			}
		}
	};

	void Append( C_BaseEntity *ent, const CViewSetup &view, const VMatrix &matrix, bool log, Fixtures *later )
	{
		if ( !ent || ent->IsEffectActive( EF_NODRAW | EF_NOSHADOW ) || ent->IsDormant() || !ent->GetBaseAnimating() )
			return;
		if ( ent == C_BasePlayer::GetLocalPlayer() &&
			( !C_BasePlayer::ShouldDrawLocalPlayer() || ent->GetMoveType() == MOVETYPE_NOCLIP ) )
			return;
		const bool vehicle = ent->GetClientVehicle() != NULL;
		const bool actor = ent->IsNPC() || ent->IsPlayer();
		if ( later && !vehicle && !actor && ent->GetMoveType() != MOVETYPE_VPHYSICS && !ent->GetBaseAnimating()->IsRagdoll() )
		{
			later->Offer( ent, view.origin );
			return;
		}
		const bool fixture = later == NULL;
		CCollisionProperty *box = ent->CollisionProp();
		if ( !box )
			return;
		// SOLID_NONE may have an empty or world-aligned collision box.
		// Transform model-space bounds with the actual render pose.
		const matrix3x4_t &transform = fixture ? ent->RenderableToWorldTransform() : box->CollisionToWorldTransform();
		Vector half, center, lo, hi;
		if ( fixture )
		{
			ent->GetRenderBounds( lo, hi );
			half = ( hi - lo ) * 0.5f;
			VectorTransform( ( hi + lo ) * 0.5f, transform, center );
		}
		else
		{
			half = box->OBBSize() * 0.5f;
			center = box->WorldSpaceCenter();
		}
		if ( Min( half.x, half.y ) < 2.0f || half.z < 1.0f || half.LengthSqr() > 400.0f * 400.0f )
			return;
		const float limit = vehicle ? 2050.0f : ( actor ? 1250.0f : 830.0f );
		const float dist = ( center - view.origin ).LengthSqr();
		if ( dist >= limit * limit )
			return;
		const float opacity = Min( 1.0f, ( 1.0f - dist / ( limit * limit ) ) * 2.0f )
			* (float)ent->GetRenderColor().a / 255.0f;
		if ( opacity <= 0.01f )
			return;
		Vector axis( 1, 0, 0 ), up( 0, 0, 1 );
		MatrixGetColumn( transform, 0, axis );
		MatrixGetColumn( transform, 2, up );
		Vector bottom = center - up * half.z;
		float x = half.x, y = half.y;
		if ( up.z < 0.78f )
		{
			// A fallen prop or an overturned car rests on another face.
			Vector mins, maxs;
			if ( fixture )
				TransformAABB( transform, lo, hi, mins, maxs );
			else
				box->WorldSpaceAABB( &mins, &maxs );
			bottom.z = mins.z;
			up.Init( 0, 0, 1 );
			axis.Init( 1, 0, 0 );
			x = 0.5f * ( maxs.x - mins.x );
			y = 0.5f * ( maxs.y - mins.y );
		}
		const float radius = clamp( ( x + y ) * 0.5f, 3.0f, 100.0f );
		if ( log )
			Msg( "[contact] id=%d kind=%s center=(%.0f %.0f %.0f) half=(%.0f %.0f %.0f) bottom=%.1f a=%.2f\n",
				ent->entindex(), vehicle ? "vehicle" : ( actor ? "actor" : ( fixture ? "fixture" : "prop" ) ),
				center.x, center.y, center.z, x, y, half.z, bottom.z, opacity );
		if ( vehicle )
		{
			AddContact( view, matrix, bottom, axis, up, x * 1.51f, y * 1.71f, radius * 0.87f, opacity * 0.78f );
			// The chassis bounds are much wider than the wheel track.
			// Use the same suspension attachments as FourWheelVehicle.
			const float nearWeight = clamp( ( 920.0f * 920.0f - dist ) / ( 480.0f * 480.0f ), 0.0f, 1.0f );
			if ( nearWeight > 0.0f && up.z > 0.78f )
			{
				static const char *const names[] = { "wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr" };
				for ( int i = 0; i < ARRAYSIZE( names ); ++i )
				{
					Vector wheel;
					if ( !ent->GetBaseAnimating()->GetAttachment( names[i], wheel ) || !wheel.IsValid() )
						continue;
					float r = clamp( 0.18f * radius, 8.0f, 22.0f );
					if ( log )
						Msg( "[contact] %s at %.0f %.0f %.0f, projected %.1f\n", names[i],
							wheel.x, wheel.y, wheel.z, wheel.z - up.z * r );
					AddContact( view, matrix, wheel - up * r, axis, up,
						1.12f * r, 1.55f * r, 1.14f * r, nearWeight * opacity * 0.79f );
				}
			}
		}
		else if ( actor )
		{
			AddContact( view, matrix, bottom, axis, up, x * 1.74f, y * 1.74f, radius * 1.55f, opacity * 0.54f );
		}
		else
		{
			const float spread = Min( 13.0f, radius * 0.56f );
			const float width = fixture ? 1.38f : 1.23f;
			AddContact( view, matrix, bottom, axis, up, x * width + spread, y * width + spread,
				clamp( radius * 0.85f, 6.0f, 44.0f ), opacity * ( fixture ? 0.74f : 0.56f ) );
		}
	}
}

void DeferredGround_Collect( const CClientRenderablesList *visible, const CViewSetup &view )
{
	s_Frame = gpGlobals->framecount;
	s_Count = 0;
	if ( !visible || r_deferred_ssao.GetInt() == 0 || view.m_bOrtho )
		return;
	VMatrix a, b, matrix, d;
	render->GetMatricesForView( view, &a, &b, &matrix, &d );
	static double next = 0;
	const bool log = r_deferred_ground_debug.GetInt() > 0 && Plat_FloatTime() >= next;
	if ( log )
		next = Plat_FloatTime() + 1;
	int count = 0;
	Fixtures later = {};
	// The leaf system interleaves static props with size buckets. Cars
	// with glass may instead be on the translucent list. A two-pass
	// renderable already has an entry in an opaque group.
	for ( int bucket = -1; bucket < RENDER_GROUP_CFG_NUM_OPAQUE_ENT_BUCKETS && s_Count < ARRAYSIZE( s_Contacts ); ++bucket )
	{
		const int group = bucket < 0 ? RENDER_GROUP_TRANSLUCENT_ENTITY : RENDER_GROUP_OPAQUE_ENTITY_HUGE + 2 * bucket;
		const int n = visible->m_RenderGroupCounts[group];
		count += n;
		for ( int i = 0; i < n && s_Count < ARRAYSIZE( s_Contacts ); ++i )
		{
			const CClientRenderablesList::CEntry &entry = visible->m_RenderGroups[group][i];
			if ( bucket < 0 && ( entry.m_TwoPass & CClientRenderablesList::ENTRY_TWOPASS ) )
				continue;
			IClientRenderable *r = entry.m_pRenderable;
			if ( r && r->GetIClientUnknown() )
				Append( r->GetIClientUnknown()->GetBaseEntity(), view, matrix, log, &later );
		}
	}
	for ( int i = 0; i < later.count && s_Count < ARRAYSIZE( s_Contacts ); ++i )
		Append( later.entities[i], view, matrix, log, NULL );
	if ( log )
		Msg( "[contact] %d/%d\n", s_Count, count );
}

void DeferredGround_Draw( IMatRenderContext *rc )
{
	if ( !s_Count || s_Frame != gpGlobals->framecount )
		return;
	if ( !s_Shadow.IsValid() )
		s_Shadow.Init( "__meridian_ground", new KeyValues( "MERIDIAN_GROUND" ) );
	if ( !s_Shadow.IsValid() || s_Shadow->IsErrorMaterial() )
		return;

	rc->Bind( s_Shadow );
	IMesh *mesh = rc->GetDynamicMesh( true, NULL, NULL, s_Shadow );
	if ( !mesh )
		return;
	CMeshBuilder mb;
	mb.Begin( mesh, MATERIAL_QUADS, s_Count );
	for ( int i = 0; i < s_Count; ++i )
	{
		const Contact_t &b = s_Contacts[i];
		for ( int j = 0; j < 4; ++j )
		{
			mb.Position3f( ( j == 0 || j == 3 ) ? b.region.x : b.region.z, j < 2 ? b.region.y : b.region.w, 0.5f );
			mb.TexCoord4fv( 0, b.relative.Base() );
			mb.TexCoord4fv( 1, b.axes.Base() );
			mb.TexCoord4fv( 2, b.support.Base() );
			mb.AdvanceVertex();
		}
	}
	mb.End();
	mesh->Draw();
}

void DeferredGround_Shutdown()
{
	s_Shadow.Shutdown();
	s_Frame = -1;
	s_Count = 0;
}
