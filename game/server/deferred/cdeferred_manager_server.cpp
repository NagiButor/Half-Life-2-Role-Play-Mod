
#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_verbose.h"
#include "deferred/skybox_presets.h"
#include "timecycle/env_timecycle.h"
#include "weather/env_weather.h"
#include "mapentities.h"
#include "filesystem.h"
#include "bspfile.h"
#include "utlbuffer.h"
#include "lzmaDecoder.h"
#include "icommandline.h"

#include "tier0/memdbgon.h"

static ConVar r_deferred( "r_deferred", "1", FCVAR_ARCHIVE | FCVAR_REPLICATED, "Enable deferred renderer (requires SM3)." );

static CDeferredManagerServer __g_defmanager;

IGameSystem* DeferredManagerSystem()
{
	return &__g_defmanager;
}

CDeferredManagerServer *GetDeferredManager()
{
	return &__g_defmanager;
}

CDeferredManagerServer::CDeferredManagerServer()
{
	m_bDefRenderingEnabled = true;
}

CDeferredManagerServer::~CDeferredManagerServer()
{
}

bool CDeferredManagerServer::Init()
{
	m_bDefRenderingEnabled = Deferred_ReadInitialEnabled();
	return true;
}

void CDeferredManagerServer::Shutdown()
{
}

// Only BSPs built by meridian_bake.py reserve these styles. The original
// lightstyles of named lights are preserved, and normal maps are untouched.
static ConVar sv_meridian_lightmaps( "sv_meridian_lightmaps", "-1", FCVAR_CHEAT,
	"Split VRAD preview: -1 automatic, 0 lamps, 1 lamps + sky, 2 classic daylight", true, -1, true, 2 );

class CMeridianSkyStyles : public CAutoGameSystemPerFrame
{
public:
	CMeridianSkyStyles() : CAutoGameSystemPerFrame( "MeridianSkyStyles" ), m_active( false ) {}

	void LevelInitPostEntity() OVERRIDE
	{
		const char *ent = engine->GetMapEntitiesString();
		const char *end = ent ? Q_strstr( ent, "\n}" ) : NULL;
		const char *tag = ent ? Q_strstr( ent, "\"_meridian_lights\" \"2\"" ) : NULL;
		m_active = end && tag && tag < end;
		if ( !m_active )
			return;
		m_diffuse = m_direct = -1;
		m_skyScale = -1.0f;
		UpdateLayers();
	}
	void LevelShutdownPreEntity() OVERRIDE { m_active = false; }
	void FrameUpdatePostEntityThink() OVERRIDE
	{
		if ( m_active && gpGlobals->curtime >= m_next )
			UpdateLayers();
	}

private:
	bool m_active;
	float m_next, m_skyScale;
	int m_diffuse, m_direct;
	void UpdateLayers()
	{
		m_next = gpGlobals->curtime + 0.2f;
		const int mode = sv_meridian_lightmaps.GetInt();
		const bool classic = !GetDeferredManager()->IsDeferredRenderingEnabled() || mode == 2;
		const int direct = classic ? 12 : 0;
		int diffuse = 12;
		if ( !classic && mode != 1 )
		{
			const CEnvTimecycle *tc = GetTimecycle();
			const CEnvWeather *w = GetWeatherEntity();
			const float hour = tc ? tc->GetTimeOfDayHours() : 12.0f;
			const float rise = tc ? tc->GetSunriseHour() : 6.0f;
			const float set = tc ? tc->GetSunsetHour() : 18.0f;
			const float day = clamp( ( Min( hour - rise, set - hour ) + 0.8f ) / 3.5f, 0.0f, 1.0f );
			const float weather = w ? GetWeatherPresetInfo( w->GetTargetPreset() ).params.flAmbientIntensity : 1.0f;
			m_skyScale = !w || m_skyScale < 0.0f || w->GetTransitionDuration() <= 0.0f
				? weather : Approach( weather, m_skyScale, 0.2f / Max( 0.2f, w->GetTransitionDuration() ) );
			diffuse = mode == 0 ? 0 : clamp( (int)( day * m_skyScale * 12.0f + 0.5f ), 0, 12 );
		}
		if ( m_diffuse == diffuse && m_direct == direct )
			return;
		const char sky[2] = { (char)( 'a' + diffuse ), 0 };
		const char sun[2] = { (char)( 'a' + direct ), 0 };
		if ( m_diffuse != diffuse ) engine->LightStyle( 62, sky );
		if ( m_direct != direct ) engine->LightStyle( 63, sun );
		if ( m_diffuse == -1 || mode >= 0 )
			Msg( "[meridian] Split VRAD sky=%d/12 direct=%d/12\n", diffuse, direct );
		m_diffuse = diffuse;
		m_direct = direct;
	}
};
static CMeridianSkyStyles s_MeridianSkyStyles;

#define LIGHT_MIN_LIGHT_VALUE 0.03f
float ComputeLightRadius( float radius, float intensity, float constant_attn, float linear_attn, float quadratic_attn )
{
	float flLightRadius = radius;
	if (flLightRadius == 0.0f)
	{
		// Compute the light range based on attenuation factors
		if (quadratic_attn == 0.0f)
		{
			if (linear_attn == 0.0f)
			{
				// Infinite, but we're not going to draw it as such
				flLightRadius = 2000;
			}
			else
			{
				flLightRadius = (intensity / LIGHT_MIN_LIGHT_VALUE - constant_attn) / linear_attn;
			}
		}
		else
		{
			const float a = quadratic_attn;
			const float b = linear_attn;
			const float c = constant_attn - intensity / LIGHT_MIN_LIGHT_VALUE;
			const float discrim = b * b - 4 * a * c;
			if (discrim < 0.0f)
			{
				// Infinite, but we're not going to draw it as such
				flLightRadius = 2000;
			}
			else
			{
				flLightRadius = (-b + sqrtf(discrim)) / (2.0f * a);
				if (flLightRadius < 0)
					flLightRadius = 0;
			}
		}
	}
	return flLightRadius;
}

float ComputeLightRadius( const dworldlight_t &light )
{
	float flLightRadius = light.radius;
	if (flLightRadius == 0.0f)
	{
		// Compute the light range based on attenuation factors
		const float flIntensity = sqrtf( DotProduct( light.intensity, light.intensity ) );
		if ( light.quadratic_attn == 0.0f )
		{
			if ( light.linear_attn == 0.0f )
			{
				// Infinite, but we're not going to draw it as such
				flLightRadius = 2000;
			}
			else
			{
				flLightRadius = (flIntensity / LIGHT_MIN_LIGHT_VALUE - light.constant_attn) / light.linear_attn;
			}
		}
		else
		{
			const float a = light.quadratic_attn;
			const float b = light.linear_attn;
			const float c = light.constant_attn - flIntensity / LIGHT_MIN_LIGHT_VALUE;
			const float discrim = b * b - 4 * a * c;
			if (discrim < 0.0f)
			{
				// Infinite, but we're not going to draw it as such
				flLightRadius = 2000;
			}
			else
			{
				flLightRadius = (-b + sqrtf(discrim)) / (2.0f * a);
				if (flLightRadius < 0)
					flLightRadius = 0;
			}
		}
	}

	return flLightRadius;
}

ConVar r_deferred_autoenvlight_ambient_intensity_low("r_deferred_autoenvlight_ambient_intensity_low", "0.22");
ConVar r_deferred_autoenvlight_ambient_intensity_high("r_deferred_autoenvlight_ambient_intensity_high", "0.45");
ConVar r_deferred_autoenvlight_diffuse_intensity("r_deferred_autoenvlight_diffuse_intensity", "1");
ConVar r_deferred_verbose( "r_deferred_verbose", "0", FCVAR_CHEAT, "0=off, 1=entity lifecycle, 2=net updates, 3=spam" );

