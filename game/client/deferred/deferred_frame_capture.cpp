// Local frame-time capture for a walk, drive or a controlled camera path.
// Samples game updates on the main thread. GPU capture and video recording
// can be turned off independently. No file IO runs in the measured interval.
#include "cbase.h"
#include "igamesystem.h"
#include "deferred/deferred_gpuprof.h"
#include "filesystem.h"
#include "tier0/fasttimer.h"
#include "tier1/utlbuffer.h"
#include <time.h>

#include "tier0/memdbgon.h"

namespace
{
struct MeridianFrame_t
{
	float elapsed;
	float frameMs;
	float beforeViewMs;
	float viewMs;
	int gpuSequence;
	float gpuMs, gpuPeriodMs, queueMs, workerMs;
	Vector origin;
	QAngle angles;
	int frame;
};

static int CompareMs( const float *a, const float *b )
{
	return ( *a > *b ) - ( *a < *b );
}

class CMeridianCapture : public CAutoGameSystemPerFrame
{
public:
	CMeridianCapture() : CAutoGameSystemPerFrame( "MeridianCapture" ), m_duration( 0 ), m_start( 0 ), m_last( 0 ), m_pre( 0 ), m_post( 0 ) {}

	void Start( int seconds )
	{
		if ( m_duration )
		{
			Msg( "[frames] Already recording. Enter rpm_record_frames stop to finish.\n" );
			return;
		}
		if ( !engine->IsInGame() || !C_BasePlayer::GetLocalPlayer() )
		{
			Msg( "[frames] Start the capture in a map.\n" );
			return;
		}
		const int duration = clamp( seconds, 1, 300 );
		m_frames.EnsureCapacity( duration * 300 );
		m_duration = duration;
		m_haveGPU = false;
		m_gpuSequence = 0;
		m_start = m_last = m_pre = m_post = 0;
		Msg( "[frames] %s, %d seconds. Use rpm_record_frames stop to finish early.\n",
			engine->GetLevelName(), m_duration );
	}

	// Match the full outer RenderView window, including G-buffer and
	// post-processing. IGameSystem::PreRender/PostRender can also be
	// called by individual subviews in the middle of that window.
	void BeginView()
	{
		if ( m_duration && !m_pre )
			m_pre = Plat_FloatTime();
	}

	void EndView( int sequence )
	{
		if ( m_duration && m_pre )
		{
			m_post = Plat_FloatTime();
			m_gpuSequence = sequence;
		}
	}

	void Update( float ) OVERRIDE
	{
		if ( !m_duration )
			return;
		C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
		if ( !player )
		{
			Stop();
			return;
		}
		const double now = Plat_FloatTime();
		if ( !m_last )
		{
			m_start = m_last = now;
			m_gpuSequence = 0;
			m_pre = m_post = 0;
			return;
		}
		if ( now <= m_last )
			return;

		const int index = m_frames.AddToTail();
		MeridianFrame_t &row = m_frames[index];
		row.elapsed = (float)( now - m_start );
		row.frameMs = float( ( now - m_last ) * 1000.0 );
		const bool hasView = ( m_pre >= m_last && m_post >= m_pre && m_post <= now );
		row.beforeViewMs = hasView ? float( ( m_pre - m_last ) * 1000.0 ) : 0.0f;
		row.viewMs = hasView ? float( ( m_post - m_pre ) * 1000.0 ) : 0.0f;
		m_pre = m_post = 0;
		row.gpuSequence = hasView ? m_gpuSequence : 0;
		row.gpuMs = row.gpuPeriodMs = row.queueMs = row.workerMs = 0.0f;
		m_gpuSequence = 0;
		m_haveGPU |= row.gpuSequence > 0;
		if ( m_haveGPU && index >= RESOLVE_LAG )
			Resolve( index - RESOLVE_LAG );
		row.frame = gpGlobals->framecount;
		// setpos expects the player's feet, not the eye or viewmodel.
		row.origin = player->GetAbsOrigin();
		engine->GetViewAngles( row.angles );
		m_last = now;
		if ( row.elapsed >= m_duration || m_frames.Count() >= 120000 )
			Stop();
	}

