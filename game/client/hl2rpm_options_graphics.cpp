//========= HL2RPM ============================================================//
//
// Purpose: "Graphics", "Effects" and "Sound and interface" pages inside the
// standard Options dialog (GameUI).
//
// GameUI.dll is closed source, so the pages are injected at runtime: a hidden
// ticking panel watches for the "OptionsDialog" panel and calls its (virtual)
// PropertyDialog::AddPage with our pages. The vgui_controls headers of Mapbase
// are ABI identical to the ones GameUI was built with (only an access
// specifier and a const differ in Panel.h), and all further communication
// with the dialog (ResetData / ApplyChanges / ApplyButtonEnable) goes through
// VGUI messages.
//
// The Graphics and Effects pages dynamically adapt their contents to the
// selected renderer mode: Classic Forward (r_forwardplus 0) or Forward+
// (r_forwardplus 1). Every setting in Graphics and Effects displays a concise
// explanation of what it does.
//
//=============================================================================//

#include "cbase.h"
#include "ienginevgui.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/materialsystem_config.h"
#include "igamesystem.h"
#include "hl2rpm_forwardplus.h"
#include "deferred/cdeferred_manager_client.h"
#include "deferred/deferred_inspect.h"
#include "deferred/deferred_map_lighting.h"
#include "deferred/deferred_rt.h"

#include <vgui/IVGui.h>
#include <vgui/IPanel.h>
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>
#include <vgui_controls/PropertyPage.h>
#include <vgui_controls/PropertyDialog.h>
#include <vgui_controls/PropertySheet.h>
#include <vgui_controls/ComboBox.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/CheckButton.h>

#include "tier0/memdbgon.h"

// On the TF2 x64 runtime a live software-lighting change redownloads all
// lightmaps while a queued render context can still own the old targets.
// This happens even in stock Forward. Let the engine finish switching to a
// synchronous context *before* it sees the new flag. Do not stall draw calls
// or change the normal launch / map-load settings.
namespace
{
class CLightingModeChange : public CAutoGameSystemPerFrame
{
public:
	void LevelInitPostEntity() override
	{
		m_lighting = cvar->FindVar( "mat_softwarelighting" );
		m_queue = cvar->FindVar( "mat_queue_mode" );
		if ( m_lighting && m_queue )
			cvar->InstallGlobalChangeCallback( OnChanged );
	}

	void LevelShutdownPreEntity() override
	{
		if ( m_lighting && m_queue )
			cvar->RemoveGlobalChangeCallback( OnChanged );
		if ( m_pending )
			Restore();
		m_lighting = m_queue = nullptr;
	}
	void Shutdown() override { LevelShutdownPreEntity(); }

	void Update( float ) override
	{
		if ( !m_pending )
			return;

		if ( --m_timeout == 0 )
		{
			Warning( "Could not change mat_softwarelighting safely. Keeping current lighting.\n" );
			Restore();
			return;
		}
		if ( materials->GetThreadMode() != MATERIAL_SINGLE_THREADED )
			return;
		if ( m_lighting->GetBool() != m_target )
		{
			m_internal = true;
			m_lighting->SetValue( m_target ? 1 : 0 );
			m_internal = false;
			return;
		}
		if ( materials->GetCurrentConfigForVideoCard().bSoftwareLighting == m_target && --m_frames == 0 )
			Restore();
	}

private:
	static void OnChanged( IConVar *var, const char *, float oldValue );

	void Restore()
	{
		m_pending = false;
		if ( m_queue->GetInt() == 0 && m_oldMode != 0 )
			m_queue->SetValue( m_oldMode );
	}

	ConVar *m_lighting = nullptr;
	ConVar *m_queue = nullptr;
	int m_oldMode = 0, m_frames = 0, m_timeout = 0;
	bool m_pending = false, m_target = false, m_internal = false;
};

CLightingModeChange s_lightChange;
void CLightingModeChange::OnChanged( IConVar *var, const char *, float oldValue )
{
	CLightingModeChange &s = s_lightChange;
	if ( var != static_cast<IConVar *>( s.m_lighting ) || !ThreadInMainThread() || s.m_internal )
		return;

	const bool requested = s.m_lighting->GetBool();
	if ( requested == ( oldValue != 0.0f ) )
		return;
	if ( !s.m_pending && s.m_queue->GetInt() == 0 && materials->GetThreadMode() == MATERIAL_SINGLE_THREADED )
		return;
	if ( !s.m_pending || s.m_queue->GetInt() != 0 )
		s.m_oldMode = s.m_queue->GetInt();
	s.m_pending = true;
	s.m_target = requested;
	s.m_frames = 3;
	s.m_timeout = 120;
	s.m_internal = true;
	s.m_lighting->SetValue( oldValue != 0.0f ? 1 : 0 );
	s.m_queue->SetValue( 0 );
	s.m_internal = false;
	DevMsg( "Deferring mat_softwarelighting %d until the material queue is idle.\n", requested ? 1 : 0 );
}
}

using namespace vgui;

// ---------------------------------------------------------------------------
// Choices
// ---------------------------------------------------------------------------
struct GfxChoice_t
{
	const char *pszLabel;
	float flValue;
};

enum RendererMode_e
{
	REND_FORWARD = 0,
	REND_FORWARDPLUS = 1,
	REND_DEFERRED = 2,
	REND_MODE_COUNT = 3
};

static const GfxChoice_t s_RendererChoices[] =
{
	{ "#HL2RPM_Gfx_Rend_Deferred", REND_DEFERRED },
	{ "#HL2RPM_Gfx_Rend_ForwardPlus", REND_FORWARDPLUS },
	{ "#HL2RPM_Gfx_Rend_Forward", REND_FORWARD },
};
static const GfxChoice_t s_ShadowChoices[] =
{
	{ "#HL2RPM_Gfx_Q_VeryLow", 0 }, { "#HL2RPM_Gfx_Q_Low", 1 }, { "#HL2RPM_Gfx_Q_Medium", 2 },
	{ "#HL2RPM_Gfx_Q_High", 3 }, { "#HL2RPM_Gfx_Q_VeryHigh", 4 }, { "#HL2RPM_Gfx_Q_Ultra", 5 },
};
static const GfxChoice_t s_EffectChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_Q_Low", 1 }, { "#HL2RPM_Gfx_Q_Medium", 2 }, { "#HL2RPM_Gfx_Q_High", 3 },
};
static const GfxChoice_t s_RainChoices[] =
{
	{ "#HL2RPM_Gfx_Rain_Low", 0.5f }, { "#HL2RPM_Gfx_Rain_Medium", 1.0f }, { "#HL2RPM_Gfx_Rain_High", 1.5f },
};
static const GfxChoice_t s_DeferredSkyChoices[] =
{
	{ "#HL2RPM_Gfx_Sky_Volume", 0 },
	{ "#HL2RPM_Gfx_Sky_Map", 1 },
	{ "#HL2RPM_Gfx_Sky_DayCycle", 2 },
};
static const GfxChoice_t s_DeferredRainChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 },
	{ "#HL2RPM_Gfx_Rain_Low", 0.5f }, { "#HL2RPM_Gfx_Rain_Medium", 1.0f }, { "#HL2RPM_Gfx_Rain_High", 1.5f },
	{ "#HL2RPM_Gfx_Rain_Particles", 2.0f }, { "#HL2RPM_Gfx_Rain_Mesh", 3.0f },
};
static const GfxChoice_t s_SSRChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_Q_Medium", 1 }, { "#HL2RPM_Gfx_Q_High", 2 },
};
static const GfxChoice_t s_DeferredAOChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_AOObjects", 2 }, { "#HL2RPM_Gfx_AOFull", 1 },
};
static const GfxChoice_t s_DeferredWaterChoices[] =
{
	{ "#HL2RPM_Gfx_WaterSky", 0 }, { "#HL2RPM_Gfx_WaterLit", 1 }, { "#HL2RPM_Gfx_WaterFull", 2 },
};
static const GfxChoice_t s_MonitorChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "FPS", 1 }, { "#HL2RPM_Gfx_Inspect", 2 }, { "#HL2RPM_Gfx_InspectFPS", 3 },
};
static const GfxChoice_t s_DeferredAAChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 },
	{ "#HL2RPM_Gfx_AA_FXAA", 1 },
	{ "#HL2RPM_Gfx_AA_SMAA", 2 },
	{ "#HL2RPM_Gfx_AA_TAA", 3 },
	{ "#HL2RPM_Gfx_AA_TAACompact", 4 },
};
static const GfxChoice_t s_LocalProbeChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 },
	{ "#HL2RPM_Gfx_ProbeRaw", 1 },
	{ "#HL2RPM_Gfx_ProbeBox", 2 },
	{ "#HL2RPM_Gfx_ProbeTime", 3 },
};
static const GfxChoice_t s_EnvProbeChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 },
	{ "#HL2RPM_Gfx_EnvProbe_Balanced", 1 },
	{ "#HL2RPM_Gfx_EnvProbe_Realtime", 2 },
};
static const GfxChoice_t s_HDRSceneChoices[] =
{
	{ "#HL2RPM_Gfx_HDRScene_LDR", 0 },
	{ "#HL2RPM_Gfx_HDRScene_FP16", 1 },
};
static const GfxChoice_t s_TonemapChoices[] =
{
	{ "#HL2RPM_Gfx_Tonemap_Legacy", 0 },
	{ "#HL2RPM_Gfx_Tonemap_AgX", 1 },
	{ "#HL2RPM_Gfx_Tonemap_ACES", 2 },
	{ "#HL2RPM_Gfx_Tonemap_PBRNeutral", 3 },
	{ "#HL2RPM_Gfx_Tonemap_Meridian", 4 },
};
static const GfxChoice_t s_DoFChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_DoF_Zoom", 1 }, { "#HL2RPM_Gfx_DoF_Always", 2 },
};
static const GfxChoice_t s_RenderScaleChoices[] =
{
	{ "100%", 1.0f }, { "85%", 0.85f }, { "80%", 0.8f }, { "75%", 0.75f }, { "67%", 0.667f }, { "50%", 0.5f },
};
static const GfxChoice_t s_SharpenChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_Q_Low", 0.2f }, { "#HL2RPM_Gfx_Q_Medium", 0.4f }, { "#HL2RPM_Gfx_Q_High", 0.65f },
};
static const GfxChoice_t s_OnOffChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_On", 1 },
};
static const GfxChoice_t s_InvertedOnOffChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 1 }, { "#HL2RPM_Gfx_On", 0 },
};
static const GfxChoice_t s_LowHighChoices[] =
{
	{ "#HL2RPM_Gfx_Q_Low", 0 }, { "#HL2RPM_Gfx_Q_High", 1 },
};
static const GfxChoice_t s_ShaderDetailChoices[] =
{
	{ "#HL2RPM_Gfx_Q_Low", 1 }, { "#HL2RPM_Gfx_Q_High", 0 },
};
static const GfxChoice_t s_WaterDetailChoices[] =
{
	{ "#HL2RPM_Gfx_Water_Simple", 0 }, { "#HL2RPM_Gfx_Water_World", 1 }, { "#HL2RPM_Gfx_Water_All", 2 },
};
static const GfxChoice_t s_MSAAChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "2x MSAA", 2 }, { "4x MSAA", 4 }, { "8x MSAA", 8 },
};
static const GfxChoice_t s_HDRChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_HDR_Bloom", 1 }, { "#HL2RPM_Gfx_HDR_Full", 2 },
};
static const GfxChoice_t s_TextureChoices[] =
{
	{ "#HL2RPM_Gfx_Q_Low", 2 }, { "#HL2RPM_Gfx_Q_Medium", 1 }, { "#HL2RPM_Gfx_Q_High", 0 }, { "#HL2RPM_Gfx_Q_VeryHigh", -1 },
};
static const GfxChoice_t s_ModelChoices[] =
{
	{ "#HL2RPM_Gfx_Q_Low", 2 }, { "#HL2RPM_Gfx_Q_Medium", 1 }, { "#HL2RPM_Gfx_Q_High", 0 },
};
static const GfxChoice_t s_FilteringChoices[] =
{
	{ "#HL2RPM_Gfx_Filt_Bilinear", 0 }, { "#HL2RPM_Gfx_Filt_Trilinear", 1 },
	{ "#HL2RPM_Gfx_Filt_Aniso2", 2 }, { "#HL2RPM_Gfx_Filt_Aniso4", 4 },
	{ "#HL2RPM_Gfx_Filt_Aniso8", 8 }, { "#HL2RPM_Gfx_Filt_Aniso16", 16 },
};
static const GfxChoice_t s_MulticoreChoices[] =
{
	{ "#HL2RPM_Gfx_Multi_Auto", -1 }, { "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_On", 2 },
};
static const GfxChoice_t s_DetailDistChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_Q_Low", 600 }, { "#HL2RPM_Gfx_Q_Medium", 1200 }, { "#HL2RPM_Gfx_Q_High", 4096 },
};
static const GfxChoice_t s_DecalChoices[] =
{
	{ "#HL2RPM_Gfx_Q_Low", 200 }, { "#HL2RPM_Gfx_Q_Medium", 512 }, { "#HL2RPM_Gfx_Q_High", 2048 },
};
static const GfxChoice_t s_MaxShadowChoices[] =
{
	{ "#HL2RPM_Gfx_Q_Low", 16 }, { "#HL2RPM_Gfx_Q_Medium", 32 }, { "#HL2RPM_Gfx_Q_High", 64 },
};
static const GfxChoice_t s_ShadingModeChoices[] =
{
	{ "Original Valve (No Phong/PBR)", 0 },
	{ "Source Phong", 1 },
	{ "Forward+ PBR", 2 },
};
static const GfxChoice_t s_StaticCascadeChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Gfx_Multi_Auto", 1 }, { "#HL2RPM_Gfx_DoF_Always", 2 },
};
static const GfxChoice_t s_ShadowStyleChoices[] =
{
	{ "Crisp 4-CSM", 0 }, { "Soft (HL2 Style)", 1 },
};

struct GfxChoiceList_t
{
	const GfxChoice_t *pChoices;
	int nChoices;
};
#define CHOICES( a ) { a, ARRAYSIZE( a ) }

static const char *s_pszPresetLabels[] =
{
	"#HL2RPM_Gfx_Q_VeryLow",
	"#HL2RPM_Gfx_Q_Low",
	"#HL2RPM_Gfx_Q_Medium",
	"#HL2RPM_Gfx_Q_High",
	"#HL2RPM_Gfx_Q_Ultra",
};
#define GFX_PRESET_COUNT ARRAYSIZE( s_pszPresetLabels )
#define GFX_PRESET_CUSTOM -1
#define GFX_PRESET_960M GFX_PRESET_COUNT
#define GFX_MAX_SETTINGS 24
COMPILE_TIME_ASSERT( GFX_MAX_SETTINGS <= sizeof( unsigned int ) * 8 );

struct GfxPageDesc_t
{
	const char *pszPanelName;		// also how the injector finds an already added page
	const char *pszTitle;
	const char *pszPresetLabel;
	int nSettings;
	int iPresetStart;				// first setting included in presets
	int nPresetSettings;			// number of settings included in presets (0 if none)
	const char * const *ppszConVars;
	const char * const *ppszLabels;
	const char * const *ppszDescs;	// optional per-setting descriptions (NULL if none)
	const GfxChoiceList_t *pChoices;
	const float *pflPresets;		// [ GFX_PRESET_COUNT ][ nPresetSettings ]
	uint32 nRestartMask;			// bitmask of settings whose change needs a restart
	const char *pszHint;
};

