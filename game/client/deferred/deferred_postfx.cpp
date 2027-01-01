//========= HL2RPM ============================================================//
//
// Purpose: Post-processing of the final frame for the deferred renderer.
//
// The GI makes interiors as dark as they are compared to the street - which needs
// what the eye does: adapt. And a modern image wants the rest of the camera too:
//  - eye adaptation: the average (log) luminance of the frame, center weighted, is
//    measured on the GPU (frame -> 32x18 blocks -> 1x1) and followed with a delay -
//    fast toward a brighter scene, slower into the dark; the exposure brightens a
//    dark room only part of the way (r_hl2rpm_exposure_adapt), so it stays darker
//    than the street. All on the GPU: nothing is read back.
//  - bloom: the bright part of the frame (x exposure, soft threshold) through a
//    chain of 5 half-size levels and back (13 tap downsample, tent upsample - wide
//    and smooth, no blocky spikes), plus lens dirt it lights up;
//  - a soft shoulder for the highlights an exposure above 1 pushes past white,
//    saturation, color balance, an S-curve of contrast;
//  - vignette, film grain, chromatic aberration toward the corners, contrast
//    adaptive sharpening (FXAA softens a little).
// The engine's own HDR exposure and bloom (maps compiled with HDR) are turned off
// while this runs: they only reached the forward materials, not the deferred ones.
//
//=============================================================================//

#include "cbase.h"
#ifdef MERIDIAN_TAA_PROBE
#include "filesystem.h"
#endif
#include "viewrender.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_postfx.h"
#include "materialsystem/deferred_coverage.h"
#include "materialsystem/deferred_pose_motion.h"
#include "c_baseanimating.h"
#include "bone_setup.h"
#include "deferred/deferred_rt.h"

#include "materialsystem/itexture.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "view_shared.h"
#include "tier1/KeyValues.h"
#include "tier1/callqueue.h"
#include "vtf/vtf.h"
#include "bitmap/imageformat.h"
#include "pixelwriter.h"
#include "weather/c_weather_system.h"
#include "weather/weather_render.h"

#include "tier0/memdbgon.h"

extern bool g_bUseCustomAutoExposureMin;
extern bool g_bUseCustomAutoExposureMax;
extern bool g_bUseCustomBloomScale;
extern float g_flCustomAutoExposureMin;
extern float g_flCustomAutoExposureMax;
extern float g_flCustomBloomScale;

static ConVar r_hl2rpm_map_meter( "r_hl2rpm_map_meter", "1", 0,
	"Meridian exposure response to broad highlights at the map's authored hour", true, 0, true, 1 );
static ConVar r_hl2rpm_map_scatter( "r_hl2rpm_map_scatter", "0.115", 0,
	"Fraction of scene radiance scattered through Meridian bloom at the map's authored hour", true, 0, true, 0.35f );
static ConVar r_hl2rpm_map_tonemap( "r_hl2rpm_map_tonemap", "1", 0,
	"Follow the map exposure limits and bloom at its original sky settings in Meridian mode", true, 0, true, 1 );

static ConVar r_hl2rpm_post( "r_hl2rpm_post", "1", FCVAR_ARCHIVE,
	"Post-processing of the frame (deferred renderer): eye adaptation, bloom, filmic tonemapping, grading, lens effects" );
static ConVar r_hl2rpm_tonemap( "r_hl2rpm_tonemap", "1", FCVAR_ARCHIVE,
	"Filmic HDR tonemapper: 0 = Legacy Soft-Shoulder, 1 = AgX Punchy (default), 2 = ACES Filmic, 3 = Khronos PBR Neutral, 4 = Meridian", true, 0.0f, true, 4.0f );
static ConVar r_hl2rpm_exposure_bias( "r_hl2rpm_exposure_bias", "1.0", FCVAR_ARCHIVE,
	"Manual exposure multiplier before filmic tonemapping", true, 0.25f, true, 4.0f );
static ConVar r_hl2rpm_exposure( "r_hl2rpm_exposure", "1", FCVAR_ARCHIVE,
	"Eye adaptation: dark places brighten up after a moment, bright ones dim down" );
static ConVar r_hl2rpm_exposure_key( "r_hl2rpm_exposure_key", "0.18", 0,
	"Eye adaptation: average linear luminance of the frame that keeps the exposure at 1", true, 0.001f, true, 1.0f );
static ConVar r_hl2rpm_exposure_adapt( "r_hl2rpm_exposure_adapt", "0.65", 0,
	"Eye adaptation: how far the eye adapts (0 = not at all, 1 = every scene to the same brightness)", true, 0.0f, true, 1.0f );
static ConVar r_hl2rpm_exposure_min( "r_hl2rpm_exposure_min", "0.55", 0,
	"Eye adaptation: lowest exposure (bright scenes)", true, 0.1f, true, 1.0f );
static ConVar r_hl2rpm_exposure_max( "r_hl2rpm_exposure_max", "3.5", 0,
	"Eye adaptation: highest exposure (dark rooms by day)", true, 1.0f, true, 16.0f );
static ConVar r_hl2rpm_exposure_max_submerged( "r_hl2rpm_exposure_max_submerged", "2.25", 0,
	"Maximum exposure in dense immersion fog and near moving water (0 = use normal ceiling)", true, 0, true, 16 );
static ConVar r_hl2rpm_exposure_max_night( "r_hl2rpm_exposure_max_night", "3.0", 0,
	"Eye adaptation: highest exposure when the whole world is dark (night) - the night stays night", true, 1.0f, true, 16.0f );
static ConVar r_hl2rpm_exposure_tau_bright( "r_hl2rpm_exposure_tau_bright", "0.7", 0,
	"Eye adaptation: seconds to get used to a brighter scene", true, 0.01f, true, 30.0f );
static ConVar r_hl2rpm_exposure_tau_dark( "r_hl2rpm_exposure_tau_dark", "2.5", 0,
	"Eye adaptation: seconds to get used to a darker scene", true, 0.01f, true, 30.0f );
static ConVar r_hl2rpm_exposure_debug( "r_hl2rpm_exposure_debug", "0", 0,
	"Eye adaptation: print the measured / adapted luminance and the exposure twice a second" );

extern ConVar r_deferred_volumetrics_blur;
static ConVar r_hl2rpm_packed_shafts( "r_hl2rpm_packed_shafts", "1", FCVAR_NONE,
	"Store quarter-resolution depth with volumetric light during the bilateral blur" );
static ConVar r_hl2rpm_bloom( "r_hl2rpm_bloom", "1", FCVAR_ARCHIVE, "Bloom: the glow around bright light" );
static ConVar r_hl2rpm_bloom_strength( "r_hl2rpm_bloom_strength", "0.045", 0, "Bloom strength", true, 0.0f, true, 2.0f );
static ConVar r_hl2rpm_bloom_threshold( "r_hl2rpm_bloom_threshold", "1.55", 0, "Bloom: linear HDR brightness (after exposure) it starts at", true, 0.0f, true, 8.0f );
static ConVar r_hl2rpm_bloom_knee( "r_hl2rpm_bloom_knee", "0.5", 0, "Bloom: softness of the threshold", true, 0.01f, true, 4.0f );
static ConVar r_hl2rpm_lensdirt( "r_hl2rpm_lensdirt", "0.08", 0, "Bloom: lens dirt lit by bright light", true, 0.0f, true, 4.0f );

static ConVar r_hl2rpm_grade( "r_hl2rpm_grade", "1", FCVAR_ARCHIVE, "Color grading: contrast, saturation, soft highlights" );
static ConVar r_hl2rpm_contrast( "r_hl2rpm_contrast", "0.0", 0, "Color grading: extra S-curve of contrast (0..1; AgX/ACES already provide filmic contrast)", true, 0.0f, true, 1.0f );
static ConVar r_hl2rpm_saturation( "r_hl2rpm_saturation", "1.04", 0, "Color grading: saturation", true, 0.0f, true, 2.0f );
static ConVar r_hl2rpm_shoulder( "r_hl2rpm_shoulder", "0.7", 0, "Color grading: where the highlights start to roll off (0.5..1)", true, 0.3f, true, 1.0f );
static ConVar r_hl2rpm_tint( "r_hl2rpm_tint", "1 1 1", 0, "Color grading: color balance (r g b)" );

static ConVar r_hl2rpm_lens( "r_hl2rpm_lens", "1", FCVAR_ARCHIVE, "Lens effects: vignette, film grain, chromatic aberration" );
static ConVar r_hl2rpm_vignette( "r_hl2rpm_vignette", "0.2", 0, "Lens: vignette (darker corners)", true, 0.0f, true, 1.0f );
static ConVar r_hl2rpm_grain( "r_hl2rpm_grain", "0.0", 0, "Lens: film grain", true, 0.0f, true, 0.2f );
static ConVar r_hl2rpm_ca( "r_hl2rpm_ca", "0.0", 0, "Lens: chromatic aberration at the corners (pixels)", true, 0.0f, true, 8.0f );
static ConVar r_hl2rpm_flare( "r_hl2rpm_flare", "0.5", 0, "Lens: flare of the sun (ghosts along the line through the center of the frame, a halo)", true, 0.0f, true, 4.0f );
static ConVar r_hl2rpm_flare_threshold( "r_hl2rpm_flare_threshold", "0.06", 0, "Lens flare: brightness of the bloom at the sun it starts at", true, 0.0f, true, 4.0f );
static ConVar r_hl2rpm_flare_debug( "r_hl2rpm_flare_debug", "0", 0, "Lens flare: print where the sun is on screen and what the visibility trace hit, twice a second" );
// HL2RPM: the glare of the sun (see hl2rpm_postfx_ps30)
static ConVar r_hl2rpm_glare( "r_hl2rpm_glare", "1.0", FCVAR_ARCHIVE, "Lens: glare of the sun - the soft glow around it, over the edge of what it stands behind (0 = off)", true, 0.0f, true, 4.0f );
static ConVar r_hl2rpm_sharpen( "r_hl2rpm_sharpen", "0.58", FCVAR_ARCHIVE, "Sharpening of the frame (contrast adaptive, 0..1)", true, 0.0f, true, 1.0f );

static ConVar r_hl2rpm_dof( "r_hl2rpm_dof", "1", FCVAR_ARCHIVE,
	"Depth of field (what lies beyond the focus goes soft): 0 = off, 1 = while zoomed in and in dialogs, 2 = always", true, 0.0f, true, 2.0f );
static ConVar r_hl2rpm_dof_strength( "r_hl2rpm_dof_strength", "1", 0, "Depth of field: size of the blur (1 = an f/2.8 lens with the current field of view)", true, 0.0f, true, 16.0f );
static ConVar r_hl2rpm_dof_zoom( "r_hl2rpm_dof_zoom", "2", 0, "Depth of field: blur multiplier while zoomed in", true, 0.0f, true, 32.0f );
static ConVar r_hl2rpm_dof_dialog( "r_hl2rpm_dof_dialog", "4", 0, "Depth of field: blur multiplier in dialogs (a portrait lens)", true, 0.0f, true, 32.0f );
static ConVar r_hl2rpm_dof_always( "r_hl2rpm_dof_always", "1.5", 0, "Depth of field: blur multiplier of mode 2 while not zoomed", true, 0.0f, true, 32.0f );
static ConVar r_hl2rpm_dof_max( "r_hl2rpm_dof_max", "10", 0, "Depth of field: largest blur radius (pixels at 900 lines)", true, 1.0f, true, 32.0f );
static ConVar r_hl2rpm_dof_focus_time( "r_hl2rpm_dof_focus_time", "0.18", 0, "Depth of field: seconds the focus takes to follow what is in the middle of the screen", true, 0.01f, true, 5.0f );
static ConVar r_hl2rpm_dof_debug( "r_hl2rpm_dof_debug", "0", FCVAR_CHEAT, "Depth of field: 1 = show the circle of confusion (orange) and print the focus twice a second" );
static ConVar r_hl2rpm_bloom_quarter( "r_hl2rpm_bloom_quarter", "1", FCVAR_ARCHIVE,
	"Start HDR bloom pyramid directly at S/4 (480x270 @ 1080p) via 5-tap Karis box from full-res scene (drops 960x540 pre+up & duplicate SceneHalf copy)" );

#define LUM_BLOCKS_X 16
#define LUM_BLOCKS_Y 9
#define DIRT_W 512
#define DIRT_H 256

static const char *const kLumRTNames[2] = { "_rt_hl2rpm_lumtmp", "_rt_hl2rpm_lumcur" };

static CTextureReference g_tex_LumBlocks;
static CTextureReference g_tex_LumAvg;
static CTextureReference g_tex_Lum[2];
static CTextureReference g_tex_BloomA;
static CTextureReference g_tex_BloomB;
static CTextureReference g_tex_LensDirt;

static IMaterial *g_pMatLum0[2] = { NULL, NULL };			// [fuseVol]
static IMaterial *g_pMatLum1 = NULL;
static IMaterial *g_pMatLum2[2] = { NULL, NULL };			// [prevLumSlot]
static IMaterial *g_pMatBloomPreFull[2][2] = { { NULL, NULL }, { NULL, NULL } };	// [curLumSlot][fuseVol]
static IMaterial *g_pMatBloomPreHalf[2][2] = { { NULL, NULL }, { NULL, NULL } };	// [curLumSlot][fuseVol]
static IMaterial *g_pMatBloomDown[ POSTFX_LEVELS ];
static IMaterial *g_pMatBloomUp[ POSTFX_LEVELS ];
static IMaterial *g_pMatFinal[2][3] = {};			// [curLumSlot][fuseVol]
enum DoFPass { DOF_SINGLE, DOF_PREFILTER, DOF_DISK, DOF_RESOLVE, DOF_PASS_COUNT };
static IMaterial *g_pMatDoF[DOF_PASS_COUNT] = {};
static IMaterial *g_pMatHDRBlit = NULL;
static IMaterial *g_pMatSMAAEdge = NULL;
static IMaterial *g_pMatSMAAWeight = NULL;
static IMaterial *g_pMatSMAABlend = NULL;
static IMaterial *g_pMatTAAResolve = NULL;
static IMaterial *g_pMatTAADepthCopy = NULL;
static bool g_bMaterialsTried = false;
static bool g_bSMAATried = false;
static bool g_bTAATried = false;
static unsigned g_nPreparedShaftVariants = 0;
static bool g_bHasVolTexture = false;

static int s_iLumCur = 1;
static bool s_bResetAdaptation = true;
static float s_flDoFFocus = 512.0f;
static float s_flDoFDialog = 0.0f;

