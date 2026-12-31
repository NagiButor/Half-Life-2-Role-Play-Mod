// Preserve the lamps in a VRAD lightmap without keeping the daylight in it
// after sunset. No BSP edits or second lightmap required. The field only
// estimates *where* fixed lamps can contribute. It never adds light or
// replaces the shadows, colours or small-scale detail already baked by VRAD.
#include "cbase.h"
#include "deferred_inspect.h"
#include "bspfile.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_map_lighting.h"
#include "hl2rpm_fplus_gi.h"
#include "weather/c_weather_system.h"
#include "weather/env_weather.h"
#include "deferred/skybox_presets.h"
#include "timecycle/env_timecycle.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imaterialsystem.h"
#include "vtf/vtf.h"
#include "bitmap/imageformat.h"
#include "pixelwriter.h"
#include "tier0/memdbgon.h"

namespace
{
enum { WIDTH = 128, DEPTH = 32, COLUMNS = 8, SLICE = WIDTH * WIDTH };
deferredBakeField_t s_Field;
float s_BakedSun = 0.0f;
Vector s_BakedDirection( 0, 0, 0 );
struct MapDaylight
{
	Vector sun, sky;
	Vector originalSun, originalSky;
	Vector matchedSun, matchedSky;
	float blend;
	MapDaylight() : sun( 0, 0, 0 ), sky( 0, 0, 0 ), originalSun( 0, 0, 0 ), originalSky( 0, 0, 0 ),
		matchedSun( 0, 0, 0 ), matchedSky( 0, 0, 0 ), blend( 0 ) {}
};
MapDaylight s_Daylight;
static ConVar r_deferred_map_light( "r_deferred_map_light", "1", 0,
	"Fit converted light_environment to the map's actual VRAD sun and sky irradiance", true, 0, true, 1 );
static ConVar r_deferred_map_diffuse( "r_deferred_map_diffuse", "1.10", 0,
	"Diffuse sky irradiance relative to the map reference", true, 0, true, 3 );
static ConVar r_deferred_map_direct( "r_deferred_map_direct", "1.70", 0,
	"Direct sun irradiance relative to the map reference", true, 0, true, 4 );

static ConVar r_deferred_baked_day( "r_deferred_baked_day", "0.65", 0,
	"Diffuse VRAD reference at the authored sun direction and weather. Fades out over 3 degrees.", true, 0, true, 1 );
static ConVar r_deferred_baked_profile( "r_deferred_baked_profile", "1", 0,
	"Preserve indoor lighting and the authored sky hour (0 off, 1 auto, 2 force map reference)", true, 0, true, 2 );

CTextureReference s_Texture;

class CLampField : public ITextureRegenerator
{
public:
	CUtlVector<unsigned char> voxels;
	CUtlVector<unsigned char> power;
	CUtlVector<unsigned char> daylight;

	void Release() OVERRIDE {}
	void RegenerateTextureBits( ITexture *, IVTFTexture *vtf, Rect_t * ) OVERRIDE
	{
		if ( vtf->Width() != WIDTH * COLUMNS || vtf->Height() != WIDTH * ( DEPTH / COLUMNS )
			|| voxels.Count() != SLICE * DEPTH || power.Count() != voxels.Count() )
			return;
		CPixelWriter writer;
		writer.SetPixelMemory( vtf->Format(), vtf->ImageData( 0, 0, 0 ), vtf->RowSizeInBytes( 0 ) );
		for ( int z = 0; z < DEPTH; ++z )
		{
			// Store slice N+1 in green so one bilinear read and a lerp
			// yield a full trilinear sample in the lighting pass.
			const int next = z + 1 < DEPTH ? SLICE : 0;
			for ( int y = 0; y < WIDTH; ++y )
			{
				writer.Seek( z % COLUMNS * WIDTH, z / COLUMNS * WIDTH + y );
				const unsigned char *src = voxels.Base() + SLICE * z + WIDTH * y;
				const unsigned char *energy = power.Base() + SLICE * z + WIDTH * y;
				if ( daylight.Count() == voxels.Count() )
				{
					const byte *sky = daylight.Base() + SLICE * z + WIDTH * y;
					for ( int x = 0; x < WIDTH; ++x )
						writer.WritePixel( src[x], energy[x], sky[x], 255 );
				}
				else
				{
					for ( int x = 0; x < WIDTH; ++x )
						writer.WritePixel( src[x], src[x + next], energy[x], energy[x + next] );
				}
			}
		}
	}
};
CLampField s_Atlas;
CTextureReference s_IndirectTexture;

// 9 tiles of 192 x 192: 7 hours, overcast and the fixed lamp layer.
// Each tile is 4 x 4 slices of 48 x 48. Hardware bilinear interpolation
// within a slice, manual linear interpolation between slices.
class CIndirectAtlas : public ITextureRegenerator
{
public:
	CUtlVector<color32> texels;
	enum { W = 1024, H = 512, TILE = 192, STRIDE = 48 };

	void Release() OVERRIDE {}
	void RegenerateTextureBits( ITexture *, IVTFTexture *vtf, Rect_t * ) OVERRIDE
	{
		if ( vtf->Width() != W || vtf->Height() != H || texels.Count() != W * H )
			return;
		CPixelWriter writer;
		writer.SetPixelMemory( vtf->Format(), vtf->ImageData( 0, 0, 0 ), vtf->RowSizeInBytes( 0 ) );
		for ( int y = 0; y < H; ++y )
		{
			writer.Seek( 0, y );
			const color32 *row = texels.Base() + W * y;
			for ( int x = 0; x < W; ++x )
				writer.WritePixel( row[x].r, row[x].g, row[x].b, row[x].a );
		}
	}
};
CIndirectAtlas s_Indirect;

static ConVar r_deferred_probe_gi( "r_deferred_probe_gi", "1", FCVAR_ARCHIVE,
	"Diffuse bounce from validated time-of-day .fpgi maps (0 = only BSP lightmaps)", true, 0, true, 2 );


static ConVar r_deferred_baked_occlusion( "r_deferred_baked_occlusion", "1", FCVAR_ARCHIVE,
	"Exclude lamps behind solid walls from the nighttime VRAD estimate (load map again to rebuild)" );

struct Lamp_t
{
	Vector origin, axis;
	float radius, cone;
	float intensity, constant, linear, quadratic;
	float stop, exponent;
	bool surface;
	float paneArea;
};

// Low-frequency visibility for existing maps which only have the combined
// VRAD solution. Generate a small octahedral depth map per lamp at load
// time. Work scales with its angular detail at atlas resolution, not with
// the number of shaded pixels. No BSP traces during lighting or drawing.
class CLampVisibility
{
public:
	CLampVisibility() : size( 0 ), rays( 0 ) {}

