// Optional map-authored backgrounds for deferred shading. Assemble the
// installed VTF faces into D3D cubemaps once per family. No Steam assets
// are unpacked to disk. Time/weather only change three bindings & weights.
#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/skybox_presets.h"
#include "deferred/deferred_sky_art.h"
#include "weather/c_weather_system.h"
#include "timecycle/env_timecycle.h"
#include "materialsystem/itexture.h"
#include "materialsystem/imaterialsystem.h"
#include "vtf/vtf.h"
#include "bitmap/imageformat.h"
#include "tier1/utlbuffer.h"
#include "filesystem.h"
#include "tier1/KeyValues.h"
#include "mathlib/compressed_vector.h"
#include "tier0/memdbgon.h"

static ConVar r_deferred_sky_style( "r_deferred_sky_style", "0", FCVAR_ARCHIVE,
	"0: procedural clouds. 1: native sky at the original hour, then procedural. 2: painted 24h sky family.", true, 0, true, 2 );
static ConVar r_deferred_map_sky_luma( "r_deferred_map_sky_luma", "0.85", 0,
	"Match cloud brightness to the source sky while the original profile is active.", true, 0, true, 1 );
static ConVar r_deferred_map_palette( "r_deferred_map_palette", "0.9", 0,
	"Transfer the map sky's broad colour gradients to moving clouds around its reference hour.", true, 0, true, 1 );
static ConVar r_deferred_sky_art_hdr( "r_deferred_sky_art_hdr", "1", 0,
	"Prefer all six original RGBS/half-float sky faces if present. Otherwise use the LDR family." );
static ConVar r_deferred_sky_art_gain( "r_deferred_sky_art_gain", "1", FCVAR_ARCHIVE,
	"Exposure multiplier for map-authored sky textures only.", true, 0.1f, true, 4.0f );

namespace
{
enum { SIZE = 512, FACE_SIZE = SIZE * SIZE };

// Source conventions for the six skybox VTFs and the samplerCUBE
// convention in ps_3_0 differ. Transpose/flip at upload, never per pixel.
static const char *const suffix[] = { "rt", "lf", "bk", "ft", "up", "dn" };
// DX9 can filter our three sRGB samplers together with the same state.
// Pack the scale into A (RGBS) for both compressed and float source
// images. Do the transfer on load, not every frame. One cube = 6 MiB.
struct SkyEncoding
{
	unsigned char table[4097];
	SkyEncoding()
	{
		for ( int i = 0; i <= 4096; ++i )
		{
			const float f = i / 4096.0f;
			const float srgb = f < 0.0031308f ? 12.92f * f : 1.055f * powf( f, 1.0f / 2.4f ) - 0.055f;
			table[i] = (unsigned char)( srgb * 255.0f + 0.5f );
		}
	}