// ---------------------------------------------------------------------------
// Page "Graphics" (Classic Forward): standard Source Engine settings
// ---------------------------------------------------------------------------
enum GfxFwdSetting_e
{
	GFXF_RENDERER = 0,			// r_forwardplus 0 Forward / 1 Forward+
	// Preset settings
	GFXF_SHADOWS,				// r_shadowrendertotexture 0 Low / 1 High
	GFXF_FLASHLIGHT_SHADOWS,	// r_flashlightdepthtexture 0/1
	GFXF_SHADERS,				// mat_reducefillrate 1 Low / 0 High
	GFXF_WATER,					// r_waterforceexpensive + r_waterforcereflectentities (0..2)
	GFXF_MSAA,					// mat_antialias 0 / 2 / 4 / 8
	GFXF_HDR,					// mat_hdr_level 0 Off / 1 Bloom / 2 Full
	GFXF_TEXTURES,				// mat_picmip 2 / 1 / 0 / -1
	GFXF_MODELS,				// r_rootlod 2 / 1 / 0
	GFXF_FILTERING,				// mat_trilinear / mat_forceaniso (0..16)
	// Non-preset settings below
	GFXF_VSYNC,					// mat_vsync 0/1
	GFXF_MULTICORE,				// mat_queue_mode -1 / 0 / 2

	GFXF_SETTING_COUNT
};
#define GFXF_PRESET_SETTINGS ( GFXF_VSYNC - GFXF_SHADOWS )

static const char *s_pszGfxFwdConVars[GFXF_SETTING_COUNT] =
{
	"__hl2rpm_renderer_mode",
	"r_shadowrendertotexture",
	"r_flashlightdepthtexture",
	"mat_reducefillrate",
	"r_waterforceexpensive",
	"mat_antialias",
	"mat_hdr_level",
	"mat_picmip",
	"r_rootlod",
	"mat_forceaniso",
	"mat_vsync",
	"mat_queue_mode",
};

static const char *s_pszGfxFwdLabels[GFXF_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Renderer",
	"#HL2RPM_Gfx_Fwd_Shadows",
	"#HL2RPM_Gfx_Fwd_FlashlightShadows",
	"#HL2RPM_Gfx_Fwd_Shaders",
	"#HL2RPM_Gfx_Fwd_Water",
	"#HL2RPM_Gfx_AA",
	"#HL2RPM_Gfx_Fwd_HDR",
	"#HL2RPM_Gfx_Textures",
	"#HL2RPM_Gfx_Models",
	"#HL2RPM_Gfx_Filtering",
	"#HL2RPM_Gfx_VSync",
	"#HL2RPM_Gfx_Multicore",
};

static const char *s_pszGfxFwdDescs[GFXF_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Desc_Renderer",
	"#HL2RPM_Gfx_Desc_Fwd_Shadows",
	"#HL2RPM_Gfx_Desc_Fwd_FlashlightShadows",
	"#HL2RPM_Gfx_Desc_Fwd_Shaders",
	"#HL2RPM_Gfx_Desc_Fwd_Water",
	"#HL2RPM_Gfx_Desc_Fwd_MSAA",
	"#HL2RPM_Gfx_Desc_Fwd_HDR",
	"#HL2RPM_Gfx_Desc_Textures",
	"#HL2RPM_Gfx_Desc_Models",
	"#HL2RPM_Gfx_Desc_Filtering",
	"#HL2RPM_Gfx_Desc_VSync",
	"#HL2RPM_Gfx_Desc_Multicore",
};

static const GfxChoiceList_t s_GfxFwdChoices[GFXF_SETTING_COUNT] =
{
	CHOICES( s_RendererChoices ),
	CHOICES( s_LowHighChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_ShaderDetailChoices ),
	CHOICES( s_WaterDetailChoices ),
	CHOICES( s_MSAAChoices ),
	CHOICES( s_HDRChoices ),
	CHOICES( s_TextureChoices ),
	CHOICES( s_ModelChoices ),
	CHOICES( s_FilteringChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_MulticoreChoices ),
};

static const float s_flGfxFwdPresets[GFX_PRESET_COUNT][GFXF_PRESET_SETTINGS] =
{
	//	shad flash shdr water msaa hdr tex mdl filt
	{	0,   0,    1,   0,    0,   0,  2,  2,  0   },	// very low
	{	0,   0,    1,   0,    0,   1,  1,  1,  1   },	// low
	{	1,   1,    0,   1,    2,   2,  0,  0,  4   },	// medium
	{	1,   1,    0,   2,    4,   2,  0,  0,  8   },	// high
	{	1,   1,    0,   2,    8,   2,  -1, 0,  16  },	// ultra
};

static const GfxPageDesc_t s_GraphicsForwardPage =
{
	"HL2RPMGraphicsPage", "#HL2RPM_Options_Graphics", "#HL2RPM_Gfx_Preset",
	GFXF_SETTING_COUNT, GFXF_SHADOWS, GFXF_PRESET_SETTINGS, s_pszGfxFwdConVars, s_pszGfxFwdLabels, s_pszGfxFwdDescs, s_GfxFwdChoices, &s_flGfxFwdPresets[0][0],
	0, "#HL2RPM_Gfx_Fwd_Hint",
};

// ---------------------------------------------------------------------------
// Page "Graphics" (Forward+): 4-CSM, Baked ToD GI, 3-Mode Shading, PCC, MSAA
// ---------------------------------------------------------------------------
enum GfxFwdPlusSetting_e
{
	GFXP_RENDERER = 0,			// __hl2rpm_renderer_mode (Deferred / Forward+ / Forward)
	GFXP_SHADING_MODE,			// r_forwardplus_shading 0 Original Valve / 1 Source Phong / 2 Forward+ PBR
	GFXP_PBR_DELIT,				// r_forwardplus_pbr_delit 0/1 (Mode 2 opt-in *_delit.vtf albedo)
	// Preset settings
	GFXP_SUN_SHADOWS,			// r_csm_quality 0..5 (4-cascade unified CSM)
	GFXP_SUN_SHADOW_STYLE,		// r_forwardplus_csm_style 0 Crisp 4-CSM / 1 Soft (HL2 Style)
	GFXP_STATIC_CASCADE,		// r_forwardplus_csm_static_cascade 0 Off / 1 Auto / 2 Always
	GFXP_GI,					// r_forwardplus_gi 0/1 (Baked Per-ToD .fpgi)
	GFXP_LAMP_SHADOWS,			// r_forwardplus_lamp_shadows 0..3 (Dynamic lamp shadow atlas)
	GFXP_PARALLAX_CUBEMAPS,		// r_forwardplus_pcc 0/1 (Per-ToD PCC reflections)
	GFXP_PLAYER_SHADOW,			// r_forwardplus_player_shadow 0/1 (Full-body player shadow)
	GFXP_FLASHLIGHT_SHADOWS,	// r_flashlightdepthtexture 0/1
	GFXP_WATER,					// r_waterforceexpensive + r_waterforcereflectentities (0..2)
	GFXP_MSAA,					// mat_antialias 0 / 2 / 4 / 8
	GFXP_HDR,					// mat_hdr_level 0 Off / 1 Bloom / 2 Full
	GFXP_TEXTURES,				// mat_picmip 2 / 1 / 0 / -1
	GFXP_MODELS,				// r_rootlod 2 / 1 / 0
	GFXP_FILTERING,				// mat_trilinear / mat_forceaniso (0..16)
	// Non-preset settings below
	GFXP_VSYNC,					// mat_vsync 0/1
	GFXP_MULTICORE,				// mat_queue_mode -1 / 0 / 2

	GFXP_SETTING_COUNT
};
#define GFXP_PRESET_SETTINGS ( GFXP_VSYNC - GFXP_SUN_SHADOWS )
COMPILE_TIME_ASSERT( GFXP_SETTING_COUNT <= GFX_MAX_SETTINGS );

static const char *s_pszGfxFwdPlusConVars[GFXP_SETTING_COUNT] =
{
	"__hl2rpm_renderer_mode",
	"r_forwardplus_shading",
	"r_forwardplus_pbr_delit",
	"r_csm_quality",
	"r_forwardplus_csm_style",
	"r_forwardplus_csm_static_cascade",
	"r_forwardplus_gi",
	"r_forwardplus_lamp_shadows",
	"r_forwardplus_pcc",
	"r_forwardplus_player_shadow",
	"r_flashlightdepthtexture",
	"r_waterforceexpensive",
	"mat_antialias",
	"mat_hdr_level",
	"mat_picmip",
	"r_rootlod",
	"mat_forceaniso",
	"mat_vsync",
	"mat_queue_mode",
};

static const char *s_pszGfxFwdPlusLabels[GFXP_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Renderer",
	"Shading mode",
	"PBR delit textures",
	"#HL2RPM_Gfx_SunShadows",
	"Sun shadow style",
	"Static shadow cascade",
	"#HL2RPM_Gfx_GI",
	"#HL2RPM_Gfx_LampShadows",
	"#HL2RPM_Gfx_FwdPlus_PCC",
	"#HL2RPM_Gfx_FwdPlus_PlayerShadow",
	"#HL2RPM_Gfx_Fwd_FlashlightShadows",
	"#HL2RPM_Gfx_Fwd_Water",
	"#HL2RPM_Gfx_AA",
	"#HL2RPM_Gfx_Fwd_HDR",
	"#HL2RPM_Gfx_Textures",
	"#HL2RPM_Gfx_Models",
	"#HL2RPM_Gfx_Filtering",
	"#HL2RPM_Gfx_VSync",
	"#HL2RPM_Gfx_Multicore",
};

static const char *s_pszGfxFwdPlusDescs[GFXP_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Desc_Renderer",
	"Original Valve look, additive Source Phong, or Forward+ PBR (live switch)",
	"Use delit albedo textures (*_delit.vtf) in Forward+ PBR mode",
	"#HL2RPM_Gfx_Desc_SunShadows",
	"Crisp 4-CSM sun shadows or soft HL2-style dynamic penumbra",
	"Caches distant sun shadow cascade on static geometry for higher FPS",
	"Per-time-of-day baked 3D indirect bounce lighting (.fpgi)",
	"Dynamic lamp shadow atlas quality and active shadowed light count",
	"#HL2RPM_Gfx_Desc_FwdPlus_PCC",
	"#HL2RPM_Gfx_Desc_FwdPlus_PlayerShadow",
	"#HL2RPM_Gfx_Desc_Fwd_FlashlightShadows",
	"#HL2RPM_Gfx_Desc_Fwd_Water",
	"#HL2RPM_Gfx_Desc_Fwd_MSAA",
	"#HL2RPM_Gfx_Desc_Fwd_HDR",
	"#HL2RPM_Gfx_Desc_Textures",
	"#HL2RPM_Gfx_Desc_Models",
	"#HL2RPM_Gfx_Desc_Filtering",
	"#HL2RPM_Gfx_Desc_VSync",
	"#HL2RPM_Gfx_Desc_Multicore",
};

static const GfxChoiceList_t s_GfxFwdPlusChoices[GFXP_SETTING_COUNT] =
{
	CHOICES( s_RendererChoices ),
	CHOICES( s_ShadingModeChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_ShadowChoices ),
	CHOICES( s_ShadowStyleChoices ),
	CHOICES( s_StaticCascadeChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_EffectChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_WaterDetailChoices ),
	CHOICES( s_MSAAChoices ),
	CHOICES( s_HDRChoices ),
	CHOICES( s_TextureChoices ),
	CHOICES( s_ModelChoices ),
	CHOICES( s_FilteringChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_MulticoreChoices ),
};

static const float s_flGfxFwdPlusPresets[GFX_PRESET_COUNT][GFXP_PRESET_SETTINGS] =
{
	//	csm sty stc gi  lmp pcc plr flsh wtr msaa hdr tex mdl filt
	{	0,  0,  2,  0,  0,  0,  0,  0,   0,  0,   0,  2,  2,  0   },	// very low
	{	1,  0,  1,  1,  1,  0,  1,  0,   0,  0,   1,  1,  1,  1   },	// low
	{	2,  0,  1,  1,  2,  1,  1,  1,   1,  2,   2,  0,  0,  4   },	// medium
	{	3,  0,  0,  1,  2,  1,  1,  1,   2,  4,   2,  0,  0,  8   },	// high
	{	5,  0,  0,  1,  3,  1,  1,  1,   2,  8,   2,  -1, 0,  16  },	// ultra
};

static const GfxPageDesc_t s_GraphicsForwardPlusPage =
{
	"HL2RPMGraphicsPage", "#HL2RPM_Options_Graphics", "#HL2RPM_Gfx_Preset",
	GFXP_SETTING_COUNT, GFXP_SUN_SHADOWS, GFXP_PRESET_SETTINGS, s_pszGfxFwdPlusConVars, s_pszGfxFwdPlusLabels, s_pszGfxFwdPlusDescs, s_GfxFwdPlusChoices, &s_flGfxFwdPlusPresets[0][0],
	0, "#HL2RPM_Gfx_FwdPlus_Hint",
};

// ---------------------------------------------------------------------------
// Page "Graphics" (Deferred PBR/POM): full deferred pipeline settings
// ---------------------------------------------------------------------------
enum GfxDefSetting_e
{
	GFXD_RENDERER = 0,		// __hl2rpm_renderer_mode (Deferred / Forward+ / Forward)
	GFXD_SUN_SHADOWS,		// r_csm_quality 0..5
	GFXD_LAMP_SHADOWS,		// r_deferred_shadow_quality_pointspot 0..5
	GFXD_SOFT_SHADOWS,		// r_csm_pcss 0/1
	GFXD_BAKED,				// BSP lightmaps, map reload
	GFXD_PROBE_GI,			// time-dependent diffuse probes (.fpgi)
	GFXD_SSAO,				// 2 contacts on movable objects, 1 also GTAO + bent normals
	GFXD_GI,				// r_deferred_gi_quality 0..3 (Temporal Multi-Bounce SSGI)
	GFXD_BOUNCE,			// r_deferred_bounce 0/1
	GFXD_PBR,				// r_deferred_pbr 0/1
	GFXD_POM,				// r_deferred_pom 0/1 (Parallax Occlusion Mapping)
	GFXD_LOCAL_PROBE,		// BSP / box projected / time of day
	GFXD_ENV_PROBE,			// __hl2rpm_env_probe (0 Off / 1 Balanced / 2 Real-time 360°)
	GFXD_WATER,				// sky only / scene refraction / geometry refraction
	GFXD_AA,				// r_deferred_aa 0 Off / 1 FXAA / 2 SMAA 1x / 3 TAA / 4 compact TAA
	GFXD_HDR_SCENE,			// r_hl2rpm_hdr_scene 0 8-bit LDR / 1 Linear FP16 HDR
	GFXD_RENDERSCALE,		// r_hl2rpm_renderscale 1 / 0.85 / 0.8 / 0.75 / 0.667 / 0.5
	GFXD_TEXTURES,			// mat_picmip 2 / 1 / 0 / -1
	GFXD_MODELS,			// r_rootlod 2 / 1 / 0
	GFXD_FILTERING,			// mat_trilinear / mat_forceaniso (0..16)
	// Non-preset settings below
	GFXD_VSYNC,				// mat_vsync 0/1
	GFXD_MULTICORE,			// mat_queue_mode -1 / 0 / 2