	void LevelShutdownPreEntity() OVERRIDE { Stop(); }

	void Stop()
	{
		m_duration = 0;
		const int n = m_frames.Count();
		if ( n > 0 )
		{
			CUtlVector<float> times;
			times.EnsureCapacity( n );
			int over = 0;
			for ( int i = 0; i < n; ++i )
			{
				const float dt = m_frames[i].frameMs;
				times.AddToTail( dt );
				if ( dt > 1000.f / 60.0f )
					++over;
			}
			times.Sort( CompareMs );
			Msg( "[frames] samples=%d seconds=%.3f fps=%.2f p50_ms=%.3f p95_ms=%.3f "
				"p99_ms=%.3f worst_ms=%.3f over60=%d\n", n, m_last - m_start,
				n / ( m_last - m_start ), times[( n * 50 - 1 ) / 100],
				times[( n * 95 - 1 ) / 100], times[( n * 99 - 1 ) / 100], times.Tail(), over );
			if ( !WriteCSV() )
				Warning( "[frames] Failed to write complete frame log in logs/meridian.\n" );
		}
		m_frames.Purge();
	}

private:
	// Older than the outstanding query ring, younger than the results ring.
	enum { RESOLVE_LAG = 16 };
	void Resolve( int i )
	{
		MeridianFrame_t &r = m_frames[i];
		GPUProf_ReadInterval( r.gpuSequence, r.gpuMs, r.gpuPeriodMs, r.queueMs, r.workerMs );
		// An isolated capture must not count time before its first frame.
		if ( i == 0 || m_frames[i - 1].gpuSequence + 1 != r.gpuSequence )
			r.gpuPeriodMs = 0.0f;
	}

	bool WriteCSV()
	{
		if ( !g_pFullFileSystem )
			return false;
		g_pFullFileSystem->CreateDirHierarchy( "logs/meridian", "MOD_WRITE" );
		char path[MAX_PATH];
		const unsigned int stamp = (unsigned int)time( NULL );
		int id = 0;
		do
		{
			V_snprintf( path, sizeof( path ), "logs/meridian/frames_%u_%02d.csv", stamp, id++ );
		}
		while ( g_pFullFileSystem->FileExists( path, "MOD_WRITE" ) );

		FileHandle_t file = g_pFullFileSystem->Open( path, "wb", "MOD_WRITE" );
		if ( file == FILESYSTEM_INVALID_HANDLE )
			return false;
		CUtlBuffer buf( 0, 65536, CUtlBuffer::TEXT_BUFFER );
		buf.Printf( "frame,seconds,frame_ms,x,y,z,pitch,yaw,roll,before_view_ms,view_ms%s\n",
			m_haveGPU ? ",gpu_ms,gpu_period_ms,gpu_sequence,queue_ms,worker_ms" : "" );
		if ( m_haveGPU )
		{
			// Results still in flight at stop stay zero (missing), never flush.
			for ( int j = Max( 0, m_frames.Count() - RESOLVE_LAG ); j < m_frames.Count(); ++j )
				Resolve( j );
		}
		bool complete = true;
		for ( int i = 0; i < m_frames.Count(); ++i )
		{
			const MeridianFrame_t &r = m_frames[i];
			buf.Printf( "%d,%.6f,%.5f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.5f,%.5f", r.frame,
				r.elapsed, r.frameMs, r.origin.x, r.origin.y, r.origin.z, r.angles.x, r.angles.y, r.angles.z,
				r.beforeViewMs, r.viewMs );
			if ( m_haveGPU )
				buf.Printf( ",%.5f,%.5f,%d,%.5f,%.5f", r.gpuMs, r.gpuPeriodMs, r.gpuSequence, r.queueMs, r.workerMs );
			buf.Printf( "\n" );
			if ( buf.TellPut() > 64000 || i + 1 == m_frames.Count() )
			{
				if ( g_pFullFileSystem->Write( buf.Base(), buf.TellPut(), file ) != buf.TellPut() )
				{
					complete = false;
					break;
				}
				buf.Clear();
			}
		}
		g_pFullFileSystem->Close( file );
		if ( complete )
			Msg( "[frames] Wrote %s\n", path );
		return complete;
	}

