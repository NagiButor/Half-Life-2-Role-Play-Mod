// Offline FP16 probes for meridian_pose. Included only in the QA client.
// Both samples belong to one render frame, even when the material system
// queues the hardware commands. Nothing touches the game thread's buffers.
namespace MeridianTAAProbe
{
struct Window
{
	int slot, side, index, frame;
	int w, h, x, y, width, height;
	float jitterX, jitterY, time;
};
COMPILE_TIME_ASSERT( sizeof( Window ) == 52 );

static int s_iSlot;
static int s_iSample;
static int s_iCount;
// An optional crop is expressed in output pixels. Keep the legacy
// 720p recording exact so paired pose tests stay comparable.
static int s_x, s_y, s_width, s_height;
static bool s_custom;

CON_COMMAND_F( rpm_lab_pair, "QA only. Record paired HDR samples: slot count [x y width height].", FCVAR_CHEAT )
{
	if ( ( args.ArgC() != 3 && args.ArgC() != 7 ) || s_iSample < s_iCount )
	{
		Warning( "[taa-pair] Expected a free recorder and slot count [x y width height]\n" );
		return;
	}
	const int slot = atoi( args[1] );
	const int count = atoi( args[2] );
	if ( slot < 1 || slot > 20 || count < 1 || count > 150 )
	{
		Warning( "[taa-pair] Use slots 1 to 20 and lengths 1 to 150\n" );
		return;
	}
	s_custom = args.ArgC() == 7;
	s_x = s_custom ? atoi( args[3] ) : 432;
	s_y = s_custom ? atoi( args[4] ) : 160;
	s_width = s_custom ? atoi( args[5] ) : 384;
	s_height = s_custom ? atoi( args[6] ) : 256;
	if ( s_x < 0 || s_x > 1920 || s_y < 0 || s_y > 1080 ||
		s_width < 4 || s_width > 512 || s_height < 4 || s_height > 320 ||
		( ( s_x | s_y | s_width | s_height ) & 3 ) != 0 )
	{
		Warning( "[taa-pair] Use multiples of four, up to 512 x 320 pixels\n" );
		return;
	}
	g_pFullFileSystem->CreateDirHierarchy( "logs/meridian", "MOD_WRITE" );
	// Map startup and file I/O can shift a gesture by several Halton
	// phases even with a fixed simulation step. Start the same phase
	// and discard the pre-roll history for every isolated QA take.
	s_iTAAJitterIdx = 0;
	s_bTAAHistoryValid = false;
	s_iSlot = slot;
	s_iSample = 0;
	s_iCount = count;
}

static void Read( Window sample, bool last )
{
	CMatRenderContextPtr context( materials );
	if ( context->GetCallQueue() )
		return;

	// Keep a few adjacent frames together on slow disks. Each side has a
	// bounded staging buffer on the render thread. The reader rejects
	// incomplete sequences if recording stops early.
	static CUtlVector<unsigned char> pending[2];
	CUtlVector<unsigned char> &bytes = pending[sample.side];
	if ( sample.index == 0 )
		bytes.RemoveAll();
	const int length = sample.width * sample.height * 8;
	const int start = bytes.AddMultipleToTail( sizeof( Window ) + length );
	unsigned char *p = bytes.Base() + start;
	memcpy( p, &sample, sizeof( sample ) );
	memset( p + sizeof( sample ), 0, length );
	context->ReadPixels( sample.x, sample.y, sample.width, sample.height,
		p + sizeof( sample ), IMAGE_FORMAT_RGBA16161616F );

	const int block = 12;
	if ( !last && ( sample.index + 1 ) % block != 0 )
		return;
	char path[96];
	V_snprintf( path, sizeof( path ), "logs/meridian/pair%02d_%d.f16", sample.slot, sample.side );
	FileHandle_t file = g_pFullFileSystem->Open( path, sample.index < block ? "wb" : "ab", "MOD_WRITE" );
	if ( !file || g_pFullFileSystem->Write( bytes.Base(), bytes.Count(), file ) != bytes.Count() )
		Warning( "[taa-pair] Failed writing %s\n", path );
	if ( file )
		g_pFullFileSystem->Close( file );
	bytes.RemoveAll();
	if ( last )
		bytes.Purge();
}

static void Capture( IMatRenderContext *context, ITexture *scene, ITexture *result, int frame, const taaData_t &taa )
{
	if ( s_iSample >= s_iCount )
		return;
	const int inW = scene->GetActualWidth(), inH = scene->GetActualHeight();
	const int outW = result->GetActualWidth(), outH = result->GetActualHeight();
	const bool display = ( outW == 1280 && outH == 720 ) || ( s_custom && outW == 1920 && outH == 1080 );
	const bool scale = ( inW == outW && inH == outH ) || ( 4 * inW == 3 * outW && 4 * inH == 3 * outH );
	if ( scene->GetImageFormat() != IMAGE_FORMAT_RGBA16161616F ||
		result->GetImageFormat() != IMAGE_FORMAT_RGBA16161616F || !display || !scale ||
		s_x + s_width > outW || s_y + s_height > outH )
	{
		Warning( "[taa-pair] Expected an in-bounds HDR crop at 720p or 1080p, 75%% or native\n" );
		s_iCount = 0;
		return;
	}
	const bool last = s_iSample + 1 == s_iCount;
	for ( int side = 0; side < 2; ++side )
	{
		ITexture *tex = side ? result : scene;
		const int w = tex->GetActualWidth(), h = tex->GetActualHeight();
		Window sample = { s_iSlot, side, s_iSample, frame, w, h,
			w * s_x / outW, h * s_y / outH, w * s_width / outW, h * s_height / outH,
			taa.matCurW2S[2][2], taa.matCurW2S[2][3], gpGlobals->curtime };
		context->PushRenderTargetAndViewport( tex, 0, 0, w, h );
		if ( ICallQueue *queue = context->GetCallQueue() )
			queue->QueueCall( &Read, sample, last );
		else
			Read( sample, last );
		context->PopRenderTargetAndViewport();
	}
	++s_iSample;
	if ( last )
		Msg( "[taa-pair] submitted %d frames for slot %d\n", s_iCount, s_iSlot );
}
}