	unsigned char Channel( float f ) const
	{
		return table[(int)( clamp( f, 0.0f, 1.0f ) * 4096.0f + 0.5f )];
	}
	void PackHalf( const float16 *f, color32 &c ) const
	{
		float v[3];
		for ( int i = 0; i < 3; ++i )
		{
			const float channel = f[i].GetFloat();
			v[i] = IsFinite( channel ) ? clamp( channel, 0.0f, 8.0f ) : 0.0f;
		}
		const float high = Max( v[0], Max( v[1], v[2] ) );
		c.a = (unsigned char)Max( 1.0f, ceilf( high * ( 255.0f / 8.0f ) ) );
		const float inv = ( 255.0f / 8.0f ) / c.a;
		c.r = Channel( v[0] * inv );
		c.g = Channel( v[1] * inv );
		c.b = Channel( v[2] * inv );
	}
};

enum { GUIDE_SIZE = 32, LATITUDE = 16, AZIMUTH = 64 };
static Vector GuideRay( int face, float u, float v )
{
	switch ( face )
	{
		case 0: return Vector(  1, -v, -u );
		case 1: return Vector( -1, -v,  u );
		case 2: return Vector(  u,  1,  v );
		case 3: return Vector(  u, -1, -v );
		case 4: return Vector(  u, -v,  1 );
		default: return Vector( -u, -v, -1 );
	}
}

static int GuideSample( const Vector &dir )
{
	// Inverse of GuideRay. The samples here never go below the horizon.
	const float x = fabsf( dir.x ), y = fabsf( dir.y );
	int face;
	float u, v;
	if ( x >= y && x >= dir.z )
	{
		face = dir.x >= 0 ? 0 : 1;
		u = -dir.z / dir.x;
		v = -dir.y / x;
	}
	else if ( y >= dir.z )
	{
		face = dir.y >= 0 ? 2 : 3;
		u = dir.x / y;
		v = dir.z / dir.y;
	}
	else
	{
		face = 4;
		u = dir.x / dir.z;
		v = -dir.y / dir.z;
	}
	const int sx = clamp( (int)( ( u + 1.0f ) * ( SIZE / 2 ) ), 0, (int)SIZE - 1 );
	const int sy = clamp( (int)( ( v + 1.0f ) * ( SIZE / 2 ) ), 0, (int)SIZE - 1 );
	return face * FACE_SIZE + sy * SIZE + sx;
}

// The guide is a low order fit to 17 rings of 64 samples. Resolve these
// indices first, then decode only the samples on the current VTF face.
// All five upper faces share a single compact array of 1,088 colours.
enum { GUIDE_TAPS = ( LATITUDE + 1 ) * AZIMUTH };
struct GuideLayout
{
	int address[GUIDE_TAPS];
	GuideLayout()
	{
		for ( int i = 0; i <= LATITUDE; ++i )
			for ( int j = 0; j < AZIMUTH; ++j )
			{
				float s, c;
				SinCos( ( j + 0.25f ) * ( 2.0f * M_PI_F / AZIMUTH ), &s, &c );
				const float z = clamp( Square( ( i + ( j % 4 - 1.5f ) * 0.20f ) / LATITUDE ), 0.003f, 1.0f );
				const float r = sqrtf( 1.0f - z * z );
				address[i * AZIMUTH + j] = GuideSample( Vector( c * r, s * r, z ) );
			}
	}
};

static const GuideLayout &GetGuideLayout()
{
	static const GuideLayout lookup;
	return lookup;
}

static int FaceSourceIndex( int face, int at, const int *sx, const int *sy, int w )
{
	const int x = at % SIZE;
	const int y = at / SIZE;
	int u = y, v = x;
	switch ( face )
	{
	case 1: u = SIZE - 1 - y; v = SIZE - 1 - x; break;
	case 2: u = x; v = SIZE - 1 - y; break;
	case 3: u = SIZE - 1 - x; v = y; break;
	}
	return sy[v] * w + sx[u];
}

static bool ReadSkyFace( const char *base, int face, color32 *dest, bool hdr, bool palette )
{
	if ( !base || !*base || V_strstr( base, ".." ) || strpbrk( base, "/\\:" ) )
		return false;

	// Original Source side faces often end at the horizon, with
	// "$basetexturetransform" "center 0 0 scale 1 2 ...". Full-square
	// painted variants and caps must keep their own scale.
	char path[MAX_PATH];
	V_snprintf( path, sizeof( path ), "materials/skybox/%s%s%s.vmt", base, hdr ? "_hdr" : "", suffix[face] );
	const bool hasMaterial = filesystem->FileExists( path, "GAME" );
	if ( hdr && !hasMaterial )
		return false;
	float scaleX = 1.0f, scaleY = 1.0f;
	bool rgbs = false, halfFloat = false;
	KeyValues *vmt = new KeyValues( "sky" );
	if ( hasMaterial && vmt->LoadFromFile( filesystem, path, "GAME" ) )
	{
		const char *transform = vmt->GetString( "$basetexturetransform" );
		const char *scale = V_stristr( transform, "scale" );
		float u, v;
		if ( scale && sscanf( scale + 5, "%f %f", &u, &v ) == 2 && u > 0 && u <= 16 && v > 0 && v <= 16 )
		{
			scaleX = u;
			scaleY = v;
		}
		rgbs = hdr && *vmt->GetString( "$hdrcompressedtexture" );
		halfFloat = hdr && *vmt->GetString( "$hdrbasetexture" );
	}
	vmt->deleteThis();
	if ( hdr && !rgbs && !halfFloat )
		return false;
	V_snprintf( path, sizeof( path ), "materials/skybox/%s%s%s.vtf", base, hdr ? "_hdr" : "", suffix[face] );
	CUtlBuffer bytes;
	if ( !filesystem->ReadFile( path, "GAME", bytes ) )
		return false;
	IVTFTexture *source = CreateVTFTexture();
	if ( !source )
		return false;
	static const SkyEncoding encoding;
	CUtlVector<color32> rgba;
	int w = 0, h = 0;
	bool ok = source->Unserialize( bytes ) && source->Depth() == 1 && !source->IsCubeMap();
	if ( ok )
	{
		int m = 0, d;
		source->ComputeMipLevelDimensions( 0, &w, &h, &d );
		while ( m + 1 < source->MipCount() && w * scaleX >= 2 * SIZE && h * scaleY >= 2 * SIZE )
			source->ComputeMipLevelDimensions( ++m, &w, &h, &d );
		ok = w > 0 && h > 0 && w <= 4096 && h <= 4096;
		if ( ok )
		{
			const unsigned char *raw = source->ImageData( 0, 0, m );
			const bool half = hdr && source->Format() == IMAGE_FORMAT_RGBA16161616F;
			const bool direct = source->Format() == IMAGE_FORMAT_RGBA8888;
			const bool bgra = source->Format() == IMAGE_FORMAT_BGRA8888;
			ok = raw && ( !hdr || rgbs || half );
			if ( ok && !half && !direct && !bgra )
			{
				// Compressed and uncommon source formats use the SDK decoder.
				rgba.SetCount( w * h );
				ok = ImageLoader::ConvertImageFormat( raw, source->Format(),
					(unsigned char *)rgba.Base(), IMAGE_FORMAT_RGBA8888, w, h );
				raw = (const unsigned char *)rgba.Base();
			}
			if ( ok )
			{
				int sx[SIZE], sy[SIZE];
				for ( int i = 0; i < SIZE; ++i )
				{
					const float p = ( i + 0.5f ) * ( 1.0f / SIZE );
					sx[i] = Min( w - 1, (int)( p * w * scaleX ) );
					sy[i] = Min( h - 1, (int)( p * h * scaleY ) );
				}
				const int *lookup = palette ? GetGuideLayout().address : NULL;
				const int count = palette ? GUIDE_TAPS : FACE_SIZE;
				for ( int i = 0; i < count; ++i )
				{
					const int at = lookup ? lookup[i] - face * FACE_SIZE : i;
					if ( (unsigned)at >= (unsigned)FACE_SIZE )
						continue;
					const int offset = FaceSourceIndex( face, at, sx, sy, w );
					color32 &pixel = dest[i];
					if ( half )
					{
						encoding.PackHalf( ( (const float16 *)raw ) + 4 * offset, pixel );
						continue;
					}
					const unsigned char *p = raw + 4 * offset;
					pixel.r = p[bgra ? 2 : 0];
					pixel.g = p[1];
					pixel.b = p[bgra ? 0 : 2];
					pixel.a = hdr ? p[3] : 255;
					if ( rgbs )
					{
						pixel.r = encoding.Channel( pixel.r / 255.0f );
						pixel.g = encoding.Channel( pixel.g / 255.0f );
						pixel.b = encoding.Channel( pixel.b / 255.0f );
					}
				}
			}
		}
	}
	DestroyVTFTexture( source );
	return ok;
}

static void BuildSkyGuide( CUtlVector<color32> &rgba, float range )
{
	// Average with a positive angular kernel. A single azimuthal harmonic
	// let the sun lift the opposite side of an overcast sky and could
	// undershoot below zero. Only this tiny cube is used during rendering.
	Vector samples[GUIDE_TAPS];
	float sine[AZIMUTH], cosine[AZIMUTH];
	for ( int j = 0; j < AZIMUTH; ++j )
		SinCos( ( j + 0.25f ) * ( 2.0f * M_PI_F / AZIMUTH ), &sine[j], &cosine[j] );
	static const SkyEncoding encoding;
	float linear[256];
	for ( int i = 0; i < 256; ++i )
	{
		const float v = i / 255.0f;
		linear[i] = v <= 0.04045f ? v / 12.92f : powf( ( v + 0.055f ) / 1.055f, 2.4f );
	}
	// More samples near the horizon, where the colour changes fastest.
	for ( int i = 0; i <= LATITUDE; ++i )
	{
		for ( int j = 0; j < AZIMUTH; ++j )
		{
			const color32 &src = rgba[i * AZIMUTH + j];
			Vector col( linear[src.r], linear[src.g], linear[src.b] );
			col *= src.a * ( range / 255.0f );
			const float peak = Max( col.x, Max( col.y, col.z ) );
			if ( peak > 2.0f )
				col *= 2.0f / peak;
			samples[i * AZIMUTH + j] = col;
		}
	}
	CUtlVector<color32> guide;
	guide.SetCount( 6 * GUIDE_SIZE * GUIDE_SIZE );
	for ( int i = 0; i < guide.Count(); ++i )
	{
		const float u = ( i % GUIDE_SIZE + 0.5f ) * ( 2.0f / GUIDE_SIZE ) - 1.0f;
		const float v = ( i / GUIDE_SIZE % GUIDE_SIZE + 0.5f ) * ( 2.0f / GUIDE_SIZE ) - 1.0f;
		Vector ray = GuideRay( i / ( GUIDE_SIZE * GUIDE_SIZE ), u, v );
		VectorNormalize( ray );
		const float t = sqrtf( clamp( ray.z, 0.0f, 1.0f ) ) * LATITUDE;
		const int lo = Min( (int)t, (int)LATITUDE - 1 );
		// Continue the horizon below z=0. Above it the width gradually
		// grows towards the pole, where every longitude has equal weight.
		if ( ray.z < 0.0f )
		{
			ray.z = 0.0f;
			VectorNormalize( ray );
		}
		const float radius = sqrtf( ray.x * ray.x + ray.y * ray.y );
		const Vector *lower = samples + lo * AZIMUTH;
		const Vector *upper = lower + AZIMUTH;
		Vector a( 0, 0, 0 ), b( 0, 0, 0 );
		float weightSum = 0.0f;
		for ( int j = 0; j < AZIMUTH; ++j )
		{
			const float d = ray.x * cosine[j] + ray.y * sine[j];
			const float w = 1.0f - 0.5f * ( radius - d );
			const float w4 = Square( Square( w ) );
			const float weight = Square( Square( w4 ) );
			a += lower[j] * weight;
			b += upper[j] * weight;
			weightSum += weight;
		}
		const Vector value = Lerp( t - lo, a, b ) * ( 1.0f / weightSum );
		guide[i].r = encoding.Channel( value.x * 0.5f );
		guide[i].g = encoding.Channel( value.y * 0.5f );
		guide[i].b = encoding.Channel( value.z * 0.5f );
		guide[i].a = 255;
	}
	rgba.Swap( guide );
}

class CArtCube : public ITextureRegenerator
{
public:
	CArtCube() : uploaded( false ), sourceHDR( false ), range( 1 ), edge( SIZE ) {}
	CTextureReference texture;
	CUtlVector<color32> texels;
	bool uploaded, sourceHDR;
	float range;
	int edge;