// HL2RPM TAA state (16-sample Halton(2,3) subpixel jitter + ping-pong FP16 HDR history)
static ConVar r_deferred_taa_alpha( "r_deferred_taa_alpha", "0.09", FCVAR_ARCHIVE,
	"TAA static frame blend factor (lower = smoother multi-frame SSAA; 0.06..0.12 recommended)", true, 0.03f, true, 0.5f );
static ConVar r_deferred_taa_gamma( "r_deferred_taa_gamma", "1.25", FCVAR_ARCHIVE,
	"TAA YCoCg variance clipping width (lower = stricter anti-ghosting, higher = smoother edges)", true, 0.5f, true, 2.5f );
static ConVar r_deferred_taa_jitter( "r_deferred_taa_jitter", "1.0", FCVAR_ARCHIVE,
	"TAA sub-pixel Halton(2,3) projection jitter scale (1.0 = full sub-pixel supersampling)", true, 0.0f, true, 1.5f );
static ConVar r_deferred_taa_disocc( "r_deferred_taa_disocc", "0.04", FCVAR_ARCHIVE,
	"TAA relative depth mismatch threshold for disocclusion / moving-object rejection", true, 0.005f, true, 0.25f );
static ConVar r_deferred_taa_debug( "r_deferred_taa_debug", "0", 0,
	"TAA debug overlay: 0 = off, 1 = motion vectors, 2 = disocclusion rejection mask, 3 = rigid object coverage, 4 = rigid depth region (green) and motion outside (blue), 5 = reactive smoke coverage", true, 0.0f, true, 5.0f );

// History is indexed by network slot and guarded by handle serial, model
// and frame. Never borrow a pose from another instance or a reflection.
struct DeferredObjectPose
{
	int serial;
	int frame;
	const model_t *model;
	matrix3x4_t transform;
};
static bool s_bMotionEnabled = false;
static bool s_bMotionDraw = false;
static VMatrix s_matTAACurW2S;
static Vector2D s_MotionMin, s_MotionMax;
static int s_nMoved = 0;
static DeferredObjectPose s_Poses[MAX_EDICTS];

void DeferredMotion_Enable( bool enabled )
{
	s_bMotionEnabled = enabled && DeferredObjectMotion_IsActive() && GetDefRT_Specular() &&
		GetDefRT_Specular()->GetImageFormat() == IMAGE_FORMAT_RGBA16161616;
	// Disabling object capture ends the draw scope. Keep its count until
	// the resolve later in the same frame.
	if ( enabled )
	{
		s_nMoved = 0;
		s_MotionMin.Init( 1, 1 );
		s_MotionMax.Init( 0, 0 );
	}
}

void DeferredMotion_BeginGBuffer()
{
	s_bMotionDraw = s_bMotionEnabled;
}

void DeferredMotion_EndGBuffer()
{
	s_bMotionDraw = false;
}

// The centre and corners do not always catch a single-pixel moving
// wire. Restrict the four extra depth taps to the union of the objects'
// current projected bounds. The projection here precedes jitter.
static void IncludeMotionBounds( IClientRenderable *renderable )
{
	if ( s_MotionMin.x <= 0 && s_MotionMin.y <= 0 && s_MotionMax.x >= 1 && s_MotionMax.y >= 1 )
		return;

	Vector lo, hi;
	renderable->GetRenderBoundsWorldspace( lo, hi );
	if ( lo.IsValid() && hi.IsValid() && hi.x >= lo.x && hi.y >= lo.y && hi.z >= lo.z )
	{
		int i = 0;
		for ( ; i < 8; ++i )
		{
			Vector4D corner( i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z, 1 );
			Vector4D clip;
			s_matTAACurW2S.V4Mul( corner, clip );
			if ( clip.w < 1.0f || !clip.IsValid() )
				break;

			const float invW = 1.0f / clip.w;
			const float u = clamp( clip.x * invW, 0.0f, 1.0f );
			const float v = clamp( clip.y * invW, 0.0f, 1.0f );
			s_MotionMin.x = Min( s_MotionMin.x, u );
			s_MotionMin.y = Min( s_MotionMin.y, v );
			s_MotionMax.x = Max( s_MotionMax.x, u );
			s_MotionMax.y = Max( s_MotionMax.y, v );
		}
		if ( i == 8 )
			return;
	}

	// Invalid bounds or across the eye plane. Be conservative.
	s_MotionMin.Init( 0, 0 );
	s_MotionMax.Init( 1, 1 );
}

static ConVar r_deferred_motion_pose( "r_deferred_motion_pose", "1", FCVAR_NONE,
	"Use nearby animated hitboxes for skinned TAA motion (0: model transform only)" );

struct DeferredJointHistory
{
	Vector centres[DeferredPosePacket::COUNT];
	int count;
	int set;
};

static DeferredJointHistory s_Joints[MAX_EDICTS];

static void SubmitPoseMotion( const DeferredPosePacket &packet )
{
	IDeferredPoseMotion *out = GetDeferredPoseMotion();
	if ( out )
		out->Submit( packet );
}

static bool CapturePoseMotion( C_BaseEntity *ent, bool continuous, const matrix3x4_t *rigid,
	DeferredPosePacket &out )
{
	DeferredJointHistory &history = s_Joints[ent->entindex()];
	const int previous = history.count;
	history.count = 0;
	if ( !GetDeferredPoseMotion() || !r_deferred_motion_pose.GetBool() )
		return false;

	C_BaseAnimating *anim = ent->GetBaseAnimating();
	C_BasePlayer *viewer = C_BasePlayer::GetLocalPlayer();
	if ( !anim || !viewer || ent == viewer ||
		ent->GetRenderOrigin().DistToSqr( viewer->EyePosition() ) > 768.0f * 768.0f )
		return false;

	CStudioHdr *studio = anim->GetModelPtr();
	const int set = anim->GetHitboxSet();
	if ( !studio || set < 0 || set >= studio->numhitboxsets() ) return false;
	const int count = studio->iHitboxCount( set );
	if ( count < 3 || count > DeferredPosePacket::COUNT ) return false;
	CBoneCache *bones = anim->GetBoneCache( studio );
	if ( !bones ) return false;

	const bool valid = continuous && previous == count && set == history.set;
	float maxError = 0;
	memset( &out, 0, sizeof( out ) );
	for ( int i = 0; i < count; ++i )
	{
		const mstudiobbox_t *box = studio->pHitbox( i, set );
		if ( box->bone < 0 || box->bone >= studio->numbones() ) return false;
		const matrix3x4_t *bone = bones->GetCachedBone( box->bone );
		if ( !bone ) return false;
		Vector p;
		VectorTransform( 0.5f * ( box->bbmin + box->bbmax ), *bone, p );
		if ( !p.IsValid() ) return false;
		if ( valid )
		{
			Vector predicted = p;
			if ( rigid )
				VectorTransform( p, *rigid, predicted );
			maxError = Max( maxError, history.centres[i].DistToSqr( predicted ) );
			const Vector step = history.centres[i] - p;
			for ( int k = 0; k < 3; ++k )
			{
				out.centres[i][k] = p[k];
				out.steps[i][k] = step[k];
			}
			const Vector size = box->bbmax - box->bbmin;
			out.centres[i][3] = clamp( ( size.x + size.y + size.z ) / 6.0f, 2.0f, 9.0f );
		}
		history.centres[i] = p;
	}
	history.count = count;
	history.set = set;
	// A single rigid transfer is exact for frozen poses and translations.
	// Never derive a limb velocity across a teleport or a sequence snap.
	if ( !valid || maxError < 0.015625f * 0.015625f || maxError > 48.0f * 48.0f )
		return false;
	static int counter;
	counter = counter % 0x7fffff + 1;
	out.token = counter;
	return true;
}

bool DeferredMotion_PushObject( IClientRenderable *renderable )
{
	if ( !s_bMotionDraw || !renderable ) return false;
	IClientUnknown *unknown = renderable->GetIClientUnknown();
	C_BaseEntity *ent = unknown ? unknown->GetBaseEntity() : NULL;
	if ( !ent || ent->entindex() <= 0 || ent->entindex() >= MAX_EDICTS ) return false;
#ifdef MAPBASE
	// In a first-person view DrawModel either hides this body or tags
	// the legs with DeferredSetLocalBody. defpass_gbuffer suppresses
	// object and joint vectors for that draw. Including its eye-level
	// bounds would force full-screen depth dilation on every step.
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	if ( ent == player )
	{
		if ( player->InFirstPersonView() && player->InPerspectiveView() &&
			 ( player->DrawingLegs() || !player->ShouldDrawThisPlayer() ) )
			return false;
	}
#endif
	const model_t *model = renderable->GetModel();
	if ( !model ) return false;

	DeferredObjectPose &pose = s_Poses[ent->entindex()];
	const int serial = ent->GetRefEHandle().ToInt();
	const int frame = gpGlobals->framecount;
	const matrix3x4_t &current = renderable->RenderableToWorldTransform();
	const bool continuous = pose.model == model && pose.serial == serial && frame == pose.frame + 1;
	const bool changed = continuous && memcmp( &current, &pose.transform, sizeof( current ) ) != 0;
	matrix3x4_t delta;
	if ( changed )
	{
		matrix3x4_t inverse;
		MatrixInvert( current, inverse );
		ConcatTransforms( pose.transform, inverse, delta );
	}
	DeferredPosePacket packet;
	const bool joints = CapturePoseMotion( ent, continuous, changed ? &delta : NULL, packet );
	pose.serial = serial;
	pose.frame = frame;
	pose.model = model;
	MatrixCopy( current, pose.transform );
	if ( !changed && !joints ) return false;
	IncludeMotionBounds( renderable );

	// RenderableToWorldTransform is rigid. Store previous minus current.
	CMatRenderContextPtr rc( materials );
	if ( joints )
	{
		if ( ICallQueue *queue = rc->GetCallQueue() )
			queue->QueueCall( &SubmitPoseMotion, packet );
		else
			SubmitPoseMotion( packet );
	}
	if ( changed )
	{
		for ( int i = 0; i < 3; ++i )
		{
			delta[i][i] -= 1.0f;
			rc->SetVectorRenderingParameter( VECTOR_RENDERPARM_PREV_X + i,
				Vector( delta[i][0], delta[i][1], delta[i][2] ) );
		}
		rc->SetVectorRenderingParameter( VECTOR_RENDERPARM_PREV_OFFSET, Vector( delta[0][3], delta[1][3], delta[2][3] ) );
	}
	rc->SetVectorRenderingParameter( VECTOR_RENDERPARM_OBJECT_MOTION,
		Vector( changed ? 1.0f : 0.0f, joints ? float( packet.token ) : 0.0f, 0 ) );
	++s_nMoved;
	return true;
}

void DeferredMotion_PopObject()
{
	CMatRenderContextPtr rc( materials );
	rc->SetVectorRenderingParameter( VECTOR_RENDERPARM_OBJECT_MOTION, vec3_origin );
}

static int s_iTAAJitterIdx = 0;
static int s_iTAAHistCur = 0;
static int s_nTAAStillFrames = 0;
static int s_iPrevTAADebug = 0;
static int s_iTAALastFrame = -100;
static int s_iTAALastW = 0, s_iTAALastH = 0;
static bool s_bTAAHistoryValid = false;
static bool s_bHaveTAAPrevMat = false;
static Vector s_vecTAACurCamPos( 0, 0, 0 ), s_vecTAACurCamFwd( 1, 0, 0 );
static Vector s_vecTAAPrevCamPos( 0, 0, 0 ), s_vecTAAPrevCamFwd( 1, 0, 0 );
static float s_flTAACurFov = 90.0f, s_flTAAPrevFov = 90.0f;
static VMatrix s_matTAAPrevW2S;

//-----------------------------------------------------------------------------
// Lens dirt: generated once (soft smudges and specks, more toward the edges)
//-----------------------------------------------------------------------------
class CLensDirtRegen : public ITextureRegenerator
{
public:
	virtual void RegenerateTextureBits( ITexture *pTexture, IVTFTexture *pVTFTexture, Rect_t *pSubRect )
	{
		const int w = pVTFTexture->Width();
		const int h = pVTFTexture->Height();
		CUtlVector< float > img;
		img.SetCount( w * h );
		for ( int i = 0; i < w * h; i++ )
			img[i] = 0.0f;

		unsigned int seed = 0x2F6B3A1Du;
		struct Rng
		{
			static float Next( unsigned int &s )
			{
				s = s * 1664525u + 1013904223u;
				return ( ( s >> 8 ) & 0xFFFFFF ) / 16777216.0f;
			}
		};

		// blobs: big and faint, small and stronger
		for ( int pass = 0; pass < 2; pass++ )
		{
			const int n = pass ? 260 : 70;
			for ( int b = 0; b < n; b++ )
			{
				const float cx = Rng::Next( seed ) * w;
				const float cy = Rng::Next( seed ) * h;
				const float r = pass ? 1.5f + Rng::Next( seed ) * 5.0f : 14.0f + Rng::Next( seed ) * 60.0f;
				const float a = pass ? 0.12f + Rng::Next( seed ) * 0.35f : 0.05f + Rng::Next( seed ) * 0.18f;
				// smudges: stretched along a random direction
				const float ang = Rng::Next( seed ) * 6.2831853f;
				const float stretch = pass ? 1.0f : 1.0f + Rng::Next( seed ) * 1.8f;
				const float ca = cosf( ang ), sa = sinf( ang );
				const int x0 = Max( 0, (int)( cx - r * stretch ) ), x1 = Min( w - 1, (int)( cx + r * stretch ) );
				const int y0 = Max( 0, (int)( cy - r * stretch ) ), y1 = Min( h - 1, (int)( cy + r * stretch ) );
				for ( int y = y0; y <= y1; y++ )
				{
					for ( int x = x0; x <= x1; x++ )
					{
						const float dx = x - cx, dy = y - cy;
						const float u = ( dx * ca + dy * sa ) / stretch;
						const float v = -dx * sa + dy * ca;
						const float d2 = ( u * u + v * v ) / ( r * r );
						if ( d2 >= 1.0f )
							continue;
						const float f = ( 1.0f - d2 ) * ( 1.0f - d2 );
						img[ y * w + x ] += a * f;
					}
				}
			}
		}

		CPixelWriter pixelWriter;
		pixelWriter.SetPixelMemory( pVTFTexture->Format(), pVTFTexture->ImageData( 0, 0, 0 ), pVTFTexture->RowSizeInBytes( 0 ) );
		for ( int y = 0; y < h; y++ )
		{
			pixelWriter.Seek( 0, y );
			for ( int x = 0; x < w; x++ )
			{
				// more dirt toward the edges of the lens
				const float ex = ( x + 0.5f ) / w * 2.0f - 1.0f;
				const float ey = ( y + 0.5f ) / h * 2.0f - 1.0f;
				const float edge = 0.3f + 0.7f * clamp( ( sqrtf( ex * ex + ey * ey ) - 0.25f ) / 0.9f, 0.0f, 1.0f );
				const int v = clamp( (int)( img[ y * w + x ] * edge * 255.0f + 0.5f ), 0, 255 );
				pixelWriter.WritePixel( v, v, v, 255 );
			}
		}
	}