	GFXD_SETTING_COUNT
};
#define GFXD_PRESET_SETTINGS ( GFXD_VSYNC - GFXD_SUN_SHADOWS )
COMPILE_TIME_ASSERT( GFXD_SETTING_COUNT <= GFX_MAX_SETTINGS );

static const char *s_pszGfxDefConVars[GFXD_SETTING_COUNT] =
{
	"__hl2rpm_renderer_mode",
	"r_csm_quality",
	"r_deferred_shadow_quality_pointspot",
	"r_csm_pcss",
	"r_deferred_baked_lighting",
	"r_deferred_probe_gi",
	"r_deferred_ssao",
	"r_deferred_gi_quality",
	"r_deferred_bounce",
	"r_deferred_pbr",
	"r_deferred_pom",
	"__hl2rpm_local_probe",
	"__hl2rpm_env_probe",
	"__hl2rpm_water",
	"r_deferred_aa",
	"r_hl2rpm_hdr_scene",
	"r_hl2rpm_renderscale",
	"mat_picmip",
	"r_rootlod",
	"mat_forceaniso",
	"mat_vsync",
	"mat_queue_mode",
};

static const char *s_pszGfxDefLabels[GFXD_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Renderer",
	"#HL2RPM_Gfx_SunShadows",
	"#HL2RPM_Gfx_LampShadows",
	"#HL2RPM_Gfx_SoftShadows",
	"#HL2RPM_Gfx_Baked",
	"#HL2RPM_Gfx_ProbeGI",
	"#HL2RPM_Gfx_SSAO",
	"#HL2RPM_Gfx_GI",
	"#HL2RPM_Gfx_Bounce",
	"#HL2RPM_Gfx_PBR",
	"#HL2RPM_Gfx_POM",
	"#HL2RPM_Gfx_ProbeLocal",
	"#HL2RPM_Gfx_EnvProbe",
	"#HL2RPM_Gfx_WaterReflect",
	"#HL2RPM_Gfx_AA",
	"#HL2RPM_Gfx_HDRScene",
	"#HL2RPM_Gfx_RenderScale",
	"#HL2RPM_Gfx_Textures",
	"#HL2RPM_Gfx_Models",
	"#HL2RPM_Gfx_Filtering",
	"#HL2RPM_Gfx_VSync",
	"#HL2RPM_Gfx_Multicore",
};

static const char *s_pszGfxDefDescs[GFXD_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Desc_Renderer",
	"#HL2RPM_Gfx_Desc_SunShadows",
	"#HL2RPM_Gfx_Desc_LampShadows",
	"#HL2RPM_Gfx_Desc_SoftShadows",
	"#HL2RPM_Gfx_Desc_Baked",
	"#HL2RPM_Gfx_Desc_ProbeGI",
	"#HL2RPM_Gfx_Desc_SSAO",
	"#HL2RPM_Gfx_Desc_GI",
	"#HL2RPM_Gfx_Desc_Bounce",
	"#HL2RPM_Gfx_Desc_PBR",
	"#HL2RPM_Gfx_Desc_POM",
	"#HL2RPM_Gfx_Desc_ProbeLocal",
	"#HL2RPM_Gfx_Desc_EnvProbe",
	"#HL2RPM_Gfx_Desc_WaterReflect",
	"#HL2RPM_Gfx_Desc_AA",
	"#HL2RPM_Gfx_Desc_HDRScene",
	"#HL2RPM_Gfx_Desc_RenderScale",
	"#HL2RPM_Gfx_Desc_Textures",
	"#HL2RPM_Gfx_Desc_Models",
	"#HL2RPM_Gfx_Desc_Filtering",
	"#HL2RPM_Gfx_Desc_VSync",
	"#HL2RPM_Gfx_Desc_Multicore",
};

static const GfxChoiceList_t s_GfxDefChoices[GFXD_SETTING_COUNT] =
{
	CHOICES( s_RendererChoices ),
	CHOICES( s_ShadowChoices ),
	CHOICES( s_ShadowChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_DeferredAOChoices ),
	CHOICES( s_EffectChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_LocalProbeChoices ),
	CHOICES( s_EnvProbeChoices ),
	CHOICES( s_DeferredWaterChoices ),
	CHOICES( s_DeferredAAChoices ),
	CHOICES( s_HDRSceneChoices ),
	CHOICES( s_RenderScaleChoices ),
	CHOICES( s_TextureChoices ),
	CHOICES( s_ModelChoices ),
	CHOICES( s_FilteringChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_MulticoreChoices ),
};

static const float s_flGfxDefPresets[GFX_PRESET_COUNT + 1][GFXD_PRESET_SETTINGS] =
{
	// sun lamp soft baked probeGI ao gi bounce pbr pom local live water aa hdr scale tex mdl filter
	{ 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.5f,   2, 2, 0  },
	{ 1, 2, 0, 1, 1, 0, 0, 0, 1, 0, 2, 0, 0, 1, 1, 0.667f, 1, 1, 2  },
	{ 2, 3, 0, 1, 1, 1, 0, 0, 1, 1, 2, 0, 1, 1, 1, 0.85f,  0, 0, 4  },
	{ 3, 4, 1, 1, 1, 1, 1, 1, 1, 1, 3, 0, 1, 2, 1, 1.0f,   0, 0, 8  },
	{ 5, 5, 1, 1, 1, 1, 3, 1, 1, 1, 3, 1, 2, 3, 1, 1.0f,  -1, 0, 16 },
	{ 2, 2, 0, 1, 1, 2, 0, 0, 1, 1, 2, 0, 1, 4, 1, 0.75f, -1, 0, 8 }, // GTX 960M
};

static const GfxPageDesc_t s_GraphicsDeferredPage =
{
	"HL2RPMGraphicsPage", "#HL2RPM_Options_Graphics", "#HL2RPM_Gfx_Preset",
	GFXD_SETTING_COUNT, GFXD_SUN_SHADOWS, GFXD_PRESET_SETTINGS, s_pszGfxDefConVars, s_pszGfxDefLabels, s_pszGfxDefDescs, s_GfxDefChoices, &s_flGfxDefPresets[0][0],
	0, "#HL2RPM_Gfx_Hint",
};

// ---------------------------------------------------------------------------
// Page "Effects" (Classic Forward): standard Source Engine effects settings
// ---------------------------------------------------------------------------
enum FxFwdSetting_e
{
	FXF_COLORCORRECTION = 0,	// mat_colorcorrection 0/1
	FXF_BLOOM,					// mat_disable_bloom 1 Off / 0 On
	FXF_DYNAMICLIGHT,			// r_dynamic 0/1
	FXF_DETAILPROPS,			// cl_detaildist 0 / 600 / 1200 / 2400
	FXF_DECALS,					// r_decals (+ mp_decals) 200 / 512 / 2048
	FXF_MAXSHADOWS,				// r_shadowmaxrendered 16 / 32 / 64
	// Non-preset settings below
	FXF_MOTIONBLUR,				// mat_motion_blur_enabled 0/1
	FXF_FPS,					// cl_rpm_fps 0/1

	FXF_SETTING_COUNT
};
#define FXF_PRESET_SETTINGS FXF_MOTIONBLUR

static const char *s_pszFxFwdConVars[FXF_SETTING_COUNT] =
{
	"mat_colorcorrection",
	"mat_disable_bloom",
	"r_dynamic",
	"cl_detaildist",
	"r_decals",
	"r_shadowmaxrendered",
	"mat_motion_blur_enabled",
	"cl_rpm_fps",
};

static const char *s_pszFxFwdLabels[FXF_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Fwd_ColorCorrection",
	"#HL2RPM_Gfx_Bloom",
	"#HL2RPM_Gfx_Fwd_DynamicLight",
	"#HL2RPM_Gfx_Fwd_DetailProps",
	"#HL2RPM_Gfx_Fwd_Decals",
	"#HL2RPM_Gfx_Fwd_MaxShadows",
	"#HL2RPM_Gfx_MotionBlur",
	"#HL2RPM_Gfx_FPS",
};

static const char *s_pszFxFwdDescs[FXF_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Desc_Fwd_ColorCorrection",
	"#HL2RPM_Gfx_Desc_Fwd_Bloom",
	"#HL2RPM_Gfx_Desc_Fwd_DynamicLight",
	"#HL2RPM_Gfx_Desc_Fwd_DetailProps",
	"#HL2RPM_Gfx_Desc_Fwd_Decals",
	"#HL2RPM_Gfx_Desc_Fwd_MaxShadows",
	"#HL2RPM_Gfx_Desc_MotionBlur",
	"#HL2RPM_Gfx_Desc_FPS",
};

