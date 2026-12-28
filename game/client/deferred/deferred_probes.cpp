// Local specular probes for the fullscreen deferred resolve.
#include "cbase.h"
#include "deferred_inspect.h"
#include "filesystem.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_map_lighting.h"
#include "hl2rpm_fplus_gi.h"
#include "weather/c_weather_system.h"
#include "timecycle/env_timecycle.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"

#include "tier0/memdbgon.h"

static ConVar r_deferred_pcc( "r_deferred_pcc", "1", FCVAR_ARCHIVE,
	"Local reflections: 0 = uncorrected BSP, 1 = box projected BSP, 2 = box projected time-of-day probes with BSP fallback", true, 0, true, 2 );

namespace
{
struct ProbeCache_t
{
	bool bBuilt;
	bool bTried;
	float skyFraction;
	ITexture *texture;
};
CUtlVector<ProbeCache_t> s_Cache;
int s_iActive = -1;
int s_iPrevious = -1;
int s_iMode = -1;
Vector s_LastCheck( 0, 0, 0 );
float s_flNextCheck = 0;
float s_flChanged = -1;
deferredLocalProbe_t s_LastProbe;

ITexture *GetBSPTexture( const ForwardPlus_PCCProbe_t &p, ProbeCache_t &cache )
{
	if ( cache.bTried || !cache.bBuilt )
		return cache.texture;
	cache.bTried = true;
	char map[MAX_PATH];
	V_FileBase( UTIL_GetLevelFileName(), map, sizeof( map ) );
	const bool hdr = g_pMaterialSystemHardwareConfig->GetHDRType() != HDR_TYPE_NONE;
	for ( int i = 0; i < 2; ++i )
	{
		char name[MAX_PATH], path[MAX_PATH];
		V_snprintf( name, sizeof( name ), "maps/%s/c%d_%d_%d%s", map, p.ix, p.iy, p.iz, ( hdr != ( i != 0 ) ) ? ".hdr" : "" );
		V_snprintf( path, sizeof( path ), "materials/%s.vtf", name );
		if ( !filesystem->FileExists( path, "GAME" ) )
			continue;
		ITexture *tex = materials->FindTexture( name, TEXTURE_GROUP_CUBE_MAP, false );
		if ( !tex || tex->IsError() || !tex->IsCubeMap() )
			continue;
		tex->IncrementReferenceCount();
		cache.texture = tex;
		return tex;
	}
	return NULL;
}

// The AABB found by horizontal traces can extend well out of a covered
// passage. Its cubemap then darkens wet streets even in direct view of
// the sky. Sample a small footprint so crossing a cable or a lintel is
// not an instant toggle. Ignore dynamic traffic and foliage.
float SkyFraction( const Vector &point )
{
	static const Vector offsets[] =
	{
		Vector( 0, 0, 0 ), Vector( -22, -18, 0 ), Vector( 18, -22, 0 ),
		Vector( 22, 18, 0 ), Vector( -18, 22, 0 )
	};
	CTraceFilterWorldOnly filter;
	int open = 0, total = 0;
	for ( int i = 0; i < ARRAYSIZE( offsets ); ++i )
	{
		const Vector start = point + offsets[i];
		trace_t tr;
		UTIL_TraceLine( start, start + Vector( 0, 0, 4096 ), MASK_SOLID_BRUSHONLY, &filter, &tr );
		if ( tr.startsolid ) continue;
		if ( !tr.DidHit() || ( tr.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) ) ++open;
		++total;
	}
	return total ? float( open ) / total : 0.5f;
}

// Test the closest few candidates only after moving. Bounding boxes are
// measured once during the shared BSP probe discovery, including in Deferred.
int ChooseProbe( const Vector &eye, int mode )
{
	// At a wall or below a bridge the four best boxes can all be
	// behind the same obstruction. Keep alternatives, tracing only
	// until the first visible one at the normal throttled cadence.
	float sky = -1.0f;
	const int maxCandidates = 12;
	int candidates[maxCandidates];
	float best[maxCandidates];
	for ( int i = 0; i < maxCandidates; ++i )
	{
		candidates[i] = -1;
		best[i] = FLT_MAX;
	}
	for ( int i = 0; i < s_Cache.Count(); ++i )
	{
		const ForwardPlus_PCCProbe_t *p = ForwardPlus_GetPCCProbe( i );
		if ( !p || ( !( mode == 2 && p->bHasToDCubemaps ) &&
			( !s_Cache[i].bBuilt || ( s_Cache[i].bTried && !s_Cache[i].texture ) ) ) )
			continue;
		float score = eye.DistToSqr( p->vecOrigin );
		if ( score > 2048.0f * 2048.0f )
			continue;
		for ( int a = 0; a < 3; ++a )
		{
			const float d = Max( Max( p->vecBoxMin[a] - eye[a], eye[a] - p->vecBoxMax[a] ), 0.0f );
			score += d * d * 12.0f;
		}
		if ( i == s_iActive )
			score *= 0.72f; // hysteresis when crossing a bisector
		if ( score >= best[maxCandidates - 1] )
			continue;
		// Resolve near ties in favour of a roof like the viewer's. A
		// nearby indoor probe can still win at an exposed doorway. Only
		// sample after distance culling, once per probe per map.
		float &probeSky = s_Cache[i].skyFraction;
		if ( probeSky < 0.0f ) probeSky = SkyFraction( p->vecOrigin );
		if ( sky < 0.0f ) sky = SkyFraction( eye );
		const float delta = sky - probeSky;
		score += 384.0f * 384.0f * delta * delta;
		for ( int k = 0; k < maxCandidates; ++k )
		{
			if ( score >= best[k] )
				continue;
			for ( int j = maxCandidates - 1; j > k; --j )
			{
				best[j] = best[j-1];
				candidates[j] = candidates[j-1];
			}
			best[k] = score;
			candidates[k] = i;
			break;
		}
	}
	CTraceFilterWorldOnly filter;
	for ( int j = 0; j < maxCandidates && candidates[j] >= 0; ++j )
	{
		const int i = candidates[j];
		trace_t tr;
		UTIL_TraceLine( eye, ForwardPlus_GetPCCProbe( i )->vecOrigin, MASK_SOLID_BRUSHONLY, &filter, &tr );
		if ( !tr.startsolid && tr.fraction >= 0.985f )
			return i;
	}
	return -1;
}
}