	virtual void Release() {}
};
static CLensDirtRegen g_LensDirtRegen;

//-----------------------------------------------------------------------------
// Targets and materials
//-----------------------------------------------------------------------------
void InitPostFXRTs()
{
	const unsigned int flags = TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_RENDERTARGET;

	g_tex_LumBlocks.Shutdown();
	g_tex_LumBlocks.Init( materials->CreateNamedRenderTargetTextureEx2( "_rt_hl2rpm_lumblocks", LUM_BLOCKS_X, LUM_BLOCKS_Y,
		RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, flags | TEXTUREFLAGS_POINTSAMPLE, 0 ) );
	g_tex_LumAvg.Init( materials->CreateNamedRenderTargetTextureEx2( "_rt_hl2rpm_lumavg", 1, 1,
		RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, flags | TEXTUREFLAGS_POINTSAMPLE, 0 ) );
	// Only the two one-pixel accumulators require FP32. With a half-float
	// history the smaller log-space updates round away at high frame rates.
	g_tex_Lum[0].Init( materials->CreateNamedRenderTargetTextureEx2( kLumRTNames[0], 1, 1,
		RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA32323232F, MATERIAL_RT_DEPTH_NONE, flags | TEXTUREFLAGS_POINTSAMPLE, 0 ) );
	g_tex_Lum[1].Init( materials->CreateNamedRenderTargetTextureEx2( kLumRTNames[1], 1, 1,
		RT_SIZE_NO_CHANGE, IMAGE_FORMAT_RGBA32323232F, MATERIAL_RT_DEPTH_NONE, flags | TEXTUREFLAGS_POINTSAMPLE, 0 ) );

	// bloom levels: 1, 3, 5 in A, 2, 4 in B (a level is read while the next one is written).
	// HL2RPM: allocate A and B tightly for their packed mip rects instead of full-res RGBA16F
	// (at 1080p: A = 964x683, B = 484x345 -> ~6.6 MB instead of ~33.2 MB, saving ~26.6 MB VRAM).
	int bw = 0, bh = 0;
	materials->GetBackBufferDimensions( bw, bh );
	g_tex_BloomA.Shutdown();
	g_tex_BloomB.Shutdown();
	if ( bw > 0 && bh > 0 )
	{
		const int nBloomAW = Max( 64, ( bw + 1 ) / 2 + 4 );
		const int nBloomAH = Max( 64, ( bh + 1 ) / 2 + Max( 1, bh >> 3 ) + 8 );
		const int nBloomBW = Max( 32, ( bw >> 2 ) + 4 );
		const int nBloomBH = Max( 32, ( bh >> 2 ) + Max( 1, bh >> 4 ) + 8 );
		g_tex_BloomA.Init( materials->CreateNamedRenderTargetTextureEx2( "_rt_hl2rpm_bloomA", nBloomAW, nBloomAH,
			RT_SIZE_LITERAL, IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, flags, 0 ) );
		g_tex_BloomB.Init( materials->CreateNamedRenderTargetTextureEx2( "_rt_hl2rpm_bloomB", nBloomBW, nBloomBH,
			RT_SIZE_LITERAL, IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, flags, 0 ) );
	}
	else
	{
		g_tex_BloomA.Init( materials->CreateNamedRenderTargetTextureEx2( "_rt_hl2rpm_bloomA", 128, 128,
			RT_SIZE_FULL_FRAME_BUFFER_ROUNDED_UP, IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, flags, 0 ) );
		g_tex_BloomB.Init( materials->CreateNamedRenderTargetTextureEx2( "_rt_hl2rpm_bloomB", 128, 128,
			RT_SIZE_FULL_FRAME_BUFFER_ROUNDED_UP, IMAGE_FORMAT_RGBA16161616F, MATERIAL_RT_DEPTH_NONE, flags, 0 ) );
	}

	// the render targets lost their content (device reset): the adaptation starts over
	s_bResetAdaptation = true;
}

static ITexture *GetLensDirt()
{
	if ( !g_tex_LensDirt.IsValid() )
	{
		ITexture *pTex = materials->CreateProceduralTexture( "_rt_hl2rpm_lensdirt", TEXTURE_GROUP_OTHER,
			DIRT_W, DIRT_H, IMAGE_FORMAT_RGBA8888, TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_PROCEDURAL
			| TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT );
		if ( pTex )
		{
			pTex->SetTextureRegenerator( &g_LensDirtRegen );
			pTex->Download();
			g_tex_LensDirt.Init( pTex );
			pTex->DecrementReferenceCount();
		}
	}
	return g_tex_LensDirt;
}

static inline bool IsLevelInA( int k )
{
	return ( k & 1 ) != 0;
}

static const char *LevelRTName( int k )
{
	return IsLevelInA( k ) ? "_rt_hl2rpm_bloomA" : "_rt_hl2rpm_bloomB";
}

static IMaterial *MakeMaterial( const char *pszName, KeyValues *pKV )
{
	IMaterial *pMat = materials->CreateMaterial( pszName, pKV );
	if ( pMat )
		pMat->IncrementReferenceCount();
	return pMat;
}

static bool IsOk( IMaterial *pMat )
{
	return pMat && !pMat->IsErrorMaterial();
}

static bool EnsureMaterials()
{
	if ( !g_bMaterialsTried )
	{
		g_bMaterialsTried = true;
		GetLensDirt();

		ITexture *pVolRT = GetDefRT_VolumetricsBuffer( 0 );
		const char *pszVolName = ( pVolRT && !pVolRT->IsError() ) ? pVolRT->GetName() : "";
		g_bHasVolTexture = ( pszVolName && pszVolName[0] != '\0' );

		// Immutable material variants avoid any per-frame IMaterialVar mutation under mat_queue_mode 2
		// and eliminate the 1x1 LumTmp -> LumCur copy via ping-ponging kLumRTNames[0/1].
		for ( int v = 0; v < 2; v++ )
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_LUM" );
			pKV->SetInt( "$pass", 0 );
			if ( v && g_bHasVolTexture )
			{
				pKV->SetString( "$voltexture", pszVolName );
				pKV->SetInt( "$fusevol", 1 );
			}
			else
			{
				pKV->SetInt( "$fusevol", 0 );
			}
			g_pMatLum0[v] = MakeMaterial( VarArgs( "__hl2rpm_lum0_v%d", v ), pKV );
		}
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_LUM" );
			pKV->SetInt( "$pass", 1 );
			pKV->SetString( "$basetexture", "_rt_hl2rpm_lumblocks" );
			g_pMatLum1 = MakeMaterial( "__hl2rpm_lum1", pKV );
		}
		for ( int s = 0; s < 2; s++ )
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_LUM" );
			pKV->SetInt( "$pass", 2 );
			pKV->SetString( "$basetexture", "_rt_hl2rpm_lumavg" );
			pKV->SetString( "$prevtexture", kLumRTNames[s] );
			g_pMatLum2[s] = MakeMaterial( VarArgs( "__hl2rpm_lum2_s%d", s ), pKV );
		}

		for ( int s = 0; s < 2; s++ )
		{
			for ( int v = 0; v < 2; v++ )
			{
				KeyValues *pKVFull = new KeyValues( "HL2RPM_BLOOM" );
				pKVFull->SetInt( "$pass", 0 );
				pKVFull->SetString( "$lumtexture", kLumRTNames[s] );
				if ( v && g_bHasVolTexture )
				{
					pKVFull->SetString( "$voltexture", pszVolName );
					pKVFull->SetInt( "$fusevol", 1 );
				}
				else
				{
					pKVFull->SetInt( "$fusevol", 0 );
				}
				g_pMatBloomPreFull[s][v] = MakeMaterial( VarArgs( "__hl2rpm_bloom_pre_s%d_v%d", s, v ), pKVFull );

				KeyValues *pKVHalf = new KeyValues( "HL2RPM_BLOOM" );
				pKVHalf->SetInt( "$pass", 0 );
				pKVHalf->SetString( "$lumtexture", kLumRTNames[s] );
				pKVHalf->SetString( "$scenetex", "_rt_hl2rpm_scene_half" );
				if ( v && g_bHasVolTexture )
				{
					pKVHalf->SetString( "$voltexture", pszVolName );
					pKVHalf->SetInt( "$fusevol", 1 );
				}
				else
				{
					pKVHalf->SetInt( "$fusevol", 0 );
				}
				g_pMatBloomPreHalf[s][v] = MakeMaterial( VarArgs( "__hl2rpm_bloom_pre_half_s%d_v%d", s, v ), pKVHalf );
			}
		}
		for ( int k = 0; k < POSTFX_LEVELS; k++ )
		{
			g_pMatBloomDown[k] = NULL;
			g_pMatBloomUp[k] = NULL;
		}
		for ( int k = 2; k < POSTFX_LEVELS; k++ )
		{
			// down k: reads level k - 1, writes level k
			KeyValues *pDown = new KeyValues( "HL2RPM_BLOOM" );
			pDown->SetInt( "$pass", 1 );
			pDown->SetInt( "$level", k - 1 );
			pDown->SetString( "$basetexture", LevelRTName( k - 1 ) );
			g_pMatBloomDown[k] = MakeMaterial( VarArgs( "__hl2rpm_bloom_down%d", k ), pDown );

			// up k: reads level k, added onto level k - 1
			KeyValues *pUp = new KeyValues( "HL2RPM_BLOOM" );
			pUp->SetInt( "$pass", 2 );
			pUp->SetInt( "$level", k );
			pUp->SetString( "$basetexture", LevelRTName( k ) );
			g_pMatBloomUp[k] = MakeMaterial( VarArgs( "__hl2rpm_bloom_up%d", k ), pUp );
		}

		for ( int s = 0; s < 2; s++ )
		{
			for ( int v = 0; v < ARRAYSIZE( g_pMatFinal[s] ); v++ )
			{
				KeyValues *pKV = new KeyValues( "HL2RPM_POSTFX" );
				pKV->SetString( "$bloomtexture", "_rt_hl2rpm_bloomA" );
				pKV->SetString( "$lumtexture", kLumRTNames[s] );
				pKV->SetString( "$dirttexture", "_rt_hl2rpm_lensdirt" );
				if ( v && g_bHasVolTexture )
				{
					pKV->SetString( "$voltexture", pszVolName );
					pKV->SetInt( "$fusevol", v );
				}
				else
				{
					pKV->SetInt( "$fusevol", 0 );
				}
				g_pMatFinal[s][v] = MakeMaterial( VarArgs( "__hl2rpm_postfx_s%d_v%d", s, v ), pKV );
			}
		}

		for ( int pass = 0; pass < DOF_PASS_COUNT; ++pass )
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_DOF" );
			pKV->SetInt( "$pass", pass );
			g_pMatDoF[pass] = MakeMaterial( VarArgs( "__hl2rpm_dof_%d", pass ), pKV );
		}
		g_pMatHDRBlit = MakeMaterial( "__hl2rpm_hdrblit", new KeyValues( "HL2RPM_HDRBLIT" ) );
	}

	bool bOk = IsOk( g_pMatLum0[0] ) && IsOk( g_pMatLum0[1] ) && IsOk( g_pMatLum1 )
		&& IsOk( g_pMatLum2[0] ) && IsOk( g_pMatLum2[1] );
	for ( int s = 0; s < 2; s++ )
	{
		for ( int v = 0; v < 2; v++ )
		{
			bOk = bOk && IsOk( g_pMatBloomPreFull[s][v] );
		}
		for ( int v = 0; v < ARRAYSIZE( g_pMatFinal[s] ); ++v )
			bOk = bOk && IsOk( g_pMatFinal[s][v] );
	}
	for ( int k = 2; k < POSTFX_LEVELS; k++ )
		bOk = bOk && IsOk( g_pMatBloomDown[k] ) && IsOk( g_pMatBloomUp[k] );
	return bOk;
}

void DeferredPostFX_ResetTAA()
{
	s_bTAAHistoryValid = false;
	s_bHaveTAAPrevMat = false;
	s_iTAALastFrame = -100;
	memset( s_Poses, 0, sizeof( s_Poses ) );
	s_nMoved = 0;
}

void DeferredPostFX_LightingCut()
{
	// Keep focus, dialogue state and object poses. The depth and radiance
	// history pair and the exposure meter must seed from the new lighting.
	s_bResetAdaptation = true;
	s_bTAAHistoryValid = false;
}

void DeferredPostFX_Reset()
{
	s_bResetAdaptation = true;
	s_flDoFFocus = 512.0f;
	s_flDoFDialog = 0.0f;
	DeferredPostFX_ResetTAA();
}