	void Build( const Lamp_t &lamp, float spacing, int limit )
	{
		size = 0;
		if ( limit < 4 || !enginetrace )
			return;

		CTraceFilterWorldOnly world;
		const Vector start = lamp.origin + lamp.axis * 2.0f;
		size = clamp( (int)( lamp.radius / spacing * 1.5f ), 4, limit );
		invMargin = 1.0f / Max( 0.55f * spacing, 12.0f );
		int solid = 0;
		for ( int y = 0; y < size; ++y )
		for ( int x = 0; x < size; ++x )
		{
			const float u = ( 2.0f * x + 1 ) / size - 1;
			const float v = ( 2.0f * y + 1 ) / size - 1;
			Vector dir( u, v, 1.0f - fabsf( u ) - fabsf( v ) );
			if ( dir.z < 0 )
			{
				dir.x = copysignf( 1.0f - fabsf( v ), u );
				dir.y = copysignf( 1.0f - fabsf( u ), v );
			}
			VectorNormalize( dir );
			trace_t tr;
			UTIL_TraceLine( start, start + dir * lamp.radius, MASK_OPAQUE, &world, &tr );
			if ( tr.startsolid )
				++solid;
			depth[y * size + x] = tr.fraction * lamp.radius;
		}
		rays += size * size;
		// Some embedded emitters start inside a fixture. Preserve VRAD
		// in that case rather than losing a whole lamp on the map.
		if ( solid == size * size )
			size = 0;
	}

	float Sample( const Vector &v, float distance ) const
	{
		if ( !size || distance < 1.0f )
			return 1.0f;
		const float inv = 1.0f / ( fabsf( v.x ) + fabsf( v.y ) + fabsf( v.z ) );
		const float u = v.z < 0 ? copysignf( 1.0f - fabsf( v.y ) * inv, v.x ) : v.x * inv;
		const float t = v.z < 0 ? copysignf( 1.0f - fabsf( v.x ) * inv, v.y ) : v.y * inv;
		const float px = clamp( ( u * 0.5f + 0.5f ) * size - 0.5f, 0.0f, size - 1.001f );
		const float py = clamp( ( t * 0.5f + 0.5f ) * size - 0.5f, 0.0f, size - 1.001f );
		const int x = (int)px, y = (int)py;
		const float *d = depth + y * size + x;
		const float top = Lerp( px - x, Compare( d[0], distance ), Compare( d[1], distance ) );
		const float bottom = Lerp( px - x, Compare( d[size], distance ), Compare( d[size + 1], distance ) );
		return 0.03f + 0.97f * Lerp( py - y, top, bottom );
	}

	int RayCount() const { return rays; }
private:
	float Compare( float range, float distance ) const
	{
		return clamp( 1.0f + ( range - distance ) * invMargin, 0.0f, 1.0f );
	}
	int size, rays;
	float invMargin;
	float depth[32 * 32];
};

// Solve the distance at which this light is down to a few percent.
// Include a soft margin for bounce beyond the direct cone.
bool MakeLamp( const dworldlight_t &l, Lamp_t &lamp )
{
	if ( l.type != emit_surface && l.type != emit_point && l.type != emit_spotlight )
		return false;
	if ( !l.origin.IsValid() || !l.intensity.IsValid() || !l.normal.IsValid()
		|| l.origin.LengthSqr() > 60000.0f * 60000.0f || !IsFinite( l.radius )
		|| !IsFinite( l.constant_attn ) || !IsFinite( l.linear_attn )
		|| !IsFinite( l.quadratic_attn ) || !IsFinite( l.stopdot2 ) )
		return false;
	if ( l.type == emit_spotlight && ( !IsFinite( l.stopdot ) || !IsFinite( l.exponent ) ) )
		return false;
	const float lum = DotProduct( l.intensity, Vector( 0.2126f, 0.7152f, 0.0722f ) );
	if ( !( lum > 0.001f && lum < 1e10f ) )
		return false;

	const float q = l.type == emit_surface ? 1.0f : clamp( l.quadratic_attn, 0.0f, 1e6f );
	const float b = clamp( l.linear_attn, 0.0f, 1e6f );
	const float a = Max( 0.0f, lum / 0.018f - clamp( l.constant_attn, 0.0f, 1e8f ) );
	const float d = b + sqrtf( b * b + 4.0f * q * a );
	float radius = d > 0.0001f ? 2.0f * a / d : 512.0f;
	if ( l.radius > 0.0f )
		radius = Min( radius, l.radius + 64.0f );
	lamp.origin = l.origin;
	// The radius denotes a region of *possible* lamp influence. It is
	// much too generous to estimate how bright the lamp can make a wall.
	lamp.surface = l.type == emit_surface;
	lamp.paneArea = 0;
	lamp.intensity = lum;
	lamp.constant = lamp.surface ? 0.0f : clamp( l.constant_attn, 0.0f, 1e8f );
	lamp.linear = lamp.surface ? 0.0f : b;
	lamp.quadratic = q;
	lamp.stop = l.type == emit_spotlight ? clamp( l.stopdot, -1.0f, 1.0f ) : -1.0f;
	lamp.exponent = l.type == emit_spotlight ? clamp( l.exponent, 1.0f, 32.0f ) : 1.0f;
	lamp.radius = clamp( radius + 48.0f, l.type == emit_surface ? 72.0f : 128.0f, 900.0f );
	lamp.axis = l.type == emit_point ? vec3_origin : l.normal;
	lamp.cone = l.type == emit_spotlight ? clamp( l.stopdot2, -1.0f, 1.0f ) :
		( l.type == emit_surface ? -0.1f : -1.0f );
	return true;
}
}