// ---------------------------------------------------------------------------
// HL2RPM: reach of a classic light entity. vrad normalizes the attenuation so that the
// brightness is the light at 100 units: I(d) = I0 * S / ( c + l d + q d^2 ),
// S = c + 100 l + 10000 q. The old code solved the raw formula and got 0 for most
// Hammer lights (constant/linear attenuations of 10000 and more).
// ---------------------------------------------------------------------------
static float ComputeEntityLightRadius( KeyValues *entity, const int color[4] )
{
	const float flZero = entity->GetFloat( "_zero_percent_distance" );
	if ( flZero > 0.0f )
		return clamp( flZero, 64.0f, 4096.0f );
	const float flFifty = entity->GetFloat( "_fifty_percent_distance" );
	if ( flFifty > 0.0f )
		return clamp( flFifty * 2.5f, 64.0f, 4096.0f );
	const float flDistance = entity->GetFloat( "_distance" );
	if ( flDistance > 0.0f )
		return clamp( flDistance, 64.0f, 4096.0f );

	float c = entity->GetFloat( "_constant_attn" );
	float l = entity->GetFloat( "_linear_attn" );
	float q = entity->GetFloat( "_quadratic_attn" );
	if ( c <= 0.0f && l <= 0.0f && q <= 0.0f )
		q = 1.0f;
	const float S = c + 100.0f * l + 10000.0f * q;
	const float I0 = ( Max( color[0], Max( color[1], color[2] ) ) / 255.0f ) * ( color[3] / 255.0f );
	const float K = I0 * S / 0.02f;	// attenuation where the light is down to 2 %

	float d;
	if ( q > 0.0f )
	{
		const float disc = l * l - 4.0f * q * ( c - K );
		d = ( disc < 0.0f ) ? 2000.0f : ( -l + sqrtf( disc ) ) / ( 2.0f * q );
	}
	else if ( l > 0.0f )
	{
		d = ( K - c ) / l;
	}
	else
	{
		d = 2000.0f;
	}
	return clamp( d, 64.0f, 4096.0f );
}

// ---------------------------------------------------------------------------
// HL2RPM: the falloff of a converted light - the engine's own. A classic light fades as
// I0 * S / ( c + l d + q d^2 ) (vrad: S = c + 100 l + 10000 q, I0 = the light at 100 units).
// The converted lights fell off as ( 1 - d / r )^power instead: with the power of 1 (light)
// or the light_spot's cone exponent, a lamp was still bright at its radius and stopped there
// (a circle on the floor and the walls), a floodlight of brightness 3000 lit a street 4000
// units off at 10 x. The shader (common_lighting_fxc.h DeferredLightFalloff) takes a negative
// power as k in I0 * ( k + 100^2 ) / ( k + d^2 ), windowed to 0 at the radius. k = c / q for
// the usual lights; with a linear term it is the k that keeps the light at 100 units and at
// the radius; a constant-only light does not fall off (the window ends it).
// ---------------------------------------------------------------------------
ConVar r_deferred_convert_engine_falloff( "r_deferred_convert_engine_falloff", "1", FCVAR_ARCHIVE,
	"Converted light / light_spot entities and compiled lights fall off as the engine's 1 / (c + l d + q d^2); 0 = the old ( 1 - d / r )^power (takes a map reload)" );

static float EngineFalloffParam( float c, float l, float q, float flRadius )
{
	c = Max( c, 0.0f );
	l = Max( l, 0.0f );
	q = Max( q, 0.0f );
	if ( c <= 0.0f && l <= 0.0f && q <= 0.0f )
		q = 1.0f;

	float k;
	if ( l <= 0.0f && q > 0.0f )
	{
		k = c / q;
	}
	else
	{
		// match the light at the radius: ( k + 1e4 ) / ( k + R^2 ) = A
		const float R = Max( flRadius, 200.0f );
		const float S = c + 100.0f * l + 10000.0f * q;
		const float A = S / Max( c + l * R + q * R * R, 1e-6f );
		k = ( A < 0.9999f ) ? ( A * R * R - 10000.0f ) / ( 1.0f - A ) : 1e9f;
	}
	return -clamp( k, 1.0f, 1e9f );
}

// ---------------------------------------------------------------------------
// HL2RPM: compiled lights (dworldlight_t) -> light_deferred
// ---------------------------------------------------------------------------
ConVar r_deferred_convert_worldlights( "r_deferred_convert_worldlights", "1", 0, "Turn the map's compiled lights (incl. texture lights) into deferred lights" );
ConVar r_deferred_convert_surfacelights( "r_deferred_convert_surfacelights", "1", 0, "Also convert texture lights (lights.rad)" );
ConVar r_deferred_convert_max( "r_deferred_convert_max", "384", 0, "Most compiled lights converted per map" );

struct WorldLightCandidate_t
{
	const dworldlight_t *pLight;
	float flStrength;	// linear intensity at 100 units
};

static int WorldLightSort( const WorldLightCandidate_t *a, const WorldLightCandidate_t *b )
{
	return ( a->flStrength > b->flStrength ) ? -1 : ( ( a->flStrength < b->flStrength ) ? 1 : 0 );
}

// HL2RPM: vrad cuts a light texture into the patches of its lightmap and stores a light for each:
// a fluorescent fixture of map_v10 is 12 of them, a glowing sample panel of gfx_showcase hundreds -
// as many overlapping deferred spot lights of the same reach (384 big red ones from that panel:
// 7 fps around it). The patches of one surface (the same facing and style) within a cell of 128
// units are one light: their light summed, at their light-weighted center.
#define SURFACE_LIGHT_CELL 128.0f

static void MergeSurfaceLights( const dworldlight_t *lights, int lightCount, CUtlVector<dworldlight_t> &merged )
{
	struct Cluster_t
	{
		int key[5];
		Vector vecPos;
		Vector vecNormal;
		Vector vecIntensity;
		float flWeight;
		int iFirst;
	};
	CUtlVector<Cluster_t> clusters;
	for ( int i = 0; i < lightCount; i++ )
	{
		const dworldlight_t &light = lights[i];
		if ( light.type != emit_surface )
			continue;
		// (the facing: the dominant axis of the normal and its sign)
		const int iAxis = ( fabsf( light.normal.x ) >= fabsf( light.normal.y ) && fabsf( light.normal.x ) >= fabsf( light.normal.z ) ) ? 0
			: ( ( fabsf( light.normal.y ) >= fabsf( light.normal.z ) ) ? 1 : 2 );
		const int key[5] = { (int)floorf( light.origin.x / SURFACE_LIGHT_CELL ), (int)floorf( light.origin.y / SURFACE_LIGHT_CELL ),
			(int)floorf( light.origin.z / SURFACE_LIGHT_CELL ), iAxis * 2 + ( light.normal[iAxis] < 0.0f ? 1 : 0 ), light.style };
		int iCluster = -1;
		for ( int j = 0; j < clusters.Count(); j++ )
		{
			if ( !V_memcmp( clusters[j].key, key, sizeof( key ) ) )
			{
				iCluster = j;
				break;
			}
		}
		if ( iCluster < 0 )
		{
			iCluster = clusters.AddToTail();
			Cluster_t &c = clusters[iCluster];
			V_memcpy( c.key, key, sizeof( key ) );
			c.vecPos.Init();
			c.vecNormal.Init();
			c.vecIntensity.Init();
			c.flWeight = 0.0f;
			c.iFirst = i;
		}
		Cluster_t &c = clusters[iCluster];
		const float w = Max( Max( light.intensity.x, light.intensity.y ), Max( light.intensity.z, 1e-3f ) );
		c.vecPos += light.origin * w;
		c.vecNormal += light.normal * w;
		c.vecIntensity += light.intensity;
		c.flWeight += w;
	}

	merged.EnsureCapacity( clusters.Count() );
	for ( int j = 0; j < clusters.Count(); j++ )
	{
		const Cluster_t &c = clusters[j];
		dworldlight_t &l = merged[ merged.AddToTail( lights[ c.iFirst ] ) ];
		l.origin = c.vecPos / c.flWeight;
		l.normal = c.vecNormal;
		if ( VectorNormalize( l.normal ) < 1e-3f )
			l.normal = lights[ c.iFirst ].normal;
		l.intensity = c.vecIntensity;
	}
}