void DeferredPostFX_Shutdown()
{
	for ( int i = 0; i < 2; i++ )
	{
		if ( g_pMatLum0[i] ) { g_pMatLum0[i]->DecrementReferenceCount(); g_pMatLum0[i] = NULL; }
		if ( g_pMatLum2[i] ) { g_pMatLum2[i]->DecrementReferenceCount(); g_pMatLum2[i] = NULL; }
		for ( int v = 0; v < 2; v++ )
		{
			if ( g_pMatBloomPreFull[i][v] ) { g_pMatBloomPreFull[i][v]->DecrementReferenceCount(); g_pMatBloomPreFull[i][v] = NULL; }
			if ( g_pMatBloomPreHalf[i][v] ) { g_pMatBloomPreHalf[i][v]->DecrementReferenceCount(); g_pMatBloomPreHalf[i][v] = NULL; }
		}
		for ( int v = 0; v < ARRAYSIZE( g_pMatFinal[i] ); ++v )
		{
			if ( g_pMatFinal[i][v] ) { g_pMatFinal[i][v]->DecrementReferenceCount(); g_pMatFinal[i][v] = NULL; }
		}
	}
	if ( g_pMatLum1 ) { g_pMatLum1->DecrementReferenceCount(); g_pMatLum1 = NULL; }
	for ( int k = 0; k < POSTFX_LEVELS; k++ )
	{
		if ( g_bMaterialsTried && g_pMatBloomDown[k] ) { g_pMatBloomDown[k]->DecrementReferenceCount(); g_pMatBloomDown[k] = NULL; }
		if ( g_bMaterialsTried && g_pMatBloomUp[k] ) { g_pMatBloomUp[k]->DecrementReferenceCount(); g_pMatBloomUp[k] = NULL; }
	}
	for ( int pass = 0; pass < DOF_PASS_COUNT; ++pass )
	{
		if ( g_pMatDoF[pass] )
		{
			g_pMatDoF[pass]->DecrementReferenceCount();
			g_pMatDoF[pass] = NULL;
		}
	}
	if ( g_pMatHDRBlit ) { g_pMatHDRBlit->DecrementReferenceCount(); g_pMatHDRBlit = NULL; }
	if ( g_pMatSMAAEdge ) { g_pMatSMAAEdge->DecrementReferenceCount(); g_pMatSMAAEdge = NULL; }
	if ( g_pMatSMAAWeight ) { g_pMatSMAAWeight->DecrementReferenceCount(); g_pMatSMAAWeight = NULL; }
	if ( g_pMatSMAABlend ) { g_pMatSMAABlend->DecrementReferenceCount(); g_pMatSMAABlend = NULL; }
	if ( g_pMatTAAResolve ) { g_pMatTAAResolve->DecrementReferenceCount(); g_pMatTAAResolve = NULL; }
	if ( g_pMatTAADepthCopy ) { g_pMatTAADepthCopy->DecrementReferenceCount(); g_pMatTAADepthCopy = NULL; }
	g_bMaterialsTried = false;
	g_bSMAATried = false;
	g_bTAATried = false;
	g_bHasVolTexture = false;
	g_nPreparedShaftVariants = 0;
	DeferredPostFX_ResetTAA();

	// (the material system outlives the client DLL: a texture still pointing at a regenerator
	// in its unloaded memory crashed on quit)
	if ( g_tex_LensDirt.IsValid() )
	{
		g_tex_LensDirt->SetTextureRegenerator( NULL );
		g_tex_LensDirt.Shutdown();
	}
	g_tex_LumBlocks.Shutdown();
	g_tex_LumAvg.Shutdown();
	g_tex_Lum[0].Shutdown();
	g_tex_Lum[1].Shutdown();
	g_tex_BloomA.Shutdown();
	g_tex_BloomB.Shutdown();
}

static bool IsPostFXActive()
{
	return r_hl2rpm_post.GetBool() && GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled()
		&& g_tex_Lum[0].IsValid() && g_tex_Lum[1].IsValid() && g_tex_BloomA.IsValid();
}

bool DeferredPostFX_WantsBloom( int nSrcW, int nSrcH )
{
	if ( !r_hl2rpm_bloom.GetBool() || !IsPostFXActive() || !g_tex_BloomB.IsValid() || nSrcW < 2 || nSrcH < 2 )
		return false;
	const int aw = g_tex_BloomA->GetActualWidth(), ah = g_tex_BloomA->GetActualHeight();
	const int bwTex = g_tex_BloomB->GetActualWidth(), bhTex = g_tex_BloomB->GetActualHeight();
	const int lw1 = Max( 1, nSrcW >> 1 ), lh1 = Max( 1, nSrcH >> 1 );
	const int lw2 = Max( 1, nSrcW >> 2 ), lh2 = Max( 1, nSrcH >> 2 );
	const int lw3 = Max( 1, nSrcW >> 3 ), lh3 = Max( 1, nSrcH >> 3 );
	const int lh4 = Max( 1, nSrcH >> 4 );
	const int lw5 = Max( 1, nSrcW >> 5 ), lh5 = Max( 1, nSrcH >> 5 );
	return ( lw1 <= aw && lh1 + 4 + lh3 <= ah && lw3 + 4 + lw5 <= aw && lh1 + 4 + lh5 <= ah
		&& lw2 <= bwTex && lh2 + 4 + lh4 <= bhTex );
}

// The Deferred view pins the engine's tonemap scale to 1. An inactive
// colour pass must not turn the Source HDR histogram and additive bloom
// back on over the LDR image. Keep map fades and colour correction.
bool DeferredPostFX_OwnsExposure()
{
	return GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled();
}

bool DeferredPostFX_OwnsBloom()
{
	return DeferredPostFX_OwnsExposure();
}

//-----------------------------------------------------------------------------
// Debug readback of the adapted luminance (a stall - only while asked for)
//-----------------------------------------------------------------------------
// ReadPixels must run on the hardware context. In a queued frame it can
// force a mid-frame drain while more work (including a jpeg command) is
// still being submitted. Never retain a pointer to the game thread's stack.
static void ReadAdaptation( Vector4D p )
{
	CMatRenderContextPtr pRenderContext( materials );
	if ( pRenderContext->GetCallQueue() )
		return;

	float buf[4] = {};
	pRenderContext->ReadPixels( 0, 0, 1, 1, (unsigned char *)buf, IMAGE_FORMAT_RGBA32323232F );

	const float flAdapted = buf[0];
	const float flCurrent = buf[1];
	const float flExposure = clamp( powf( p.x / Max( expf( flAdapted ), 1e-4f ), p.y ), p.z, p.w );
	Msg( "[postfx] luminance now %.4f, adapted %.4f -> exposure %.2f\n", expf( flCurrent ), expf( flAdapted ), flExposure );
}

static void PrintAdaptation( const postfxData_t &data )
{
	static float s_flNext = 0.0f;
	if ( gpGlobals->realtime < s_flNext && s_flNext - gpGlobals->realtime <= 0.5f )
		return;
	s_flNext = gpGlobals->realtime + 0.5f;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->PushRenderTargetAndViewport( g_tex_Lum[s_iLumCur], 0, 0, 1, 1 );
	if ( ICallQueue *pQueue = pRenderContext->GetCallQueue() )
		pQueue->QueueCall( &ReadAdaptation, data.vecExposure );
	else
		ReadAdaptation( data.vecExposure );
	pRenderContext->PopRenderTargetAndViewport();
}

//-----------------------------------------------------------------------------
// Portrait / zoom lens. The resolved colour is unjittered. Depth is still
// on the internal raster grid. Keep both histories out of our scratch passes
// and use the full display grid only for the final silhouette and composite.
//-----------------------------------------------------------------------------
extern bool HL2RPM_IsDialogOpen();	// vgui_dialogpanel.cpp
extern bool HL2RPM_DialogEyes( Vector &eyes );

bool DeferredPostFX_WillDrawDoF()
{
	const int iMode = r_hl2rpm_dof.GetInt();
	if ( iMode <= 0 || !IsPostFXActive() )
		return false;
	if ( r_hl2rpm_dof_debug.GetBool() )
		return true;
	float flZoom = 0.0f;
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( pPlayer )
	{
		const float flDefault = Max( 1.0f, (float)pPlayer->GetDefaultFOV() );
		const float flFov = Max( 1.0f, pPlayer->GetFOV() );
		flZoom = clamp( ( flDefault / flFov - 1.1f ) / 0.4f, 0.0f, 1.0f );
	}
	const float flDialog = HL2RPM_IsDialogOpen() ? Max( s_flDoFDialog, 0.01f ) : s_flDoFDialog;
	float flFactor = Max( flZoom * r_hl2rpm_dof_zoom.GetFloat(), flDialog * r_hl2rpm_dof_dialog.GetFloat() );
	if ( iMode >= 2 )
		flFactor = Max( flFactor, r_hl2rpm_dof_always.GetFloat() );
	flFactor *= r_hl2rpm_dof_strength.GetFloat();
	return ( flFactor > 0.001f );
}

bool DeferredPostFX_DrawDoF( const CViewSetup &view, bool bHDRScene, ITexture *pResolved )
{
	const int iMode = r_hl2rpm_dof.GetInt();
	if ( iMode <= 0 || !IsPostFXActive() || !EnsureMaterials() || !IsOk( g_pMatDoF[DOF_SINGLE] ) )
	{
		s_flDoFDialog = 0.0f;
		return false;
	}

	const float flDt = clamp( gpGlobals->absoluteframetime, 0.0f, 0.1f );

	// how much: zoomed in (a long lens), a dialog (a portrait lens), or always
	float flZoom = 0.0f;
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( pPlayer )
	{
		const float flDefault = Max( 1.0f, (float)pPlayer->GetDefaultFOV() );
		const float flFov = Max( 1.0f, pPlayer->GetFOV() );
		flZoom = clamp( ( flDefault / flFov - 1.1f ) / 0.4f, 0.0f, 1.0f );
	}
	s_flDoFDialog = Approach( HL2RPM_IsDialogOpen() ? 1.0f : 0.0f, s_flDoFDialog, flDt / 0.5f );

	float flFactor = Max( flZoom * r_hl2rpm_dof_zoom.GetFloat(), s_flDoFDialog * r_hl2rpm_dof_dialog.GetFloat() );
	if ( iMode >= 2 )
		flFactor = Max( flFactor, r_hl2rpm_dof_always.GetFloat() );
	flFactor *= r_hl2rpm_dof_strength.GetFloat();

	const bool bDebug = r_hl2rpm_dof_debug.GetBool();
	if ( flFactor <= 0.001f && !bDebug )
		return false;

	ITexture *pFrame = pResolved ? pResolved : GetDefRT_SceneCopy();
	if ( !pFrame || pFrame->IsError() )
		pFrame = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET );
	if ( !pFrame || pFrame->IsError() )
		return false;

	const int vx = view.x, vy = view.y;
	const int vw = Max( 2, view.width ), vh = Max( 2, view.height );
	const int fbw = pFrame->GetActualWidth(), fbh = pFrame->GetActualHeight();

	// the focus: what is in the middle of the screen, followed with a little lag (in
	// 1 / distance: the lens moves evenly through the near range)
	Vector vecForward;
	AngleVectors( view.angles, &vecForward );
	// The crosshair can fall into the gap above a seated actor's shoulder.
	// Use axial depth just like the G-buffer. Keep normal autofocus when
	// looking away, zooming without a speaker or talking to an intercom.
	float flTarget = 0.0f;
	Vector eyes;
	if ( HL2RPM_DialogEyes( eyes ) )
	{
		const Vector toEyes = eyes - view.origin;
		const float axial = DotProduct( vecForward, toEyes );
		if ( axial > 0.0f && axial * axial > 0.86f * toEyes.LengthSqr() )
			flTarget = axial;
	}
	if ( flTarget <= 0.0f )
	{
		trace_t tr;
		UTIL_TraceLine( view.origin, view.origin + vecForward * 8192.0f, MASK_SHOT, pPlayer, COLLISION_GROUP_NONE, &tr );
		flTarget = tr.fraction * 8192.0f;
	}
	flTarget = clamp( flTarget, 24.0f, 8192.0f );
	const float flRate = 1.0f - expf( -flDt / r_hl2rpm_dof_focus_time.GetFloat() );
	s_flDoFFocus = 1.0f / Lerp( flRate, 1.0f / s_flDoFFocus, 1.0f / flTarget );

	// the lens: the focal length of a 24 mm tall frame with this field of view, at f/2.8.
	// Circle diameter / frame height = f^2 / ( N * 24 ) * | 1 / focus - 1 / depth | (in mm);
	// a unit is 19.05 mm
	const float flTanV = tanf( DEG2RAD( view.fov * 0.5f ) ) / Max( 0.1f, view.m_flAspectRatio );
	const float flFocal = 12.0f / Max( flTanV, 0.01f );
	const float flScale = 0.5f * vh * ( flFocal * flFocal / ( 2.8f * 24.0f ) ) / 19.05f * flFactor;

	postfxData_t data;
	data.vecFrameTexel.Init( 1.0f / fbw, 1.0f / fbh, (float)fbw, (float)fbh );
	data.vecDoF.Init( flScale, 1.0f / s_flDoFFocus, r_hl2rpm_dof_max.GetFloat() * vh / 900.0f, bDebug ? 1.0f : 0.0f );
	// After the last scene refraction and SSR consumer, both of these FP16
	// targets are free. Their contents aren't persisted across frames.
	ITexture *pHalf = GetDefRT_SceneHalf();
	ITexture *pDisk = GetDefRT_SSRBlur();
	ITexture *pDepth = GetDefRT_Depth();
	const bool canReduce = bHDRScene && !bDebug && vx == 0 && vy == 0 && vw == fbw && vh == fbh
		&& pHalf && pDisk && !pDisk->IsError() && pHalf != pDisk && pHalf != pFrame && pDisk != pFrame
		&& pHalf->GetImageFormat() == IMAGE_FORMAT_RGBA16161616F && pDisk->GetImageFormat() == IMAGE_FORMAT_RGBA16161616F
		&& pHalf->GetActualWidth() == pDisk->GetActualWidth() && pHalf->GetActualHeight() == pDisk->GetActualHeight()
		&& IsOk( g_pMatDoF[DOF_PREFILTER] ) && IsOk( g_pMatDoF[DOF_DISK] ) && IsOk( g_pMatDoF[DOF_RESOLVE] );
	const int hw = canReduce ? pHalf->GetActualWidth() : fbw;
	const int hh = canReduce ? pHalf->GetActualHeight() : fbh;
	// Same projection convention as DeferredPostFX_DrawTAA. Here the offset
	// is in UV, so TAAU must not multiply it by the display pixel count.
	const bool jittered = pResolved && view.m_bOffCenter;
	data.vecLens.Init( 1.0f / pDepth->GetActualWidth(), 1.0f / pDepth->GetActualHeight(),
		jittered ? -view.m_flOffCenterLeft : 0.0f, jittered ? view.m_flOffCenterBottom : 0.0f );
	data.vecLevelTexel[0].Init( 1.0f / hw, 1.0f / hh, bHDRScene ? 1.0f : 0.0f,
		1.0f / Max( 1.0f, Min( data.vecDoF.z, flScale / s_flDoFFocus ) ) );
	data.vecHDR.Init( bHDRScene ? 1.0f : 0.0f, (float)r_hl2rpm_tonemap.GetInt(), r_hl2rpm_exposure_bias.GetFloat(), 0.0f );
	QUEUE_FIRE( CommitPostFXData, data );

	if ( bDebug )
	{
		static float s_flNextPrint = 0.0f;
		if ( gpGlobals->realtime >= s_flNextPrint )
		{
			s_flNextPrint = gpGlobals->realtime + 0.5f;
			Msg( "[dof] focus %.0f (target %.0f), zoom %.2f dialog %.2f -> factor %.2f, focal length %.0f mm, circle scale %.0f\n",
				s_flDoFFocus, flTarget, flZoom, s_flDoFDialog, flFactor, flFocal, flScale );
		}
	}

	CMatRenderContextPtr pRenderContext( materials );
	Rect_t rect;
	rect.x = vx;
	rect.y = vy;
	rect.width = vw;
	rect.height = vh;
	ITexture *pSaved = pRenderContext->GetFrameBufferCopyTexture( 0 );
	if ( !pResolved )
		pRenderContext->CopyRenderTargetToTextureEx( pFrame, 0, &rect, &rect );
	// (the shader binds "the frame buffer copy": make it this copy - whatever refracted last
	// (a weapon, a particle) may have left the slot pointing at _rt_PowerOfTwoFB)
	pRenderContext->SetFrameBufferCopyTexture( pFrame, 0 );
	if ( canReduce )
	{
		pRenderContext->PushRenderTargetAndViewport( pHalf, 0, 0, hw, hh );
		pRenderContext->DrawScreenSpaceRectangle( g_pMatDoF[DOF_PREFILTER], 0, 0, hw, hh,
			0, 0, fbw - 1, fbh - 1, fbw, fbh );
		pRenderContext->PopRenderTargetAndViewport();

		pRenderContext->SetFrameBufferCopyTexture( pHalf, 0 );
		pRenderContext->PushRenderTargetAndViewport( pDisk, 0, 0, hw, hh );
		pRenderContext->DrawScreenSpaceRectangle( g_pMatDoF[DOF_DISK], 0, 0, hw, hh,
			0, 0, hw - 1, hh - 1, hw, hh );
		pRenderContext->PopRenderTargetAndViewport();
		pRenderContext->SetFrameBufferCopyTexture( pFrame, 0 );
	}
	pRenderContext->DrawScreenSpaceRectangle( g_pMatDoF[canReduce ? DOF_RESOLVE : DOF_SINGLE], vx, vy, vw, vh,
		vx, vy, vx + vw - 1, vy + vh - 1, fbw, fbh );
	pRenderContext->SetFrameBufferCopyTexture( pSaved, 0 );
	return true;
}