void DeferredReleaseLocalProbes()
{
	for ( int i = 0; i < s_Cache.Count(); ++i )
		if ( s_Cache[i].texture )
			s_Cache[i].texture->DecrementReferenceCount();
	s_Cache.Purge();
	s_iPrevious = s_iActive = s_iMode = -1;
	s_flNextCheck = 0;
	s_flChanged = -1;
	s_LastProbe = deferredLocalProbe_t();
}

static void ReadProbe( int index, int mode, float weight, deferredProbeSample_t &sample )
{
	const ForwardPlus_PCCProbe_t *p = ForwardPlus_GetPCCProbe( index );
	if ( !p )
		return;
	float blend = 0;
	if ( mode == 2 && p->bHasToDCubemaps )
	{
		const C_WeatherSystem *ws = GetWeatherSystem();
		const float overcast = ( ws && ws->IsActive() ) ?
			clamp( ws->GetParams().flCloudCoverage * 0.65f + ws->GetParams().flCloudDarkness * 0.65f, 0.0f, 1.0f ) : 0.0f;
		CEnvTimecycle *tc = GetTimecycle();
		sample.timed = ForwardPlus_GetToDCubemaps( index, tc ? tc->GetTimeOfDayHours() : 12.0f,
			overcast, &sample.pA, &sample.pB, &blend );
	}
	if ( !sample.pA || sample.pA->IsError() || !sample.pA->IsCubeMap() )
	{
		sample.timed = false;
		sample.pA = GetBSPTexture( *p, s_Cache[index] );
		sample.pB = NULL;
		blend = 0;
	}
	if ( !sample.pB || sample.pB->IsError() || !sample.pB->IsCubeMap() )
	{
		sample.pB = sample.pA;
		blend = 0;
	}
	sample.origin.Init( p->vecOrigin.x, p->vecOrigin.y, p->vecOrigin.z, blend );
	sample.mins.Init( p->vecBoxMin.x, p->vecBoxMin.y, p->vecBoxMin.z, mode ? 1.0f : 0.0f );
	sample.maxs.Init( p->vecBoxMax.x, p->vecBoxMax.y, p->vecBoxMax.z, weight );
}