	void Release() OVERRIDE {}
	void RegenerateTextureBits( ITexture *, IVTFTexture *out, Rect_t * ) OVERRIDE
	{
		if ( texels.Count() != 6 * edge * edge || out->FaceCount() < 6 || out->Width() != edge || out->Height() != edge )
			return;
		for ( int face = 0; face < 6; ++face )
			if ( !ImageLoader::ConvertImageFormat( (unsigned char *)( texels.Base() + face * edge * edge ),
				IMAGE_FORMAT_RGBA8888, out->ImageData( 0, face, 0 ), out->Format(), edge, edge ) )
				return;
		uploaded = true;
	}

	bool ReadFaces( const char *base, bool hdr, bool palette )
	{
		for ( int face = 0; face < ( palette ? 5 : 6 ); ++face )
			if ( !ReadSkyFace( base, face, texels.Base() + ( palette ? 0 : face * FACE_SIZE ), hdr, palette ) )
				return false;
		return true;
	}

	bool Init( int slot, const char *base, bool palette )
	{
		texels.SetCount( palette ? (int)GUIDE_TAPS : 6 * FACE_SIZE );
		// Don't leave one face in a different radiometric space if a map
		// provides an incomplete HDR set.
		const bool hdr = r_deferred_sky_art_hdr.GetBool() && ReadFaces( base, true, palette );
		if ( !hdr && !ReadFaces( base, false, palette ) )
		{
			Warning( "[sky-art] Missing or invalid sky %s\n", base ? base : "(none)" );
			return false;
		}
		sourceHDR = hdr;
		range = hdr ? 8.0f : 1.0f;
		edge = SIZE;
		if ( palette )
		{
			BuildSkyGuide( texels, range );
			edge = GUIDE_SIZE;
			range = 2.0f;
		}
		char name[64];
		V_snprintf( name, sizeof( name ), "_rt_hl2rpm_sky_art_%d_%d", slot, edge );
		ITexture *tex = materials->CreateProceduralTexture( name, TEXTURE_GROUP_SKYBOX, edge, edge, IMAGE_FORMAT_RGBA8888,
			TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_ENVMAP | TEXTUREFLAGS_SRGB
			| TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_PROCEDURAL );
		if ( !tex || tex->IsError() )
		{
			if ( tex ) tex->DecrementReferenceCount();
			return false;
		}
		texture.Init( tex );
		tex->DecrementReferenceCount();
		texture->SetTextureRegenerator( this );
		texture->Download();
		if ( !uploaded )
			Warning( "[sky-art] Driver did not upload six faces for %s.\n", base );
		return uploaded;
	}
	void Reset()
	{
		if ( texture.IsValid() )
		{
			texture->SetTextureRegenerator( NULL );
			texture.Shutdown();
		}
		texels.Purge();
		uploaded = false;
	}
};

static CArtCube cubes[ART_COUNT];
static bool s_preferHDR = true;
static int s_mode = 0;
static char s_name[64];
static bool s_ready = false;
static float s_appliedWeight = 0;

static void ClearSkyArt()
{
	for ( int i = 0; i < ART_COUNT; ++i )
		cubes[i].Reset();
	s_name[0] = 0;
	s_appliedWeight = 0;
	s_ready = false;
	s_mode = 0;
}

static float Ramp( float t )
{
	t = clamp( t, 0.0f, 1.0f );
	return t * t * ( 3.0f - 2.0f * t );
}
} // namespace