static const GfxChoiceList_t s_FxFwdChoices[FXF_SETTING_COUNT] =
{
	CHOICES( s_OnOffChoices ),
	CHOICES( s_InvertedOnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_DetailDistChoices ),
	CHOICES( s_DecalChoices ),
	CHOICES( s_MaxShadowChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
};

static const float s_flFxFwdPresets[GFX_PRESET_COUNT][FXF_PRESET_SETTINGS] =
{
	//	cc  nobloom dyn detail decals maxshad
	{	0,  1,      0,  0,     200,   16  },	// very low
	{	0,  1,      1,  600,   200,   16  },	// low
	{	1,  0,      1,  1200,  512,   32  },	// medium
	{	1,  0,      1,  1200,  2048,  32  },	// high
	{	1,  0,      1,  2400,  2048,  64  },	// ultra
};

static const GfxPageDesc_t s_EffectsForwardPage =
{
	"HL2RPMEffectsPage", "#HL2RPM_Options_Effects", "#HL2RPM_Fx_Preset",
	FXF_SETTING_COUNT, 0, FXF_PRESET_SETTINGS, s_pszFxFwdConVars, s_pszFxFwdLabels, s_pszFxFwdDescs, s_FxFwdChoices, &s_flFxFwdPresets[0][0],
	0, "#HL2RPM_Fx_Fwd_Hint",
};

// ---------------------------------------------------------------------------
// Page "Effects" (Forward+): volumetrics, weather atmosphere & Source effects
// ---------------------------------------------------------------------------
enum FxFwdPlusSetting_e
{
	FXP_VOLUMETRICS_SUN = 0,	// r_forwardplus_volumetrics_sun 0..3
	FXP_VOLUMETRICS_LIGHTS,		// r_forwardplus_volumetrics_lights 0..3
	FXP_ATMO_FOG,				// r_weather_fog 0/1
	FXP_RAIN,					// r_weather_rain_density (0.5 / 1.0 / 1.5)
	FXP_WETNESS,				// r_weather_wetness 0/1
	FXP_COLORCORRECTION,		// mat_colorcorrection 0/1
	FXP_BLOOM,					// mat_disable_bloom 1 Off / 0 On
	FXP_DYNAMICLIGHT,			// r_dynamic 0/1
	FXP_DETAILPROPS,			// cl_detaildist 0 / 600 / 1200 / 4096
	FXP_DECALS,					// r_decals (+ mp_decals) 200 / 512 / 2048
	FXP_MAXSHADOWS,				// r_shadowmaxrendered 16 / 32 / 64
	// Non-preset settings below
	FXP_MOTIONBLUR,				// mat_motion_blur_enabled 0/1
	FXP_FPS,					// cl_rpm_fps 0/1

	FXP_SETTING_COUNT
};
#define FXP_PRESET_SETTINGS FXP_MOTIONBLUR
COMPILE_TIME_ASSERT( FXP_SETTING_COUNT <= GFX_MAX_SETTINGS );

static const char *s_pszFxFwdPlusConVars[FXP_SETTING_COUNT] =
{
	"r_forwardplus_volumetrics_sun",
	"r_forwardplus_volumetrics_lights",
	"r_weather_fog",
	"r_weather_rain_density",
	"r_weather_wetness",
	"mat_colorcorrection",
	"mat_disable_bloom",
	"r_dynamic",
	"cl_detaildist",
	"r_decals",
	"r_shadowmaxrendered",
	"mat_motion_blur_enabled",
	"cl_rpm_fps",
};

static const char *s_pszFxFwdPlusLabels[FXP_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_SunShafts",
	"Dynamic light shafts",
	"#HL2RPM_Gfx_AtmoFog",
	"#HL2RPM_Gfx_Rain",
	"#HL2RPM_Gfx_Wetness",
	"#HL2RPM_Gfx_Fwd_ColorCorrection",
	"#HL2RPM_Gfx_Bloom",
	"#HL2RPM_Gfx_Fwd_DynamicLight",
	"#HL2RPM_Gfx_Fwd_DetailProps",
	"#HL2RPM_Gfx_Fwd_Decals",
	"#HL2RPM_Gfx_Fwd_MaxShadows",
	"#HL2RPM_Gfx_MotionBlur",
	"#HL2RPM_Gfx_FPS",
};

static const char *s_pszFxFwdPlusDescs[FXP_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Desc_SunShafts",
	"Quarter-res volumetric light shafts for dynamic spotlights and point lamps",
	"#HL2RPM_Gfx_Desc_AtmoFog",
	"#HL2RPM_Gfx_Desc_Rain",
	"#HL2RPM_Gfx_Desc_Wetness",
	"#HL2RPM_Gfx_Desc_Fwd_ColorCorrection",
	"#HL2RPM_Gfx_Desc_Fwd_Bloom",
	"#HL2RPM_Gfx_Desc_Fwd_DynamicLight",
	"#HL2RPM_Gfx_Desc_Fwd_DetailProps",
	"#HL2RPM_Gfx_Desc_Fwd_Decals",
	"#HL2RPM_Gfx_Desc_Fwd_MaxShadows",
	"#HL2RPM_Gfx_Desc_MotionBlur",
	"#HL2RPM_Gfx_Desc_FPS",
};

static const GfxChoiceList_t s_FxFwdPlusChoices[FXP_SETTING_COUNT] =
{
	CHOICES( s_EffectChoices ),
	CHOICES( s_EffectChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_RainChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_InvertedOnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_DetailDistChoices ),
	CHOICES( s_DecalChoices ),
	CHOICES( s_MaxShadowChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
};

static const float s_flFxFwdPlusPresets[GFX_PRESET_COUNT][FXP_PRESET_SETTINGS] =
{
	//	sunV lgtV fog rain  wet cc noblm dyn detail decals maxshad
	{	0,   0,   0,  0.5f, 0,  0, 1,    0,  0,     200,   16  },	// very low
	{	1,   0,   1,  0.5f, 1,  0, 1,    1,  600,   200,   16  },	// low
	{	1,   1,   1,  1.0f, 1,  1, 0,    1,  1200,  512,   32  },	// medium
	{	2,   2,   1,  1.0f, 1,  1, 0,    1,  1200,  2048,  32  },	// high
	{	3,   3,   1,  1.5f, 1,  1, 0,    1,  4096,  2048,  64  },	// ultra
};

static const GfxPageDesc_t s_EffectsForwardPlusPage =
{
	"HL2RPMEffectsPage", "#HL2RPM_Options_Effects", "#HL2RPM_Fx_Preset",
	FXP_SETTING_COUNT, 0, FXP_PRESET_SETTINGS, s_pszFxFwdPlusConVars, s_pszFxFwdPlusLabels, s_pszFxFwdPlusDescs, s_FxFwdPlusChoices, &s_flFxFwdPlusPresets[0][0],
	0, "#HL2RPM_Fx_FwdPlus_Hint",
};

// ---------------------------------------------------------------------------
// Page "Effects" (Deferred): atmosphere, reflections, post-processing and FPS
// ---------------------------------------------------------------------------
enum FxDefSetting_e
{
	FXD_SKY = 0,             // r_deferred_sky_style 0..2
	FXD_CLOUDS,			// r_weather_clouds 0..3
	FXD_SHAFTS,				// r_weather_sunshafts 0..3
	FXD_ATMO_FOG,			// r_weather_fog 0/1
	FXD_RAIN,				// off, scaled PCF, unscaled PCF, GPU fallback
	FXD_WETNESS,			// r_weather_wetness 0/1
	FXD_PUDDLES,
	FXD_SSR,				// __hl2rpm_ssr (r_deferred_reflections + r_weather_ssr + r_deferred_glass_ssr)
	FXD_PUDDLE_PLANAR,		// r_weather_puddle_planar 0/1
	FXD_CONTACT,			// r_deferred_contact_shadows 0/1
	FXD_SOFTPARTICLES,		// r_deferred_soft_particles 0/1
	FXD_POST,				// r_hl2rpm_post 0/1
	FXD_TONEMAP,			// r_hl2rpm_tonemap 0 Legacy / 1 AgX / 2 ACES / 3 PBR Neutral / 4 Meridian
	FXD_EXPOSURE,			// r_hl2rpm_exposure 0/1
	FXD_BLOOM,				// r_hl2rpm_bloom 0/1
	FXD_GRADE,				// r_hl2rpm_grade 0/1
	FXD_LENS,				// r_hl2rpm_lens 0/1
	FXD_DOF,				// r_hl2rpm_dof 0/1/2
	FXD_SHARPEN,			// r_hl2rpm_sharpen 0..0.65
	// Non-preset settings below
	FXD_MOTIONBLUR,			// mat_motion_blur_enabled 0/1
	FXD_FPS,				// FPS and material inspector

	FXD_SETTING_COUNT
};
#define FXD_PRESET_SETTINGS FXD_MOTIONBLUR
COMPILE_TIME_ASSERT( FXD_SETTING_COUNT <= GFX_MAX_SETTINGS );

static const char *s_pszFxDefConVars[FXD_SETTING_COUNT] =
{
	"r_deferred_sky_style",
	"r_weather_clouds",
	"r_weather_sunshafts",
	"r_weather_fog",
	"__hl2rpm_rain",
	"r_weather_wetness",
	"r_weather_puddles",
	"__hl2rpm_ssr",
	"r_weather_puddle_planar",
	"r_deferred_contact_shadows",
	"r_deferred_soft_particles",
	"r_hl2rpm_post",
	"r_hl2rpm_tonemap",
	"r_hl2rpm_exposure",
	"r_hl2rpm_bloom",
	"r_hl2rpm_grade",
	"r_hl2rpm_lens",
	"r_hl2rpm_dof",
	"r_hl2rpm_sharpen",
	"mat_motion_blur_enabled",
	"__hl2rpm_monitor",
};

static const char *s_pszFxDefLabels[FXD_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_SkyStyle",
	"#HL2RPM_Gfx_Clouds",
	"#HL2RPM_Gfx_SunShafts",
	"#HL2RPM_Gfx_AtmoFog",
	"#HL2RPM_Gfx_Rain",
	"#HL2RPM_Gfx_Wetness",
	"#HL2RPM_Gfx_Puddles",
	"#HL2RPM_Gfx_SSR",
	"#HL2RPM_Gfx_PuddlePlanar",
	"#HL2RPM_Gfx_Contact",
	"#HL2RPM_Gfx_SoftParticles",
	"#HL2RPM_Gfx_Post",
	"#HL2RPM_Gfx_Tonemap",
	"#HL2RPM_Gfx_Exposure",
	"#HL2RPM_Gfx_Bloom",
	"#HL2RPM_Gfx_Grade",
	"#HL2RPM_Gfx_Lens",
	"#HL2RPM_Gfx_DoF",
	"#HL2RPM_Gfx_Sharpen",
	"#HL2RPM_Gfx_MotionBlur",
	"#HL2RPM_Gfx_Monitor",
};

static const char *s_pszFxDefDescs[FXD_SETTING_COUNT] =
{
	"#HL2RPM_Gfx_Desc_SkyStyle",
	"#HL2RPM_Gfx_Desc_Clouds",
	"#HL2RPM_Gfx_Desc_SunShafts",
	"#HL2RPM_Gfx_Desc_AtmoFog",
	"#HL2RPM_Gfx_Desc_RainDeferred",
	"#HL2RPM_Gfx_Desc_Wetness",
	"#HL2RPM_Gfx_Desc_Puddles",
	"#HL2RPM_Gfx_Desc_SSR",
	"#HL2RPM_Gfx_Desc_PuddlePlanar",
	"#HL2RPM_Gfx_Desc_Contact",
	"#HL2RPM_Gfx_Desc_SoftParticles",
	"#HL2RPM_Gfx_Desc_Post",
	"#HL2RPM_Gfx_Desc_Tonemap",
	"#HL2RPM_Gfx_Desc_Exposure",
	"#HL2RPM_Gfx_Desc_Bloom",
	"#HL2RPM_Gfx_Desc_Grade",
	"#HL2RPM_Gfx_Desc_Lens",
	"#HL2RPM_Gfx_Desc_DoF",
	"#HL2RPM_Gfx_Desc_Sharpen",
	"#HL2RPM_Gfx_Desc_MotionBlur",
	"#HL2RPM_Gfx_Desc_Monitor",
};

static const GfxChoiceList_t s_FxDefChoices[FXD_SETTING_COUNT] =
{
	CHOICES( s_DeferredSkyChoices ),
	CHOICES( s_EffectChoices ),
	CHOICES( s_EffectChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_DeferredRainChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_SSRChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_TonemapChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_DoFChoices ),
	CHOICES( s_SharpenChoices ),
	CHOICES( s_OnOffChoices ),
	CHOICES( s_MonitorChoices ),
};

static const float s_flFxDefPresets[GFX_PRESET_COUNT + 1][FXD_PRESET_SETTINGS] =
{
	// sky cld shf fog rain wet puddles ssr planar contact soft post tm exp bloom grade lens dof sharp
	{ 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0     },
	{ 0, 1, 1, 1, 0.5f, 1, 1, 0, 0, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0.2f  },
	{ 0, 2, 1, 1, 1.0f, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1, 0.4f  },
	{ 0, 2, 2, 1, 1.0f, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0.4f  },
	{ 0, 3, 3, 1, 1.5f, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0.65f },
	{ 0, 2, 1, 1, 1.0f, 1, 1, 0, 0, 0, 1, 1, 4, 1, 1, 1, 0, 1, 0.4f  }, // GTX 960M
};

static const GfxPageDesc_t s_EffectsDeferredPage =
{
	"HL2RPMEffectsPage", "#HL2RPM_Options_Effects", "#HL2RPM_Fx_Preset",
	FXD_SETTING_COUNT, 0, FXD_PRESET_SETTINGS, s_pszFxDefConVars, s_pszFxDefLabels, s_pszFxDefDescs, s_FxDefChoices, &s_flFxDefPresets[0][0],
	0, "#HL2RPM_Fx_Hint",
};

// ---------------------------------------------------------------------------
// Sound and interface page (no presets): the language, the music of the mod, subtitles, the heart
// and breath of a wounded man, the HUD helpers, the pause of the character windows, FOV
// ---------------------------------------------------------------------------
static const GfxChoice_t s_VolumeChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "25 %", 0.25f }, { "50 %", 0.5f }, { "75 %", 0.75f }, { "100 %", 1.0f },
};
static const GfxChoice_t s_SwayChoices[] =
{
	{ "#HL2RPM_Gfx_Off", 0 }, { "#HL2RPM_Snd_Weak", 1 }, { "#HL2RPM_Snd_Strong", 2 },
};
static const GfxChoice_t s_LanguageChoices[] =
{
	{ "#HL2RPM_Lang_Auto", 0 }, { "#HL2RPM_Lang_Russian", 1 }, { "English", 2 },
};
static const GfxChoice_t s_FOVChoices[] =
{
	{ "75\xC2\xB0", 75.0f }, { "80\xC2\xB0", 80.0f }, { "85\xC2\xB0", 85.0f }, { "90\xC2\xB0", 90.0f },
};

static const char *s_pszSndConVars[] =
{
	"cl_rpm_language", "snd_rpm_music", "cl_rpm_subtitles", "cl_vitals_breath_volume", "cl_vitals_heartbeat_volume",
	"cl_vitals_screen", "cl_vitals_sway", "cl_rpm_prompt", "cl_rpm_markers", "cl_rpm_char_pause", "cl_rpm_menu",
	"fov_desired",
};
static const char *s_pszSndLabels[] =
{
	"#HL2RPM_Snd_Language", "#HL2RPM_Snd_Music", "#HL2RPM_Snd_Subtitles", "#HL2RPM_Snd_Breath", "#HL2RPM_Snd_Heart",
	"#HL2RPM_Snd_HurtScreen", "#HL2RPM_Snd_HurtSway", "#HL2RPM_Snd_Prompt", "#HL2RPM_Snd_Markers",
	"#HL2RPM_Snd_CharPause", "#HL2RPM_Snd_NewWindows",
	"#HL2RPM_Snd_FOV",
};
static const GfxChoiceList_t s_SndChoices[] =
{
	CHOICES( s_LanguageChoices ), CHOICES( s_VolumeChoices ), CHOICES( s_OnOffChoices ), CHOICES( s_VolumeChoices ),
	CHOICES( s_VolumeChoices ), CHOICES( s_OnOffChoices ), CHOICES( s_SwayChoices ), CHOICES( s_OnOffChoices ),
	CHOICES( s_OnOffChoices ), CHOICES( s_OnOffChoices ), CHOICES( s_OnOffChoices ),
	CHOICES( s_FOVChoices ),
};
COMPILE_TIME_ASSERT( ARRAYSIZE( s_pszSndConVars ) == ARRAYSIZE( s_pszSndLabels ) && ARRAYSIZE( s_pszSndConVars ) == ARRAYSIZE( s_SndChoices ) );

static const GfxPageDesc_t s_SoundPage =
{
	"HL2RPMSoundPage", "#HL2RPM_Options_Sound", NULL,
	ARRAYSIZE( s_pszSndConVars ), 0, 0, s_pszSndConVars, s_pszSndLabels, NULL, s_SndChoices, NULL,
	0, "#HL2RPM_Snd_Hint",
};

// ---------------------------------------------------------------------------
// Controls of the page.
//
// Any key typed while the Options dialog has the focus goes to GameUI's
// Frame::OnKeyTyped -> FocusNavGroup::FindPanelByHotkey -> PropertySheet::HasHotkey,
// which runs  _activePage->GetChild( i )->HasHotkey( key )  without a NULL check.
// Panel::GetChild is ipanel()->GetPanel( child, <module of the caller> ): for panels
// created by client.dll it returned NULL inside GameUI, so pressing ESC (or any other
// key) with one of our pages active crashed in GameUI.dll (NULL read at GameUI+0x10a6ff).
// The direct children of the page therefore answer GameUI's module name: GameUI gets
// the panel and calls its virtual HasHotkey, which is all it does with it.
// (During construction the base class' GetModuleName is still in effect, so the page
// registers the child as its own as usual.)
// ---------------------------------------------------------------------------
static const char s_szGameUIModule[] = "GameUI";	// what GameUI's panels answer (IPanel::GetPanel compares it)

template< class T >
class CGameUIVisible : public T
{
public:
	template< class A1, class A2, class A3 >
	CGameUIVisible( A1 a1, A2 a2, A3 a3 ) : T( a1, a2, a3 ) {}
	template< class A1, class A2, class A3, class A4 >
	CGameUIVisible( A1 a1, A2 a2, A3 a3, A4 a4 ) : T( a1, a2, a3, a4 ) {}

	virtual const char *GetModuleName() { return s_szGameUIModule; }
};

typedef CGameUIVisible< Label > CGfxLabel;
typedef CGameUIVisible< ComboBox > CGfxComboBox;

class CGfxStyledLabel : public CGfxLabel
{
public:
	CGfxStyledLabel( Panel *pParent, const char *pszName, const char *pszText, const char *pszFont, Color col )
		: CGfxLabel( pParent, pszName, pszText ), m_pszFont( pszFont ), m_Color( col ) {}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		CGfxLabel::ApplySchemeSettings( pScheme );
		if ( m_pszFont )
		{
			HFont hFont = pScheme->GetFont( m_pszFont, false );
			if ( hFont != INVALID_FONT )
				SetFont( hFont );
		}
		SetFgColor( m_Color );
	}

private:
	const char *m_pszFont;
	Color m_Color;
};

static bool IsEngineVideoConVar( const char *pszName )
{
	return !Q_stricmp( pszName, "mat_picmip" )
		|| !Q_stricmp( pszName, "r_rootlod" )
		|| !Q_stricmp( pszName, "mat_forceaniso" )
		|| !Q_stricmp( pszName, "mat_vsync" )
		|| !Q_stricmp( pszName, "mat_queue_mode" )
		|| !Q_stricmp( pszName, "mat_motion_blur_enabled" )
		|| !Q_stricmp( pszName, "mat_antialias" )
		|| !Q_stricmp( pszName, "mat_hdr_level" )
		|| !Q_stricmp( pszName, "mat_reducefillrate" )
		|| !Q_stricmp( pszName, "r_shadowrendertotexture" )
		|| !Q_stricmp( pszName, "r_waterforceexpensive" )
		|| !Q_stricmp( pszName, "r_waterforcereflectentities" )
		|| !Q_stricmp( pszName, "mat_colorcorrection" );
}

static float ReadFilteringValue()
{
	ConVarRef aniso( "mat_forceaniso" );
	if ( aniso.IsValid() && aniso.GetInt() >= 2 )
		return (float)aniso.GetInt();
	ConVarRef tri( "mat_trilinear" );
	return ( tri.IsValid() && tri.GetBool() ) ? 1.0f : 0.0f;
}

static float ReadWaterDetailValue()
{
	ConVarRef expWater( "r_waterforceexpensive" );
	if ( !expWater.IsValid() || !expWater.GetBool() )
		return 0.0f;
	ConVarRef reflEnts( "r_waterforcereflectentities" );
	return ( reflEnts.IsValid() && reflEnts.GetBool() ) ? 2.0f : 1.0f;
}

static float ReadLocalProbeValue()
{
	ConVarRef local( "r_deferred_ibl_local_cubemap" );
	ConVarRef mode( "r_deferred_pcc" );
	if ( !local.IsValid() || !local.GetBool() || !mode.IsValid() )
		return 0.0f;
	return 1.0f + clamp( mode.GetInt(), 0, 2 );
}

static float ReadEnvProbeValue()
{
	ConVarRef probe( "r_deferred_env_probe" );
	if ( !probe.IsValid() || !probe.GetBool() )
		return 0.0f;
	ConVarRef faces( "r_deferred_env_probe_faces_per_frame" );
	ConVarRef intMove( "r_deferred_env_probe_interval_move" );
	ConVarRef intSteady( "r_deferred_env_probe_interval_steady" );
	const int nFaces = faces.IsValid() ? faces.GetInt() : 6;
	const int nMove = intMove.IsValid() ? intMove.GetInt() : 1;
	const int nSteady = intSteady.IsValid() ? intSteady.GetInt() : 1;
	return ( nFaces >= 6 && nMove <= 1 && nSteady <= 1 ) ? 2.0f : 1.0f;
}