static void ConvertWorldLights( const dworldlight_t *lights, int lightCount, const CUtlVector<Vector> &skipPositions )
{
	if ( !r_deferred_convert_worldlights.GetBool() || !lights || lightCount <= 0 )
		return;

	// the point and spot lights as they are, the texture lights merged (all of them first: the
	// candidates point into the list)
	CUtlVector<dworldlight_t> all;
	int nPatches = 0;
	for ( int i = 0; i < lightCount; i++ )
	{
		if ( lights[i].type == emit_point || lights[i].type == emit_spotlight )
			all.AddToTail( lights[i] );
		else if ( lights[i].type == emit_surface )
			nPatches++;
	}
	const int nPointSpot = all.Count();
	if ( r_deferred_convert_surfacelights.GetBool() )
		MergeSurfaceLights( lights, lightCount, all );

	CUtlVector<WorldLightCandidate_t> candidates;
	for ( int i = 0; i < all.Count(); i++ )
	{
		const dworldlight_t &light = all[i];
		const bool bSurface = light.type == emit_surface;

		// named lights still exist as entities and were converted with their I/O
		bool bSkip = false;
		for ( int j = 0; j < skipPositions.Count(); j++ )
		{
			if ( skipPositions[j].DistToSqr( light.origin ) < 8.0f * 8.0f )
			{
				bSkip = true;
				break;
			}
		}
		if ( bSkip )
			continue;

		// strength at 100 units (texture lights fall off with 1 / d^2)
		const float flMax = Max( light.intensity.x, Max( light.intensity.y, light.intensity.z ) );
		float flRatio = bSurface ? 100.0f * 100.0f : ( light.constant_attn + 100.0f * light.linear_attn + 100.0f * 100.0f * light.quadratic_attn );
		if ( flRatio <= 0.0f )
			flRatio = 1.0f;
		const float flStrength = flMax / flRatio;
		if ( flStrength < ( bSurface ? 0.04f : 0.02f ) )
			continue;

		WorldLightCandidate_t &c = candidates[ candidates.AddToTail() ];
		c.pLight = &light;
		c.flStrength = flStrength;
	}

	candidates.Sort( WorldLightSort );
	const int nMax = Min( candidates.Count(), Max( 0, r_deferred_convert_max.GetInt() ) );

	int nPoint = 0, nSpot = 0, nSurface = 0;
	for ( int i = 0; i < nMax; i++ )
	{
		const dworldlight_t &light = *candidates[i].pLight;
		const bool bSurface = light.type == emit_surface;
		const bool bSpot = light.type == emit_spotlight || bSurface;

		// radius from the compiled attenuation, texture lights from their 1 / d^2 falloff
		float flRadius;
		if ( bSurface )
		{
			const float flMax = Max( light.intensity.x, Max( light.intensity.y, light.intensity.z ) );
			flRadius = sqrtf( flMax / 0.06f );
		}
		else
		{
			flRadius = ComputeLightRadius( light );
		}
		flRadius = clamp( flRadius, 96.0f, 1600.0f );

		Vector col;
		float flPower = 2.0f;
		if ( r_deferred_convert_engine_falloff.GetBool() )
		{
			// the compiled light at 100 units and its own curve (texture lights: 1 / d^2)
			float flS = bSurface ? 10000.0f : ( light.constant_attn + 100.0f * light.linear_attn + 10000.0f * light.quadratic_attn );
			if ( flS <= 0.0f )
				flS = 1.0f;
			col = light.intensity * ( 1.0f / flS );
			flPower = bSurface ? EngineFalloffParam( 0.0f, 0.0f, 1.0f, flRadius )
				: EngineFalloffParam( light.constant_attn, light.linear_attn, light.quadratic_attn, flRadius );
		}
		else
		{
			// deferred falloff is ( 1 - d / r )^2: match the compiled light at 100 units
			const float flRef = Min( 100.0f, flRadius * 0.5f );
			const float flFalloffAtRef = ( 1.0f - flRef / flRadius ) * ( 1.0f - flRef / flRadius );
			float flRatio = bSurface ? flRef * flRef : ( light.constant_attn + flRef * light.linear_attn + flRef * flRef * light.quadratic_attn );
			if ( flRatio <= 0.0f )
				flRatio = 1.0f;
			col = light.intensity * ( 1.0f / ( flRatio * Max( flFalloffAtRef, 0.05f ) ) );
		}
		const float flColMax = Max( col.x, Max( col.y, col.z ) );
		if ( flColMax > 4.0f )
			col *= 4.0f / flColMax;

		// texture lights emit from their surface: a wide spot a little in front of it
		Vector pos = light.origin;
		if ( bSurface )
			pos += light.normal * 6.0f;
		QAngle ang( 0, 0, 0 );
		if ( bSpot )
			VectorAngles( light.normal, ang );

		CDeferredLight *lightEntity = static_cast<CDeferredLight*>( CBaseEntity::CreateNoSpawn( "light_deferred", pos, ang ) );
		if ( !lightEntity )
			break;

		lightEntity->KeyValue( GetLightParamName( LPARAM_DIFFUSE ), UTIL_VarArgs( "%f %f %f 255", col.x * 255.0f, col.y * 255.0f, col.z * 255.0f ) );
		lightEntity->KeyValue( GetLightParamName( LPARAM_POWER ), flPower );
		lightEntity->KeyValue( GetLightParamName( LPARAM_RADIUS ), flRadius );
		lightEntity->KeyValue( GetLightParamName( LPARAM_VIS_DIST ), flRadius * 3.0f + 512.0f );
		lightEntity->KeyValue( GetLightParamName( LPARAM_VIS_RANGE ), flRadius * 1.5f + 256.0f );
		lightEntity->KeyValue( GetLightParamName( LPARAM_SHADOW_DIST ), flRadius * 1.5f );
		lightEntity->KeyValue( GetLightParamName( LPARAM_SHADOW_RANGE ), flRadius * 0.75f );

		if ( bSpot )
		{
			lightEntity->KeyValue( GetLightParamName( LPARAM_LIGHTTYPE ), "1" );
			float flOuter, flInner;
			if ( bSurface )
			{
				flOuter = 165.0f;
				flInner = 90.0f;
			}
			else
			{
				flOuter = clamp( 2.0f * RAD2DEG( acosf( clamp( light.stopdot2, -1.0f, 1.0f ) ) ), 2.0f, 175.0f );
				flInner = clamp( 2.0f * RAD2DEG( acosf( clamp( light.stopdot, -1.0f, 1.0f ) ) ), 1.0f, flOuter );
			}
			lightEntity->KeyValue( GetLightParamName( LPARAM_SPOTCONE_OUTER ), flOuter );
			lightEntity->KeyValue( GetLightParamName( LPARAM_SPOTCONE_INNER ), flInner );
		}
		else
		{
			lightEntity->KeyValue( GetLightParamName( LPARAM_LIGHTTYPE ), "0" );
		}

		// shadows for the lights that matter: bright, with some reach; texture lights are many
		const float flColMaxFinal = Max( col.x, Max( col.y, col.z ) );
		int iFlags = DEFLIGHT_ENABLED;
		if ( !bSurface && ( bSpot ? ( flColMaxFinal > 0.35f && flRadius > 200.0f ) : ( flColMaxFinal > 1.0f && flRadius > 400.0f ) ) )
			iFlags |= DEFLIGHT_SHADOW_ENABLED;

		// switchable lights (style >= 32) belong to named entities; low styles are patterns
		const int iStyle = light.style;
		if ( iStyle > 0 && iStyle < 32 )
		{
			float flAmt = 0.4f, flSpeed = 5.0f, flSmooth = 0.3f, flRandom = 1.0f;
			if ( iStyle == 10 || iStyle == 13 )
			{
				flAmt = 0.8f; flSpeed = 12.0f; flSmooth = 0.0f;
			}
			else if ( iStyle == 2 || iStyle == 5 || iStyle == 7 || iStyle == 8 )
			{
				flAmt = 0.4f; flSpeed = 1.0f; flSmooth = 1.0f; flRandom = 0.0f;
			}
			iFlags |= DEFLIGHT_LIGHTSTYLE_ENABLED;
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_AMT ), flAmt );
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_SPEED ), flSpeed );
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_SMOOTH ), flSmooth );
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_RANDOM ), flRandom );
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_SEED ), RandomInt( 0, DEFLIGHT_SEED_MAX ) );
		}
		lightEntity->KeyValue( "spawnflags", UTIL_VarArgs( "%d", iFlags ) );
		lightEntity->KeyValue( "autoshadow", "0" );	// shadows chosen above (CDeferredLight::GetInitialDefFlags)

		if ( iStyle >= 0 && iStyle < 32 )
			lightEntity->MarkLightmapReplica();
		DispatchSpawn( lightEntity );

		if ( bSurface )
			nSurface++;
		else if ( bSpot )
			nSpot++;
		else
			nPoint++;
	}

	DevMsg( "CDeferredManagerServer: converted %d compiled lights (%d point, %d spot, %d texture - %d patches of texture lights merged into %d) of %d candidates\n",
		nPoint + nSpot + nSurface, nPoint, nSpot, nSurface, nPatches, all.Count() - nPointSpot, candidates.Count() );
}