namespace
{
static ConVar r_deferred_viewmodel_bounce( "r_deferred_viewmodel_bounce", "1", FCVAR_ARCHIVE,
	"Diffuse light reflected by nearby BSP surfaces onto hands and weapons", true, 0.0f, true, 2.0f );
static ConVar r_deferred_viewmodel_debug( "r_deferred_viewmodel_debug", "0", 0,
	"Report sampled light at the player's eye, world-space direction and CPU time" );

struct ViewLightCache
{
	Vector eye, color, lobe, colorTarget, lobeTarget;
	float sampled, updated, logged;
	ViewLightCache() : eye( 0,0,0 ), color( 0,0,0 ), lobe( 0,0,0 ), colorTarget( 0,0,0 ),
		lobeTarget( 0,0,0 ), sampled( -10 ), updated( -10 ), logged( -10 ) {}
};
ViewLightCache s_ViewLight;

// These directions stay in world space. A camera turn must not resample
// all the light on a stationary weapon. Include low rays for light pools
// on the ground, which can be much brighter than the leaf at eye level.
static void SampleViewLight( const Vector &eye, float time )
{
	const double start = Plat_FloatTime();
	static const Vector rays[] =
	{
		Vector( 0, 0, -1 ), Vector( 0, 0, 1 ),
		Vector( 0.79f, 0, -0.61f ), Vector( -0.79f, 0, -0.61f ),
		Vector( 0, 0.79f, -0.61f ), Vector( 0, -0.79f, -0.61f ),
		Vector( 0.69f, 0.69f, -0.22f ), Vector( -0.69f, 0.69f, -0.22f ),
		Vector( 0.69f, -0.69f, -0.22f ), Vector( -0.69f, -0.69f, -0.22f ),
		Vector( 0.82f, 0, 0.57f ), Vector( -0.82f, 0, 0.57f ),
		Vector( 0, 0.82f, 0.57f ), Vector( 0, -0.82f, 0.57f )
	};
	CTraceFilterWorldOnly world;
	Vector sum( 0,0,0 ), moment( 0,0,0 );
	float energy = 0;
	int surfaces = 0;
	for ( int i = 0; i < ARRAYSIZE( rays ); ++i )
	{
		const Vector &axis = rays[i];
		trace_t hit;
		UTIL_TraceLine( eye, eye + axis * 320.0f, MASK_SOLID_BRUSHONLY, &world, &hit );
		if ( hit.startsolid || hit.allsolid || ( hit.surface.flags & ( SURF_SKY | SURF_SKY2D | SURF_NODRAW ) ) )
			continue;
		Vector sample( 0,0,0 ), albedo( 0,0,0 );
		const bool surface = hit.fraction < 1.0f && engine->TraceLineMaterialAndLighting(
			eye, hit.endpos + axis * 0.5f, sample, albedo ) != NULL;
		if ( !surface )
		{
			// Displacements and empty space have no brush luxel. Sample
			// the last visible leaf. Never put a sample behind a wall.
			const float range = Min( 152.0f, Max( 0.0f, hit.fraction * 320.0f - 8.0f ) );
			sample = engine->GetLightForPointFast( eye + axis * range, false );
			albedo.Init( .43f, .43f, .43f );
		}
		if ( !sample.IsValid() || !albedo.IsValid() )
			continue;
		if ( surface ) ++surfaces;
		for ( int k = 0; k < 3; ++k )
		{
			const float base = clamp( albedo[k], 0.08f, 0.9f );
			sample[k] = clamp( sample[k], 0.0f, 3.0f ) * ( 0.16f + base * base );
		}
		// A single tiny bright patch must not act as a second direct light.
		const float lum = DotProduct( sample, Vector( .213f, .715f, .072f ) );
		const float weight = ( 1.0f - hit.fraction * 0.48f ) / ( 1.0f + lum * 0.8f );
		sum += sample * weight;
		energy += lum * weight;
		moment += axis * ( lum * weight );
	}
	const float count = float( ARRAYSIZE( rays ) );
	s_ViewLight.colorTarget = sum * ( 1.0f / count );
	s_ViewLight.lobeTarget = moment * ( .65f / Max( .01f, energy ) );
	s_ViewLight.sampled = time;
	s_ViewLight.eye = eye;
	if ( r_deferred_viewmodel_debug.GetBool() && time >= s_ViewLight.logged + 0.45f )
	{
		s_ViewLight.logged = time;
		Msg( "[viewlight] eye=(%.1f %.1f %.1f) hits=%d rgb=(%.4f %.4f %.4f) moment=(%.3f %.3f %.3f) cpu=%.3fms\n",
			eye.x, eye.y, eye.z, surfaces, s_ViewLight.colorTarget.x, s_ViewLight.colorTarget.y, s_ViewLight.colorTarget.z,
			s_ViewLight.lobeTarget.x, s_ViewLight.lobeTarget.y, s_ViewLight.lobeTarget.z,
			( Plat_FloatTime() - start ) * 1000.0 );
	}
}
}