// The engine has selected an individual cubemap for each BSP surface.
// Resolve its box once per load. The result belongs to the material. No
// raw pointer to an IMaterial or a VMT variable survives the map.
bool DeferredBindFacadeVolume( IMaterial *mat )
{
	if ( s_Cache.Count() == 0 || !mat || !mat->IsPrecached() || mat->IsErrorMaterial() )
		return false;
	const bool portal = !V_stricmp( mat->GetShaderName(), "DEFERRED_WINDOWPORTAL" );
	if ( !portal && V_stricmp( mat->GetShaderName(), "DEFERRED_BRUSH" ) )
		return false;
	auto Var = [&]( const char *key ) -> IMaterialVar *
	{
		bool found = false;
		IMaterialVar *v = mat->FindVar( key, &found, false );
		return found ? v : NULL;
	};
	if ( !portal )
	{
		IMaterialVar *glass = Var( "$pbr_glassmask" );
		if ( !glass || !glass->GetIntValue() )
			return false;
	}
	IMaterialVar *env = Var( "$envmap" );
	ITexture *cube = ( env && env->IsTexture() ) ? env->GetTextureValue() : NULL;
	if ( !cube || cube->IsError() || !cube->IsCubeMap() )
		return false;
	const char *name = V_UnqualifiedFileName( cube->GetName() );
	int x, y, z;
	if ( !name || sscanf( name, "c%d_%d_%d", &x, &y, &z ) != 3 )
		return false;
	const int index = ForwardPlus_FindPCCProbeByCoords( x, y, z );
	const ForwardPlus_PCCProbe_t *p = ForwardPlus_GetPCCProbe( index );
	if ( !p )
		return false;
	IMaterialVar *center = Var( "$facade_center" ), *lo = Var( "$facade_min" ), *hi = Var( "$facade_max" );
	if ( !center || !lo || !hi )
		return false;
	center->SetVecValue( p->vecOrigin.Base(), 3 );
	lo->SetVecValue( p->vecBoxMin.Base(), 3 );
	hi->SetVecValue( p->vecBoxMax.Base(), 3 );
	return true;
}