void DeferredSkyArt_Shutdown()
{
	if ( s_name[0] )
	{
		MaterialLock_t lock = materials->Lock();
		ClearSkyArt();
		materials->Unlock( lock );
	}
}

void DeferredSkyArt_Update( weatherData_t &data )
{
	s_appliedWeight = 0;
	static ConVarRef sky( "sv_skyname" );
	const int mode = r_deferred_sky_style.GetInt();
	const bool palette = mode == 0;
	if ( ( palette && r_deferred_map_palette.GetFloat() <= 0.0f ) || !sky.IsValid() || V_stricmp( sky.GetString(), "sky_proc_atmo_01" ) )
	{
		DeferredSkyArt_Shutdown();
		return;
	}
	C_WeatherSystem *weather = GetWeatherSystem();
	CEnvTimecycle *clock = GetTimecycle();
	const float hour = clock ? clock->GetTimeOfDayHours() : 12.0f;
	DeferredSkyFamily family;
	if ( !DeferredReadSkyFamily( weather->GetSkyProfile(), hour, family ) )
	{
		DeferredSkyArt_Shutdown();
		return;
	}
	const char *name = family.faceBase[family.native];
	if ( palette && ( SkyProfile_Get( weather->GetSkyProfile() ).uFlags & ( SKYPROF_STATIC_INTERIOR | SKYPROF_MOONLIT_NIGHT ) ) )
	{
		DeferredSkyArt_Shutdown();
		return;
	}
	if ( s_mode != mode || s_preferHDR != r_deferred_sky_art_hdr.GetBool() || V_stricmp( s_name, name ) )
	{
		// Only on family changes. Drain outstanding sky/IBL commands
		// before replacing the textures they might still reference.
		double begin = Plat_FloatTime();
		MaterialLock_t lock = materials->Lock();
		ClearSkyArt();
		V_strncpy( s_name, name, sizeof( s_name ) );
		s_mode = mode;
		s_preferHDR = r_deferred_sky_art_hdr.GetBool();
		s_ready = true;
		for ( int slot = 0; slot < ART_COUNT; ++slot )
			if ( ( mode == 2 || slot == family.native ) && !cubes[slot].Init( slot, family.faceBase[slot], palette ) )
			{
				s_ready = false;
				for ( int j = 0; j < ART_COUNT; ++j )
					cubes[j].Reset();
				break;
			}
		materials->Unlock( lock );
		Msg( "[sky-art] %s mode=%d ready=%d size=%d hdr=%d time=%.1f ms\n",
			name, mode, s_ready, cubes[family.native].edge, s_ready && cubes[family.native].sourceHDR, 1000.0 * ( Plat_FloatTime() - begin ) );
	}
	if ( !s_ready )
		return;

	const WeatherParams_t &p = weather->GetParams();
	float weight = mode != 2 ? weather->GetEffectiveSkyProfileWeight() : 1.0f;
	if ( weight <= 0.001f )
		return;
	if ( palette )
	{
		CArtCube &native = cubes[family.native];
		const float daylight = Ramp( ( weather->GetSunAltitude() + 1.5f ) / 9.0f );
		const float w = r_deferred_map_palette.GetFloat() * weight * daylight;
		if ( w > 0.001f )
		{
			data.skyArt[0] = data.skyArt[1] = data.skyArt[2] = native.texture;
			// Negative W transfers colour only: clouds remain dynamic.
			data.vecSkyArt.Init( native.range * 1.75f, r_deferred_map_sky_luma.GetFloat(), 0.0f, -w );
			s_appliedWeight = w;
		}
		return;
	}
	const float night = clamp( weather->GetNightFactor(), 0.0f, 1.0f );
	const int a = mode == 2 ? family.current : family.native;
	const int b = mode == 2 ? family.next : family.native;
	const int c = mode == 2 ? ART_STORM : family.native;
	// Keep all three samples throughout a weather transition. Joining
	// the storm to a dominant single plate would pop at solar noon.
	const float cloud = Ramp( ( p.flCloudCoverage - 0.72f ) * 4.0f ) * Ramp( ( p.flCloudDarkness - 0.18f ) * 3.2f );
	const float storm = mode == 2 ? Max( cloud, Ramp( Max( p.flRain, p.flSnow ) * 1.3f ) ) : 0.0f;
	const float dayGain = r_deferred_sky_art_gain.GetFloat() * ( 1.52f - 0.44f * night );
	const float stormGain = dayGain * ( 0.90f - 0.79f * night );
	const float blend = mode == 2 ? family.fraction : 0.0f;
	data.skyArt[0] = cubes[a].texture;
	data.skyArt[1] = cubes[b].texture;
	data.skyArt[2] = cubes[c].texture;
	data.vecSkyArt.Init( cubes[a].range * dayGain * ( 1.0f - blend ) * ( 1.0f - storm ),
		cubes[b].range * dayGain * blend * ( 1.0f - storm ), cubes[c].range * stormGain * storm, weight );
	data.vecCloudParams2.y *= 1.0f - weight;
	s_appliedWeight = weight;
}