// Called only from the main GBuffer pass, before the immutable lighting
// state is submitted to the material queue. Never query BSPs on a worker.
void DeferredSampleViewLight( const Vector &eye, deferredBakeField_t &field )
{
	const float strength = r_deferred_viewmodel_bounce.GetFloat();
	if ( strength <= 0 || !DeferredMapUsesLightmaps() || !eye.IsValid() )
		return;
	ViewLightCache &c = s_ViewLight;
	const float now = gpGlobals->curtime;
	const float dt = now - c.updated;
	const float distance = eye.DistToSqr( c.eye );
	const bool reset = dt < 0 || dt > 0.5f || distance > 256.0f * 256.0f;
	if ( reset || now - c.sampled >= ( distance > 6.0f * 6.0f ? 0.065f : 0.33f ) )
		SampleViewLight( eye, now );
	const float alpha = reset ? 1.0f : ( 1.0f - expf( -dt * 11.0f ) );
	c.color += ( c.colorTarget - c.color ) * alpha;
	c.lobe += ( c.lobeTarget - c.lobe ) * alpha;
	c.updated = now;
	field.viewBounce.Init( c.color.x, c.color.y, c.color.z, strength );
	field.viewLobe.AsVector3D() = c.lobe;
}

void DeferredReleaseBakeField()
{
	if ( s_IndirectTexture.IsValid() )
	{
		s_IndirectTexture->SetTextureRegenerator( NULL );
		s_IndirectTexture.Shutdown();
	}
	s_Indirect.texels.Purge();
	if ( s_Texture.IsValid() )
	{
		s_Texture->SetTextureRegenerator( NULL );
		s_Texture.Shutdown();
	}
	s_Field = deferredBakeField_t();
	s_ViewLight = ViewLightCache();
	s_BakedSun = 0.0f;
	s_BakedDirection.Init();
	s_Daylight = MapDaylight();
	s_Atlas.voxels.Purge();
	s_Atlas.power.Purge();
	s_Atlas.daylight.Purge();
}

// Trilinear sample of the immutable CPU copy of the VRAD field. No
// render-thread readback or sky ray per particle. Lamps and daylight
// enter different channels even where translucent smoke crosses a window.
static float LampCoverage( const Vector &p, float *sky )
{
	if ( s_Atlas.voxels.Count() != SLICE * DEPTH || !p.IsValid() )
		return 0.0f;
	Vector frac;
	int cell[3];
	for ( int k = 0; k < 3; ++k )
	{
		const float pos = ( p[k] - s_Field.origin[k] ) * s_Field.scale[k];
		if ( pos < 0.0f || pos >= ( k == 2 ? DEPTH : WIDTH ) - 1.0f )
			return 0.0f;
		cell[k] = (int)pos;
		frac[k] = pos - cell[k];
	}
	float fixed = 0;
	for ( int z = 0; z <= 1; ++z )
	for ( int y = 0; y <= 1; ++y )
	for ( int x = 0; x <= 1; ++x )
	{
		const int i = ( cell[2] + z ) * SLICE + ( cell[1] + y ) * WIDTH + cell[0] + x;
		const float weight = ( z ? frac.z : 1.0f - frac.z ) * ( y ? frac.y : 1.0f - frac.y ) *
			( x ? frac.x : 1.0f - frac.x ) * ( 1.0f / 255.0f );
		if ( sky )
			*sky += weight * s_Atlas.daylight[i];
		fixed += weight * s_Atlas.voxels[i];
	}
	return fixed;
}

float DeferredLampCoverage( const Vector &p )
{
	return LampCoverage( p, NULL );
}

// Steam, dust and smoke volumes read the original BSP light. A canopy can
// block the zenith while most of that light is still coming from the sky.
// Use the same fixed sources as the walls, including lamps in the open.
// The field is absent on split bakes and outside deferred rendering.
bool DeferredBakedParticleCoverage( const Vector &p, float &fixed )
{
	if ( s_Field.origin.w <= 0.0f || s_Field.scale.w < 0.0f )
		return false;
	fixed = Lerp( s_Field.authored, LampCoverage( p, NULL ), 1.0f );
	return true;
}

// A stationary emitter caches the irradiance on its axis. The static
// sky key must follow the same sun as the wall behind the jet. Evaluate
// visibility at the ramp points on the client update, never per particle
// or during a draw. Glass and grates transmit the key.
static bool PlumeSeesSun( const Vector &p, const Vector &dir )
{
	if ( dir.z <= 0.0f )
		return false;
	CTraceFilterWorldAndPropsOnly filter;
	trace_t tr;
	UTIL_TraceLine( p, p + dir * MAX_TRACE_LENGTH, MASK_OPAQUE, &filter, &tr );
	return !tr.startsolid && ( tr.fraction >= 1.0f || ( tr.surface.flags & ( SURF_SKY | SURF_SKY2D ) ) );
}

void DeferredUpdatePlumeLight( const Vector &p, Vector &light )
{
	const C_WeatherSystem *sky = GetWeatherSystem();
	const MapDaylight &ref = s_Daylight;
	float fixed;
	if ( !sky || !sky->IsActive() || !DeferredBakedParticleCoverage( p, fixed )
		|| fixed > 0.999f || s_BakedDirection.z <= 0.0f || s_BakedSun < 0.18f
		|| !r_deferred_baked_profile.GetInt() || r_deferred_map_light.GetFloat() <= 0.0f )
		return;

	const Vector dir = sky->GetSunDir();
	const bool oldKey = PlumeSeesSun( p, s_BakedDirection );
	const bool liveKey = ref.blend > 0.0f && PlumeSeesSun( p, dir );
	if ( !oldKey && !liveKey )
		return;

	// The unobstructed jet in rpm_lab_layers receives about one third
	// of the VRAD key through GetLightForPoint. Limit this estimate by the local
	// sky-light floor and keep the measured lamp contribution intact.
	// The particle manager subsequently applies its display-space gain.
	// Compensate the live key here so the cloud cover is not applied twice.
	const float gain = clamp( sky->GetParticleLightScale(), 0.1f, 1.0f );
	const float live = liveKey ? ref.blend / ( 3.0f * gain ) : 0.0f;
	for ( int c = 0; c < 3; ++c )
	{
		const float old = oldKey ? Min( ref.sun[c] / 3.0f, Max( 0.0f, light[c] - 0.45f * ref.sky[c] ) ) : 0.0f;
		light[c] += ( 1.0f - fixed ) * ( live * ref.matchedSun[c] - old );
	}
}