	int m_duration;
	int m_gpuSequence;
	bool m_haveGPU;
	double m_start, m_last;
	double m_pre, m_post;
	CUtlVector<MeridianFrame_t> m_frames;
} g_MeridianCapture;
}

void MeridianCapture_BeginView() { g_MeridianCapture.BeginView(); }
void MeridianCapture_EndView( int sequence ) { g_MeridianCapture.EndView( sequence ); }

CON_COMMAND( rpm_record_frames, "Capture wall-clock frame times, player origin and view angles to logs/meridian: [seconds 1..300 | stop]" )
{
	if ( args.ArgC() > 1 && !V_stricmp( args[1], "stop" ) )
		g_MeridianCapture.Stop();
	else
		g_MeridianCapture.Start( args.ArgC() > 1 ? V_atoi( args[1] ) : 60 );
}

// A noclip benchmark can have a valid eye point while the player hull
// starts inside a prop. Validate potential poses without moving the actor.
static bool TestRoutePosition( C_BasePlayer *player, const Vector &feet, trace_t &hit )
{
	UTIL_TraceHull( feet, feet, player->GetPlayerMins(), player->GetPlayerMaxs(),
		MASK_PLAYERSOLID, player, COLLISION_GROUP_PLAYER_MOVEMENT, &hit );
	return !hit.startsolid && !hit.allsolid;
}

CON_COMMAND_F( rpm_check_camera, "Check benchmark feet position and suggest a nearby clear spot: x y z", FCVAR_CHEAT )
{
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	if ( !player || args.ArgC() != 4 )
	{
		Msg( "rpm_check_camera x y z  (player origin, not eye position)\n" );
		return;
	}
	Vector p( V_atof( args[1] ), V_atof( args[2] ), V_atof( args[3] ) );
	if ( !p.IsValid() || p.LengthSqr() > 3.0f * MAX_COORD_FLOAT * MAX_COORD_FLOAT )
		return;

	trace_t hit;
	const bool valid = TestRoutePosition( player, p, hit );
	const int eye = enginetrace->GetPointContents( p + player->GetViewOffset() );
	Msg( "[camera] %.1f %.1f %.1f hull=%s eye=%s\n", p.x, p.y, p.z, valid ? "ok" : "solid", ( eye & MASK_SOLID ) ? "solid" : "ok" );
	if ( valid )
		return;
	// Keep the search bounded even in a large solid region. Prefer no
	// horizontal shift to preserve the composition of the existing shot.
	static const Vector offsets[] =
	{
		Vector(0,0,1), Vector(1,0,0), Vector(-1,0,0), Vector(0,1,0), Vector(0,-1,0),
		Vector(1,1,0), Vector(-1,1,0), Vector(1,-1,0), Vector(-1,-1,0),
		Vector(1,0,1), Vector(-1,0,1), Vector(0,1,1), Vector(0,-1,1), Vector(0,0,-1)
	};
	int printed = 0;
	for ( int radius = 4; radius <= 256; radius *= 2 )
	{
		for ( int n = 0; n < ARRAYSIZE( offsets ); ++n )
		{
			Vector alt = p + offsets[n] * radius;
			if ( TestRoutePosition( player, alt, hit ) )
			{
				Msg( "[camera] try setpos %.1f %.1f %.1f\n", alt.x, alt.y, alt.z );
				if ( ++printed == 3 )
					return;
			}
		}
	}
}