bool DeferredPostFX_IsActive()
{
	return IsPostFXActive() && EnsureMaterials();
}

bool DeferredPostFX_WantsSharpen()
{
	return IsPostFXActive() && r_hl2rpm_sharpen.GetFloat() > 0.001f;
}

bool DeferredPostFX_BlitHDRToLDR( IMatRenderContext *pRenderContext, ITexture *pDestTex, const Rect_t *pSrcRect, const Rect_t *pDstRect )
{
	return DeferredPostFX_BlitHDRToLDR( pRenderContext, pDestTex, pSrcRect, pDstRect, NULL );
}

bool DeferredPostFX_BlitHDRToLDR( IMatRenderContext *pRenderContext, ITexture *pDestTex, const Rect_t *pSrcRect, const Rect_t *pDstRect, ITexture *pResolved )
{
	if ( !pRenderContext || ( pDestTex && pDestTex->IsError() ) )
		return false;
	if ( !EnsureMaterials() || !IsOk( g_pMatHDRBlit ) )
		return false;

	ITexture *pSceneRT = GetDefRT_Scene();
	ITexture *pCurRT = pRenderContext->GetRenderTarget();
	ITexture *pSourceTex = NULL;
	bool bNeedCopy = false;
	if ( pDestTex == NULL )
	{
		// Blitting directly to currently bound backbuffer from _rt_hl2rpm_scene (no intermediate copy needed!)
		pSourceTex = pResolved ? pResolved : pSceneRT;
	}
	else if ( pSceneRT && !pSceneRT->IsError() && pCurRT == pSceneRT && pDestTex != pSceneRT )
	{
		// PushRenderTargetAndViewport( pDestTex ) below unbinds _rt_hl2rpm_scene before HL2RPM_HDRBLIT reads it,
		// so there is zero D3D9 read/write hazard — skip the redundant 16.6 MB RGBA16F copy (-0.42..-0.84 ms in rain)!
		pSourceTex = pSceneRT;
	}
	else
	{
		pSourceTex = GetDefRT_SceneCopy();
		bNeedCopy = true;
	}
	if ( !pSourceTex || pSourceTex->IsError() )
		return false;

	int rtW = 0, rtH = 0;
	pRenderContext->GetRenderTargetDimensions( rtW, rtH );
	Rect_t src;
	if ( pSrcRect )
		src = *pSrcRect;
	else
	{
		src.x = 0; src.y = 0;
		src.width = ( pDestTex == NULL ) ? pSourceTex->GetActualWidth() : rtW;
		src.height = ( pDestTex == NULL ) ? pSourceTex->GetActualHeight() : rtH;
	}
	src.width = Clamp( src.width, 1, pSourceTex->GetActualWidth() - src.x );
	src.height = Clamp( src.height, 1, pSourceTex->GetActualHeight() - src.y );

	if ( bNeedCopy )
	{
		// Same-format RGBA16F -> RGBA16F copy first (only when reading and writing the same RT or non-scene RT)
		pRenderContext->CopyRenderTargetToTextureEx( pSourceTex, 0, &src, &src );
	}

	const int dstW = pDstRect ? pDstRect->width : ( pDestTex ? pDestTex->GetActualWidth() : rtW );
	const int dstH = pDstRect ? pDstRect->height : ( pDestTex ? pDestTex->GetActualHeight() : rtH );
	const int dstX = pDstRect ? pDstRect->x : 0;
	const int dstY = pDstRect ? pDstRect->y : 0;

	ITexture *pSavedCopy = pRenderContext->GetFrameBufferCopyTexture( 0 );
	pRenderContext->SetFrameBufferCopyTexture( pSourceTex, 0 );
	if ( pDestTex != NULL )
		pRenderContext->PushRenderTargetAndViewport( pDestTex, dstX, dstY, dstW, dstH );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatHDRBlit, 0, 0, dstW, dstH,
		src.x, src.y, src.x + src.width - 1, src.y + src.height - 1,
		pSourceTex->GetActualWidth(), pSourceTex->GetActualHeight() );
	if ( pDestTex != NULL )
		pRenderContext->PopRenderTargetAndViewport();
	pRenderContext->SetFrameBufferCopyTexture( pSavedCopy, 0 );
	return true;
}

//-----------------------------------------------------------------------------
// Frame
//-----------------------------------------------------------------------------
// Consume map controls in the HDR resolve. The later LDR pass uses a
// unit scale to keep it from applying exposure twice.
static float ApplyMapResponse( postfxData_t &data, bool exposure, bool grade )
{
	if ( r_hl2rpm_tonemap.GetInt() != 4 || g_pIntroData )
		return 0.0f;
	const C_WeatherSystem *weather = GetWeatherSystem();
	const float native = weather && weather->IsActive() ? weather->GetEffectiveSkyProfileWeight() : 1.0f;
	const float weight = clamp( native * r_hl2rpm_map_tonemap.GetFloat(), 0.0f, 1.0f );
	if ( weight <= 0.0f )
		return 0.0f;

	float low = g_bUseCustomAutoExposureMin ? g_flCustomAutoExposureMin : -1.0f;
	float high = g_bUseCustomAutoExposureMax ? g_flCustomAutoExposureMax : -1.0f;
	float bloom = g_bUseCustomBloomScale ? g_flCustomBloomScale : -1.0f;
	C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
	if ( player && gpGlobals->maxClients > 1 )
	{
		const tonemap_params_t &p = player->m_Local.m_TonemapParams;
		if ( p.m_flAutoExposureMin > 0.0f ) low = p.m_flAutoExposureMin;
		if ( p.m_flAutoExposureMax > 0.0f ) high = p.m_flAutoExposureMax;
		if ( p.m_flBloomScale >= 0.0f ) bloom = p.m_flBloomScale;
	}
	if ( exposure )
	{
		if ( high > 0.0f )
			data.vecExposure.w = Lerp( weight, data.vecExposure.w, clamp( high, 0.02f, 12.0f ) );
		if ( low > 0.0f )
			data.vecExposure.z = Lerp( weight, data.vecExposure.z, clamp( low, 0.02f, 12.0f ) );
		data.vecExposure.z = Min( data.vecExposure.z, data.vecExposure.w );
	}
	// The bloom pyramid accumulates several octaves in linear colour.
	// Match typical Source scale .4 at .14, while honouring an explicit zero.
	data.vecBloom.x *= Lerp( weight, 1.0f, 7.78f * clamp( bloom < 0.0f ? 0.4f : bloom, 0.0f, 1.4f ) );
	data.vecBloom.z *= Lerp( weight, 1.0f, 0.48f );
	data.vecGrade.z = Lerp( weight, data.vecGrade.z, Min( 1.0f, data.vecGrade.z + 0.16f ) );
	if ( grade )
		data.vecGrade.x += weight * 0.042f * ( 1.0f - data.vecGrade.x );
	if ( r_hl2rpm_exposure_debug.GetBool() )
	{
		static float nextLog;
		if ( gpGlobals->realtime >= nextLog || gpGlobals->realtime < nextLog - 2.0f )
		{
			nextLog = gpGlobals->realtime + 1.0f;
			Msg( "[map-tone] weight=%.3f authored=(%.2f %.2f %.2f) limits=(%.2f %.2f) bloom=%.3f\n",
				weight, low, high, bloom, data.vecExposure.z, data.vecExposure.w, data.vecBloom.x );
		}
	}
	return weight;
}

// A func_water_analog has no BSP water leaf. Retain the same exposure
// budget across its surface, including when the eye has crossed it but
// the player is still swimming. A solid floor must block this query.
static float MovingWaterInfluence( const Vector &eye, C_BasePlayer *player )
{
	static Vector sampled( 0, 0, 0 );
	static float last = -1.0f;
	static float influence = 0.0f;
	const float now = gpGlobals->curtime;
	if ( !s_bResetAdaptation && now >= last && now - last < 0.125f && sampled.DistToSqr( eye ) < 32 * 32 )
		return influence;

	sampled = eye;
	last = now;
	const Vector end = eye - Vector( 0, 0, 192 );
	trace_t tr;
	UTIL_TraceLine( eye, end, MASK_SOLID_BRUSHONLY | CONTENTS_WATER, player, COLLISION_GROUP_NONE, &tr );
	C_BaseEntity *water = tr.m_pEnt;
	const bool dynamic = water && water->entindex() > 0 && water->IsBrushModel() &&
		water->IsSolidFlagSet( FSOLID_VOLUME_CONTENTS ) && ( tr.contents & CONTENTS_WATER );
	influence = dynamic ? SimpleSplineRemapValClamped( tr.fraction * 192.0f, 120.0f, 192.0f, 1.0f, 0.0f ) : 0.0f;
	if ( r_hl2rpm_exposure_debug.GetInt() > 1 && dynamic )
		Msg( "[water-meter] id %d distance %.2f weight %.2f\n", water->entindex(), tr.fraction * 192.0f, influence );
	return influence;
}