// Legacy probe files combine lamp and window bounce in the same SH
// layer. Estimate the window share once, on upload. The two volume
// grids use different origins and spacings. Keep probes outside the
// window field unchanged, including probes in sealed rooms.
float DeferredWindowProbeFraction( const Vector &p )
{
	if ( !s_Field.daylight || s_Atlas.daylight.Count() != SLICE * DEPTH )
		return 0.0f;
	float sky = 0.0f;
	const float fixed = LampCoverage( p, &sky );
	return SimpleSplineRemapValClamped( sky, 0.015f, 0.38f, 0.0f, 1.0f ) * ( 1.0f - fixed );
}

void DeferredBuildAmbientField( const Vector &mins, const Vector &maxs, const int *dims, const color32 *layers )
{
	if ( !layers || !mins.IsValid() || !maxs.IsValid() )
		return;
	for ( int k = 0; k < 3; ++k )
	{
		if ( dims[k] < 2 || dims[k] > ( k == 2 ? 16 : 48 ) || maxs[k] - mins[k] < 1.0f )
			return;
	}
	for ( int k = 0; k < 3; ++k )
	{
		s_Field.gridOrigin[k] = mins[k];
		s_Field.gridMax[k] = (float)( dims[k] - 1 );
		s_Field.gridScale[k] = s_Field.gridMax[k] / ( maxs[k] - mins[k] );
	}
	const int width = CIndirectAtlas::W;
	const int height = CIndirectAtlas::H;
	s_Indirect.texels.SetCount( width * height );
	V_memset( s_Indirect.texels.Base(), 0, width * height * sizeof( color32 ) );
	COMPILE_TIME_ASSERT( FPLUS_GI_TOD_SLOTS == 8 );
	for ( int slot = 0; slot <= FPLUS_GI_TOD_SLOTS; ++slot )
	{
		const int tx = ( slot == 8 ? 4 : slot % 4 ) * CIndirectAtlas::TILE;
		const int ty = ( slot == 8 ? 0 : slot / 4 ) * CIndirectAtlas::TILE;
		for ( int z = 0; z < dims[2]; ++z )
		for ( int y = 0; y < dims[1]; ++y )
		{
			const int sx = tx + ( z % 4 ) * CIndirectAtlas::STRIDE;
			const int sy = ty + ( z / 4 ) * CIndirectAtlas::STRIDE + y;
			V_memcpy( s_Indirect.texels.Base() + sy * width + sx, layers, dims[0] * sizeof( color32 ) );
			layers += dims[0];
		}
	}
	// Explicit rebake during play. Keep the texture identity stable
	// for outstanding material commands, replace the contents once.
	if ( s_IndirectTexture.IsValid() )
	{
		s_IndirectTexture->Download();
		Msg( "[deferred] Updated .fpgi: %dx%dx%d cells, 7 hours + overcast + fixed lights\n", dims[0], dims[1], dims[2] );
		return;
	}
	ITexture *tex = materials->CreateProceduralTexture( "_rt_hl2rpm_timegi", TEXTURE_GROUP_OTHER,
		width, height, IMAGE_FORMAT_RGBA8888,
		TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_PROCEDURAL );
	if ( !tex || tex->IsError() )
	{
		if ( tex ) tex->DecrementReferenceCount();
		s_Indirect.texels.Purge();
		return;
	}
	tex->SetTextureRegenerator( &s_Indirect );
	tex->Download();
	s_IndirectTexture.Init( tex );
	tex->DecrementReferenceCount();
	s_Field.irradiance = s_IndirectTexture;
	Msg( "[deferred] .fpgi: %dx%dx%d cells, 7 hours + overcast + fixed lights, 2 MiB\n", dims[0], dims[1], dims[2] );
}

void DeferredInspectLightmaps( DeferredInspection &out )
{
	out.split = s_Field.scale.w < 0.0f;
	out.baked = DeferredMapUsesLightmaps();
	out.hasField = s_Field.irradiance != NULL;
	out.field = out.hasField && r_deferred_probe_gi.GetFloat() > 0.0f;
}

// A dim light_environment can describe a moonlit street. Treating those
// baked luxels as a noon reference and dimming them a second time makes
// buildings nearly black. Use the BSP's own linear sun power to distinguish
// low-light bakes from a daytime map which is currently being played at night.
static float AuthoredWeight()
{
	const int mode = r_deferred_baked_profile.GetInt();
	if ( !mode || s_Field.scale.w < 0 || !DeferredMapUsesLightmaps() )
		return 0.0f;
	if ( mode == 2 || s_Field.origin.w <= 0.0f )
		return 1.0f;
	const CEnvWeather *entity = GetWeatherEntity();
	if ( entity && ( SkyProfile_Get( entity->GetSkyProfile() ).uFlags & SKYPROF_STATIC_INTERIOR ) )
		return 1.0f;
	const C_WeatherSystem *sky = GetWeatherSystem();
	if ( !sky || !sky->IsActive() )
		return 1.0f;
	const float dim = clamp( ( 0.50f - s_BakedSun ) / 0.32f, 0.0f, 1.0f );
	const float native = sky->GetEffectiveSkyProfileWeight();
	const float night = clamp( sky->GetNightFactor(), 0.0f, 1.0f );
	const float lowLight = dim * dim * ( 3.0f - 2.0f * dim ) * Max( native, night );
	if ( native <= 0.0f || night > 0.0f || s_BakedDirection.z <= 0.0f )
		return lowLight;
	// A clock match alone allows shadows to disagree. Fade out the
	// map's fine detail as its light direction leaves the live CSM.
	const float cosine = DotProduct( sky->GetSunDir(), s_BakedDirection );
	const float fit = clamp( ( cosine - 0.998629535f ) / 0.001370465f, 0.0f, 1.0f );
	return Max( lowLight, r_deferred_baked_day.GetFloat() * native * fit * fit * ( 3.0f - 2.0f * fit ) );
}