#define FORWARD_FALLBACK_SKY "sky_day01_01"

static bool IsValidTextureSkybox( const char *pszSky )
{
	if ( !pszSky || !pszSky[0] )
		return false;
	if ( !Q_strnicmp( pszSky, "sky_proc_", 9 ) )
		return false;
	if ( !Q_stricmp( pszSky, "sky_urb01" ) )
		return false;

	char szPath[MAX_PATH];
	Q_snprintf( szPath, sizeof( szPath ), "materials/skybox/%srt.vmt", pszSky );
	if ( g_pFullFileSystem->FileExists( szPath, "GAME" ) )
		return true;
	Q_snprintf( szPath, sizeof( szPath ), "materials/skybox/%s_hdrrt.vmt", pszSky );
	return g_pFullFileSystem->FileExists( szPath, "GAME" );
}

static void EnsureForwardSkybox()
{
	static ConVarRef sv_skyname( "sv_skyname", false );
	if ( !sv_skyname.IsValid() )
		return;

	const char *pszCur = sv_skyname.GetString();
	if ( IsValidTextureSkybox( pszCur ) )
		return;

	static const char *s_pszFaces[6] = { "rt", "bk", "lf", "ft", "up", "dn" };
	for ( int i = 0; i < 6; i++ )
	{
		PrecacheMaterial( UTIL_VarArgs( "skybox/%s%s", FORWARD_FALLBACK_SKY, s_pszFaces[i] ) );
		PrecacheMaterial( UTIL_VarArgs( "skybox/%s_hdr%s", FORWARD_FALLBACK_SKY, s_pszFaces[i] ) );
	}

	DevMsg( "CDeferredManagerServer: forward fallback skybox '%s' -> '%s'\n", pszCur, FORWARD_FALLBACK_SKY );
	sv_skyname.SetValue( FORWARD_FALLBACK_SKY );
}

extern bool g_bHL2RPMRestoringLevel;

static void CaptureOriginalMapSkyname()
{
	char szOrigSky[128];
	szOrigSky[0] = '\0';
	if ( !SkyProfile_ParseWorldspawnSkyname( engine->GetMapEntitiesString(), szOrigSky, sizeof( szOrigSky ) ) )
	{
		static ConVarRef sv_skyname( "sv_skyname", false );
		if ( sv_skyname.IsValid() && sv_skyname.GetString()[0] && Q_strnicmp( sv_skyname.GetString(), "sky_proc_", 9 ) != 0 )
			V_strncpy( szOrigSky, sv_skyname.GetString(), sizeof( szOrigSky ) );
	}
	Weather_SetOriginalMapSkyname( szOrigSky );
}

static bool IsForwardPlusEnabledServer()
{
	if ( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() )
		return false;

	// In single-player / listen server, client.dll registers r_forwardplus in the shared ICvar table.
	ConVarRef rForwardPlus( "r_forwardplus", false );
	if ( rForwardPlus.IsValid() )
		return rForwardPlus.GetBool();

	// Fallback if client.dll hasn't registered r_forwardplus yet (e.g. dedicated server / early init).
	if ( CommandLine() )
	{
		const char *pszVal = NULL;
		if ( CommandLine()->CheckParm( "+r_forwardplus", &pszVal ) && pszVal && pszVal[0] )
			return atoi( pszVal ) != 0;
	}

	if ( g_pFullFileSystem )
	{
		CUtlBuffer buf( 0, 0, CUtlBuffer::TEXT_BUFFER );
		if ( g_pFullFileSystem->ReadFile( "cfg/config.cfg", "MOD", buf ) )
		{
			buf.PutChar( 0 );
			const char *pszLine = (const char *)buf.Base();
			bool bFound = false;
			bool bEnabled = false;
			while ( pszLine && *pszLine )
			{
				while ( *pszLine == ' ' || *pszLine == '\t' || *pszLine == '\r' || *pszLine == '\n' )
					pszLine++;
				if ( !*pszLine )
					break;
				if ( !Q_strnicmp( pszLine, "r_forwardplus", 13 ) )
				{
					const char cNext = pszLine[13];
					if ( cNext == ' ' || cNext == '\t' || cNext == '"' )
					{
						const char *pVal = pszLine + 13;
						while ( *pVal == ' ' || *pVal == '\t' || *pVal == '"' )
							pVal++;
						bEnabled = ( atoi( pVal ) != 0 );
						bFound = true;
					}
				}
				const char *pszEnd = strchr( pszLine, '\n' );
				pszLine = pszEnd ? ( pszEnd + 1 ) : NULL;
			}
			if ( bFound )
				return bEnabled;
		}
	}

	return false;
}