static float ReadDeferredSSRValue()
{
	ConVarRef refl( "r_deferred_reflections" );
	if ( refl.IsValid() && !refl.GetBool() )
		return 0.0f;
	ConVarRef ssr( "r_weather_ssr" );
	if ( !ssr.IsValid() || ssr.GetInt() <= 0 )
		return 0.0f;
	return ( ssr.GetInt() >= 2 ) ? 2.0f : 1.0f;
}

static RendererMode_e ReadActiveRendererMode()
{
	if ( GetDeferredManager() && GetDeferredManager()->IsDeferredRenderingEnabled() )
		return REND_DEFERRED;
	return ForwardPlus_IsEnabled() ? REND_FORWARDPLUS : REND_FORWARD;
}

static RendererMode_e ReadConfiguredRendererMode()
{
	ConVarRef rDef( "r_deferred" );
	if ( rDef.IsValid() && rDef.GetBool() )
		return REND_DEFERRED;
	return r_forwardplus.GetBool() ? REND_FORWARDPLUS : REND_FORWARD;
}

// ---------------------------------------------------------------------------
// The page
// ---------------------------------------------------------------------------
class CHL2RPMGraphicsPage : public PropertyPage
{
	DECLARE_CLASS_SIMPLE( CHL2RPMGraphicsPage, PropertyPage );

public:
	CHL2RPMGraphicsPage( Panel *pParent, const GfxPageDesc_t &forwardDesc, const GfxPageDesc_t *pForwardPlusDesc = NULL, const GfxPageDesc_t *pDeferredDesc = NULL );

	void SetLinkedPage( CHL2RPMGraphicsPage *pLinked )
	{
		m_hLinkedPage = pLinked;
		RefreshPresetLabels();
	}
	void SwitchRendererMode( RendererMode_e eMode, bool bPreserveRendererChoice );
	RendererMode_e GetRendererMode() const { return m_eRendererMode; }

	virtual void OnResetData();
	virtual void OnApplyChanges();
	virtual void PerformLayout();

	// nothing here has a hotkey; the base class walks the children through GetChild,
	// which no longer returns them to client.dll (see CGameUIVisible)
	virtual Panel *HasHotkey( wchar_t key ) { return NULL; }

	// GameUI's options sheet fades pages in: it sets the new page's alpha to 0 and
	// animates it with GameUI's AnimationController, which can't resolve panels of
	// another module (client.dll) -> our page stayed fully transparent ("empty"
	// Graphics tab) whenever the tab was clicked instead of opened by our code.
	virtual void OnPageShow();
	virtual void OnThink();

	MESSAGE_FUNC_PTR( OnTextChanged, "TextChanged", panel );

private:
	bool IsMultiMode() const { return m_pDescs[REND_FORWARDPLUS] != NULL || m_pDescs[REND_DEFERRED] != NULL; }
	bool HasRendererSetting() const { return IsMultiMode() && m_pDesc->nSettings > 0 && !Q_stricmp( m_pDesc->ppszConVars[0], "__hl2rpm_renderer_mode" ); }
	int FindChoice( int iSetting, float flValue ) const;
	float GetPreset( int iPreset, int iSetting ) const { return m_pDesc->pflPresets[ iPreset * m_pDesc->nPresetSettings + ( iSetting - m_pDesc->iPresetStart ) ]; }
	void PopulateRows();
	void LoadFromConVars();
	void SelectPreset( int iPreset );
	void UpdateDependencies();
	int PresetCount() const
	{
		return GFX_PRESET_COUNT + ( m_pDesc == &s_GraphicsDeferredPage || m_pDesc == &s_EffectsDeferredPage ? 1 : 0 );
	}
	int DetectPreset() const;
	void RefreshPresetLabels();
	float GetChoiceValue( int iSetting ) const;
	bool HasRestartChange() const;
	void SetDirty();

	const GfxPageDesc_t *m_pDescs[REND_MODE_COUNT];
	const GfxPageDesc_t *m_pDesc;
	int m_nAllocatedSettings;
	RendererMode_e m_eRendererMode;
	RendererMode_e m_eRunningRendererMode;
	DHANDLE< CHL2RPMGraphicsPage > m_hLinkedPage;

	ComboBox *m_pPreset;
	Label *m_pPresetLabel;
	ComboBox *m_pCombos[GFX_MAX_SETTINGS];
	Label *m_pLabels[GFX_MAX_SETTINGS];
	Label *m_pDescLabels[GFX_MAX_SETTINGS];
	Label *m_pGPULabel;
	Label *m_pNoteLabel;
	Label *m_pHintLabel;

	bool m_bLoading;
	double m_flNextMapStatus;
	float m_flLoadedValues[GFX_MAX_SETTINGS];
	// Keep the actual configuration separate from the nearest combo row.
	// E.g. changing the FPS display must not round manual rain density.
	float m_flPresetValues[GFX_MAX_SETTINGS];
	unsigned int m_nEdited;
	bool m_bLaptopProfilePending;
};

CHL2RPMGraphicsPage::CHL2RPMGraphicsPage( Panel *pParent, const GfxPageDesc_t &forwardDesc, const GfxPageDesc_t *pForwardPlusDesc, const GfxPageDesc_t *pDeferredDesc )
	: BaseClass( pParent, forwardDesc.pszPanelName ),
	  m_pDesc( &forwardDesc )
{
	m_flNextMapStatus = 0.0;
	m_bLoading = true;
	m_pDescs[REND_FORWARD] = &forwardDesc;
	m_pDescs[REND_FORWARDPLUS] = pForwardPlusDesc;
	m_pDescs[REND_DEFERRED] = pDeferredDesc;

	m_eRunningRendererMode = ReadActiveRendererMode();
	m_eRendererMode = IsMultiMode() ? ReadConfiguredRendererMode() : REND_FORWARD;
	if ( m_pDescs[m_eRendererMode] )
		m_pDesc = m_pDescs[m_eRendererMode];

	m_nAllocatedSettings = 0;
	bool bAnyDescs = false;
	for ( int m = 0; m < REND_MODE_COUNT; ++m )
	{
		if ( m_pDescs[m] )
		{
			m_nAllocatedSettings = Max( m_nAllocatedSettings, m_pDescs[m]->nSettings );
			if ( m_pDescs[m]->ppszDescs != NULL )
				bAnyDescs = true;
		}
	}
	Assert( m_nAllocatedSettings <= GFX_MAX_SETTINGS );

	Q_memset( m_flLoadedValues, 0, sizeof( m_flLoadedValues ) );
	Q_memset( m_flPresetValues, 0, sizeof( m_flPresetValues ) );
	m_nEdited = 0;
	m_bLaptopProfilePending = false;
	Q_memset( m_pCombos, 0, sizeof( m_pCombos ) );
	Q_memset( m_pLabels, 0, sizeof( m_pLabels ) );
	Q_memset( m_pDescLabels, 0, sizeof( m_pDescLabels ) );

	m_pPresetLabel = new CGfxLabel( this, "PresetLabel", m_pDesc->pszPresetLabel ? m_pDesc->pszPresetLabel : "" );
	m_pPreset = new CGfxComboBox( this, "PresetCombo", GFX_PRESET_COUNT + 2, false );
	m_pPreset->AddActionSignalTarget( this );

	for ( int s = 0; s < m_nAllocatedSettings; s++ )
	{
		m_pLabels[s] = new CGfxLabel( this, VarArgs( "Label%d", s ), "" );
		m_pCombos[s] = new CGfxComboBox( this, VarArgs( "Combo%d", s ), 6, false );
		m_pCombos[s]->AddActionSignalTarget( this );
		if ( bAnyDescs )
			m_pDescLabels[s] = new CGfxStyledLabel( this, VarArgs( "Desc%d", s ), "", "DefaultSmall", Color( 175, 175, 175, 255 ) );
	}

	// which graphics card renders the game (laptops with two GPUs often start on the slow one)
	char szGPU[256] = "?";
	const int iAdapter = materials->GetCurrentAdapter();
	if ( iAdapter >= 0 && iAdapter < materials->GetDisplayAdapterCount() )
	{
		MaterialAdapterInfo_t info;
		materials->GetDisplayAdapterInfo( iAdapter, info );
		Q_strncpy( szGPU, info.m_pDriverName, sizeof( szGPU ) );
	}
	wchar_t wszGPU[256];
	g_pVGuiLocalize->ConvertANSIToUnicode( szGPU, wszGPU, sizeof( wszGPU ) );
	wchar_t wszText[512];
	const wchar_t *pwszPrefix = g_pVGuiLocalize->Find( "#HL2RPM_Gfx_GPU" );
	V_snwprintf( wszText, ARRAYSIZE( wszText ), L"%ls %ls", pwszPrefix ? pwszPrefix : L"GPU:", wszGPU );
	m_pGPULabel = new CGfxStyledLabel( this, "GPULabel", "", "DefaultSmall", Color( 180, 180, 180, 255 ) );
	m_pGPULabel->SetText( wszText );

	m_pNoteLabel = new CGfxStyledLabel( this, "NoteLabel", "#HL2RPM_Gfx_RestartNote", "DefaultSmall", Color( 255, 195, 90, 255 ) );
	m_pNoteLabel->SetVisible( false );
	m_pHintLabel = new CGfxStyledLabel( this, "HintLabel", m_pDesc->pszHint, "DefaultSmall", Color( 195, 195, 175, 255 ) );
	if ( !m_pDesc->pflPresets )
	{
		m_pPresetLabel->SetVisible( false );
		m_pPreset->SetVisible( false );
		m_pGPULabel->SetVisible( false );
	}

	PopulateRows();
	LoadFromConVars();
	m_bLoading = false;
}

static bool IsRussianOptionsUI()
{
	if ( !g_pVGuiLocalize )
		return false;
	const wchar_t *pwszTitle = g_pVGuiLocalize->Find( "#HL2RPM_Options_Graphics" );
	return pwszTitle != NULL && pwszTitle[0] >= 0x0400 && pwszTitle[0] <= 0x04FF;
}

static const wchar_t *LookupRussianOptionsText( const char *pszText )
{
	if ( !pszText || !pszText[0] || pszText[0] == '#' || !IsRussianOptionsUI() )
		return NULL;

	if ( !Q_strcmp( pszText, "Sun shadow style" ) )
		return L"\u0421\u0442\u0438\u043B\u044C \u0442\u0435\u043D\u0435\u0439 \u0441\u043E\u043B\u043D\u0446\u0430";
	if ( !Q_strcmp( pszText, "Crisp 4-CSM" ) )
		return L"\u0427\u0451\u0442\u043A\u0438\u0435 4-CSM";
	if ( !Q_strcmp( pszText, "Soft (HL2 Style)" ) )
		return L"\u041C\u044F\u0433\u043A\u0438\u0435 (\u043A\u0430\u043A \u0432 HL2)";
	if ( !Q_strcmp( pszText, "Crisp 4-CSM sun shadows or soft HL2-style dynamic penumbra" ) )
		return L"\u0427\u0451\u0442\u043A\u0438\u0435 \u043A\u0430\u0441\u043A\u0430\u0434\u043D\u044B\u0435 \u0442\u0435\u043D\u0438 \u0438\u043B\u0438 \u043C\u044F\u0433\u043A\u0438\u0435 \u043F\u043E\u043B\u0443\u0442\u0435\u043D\u0438 \u0432 \u0441\u0442\u0438\u043B\u0435 HL2";
	if ( !Q_strcmp( pszText, "Shading mode" ) )
		return L"\u0420\u0435\u0436\u0438\u043C \u0448\u0435\u0439\u0434\u0438\u043D\u0433\u0430";
	if ( !Q_strcmp( pszText, "Original Valve (No Phong/PBR)" ) )
		return L"\u041E\u0440\u0438\u0433\u0438\u043D\u0430\u043B Valve (\u0431\u0435\u0437 Phong/PBR)";
	if ( !Q_strcmp( pszText, "Original Valve look, additive Source Phong, or Forward+ PBR (live switch)" ) )
		return L"\u041E\u0440\u0438\u0433\u0438\u043D\u0430\u043B Valve, Source Phong \u0438\u043B\u0438 Forward+ PBR (\u043F\u0435\u0440\u0435\u043A\u043B\u044E\u0447\u0435\u043D\u0438\u0435 \u043D\u0430 \u043B\u0435\u0442\u0443)";
	if ( !Q_strcmp( pszText, "PBR delit textures" ) )
		return L"Delit-\u0442\u0435\u043A\u0441\u0442\u0443\u0440\u044B PBR";
	if ( !Q_strcmp( pszText, "Use delit albedo textures (*_delit.vtf) in Forward+ PBR mode" ) )
		return L"\u0418\u0441\u043F\u043E\u043B\u044C\u0437\u043E\u0432\u0430\u0442\u044C delit-\u0442\u0435\u043A\u0441\u0442\u0443\u0440\u044B (*_delit.vtf) \u0432 \u0440\u0435\u0436\u0438\u043C\u0435 Forward+ PBR";
	if ( !Q_strcmp( pszText, "Static shadow cascade" ) )
		return L"\u0421\u0442\u0430\u0442\u0438\u0447\u0435\u0441\u043A\u0438\u0439 \u043A\u0430\u0441\u043A\u0430\u0434 \u0442\u0435\u043D\u0435\u0439";
	if ( !Q_strcmp( pszText, "Caches distant sun shadow cascade on static geometry for higher FPS" ) )
		return L"\u041A\u044D\u0448\u0438\u0440\u0443\u0435\u0442 \u0434\u0430\u043B\u044C\u043D\u0438\u0439 \u043A\u0430\u0441\u043A\u0430\u0434 \u0442\u0435\u043D\u0435\u0439 \u043D\u0430 \u0441\u0442\u0430\u0442\u0438\u0447\u043D\u043E\u0439 \u0433\u0435\u043E\u043C\u0435\u0442\u0440\u0438\u0438 \u0434\u043B\u044F \u0440\u043E\u0441\u0442\u0430 FPS";
	if ( !Q_strcmp( pszText, "Per-time-of-day baked 3D indirect bounce lighting (.fpgi)" ) )
		return L"\u0417\u0430\u043F\u0435\u0447\u0451\u043D\u043D\u043E\u0435 \u043D\u0435\u043F\u0440\u044F\u043C\u043E\u0435 \u043E\u0441\u0432\u0435\u0449\u0435\u043D\u0438\u0435 GI \u043F\u043E \u0432\u0440\u0435\u043C\u0435\u043D\u0438 \u0441\u0443\u0442\u043E\u043A (.fpgi)";
	if ( !Q_strcmp( pszText, "Dynamic lamp shadow atlas quality and active shadowed light count" ) )
		return L"\u041A\u0430\u0447\u0435\u0441\u0442\u0432\u043E \u0430\u0442\u043B\u0430\u0441\u0430 \u0442\u0435\u043D\u0435\u0439 \u0438 \u0447\u0438\u0441\u043B\u043E \u0430\u043A\u0442\u0438\u0432\u043D\u044B\u0445 \u0434\u0438\u043D\u0430\u043C\u0438\u0447\u0435\u0441\u043A\u0438\u0445 \u043B\u0430\u043C\u043F \u0441 \u0442\u0435\u043D\u044F\u043C\u0438";
	if ( !Q_strcmp( pszText, "Dynamic light shafts" ) )
		return L"\u041E\u0431\u044A\u0451\u043C\u043D\u044B\u0439 \u0441\u0432\u0435\u0442 \u043B\u0430\u043C\u043F";
	if ( !Q_strcmp( pszText, "Quarter-res volumetric light shafts for dynamic spotlights and point lamps" ) )
		return L"\u041E\u0431\u044A\u0451\u043C\u043D\u044B\u0435 \u043B\u0443\u0447\u0438 \u043E\u0442 \u0434\u0438\u043D\u0430\u043C\u0438\u0447\u0435\u0441\u043A\u0438\u0445 \u043F\u0440\u043E\u0436\u0435\u043A\u0442\u043E\u0440\u043E\u0432 \u0438 \u0442\u043E\u0447\u0435\u0447\u043D\u044B\u0445 \u043B\u0430\u043C\u043F";

	return NULL;
}