// light_environment is stored in display RGB. VRAD has already applied
// its gamma, per-map HDR scales and any _lightHDR / _ambientHDR overrides.
// Only retarget the radiometry of a converted daylight controller. Weather
// still owns the sun path, changing cloud cover, twilight and the moon.
void DeferredMatchMapLight( lightData_Global_t &light )
{
	MapDaylight &ref = s_Daylight;
	ref.blend = 0;
	const C_WeatherSystem *weather = GetWeatherSystem();
	CDeferredLightGlobal *source = GetGlobalLight();
	if ( !source || !light.bEnabled || !DeferredMapUsesLightmaps() || !r_deferred_baked_profile.GetInt() ||
		!weather || !weather->IsActive() || ref.sky.LengthSqr() < 0.00001f || s_BakedDirection.z <= 0 )
		return;

	const float sun = SimpleSplineRemapValClamped( s_BakedSun, 0.18f, 0.50f, 0.0f, 1.0f );
	const float day = SimpleSplineRemapValClamped( weather->GetSunDir().z, 0.035f, 0.235f, 0.0f, 1.0f );
	ref.blend = r_deferred_map_light.GetFloat() * sun * day;
	ref.originalSun = light.diff.AsVector3D();
	ref.originalSky = light.ambh.AsVector3D();
	const Vector baseSun = source->GetColor_Diffuse();
	const WeatherParams_t &conditions = weather->GetParams();
	const Vector luma( 0.2126f, 0.7152f, 0.0722f );
	const float skyLuma = DotProduct( ref.sky, luma );
	const float direct = r_deferred_map_direct.GetFloat();
	const float diffuse = r_deferred_map_diffuse.GetFloat() * clamp( conditions.flAmbientIntensity, 0.25f, 1.6f );
	const float gray = clamp( conditions.flAmbientDesaturation - 0.25f, 0.0f, 0.7f );
	for ( int i = 0; i < 3; ++i )
	{
		// Keep attenuation from the live sun angle and weather. Never
		// restore a beam that the overcast or night controller disabled.
		const float ratio = baseSun[i] > 0.001f ? clamp( ref.sun[i] * direct / baseSun[i], 0.0f, 2.5f ) : 1.0f;
		const float high = Lerp( gray, ref.sky[i], skyLuma ) * diffuse;
		const float low = Lerp( 0.44f, high, skyLuma * diffuse ) * 0.44f;
		light.diff[i] *= Lerp( ref.blend, 1.0f, ratio );
		light.ambh[i] = Lerp( ref.blend, light.ambh[i], high );
		light.ambl[i] = Lerp( ref.blend, light.ambl[i], low );
	}
	ref.matchedSun = light.diff.AsVector3D();
	ref.matchedSky = light.ambh.AsVector3D();
}

CON_COMMAND( r_deferred_bake_info, "Compare the BSP sun with live lighting and print the baked reference weight." )
{
	const C_WeatherSystem *weather = GetWeatherSystem();
	const Vector live = weather && weather->IsActive() ? weather->GetSunDir() : vec3_origin;
	const bool direction = live.LengthSqr() > 0.01f && s_BakedDirection.LengthSqr() > 0.01f;
	const float delta = direction ? RAD2DEG( acosf( clamp( DotProduct( live, s_BakedDirection ), -1.0f, 1.0f ) ) ) : -1;
	Msg( "[bake] vrad=%d split=%d probes=%d reference=%.3f sun=%.3f delta=%.2f map=(%.3f %.3f %.3f) live=(%.3f %.3f %.3f)\n",
		(int)DeferredMapUsesLightmaps(), (int)( s_Field.scale.w < 0 ), (int)( s_Field.irradiance != NULL ),
		AuthoredWeight(), s_BakedSun, delta, s_BakedDirection.x, s_BakedDirection.y, s_BakedDirection.z,
		live.x, live.y, live.z );
	const MapDaylight &ref = s_Daylight;
	Msg( "[bake] daylight=%.3f BSP sun=(%.3f %.3f %.3f) sky=(%.3f %.3f %.3f)\n", ref.blend, XYZ( ref.sun ), XYZ( ref.sky ) );
	Msg( "[bake] live sun=(%.3f %.3f %.3f) sky=(%.3f %.3f %.3f) matched sun=(%.3f %.3f %.3f) sky=(%.3f %.3f %.3f)\n",
		XYZ( ref.originalSun ), XYZ( ref.originalSky ), XYZ( ref.matchedSun ), XYZ( ref.matchedSky ) );
}

const deferredBakeField_t &DeferredGetBakeField()
{
	s_Field.authored = AuthoredWeight();
	s_Field.viewLobe.w = DotProduct( s_Daylight.sky, Vector( 0.2126f, 0.7152f, 0.0722f ) );
	s_Field.gridMax.w = 0;
	if ( s_Field.irradiance && r_deferred_probe_gi.GetFloat() > 0.0f )
	{
		CEnvTimecycle *clock = GetTimecycle();
		const float hour = clock ? clock->GetTimeOfDayHours() : 12.0f;
		int a, b;
		PickGIBracketSlots( hour, a, b, s_Field.gridOrigin.w );
		s_Field.timeSlots.Init( ( a % 4 ) * 192, ( a / 4 ) * 192, ( b % 4 ) * 192, ( b / 4 ) * 192 );
		const C_WeatherSystem *weather = GetWeatherSystem();
		const float overcast = weather && weather->IsActive() ? 1.0f - weather->GetParams().flSunIntensity : 0.0f;
		// Overcast is a noon solution. Never blend it into twilight or night.
		const float day = clamp( ( 6.4f - fabsf( hour - 12.0f ) ) * 0.45f, 0.0f, 1.0f );
		s_Field.gridScale.w = clamp( overcast * day, 0.0f, 1.0f );
		s_Field.gridMax.w = r_deferred_probe_gi.GetFloat();
	}
	return s_Field;
}