// Forward+ mode spawns light_deferred_global (which auto-spawns env_timecycle & env_weather
// during Activate()) on ANY map without converting static BSP lamps into light_deferred
// entities and without forcing sky_proc_atmo_01.
static void SpawnForwardPlusGlobalEntities( bool bActivateNow )
{
	const char *entStr = engine ? engine->GetMapEntitiesString() : NULL;
	if ( !entStr || !entStr[0] )
		return;

	const bool bHasGlobalLight = bActivateNow
		? ( GetGlobalLight() != NULL )
		: ( V_stristr( entStr, "\"light_deferred_global\"" ) != NULL );

	bool bCreatedGlobalLight = bHasGlobalLight;
	if ( !bCreatedGlobalLight )
	{
		const char *pScan = entStr;
		char szTokenBuffer[MAPKEY_MAXLENGTH];
		for ( ; pScan != NULL; pScan = MapEntity_SkipToNextEntity( pScan, szTokenBuffer ) )
		{
			char token[MAPKEY_MAXLENGTH];
			pScan = MapEntity_ParseToken( pScan, token );
			if ( !pScan )
				break;
			if ( token[0] != '{' )
				continue;

			CEntityMapData entData( (char *)pScan );
			char className[MAPKEY_MAXLENGTH];
			if ( !entData.ExtractValue( "classname", className ) || !FStrEq( className, "light_environment" ) )
				continue;

			char szOrigin[MAPKEY_MAXLENGTH] = "";
			char szAngles[MAPKEY_MAXLENGTH] = "";
			char szPitch[MAPKEY_MAXLENGTH] = "";
			char szLight[MAPKEY_MAXLENGTH] = "";
			char szAmbient[MAPKEY_MAXLENGTH] = "";

			entData.ExtractValue( "origin", szOrigin );
			entData.ExtractValue( "angles", szAngles );
			const bool bHasPitch = entData.ExtractValue( "pitch", szPitch );
			entData.ExtractValue( "_light", szLight );
			entData.ExtractValue( "_ambient", szAmbient );

			Vector pos = vec3_origin;
			QAngle rot = vec3_angle;
			if ( szOrigin[0] )
				UTIL_StringToVector( pos.Base(), szOrigin );
			if ( szAngles[0] )
				UTIL_StringToVector( rot.Base(), szAngles );
			if ( bHasPitch )
				rot.x = (float)( -atoi( szPitch ) );

			CDeferredLightGlobal *lightEntity = static_cast<CDeferredLightGlobal*>( CBaseEntity::CreateNoSpawn( "light_deferred_global", pos, rot ) );
			if ( lightEntity )
			{
				int color[4] = { 255, 255, 255, 200 };
				int ambient[4] = { 255, 255, 255, 20 };
				if ( szLight[0] )
					UTIL_StringToIntArray( color, 4, szLight );
				if ( szAmbient[0] )
					UTIL_StringToIntArray( ambient, 4, szAmbient );

				const float ds = r_deferred_autoenvlight_diffuse_intensity.GetFloat();
				const float asl = r_deferred_autoenvlight_ambient_intensity_low.GetFloat();
				const float ash = r_deferred_autoenvlight_ambient_intensity_high.GetFloat();

				lightEntity->KeyValue( "diffuse", UTIL_VarArgs( "%d %d %d %f", color[0], color[1], color[2], color[3] * ds ) );
				lightEntity->KeyValue( "ambient_high", UTIL_VarArgs( "%d %d %d %f", ambient[0], ambient[1], ambient[2], ambient[3] * ash ) );
				lightEntity->KeyValue( "ambient_low", UTIL_VarArgs( "%d %d %d %f", ambient[0], ambient[1], ambient[2], ambient[3] * asl ) );
				lightEntity->KeyValue( "spawnflags", "3" );

				DispatchSpawn( lightEntity );
				if ( bActivateNow )
					lightEntity->Activate();

				DevMsg( "CDeferredManagerServer (Forward+): spawned light_deferred_global at (%.1f %.1f %.1f) ang=(%.1f %.1f %.1f)\n",
					XYZ( pos ), XYZ( rot ) );

				bCreatedGlobalLight = true;
			}
			break;
		}
	}

	// If the map has neither light_deferred_global nor light_environment, still ensure env_timecycle
	// (and env_weather on non-interior maps) exist so the world clock and F1 panel stay functional.
	if ( !bCreatedGlobalLight )
	{
		const bool bHasTC = bActivateNow ? ( GetTimecycle() != NULL ) : ( V_stristr( entStr, "\"env_timecycle\"" ) != NULL );
		if ( !bHasTC )
		{
			CBaseEntity *pTC = CreateEntityByName( "env_timecycle" );
			if ( pTC )
			{
				static_cast< CEnvTimecycle * >( pTC )->SetAutoSpawned( true );
				DispatchSpawn( pTC );
				if ( bActivateNow )
					pTC->Activate();
			}
		}

		const bool bHasWeather = bActivateNow ? ( GetWeatherEntity() != NULL ) : ( V_stristr( entStr, "\"env_weather\"" ) != NULL );
		if ( !bHasWeather && !SkyProfile_IsStaticInterior( Weather_GetOriginalMapSkyname() ) )
		{
			CBaseEntity *pW = CreateEntityByName( "env_weather" );
			if ( pW )
			{
				DispatchSpawn( pW );
				if ( bActivateNow )
					pW->Activate();
			}
		}
	}
}

CON_COMMAND( sv_fplus_ensure_entities, "Ensure Forward+ global light, timecycle, and weather entities exist on the current map" )
{
	if ( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() )
		return;
	if ( !IsForwardPlusEnabledServer() )
		return;
	SpawnForwardPlusGlobalEntities( true );
}