// Explicit, synchronous developer check. No disk access on normal frames.
CON_COMMAND_F( r_deferred_sky_verify, "Compare the guide with all upper VTF faces (slow).", FCVAR_CHEAT )
{
	DeferredSkyFamily family;
	CEnvTimecycle *clock = GetTimecycle();
	if ( !s_ready || s_mode != 0 || !DeferredReadSkyFamily( GetWeatherSystem()->GetSkyProfile(),
		clock ? clock->GetTimeOfDayHours() : 12.0f, family ) || V_stricmp( family.faceBase[family.native], s_name ) )
	{
		Msg( "[sky-art] No active sky guide. Select the procedural sky first.\n" );
		return;
	}
	const CArtCube &resident = cubes[family.native];
	CUtlVector<color32> faceTexels;
	CUtlVector<color32> reference;
	faceTexels.SetCount( FACE_SIZE );
	reference.SetCount( GUIDE_TAPS );
	const int *idx = GetGuideLayout().address;
	for ( int face = 0; face < 5; ++face )
	{
		if ( !ReadSkyFace( s_name, face, faceTexels.Base(), resident.sourceHDR, false ) )
		{
			Warning( "[sky-art] Cannot read face %d for %s.\n", face, s_name );
			return;
		}
		for ( int i = 0; i < GUIDE_TAPS; ++i )
			if ( idx[i] / FACE_SIZE == face )
				reference[i] = faceTexels[idx[i] % FACE_SIZE];
	}
	BuildSkyGuide( reference, resident.sourceHDR ? 8.0f : 1.0f );
	if ( reference.Count() != resident.texels.Count() )
	{
		Warning( "[sky-art] Unexpected guide size.\n" );
		return;
	}
	int diffs = 0;
	for ( int i = 0; i < reference.Count(); ++i )
		if ( memcmp( &reference[i], &resident.texels[i], sizeof( color32 ) ) )
			++diffs;
	Msg( "[sky-art] verified %s hdr=%d samples=%d texels=%d mismatches=%d\n",
		s_name, resident.sourceHDR, (int)GUIDE_TAPS, reference.Count(), diffs );
}

CON_COMMAND( r_deferred_sky_info, "Print active authored sky family and time keyframes." )
{
	CEnvTimecycle *clock = GetTimecycle();
	const float hour = clock ? clock->GetTimeOfDayHours() : 12.0f;
	DeferredSkyFamily sky;
	if ( !DeferredReadSkyFamily( GetWeatherSystem()->GetSkyProfile(), hour, sky ) )
	{
		Msg( "[sky-art] No family for this sky, using the map or procedural atmosphere.\n" );
		return;
	}
	const bool resident = s_ready && !V_stricmp( sky.faceBase[sky.native], s_name );
	Msg( "[sky-art] %s mode=%d resident=%d weight=%.3f hour=%.2f hdr=%d%s\n",
		sky.faceBase[sky.native], r_deferred_sky_style.GetInt(), resident,
		resident ? s_appliedWeight : 0.0f, hour, resident && cubes[sky.native].sourceHDR,
		resident && s_mode == 0 ? " palette" : "" );
	if ( resident && s_mode == 2 )
		Msg( "[sky-art] %s -> %s (%.3f)\n", sky.faceBase[sky.current], sky.faceBase[sky.next], sky.fraction );
}