deferredLocalProbe_t DeferredSelectLocalProbe( const Vector &eye )
{
	static ConVarRef local( "r_deferred_ibl_local_cubemap", true );
	s_LastProbe = deferredLocalProbe_t();
	if ( !local.IsValid() || !local.GetBool() )
	{
		s_iPrevious = s_iActive = s_iMode = -1;
		return s_LastProbe;
	}
	const int count = ForwardPlus_GetPCCProbeCount();
	if ( s_Cache.Count() != count )
	{
		DeferredReleaseLocalProbes();
		s_Cache.SetCount( count );
		for ( int i = 0; i < count; ++i )
		{
			const ForwardPlus_PCCProbe_t *p = ForwardPlus_GetPCCProbe( i );
			s_Cache[i].bBuilt = p && DeferredHasMapProbe( p->ix, p->iy, p->iz );
			s_Cache[i].bTried = false;
			s_Cache[i].skyFraction = -1.0f;
			s_Cache[i].texture = NULL;
		}
		int windows = 0;
		for ( MaterialHandle_t h = materials->FirstMaterial(); h != materials->InvalidMaterial(); h = materials->NextMaterial( h ) )
			if ( DeferredBindFacadeVolume( materials->GetMaterial( h ) ) )
				++windows;
		Msg( "[deferred] Bound %d facade materials to BSP volumes\n", windows );
	}
	const int mode = r_deferred_pcc.GetInt();
	const float now = gpGlobals->realtime;
	const float dist2 = s_LastCheck.DistToSqr( eye );
	if ( s_iMode != mode || dist2 > 48.0f * 48.0f || now >= s_flNextCheck )
	{
		const int selected = ChooseProbe( eye, mode );
		if ( selected != s_iActive )
		{
			const bool cut = dist2 > 512.0f * 512.0f || mode != s_iMode;
			if ( !cut && selected == s_iPrevious && now < s_flChanged + 0.2f )
			{
				// Reversing direction in a doorway reverses the same curve.
				s_flChanged = now - ( 0.2f - ( now - s_flChanged ) );
			}
			else
				s_flChanged = cut ? now - 1.0f : now;
			s_iPrevious = cut ? -1 : s_iActive;
			s_iActive = selected;
		}
		s_iMode = mode;
		s_flNextCheck = now + ( dist2 > 1.0f ? 0.08f : 0.28f );
		if ( s_iPrevious >= 0 )
			s_flNextCheck = Max( s_flNextCheck, s_flChanged + 0.20f );
		s_LastCheck = eye;
	}
	float t = clamp( ( now - s_flChanged ) * 5.0f, 0.0f, 1.0f );
	t = t * t * ( 3.0f - 2.0f * t );
	if ( t >= 1.0f )
		s_iPrevious = -1;
	ReadProbe( s_iActive, mode, t, s_LastProbe );
	if ( s_iPrevious >= 0 )
	{
		// Fetch both endpoints while blending, keeping their slot textures
		// resident. A doorway with no valid probe fades to the sky/ambient.
		deferredProbeSample_t &from = s_LastProbe.pA ? s_LastProbe.previous : (deferredProbeSample_t &)s_LastProbe;
		ReadProbe( s_iPrevious, mode, 1.0f - t, from );
	}
	return s_LastProbe;
}

// Public IDs are one-based, 0 means inactive. With a fade to sky
// the sample still describes the previous probe until it disappears.
static int DisplayProbeID()
{
	return s_LastProbe.pA ? ( s_iActive >= 0 ? s_iActive : s_iPrevious ) + 1 : 0;
}

void DeferredInspectLocalProbe( DeferredInspection &out )
{
	out.probes = ForwardPlus_GetPCCProbeCount();
	if ( s_LastProbe.pA && !s_LastProbe.pA->IsError() )
	{
		out.local = DisplayProbeID();
		out.texels = s_LastProbe.pA->GetActualWidth();
		out.parallax = s_LastProbe.mins.w > 0.5f;
		out.timed = s_LastProbe.timed;
	}
}

CON_COMMAND( r_deferred_probe_info, "Print the current deferred reflection source, bounds and blend" )
{
	// A command issued alongside r_deferred_pcc runs before the next view.
	// Report the selection that supplied these textures, then the request.
	Msg( "[deferred] PCC mode=%d, probe=%d/%d, source=%s, second=%s, blend=%.3f, previous=%d, weight=%.3f, timed=%d, requested=%d\n",
		s_iMode, DisplayProbeID(), ForwardPlus_GetPCCProbeCount(),
		s_LastProbe.pA ? s_LastProbe.pA->GetName() : "none",
		s_LastProbe.pB ? s_LastProbe.pB->GetName() : "none", s_LastProbe.origin.w, s_iPrevious + 1, s_LastProbe.maxs.w,
		(int)s_LastProbe.timed, r_deferred_pcc.GetInt() );
	if ( s_LastProbe.pA )
		Msg( "[deferred] origin=(%.0f %.0f %.0f) bounds=(%.0f %.0f %.0f)..(%.0f %.0f %.0f) size=%d format=%d\n",
			s_LastProbe.origin.x, s_LastProbe.origin.y, s_LastProbe.origin.z,
			s_LastProbe.mins.x, s_LastProbe.mins.y, s_LastProbe.mins.z,
			s_LastProbe.maxs.x, s_LastProbe.maxs.y, s_LastProbe.maxs.z,
			s_LastProbe.pA->GetActualWidth(), (int)s_LastProbe.pA->GetImageFormat() );
}