void DeferredUseSplitBake()
{
	DeferredReleaseBakeField();
	// VRAD stores fixed, diffuse sky and direct sun in separate styles.
	// No approximate lamp mask is needed on these maps.
	s_Field.scale.w = -1.0f;
	Msg( "[deferred] Split VRAD lightmaps active\n" );
}

void DeferredBuildBakeField( const dworldlight_t *lights, int count,
	const DeferredDaylightSource_t *windows, int windowCount, bool convertedEnvironment )
{
	DeferredReleaseBakeField();
	CUtlVector<Lamp_t> lamps;
	Vector mins( FLT_MAX, FLT_MAX, FLT_MAX ), maxs = -mins;
	auto includeSource = [&]( const Lamp_t &lamp )
	{
		lamps.AddToTail( lamp );
		for ( int k = 0; k < 3; ++k )
		{
			// Do not grow the virtual sky above a vertical window by
			// its horizontal lighting range. Large empty extents made a
			// single Z slice cover both sides of an interior ceiling.
			float range = lamp.radius;
			if ( lamp.paneArea > 0 && k == 2 && fabsf( lamp.axis.z ) < 0.5f )
				range = Min( range, 272.0f );
			mins[k] = Min( mins[k], lamp.origin[k] - range );
			maxs[k] = Max( maxs[k], lamp.origin[k] + range );
		}
	};
	for ( int i = 0; i < count; ++i )
	{
		const dworldlight_t &light = lights[i];
		if ( light.type == emit_skylight )
		{
			const float strength = Max( light.intensity.x, Max( light.intensity.y, light.intensity.z ) );
			if ( light.intensity.IsValid() && IsFinite( strength ) && strength > s_BakedSun )
			{
				s_BakedSun = strength;
				if ( convertedEnvironment )
					s_Daylight.sun = light.intensity;
				s_BakedDirection = -light.normal;
				VectorNormalize( s_BakedDirection );
			}
		}
		if ( convertedEnvironment && light.type == emit_skyambient && light.intensity.IsValid()
			&& light.intensity.LengthSqr() > s_Daylight.sky.LengthSqr() )
		{
			for ( int channel = 0; channel < 3; ++channel )
				s_Daylight.sky[channel] = clamp( light.intensity[channel], 0.0f, 2.0f );
		}
		if ( light.type == emit_skylight || light.type == emit_skyambient )
		{
			// Peak exterior energy on the map. Zero is reserved for maps
			// with no sky source (preserve their authored indoor light).
			const float peak = Max( light.intensity.x, Max( light.intensity.y, light.intensity.z ) );
			if ( IsFinite( peak ) )
				s_Field.origin.w = Max( s_Field.origin.w, Max( 0.0001f, peak ) );
		}
		Lamp_t lamp;
		if ( MakeLamp( light, lamp ) )
			includeSource( lamp );
	}

	// A window illuminates a much wider area than an emissive patch on
	// it. Integrate a diffuse estimate once on map load. Use the same
	// wall visibility as lamps, with a separate atlas channel.
	const int lampCount = lamps.Count();
	for ( int i = 0; i < windowCount; ++i )
	{
		const DeferredDaylightSource_t &pane = windows[i];
		Lamp_t source = {};
		source.origin = pane.center;
		source.axis = pane.normal;
		source.paneArea = pane.area;
		source.radius = clamp( 370.0f + 5.4f * sqrtf( source.paneArea ), 450.0f, 1320.0f );
		source.surface = true;
		includeSource( source );
	}

	// Pure interior: leave all of VRAD intact. Pure sunlight: modulate
	// the whole bake. Neither case needs a texture.
	if ( !lamps.Count() || s_Field.origin.w == 0 )
		return;

	Vector cell;
	const int dims[3] = { WIDTH, WIDTH, DEPTH };
	for ( int k = 0; k < 3; ++k )
	{
		cell[k] = Max( 24.0f, ( maxs[k] - mins[k] ) / ( dims[k] - 3 ) );
		s_Field.scale[k] = 1.0f / cell[k];
		mins[k] -= cell[k];
		s_Field.origin[k] = mins[k];
	}
	s_Atlas.voxels.SetCount( SLICE * DEPTH );
	V_memset( s_Atlas.voxels.Base(), 0, SLICE * DEPTH );
	if ( windowCount )
	{
		s_Atlas.daylight.SetCount( SLICE * DEPTH );
		V_memset( s_Atlas.daylight.Base(), 0, SLICE * DEPTH );
	}
	// Keep the sum in linear units until every source has contributed.
	// Preserve the two slices in RG. BA hold the radiometric estimate
	// for the same slices, so this needs no additional texture fetch.
	CUtlVector<float> sum;
	sum.SetCount( SLICE * DEPTH );
	V_memset( sum.Base(), 0, sum.Count() * sizeof( float ) );
	int budget = 32 * 1024 * 1024;
	const double start = Plat_FloatTime();
	const float spacing = Min( cell.x, Min( cell.y, cell.z ) );
	const int maxResolution = r_deferred_baked_occlusion.GetBool()
		? Min( 32, (int)sqrtf( 128000.0f / lamps.Count() ) ) : 0;
	CLampVisibility visibility;
	s_Field.scale.w = maxResolution >= 4 ? 0.56f : 0.0f;
	for ( int i = 0; i < lamps.Count(); ++i )
	{
		const Lamp_t &lamp = lamps[i];
		int lo[3], hi[3];
		int area = 1;
		for ( int k = 0; k < 3; ++k )
		{
			lo[k] = Max( 1, (int)( ( lamp.origin[k] - lamp.radius - mins[k] ) / cell[k] ) );
			hi[k] = Min( dims[k] - 2, (int)( ( lamp.origin[k] + lamp.radius - mins[k] ) / cell[k] ) );
			area *= hi[k] - lo[k] + 1;
		}
		// Bound level-load work on malformed or unusually dense maps.
		// Incomplete data must not switch off half the lights at night.
		if ( ( budget -= area ) < 0 )
		{
			DeferredReleaseBakeField();
			Warning( "[deferred] using unscaled VRAD for dense lamp field\n" );
			return;
		}
		visibility.Build( lamp, spacing, maxResolution );
		for ( int z = lo[2]; z <= hi[2]; ++z )
		for ( int y = lo[1]; y <= hi[1]; ++y )
		{
			Vector v = mins + Vector( cell.x * lo[0], cell.y * y, cell.z * z ) - lamp.origin;
			unsigned char *dst = s_Atlas.voxels.Base() + SLICE * z + WIDTH * y;
			float *energy = sum.Base() + SLICE * z + WIDTH * y;
			for ( int x = lo[0]; x <= hi[0]; ++x, v.x += cell.x )
			{
				if ( ( lamp.paneArea == 0 && dst[x] == 255 && energy[x] >= 4.0f ) || v.LengthSqr() >= lamp.radius * lamp.radius )
					continue;
				const float distance = v.Length();
				const float edge = clamp( 1.75f * ( 1.0f - distance / lamp.radius ), 0.0f, 1.0f );
				const float cosine = DotProduct( v, lamp.axis ) / Max( distance, 1.0f );
				const float spill = clamp( ( cosine - lamp.cone ) * 1.5f + 0.86f, 0.0f, 1.0f );
				const float visible = visibility.Sample( v, distance );
				const float fade = edge * edge * ( 3.0f - 2.0f * edge );
				if ( lamp.paneArea > 0 )
				{
					// Projected area with finite near-field brightness. No
					// penetration allowance through walls for a pane.
					const float solid = lamp.paneArea / ( lamp.paneArea + 0.155f * distance * distance );
					const float trans = Max( 0.0f, ( visible - 0.03f ) * ( 1.0f / 0.97f ) );
					const float weight = solid * fade * trans * clamp( cosine + 0.20f, 0.0f, 1.0f );
					byte &sky = s_Atlas.daylight[SLICE * z + WIDTH * y + x];
					sky += (byte)( ( 255 - sky ) * weight + 0.5f );
					continue;
				}
				const float spillVisibility = windowCount ? Max( 0.0f, ( visible - 0.03f ) * ( 1.0f / 0.97f ) ) : visible;
				const float coverage = spillVisibility * fade *
					Lerp( clamp( distance / 140.0f, 0.0f, 1.0f ), 1.0f, 0.12f + 0.88f * spill );
				dst[x] += (unsigned char)( ( 255 - dst[x] ) * coverage + 0.5f );
				float angular = 1.0f;
				if ( lamp.surface )
					angular = clamp( cosine, 0.0f, 1.0f );
				else if ( lamp.stop > -1.0f && cosine < lamp.stop )
				{
					angular = clamp( ( cosine - lamp.cone ) / Max( 0.001f, lamp.stop - lamp.cone ), 0.0f, 1.0f );
					if ( lamp.exponent != 1.0f )
						angular = powf( angular, lamp.exponent );
				}

				const float range = Max( 12.0f, distance );
				const float denom = lamp.constant + range * ( lamp.linear + range * lamp.quadratic );
				// Visibility contains a deliberate 3% penumbra for interior
				// bounce. Do not count it as direct light in the open.
				const float direct = Max( 0.0f, ( visible - 0.03f ) * ( 1.0f / 0.97f ) );
				energy[x] += direct * angular * fade * lamp.intensity / Max( 1.0f, denom );
			}
		}
	}
	s_Atlas.power.SetCount( sum.Count() );
	for ( int i = 0; i < sum.Count(); ++i )
	{
		if ( windowCount )
		{
			// Coverage alone can claim sunlit luxels through adjoining
			// rooms. Require actual local flux to preserve their warmth.
			const float local = clamp( sum[i] * 36.0f, 0.0f, 1.0f );
			s_Atlas.voxels[i] = (byte)( s_Atlas.voxels[i] * local + 0.5f );
		}
		s_Atlas.power[i] = (unsigned char)( 127.5f * sqrtf( Min( 4.0f, sum[i] ) ) + 0.5f );
	}
	sum.Purge();
	if ( visibility.RayCount() )
		Msg( "[deferred] VRAD lamp visibility: %d traces in %.1f ms\n", visibility.RayCount(), 1000.0 * ( Plat_FloatTime() - start ) );
	ITexture *tex = materials->CreateProceduralTexture( "_rt_hl2rpm_lampfield", TEXTURE_GROUP_OTHER,
		WIDTH * COLUMNS, WIDTH * ( DEPTH / COLUMNS ), IMAGE_FORMAT_RGBA8888,
		TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_PROCEDURAL );
	if ( !tex || tex->IsError() )
	{
		if ( tex ) tex->DecrementReferenceCount();
		DeferredReleaseBakeField();
		return;
	}
	tex->SetTextureRegenerator( &s_Atlas );
	tex->Download();
	s_Texture.Init( tex );
	tex->DecrementReferenceCount();
	s_Field.texture = s_Texture;
	s_Field.daylight = windowCount > 0;
	Msg( "[deferred] VRAD lamp field: %d sources, %d window faces, cell %.0f x %.0f x %.0f\n", lampCount, windowCount, cell.x, cell.y, cell.z );
}