void CHL2RPMGraphicsPage::PopulateRows()
{
	m_pPreset->RemoveAll();
	for ( int i = 0; i <= PresetCount(); ++i )
	{
		const bool custom = i == PresetCount();
		const char *label = custom ? "#HL2RPM_Gfx_Q_Custom" :
			i == GFX_PRESET_960M ? "#HL2RPM_Gfx_Q_960M" : s_pszPresetLabels[i];
		KeyValues *kv = new KeyValues( "preset", "index", custom ? GFX_PRESET_CUSTOM : i );
		m_pPreset->AddItem( label, kv );
		kv->deleteThis();
	}

	for ( int s = 0; s < m_nAllocatedSettings; s++ )
	{
		if ( s < m_pDesc->nSettings )
		{
			if ( const wchar_t *pwszLabel = LookupRussianOptionsText( m_pDesc->ppszLabels[s] ) )
				m_pLabels[s]->SetText( pwszLabel );
			else
				m_pLabels[s]->SetText( m_pDesc->ppszLabels[s] );
			m_pLabels[s]->SetVisible( true );

			const GfxChoiceList_t &list = m_pDesc->pChoices[s];
			m_pCombos[s]->RemoveAll();
			m_pCombos[s]->SetNumberOfEditLines( list.nChoices );
			for ( int c = 0; c < list.nChoices; c++ )
			{
				KeyValues *pChoiceKV = new KeyValues( "choice", "index", c );
				if ( const wchar_t *pwszChoice = LookupRussianOptionsText( list.pChoices[c].pszLabel ) )
					m_pCombos[s]->AddItem( pwszChoice, pChoiceKV );
				else
					m_pCombos[s]->AddItem( list.pChoices[c].pszLabel, pChoiceKV );
				pChoiceKV->deleteThis();
			}
			m_pCombos[s]->SetVisible( true );

			if ( m_pDescLabels[s] )
			{
				if ( m_pDesc->ppszDescs && m_pDesc->ppszDescs[s] )
				{
					if ( const wchar_t *pwszDesc = LookupRussianOptionsText( m_pDesc->ppszDescs[s] ) )
						m_pDescLabels[s]->SetText( pwszDesc );
					else
						m_pDescLabels[s]->SetText( m_pDesc->ppszDescs[s] );
					m_pDescLabels[s]->SetVisible( true );
				}
				else
				{
					m_pDescLabels[s]->SetText( "" );
					m_pDescLabels[s]->SetVisible( false );
				}
			}
		}
		else
		{
			m_pLabels[s]->SetVisible( false );
			m_pCombos[s]->SetVisible( false );
			if ( m_pDescLabels[s] )
				m_pDescLabels[s]->SetVisible( false );
		}
	}

	if ( m_pHintLabel && m_pDesc->pszHint )
		m_pHintLabel->SetText( m_pDesc->pszHint );
}

void CHL2RPMGraphicsPage::SwitchRendererMode( RendererMode_e eMode, bool bPreserveRendererChoice )
{
	if ( !IsMultiMode() || eMode < 0 || eMode >= REND_MODE_COUNT || !m_pDescs[eMode] )
		return;

	m_bLoading = true;
	m_eRendererMode = eMode;
	m_pDesc = m_pDescs[eMode];

	PopulateRows();
	LoadFromConVars();

	if ( bPreserveRendererChoice && HasRendererSetting() )
	{
		m_bLoading = true;
		m_pCombos[0]->SilentActivateItemByRow( FindChoice( 0, (float)eMode ) );
		m_bLoading = false;
	}

	m_pNoteLabel->SetVisible( HasRestartChange() );
	InvalidateLayout( true );
}

int CHL2RPMGraphicsPage::FindChoice( int iSetting, float flValue ) const
{
	const GfxChoiceList_t &list = m_pDesc->pChoices[iSetting];
	int iBest = 0;
	float flBest = FLT_MAX;
	for ( int i = 0; i < list.nChoices; i++ )
	{
		const float d = fabsf( list.pChoices[i].flValue - flValue );
		if ( d < flBest )
		{
			flBest = d;
			iBest = i;
		}
	}
	return iBest;
}

void CHL2RPMGraphicsPage::PerformLayout()
{
	BaseClass::PerformLayout();

	const bool bHasDescs = ( m_pDesc->ppszDescs != NULL );
	const int x0 = 16;
	const int iLabelWide = bHasDescs ? 235 : 260;
	const int iComboWide = bHasDescs ? 225 : Min( 225, GetWide() - x0 * 2 - iLabelWide );
	const int x1 = x0 + iLabelWide;
	const int x2 = x1 + iComboWide + 12;
	const int iDescWide = Max( 100, GetWide() - x2 - 12 );

	const int iHeader = m_pDesc->pflPresets ? 28 : 0;
	const int iFooter = ( m_pDesc->pflPresets ? 40 : 22 ) + 6;
	const int iRow = clamp( ( GetTall() - 8 - iHeader - iFooter ) / Max( 1, m_pDesc->nSettings ), 17, 30 );
	const int iCtrlH = Min( 20, iRow - 1 );
	int y = 8;

	if ( m_pDesc->pflPresets )
	{
		m_pPresetLabel->SetBounds( x0, y, iLabelWide, 21 );
		m_pPreset->SetBounds( x1, y, iComboWide, 21 );
		y += iHeader;
	}

	for ( int s = 0; s < m_pDesc->nSettings; s++ )
	{
		m_pLabels[s]->SetBounds( x0 + 8, y, iLabelWide - 8, iCtrlH );
		m_pCombos[s]->SetBounds( x1, y, iComboWide, iCtrlH );
		if ( m_pDescLabels[s] )
			m_pDescLabels[s]->SetBounds( x2, y, iDescWide, iCtrlH );
		y += iRow;
	}

	y += 6;
	if ( m_pDesc->pflPresets )
	{
		const int iHalf = ( GetWide() - x0 * 2 ) / 2;
		m_pGPULabel->SetBounds( x0, y, iHalf, 18 );
		m_pNoteLabel->SetBounds( x0 + iHalf + 8, y, GetWide() - x0 * 2 - iHalf - 8, 18 );
		y += 20;
	}
	m_pHintLabel->SetBounds( x0, y, GetWide() - x0 * 2, 18 );
}

void CHL2RPMGraphicsPage::OnPageShow()
{
	BaseClass::OnPageShow();
	if ( m_pDesc && !m_bLoading )
		UpdateDependencies();
	SetAlpha( 255 );
	InvalidateLayout();
}

void CHL2RPMGraphicsPage::OnThink()
{
	BaseClass::OnThink();
	if ( IsVisible() && !m_bLoading && m_pDesc == &s_GraphicsDeferredPage && engine->IsInGame()
		&& Plat_FloatTime() >= m_flNextMapStatus )
	{
		m_flNextMapStatus = Plat_FloatTime() + 0.5;
		UpdateDependencies();
	}
	if ( IsVisible() && GetAlpha() < 255 )
		SetAlpha( 255 );
}

void CHL2RPMGraphicsPage::LoadFromConVars()
{
	m_bLoading = true;
	m_nEdited = 0;
	m_bLaptopProfilePending = false;
	for ( int s = 0; s < m_pDesc->nSettings; s++ )
	{
		float flValue = 0.0f;
		const char *pszName = m_pDesc->ppszConVars[s];
		if ( !Q_stricmp( pszName, "__hl2rpm_renderer_mode" ) )
		{
			flValue = (float)ReadConfiguredRendererMode();
		}
		else if ( !Q_stricmp( pszName, "mat_forceaniso" ) )
		{
			flValue = ReadFilteringValue();
		}
		else if ( !Q_stricmp( pszName, "r_waterforceexpensive" ) )
		{
			flValue = ReadWaterDetailValue();
		}
		else if ( !Q_stricmp( pszName, "__hl2rpm_rain" ) )
		{
			ConVarRef rain( "r_weather_rain" ), density( "r_weather_rain_density" );
			ConVarRef precip( "cl_weather_precip" ), scale( "cl_weather_precip_density" );
			const bool disabled = ( precip.IsValid() && !precip.GetBool() ) || ( scale.IsValid() && scale.GetFloat() <= 0.0f );
			const int mode = rain.IsValid() ? rain.GetInt() : 0;
			flValue = disabled && mode != 3 ? 0.0f : mode == 1 && density.IsValid() ?
				clamp( density.GetFloat(), 0.5f, 1.5f ) : (float)mode;
		}
		else if ( !Q_stricmp( pszName, "__hl2rpm_water" ) )
		{
			ConVarRef views( "r_deferred_water_views" ), reuse( "r_deferred_water_reuse" );
			flValue = views.IsValid() && views.GetBool() ? ( reuse.IsValid() && !reuse.GetBool() ? 2.0f : 1.0f ) : 0.0f;
		}
		else if ( !Q_stricmp( pszName, "__hl2rpm_monitor" ) )
		{
			ConVarRef fps( "cl_rpm_fps" ), inspect( "r_deferred_inspect" );
			flValue = ( fps.IsValid() && fps.GetBool() ? 1.0f : 0.0f ) + ( inspect.IsValid() && inspect.GetBool() ? 2.0f : 0.0f );
		}
		else if ( !Q_stricmp( pszName, "__hl2rpm_local_probe" ) )
		{
			flValue = ReadLocalProbeValue();
		}
		else if ( !Q_stricmp( pszName, "r_deferred_gi_quality" ) )
		{
			ConVarRef master( "r_deferred_gi" );
			ConVarRef quality( pszName );
			flValue = master.IsValid() && master.GetBool() && quality.IsValid() ? quality.GetFloat() : 0.0f;
		}
		else if ( !Q_stricmp( pszName, "__hl2rpm_env_probe" ) )
		{
			flValue = ReadEnvProbeValue();
		}
		else if ( !Q_stricmp( pszName, "__hl2rpm_ssr" ) )
		{
			flValue = ReadDeferredSSRValue();
		}
		else
		{
			ConVarRef var( pszName );
			flValue = var.IsValid() ? var.GetFloat() : 0.0f;
		}
		m_pCombos[s]->SilentActivateItemByRow( FindChoice( s, flValue ) );
		m_flLoadedValues[s] = GetChoiceValue( s );
		m_flPresetValues[s] = flValue;
	}
	RefreshPresetLabels();
	UpdateDependencies();
	m_pNoteLabel->SetVisible( HasRestartChange() );
	m_bLoading = false;
}

float CHL2RPMGraphicsPage::GetChoiceValue( int iSetting ) const
{
	const GfxChoiceList_t &list = m_pDesc->pChoices[iSetting];
	const int iRow = clamp( m_pCombos[iSetting]->GetActiveItem(), 0, list.nChoices - 1 );
	KeyValues *pData = m_pCombos[iSetting]->GetItemUserData( m_pCombos[iSetting]->GetActiveItem() );
	const int iChoice = pData ? clamp( pData->GetInt( "index", iRow ), 0, list.nChoices - 1 ) : iRow;
	return list.pChoices[iChoice].flValue;
}

// The controls on both pages account for all visible preset choices.
// Keep the non-widget defaults in sync with cfg/meridian_960m.cfg. Never
// execute an arbitrary cfg from the options dialog or change VSync here.
struct DeferredLaptopSetting_t
{
	const char *name;
	float value;
};

static const DeferredLaptopSetting_t s_DeferredLaptopDefaults[] =
{
	{ "r_deferred_taau", 1.0f },
	{ "r_deferred_motion", 1.0f },
	{ "r_deferred_taa_alpha", 0.065f },
	{ "r_deferred_taa_jitter", 1.0f },
	{ "r_weather_sunshafts_dust", 0.00023f },
	{ "r_deferred_fxaa_quality", 0.0f },
	{ "r_deferred_upscale", 1.0f },
	{ "r_hl2rpm_exposure_bias", 1.0f },
	{ "r_hl2rpm_bloom_quarter", 1.0f },
	{ "r_csm_coarse_classify", 1.0f },
	{ "r_csm_static_batches", 2.0f },
	{ "r_csm_receiver_cull", 2.0f },
	{ "r_csm_static_reuse", 1.0f },
	{ "r_deferred_ibl_fused", 1.0f },
	{ "r_weather_fog_fused", 0.0f },
	{ "r_deferred_hd_textures", 1.0f },
	{ "r_deferred_skyvis", 1.0f },
	{ "r_deferred_skyvis_frames", 4.0f },
	{ "r_deferred_baked_gain", 1.78f },
	{ "r_deferred_viewmodel_bounce", 1.0f },
	{ "cl_weather_night_ambient", 0.16f },
	{ "r_weather_cloud_cache", 1.0f },
	{ "r_weather_cloud_budget", 2.0f },
	{ "r_weather_cloud_temporal", 1.0f },
	{ "r_weather_cloud_detail", 1.0f },
};

static bool DeferredLaptopDefaults( bool apply )
{
	for ( int i = 0; i < ARRAYSIZE( s_DeferredLaptopDefaults ); ++i )
	{
		const DeferredLaptopSetting_t &setting = s_DeferredLaptopDefaults[i];
		ConVarRef option( setting.name, true );
		if ( !option.IsValid() || fabsf( option.GetFloat() - setting.value ) < 0.000001f )
			continue;
		if ( !apply )
			return false;
		option.SetValue( setting.value );
	}
	return true;
}

int CHL2RPMGraphicsPage::DetectPreset() const
{
	for ( int p = 0; m_pDesc->pflPresets && p < PresetCount(); p++ )
	{
		bool bMatch = true;
		for ( int s = m_pDesc->iPresetStart; s < m_pDesc->iPresetStart + m_pDesc->nPresetSettings && bMatch; s++ )
		{
			const float value = ( m_nEdited & ( 1u << s ) ) ? GetChoiceValue( s ) : m_flPresetValues[s];
			bMatch = fabsf( value - GetPreset( p, s ) ) < 0.001f;
		}
		if ( p == GFX_PRESET_960M && m_pDesc == &s_EffectsDeferredPage && GetChoiceValue( FXD_MOTIONBLUR ) > 0.5f )
			bMatch = false;
		if ( bMatch && p == GFX_PRESET_960M && m_pDesc == &s_GraphicsDeferredPage )
			bMatch = GetChoiceValue( GFXD_MULTICORE ) == 2.0f && ( m_bLaptopProfilePending || DeferredLaptopDefaults( false ) );
		if ( bMatch )
			return p;
	}
	return PresetCount();
}