void CDeferredManagerServer::LevelInitPreEntity()
{
	CaptureOriginalMapSkyname();

	if ( !IsDeferredRenderingEnabled() )
	{
		EnsureForwardSkybox();

		if ( IsForwardPlusEnabledServer() &&
			gpGlobals->eLoadType != MapLoad_LoadGame &&
			!g_bHL2RPMRestoringLevel )
		{
			SpawnForwardPlusGlobalEntities( false );
		}
		return;
	}

	if ( gpGlobals->eLoadType == MapLoad_LoadGame )
		return;

	// a revisited map (changelevel back) restores its converted lights from the save
	if ( g_bHL2RPMRestoringLevel )
		return;

	const char* entStr = engine->GetMapEntitiesString();

	// HL2RPM: a map lit for the deferred renderer by hand (light_deferred) keeps its lights.
	// Otherwise the classic lamps are converted even if the map has its own global light
	// (such maps used to stay dark wherever the lamps were: only the sun was deferred).
	if ( V_stristr( entStr, "\"light_deferred\"" ) || V_stristr( entStr, "\"light_deferred_spot\"" ) )
	{
		if ( DeferredVerboseLevel() >= 1 )
			DevMsg( "CDeferredManagerServer: map has light_deferred / light_deferred_spot entities, skipping auto-conversion.\n" );
		return;
	}
	const bool bMapHasGlobalLight = V_stristr( entStr, "\"light_deferred_global\"" ) != NULL;

	// HL2RPM: MapName() is the bare map name ("d1_trainstation_01"), the open always failed
	// and nothing was ever converted
	char szBSPPath[MAX_PATH];
	const char *pszMapName = MapName();
	if ( V_stristr( pszMapName, ".bsp" ) )
		V_strncpy( szBSPPath, pszMapName, sizeof( szBSPPath ) );
	else
		V_snprintf( szBSPPath, sizeof( szBSPPath ), "maps/%s.bsp", pszMapName );

	const FileHandle_t hFile = g_pFullFileSystem->Open( szBSPPath, "rb", "GAME" );
	if ( !hFile )
	{
		Warning( "CDeferredManagerServer: can't open %s, classic lights are not converted\n", szBSPPath );
		return;
	}

	dheader_t header;
	memset( &header, 0, sizeof( header ) );
	if ( g_pFullFileSystem->Read( &header, sizeof(dheader_t), hFile ) != sizeof(dheader_t) || header.ident != IDBSPHEADER )
	{
		Warning( "CDeferredManagerServer: %s has invalid BSP header, classic lights are not converted\n", szBSPPath );
		g_pFullFileSystem->Close( hFile );
		return;
	}

	// HL2RPM: maps compiled with HDR only have their lights in the HDR lump
	const bool bUseHDRLights = header.lumps[LUMP_WORLDLIGHTS].filelen == 0 && header.lumps[LUMP_WORLDLIGHTS_HDR].filelen > 0;
	const lump_t &lightLump = header.lumps[ bUseHDRLights ? LUMP_WORLDLIGHTS_HDR : LUMP_WORLDLIGHTS ];
	dworldlight_t* lights;
	size_t lightCount;

	if ( lightLump.uncompressedSize != 0 )
	{
		Warning( "CDeferredManagerServer: %s has LZMA-compressed world light lump, skipping worldlight read\n", szBSPPath );
		lights = NULL;
		lightCount = 0;
	}
	else
	{
		if ( lightLump.filelen % sizeof( dworldlight_t ) )
		{
			// (an older lump layout) - HL2RPM: the map file used to stay open from here on
			Warning( "CDeferredManagerServer: %s has a world light lump of an unknown layout, classic lights are not converted\n", szBSPPath );
			g_pFullFileSystem->Close( hFile );
			return;
		}

		g_pFullFileSystem->Seek( hFile, lightLump.fileofs, FILESYSTEM_SEEK_HEAD );

		lightCount = lightLump.filelen / sizeof( dworldlight_t );

		lights = lightCount > 0 ? new dworldlight_t[lightCount] : NULL;
		if ( lights )
			g_pFullFileSystem->Read( lights, lightLump.filelen, hFile );
	}

	g_pFullFileSystem->Close( hFile );

	KeyValuesAD vmfFile( "vmf" );

	char szTokenBuffer[MAPKEY_MAXLENGTH];
	for ( ; true; entStr = MapEntity_SkipToNextEntity( entStr, szTokenBuffer ) )
	{
		char token[MAPKEY_MAXLENGTH];
		entStr = MapEntity_ParseToken( entStr, token );

		if ( !entStr )
			break;

		if ( token[0] != '{' )
		{
			Error( "MapEntity_ParseAllEntities: found %s when expecting {", token );
			continue;
		}

		CEntityMapData entData( (char*)entStr );

		char className[MAPKEY_MAXLENGTH];
		entData.ExtractValue( "classname", className );
		int iType;
		if ( FStrEq( className, "light" ) )
			iType = 0;
		else if ( FStrEq( className, "light_spot" ) )
			iType = 1;
		else if ( FStrEq( className, "point_spotlight" ) )
			iType = 2;
		else if ( FStrEq( className, "light_environment" ) )
			iType = 3;
		else
			continue;

		char keyName[MAPKEY_MAXLENGTH];
		char value[MAPKEY_MAXLENGTH];
		KeyValues* pSubKey = new KeyValues( className );
		if ( entData.GetFirstKey( keyName, value ) )
		{
			do
			{
				pSubKey->SetString( keyName, value );
			}
			while ( entData.GetNextKey( keyName, value ) );
		}
		// SF_SPOTLIGHT_NO_DYNAMIC_LIGHT is an authored beam only. The
		// original CPointSpotlight owns the beam, sprite and inputs.
		// Leave the accompanying light_spot on its own VRAD / style path.
		// Joining the two invents a second cone, shadow view and fog pass.
		if ( iType == 2 && ( pSubKey->GetInt( "spawnflags" ) & 2 ) )
		{
			pSubKey->deleteThis();
			continue;
		}
		pSubKey->SetInt( "light_type", iType );
		vmfFile->AddSubKey( pSubKey );
	}

	KeyValuesDumpAsDevMsg( vmfFile, 0, 4 );

	struct SpotLightPair_t
	{
		KeyValues* spotlight;
		KeyValues* light;
	};

	CUtlVector<SpotLightPair_t> spotLightPairs;

	// Find light_spot and point_spotlight entities at same place
	FOR_EACH_TRUE_SUBKEY( vmfFile, entity1 )
	{
		const int type1 = entity1->GetInt( "light_type" );
		if ( type1 != 1 )
			continue;
		bool bSkip = false;
		const int numPairs = spotLightPairs.Count();
		for ( int i = 0; i < numPairs; ++i )
		{
			const SpotLightPair_t& pair = spotLightPairs[i];
			if (pair.light == entity1)
			{
				bSkip = true;
				break;
			}
		}
		if ( bSkip )
			continue;

		Vector pos1;
		QAngle rot1;
		UTIL_StringToVector( pos1.Base(), entity1->GetString( "origin" ) );
		UTIL_StringToVector( rot1.Base(), entity1->GetString( "angles" ) );

		FOR_EACH_TRUE_SUBKEY( vmfFile, entity2 )
		{
			const int type2 = entity2->GetInt( "light_type" );
			if ( type2 != 2 )
				continue;

			if (entity1 == entity2)
				continue;

			bool bSkip2 = false;
			const int numPairs2 = spotLightPairs.Count();
			for ( int i = 0; i < numPairs2; ++i )
			{
				const SpotLightPair_t& pair = spotLightPairs[i];
				if (pair.spotlight == entity2)
				{
					bSkip2 = true;
					break;
				}
			}
			if (bSkip2)
				continue;


			Vector pos2;
			QAngle rot2;
			UTIL_StringToVector( pos2.Base(), entity2->GetString( "origin" ) );
			UTIL_StringToVector( rot2.Base(), entity2->GetString( "angles" ) );

			if ( CloseEnough( pos1.x, pos2.x, 2.f ) && CloseEnough( pos1.y, pos2.y, 2.f ) && CloseEnough( pos1.z, pos2.z, 2.f ) && CloseEnough( rot1.x, rot2.x, 2.f ) && CloseEnough( rot1.y, rot2.y, 2.f ) && CloseEnough( rot1.z, rot2.z, 2.f ) )
			{
				DevMsg(1, "Found matching lights at positions %f %f %f and %f %f %f of types %d and %d\n", pos1.x, pos1.y, pos1.z, pos2.x, pos2.y, pos2.z, type1, type2 );
				SpotLightPair_t& pair = spotLightPairs[spotLightPairs.AddToTail()];
				pair.light = type1 == 1 ? entity1 : entity2;
				pair.spotlight = type1 != 1 ? entity1 : entity2;
				break;
			}
		}
	}

	static const char *const timeKeys[] =
	{
		"enable_from", "enable_to", "enable_from_hour", "enable_to_hour",
		"time_toggle_shadows", "time_toggle_volumetrics"
	};

#define COPY_LIGHT_DATA( name ) pair.spotlight->SetString( name, pair.light->GetString( name ) )

	const int numPairs = spotLightPairs.Count();
	for ( int i = 0; i < numPairs; ++i )
	{
		SpotLightPair_t& pair = spotLightPairs[i];
		vmfFile->RemoveSubKey( pair.light );
		COPY_LIGHT_DATA( "_light" );
		COPY_LIGHT_DATA( "_exponent" );
		COPY_LIGHT_DATA( "_cone" );
		COPY_LIGHT_DATA( "_inner_cone" );
		COPY_LIGHT_DATA( "_constant_attn" );
		COPY_LIGHT_DATA( "_linear_attn" );
		COPY_LIGHT_DATA( "_quadratic_attn" );
		for ( int k = 0; k < ARRAYSIZE( timeKeys ); ++k )
			if ( pair.light->FindKey( timeKeys[k] ) && !pair.spotlight->FindKey( timeKeys[k] ) )
				COPY_LIGHT_DATA( timeKeys[k] );
		pair.spotlight->SetInt( "light_type", 5 );
		pair.light->deleteThis();
	}

	const char* szParamDiffuse = GetLightParamName( LPARAM_DIFFUSE );
	const char* szParamLightType = GetLightParamName( LPARAM_LIGHTTYPE );
	const char* szParamSpotConeInner = GetLightParamName( LPARAM_SPOTCONE_INNER );
	const char* szParamSpotConeOuter = GetLightParamName( LPARAM_SPOTCONE_OUTER );
	const char* szParamPower = GetLightParamName( LPARAM_POWER );
	const char* szParamRadius = GetLightParamName( LPARAM_RADIUS );
	const char* szParamVisDist = GetLightParamName( LPARAM_VIS_DIST );
	const char* szParamVisRange = GetLightParamName( LPARAM_VIS_RANGE );
	const char* szParamShadowDist = GetLightParamName( LPARAM_SHADOW_DIST );
	const char* szParamShadowRange = GetLightParamName( LPARAM_SHADOW_RANGE );
	const char* szParamVolumeSamples = GetLightParamName( LPARAM_VOLUME_SAMPLES );

	bool bCreatedGlobalLight = bMapHasGlobalLight;
	CUtlVector<Vector> convertedPositions;
	//CUtlVector<const dworldlight_t*> unspawnedLights;
	FOR_EACH_TRUE_SUBKEY( vmfFile, entity )
	{
		const int type = entity->GetInt( "light_type" );
		if ( type == -1 || ( type == 3 && bCreatedGlobalLight ))
			continue;

		Vector pos;
		QAngle rot;
		UTIL_StringToVector( pos.Base(), entity->GetString( "origin" ) );
		if ( KeyValues* angle = entity->FindKey( "angles" ) ) {
			UTIL_StringToVector( rot.Base(), angle->GetString() );
			if (type == 1 && entity->GetInt("pitch") != 0)
				rot.x = -entity->GetInt("pitch");

		}
		else
			rot = vec3_angle;

		if ( type == 3 )
		{
			rot.x = -entity->GetFloat( "pitch" );
			CDeferredLightGlobal* lightEntity = static_cast<CDeferredLightGlobal*>( CBaseEntity::CreateNoSpawn( "light_deferred_global", pos, rot ) );
			if ( !lightEntity )
				break;

			const int sky = SkyProfile_FindByName( Weather_GetOriginalMapSkyname() );
			if ( sky != SKYPROFILE_NONE )
			{
				const SkyProfile_t &ref = SkyProfile_Get( sky );
				if ( ref.uFlags & SKYPROF_STATIC_INTERIOR )
					lightEntity->SetMapSun( rot, -1.0f );
				else if ( !( ref.uFlags & SKYPROF_MOONLIT_NIGHT ) )
					lightEntity->SetMapSun( rot, ref.flStartHour );
			}

			int color[4] = { 255, 255, 255, 200 };
			int ambient[4] = { 255, 255, 255, 20 };
			UTIL_StringToIntArray( color, 4, entity->GetString( "_light" ) );
			UTIL_StringToIntArray( ambient, 4, entity->GetString( "_ambient" ) );

			const float ds = r_deferred_autoenvlight_diffuse_intensity.GetFloat();
			const float asl = r_deferred_autoenvlight_ambient_intensity_low.GetFloat();
			const float ash = r_deferred_autoenvlight_ambient_intensity_high.GetFloat();

			lightEntity->KeyValue( "diffuse", UTIL_VarArgs("%d %d %d %f", color[0], color[1], color[2], color[3] * ds ) );
			lightEntity->KeyValue( "ambient_high", UTIL_VarArgs("%d %d %d %f", ambient[0], ambient[1], ambient[2], ambient[3] * ash ) );
			lightEntity->KeyValue( "ambient_low", UTIL_VarArgs("%d %d %d %f", ambient[0], ambient[1], ambient[2], ambient[3] * asl ) );
			lightEntity->KeyValue( "spawnflags", "3" );

			if ( DeferredVerboseLevel() >= 1 )
			{
				DevMsg( "CDeferredManagerServer: auto-create light_deferred_global at (%.1f %.1f %.1f) ang=(%.1f %.1f %.1f) diffuse=%s ambient=%s\n",
					XYZ( pos ), XYZ( rot ),
					entity->GetString( "_light" ),
					entity->GetString( "_ambient" ) );
			}

			DispatchSpawn( lightEntity );

			bCreatedGlobalLight = true;
			continue;
		}

		// HL2RPM: the compiled light at the same place (it used to take the first point
		// light of the map for every entity) gives the exact radius and cone
		for ( uint i = 0; i < lightCount; ++i )
		{
			const dworldlight_t& light = lights[i];
			if ( light.type != emit_spotlight && light.type != emit_point )
				continue;
			// Co-located fill, beam and switchable sources can have
			// different radii and independently animated lightstyles.
			if ( ( type == 0 ) != ( light.type == emit_point ) ||
				( type <= 1 && light.style != entity->GetInt( "style" ) ) )
				continue;
			if ( light.origin.DistToSqr( pos ) > 4.0f * 4.0f )
				continue;

			// (vrad's attenuation - also what it made of _fifty_percent_distance / _zero_percent_distance)
			entity->SetFloat( "_constant_attn", light.constant_attn );
			entity->SetFloat( "_linear_attn", light.linear_attn );
			entity->SetFloat( "_quadratic_attn", light.quadratic_attn );
			entity->SetInt( "_hl2rpm_compiled", 1 );

			if ( light.type == emit_point )
			{
				entity->SetFloat( "_distance", ComputeLightRadius( light ) );
				break;
			}

			QAngle ang;
			VectorAngles( light.normal, ang );
			rot = ang;
			entity->SetFloat( "_inner_cone", acos( clamp( light.stopdot, -1.0f, 1.0f ) ) * 180.f / M_PI_F );
			entity->SetFloat( "_cone", acos( clamp( light.stopdot2, -1.0f, 1.0f ) ) * 180.f / M_PI_F );
			entity->SetFloat( "_distance", ComputeLightRadius( light ) );
			break;
		}

		//out:
		CDeferredLight* lightEntity = static_cast<CDeferredLight*>( CBaseEntity::CreateNoSpawn( "light_deferred", pos, rot ) );
		if ( !lightEntity )
			break;

		int color[4] = { 255, 255, 255, 255 };
		UTIL_StringToIntArray( color, 4, entity->GetString( type == 2 ? "rendercolor" : "_light" ) );
		// point_spotlight (type 2) uses 3-component rendercolor (default 255 brightness);
		// paired light_spot + point_spotlight (type 5) keeps the authored 4th brightness component from _light.
		if ( type == 2 )
			color[3] = 255;

		char string[256];
			V_sprintf_safe( string, "%d %d %d %d", color[0], color[1], color[2], color[3] );
		lightEntity->KeyValue( szParamDiffuse, string );

		// classic "Initially dark" (light, light_spot) / "Start on" (point_spotlight)
		const int iClassicFlags = entity->GetInt( "spawnflags" );
		const bool bStartOn = ( type == 2 || type == 5 ) ? ( iClassicFlags & 1 ) != 0 : ( iClassicFlags & 1 ) == 0;
		int iDefFlags = bStartOn ? DEFLIGHT_ENABLED : 0;
		if ( type == 2 || type == 5 )
			iDefFlags |= DEFLIGHT_VOLUMETRICS_ENABLED;
		// Shadows: spots render one view, a point light six (cube map). Dim fill lights, which
		// are most of the point lights of a map, don't get any.
		{
			const float flI0 = ( Max( color[0], Max( color[1], color[2] ) ) / 255.0f ) * ( color[3] / 255.0f );
			const bool bSpotType = ( type == 1 || type == 2 || type == 5 );
			if ( bSpotType ? flI0 > 0.25f : flI0 > 0.8f )
				iDefFlags |= DEFLIGHT_SHADOW_ENABLED;
		}

		// classic light styles: flickering fluorescent tubes, pulsing lamps, candles...
		const int iStyle = entity->GetInt( "style" );
		float flStyleAmt = 0.0f, flStyleSpeed = 0.0f, flStyleSmooth = 0.0f, flStyleRandom = 0.0f;
		switch ( iStyle )
		{
		case 1: case 6: case 11: case 12:	// flicker
			flStyleAmt = 0.45f; flStyleSpeed = 6.0f; flStyleSmooth = 0.2f; flStyleRandom = 1.0f; break;
		case 10: case 13:					// fluorescent flicker, fast strobe
			flStyleAmt = 0.8f; flStyleSpeed = 12.0f; flStyleSmooth = 0.0f; flStyleRandom = 1.0f; break;
		case 2: case 5: case 7: case 8:		// slow / gentle pulse
			flStyleAmt = 0.4f; flStyleSpeed = ( iStyle == 2 ) ? 0.6f : 1.2f; flStyleSmooth = 1.0f; flStyleRandom = 0.0f; break;
		case 3: case 4: case 9:				// candles, slow strobe
			flStyleAmt = 0.3f; flStyleSpeed = 3.0f; flStyleSmooth = 0.6f; flStyleRandom = 0.8f; break;
		}
		if ( flStyleAmt > 0.0f )
		{
			iDefFlags |= DEFLIGHT_LIGHTSTYLE_ENABLED;
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_AMT ), flStyleAmt );
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_SPEED ), flStyleSpeed );
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_SMOOTH ), flStyleSmooth );
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_RANDOM ), flStyleRandom );
			lightEntity->KeyValue( GetLightParamName( LPARAM_STYLE_SEED ), RandomInt( 0, DEFLIGHT_SEED_MAX ) );
		}

		lightEntity->KeyValue( "spawnflags", UTIL_VarArgs( "%d", iDefFlags ) );
		lightEntity->KeyValue( "autoshadow", "0" );	// shadows chosen above (CDeferredLight::GetInitialDefFlags)
		if ( type == 1 || type == 5 )
		{
			lightEntity->KeyValue( szParamLightType, "1" );
			// classic cones are half angles, deferred lights take the full cone angle
			lightEntity->KeyValue( szParamSpotConeInner, entity->GetFloat( "_inner_cone" ) * 2.0f );
			lightEntity->KeyValue( szParamSpotConeOuter, entity->GetFloat( "_cone" ) * 2.0f );
			lightEntity->KeyValue( szParamPower, entity->GetFloat( "_exponent", 1.f ) );
			if ( type == 5 )
				lightEntity->KeyValue( szParamVolumeSamples, 50 );
			}
		else if ( type == 2 )
		{
			lightEntity->KeyValue( szParamLightType, "1" );
			const float flLen = Max( entity->GetFloat( "spotlightlength", 500.0f ), 64.0f );
			const float flW = Max( entity->GetFloat( "spotlightwidth", 50.0f ), 10.0f );
			// Convert beam width/length to physical cone angle (clamped to sane spotlight degrees)
			const float flCone = clamp( RAD2DEG( atan2f( flW * 2.0f, flLen ) ) * 2.0f, 18.0f, 75.0f );
			lightEntity->KeyValue( szParamSpotConeInner, flCone * 0.65f );
			lightEntity->KeyValue( szParamSpotConeOuter, flCone );
			lightEntity->KeyValue( szParamPower, 1 );
			lightEntity->KeyValue( szParamVolumeSamples, 50 );
		}
		else
		{
			lightEntity->KeyValue( szParamLightType, "0" );
			lightEntity->KeyValue( szParamPower, "1" );
		}

		const float radius = type == 2 ? Max( entity->GetFloat( "spotlightlength", 500.0f ), 64.0f ) : ComputeEntityLightRadius( entity, color );
		lightEntity->KeyValue( szParamRadius, radius );

		// HL2RPM: light and light_spot fall off as the engine's lights (EngineFalloffParam) - the spot's
		// _exponent is its cone's, not a distance curve. (point_spotlight and its paired light_spot - a
		// beam with volumetrics - keep their curve; the shader now ends it at the radius without an edge.)
		if ( ( type == 0 || type == 1 ) && r_deferred_convert_engine_falloff.GetBool() )
		{
			if ( entity->GetFloat( "_fifty_percent_distance" ) > 0.0f && !entity->GetInt( "_hl2rpm_compiled" ) )
			{
				// (no compiled light to take the curve from: half the light at that distance)
				const float flFifty = entity->GetFloat( "_fifty_percent_distance" );
				lightEntity->KeyValue( szParamPower, -flFifty * flFifty );
			}
			else
			{
				lightEntity->KeyValue( szParamPower, EngineFalloffParam( entity->GetFloat( "_constant_attn" ),
					entity->GetFloat( "_linear_attn" ), entity->GetFloat( "_quadratic_attn" ), radius ) );
			}
		}
		lightEntity->KeyValue( szParamVisDist, radius * 2 );
		lightEntity->KeyValue( szParamVisRange, radius * 1.25f );
		lightEntity->KeyValue( szParamShadowDist, radius * ( 5.f / 6.f ) );
		lightEntity->KeyValue( szParamShadowRange, radius * ( 2.f / 3.f ) );

		bool hasSchedule = false;
		for ( int k = 0; k < ARRAYSIZE( timeKeys ); ++k )
		{
			if ( KeyValues *key = entity->FindKey( timeKeys[k] ) )
			{
				lightEntity->KeyValue( timeKeys[k], key->GetString() );
				hasSchedule |= !Q_strnicmp( timeKeys[k], "enable_", 7 );
			}
		}

		if ( KeyValues* targetname = entity->FindKey( "targetname" ) )
			lightEntity->KeyValue( "targetname", targetname->GetString() );

		if ( KeyValues* parent = entity->FindKey( "parentname" ) )
			lightEntity->KeyValue( "parentname", parent->GetString() );

		if ( DeferredVerboseLevel() >= 1 )
		{
			DevMsg( "CDeferredManagerServer: auto-create light_deferred at (%.1f %.1f %.1f) ang=(%.1f %.1f %.1f) srcType=%d defType=%s radius=%.1f flags=%s\n",
				XYZ( pos ), XYZ( rot ),
				type,
				(type == 1 || type == 2 || type == 5) ? "spot" : "point",
				radius,
				(type == 2 || type == 5) ? "11" : "3" );
		}

		// The engine recomposes lightmaps on style changes. Keep the
		// original style authoritative for I/O, fade and flicker. Parents,
		// volumetrics and lights absent from VRAD stay fully dynamic.
		const bool named = entity->GetString( "targetname" )[0] != 0;
		const bool styleControlled = named && iStyle >= 32 && iStyle < MAX_LIGHTSTYLES;
		const bool fixed = !named && !hasSchedule && bStartOn && iStyle < 32;
		if ( type <= 1 && ( fixed || styleControlled ) && entity->GetInt( "_hl2rpm_compiled", 0 )
			&& !entity->GetString( "parentname" )[0] )
			lightEntity->MarkLightmapReplica();
		DispatchSpawn( lightEntity );
		convertedPositions.AddToTail( pos );
	}

	DevMsg( "CDeferredManagerServer: converted %d light entities (%d compiled lights in the map)\n", convertedPositions.Count(), (int)lightCount );

	// HL2RPM: the compiler removes unnamed light / light_spot entities and texture lights
	// (lights.rad: fluorescent panels, lamps' bulbs...) never had one: they only exist in
	// the world lights lump. Convert those too, or the deferred interiors stay dark.
	ConvertWorldLights( lights, (int)lightCount, convertedPositions );

	/*
	const int numUnspawnedLights = unspawnedLights.Count();
	for ( int i = 0; i < numUnspawnedLights; ++i )
	{
		const dworldlight_t* light = unspawnedLights[i];
		const float radius = ComputeLightRadius( *light );

		if ( radius == 0 )
			continue;

		CDeferredLight* lightEntity = static_cast<CDeferredLight*>( CBaseEntity::CreateNoSpawn( "light_deferred", light->origin, vec3_angle ) );
		if ( !lightEntity )
			break;

		Vector intensity = light->intensity;
		const float ratio = light->constant_attn + 100 * light->linear_attn + 100 * 100 * light->quadratic_attn;
		if ( ratio > 0 )
			VectorScale( light->intensity, 1.f / ratio, intensity );
		intensity *= 255.f;

		char string[256];
		V_sprintf_safe( string, "%f %f %f 255", intensity.x, intensity.y, intensity.z );
		lightEntity->KeyValue( szParamDiffuse, string );

		lightEntity->KeyValue( "spawnflags", "3" );
		lightEntity->KeyValue( "autoshadow", "0" );	// shadows chosen here (CDeferredLight::GetInitialDefFlags)
		if ( light->type == emit_spotlight )
		{
			QAngle angle;
			VectorAngles( light->normal, angle );
			lightEntity->SetAbsAngles( angle );
			lightEntity->KeyValue( szParamLightType, "1" );
			lightEntity->KeyValue( szParamSpotConeInner, acos( light->stopdot ) * 180.f / M_PI_F );
			lightEntity->KeyValue( szParamSpotConeOuter, acos( light->stopdot2 ) * 180.f / M_PI_F );
			lightEntity->KeyValue( szParamPower, light->exponent );
		}
		else
		{
			lightEntity->KeyValue( szParamLightType, "0" );
			lightEntity->KeyValue( szParamPower, "1" );
		}

		lightEntity->KeyValue( szParamRadius, radius );
		lightEntity->KeyValue( szParamVisDist, radius * 2 );
		lightEntity->KeyValue( szParamVisRange, radius * 1.25f );
		lightEntity->KeyValue( szParamShadowDist, radius * ( 5.f / 6.f ) );
		lightEntity->KeyValue( szParamShadowRange, radius * ( 2.f / 3.f ) );

		DispatchSpawn( lightEntity );
	}
	*/

	delete[] lights;
}

int CDeferredManagerServer::AddCookieTexture( const char *pszCookie )
{
	Assert( g_pStringTable_LightCookies != NULL );

	return  g_pStringTable_LightCookies->AddString( true, pszCookie );
}

void CDeferredManagerServer::AddWorldLight( CDeferredLight *l )
{
	CDeferredLightContainer *pC = FindAvailableContainer();

	if ( !pC )
		pC = assert_cast< CDeferredLightContainer* >( CreateEntityByName( "deferred_light_container" ) );

	pC->AddWorldLight( l );
}