bool DeferredPostFX_Draw( const CViewSetup &view, ITexture *pSourceScene, int nSrcW, int nSrcH,
	bool bHDRInput, bool bPostPassHandlesGrain, bool bFuseVol, ITexture *pHalfScene, DeferredResolve_t resolve, bool bCombineColor )
{
	if ( !IsPostFXActive() || !EnsureMaterials() )
		return false;

	const bool bUseSource = ( pSourceScene != NULL && !pSourceScene->IsError() && nSrcW >= 2 && nSrcH >= 2 );
	ITexture *pFrame = bUseSource ? pSourceScene : materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET );
	if ( !pFrame || pFrame->IsError() )
		return false;

	const int vx = view.x, vy = view.y;
	const int vw = Max( 2, view.width ), vh = Max( 2, view.height );
	const int sx = bUseSource ? 0 : vx, sy = bUseSource ? 0 : vy;
	const int sw = bUseSource ? nSrcW : vw, sh = bUseSource ? nSrcH : vh;
	const int fbw = pFrame->GetActualWidth(), fbh = pFrame->GetActualHeight();
	const int aw = g_tex_BloomA->GetActualWidth(), ah = g_tex_BloomA->GetActualHeight();
	const int bwTex = g_tex_BloomB->GetActualWidth(), bhTex = g_tex_BloomB->GetActualHeight();

	const bool bExposure = r_hl2rpm_exposure.GetBool();
	const bool bGrade = r_hl2rpm_grade.GetBool();
	const bool bLens = r_hl2rpm_lens.GetBool();

	// bloom levels: start directly at S/4 (480x270 -> 240 -> 120 -> 60 @ 1080p) when r_hl2rpm_bloom_quarter 1
	// (same max 60x33 blur radius, drops expensive 960x540 pre+up passes and avoids duplicate SceneHalf copy!)
	const bool bQuarterBloom = r_hl2rpm_bloom_quarter.GetBool() && ( sw >= 64 ) && ( sh >= 64 );
	const int iLevelShift = bQuarterBloom ? 1 : 0;
	const int nBloomLevels = bQuarterBloom ? ( POSTFX_LEVELS - 1 ) : POSTFX_LEVELS;
	int lx[ POSTFX_LEVELS ], ly[ POSTFX_LEVELS ], lw[ POSTFX_LEVELS ], lh[ POSTFX_LEVELS ];
	lx[0] = sx; ly[0] = sy; lw[0] = sw; lh[0] = sh;
	for ( int k = 1; k < POSTFX_LEVELS; k++ )
	{
		lw[k] = Max( 1, sw >> ( k + iLevelShift ) );
		lh[k] = Max( 1, sh >> ( k + iLevelShift ) );
	}
	lx[1] = 0; ly[1] = 0;						// A
	lx[2] = 0; ly[2] = 0;						// B
	lx[3] = 0; ly[3] = lh[1] + 4;				// A, under level 1
	lx[4] = 0; ly[4] = lh[2] + 4;				// B, under level 2
	lx[5] = lw[3] + 4; ly[5] = lh[1] + 4;		// A, right of level 3

	const bool bBloomFits = ( lw[1] <= aw && ly[3] + lh[3] <= ah && lx[5] + lw[5] <= aw && ly[5] + lh[5] <= ah
		&& lw[2] <= bwTex && ly[4] + lh[4] <= bhTex );
	const bool bBloom = r_hl2rpm_bloom.GetBool() && bBloomFits;

	postfxData_t data;

	const float flDt = clamp( gpGlobals->absoluteframetime, 0.0f, 0.1f );
	const float flRateUp = 1.0f - expf( -flDt / r_hl2rpm_exposure_tau_bright.GetFloat() );
	const float flRateDown = 1.0f - expf( -flDt / r_hl2rpm_exposure_tau_dark.GetFloat() );
	if ( bExposure )
	{
		// how bright the world is compared to the day (weather, time of day): at night the eye
		// adapts only a little - a dark room by day brightens up, the night doesn't turn into day
		float flWorld = 1.0f;
		const C_WeatherSystem *pWeather = GetWeatherSystem();
		if ( pWeather && pWeather->IsActive() )
			flWorld = pWeather->GetEnvLightScale();
		const float flDay = clamp( ( flWorld - 0.05f ) / 0.45f, 0.0f, 1.0f );
		// script_intro can fill most of the screen with a black matte.
		// Do not expose the visible actor for the brightness of that matte.
		const float ceiling = Lerp( flDay * flDay * ( 3.0f - 2.0f * flDay ), r_hl2rpm_exposure_max_night.GetFloat(), r_hl2rpm_exposure_max.GetFloat() );
		// Close-range immersion fog stands in for light absorption. Recovering
		// the full indoor exposure through it washes out the water column.
		// A moving water brush can put the camera below its surface even
		// when the BSP visibility leaf reports no water.
		C_BasePlayer *player = C_BasePlayer::GetLocalPlayer();
		const fogparams_t *fog = player && player->GetWaterLevel() >= WL_Eyes ? player->GetFogParams() : NULL;
		const bool submerged = fog &&
			fog->enable && fog->maxdensity > 0.0f && fog->start <= 32.0f && fog->end > fog->start && fog->end <= 1024.0f;
		const float limit = r_hl2rpm_exposure_max_submerged.GetFloat();
		const float target = limit <= 0.0f || limit >= ceiling || !player || g_pIntroData ? 0.0f :
			( submerged ? 1.0f : MovingWaterInfluence( view.origin, player ) );
		static float immersion = 0.0f;
		immersion = s_bResetAdaptation ? target : Lerp( target > immersion ? flRateUp : flRateDown, immersion, target );
		const float adapted = Lerp( immersion, ceiling, limit > 0.0f ? Min( limit, ceiling ) : ceiling );
		const float flMax = g_pIntroData ? Min( 1.0f, adapted ) : adapted;
		data.vecExposure.Init( r_hl2rpm_exposure_key.GetFloat(), r_hl2rpm_exposure_adapt.GetFloat(),
			Min( r_hl2rpm_exposure_min.GetFloat(), flMax ), flMax );
	}
	else
		data.vecExposure.Init( r_hl2rpm_exposure_key.GetFloat(), 0.0f, 1.0f, 1.0f );
	// (w: how fast the sun's visibility follows - hl2rpm_lum_ps30, pass 2; 0.25s smooths chain-link fence toggles)
	data.vecAdapt.Init( flRateUp, flRateDown, s_bResetAdaptation ? 1.0f : 0.0f, 1.0f - expf( -flDt / 0.25f ) );
	s_bResetAdaptation = false;

	data.vecBloom.Init( bBloom ? r_hl2rpm_bloom_strength.GetFloat() : 0.0f, bBloom && bLens ? r_hl2rpm_lensdirt.GetFloat() : 0.0f,
		r_hl2rpm_bloom_threshold.GetFloat(), r_hl2rpm_bloom_knee.GetFloat() );
	if ( bGrade )
		data.vecGrade.Init( r_hl2rpm_contrast.GetFloat(), r_hl2rpm_saturation.GetFloat(), r_hl2rpm_shoulder.GetFloat(), r_hl2rpm_sharpen.GetFloat() );
	else
		data.vecGrade.Init( 0.0f, 1.0f, r_hl2rpm_shoulder.GetFloat(), r_hl2rpm_sharpen.GetFloat() );
	const float mapWeight = ApplyMapResponse( data, bExposure, bGrade );

	static int s_iFrame = 0;
	s_iFrame = ( s_iFrame + 1 ) & 1023;
	if ( bLens )
		data.vecLens.Init( r_hl2rpm_vignette.GetFloat(), r_hl2rpm_grain.GetFloat(), r_hl2rpm_ca.GetFloat(), (float)s_iFrame );
	else
		data.vecLens.Init( 0.0f, 0.0f, 0.0f, (float)s_iFrame );

	Vector vecTint( 1, 1, 1 );
	if ( bGrade )
		UTIL_StringToVector( vecTint.Base(), r_hl2rpm_tint.GetString() );
	data.vecTint.Init( vecTint.x, vecTint.y, vecTint.z, (float)vw / vh );

	// The sun on screen - the lens flare and the glare: where it is, and how much of it and of the
	// sky right around it is in sight. That is counted on the GPU, in the depth of the G-buffer
	// (hl2rpm_lum_ps30, pass 2: sky where nothing was drawn) and smoothed there over a tenth of a
	// second: leaves, the trunks of trees, poles, wires hide the sun as they hide the sky. The traces
	// of before hit only what has collision - the glare came through every crown and most props.
	{
		Vector2D vecSun( 0.5f, 0.5f );
		Vector vecSunDir( 0, 0, 1 );
		const C_WeatherSystem *pWeather = GetWeatherSystem();
		const bool bSun = bLens && pWeather && pWeather->IsActive() && WeatherRender_GetSunScreenPos( vecSun, vecSunDir );
		float flOnScreen = 0.0f, flNear = 0.0f;
		if ( bSun )
		{
			// the flare: on screen, fading out toward its edges; the glare: the sun may be a little
			// outside of the frame - the skirt of the glow reaches in
			const float flOff = Max( fabsf( vecSun.x - 0.5f ), fabsf( vecSun.y - 0.5f ) );
			flOnScreen = clamp( ( 0.5f - flOff ) / 0.06f, 0.0f, 1.0f );
			flNear = clamp( ( 0.68f - flOff ) / 0.16f, 0.0f, 1.0f );
		}
		// (at night the light is the moon: with the eye adapted to the dark its disk is as bright in
		// the bloom as the sun - the ghosts and the ring of a full flare around a low moon looked
		// like a bug; a trace of it stays)
		const float flMoonFlare = bSun ? 1.0f - 0.95f * pWeather->GetNightFactor() : 1.0f;
		data.vecFlare.Init( vecSun.x, vecSun.y, flOnScreen * r_hl2rpm_flare.GetFloat() * flMoonFlare, r_hl2rpm_flare_threshold.GetFloat() );

		// the glare's light: the global light as the weather leaves it (dim behind clouds, red at
		// sunset, the moon's at night), no brighter than a clear noon
		Vector vecGlareColor( 0, 0, 0 );
		const float flGlare = bLens ? r_hl2rpm_glare.GetFloat() : 0.0f;
		if ( bSun && flGlare > 0.0f && flNear > 0.0f )
		{
			const lightData_Global_t light = GetGlobalLight() ? GetGlobalLight()->GetState() : lightData_Global_t();
			if ( light.bEnabled )
			{
				// Use pre-lightning sky light diffuse when weather is active so thunderstorm bolts never flash sun glare!
				vecGlareColor = pWeather->IsActive() ? WeatherRender_GetSkyLightDiffuse() : light.diff.AsVector3D();
				const float flMax = Max( vecGlareColor.x, Max( vecGlareColor.y, vecGlareColor.z ) );
				if ( flMax > 1.0f )
					vecGlareColor *= 1.0f / flMax;
				vecGlareColor *= flGlare * flNear;
			}
		}
		// (w: uv per radian of the screen around the sun, vertically - 0 = no sun to look for)
		const Vector2D vecScale = WeatherRender_GetSunScreenScale();
		data.vecGlare.Init( vecGlareColor.x, vecGlareColor.y, vecGlareColor.z, bSun ? vecScale.y : 0.0f );

		if ( r_hl2rpm_flare_debug.GetBool() )
		{
			static float s_flNextPrint = 0.0f;
			if ( gpGlobals->realtime >= s_flNextPrint || gpGlobals->realtime < s_flNextPrint - 1.0f )
			{
				s_flNextPrint = gpGlobals->realtime + 0.5f;
				Msg( "[flare] sun %s at %.3f %.3f (uv per radian %.2f %.2f), on screen %.2f, near %.2f\n", bSun ? "in front" : "behind",
					vecSun.x, vecSun.y, vecScale.x, vecScale.y, flOnScreen, flNear );
			}
		}
	}

	const int iPrevLum = s_iLumCur;
	const int iCurLum = s_iLumCur ^ 1;
	s_iLumCur = iCurLum;

	const int iFuseVol = ( bFuseVol && bHDRInput && g_bHasVolTexture ) ? 1 : 0;
	// Use a separate material for the packed input so outstanding
	// queued draws keep the right shader even as settings change.
	const int iResolve = ( iFuseVol && r_hl2rpm_packed_shafts.GetBool()
		&& r_deferred_volumetrics_blur.GetBool() ) ? 2 : iFuseVol;
	const bool bUseHalfScene = ( bUseSource && pHalfScene != NULL && !pHalfScene->IsError()
		&& pHalfScene->GetActualWidth() >= 2 && pHalfScene->GetActualHeight() >= 2
		&& IsOk( g_pMatBloomPreHalf[iCurLum][iFuseVol] ) );
	const int halfTexW = bUseHalfScene ? pHalfScene->GetActualWidth() : fbw;
	const int halfTexH = bUseHalfScene ? pHalfScene->GetActualHeight() : fbh;
	const int halfW = bUseHalfScene ? clamp( sw >> 1, 1, halfTexW ) : sw;
	const int halfH = bUseHalfScene ? clamp( sh >> 1, 1, halfTexH ) : sh;
	const int halfX = bUseHalfScene ? 0 : sx;
	const int halfY = bUseHalfScene ? 0 : sy;

	data.vecLumBlocks.Init( ( (float)halfW / LUM_BLOCKS_X ) / halfTexW, ( (float)halfH / LUM_BLOCKS_Y ) / halfTexH, LUM_BLOCKS_X, LUM_BLOCKS_Y );
	data.vecFrameTexel.Init( 1.0f / fbw, 1.0f / fbh, (float)vw, (float)vh );
	const float flBx = (float)lw[1] / sw / aw, flBy = (float)lh[1] / sh / ah;
	data.vecFrameToBloom.Init( fbw * flBx, fbh * flBy, -sx * flBx, -sy * flBy );
	data.vecHDR.Init( bHDRInput ? 1.0f : 0.0f, (float)r_hl2rpm_tonemap.GetInt(), r_hl2rpm_exposure_bias.GetFloat(), bPostPassHandlesGrain ? 1.0f : -(float)resolve );

	// Level zero is the prefilter source. It and the final level (one)
	// are never added by the upsample pass, so their unused controls carry
	// the metering mix, prefilter contribution and sharp image weight.
	const float meter = bExposure ? mapWeight * r_hl2rpm_map_meter.GetFloat() : 0.0f;
	const float integratedGain = data.vecBloom.x * ( nBloomLevels - 1 );
	const float scatter = Min( integratedGain * 0.5f, mapWeight * r_hl2rpm_map_scatter.GetFloat() );
	const float prefilter = integratedGain > 0.0f ? scatter / integratedGain : 0.0f;
	data.vecLevelTexel[0].Init( 1.0f / halfTexW, 1.0f / halfTexH, meter, prefilter );
	data.vecLevelRect[0].Init( ( halfX + 0.5f ) / halfTexW, ( halfY + 0.5f ) / halfTexH, ( halfX + halfW - 0.5f ) / halfTexW, ( halfY + halfH - 0.5f ) / halfTexH );
	for ( int k = 1; k < POSTFX_LEVELS; k++ )
	{
		const int tw = IsLevelInA( k ) ? aw : bwTex;
		const int th = IsLevelInA( k ) ? ah : bhTex;
		data.vecLevelTexel[k].Init( 1.0f / tw, 1.0f / th, 1.0f, 1.0f );
		data.vecLevelRect[k].Init( ( lx[k] + 0.5f ) / tw, ( ly[k] + 0.5f ) / th, ( lx[k] + lw[k] - 0.5f ) / tw, ( ly[k] + lh[k] - 0.5f ) / th );
	}
	data.vecLevelTexel[1].w = 1.0f - scatter;

	QUEUE_FIRE( CommitPostFXData, data );

	CMatRenderContextPtr pRenderContext( materials );

	ITexture *pSavedCopy = pRenderContext->GetFrameBufferCopyTexture( 0 );
	if ( !bUseSource )
	{
		// the frame as it is now (after FXAA)
		Rect_t rect;
		rect.x = vx;
		rect.y = vy;
		rect.width = vw;
		rect.height = vh;
		pRenderContext->CopyRenderTargetToTextureEx( pFrame, 0, &rect, &rect );
	}
	// (the shader binds "the frame buffer copy": bind post-IBL pHalfScene for Lum0 when available
	// so 16x9 metering reads the pre-filtered S/2 copy, then switch to full-res pFrame before Final!)
	pRenderContext->SetFrameBufferCopyTexture( bUseHalfScene ? pHalfScene : pFrame, 0 );

	// metering: blocks (16x9) -> average -> adapted (ping-ponged g_tex_Lum[0/1], zero copy!)
	const float flLumHalfX = 0.5f * (float)halfW / (float)LUM_BLOCKS_X;
	const float flLumHalfY = 0.5f * (float)halfH / (float)LUM_BLOCKS_Y;
	pRenderContext->PushRenderTargetAndViewport( g_tex_LumBlocks, 0, 0, LUM_BLOCKS_X, LUM_BLOCKS_Y );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatLum0[iFuseVol], 0, 0, LUM_BLOCKS_X, LUM_BLOCKS_Y,
		halfX + flLumHalfX - 0.5f, halfY + flLumHalfY - 0.5f,
		halfX + halfW - flLumHalfX - 0.5f, halfY + halfH - flLumHalfY - 0.5f, halfTexW, halfTexH );
	pRenderContext->PopRenderTargetAndViewport();

	pRenderContext->PushRenderTargetAndViewport( g_tex_LumAvg, 0, 0, 1, 1 );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatLum1, 0, 0, 1, 1, 0, 0, LUM_BLOCKS_X - 1, LUM_BLOCKS_Y - 1, LUM_BLOCKS_X, LUM_BLOCKS_Y );
	pRenderContext->PopRenderTargetAndViewport();

	pRenderContext->PushRenderTargetAndViewport( g_tex_Lum[iCurLum], 0, 0, 1, 1 );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatLum2[iPrevLum], 0, 0, 1, 1, 0, 0, 0, 0, 1, 1 );
	pRenderContext->PopRenderTargetAndViewport();

	// bloom: the frame's bright part -> level 1, down to level 5, back up adding each level
	// Exact 2x2 quad-midpoint alignment on 2:1 downsamples & exact inverse on upsamples keeps filter shift-invariant!
	if ( bBloom )
	{
		// Clear 4-px inter-level gutters once if toggling quarter vs half bloom at runtime
		static bool s_bLastQuarterBloom = true;
		static bool s_bBloomInitCleared = false;
		if ( !s_bBloomInitCleared || s_bLastQuarterBloom != bQuarterBloom )
		{
			s_bBloomInitCleared = true;
			s_bLastQuarterBloom = bQuarterBloom;
			pRenderContext->ClearColor4ub( 0, 0, 0, 0 );
			pRenderContext->PushRenderTargetAndViewport( g_tex_BloomA, 0, 0, aw, ah );
			pRenderContext->ClearBuffers( true, false, false );
			pRenderContext->PopRenderTargetAndViewport();
			pRenderContext->PushRenderTargetAndViewport( g_tex_BloomB, 0, 0, bwTex, bhTex );
			pRenderContext->ClearBuffers( true, false, false );
			pRenderContext->PopRenderTargetAndViewport();
			pRenderContext->ClearColor4ub( 0, 0, 0, 255 );
		}

		const float flPreX0 = ( lw[1] > 1 ) ? ( halfX + 0.5f * (float)halfW / (float)lw[1] - 0.5f ) : (float)halfX;
		const float flPreY0 = ( lh[1] > 1 ) ? ( halfY + 0.5f * (float)halfH / (float)lh[1] - 0.5f ) : (float)halfY;
		const float flPreX1 = ( lw[1] > 1 ) ? ( halfX + halfW - 0.5f * (float)halfW / (float)lw[1] - 0.5f ) : flPreX0;
		const float flPreY1 = ( lh[1] > 1 ) ? ( halfY + halfH - 0.5f * (float)halfH / (float)lh[1] - 0.5f ) : flPreY0;
		IMaterial *pMatPre = bUseHalfScene ? g_pMatBloomPreHalf[iCurLum][iFuseVol] : g_pMatBloomPreFull[iCurLum][iFuseVol];
		pRenderContext->PushRenderTargetAndViewport( g_tex_BloomA, lx[1], ly[1], lw[1], lh[1] );
		pRenderContext->DrawScreenSpaceRectangle( pMatPre, 0, 0, lw[1], lh[1],
			flPreX0, flPreY0, flPreX1, flPreY1, halfTexW, halfTexH );
		pRenderContext->PopRenderTargetAndViewport();

		for ( int k = 2; k < nBloomLevels; k++ )
		{
			const int srcW = IsLevelInA( k - 1 ) ? aw : bwTex;
			const int srcH = IsLevelInA( k - 1 ) ? ah : bhTex;
			const float flDX0 = ( lw[k] > 1 ) ? ( lx[k - 1] + 0.5f ) : ( lx[k - 1] + ( lw[k - 1] - 1 ) * 0.5f );
			const float flDY0 = ( lh[k] > 1 ) ? ( ly[k - 1] + 0.5f ) : ( ly[k - 1] + ( lh[k - 1] - 1 ) * 0.5f );
			const float flDX1 = ( lw[k] > 1 ) ? ( lx[k - 1] + lw[k - 1] - 1.5f ) : flDX0;
			const float flDY1 = ( lh[k] > 1 ) ? ( ly[k - 1] + lh[k - 1] - 1.5f ) : flDY0;
			pRenderContext->PushRenderTargetAndViewport( IsLevelInA( k ) ? g_tex_BloomA : g_tex_BloomB, lx[k], ly[k], lw[k], lh[k] );
			pRenderContext->DrawScreenSpaceRectangle( g_pMatBloomDown[k], 0, 0, lw[k], lh[k],
				flDX0, flDY0, flDX1, flDY1, srcW, srcH );
			pRenderContext->PopRenderTargetAndViewport();
		}

		for ( int k = nBloomLevels - 1; k >= 2; k-- )
		{
			const int srcW = IsLevelInA( k ) ? aw : bwTex;
			const int srcH = IsLevelInA( k ) ? ah : bhTex;
			const float flUX0 = ( lw[k - 1] > 1 ) ? ( lx[k] - 0.25f ) : (float)lx[k];
			const float flUY0 = ( lh[k - 1] > 1 ) ? ( ly[k] - 0.25f ) : (float)ly[k];
			const float flUX1 = ( lw[k - 1] > 1 ) ? ( lx[k] + lw[k] - 0.75f ) : flUX0;
			const float flUY1 = ( lh[k - 1] > 1 ) ? ( ly[k] + lh[k] - 0.75f ) : flUY0;
			pRenderContext->PushRenderTargetAndViewport( IsLevelInA( k - 1 ) ? g_tex_BloomA : g_tex_BloomB, lx[k - 1], ly[k - 1], lw[k - 1], lh[k - 1] );
			pRenderContext->DrawScreenSpaceRectangle( g_pMatBloomUp[k], 0, 0, lw[k - 1], lh[k - 1],
				flUX0, flUY0, flUX1, flUY1, srcW, srcH );
			pRenderContext->PopRenderTargetAndViewport();
		}
	}

	// the combine, over the full-resolution frame
	if ( bUseHalfScene )
		pRenderContext->SetFrameBufferCopyTexture( pFrame, 0 );
	{
		// HL2RPM (Phase 6): weather + active skybox 3-way color grading (identity when r_hl2rpm_grade 0).
		// g_pMatFinal is ping-ponged by iCurLum every frame so queued reads stay decoupled.
		Vector4D vGradeShadow( 1.0f, 1.0f, 1.0f, 0.0f );
		Vector4D vGradeMid( 1.0f, 1.0f, 1.0f, 0.0f );
		Vector4D vGradeHigh( 1.0f, 1.0f, 1.0f, 1.0f );
		if ( bGrade )
			Weather_GetColorGradeParams( vGradeShadow, vGradeMid, vGradeHigh );
		IMaterial *pMatFinal = g_pMatFinal[iCurLum][iResolve];
		bool bFound = false;
		IMaterialVar *pVarShadow = pMatFinal->FindVar( "$grade_shadow", &bFound, false );
		if ( bFound && pVarShadow )
			pVarShadow->SetVecValue( vGradeShadow.Base(), 4 );
		IMaterialVar *pVarMid = pMatFinal->FindVar( "$grade_mid", &bFound, false );
		if ( bFound && pVarMid )
			pVarMid->SetVecValue( vGradeMid.Base(), 4 );
		IMaterialVar *pVarHigh = pMatFinal->FindVar( "$grade_high", &bFound, false );
		if ( bFound && pVarHigh )
			pVarHigh->SetVecValue( vGradeHigh.Base(), 4 );
	}
	// The first transition into water or out of a dark room switches
	// three dynamic shader combinations. In D3D9 creation is lazy. Issue
	// an alternate 8x8 draw at startup, only after exposure is valid.
	// Never touch the adaptation history or the user's framebuffer.
	static ConVarRef warm( "r_deferred_prewarm", true );
	const unsigned slot = 1u << iCurLum;
	if ( !( g_nPreparedShaftVariants & slot ) && bHDRInput && g_bHasVolTexture
		&& warm.IsValid() && warm.GetBool() )
	{
		ITexture *scratch = GetDefRT_SSRBlur();
		if ( scratch && !scratch->IsError() && scratch->GetActualWidth() >= 8 && scratch->GetActualHeight() >= 8 )
		{
			g_nPreparedShaftVariants |= slot;
			const int alternate = 1 - iFuseVol;
			const int resolve = ( alternate && r_hl2rpm_packed_shafts.GetBool()
				&& r_deferred_volumetrics_blur.GetBool() ) ? 2 : alternate;
			pRenderContext->PushRenderTargetAndViewport( scratch, 0, 0, 8, 8 );
			pRenderContext->DrawScreenSpaceRectangle( g_pMatLum0[alternate], 0, 0, 8, 8, 0, 0, 7, 7, fbw, fbh );
			pRenderContext->DrawScreenSpaceRectangle( g_pMatBloomPreFull[iCurLum][alternate], 0, 0, 8, 8, 0, 0, 7, 7, fbw, fbh );
			pRenderContext->DrawScreenSpaceRectangle( g_pMatFinal[iCurLum][resolve], 0, 0, 8, 8, 0, 0, 7, 7, fbw, fbh );
			pRenderContext->PopRenderTargetAndViewport();
		}
	}
	// Explicitly set this state on every final draw. The previous frame
	// may have ended with a separate color pass (underwater, intro, ...).
	pRenderContext->EnableColorCorrection( bCombineColor );
	pRenderContext->DrawScreenSpaceRectangle( g_pMatFinal[iCurLum][iResolve], vx, vy, vw, vh,
		sx, sy, sx + sw - 1, sy + sh - 1, fbw, fbh );
	if ( bCombineColor )
		pRenderContext->EnableColorCorrection( false );

	if ( bUseSource )
		pRenderContext->SetFrameBufferCopyTexture( pSavedCopy, 0 );

	if ( r_hl2rpm_exposure_debug.GetBool() )
		PrintAdaptation( data );
	return bCombineColor;
}