void CHL2RPMGraphicsPage::RefreshPresetLabels()
{
	if ( !m_pDesc->pflPresets )
		return;

	int preset = DetectPreset();
	CHL2RPMGraphicsPage *other = m_hLinkedPage.Get();
	// A profile covering both tabs cannot remain selected on one of
	// them after an edit to the other. VGUI sends no TextChanged event
	// for clicking the already active row to restore its settings.
	if ( PresetCount() > GFX_PRESET_960M && other && other->PresetCount() > GFX_PRESET_960M )
	{
		int peer = other->DetectPreset();
		if ( preset != peer )
		{
			if ( preset == GFX_PRESET_960M )
				preset = PresetCount();
			if ( peer == GFX_PRESET_960M )
				peer = other->PresetCount();
		}
		other->m_pPreset->SilentActivateItemByRow( peer );
	}
	m_pPreset->SilentActivateItemByRow( preset );
}

void CHL2RPMGraphicsPage::SelectPreset( int iPreset )
{
	if ( iPreset < 0 || iPreset >= PresetCount() || !m_pDesc->pflPresets )
		return;

	m_bLoading = true;
	for ( int s = m_pDesc->iPresetStart; s < m_pDesc->iPresetStart + m_pDesc->nPresetSettings; s++ )
	{
		m_nEdited |= 1u << s;
		m_pCombos[s]->SilentActivateItemByRow( FindChoice( s, GetPreset( iPreset, s ) ) );
	}
	m_bLaptopProfilePending = iPreset == GFX_PRESET_960M && m_pDesc == &s_GraphicsDeferredPage;
	if ( m_bLaptopProfilePending )
	{
		m_nEdited |= 1u << GFXD_MULTICORE;
		m_pCombos[GFXD_MULTICORE]->SilentActivateItemByRow( FindChoice( GFXD_MULTICORE, 2 ) );
	}
	// Keep the existing presets independent of the player's preference.
	// The laptop preset has an explicit budget for moving the camera.
	if ( iPreset == GFX_PRESET_960M && m_pDesc == &s_EffectsDeferredPage )
	{
		m_nEdited |= 1u << FXD_MOTIONBLUR;
		m_pCombos[FXD_MOTIONBLUR]->SilentActivateItemByRow( FindChoice( FXD_MOTIONBLUR, 0 ) );
	}
	m_bLoading = false;
}

bool CHL2RPMGraphicsPage::HasRestartChange() const
{
	if ( HasRendererSetting() )
	{
		const RendererMode_e eSel = (RendererMode_e)(int)( GetChoiceValue( 0 ) + 0.5f );
		const bool bSelDef = ( eSel == REND_DEFERRED );
		const bool bRunDef = ( m_eRunningRendererMode == REND_DEFERRED );
		if ( bSelDef != bRunDef )
			return true;
	}
	if ( !m_pDesc->nRestartMask )
		return false;
	for ( int s = 0; s < m_pDesc->nSettings; s++ )
	{
		if ( !( m_pDesc->nRestartMask & ( 1u << s ) ) )
			continue;
		if ( fabsf( GetChoiceValue( s ) - m_flLoadedValues[s] ) > 0.001f )
			return true;
	}
	return false;
}

// Report both the proposed resolution and the actual size when they
// differ. During a game the renderer can still own the old buffers.
static bool SetScaleDescription( Label *label, float scale, bool inLevel )
{
	int w = 0, h = 0;
	materials->GetBackBufferDimensions( w, h );
	if ( w < 64 || h < 64 || !g_pVGuiLocalize )
		return false;
	const int targetW = scale >= 0.995f ? w : Max( 64, (int)( w * scale + 0.5f ) & ~1 );
	const int targetH = scale >= 0.995f ? h : Max( 64, (int)( h * scale + 0.5f ) & ~1 );
	int actualW = targetW, actualH = targetH;
	if ( inLevel )
		DeferredRenderScale_GetFrameSize( actualW, actualH );
	const bool pending = actualW != targetW || actualH != targetH;
	const wchar_t *format = g_pVGuiLocalize->Find( pending ? "#HL2RPM_Gfx_FramePending" : "#HL2RPM_Gfx_Frame" );
	if ( !format )
		return false;
	wchar_t target[32], second[32], text[180];
	V_snwprintf( target, ARRAYSIZE( target ), L"%d \u00d7 %d", targetW, targetH );
	V_snwprintf( second, ARRAYSIZE( second ), L"%d \u00d7 %d", pending ? actualW : w, pending ? actualH : h );
	g_pVGuiLocalize->ConstructString( text, sizeof( text ), format, 2, target, second );
	label->SetText( text );
	return true;
}

static bool SetAADescription( Label *label )
{
	if ( !g_pVGuiLocalize )
		return false;
	int w, h;
	const int mode = DeferredAA_GetLastMode( w, h );
	if ( mode < 0 || mode >= ARRAYSIZE( s_DeferredAAChoices ) )
		return false;
	const wchar_t *name = g_pVGuiLocalize->Find( s_DeferredAAChoices[mode].pszLabel );
	const wchar_t *format = g_pVGuiLocalize->Find( w > 0 ? "#HL2RPM_Gfx_AAHistory" : "#HL2RPM_Gfx_AAActive" );
	if ( !name || !format )
		return false;
	wchar_t size[32], text[180];
	V_snwprintf( size, ARRAYSIZE( size ), L"%d \u00d7 %d", w, h );
	g_pVGuiLocalize->ConstructString( text, sizeof( text ), format, 2, name, size );
	label->SetText( text );
	return true;
}

static bool SetLocalProbeDescription( Label *label, const DeferredInspection &info )
{
	if ( !g_pVGuiLocalize )
		return false;
	if ( info.local <= 0 )
	{
		label->SetText( info.probes > 0 ? "#HL2RPM_Gfx_ProbeOutside" : "#HL2RPM_Gfx_ProbeNone" );
		return true;
	}
	const wchar_t *format = g_pVGuiLocalize->Find( info.timed ? "#HL2RPM_Gfx_CurrentTimeProbe" :
		( info.parallax ? "#HL2RPM_Gfx_CurrentBoxProbe" : "#HL2RPM_Gfx_CurrentRawProbe" ) );
	if ( !format )
		return false;
	wchar_t index[32], size[24], text[180];
	V_snwprintf( index, ARRAYSIZE( index ), L"%d/%d", info.local, info.probes );
	V_snwprintf( size, ARRAYSIZE( size ), L"%d \u00d7 %d", info.texels, info.texels );
	g_pVGuiLocalize->ConstructString( text, sizeof( text ), format, 2, index, size );
	label->SetText( text );
	return true;
}

void CHL2RPMGraphicsPage::UpdateDependencies()
{
	const bool inLevel = m_pDesc == &s_GraphicsDeferredPage && engine->IsInGame() && ReadActiveRendererMode() == REND_DEFERRED;
	DeferredInspection info = {};
	const CHL2RPMGraphicsPage *effects = m_hLinkedPage.Get();
	const bool post = !effects || effects->m_bLoading || effects->m_pDesc != &s_EffectsDeferredPage ||
		effects->GetChoiceValue( FXD_POST ) > 0.5f;
	if ( inLevel )
	{
		DeferredInspectLightmaps( info );
		DeferredInspectLocalProbe( info );
	}
	for ( int s = 0; s < m_pDesc->nSettings; ++s )
	{
		bool enabled = true;
		if ( m_pDesc == &s_EffectsDeferredPage )
		{
			if ( s == FXD_CLOUDS )
				enabled = GetChoiceValue( FXD_SKY ) != 2;
			if ( s == FXD_PUDDLES || s == FXD_PUDDLE_PLANAR )
				enabled = GetChoiceValue( FXD_WETNESS ) > 0 &&
					( s == FXD_PUDDLES || GetChoiceValue( FXD_PUDDLES ) > 0 );
			if ( s >= FXD_TONEMAP && s <= FXD_SHARPEN )
				enabled = GetChoiceValue( FXD_POST ) > 0;
		}
		m_pCombos[s]->SetEnabled( enabled );
		m_pLabels[s]->SetEnabled( enabled );
		// Keep the stored value so re-enabling a parent restores the user's
		// choices, but show the condition instead of an ambiguous "On".
		if ( m_pDescLabels[s] && ( m_pDesc == &s_GraphicsDeferredPage || m_pDesc == &s_EffectsDeferredPage ) )
		{
			const char *reason = NULL;
			if ( m_pDesc == &s_GraphicsDeferredPage )
			{
				if ( s == GFXD_RENDERSCALE && SetScaleDescription( m_pDescLabels[s], GetChoiceValue( s ), inLevel ) )
					continue;
				if ( s == GFXD_AA && inLevel && SetAADescription( m_pDescLabels[s] ) )
					continue;
				if ( s == GFXD_HDR_SCENE && GetChoiceValue( s ) > 0.0f && !post )
					reason = "#HL2RPM_Gfx_NeedPost";
				if ( inLevel && s == GFXD_LOCAL_PROBE && GetChoiceValue( s ) > 0.0f &&
					GetChoiceValue( s ) == ReadLocalProbeValue() && SetLocalProbeDescription( m_pDescLabels[s], info ) )
					continue;
				if ( inLevel && s == GFXD_PROBE_GI )
					reason = info.hasField ? "#HL2RPM_Gfx_FieldPresent" : "#HL2RPM_Gfx_FieldMissing";
				if ( inLevel && s == GFXD_BAKED && GetChoiceValue( s ) > 0.0f && DeferredMapRequestedLightmaps() )
					reason = info.baked ? ( info.split ? "#HL2RPM_Gfx_Layers" : "#HL2RPM_Gfx_Hybrid" ) : "#HL2RPM_Gfx_BakeUnavailable";
			}
			else if ( !enabled )
			{
				if ( s == FXD_CLOUDS ) reason = "#HL2RPM_Gfx_NeedSky";
				else if ( s == FXD_PUDDLES ) reason = "#HL2RPM_Gfx_NeedRainSurface";
				else if ( s == FXD_PUDDLE_PLANAR ) reason = "#HL2RPM_Gfx_NeedWet";
				else reason = "#HL2RPM_Gfx_NeedPost";
			}
			m_pDescLabels[s]->SetText( reason ? reason : m_pDesc->ppszDescs[s] );
		}
	}
}

void CHL2RPMGraphicsPage::SetDirty()
{
	UpdateDependencies();
	m_pNoteLabel->SetVisible( HasRestartChange() );
	PostActionSignal( new KeyValues( "ApplyButtonEnable" ) );
}

void CHL2RPMGraphicsPage::OnTextChanged( Panel *panel )
{
	if ( m_bLoading )
		return;

	if ( panel == m_pPreset )
	{
		KeyValues *pData = m_pPreset->GetActiveItemUserData();
		const int iPreset = pData ? pData->GetInt( "index", GFX_PRESET_CUSTOM ) : GFX_PRESET_CUSTOM;
		if ( iPreset != GFX_PRESET_CUSTOM )
			SelectPreset( iPreset );
		// Only the laptop profile spans both tabs. Stage both sides in
		// the dialog so Cancel and Apply still work like regular presets.
		if ( iPreset == GFX_PRESET_960M && m_hLinkedPage.Get() &&
			m_hLinkedPage->PresetCount() > GFX_PRESET_960M )
		{
			m_hLinkedPage->SelectPreset( iPreset );
			m_hLinkedPage->m_pPreset->SilentActivateItemByRow( iPreset );
			m_hLinkedPage->SetDirty();
		}
		if ( iPreset != GFX_PRESET_CUSTOM && PresetCount() > GFX_PRESET_960M )
			RefreshPresetLabels();
		SetDirty();
		return;
	}

	if ( HasRendererSetting() && panel == m_pCombos[0] )
	{
		const RendererMode_e eNewMode = (RendererMode_e)clamp( (int)( GetChoiceValue( 0 ) + 0.5f ), 0, REND_MODE_COUNT - 1 );
		if ( eNewMode != m_eRendererMode )
		{
			SwitchRendererMode( eNewMode, true );
			if ( m_hLinkedPage.Get() )
				m_hLinkedPage->SwitchRendererMode( eNewMode, false );
		}
		m_nEdited |= 1u;
		SetDirty();
		return;
	}

	for ( int s = 0; s < m_pDesc->nSettings; s++ )
	{
		if ( panel == m_pCombos[s] )
		{
			m_nEdited |= 1u << s;
			if ( m_pDesc->pflPresets && ( ( s >= m_pDesc->iPresetStart && s < m_pDesc->iPresetStart + m_pDesc->nPresetSettings )
				|| ( m_pDesc == &s_EffectsDeferredPage && s == FXD_MOTIONBLUR )
				|| ( m_pDesc == &s_GraphicsDeferredPage && s == GFXD_MULTICORE ) ) )
				RefreshPresetLabels();
			SetDirty();
			return;
		}
	}
}

void CHL2RPMGraphicsPage::OnResetData()
{
	m_eRunningRendererMode = ReadActiveRendererMode();
	if ( HasRendererSetting() )
	{
		const RendererMode_e eMode = ReadConfiguredRendererMode();
		SwitchRendererMode( eMode, false );
		if ( m_hLinkedPage.Get() )
			m_hLinkedPage->SwitchRendererMode( eMode, false );
		return;
	}
	if ( IsMultiMode() )
	{
		const RendererMode_e eMode = m_hLinkedPage.Get() ? m_hLinkedPage->GetRendererMode() : ReadConfiguredRendererMode();
		SwitchRendererMode( eMode, false );
		return;
	}
	LoadFromConVars();
}