//-----------------------------------------------------------------------------
// HL2RPM (Phase 6): True 3-Pass SMAA 1x High + Edge-Protected AMD CAS
// Uses immutable HL2RPM_SMAA materials (zero per-frame IMaterialVar writes; mat_queue_mode 2 safe)
// and shares the main backbuffer D24S8 stencil buffer to skip pass-1 weight search on non-edge pixels.
// Returns false if RTs, LUT VTFs, shader, or viewport dimensions do not match so caller falls back to FXAA.
//-----------------------------------------------------------------------------
// Named texture variables own references. A cached weight or blend
// material must not keep the full-size targets alive when SMAA is off.
static void SetSMAAInput( IMaterial *material, const char *name, ITexture *target )
{
	if ( !IsOk( material ) )
		return;
	bool found = false;
	IMaterialVar *var = material->FindVar( name, &found, false );
	if ( !found || !var )
		return;
	if ( target )
		var->SetTextureValue( target );
	else
		var->SetUndefined();
}

void DeferredPostFX_SetSMAAInputs( ITexture *edges, ITexture *blend )
{
	SetSMAAInput( g_pMatSMAAWeight, "$edgetexture", edges );
	SetSMAAInput( g_pMatSMAABlend, "$blendtexture", blend );
}

static bool EnsureSMAAMaterials()
{
	if ( !g_bSMAATried )
	{
		g_bSMAATried = true;
		ITexture *pArea = materials->FindTexture( "deferred/smaa_area", TEXTURE_GROUP_OTHER, false );
		ITexture *pSearch = materials->FindTexture( "deferred/smaa_search", TEXTURE_GROUP_OTHER, false );
		if ( !pArea || pArea->IsError() || pArea->GetActualWidth() != 160 || pArea->GetActualHeight() != 560
			|| !pSearch || pSearch->IsError() || pSearch->GetActualWidth() != 66 || pSearch->GetActualHeight() != 33 )
		{
			Warning( "[deferred_postfx] SMAA 1x LUTs missing or unexpected size (expected deferred/smaa_area 160x560, deferred/smaa_search 66x33); falling back to FXAA.\n" );
			return false;
		}
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_SMAA" );
			pKV->SetInt( "$pass", 0 );
			g_pMatSMAAEdge = MakeMaterial( "__hl2rpm_smaa_edge", pKV );
		}
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_SMAA" );
			pKV->SetInt( "$pass", 1 );
			pKV->SetString( "$edgetexture", "_rt_hl2rpm_smaa_edges" );
			pKV->SetString( "$areatexture", "deferred/smaa_area" );
			pKV->SetString( "$searchtexture", "deferred/smaa_search" );
			g_pMatSMAAWeight = MakeMaterial( "__hl2rpm_smaa_weight", pKV );
		}
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_SMAA" );
			pKV->SetInt( "$pass", 2 );
			pKV->SetString( "$blendtexture", "_rt_hl2rpm_smaa_blend" );
			g_pMatSMAABlend = MakeMaterial( "__hl2rpm_smaa_blend", pKV );
		}
	}
	return IsOk( g_pMatSMAAEdge ) && IsOk( g_pMatSMAAWeight ) && IsOk( g_pMatSMAABlend );
}

static ConVar r_deferred_smaa_stencil( "r_deferred_smaa_stencil", "1", 0,
	"Use HW stencil masking to skip SMAA 1x pass-1 blending weight search on non-edge pixels" );

bool DeferredPostFX_DrawSMAA( const CViewSetup &view, ITexture *pSourceTex )
{
	const int w = view.width;
	const int h = view.height;
	if ( w < 2 || h < 2 )
		return false;

	ITexture *pEdges = GetDefRT_SMAAEdges();
	ITexture *pBlend = GetDefRT_SMAABlend();
	if ( !pEdges || !pBlend
		|| pEdges->GetActualWidth() != w || pEdges->GetActualHeight() != h
		|| pBlend->GetActualWidth() != w || pBlend->GetActualHeight() != h )
		return false;

	if ( !EnsureSMAAMaterials() )
		return false;

	CMatRenderContextPtr pRC( materials );
	ITexture *pSrc = NULL;
	if ( pSourceTex && !pSourceTex->IsError()
		&& pSourceTex->GetActualWidth() == w && pSourceTex->GetActualHeight() == h )
	{
		pSrc = pSourceTex;
	}
	else
	{
		if ( view.x != 0 || view.y != 0 )
			return false;
		ITexture *pFrame = materials->FindTexture( "_rt_FullFrameFB", TEXTURE_GROUP_RENDER_TARGET );
		if ( !pFrame || pFrame->IsError()
			|| pFrame->GetActualWidth() != w || pFrame->GetActualHeight() != h )
			return false;
		Rect_t rect = { 0, 0, w, h };
		pRC->CopyRenderTargetToTextureEx( pFrame, 0, &rect, &rect );
		pSrc = pFrame;
	}

	ITexture *pSavedCopy = pRC->GetFrameBufferCopyTexture( 0 );
	pRC->SetFrameBufferCopyTexture( pSrc, 0 );

	const bool bUseStencil = r_deferred_smaa_stencil.GetBool();

	// Keep pEdges/pBlend inside a single PushRenderTargetAndViewport pair (no intermediate backbuffer rebind
	// between Pass 0 and Pass 1) and explicitly assert stencil state before each pass.
	pRC->PushRenderTargetAndViewport( pEdges, 0, 0, w, h );
	pRC->ClearColor4ub( 0, 0, 0, 0 );
	pRC->SetStencilEnable( false );
	pRC->SetStencilWriteMask( 0xFF );
	pRC->ClearBuffers( true, false, bUseStencil );
	if ( bUseStencil )
	{
		pRC->SetStencilEnable( true );
		pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilPassOperation( STENCILOPERATION_REPLACE );
		pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_ALWAYS );
		pRC->SetStencilReferenceValue( 1 );
		pRC->SetStencilTestMask( 0xFF );
		pRC->SetStencilWriteMask( 0xFF );
	}
	pRC->DrawScreenSpaceRectangle( g_pMatSMAAEdge, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );

	// Pass 1: Blending weight calculation -> _rt_hl2rpm_smaa_blend (preserve stencil; skip non-edge pixels).
	pRC->SetRenderTargetEx( 0, pBlend );
	pRC->ClearColor4ub( 0, 0, 0, 0 );
	pRC->ClearBuffers( true, false, false );
	if ( bUseStencil )
	{
		pRC->SetStencilEnable( true );
		pRC->SetStencilFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilZFailOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilPassOperation( STENCILOPERATION_KEEP );
		pRC->SetStencilCompareFunction( STENCILCOMPARISONFUNCTION_EQUAL );
		pRC->SetStencilReferenceValue( 1 );
		pRC->SetStencilTestMask( 0xFF );
		pRC->SetStencilWriteMask( 0x00 );
	}
	pRC->DrawScreenSpaceRectangle( g_pMatSMAAWeight, 0, 0, w, h, 0, 0, w - 1, h - 1, w, h );
	pRC->SetStencilTestMask( 0xFF );
	pRC->SetStencilWriteMask( 0xFF );
	pRC->SetStencilEnable( false );
	pRC->PopRenderTargetAndViewport();

	// Pass 2: Neighborhood blend + edge-protected AMD CAS + TPDF dither -> active LDR target (backbuffer).
	pRC->ClearColor4ub( 0, 0, 0, 255 );
	pRC->DrawScreenSpaceRectangle( g_pMatSMAABlend, view.x, view.y, w, h, 0, 0, w - 1, h - 1, w, h );

	pRC->SetFrameBufferCopyTexture( pSavedCopy, 0 );
	return true;
}

//-----------------------------------------------------------------------------
// HL2RPM: Linear FP16 HDR Temporal Anti-Aliasing (TAA)
//   - 16-sample Halton(2,3) sub-pixel projection jitter (first 8 cover full 8x SSAA)
//   - Exact unjittered world->screen motion vectors + 3x3 depth dilation
//   - 5-tap Catmull-Rom bicubic history + disocclusion depth check + Karis YCoCg clip
//-----------------------------------------------------------------------------
static bool EnsureTAAMaterials()
{
	if ( !g_bTAATried )
	{
		g_bTAATried = true;
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_TAA" );
			pKV->SetInt( "$pass", 0 );
			g_pMatTAAResolve = MakeMaterial( "__hl2rpm_taa_resolve", pKV );
		}
		{
			KeyValues *pKV = new KeyValues( "HL2RPM_TAA" );
			pKV->SetInt( "$pass", 1 );
			g_pMatTAADepthCopy = MakeMaterial( "__hl2rpm_taa_depthcopy", pKV );
		}
	}
	return IsOk( g_pMatTAAResolve ) && IsOk( g_pMatTAADepthCopy );
}

// Switching off post-processing leaves scaled views in an FP16 target
// even though the *colour* is LDR. Storage and tone weighting are distinct.
static bool TAAStoresDepthInAlpha()
{
	ITexture *a = GetDefRT_TAAHist( 0 );
	ITexture *b = GetDefRT_TAAHist( 1 );
	return a && b && a->GetImageFormat() == IMAGE_FORMAT_RGBA16161616F &&
		b->GetImageFormat() == IMAGE_FORMAT_RGBA16161616F;
}

bool DeferredPostFX_CanDrawTAA( int w, int h, bool hdr )
{
	// The projection must not jitter if AA falls back to FXAA.
	if ( w < 2 || h < 2 )
		return false;
	for ( int i = 0; i < 2; ++i )
	{
		ITexture *p = GetDefRT_TAAHist( i );
		if ( !p || p->GetActualWidth() < w || p->GetActualHeight() < h ||
			( hdr && p->GetImageFormat() != IMAGE_FORMAT_RGBA16161616F ) )
			return false;
	}
	if ( !TAAStoresDepthInAlpha() )
	{
		ITexture *z = GetDefRT_TAADepthPrev();
		if ( !z || z->GetActualWidth() < w || z->GetActualHeight() < h )
			return false;
	}
	return EnsureTAAMaterials();
}

int DeferredPostFX_ApplyTAAJitter( CViewSetup &worldView )
{
	const float flScale = r_deferred_taa_jitter.GetFloat();
	if ( flScale <= 0.0001f || worldView.width < 2 || worldView.height < 2 )
		return 0;

	// 16-sample Halton(2, 3) sequence centered in [-0.5, +0.5] px (well-stratified in both 8 and 16 frames)
	static const float kHalton16[16][2] = {
		{  0.000000f, -0.166667f },
		{ -0.250000f,  0.166667f },
		{  0.250000f, -0.388889f },
		{ -0.375000f, -0.055556f },
		{  0.125000f,  0.277778f },
		{ -0.125000f, -0.277778f },
		{  0.375000f,  0.055556f },
		{ -0.437500f,  0.388889f },
		{  0.062500f, -0.462963f },
		{ -0.187500f, -0.129630f },
		{  0.312500f,  0.203704f },
		{ -0.312500f, -0.351852f },
		{  0.187500f, -0.018519f },
		{ -0.062500f,  0.314815f },
		{  0.437500f, -0.240741f },
		{ -0.468750f,  0.092593f },
	};

	const int idx = s_iTAAJitterIdx & 15;
	s_iTAAJitterIdx = ( s_iTAAJitterIdx + 1 ) & 15;

	const float dx = kHalton16[idx][0] * flScale / (float)worldView.width;
	const float dy = kHalton16[idx][1] * flScale / (float)worldView.height;

	worldView.m_bOffCenter = true;
	worldView.m_flOffCenterLeft   = dx;
	worldView.m_flOffCenterRight  = 1.0f + dx;
	worldView.m_flOffCenterBottom = dy;
	worldView.m_flOffCenterTop    = 1.0f + dy;
	return idx + 1;
}

void DeferredPostFX_SetTAAViewMatrices( const Vector &origin, const Vector &fwd, float flFov, const VMatrix &matUnjitteredW2S )
{
	s_vecTAACurCamPos = origin;
	s_vecTAACurCamFwd = fwd;
	s_flTAACurFov = flFov;
	s_matTAACurW2S = matUnjitteredW2S;
}

#ifdef MERIDIAN_TAA_PROBE
#include "deferred_taa_probe.h"
#endif

ITexture *DeferredPostFX_DrawTAA( const CViewSetup &view, ITexture *pSourceScene, bool bHDRScene )
{
	if ( !pSourceScene || pSourceScene->IsError() )
		return NULL;

	const int w = view.width;
	const int h = view.height;
	if ( !DeferredPostFX_CanDrawTAA( w, h, bHDRScene ) )
		return NULL;

	const bool alphaDepth = TAAStoresDepthInAlpha();
	ITexture *pDepthPrev = alphaDepth ? NULL : GetDefRT_TAADepthPrev();
	static bool lastHDR = false, lastAlphaDepth = false;
	const int curFrame = gpGlobals->framecount;
	// Object transforms are valid only for the immediately preceding frame.
	// A skipped view or a second draw of the same frame cannot reuse them.
	const bool bConsecutive = curFrame == s_iTAALastFrame + 1;
	const bool bSameSize = ( w == s_iTAALastW && h == s_iTAALastH );
	const bool bTeleported = s_bHaveTAAPrevMat && ( ( s_vecTAACurCamPos - s_vecTAAPrevCamPos ).LengthSqr() > ( 256.0f * 256.0f ) );
	const bool bFovChanged = s_bHaveTAAPrevMat && ( fabsf( s_flTAACurFov - s_flTAAPrevFov ) > 0.5f );
	static float lastJitter = -1.0f;
	const float jitter = r_deferred_taa_jitter.GetFloat();
	const bool samplingChanged = fabsf( jitter - lastJitter ) > 0.001f;
	lastJitter = jitter;
	const bool bHistoryValid = s_bTAAHistoryValid && s_bHaveTAAPrevMat && bConsecutive && bSameSize && !bTeleported &&
		!samplingChanged && lastHDR == bHDRScene && lastAlphaDepth == alphaDepth &&
		!bFovChanged && s_iPrevTAADebug == r_deferred_taa_debug.GetInt() && DotProduct( s_vecTAAPrevCamFwd, s_vecTAACurCamFwd ) > 0.5f;
	const bool stationary = bHistoryValid && s_vecTAAPrevCamPos == s_vecTAACurCamPos && s_matTAAPrevW2S == s_matTAACurW2S;
	s_nTAAStillFrames = stationary ? Min( 64, s_nTAAStillFrames + 1 ) : 0;
	const float steady = clamp( ( s_nTAAStillFrames - 8 ) / 32.0f, 0.0f, 1.0f );

	s_iTAAHistCur ^= 1;
	ITexture *pHistPrev = GetDefRT_TAAHist( 1 - s_iTAAHistCur );
	ITexture *pHistCur  = GetDefRT_TAAHist( s_iTAAHistCur );
	const int outW = pHistCur->GetActualWidth(), outH = pHistCur->GetActualHeight();
	const bool reconstruct = outW > w || outH > h;

	taaData_t taa;
	taa.matCurW2S = s_matTAACurW2S;
	// ProjectUnjittered only uses X, Y and W. Use the unused Z row of
	// this private copy for the display grid and Source's y-up jitter.
	taa.matCurW2S[2][0] = 1.0f / outW;
	taa.matCurW2S[2][1] = 1.0f / outH;
	// Fresh samples need the real projection offset even at native resolution.
	// The radial history kernel and sharpening remain exclusive to upscaling.
	const bool jittered = view.m_bOffCenter && ( reconstruct || ( alphaDepth && jitter > 0.0001f ) );
	taa.matCurW2S[2][2] = jittered ? view.m_flOffCenterLeft * w : 0.0f;
	taa.matCurW2S[2][3] = jittered ? -view.m_flOffCenterBottom * h : 0.0f;
	taa.matPrevW2S = bHistoryValid ? s_matTAAPrevW2S : s_matTAACurW2S;
	taa.matPrevW2S[2][0] = s_nMoved > 0 ? 1.0f : 0.0f;
	// The combined TAA upscale skips the separate post-tonemap CAS pass.
	// Set this in the queued view, only when the history reaches display size.
	static ConVarRef upscale( "r_deferred_upscale", true );
	const int filter = upscale.IsValid() ? upscale.GetInt() : 0;
	taa.matPrevW2S[2][1] = reconstruct && ( filter == 1 || filter == 3 ) && IsPostFXActive() ?
		r_hl2rpm_sharpen.GetFloat() : 0.0f;

	// Translation gives a conservative screen-space parallax bound for
	// history clipping. Pure rotation does not uncover foreground edges.
	taa.matPrevW2S[2][2] = bHistoryValid ? ( s_vecTAACurCamPos - s_vecTAAPrevCamPos ).Length() * w : 0.0f;
	taa.vecPrevCamPos.Init( s_vecTAAPrevCamPos.x, s_vecTAAPrevCamPos.y, s_vecTAAPrevCamPos.z, steady );
	taa.vecPrevCamFwd.Init( s_vecTAAPrevCamFwd.x, s_vecTAAPrevCamFwd.y, s_vecTAAPrevCamFwd.z, stationary ? 1.0f : 0.0f );
	taa.vecParams0.Init(
		r_deferred_taa_alpha.GetFloat(),
		r_deferred_taa_gamma.GetFloat(),
		bHistoryValid ? 1.0f : 0.0f,
		bHDRScene ? 1.0f : 0.0f );
	taa.vecParams1.Init(
		1.0f / (float)pSourceScene->GetActualWidth(),
		1.0f / (float)pSourceScene->GetActualHeight(),
		r_deferred_taa_disocc.GetFloat(),
		(float)r_deferred_taa_debug.GetInt() );

	QUEUE_FIRE( CommitTAAData, taa );
	QUEUE_FIRE( CommitTexture_TAA, pHistPrev, pDepthPrev );

	CMatRenderContextPtr pRC( materials );
	ITexture *pSavedCopy = pRC->GetFrameBufferCopyTexture( 0 );
	pRC->SetFrameBufferCopyTexture( pSourceScene, 0 );

	if ( s_nMoved > 0 )
	{
		// Include jitter, reconstruction and the whole depth footprint.
		const float x = 4.0f / w, y = 4.0f / h;
		pRC->SetVectorRenderingParameter( VECTOR_RENDERPARM_MOTION_MIN, Vector( s_MotionMin.x - x, s_MotionMin.y - y, 0 ) );
		pRC->SetVectorRenderingParameter( VECTOR_RENDERPARM_MOTION_MAX, Vector( s_MotionMax.x + x, s_MotionMax.y + y, 1 ) );
	}
	else
	{
		// Wind is discovered in the queued G-buffer draws. It can select
		// the motion shader even after the last rigid object disappeared.
		pRC->SetVectorRenderingParameter( VECTOR_RENDERPARM_MOTION_MAX, vec3_origin );
	}

	// Pass 0: TAA Resolve -> pHistCur (Linear FP16 HDR)
	pRC->PushRenderTargetAndViewport( pHistCur, 0, 0, outW, outH );
	pRC->DrawScreenSpaceRectangle( g_pMatTAAResolve, 0, 0, outW, outH,
		0, 0, outW - 1, outH - 1, outW, outH );
	pRC->PopRenderTargetAndViewport();

#ifdef MERIDIAN_TAA_PROBE
	MeridianTAAProbe::Capture( pRC, pSourceScene, pHistCur, curFrame, taa );
#endif

	// Separate depth history only when the scene lacks FP16 alpha.
	ITexture *pDepthCur = GetDefRT_Depth();
	if ( pDepthPrev && pDepthCur && !pDepthCur->IsError() )
	{
		pRC->PushRenderTargetAndViewport( pDepthPrev, 0, 0, w, h );
		pRC->DrawScreenSpaceRectangle( g_pMatTAADepthCopy, 0, 0, w, h,
			0, 0, w - 1, h - 1, pDepthCur->GetActualWidth(), pDepthCur->GetActualHeight() );
		pRC->PopRenderTargetAndViewport();
	}

	pRC->SetFrameBufferCopyTexture( pSavedCopy, 0 );

	s_matTAAPrevW2S = s_matTAACurW2S;
	s_vecTAAPrevCamPos = s_vecTAACurCamPos;
	s_vecTAAPrevCamFwd = s_vecTAACurCamFwd;
	s_flTAAPrevFov = s_flTAACurFov;
	s_iTAALastFrame = curFrame;
	s_iTAALastW = w;
	s_iTAALastH = h;
	s_iPrevTAADebug = r_deferred_taa_debug.GetInt();
	lastHDR = bHDRScene;
	lastAlphaDepth = alphaDepth;
	s_bTAAHistoryValid = true;
	s_bHaveTAAPrevMat = true;

	return pHistCur;
}