void CHL2RPMGraphicsPage::OnApplyChanges()
{
	if ( !m_nEdited )
		return;
	if ( m_bLaptopProfilePending && m_pDesc == &s_GraphicsDeferredPage )
		DeferredLaptopDefaults( true );
	bool bVideoChanged = false;
	for ( int s = 0; s < m_pDesc->nSettings; s++ )
	{
		if ( !( m_nEdited & ( 1u << s ) ) )
			continue;
		const char *pszName = m_pDesc->ppszConVars[s];
		const float flValue = GetChoiceValue( s );
		m_flPresetValues[s] = flValue;

		if ( !Q_stricmp( pszName, "__hl2rpm_renderer_mode" ) )
		{
			const RendererMode_e eMode = (RendererMode_e)clamp( (int)( flValue + 0.5f ), 0, REND_MODE_COUNT - 1 );
			const int iDef = ( eMode == REND_DEFERRED ) ? 1 : 0;
			const int iFPlus = ( eMode == REND_FORWARDPLUS ) ? 1 : 0;
			engine->ClientCmd_Unrestricted( VarArgs( "r_deferred %d\n", iDef ) );
			r_forwardplus.SetValue( iFPlus );
			if ( eMode == REND_FORWARDPLUS )
			{
				// Ensure master CSM/shadow toggles are enabled when entering Forward+
				r_forwardplus_shadows.SetValue( 1 );
				r_forwardplus_csm.SetValue( 1 );
				if ( engine->IsInGame() && m_eRunningRendererMode == REND_FORWARD )
					engine->ClientCmd_Unrestricted( "sv_fplus_ensure_entities\n" );
			}
			else if ( eMode == REND_DEFERRED )
			{
				// D3D9 MRT G-buffer requires MSAA 0 at device creation; ensure MSAA from Forward/Forward+
				// is cleared and saved before the user restarts into Deferred mode.
				ConVarRef matAA( "mat_antialias" );
				if ( matAA.IsValid() && matAA.GetInt() != 0 )
				{
					engine->ClientCmd_Unrestricted( "mat_aaquality 0\nmat_antialias 0\n" );
					bVideoChanged = true;
				}
			}
			continue;
		}

		if ( !Q_stricmp( pszName, "mat_forceaniso" ) )
		{
			const float flCur = ReadFilteringValue();
			if ( fabsf( flCur - flValue ) > 0.01f )
			{
				const int iVal = (int)( flValue + 0.5f );
				engine->ClientCmd_Unrestricted( VarArgs( "mat_trilinear %d\n", iVal == 1 ? 1 : 0 ) );
				engine->ClientCmd_Unrestricted( VarArgs( "mat_forceaniso %d\n", Max( 1, iVal ) ) );
				bVideoChanged = true;
			}
			continue;
		}

		if ( !Q_stricmp( pszName, "r_waterforceexpensive" ) )
		{
			const float flCur = ReadWaterDetailValue();
			if ( fabsf( flCur - flValue ) > 0.01f )
			{
				const int iVal = (int)( flValue + 0.5f );
				engine->ClientCmd_Unrestricted( VarArgs( "r_waterforceexpensive %d\n", iVal >= 1 ? 1 : 0 ) );
				engine->ClientCmd_Unrestricted( VarArgs( "r_waterforcereflectentities %d\n", iVal >= 2 ? 1 : 0 ) );
				bVideoChanged = true;
			}
			continue;
		}

		if ( !Q_stricmp( pszName, "__hl2rpm_rain" ) )
		{
			ConVarRef rain( "r_weather_rain" ), density( "r_weather_rain_density" );
			const int mode = flValue <= 0.0f ? 0 : flValue < 2.0f ? 1 : (int)flValue;
			if ( rain.IsValid() ) rain.SetValue( mode );
			if ( mode == 1 && density.IsValid() ) density.SetValue( flValue );
			// Only an explicit selection or a profile can turn particles
			// back on. Reading this page preserves manual cvar overrides.
			if ( mode == 1 || mode == 2 )
			{
				ConVarRef precip( "cl_weather_precip" ), scale( "cl_weather_precip_density" );
				if ( precip.IsValid() ) precip.SetValue( 1 );
				if ( scale.IsValid() && scale.GetFloat() <= 0.0f ) scale.SetValue( 1.0f );
			}
			continue;
		}
		if ( !Q_stricmp( pszName, "__hl2rpm_water" ) )
		{
			ConVarRef views( "r_deferred_water_views" ), reuse( "r_deferred_water_reuse" );
			if ( views.IsValid() ) views.SetValue( flValue > 0.0f ? 1 : 0 );
			if ( flValue > 0.0f && reuse.IsValid() ) reuse.SetValue( flValue < 2.0f ? 1 : 0 );
			continue;
		}
		if ( !Q_stricmp( pszName, "__hl2rpm_monitor" ) )
		{
			ConVarRef fps( "cl_rpm_fps" ), inspect( "r_deferred_inspect" );
			if ( fps.IsValid() ) fps.SetValue( (int)flValue & 1 );
			if ( inspect.IsValid() ) inspect.SetValue( ( (int)flValue & 2 ) ? 1 : 0 );
			continue;
		}
		if ( !Q_stricmp( pszName, "__hl2rpm_local_probe" ) )
		{
			ConVarRef local( "r_deferred_ibl_local_cubemap" );
			ConVarRef mode( "r_deferred_pcc" );
			if ( local.IsValid() ) local.SetValue( flValue > 0.0f ? 1 : 0 );
			if ( flValue > 0.0f && mode.IsValid() ) mode.SetValue( (int)flValue - 1 );
			continue;
		}
		if ( !Q_stricmp( pszName, "r_deferred_gi_quality" ) && flValue > 0.0f )
		{
			ConVarRef master( "r_deferred_gi" );
			if ( master.IsValid() && !master.GetBool() ) master.SetValue( 1 );
		}

		if ( !Q_stricmp( pszName, "__hl2rpm_env_probe" ) )
		{
			const float flCur = ReadEnvProbeValue();
			if ( fabsf( flCur - flValue ) > 0.01f )
			{
				const int iVal = (int)( flValue + 0.5f );
				ConVarRef probe( "r_deferred_env_probe" );
				ConVarRef faces( "r_deferred_env_probe_faces_per_frame" );
				ConVarRef intMove( "r_deferred_env_probe_interval_move" );
				ConVarRef intSteady( "r_deferred_env_probe_interval_steady" );
				if ( iVal <= 0 )
				{
					if ( probe.IsValid() ) probe.SetValue( 0 );
				}
				else if ( iVal == 1 )
				{
					if ( probe.IsValid() ) probe.SetValue( 1 );
					if ( faces.IsValid() ) faces.SetValue( 1 );
					if ( intMove.IsValid() ) intMove.SetValue( 1 );
					if ( intSteady.IsValid() ) intSteady.SetValue( 2 );
				}
				else
				{
					if ( probe.IsValid() ) probe.SetValue( 1 );
					if ( faces.IsValid() ) faces.SetValue( 6 );
					if ( intMove.IsValid() ) intMove.SetValue( 1 );
					if ( intSteady.IsValid() ) intSteady.SetValue( 1 );
				}
			}
			continue;
		}

		if ( !Q_stricmp( pszName, "__hl2rpm_ssr" ) )
		{
			const int iVal = (int)( flValue + 0.5f );
			ConVarRef refl( "r_deferred_reflections" );
			ConVarRef ssr( "r_weather_ssr" );
			ConVarRef glassSsr( "r_deferred_glass_ssr" );
			if ( iVal <= 0 )
			{
				if ( refl.IsValid() ) refl.SetValue( 0 );
				if ( ssr.IsValid() ) ssr.SetValue( 0 );
				if ( glassSsr.IsValid() ) glassSsr.SetValue( 0 );
			}
			else
			{
				if ( refl.IsValid() ) refl.SetValue( 1 );
				if ( ssr.IsValid() ) ssr.SetValue( iVal >= 2 ? 2 : 1 );
				if ( glassSsr.IsValid() ) glassSsr.SetValue( 1 );
			}
			continue;
		}

		ConVarRef var( pszName );
		if ( !var.IsValid() )
			continue;

		if ( fabsf( var.GetFloat() - flValue ) > 0.001f )
		{
			if ( !Q_stricmp( pszName, "mat_antialias" ) )
			{
				const int iVal = (int)( flValue + 0.5f );
				engine->ClientCmd_Unrestricted( "mat_aaquality 0\n" );
				engine->ClientCmd_Unrestricted( VarArgs( "mat_antialias %d\n", iVal ) );
				bVideoChanged = true;
			}
			else if ( IsEngineVideoConVar( pszName ) )
			{
				const int iVal = (int)( flValue >= 0.0f ? ( flValue + 0.5f ) : ( flValue - 0.5f ) );
				engine->ClientCmd_Unrestricted( VarArgs( "%s %d\n", pszName, iVal ) );
				bVideoChanged = true;
			}
			else if ( var.IsFlagSet( FCVAR_REPLICATED ) )
			{
				const int iVal = (int)( flValue >= 0.0f ? ( flValue + 0.5f ) : ( flValue - 0.5f ) );
				engine->ClientCmd_Unrestricted( VarArgs( "%s %d\n", pszName, iVal ) );
			}
			else if ( fabsf( flValue - floorf( flValue + 0.5f ) ) < 0.001f )
			{
				const int iVal = (int)( flValue >= 0.0f ? ( flValue + 0.5f ) : ( flValue - 0.5f ) );
				var.SetValue( iVal );
			}
			else
			{
				var.SetValue( flValue );
			}

			if ( !Q_stricmp( pszName, "r_rootlod" ) )
			{
				// Match retail HL2 (20th Anniversary): High model detail locks r_lod 0
				// so props/NPCs never drop to low-poly LODs right in front of the player.
				const int iRootLod = (int)( flValue + 0.5f );
				engine->ClientCmd_Unrestricted( VarArgs( "r_lod %d\n", iRootLod == 0 ? 0 : -1 ) );
			}

			if ( !Q_stricmp( pszName, "r_decals" ) )
			{
				ConVarRef mpDecals( "mp_decals" );
				if ( mpDecals.IsValid() )
					mpDecals.SetValue( (int)( flValue + 0.5f ) );
			}

			if ( !Q_stricmp( pszName, "r_weather_rain_density" ) && m_eRendererMode == REND_FORWARDPLUS )
			{
				ConVarRef precipDensity( "cl_weather_precip_density" );
				if ( precipDensity.IsValid() )
					precipDensity.SetValue( flValue );
			}

			if ( ( !Q_stricmp( pszName, "r_csm_quality" ) || !Q_stricmp( pszName, "r_forwardplus_csm_style" ) || !Q_stricmp( pszName, "r_forwardplus_lamp_shadows" ) ) &&
				m_eRendererMode == REND_FORWARDPLUS )
			{
				r_forwardplus_shadows.SetValue( 1 );
				r_forwardplus_csm.SetValue( 1 );
			}
		}
	}
	m_nEdited = 0;
	m_bLaptopProfilePending = false;
	m_pNoteLabel->SetVisible( HasRestartChange() );
	if ( bVideoChanged )
		engine->ClientCmd_Unrestricted( "mat_savechanges\n" );
	engine->ClientCmd_Unrestricted( "host_writeconfig\n" );
}

// ---------------------------------------------------------------------------
// Injector: waits for the Options dialog and adds the pages to it
// ---------------------------------------------------------------------------
static ConVar cl_options_graphics_select( "cl_options_graphics_select", "0", 0, "Dev: open the Options dialog on the Graphics page (2 = the Effects page, 3 = Sound and interface)" );
static ConVar cl_options_graphics_page( "cl_options_graphics_page", "1", FCVAR_ARCHIVE, "Add the HL2RPM Graphics and Effects pages to the Options dialog" );

class CHL2RPMOptionsInjector : public Panel
{
	DECLARE_CLASS_SIMPLE( CHL2RPMOptionsInjector, Panel );

public:
	CHL2RPMOptionsInjector( VPANEL parent ) : BaseClass( NULL, "HL2RPMOptionsInjector" )
	{
		SetParent( parent );
		SetVisible( false );
		SetSize( 0, 0 );
		ivgui()->AddTickSignal( GetVPanel(), 250 );
	}

	virtual void OnTick()
	{
		BaseClass::OnTick();

		if ( !cl_options_graphics_page.GetBool() )
			return;

		VPANEL hDialog = FindPanel( enginevgui->GetPanel( PANEL_GAMEUIDLL ), "OptionsDialog", 0 );
		if ( !hDialog )
			return;

		Panel *pPanel = ipanel()->GetPanel( hDialog, s_szGameUIModule );
		if ( !pPanel )
			return;

		// Cancel deletes OptionsDialog. The allocator can give the next
		// dialog the identical VPANEL. Check the sheet that actually owns
		// the tabs, including pages that are currently hidden.
		PropertyDialog *pDialog = static_cast< PropertyDialog * >( pPanel );
		PropertySheet *sheet = pDialog->GetPropertySheet();
		if ( !sheet )
			return;
		for ( int i = 0; i < sheet->GetNumPages(); ++i )
		{
			Panel *page = sheet->GetPage( i );
			if ( page && !Q_stricmp( page->GetName(), s_GraphicsForwardPage.pszPanelName ) )
				return;
		}
		CHL2RPMGraphicsPage *pPage = new CHL2RPMGraphicsPage( NULL, s_GraphicsForwardPage, &s_GraphicsForwardPlusPage, &s_GraphicsDeferredPage );
		pPage->AddActionSignalTarget( hDialog );
		pDialog->AddPage( pPage, s_GraphicsForwardPage.pszTitle );

		CHL2RPMGraphicsPage *pEffects = new CHL2RPMGraphicsPage( NULL, s_EffectsForwardPage, &s_EffectsForwardPlusPage, &s_EffectsDeferredPage );
		pEffects->AddActionSignalTarget( hDialog );
		pDialog->AddPage( pEffects, s_EffectsForwardPage.pszTitle );

		// Keep Graphics and Effects synchronized when switching Deferred / Forward+ / Forward
		pPage->SetLinkedPage( pEffects );
		pEffects->SetLinkedPage( pPage );

		CHL2RPMGraphicsPage *pSound = new CHL2RPMGraphicsPage( NULL, s_SoundPage );
		pSound->AddActionSignalTarget( hDialog );
		pDialog->AddPage( pSound, s_SoundPage.pszTitle );

		// Wider for inline setting descriptions, taller for the Graphics & Sound rows;
		// clamp to the screen and center so it never clips at 720p or from console.
		{
			int sw, sh, dw, dh;
			surface()->GetScreenSize( sw, sh );
			ipanel()->GetSize( hDialog, dw, dh );
			const int iNewW = Min( sw - 32, dw + 520 );
			const int iNewH = Min( sh - 32, dh + 265 );
			ipanel()->SetSize( hDialog, iNewW, iNewH );
			ipanel()->SetPos( hDialog, Max( 0, ( sw - iNewW ) / 2 ), Max( 0, ( sh - iNewH ) / 2 ) );
			pPanel->InvalidateLayout( true );
		}

		if ( cl_options_graphics_select.GetBool() && pDialog->GetPropertySheet() )
		{
			const int iSel = cl_options_graphics_select.GetInt();
			pDialog->GetPropertySheet()->SetActivePage( iSel == 3 ? pSound : iSel == 2 ? pEffects : pPage );
		}
	}

private:
	static VPANEL FindPanel( VPANEL hParent, const char *pszName, int iDepth )
	{
		if ( !hParent || iDepth > 5 )
			return 0;

		const int nChildren = ipanel()->GetChildCount( hParent );
		for ( int i = 0; i < nChildren; i++ )
		{
			VPANEL hChild = ipanel()->GetChild( hParent, i );
			if ( !Q_stricmp( ipanel()->GetName( hChild ), pszName ) )
				return hChild;
		}
		for ( int i = 0; i < nChildren; i++ )
		{
			VPANEL hFound = FindPanel( ipanel()->GetChild( hParent, i ), pszName, iDepth + 1 );
			if ( hFound )
				return hFound;
		}
		return 0;
	}

};

static CHL2RPMOptionsInjector *g_pOptionsInjector = NULL;

void HL2RPM_CreateOptionsInjector()
{
	// Match retail HL2 (20th Anniversary): if Model Detail is High (r_rootlod 0),
	// lock r_lod 0 so models don't pop to low-poly LODs right in front of the camera.
	ConVarRef rRootLod( "r_rootlod" );
	ConVarRef rLod( "r_lod" );
	if ( rRootLod.IsValid() && rLod.IsValid() && rRootLod.GetInt() == 0 && rLod.GetInt() == -1 )
	{
		rLod.SetValue( 0 );
	}

	if ( g_pOptionsInjector )
		return;

	VPANEL parent = enginevgui->GetPanel( PANEL_CLIENTDLL_TOOLS );
	if ( !parent )
		return;
	g_pOptionsInjector = new CHL2RPMOptionsInjector( parent );
}

void HL2RPM_DestroyOptionsInjector()
{
	if ( g_pOptionsInjector )
	{
		g_pOptionsInjector->MarkForDeletion();
		g_pOptionsInjector = NULL;
	}
}
