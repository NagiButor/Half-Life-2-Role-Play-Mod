#include "cbase.h"
#include "deferred/vgui/vgui_editor_timecycle.h"

#include "timecycle/env_timecycle.h"
#include "weather/env_weather.h"
#include "weather/c_weather_system.h"
#include "deferred/cdeferred_manager_client.h"
#include "deferred/skybox_presets.h"
#include "hl2rpm_forwardplus.h"
#include "hl2rpm_fplus_gi.h"
#include "hl2rpm_fplus_sky.h"

#include "clientmode.h"
#include "ienginevgui.h"
#include "vgui/ILocalize.h"
#include "vgui/IInput.h"
#include "vgui/ISurface.h"
#include "vgui_controls/ComboBox.h"
#include "vgui_controls/Label.h"
#include "vgui_controls/CheckButton.h"
#include "vgui_controls/Button.h"
#include "vgui_controls/Slider.h"

#include "tier0/memdbgon.h"

using namespace vgui;

namespace
{
	const char *s_pszTimeScales[] =
	{
		"0",
		"1",
		"5",
		"10",
		"100",
		"500",
		"1000",
		"2000",
	};

	struct WeatherTransition_t
	{
		const char *pszLabel;
		const char *pszSeconds;
	};

	const WeatherTransition_t s_WeatherTransitions[] =
	{
		{ "#HL2RPM_TCE_Instant", "0" },
		{ "#HL2RPM_TCE_10s", "10" },
		{ "#HL2RPM_TCE_30s", "30" },
		{ "#HL2RPM_TCE_60s", "60" },
		{ "#HL2RPM_TCE_180s", "180" },
	};

	const int FRAME_WIDE = 392;
	const int FRAME_TALL_BASE = 456;
	const int FRAME_TALL_FPLUS = 656;

	// The time slider works in quarter hours (0..96 => 00:00..24:00).
	const int TIME_STEPS = 24 * 4;

	bool IsRussianTimecycleUI()
	{
		if ( !g_pVGuiLocalize )
			return false;
		const wchar_t *pwszTitle = g_pVGuiLocalize->Find( "#HL2RPM_TCE_Title" );
		return pwszTitle != NULL && pwszTitle[0] >= 0x0400 && pwszTitle[0] <= 0x04FF;
	}
}

CVGUILightEditor_Timecycle::CVGUILightEditor_Timecycle( Panel *pParent )
	: BaseClass( pParent, "LightEditorTimecycle" )
	, m_pLabelCurrentTimeTitle( NULL )
	, m_pLabelCurrentTimeValue( NULL )
	, m_pLabelTimeOfDay( NULL )
	, m_pLabelSliderTime( NULL )
	, m_pLabelTimeScale( NULL )
	, m_pLabelWeatherState( NULL )
	, m_pLabelWeatherPreset( NULL )
	, m_pLabelWeatherTransition( NULL )
	, m_pLabelSkyboxPreset( NULL )
	, m_pLabelShadingMode( NULL )
	, m_pLabelShadowStyle( NULL )
	, m_pLabelBakeStatus( NULL )
	, m_pSliderTime( NULL )
	, m_pComboTimeScale( NULL )
	, m_pComboWeatherPreset( NULL )
	, m_pComboWeatherTransition( NULL )
	, m_pComboSkyboxPreset( NULL )
	, m_pComboShadingMode( NULL )
	, m_pComboShadowStyle( NULL )
	, m_pCheckAutoWeather( NULL )
	, m_pButtonNextWeather( NULL )
	, m_pButtonLightning( NULL )
	, m_pButtonRebakeGIPCC( NULL )
	, m_pButtonLightEditor( NULL )
	, m_pButtonClose( NULL )
{
	m_bRefreshing = false;
	m_bDraggingTime = false;
	m_bPositioned = false;
	m_bLastForwardPlusUI = false;
	m_bWasBaking = false;
	m_flNextTimeApply = 0.0f;
	m_flIgnoreClockUntil = 0.0f;
	m_iPendingQuarterHours = -1;
	m_iLastDisplayedHour = -1;
	m_iLastDisplayedMinute = -1;
	m_iLastWeatherTarget = -1;
	m_iLastWeatherPercent = -1;
	m_iLastShadingMode = -1;
	m_iLastShadowStyle = -1;
	m_iLastSkyboxCount = -1;
	m_bLastShadingModeRu = false;
	m_bLastShadowStyleRu = false;
	m_szLastSkyboxPreset[0] = '\0';
	m_szLastBakeStatus[0] = '\0';

	SetDeleteSelfOnClose( false );
	SetSizeable( false );
	SetMoveable( true );
	SetMenuButtonVisible( false );
	SetMinimizeButtonVisible( false );
	SetMaximizeButtonVisible( false );
	SetMinimizeToSysTrayButtonVisible( false );
	SetCloseButtonVisible( true );
	SetTitle( "#HL2RPM_TCE_Title", false );

	const bool bRu = IsRussianTimecycleUI();

	m_pLabelCurrentTimeTitle = new Label( this, "label_current_time_title", "#HL2RPM_TCE_CurrentTime" );
	m_pLabelCurrentTimeValue = new Label( this, "label_current_time_value", "12:00" );
	m_pLabelTimeOfDay = new Label( this, "label_time_of_day", "#HL2RPM_TCE_TimeOfDay" );
	m_pLabelSliderTime = new Label( this, "label_slider_time", "12:00" );
	m_pLabelTimeScale = new Label( this, "label_time_scale", "#HL2RPM_TCE_TimeSpeed" );
	m_pLabelWeatherState = new Label( this, "label_weather_state", "" );
	m_pLabelWeatherPreset = new Label( this, "label_weather_preset", "#HL2RPM_TCE_WeatherPreset" );
	m_pLabelWeatherTransition = new Label( this, "label_weather_transition", "#HL2RPM_TCE_Transition" );
	m_pLabelSkyboxPreset = new Label( this, "label_skybox_preset", "" );
	m_pLabelSkyboxPreset->SetText( bRu ? L"\u041F\u0440\u0435\u0441\u0435\u0442 \u0441\u043A\u0430\u0439\u0431\u043E\u043A\u0441\u0430" : L"Skybox preset" );
	m_pLabelShadingMode = new Label( this, "label_shading_mode", "" );
	m_pLabelShadingMode->SetText( bRu ? L"\u0420\u0435\u0436\u0438\u043C \u0448\u0435\u0439\u0434\u0438\u043D\u0433\u0430 (Forward+)" : L"Shading mode (Forward+)" );
	m_pLabelShadowStyle = new Label( this, "label_shadow_style", "" );
	m_pLabelShadowStyle->SetText( bRu ? L"\u0421\u0442\u0438\u043B\u044C \u0442\u0435\u043D\u0435\u0439 \u0441\u043E\u043B\u043D\u0446\u0430" : L"Sun shadow style" );
	m_pLabelBakeStatus = new Label( this, "label_bake_status", "" );

	m_pSliderTime = new Slider( this, "slider_time" );
	m_pSliderTime->SetRange( 0, TIME_STEPS );
	m_pSliderTime->SetNumTicks( 8 );
	m_pSliderTime->SetTickCaptions( "0:00", "24:00" );
	m_pSliderTime->AddActionSignalTarget( this );

	m_pComboTimeScale = new ComboBox( this, "combo_time_scale", ARRAYSIZE( s_pszTimeScales ), false );
	m_pComboWeatherPreset = new ComboBox( this, "combo_weather_preset", Min( (int)WEATHER_PRESET_COUNT, 12 ), false );
	m_pComboWeatherTransition = new ComboBox( this, "combo_weather_transition", ARRAYSIZE( s_WeatherTransitions ), false );
	m_pComboSkyboxPreset = new ComboBox( this, "combo_skybox_preset", 14, false );
	m_pComboShadingMode = new ComboBox( this, "combo_shading_mode", 3, false );
	m_pComboShadowStyle = new ComboBox( this, "combo_shadow_style", 2, false );

	m_pCheckAutoWeather = new CheckButton( this, "check_auto_weather", "#HL2RPM_TCE_AutoWeather" );
	m_pButtonNextWeather = new Button( this, "button_next_weather", "#HL2RPM_TCE_NextWeather", this, "NextWeather" );
	m_pButtonLightning = new Button( this, "button_lightning", "#HL2RPM_TCE_Lightning", this, "Lightning" );
	m_pButtonRebakeGIPCC = new Button( this, "button_rebake_gipcc", "", this, "RebakeGIPCC" );
	m_pButtonRebakeGIPCC->SetText( bRu ? L"\u041F\u0435\u0440\u0435\u0437\u0430\u043F\u0435\u0447\u044C GI / PCC" : L"Rebake GI / PCC" );
	m_pButtonLightEditor = new Button( this, "button_light_editor", "#HL2RPM_TCE_LightEditor", this, "OpenLightEditor" );
	m_pButtonClose = new Button( this, "button_close", "#HL2RPM_TCE_Close", this, "CloseWindow" );

	PopulateCombos();
	UpdateForwardPlusControls();
	RefreshFromTimecycle();
	RefreshCurrentTimeDisplay();
	RefreshWeatherDisplay();
	RefreshForwardPlusDisplay();

	MakeReadyForUse();
	SetMouseInputEnabled( true );
	SetKeyBoardInputEnabled( true );
	SetSize( FRAME_WIDE, ForwardPlus_IsEnabled() ? FRAME_TALL_FPLUS : FRAME_TALL_BASE );
	SetVisible( false );
}

CVGUILightEditor_Timecycle::~CVGUILightEditor_Timecycle()
{
}

void CVGUILightEditor_Timecycle::OpenEditor()
{
	m_flIgnoreClockUntil = 0.0f;
	const bool bRu = IsRussianTimecycleUI();
	if ( m_pLabelSkyboxPreset )
		m_pLabelSkyboxPreset->SetText( bRu ? L"\u041F\u0440\u0435\u0441\u0435\u0442 \u0441\u043A\u0430\u0439\u0431\u043E\u043A\u0441\u0430" : L"Skybox preset" );
	if ( m_pLabelShadingMode )
		m_pLabelShadingMode->SetText( bRu ? L"\u0420\u0435\u0436\u0438\u043C \u0448\u0435\u0439\u0434\u0438\u043D\u0433\u0430 (Forward+)" : L"Shading mode (Forward+)" );
	if ( m_pLabelShadowStyle )
		m_pLabelShadowStyle->SetText( bRu ? L"\u0421\u0442\u0438\u043B\u044C \u0442\u0435\u043D\u0435\u0439 \u0441\u043E\u043B\u043D\u0446\u0430" : L"Sun shadow style" );
	if ( m_pComboShadingMode && m_bLastShadingModeRu != bRu )
		PopulateShadingModeCombo();
	if ( m_pComboShadowStyle && m_bLastShadowStyleRu != bRu )
		PopulateShadowStyleCombo();
	if ( m_pButtonRebakeGIPCC && !ForwardPlus_IsBaking() )
		m_pButtonRebakeGIPCC->SetText( bRu ? L"\u041F\u0435\u0440\u0435\u0437\u0430\u043F\u0435\u0447\u044C GI / PCC" : L"Rebake GI / PCC" );

	UpdateForwardPlusControls();
	RefreshFromTimecycle();
	m_iLastDisplayedHour = -1;
	RefreshCurrentTimeDisplay();
	m_iLastWeatherTarget = -1;
	RefreshWeatherDisplay();
	m_szLastBakeStatus[0] = '\0';
	RefreshForwardPlusDisplay();

	// Clearly reflect action when opened from inside an already-open Light Editor.
	if ( DeferredLightEditor_IsVisible() )
		m_pButtonLightEditor->SetText( "Return to Light Editor" );
	else
		m_pButtonLightEditor->SetText( "#HL2RPM_TCE_LightEditor" );

	InvalidateLayout( true );
	SetMouseInputEnabled( true );
	SetKeyBoardInputEnabled( true );
	SetVisible( true );
	MoveToFront();
	Activate();
}

void CVGUILightEditor_Timecycle::OnThink()
{
	BaseClass::OnThink();

	if ( !IsVisible() )
		return;

	if ( m_iPendingQuarterHours >= 0 && gpGlobals->realtime >= m_flNextTimeApply )
	{
		ApplyTimeOfDay( m_iPendingQuarterHours );
		m_iPendingQuarterHours = -1;
		m_flNextTimeApply = gpGlobals->realtime + 0.1f;
	}

	if ( ForwardPlus_IsEnabled() != m_bLastForwardPlusUI )
	{
		UpdateForwardPlusControls();
		InvalidateLayout( true );
	}

	RefreshCurrentTimeDisplay();
	RefreshWeatherDisplay();
	RefreshForwardPlusDisplay();
}

void CVGUILightEditor_Timecycle::PerformLayout()
{
	const bool bFPlus = ForwardPlus_IsEnabled();
	const int iFrameTall = bFPlus ? FRAME_TALL_FPLUS : FRAME_TALL_BASE;
	const int iMarginX = 16;
	const int iLabelWide = FRAME_WIDE - iMarginX * 2;
	const int iComboTall = 24;
	const int iLabelTall = 18;
	const int iBlockGap = 48;

	if ( GetWide() != FRAME_WIDE || GetTall() != iFrameTall )
		SetSize( FRAME_WIDE, iFrameTall );

	BaseClass::PerformLayout();

	if ( !m_pButtonClose )
		return;

	if ( !m_bPositioned )
	{
		m_bPositioned = true;
		int sw = 1920, sh = 1080;
		engine->GetScreenSize( sw, sh );
		SetPos( Max( 16, sw / 2 - FRAME_WIDE / 2 ), Max( 24, sh / 2 - iFrameTall / 2 ) );
	}

	m_pLabelCurrentTimeTitle->SetBounds( iMarginX, 34, 210, iLabelTall );
	m_pLabelCurrentTimeValue->SetBounds( FRAME_WIDE - iMarginX - 74, 34, 74, iLabelTall );
	m_pLabelCurrentTimeValue->SetContentAlignment( Label::a_east );

	int yy = 58;
	m_pLabelTimeOfDay->SetBounds( iMarginX, yy, iLabelWide - 70, iLabelTall );
	m_pLabelSliderTime->SetBounds( FRAME_WIDE - iMarginX - 70, yy, 70, iLabelTall );
	m_pLabelSliderTime->SetContentAlignment( Label::a_east );
	m_pSliderTime->SetBounds( iMarginX - 4, yy + 18, iLabelWide + 8, 34 );
	yy += iBlockGap + 12;

	m_pLabelTimeScale->SetBounds( iMarginX, yy, iLabelWide, iLabelTall );
	m_pComboTimeScale->SetBounds( iMarginX, yy + 18, iLabelWide, iComboTall );
	yy += iBlockGap + 4;

	m_pLabelWeatherState->SetBounds( iMarginX, yy, iLabelWide, iLabelTall );
	yy += 24;

	m_pLabelWeatherPreset->SetBounds( iMarginX, yy, iLabelWide, iLabelTall );
	m_pComboWeatherPreset->SetBounds( iMarginX, yy + 18, iLabelWide, iComboTall );
	yy += iBlockGap;

	m_pLabelWeatherTransition->SetBounds( iMarginX, yy, iLabelWide, iLabelTall );
	m_pComboWeatherTransition->SetBounds( iMarginX, yy + 18, iLabelWide, iComboTall );
	yy += iBlockGap + 2;

	m_pCheckAutoWeather->SetBounds( iMarginX - 4, yy, iLabelWide, 22 );
	yy += 28;

	const int iButtonWide = ( iLabelWide - 8 ) / 2;
	m_pButtonNextWeather->SetBounds( iMarginX, yy, iButtonWide, 26 );
	m_pButtonLightning->SetBounds( iMarginX + iButtonWide + 8, yy, iButtonWide, 26 );
	yy += 34;

	if ( bFPlus )
	{
		m_pLabelSkyboxPreset->SetBounds( iMarginX, yy, iLabelWide, iLabelTall );
		m_pComboSkyboxPreset->SetBounds( iMarginX, yy + 18, iLabelWide, iComboTall );
		yy += iBlockGap;

		m_pLabelShadingMode->SetBounds( iMarginX, yy, iLabelWide, iLabelTall );
		m_pComboShadingMode->SetBounds( iMarginX, yy + 18, iLabelWide, iComboTall );
		yy += iBlockGap;

		m_pLabelShadowStyle->SetBounds( iMarginX, yy, iLabelWide, iLabelTall );
		m_pComboShadowStyle->SetBounds( iMarginX, yy + 18, iLabelWide, iComboTall );
		yy += iBlockGap + 2;

		m_pButtonRebakeGIPCC->SetBounds( iMarginX, yy, iLabelWide, 26 );
		yy += 30;

		m_pLabelBakeStatus->SetBounds( iMarginX, yy, iLabelWide, iLabelTall );
		yy += 24;
	}

	m_pButtonLightEditor->SetBounds( iMarginX, yy, iLabelWide, 26 );
	m_pButtonClose->SetBounds( FRAME_WIDE - iMarginX - 110, iFrameTall - 38, 110, 26 );
}

void CVGUILightEditor_Timecycle::OnTextChanged( Panel *panel )
{
	if ( m_bRefreshing )
		return;

	if ( panel == m_pComboTimeScale )
		ApplyTimeScale();
	else if ( panel == m_pComboWeatherPreset )
		ApplyWeather();
	else if ( panel == m_pComboSkyboxPreset )
		ApplySkyboxPreset();
	else if ( panel == m_pComboShadingMode )
		ApplyShadingMode();
	else if ( panel == m_pComboShadowStyle )
		ApplyShadowStyle();

	RequestFocus();
}

void CVGUILightEditor_Timecycle::OnCheckButtonChecked( Panel *panel )
{
	if ( m_bRefreshing || panel != m_pCheckAutoWeather )
		return;

	engine->ClientCmd_Unrestricted( VarArgs( "sv_weather_auto %d\n", m_pCheckAutoWeather->IsSelected() ? 1 : 0 ) );
}

void CVGUILightEditor_Timecycle::OnSliderMoved( KeyValues *data )
{
	if ( m_bRefreshing )
		return;

	const int iValue = clamp( data->GetInt( "position", 48 ), 0, TIME_STEPS );
	SetSliderTimeLabel( iValue );
	m_iPendingQuarterHours = iValue;
	if ( !m_bDraggingTime )
	{
		m_flNextTimeApply = 0.0f;
		// Brief grace window so a track click doesn't snap back before the server updates the replicated clock.
		m_flIgnoreClockUntil = gpGlobals->realtime + 0.5f;
	}
}

void CVGUILightEditor_Timecycle::OnSliderDragStart( KeyValues *data )
{
	m_bDraggingTime = true;
}

void CVGUILightEditor_Timecycle::OnSliderDragEnd( KeyValues *data )
{
	m_bDraggingTime = false;
	const int iValue = clamp( data->GetInt( "position", 48 ), 0, TIME_STEPS );
	m_iPendingQuarterHours = -1;
	SetSliderTimeLabel( iValue );
	ApplyTimeOfDay( iValue );
	// Hold slider display for 0.6s while sv_timecycle_set_time round-trips (instead of resetting
	// m_iLastDisplayedHour = -1, which snapped the slider right back to the old server time!).
	m_flIgnoreClockUntil = gpGlobals->realtime + 0.6f;
}

void CVGUILightEditor_Timecycle::OnCommand( const char *pszCommand )
{
	if ( !Q_stricmp( pszCommand, "NextWeather" ) )
	{
		engine->ClientCmd_Unrestricted( "sv_weather_next\n" );
		return;
	}
	if ( !Q_stricmp( pszCommand, "Lightning" ) )
	{
		engine->ClientCmd_Unrestricted( "cl_weather_lightning\n" );
		return;
	}
	if ( !Q_stricmp( pszCommand, "RebakeGIPCC" ) )
	{
		if ( ForwardPlus_IsEnabled() )
		{
			if ( ForwardPlus_IsBaking() )
				ForwardPlus_CancelBake();
			else
				ForwardPlus_StartBakeAll();
			m_szLastBakeStatus[0] = '\0';
			RefreshForwardPlusDisplay();
		}
		return;
	}
	if ( !Q_stricmp( pszCommand, "OpenLightEditor" ) )
	{
		Close();
		// Never close the Light Editor if it is already open behind this window!
		if ( !DeferredLightEditor_IsVisible() )
			DeferredLightEditor_Open();
		return;
	}
	if ( !Q_stricmp( pszCommand, "CloseWindow" ) )
	{
		Close();
		return;
	}

	BaseClass::OnCommand( pszCommand );
}

void CVGUILightEditor_Timecycle::OnKeyCodeTyped( KeyCode code )
{
	if ( code == KEY_ESCAPE )
	{
		Close();
		return;
	}
	BaseClass::OnKeyCodeTyped( code );
}

void CVGUILightEditor_Timecycle::OnClose()
{
	BaseClass::OnClose();

	SetKeyBoardInputEnabled( false );
	SetMouseInputEnabled( false );
	// Only release mouse focus back to the game when standalone (not when Light Editor stays open).
	if ( !DeferredLightEditor_IsVisible() && vgui::input() )
	{
		vgui::input()->SetMouseCapture( (VPANEL)NULL );
		vgui::input()->SetMouseFocus( (VPANEL)NULL );
	}
}

void CVGUILightEditor_Timecycle::PopulateCombos()
{
	// Note: MenuItem::SetUserData() calls kv->MakeCopy(), so we MUST delete our temporary KeyValues!
	for ( int i = 0; i < ARRAYSIZE( s_pszTimeScales ); i++ )
	{
		KeyValues *pItem = new KeyValues( "item", "value", s_pszTimeScales[i] );
		m_pComboTimeScale->AddItem( s_pszTimeScales[i], pItem );
		pItem->deleteThis();
	}

	for ( int i = 0; i < WEATHER_PRESET_COUNT; i++ )
	{
		const WeatherPresetInfo_t &info = GetWeatherPresetInfo( i );
		KeyValues *pItem = new KeyValues( "item", "value", info.pszName );
		m_pComboWeatherPreset->AddItem( info.pszDisplayName, pItem );
		pItem->deleteThis();
	}
	m_pComboWeatherPreset->SilentActivateItemByRow( 0 );

	for ( int i = 0; i < ARRAYSIZE( s_WeatherTransitions ); i++ )
	{
		KeyValues *pItem = new KeyValues( "item", "value", s_WeatherTransitions[i].pszSeconds );
		m_pComboWeatherTransition->AddItem( s_WeatherTransitions[i].pszLabel, pItem );
		pItem->deleteThis();
	}
	m_pComboWeatherTransition->SilentActivateItemByRow( 2 );

	PopulateShadingModeCombo();
	PopulateShadowStyleCombo();
	PopulateSkyboxCombo();
}

void CVGUILightEditor_Timecycle::PopulateShadingModeCombo()
{
	if ( !m_pComboShadingMode )
		return;

	const bool bPrevRefreshing = m_bRefreshing;
	m_bRefreshing = true;

	const bool bRu = IsRussianTimecycleUI();
	m_bLastShadingModeRu = bRu;
	m_pComboShadingMode->RemoveAll();

	// Forward+ shading mode: 0 = Original Valve (Vanilla), 1 = Source Phong, 2 = Forward+ PBR
	KeyValues *pValve = new KeyValues( "item", "value", "0" );
	m_pComboShadingMode->AddItem( bRu ? L"\u041E\u0440\u0438\u0433\u0438\u043D\u0430\u043B Valve (\u0431\u0435\u0437 Phong/PBR)" : L"Original Valve (No Phong/PBR)", pValve );
	pValve->deleteThis();

	KeyValues *pPhong = new KeyValues( "item", "value", "1" );
	m_pComboShadingMode->AddItem( L"Source Phong", pPhong );
	pPhong->deleteThis();

	KeyValues *pPBR = new KeyValues( "item", "value", "2" );
	m_pComboShadingMode->AddItem( L"Forward+ PBR", pPBR );
	pPBR->deleteThis();

	const int iShading = clamp( r_forwardplus_shading.GetInt(), 0, 2 );
	SelectItemByValue( m_pComboShadingMode, VarArgs( "%d", iShading ) );
	m_iLastShadingMode = iShading;

	m_bRefreshing = bPrevRefreshing;
}

void CVGUILightEditor_Timecycle::PopulateShadowStyleCombo()
{
	if ( !m_pComboShadowStyle )
		return;

	const bool bPrevRefreshing = m_bRefreshing;
	m_bRefreshing = true;

	const bool bRu = IsRussianTimecycleUI();
	m_bLastShadowStyleRu = bRu;
	m_pComboShadowStyle->RemoveAll();

	KeyValues *pCrisp = new KeyValues( "item", "value", "0" );
	m_pComboShadowStyle->AddItem( bRu ? L"\u0427\u0451\u0442\u043A\u0438\u0435 4-CSM" : L"Crisp 4-CSM", pCrisp );
	pCrisp->deleteThis();

	KeyValues *pSoft = new KeyValues( "item", "value", "1" );
	m_pComboShadowStyle->AddItem( bRu ? L"\u041C\u044F\u0433\u043A\u0438\u0435 (\u043A\u0430\u043A \u0432 HL2)" : L"Soft (HL2 Style)", pSoft );
	pSoft->deleteThis();

	ConVarRef csmStyle( "r_forwardplus_csm_style" );
	const int iStyle = ( csmStyle.IsValid() && csmStyle.GetInt() != 0 ) ? 1 : 0;
	SelectItemByValue( m_pComboShadowStyle, iStyle ? "1" : "0" );
	m_iLastShadowStyle = iStyle;

	m_bRefreshing = bPrevRefreshing;
}

void CVGUILightEditor_Timecycle::PopulateSkyboxCombo()
{
	if ( !m_pComboSkyboxPreset )
		return;

	const int nPresets = ForwardPlusSky_GetPresetCount();
	if ( nPresets == m_iLastSkyboxCount && m_pComboSkyboxPreset->GetItemCount() > 0 )
		return;

	const bool bPrevRefreshing = m_bRefreshing;
	m_bRefreshing = true;
	m_pComboSkyboxPreset->RemoveAll();
	m_iLastSkyboxCount = nPresets;

	if ( nPresets > 0 )
	{
		for ( int i = 0; i < nPresets; i++ )
		{
			ForwardPlus_SkyPresetItem_t item;
			if ( !ForwardPlusSky_GetPresetInfo( i, item ) || !item.pszId )
				continue;
			KeyValues *pItem = new KeyValues( "item", "value", item.pszId );
			m_pComboSkyboxPreset->AddItem( item.pszDisplayName ? item.pszDisplayName : item.pszId, pItem );
			pItem->deleteThis();
		}
	}
	else
	{
		// Safe fallback if dynamic sky catalog has not initialized yet
		KeyValues *pAuto = new KeyValues( "item", "value", "auto" );
		m_pComboSkyboxPreset->AddItem( "Auto (Dynamic Time-of-Day)", pAuto );
		pAuto->deleteThis();

		for ( int i = 0; i < (int)ARRAYSIZE( s_SkyProfileAliases ); i++ )
		{
			const char *pszSky = s_SkyProfileAliases[i].pszSkyBase;
			const SkyProfile_t &prof = SkyProfile_Get( s_SkyProfileAliases[i].iProfile );
			char szLabel[128];
			V_snprintf( szLabel, sizeof( szLabel ), "%s (%s)", pszSky, prof.pszName );
			KeyValues *pItem = new KeyValues( "item", "value", pszSky );
			m_pComboSkyboxPreset->AddItem( szLabel, pItem );
			pItem->deleteThis();
		}
	}

	const char *pszActive = ForwardPlusSky_GetActivePresetId();
	if ( !pszActive || !pszActive[0] )
		pszActive = r_forwardplus_sky_preset.GetString();
	SelectItemByValue( m_pComboSkyboxPreset, ( pszActive && pszActive[0] ) ? pszActive : "auto" );
	m_bRefreshing = bPrevRefreshing;
}

void CVGUILightEditor_Timecycle::UpdateForwardPlusControls()
{
	const bool bFPlus = ForwardPlus_IsEnabled();
	m_bLastForwardPlusUI = bFPlus;

	if ( m_pLabelSkyboxPreset ) m_pLabelSkyboxPreset->SetVisible( bFPlus );
	if ( m_pComboSkyboxPreset ) m_pComboSkyboxPreset->SetVisible( bFPlus );
	if ( m_pLabelShadingMode ) m_pLabelShadingMode->SetVisible( bFPlus );
	if ( m_pComboShadingMode ) m_pComboShadingMode->SetVisible( bFPlus );
	if ( m_pLabelShadowStyle ) m_pLabelShadowStyle->SetVisible( bFPlus );
	if ( m_pComboShadowStyle ) m_pComboShadowStyle->SetVisible( bFPlus );
	if ( m_pButtonRebakeGIPCC ) m_pButtonRebakeGIPCC->SetVisible( bFPlus );
	if ( m_pLabelBakeStatus ) m_pLabelBakeStatus->SetVisible( bFPlus );

	if ( bFPlus )
		PopulateSkyboxCombo();
}

void CVGUILightEditor_Timecycle::RefreshFromTimecycle()
{
	m_bRefreshing = true;

	CEnvTimecycle *pTimecycle = GetTimecycle();
	const bool bHasTimecycle = ( pTimecycle != NULL );
	m_pSliderTime->SetEnabled( bHasTimecycle );
	m_pComboTimeScale->SetEnabled( bHasTimecycle );

	const char *pszBestSpeed = "10";
	if ( bHasTimecycle )
	{
		float flBestDelta = FLT_MAX;
		for ( int i = 0; i < ARRAYSIZE( s_pszTimeScales ); i++ )
		{
			const float flCurrentSpeed = (float)atof( s_pszTimeScales[i] );
			const float flDelta = fabsf( flCurrentSpeed - pTimecycle->GetTimeScale() );
			if ( flDelta < flBestDelta )
			{
				flBestDelta = flDelta;
				pszBestSpeed = s_pszTimeScales[i];
			}
		}
	}
	SelectItemByValue( m_pComboTimeScale, pszBestSpeed );

	CEnvWeather *pWeather = GetWeatherEntity();
	const bool bWeatherActive = ( pWeather != NULL ) || GetWeatherSystem()->IsActive();
	const int iTarget = pWeather ? pWeather->GetTargetPreset() : GetWeatherSystem()->GetTargetPreset();
	SelectItemByValue( m_pComboWeatherPreset, GetWeatherPresetInfo( iTarget ).pszName );
	m_pCheckAutoWeather->SetSelected( pWeather ? pWeather->IsAutomatic() : false );
	m_pCheckAutoWeather->SetEnabled( pWeather != NULL );
	m_pComboWeatherPreset->SetEnabled( bWeatherActive );
	m_pButtonNextWeather->SetEnabled( pWeather != NULL );
	m_pButtonLightning->SetEnabled( bWeatherActive );

	const bool bEditorSupported =
		( GetDeferredManager() != NULL && GetDeferredManager()->IsDeferredRenderingEnabled() )
		|| ForwardPlus_IsEnabled();
	m_pButtonLightEditor->SetEnabled( bEditorSupported );

	if ( ForwardPlus_IsEnabled() )
	{
		PopulateSkyboxCombo();
		const char *pszActiveSky = ForwardPlusSky_GetActivePresetId();
		if ( !pszActiveSky || !pszActiveSky[0] )
			pszActiveSky = r_forwardplus_sky_preset.GetString();
		const char *pszSafeSky = ( pszActiveSky && pszActiveSky[0] ) ? pszActiveSky : "auto";
		SelectItemByValue( m_pComboSkyboxPreset, pszSafeSky );
		V_strncpy( m_szLastSkyboxPreset, pszSafeSky, sizeof( m_szLastSkyboxPreset ) );

		const int iShading = clamp( r_forwardplus_shading.GetInt(), 0, 2 );
		SelectItemByValue( m_pComboShadingMode, VarArgs( "%d", iShading ) );
		m_iLastShadingMode = iShading;

		ConVarRef csmStyle( "r_forwardplus_csm_style" );
		const int iShadowStyle = ( csmStyle.IsValid() && csmStyle.GetInt() != 0 ) ? 1 : 0;
		SelectItemByValue( m_pComboShadowStyle, iShadowStyle ? "1" : "0" );
		m_iLastShadowStyle = iShadowStyle;
	}

	m_bRefreshing = false;
}

void CVGUILightEditor_Timecycle::SetSliderTimeLabel( int iQuarterHours )
{
	const int iHour = ( iQuarterHours / 4 ) % 24;
	const int iMinute = ( iQuarterHours % 4 ) * 15;
	char szTime[16];
	Q_snprintf( szTime, sizeof( szTime ), "%02d:%02d", iQuarterHours >= TIME_STEPS ? 24 : iHour, iMinute );
	m_pLabelSliderTime->SetText( szTime );
}

void CVGUILightEditor_Timecycle::RefreshCurrentTimeDisplay()
{
	CEnvTimecycle *pTimecycle = GetTimecycle();
	const float flHours = pTimecycle ? pTimecycle->GetTimeOfDayHours() : ( ForwardPlus_IsEnabled() ? ForwardPlusSky_GetNativeMapHour() : 12.0f );

	int iHour = (int)floorf( flHours );
	float flMinutes = ( flHours - iHour ) * 60.0f;
	int iMinute = (int)floorf( flMinutes + 0.5f );

	if ( iMinute >= 60 )
	{
		iMinute = 0;
		iHour++;
	}

	while ( iHour < 0 )
		iHour += 24;
	while ( iHour >= 24 )
		iHour -= 24;

	if ( iHour == m_iLastDisplayedHour && iMinute == m_iLastDisplayedMinute )
		return;

	m_iLastDisplayedHour = iHour;
	m_iLastDisplayedMinute = iMinute;

	char szTime[16];
	Q_snprintf( szTime, sizeof( szTime ), "%02d:%02d", iHour, iMinute );
	m_pLabelCurrentTimeValue->SetText( szTime );

	// Follow the server clock only when user isn't dragging or waiting for a just-sent set_time command.
	if ( !m_bDraggingTime && m_iPendingQuarterHours < 0 && gpGlobals->realtime >= m_flIgnoreClockUntil )
	{
		const int iQuarter = clamp( (int)( flHours * 4.0f + 0.5f ), 0, TIME_STEPS );
		m_bRefreshing = true;
		m_pSliderTime->SetValue( iQuarter, false );
		m_bRefreshing = false;
		SetSliderTimeLabel( iQuarter );
	}
}

void CVGUILightEditor_Timecycle::RefreshWeatherDisplay()
{
	C_WeatherSystem *pSys = GetWeatherSystem();
	const int iTarget = pSys->GetTargetPreset();
	const float flBlend = pSys->GetTransitionProgress();
	const int iPercent = ( flBlend < 0.999f ) ? (int)( flBlend * 100.0f ) : 100;

	if ( iTarget == m_iLastWeatherTarget && iPercent == m_iLastWeatherPercent )
		return;

	if ( iTarget != m_iLastWeatherTarget && m_iLastWeatherTarget >= 0 )
	{
		m_bRefreshing = true;
		SelectItemByValue( m_pComboWeatherPreset, GetWeatherPresetInfo( iTarget ).pszName );
		CEnvWeather *pWeather = GetWeatherEntity();
		if ( pWeather )
			m_pCheckAutoWeather->SetSelected( pWeather->IsAutomatic() );
		m_bRefreshing = false;
	}

	m_iLastWeatherTarget = iTarget;
	m_iLastWeatherPercent = iPercent;

	const wchar_t *pwszTitle = g_pVGuiLocalize->Find( "#HL2RPM_TCE_WeatherNow" );
	const wchar_t *pwszName = g_pVGuiLocalize->Find( GetWeatherPresetInfo( iTarget ).pszDisplayName );
	wchar_t wszName[64];
	if ( !pwszName )
	{
		g_pVGuiLocalize->ConvertANSIToUnicode( GetWeatherPresetInfo( iTarget ).pszName, wszName, sizeof( wszName ) );
		pwszName = wszName;
	}

	wchar_t wszText[256];
	if ( !pSys->IsActive() )
		V_snwprintf( wszText, ARRAYSIZE( wszText ), L"%ls -", pwszTitle ? pwszTitle : L"Weather:" );
	else if ( iPercent < 100 )
		V_snwprintf( wszText, ARRAYSIZE( wszText ), L"%ls -> %ls (%d%%)", pwszTitle ? pwszTitle : L"Weather:", pwszName, iPercent );
	else
		V_snwprintf( wszText, ARRAYSIZE( wszText ), L"%ls %ls", pwszTitle ? pwszTitle : L"Weather:", pwszName );
	m_pLabelWeatherState->SetText( wszText );
}

void CVGUILightEditor_Timecycle::RefreshForwardPlusDisplay()
{
	if ( !ForwardPlus_IsEnabled() )
		return;

	// Sync shading mode combo if changed via console
	const int iShading = clamp( r_forwardplus_shading.GetInt(), 0, 2 );
	if ( iShading != m_iLastShadingMode && m_pComboShadingMode )
	{
		m_iLastShadingMode = iShading;
		m_bRefreshing = true;
		SelectItemByValue( m_pComboShadingMode, VarArgs( "%d", iShading ) );
		m_bRefreshing = false;
	}

	// Sync sun shadow style combo if changed via console
	{
		ConVarRef csmStyle( "r_forwardplus_csm_style" );
		const int iShadowStyle = ( csmStyle.IsValid() && csmStyle.GetInt() != 0 ) ? 1 : 0;
		if ( iShadowStyle != m_iLastShadowStyle && m_pComboShadowStyle )
		{
			m_iLastShadowStyle = iShadowStyle;
			m_bRefreshing = true;
			SelectItemByValue( m_pComboShadowStyle, iShadowStyle ? "1" : "0" );
			m_bRefreshing = false;
		}
	}

	// Sync skybox preset combo if changed via console or manifest reload
	if ( ForwardPlusSky_GetPresetCount() != m_iLastSkyboxCount )
		PopulateSkyboxCombo();

	const char *pszActiveSky = ForwardPlusSky_GetActivePresetId();
	if ( !pszActiveSky || !pszActiveSky[0] )
		pszActiveSky = r_forwardplus_sky_preset.GetString();
	const char *pszSafeSky = ( pszActiveSky && pszActiveSky[0] ) ? pszActiveSky : "auto";
	if ( Q_stricmp( pszSafeSky, m_szLastSkyboxPreset ) != 0 && m_pComboSkyboxPreset )
	{
		V_strncpy( m_szLastSkyboxPreset, pszSafeSky, sizeof( m_szLastSkyboxPreset ) );
		m_bRefreshing = true;
		SelectItemByValue( m_pComboSkyboxPreset, pszSafeSky );
		m_bRefreshing = false;
	}

	// Poll live GI & PCC bake progress
	const bool bRu = IsRussianTimecycleUI();
	float flFrac = 0.0f;
	char szRawStatus[160] = "";
	const bool bBaking = ForwardPlus_GetBakeProgress( &flFrac, szRawStatus, sizeof( szRawStatus ) );

	if ( bBaking != m_bWasBaking && m_pButtonRebakeGIPCC )
	{
		m_bWasBaking = bBaking;
		if ( bBaking )
			m_pButtonRebakeGIPCC->SetText( bRu ? L"\u041E\u0442\u043C\u0435\u043D\u0438\u0442\u044C \u0437\u0430\u043F\u0435\u043A\u0430\u043D\u0438\u0435" : L"Cancel GI / PCC Bake" );
		else
			m_pButtonRebakeGIPCC->SetText( bRu ? L"\u041F\u0435\u0440\u0435\u0437\u0430\u043F\u0435\u0447\u044C GI / PCC" : L"Rebake GI / PCC" );
	}

	char szDisplay[192];
	if ( bBaking )
	{
		const int iPct = clamp( (int)( flFrac * 100.0f + 0.5f ), 0, 100 );
		if ( szRawStatus[0] )
			V_snprintf( szDisplay, sizeof( szDisplay ), "[%d%%] %s", iPct, szRawStatus );
		else
			V_snprintf( szDisplay, sizeof( szDisplay ), "Baking GI & PCC... %d%%", iPct );
	}
	else
	{
		const ForwardPlus_GIGridInfo_t &gi = ForwardPlusGI_GetGridInfo();
		const int nProbes = ForwardPlus_GetPCCProbeCount();
		if ( ForwardPlusGI_IsBakedAndActive() && gi.bValid )
		{
			V_snprintf( szDisplay, sizeof( szDisplay ), "GI: %dx%dx%d | PCC: %d probes",
				gi.nDims[0], gi.nDims[1], gi.nDims[2], nProbes );
		}
		else
		{
			V_snprintf( szDisplay, sizeof( szDisplay ), "GI: unbaked (fallback) | PCC: %d probes", nProbes );
		}
	}

	if ( Q_strcmp( szDisplay, m_szLastBakeStatus ) != 0 && m_pLabelBakeStatus )
	{
		V_strncpy( m_szLastBakeStatus, szDisplay, sizeof( m_szLastBakeStatus ) );
		m_pLabelBakeStatus->SetText( szDisplay );
	}
}

void CVGUILightEditor_Timecycle::ApplySkyboxPreset()
{
	if ( !m_pComboSkyboxPreset )
		return;

	KeyValues *pData = m_pComboSkyboxPreset->GetActiveItemUserData();
	if ( !pData )
		return;

	const char *pszPreset = pData->GetString( "value", "auto" );
	V_strncpy( m_szLastSkyboxPreset, pszPreset, sizeof( m_szLastSkyboxPreset ) );
	r_forwardplus_sky_preset.SetValue( pszPreset );
	ForwardPlusSky_SetPreset( pszPreset );
}

void CVGUILightEditor_Timecycle::ApplyShadingMode()
{
	if ( !m_pComboShadingMode )
		return;

	KeyValues *pData = m_pComboShadingMode->GetActiveItemUserData();
	if ( !pData )
		return;

	const int iMode = clamp( atoi( pData->GetString( "value", "0" ) ), 0, 2 );
	m_iLastShadingMode = iMode;
	r_forwardplus_shading.SetValue( iMode );
}

void CVGUILightEditor_Timecycle::ApplyShadowStyle()
{
	if ( !m_pComboShadowStyle )
		return;

	KeyValues *pData = m_pComboShadowStyle->GetActiveItemUserData();
	if ( !pData )
		return;

	const int iStyle = atoi( pData->GetString( "value", "0" ) ) ? 1 : 0;
	m_iLastShadowStyle = iStyle;
	ConVarRef csmStyle( "r_forwardplus_csm_style" );
	if ( csmStyle.IsValid() )
		csmStyle.SetValue( iStyle );
}

void CVGUILightEditor_Timecycle::ApplyTimeOfDay( int iQuarterHours )
{
	// 24:00 (96) cleanly wraps to 00:00 (midnight) instead of jumping backward to 23:45.
	const float flHours = ( iQuarterHours >= TIME_STEPS ) ? 0.0f : ( clamp( iQuarterHours, 0, TIME_STEPS - 1 ) / 4.0f );
	engine->ClientCmd_Unrestricted( VarArgs( "sv_timecycle_set_time %.2f\n", flHours ) );
}

void CVGUILightEditor_Timecycle::ApplyTimeScale()
{
	KeyValues *pData = m_pComboTimeScale->GetActiveItemUserData();
	if ( pData == NULL )
		return;

	engine->ClientCmd_Unrestricted( VarArgs( "sv_timecycle_set_speed %s\n", pData->GetString( "value", "10" ) ) );
}

void CVGUILightEditor_Timecycle::ApplyWeather()
{
	KeyValues *pData = m_pComboWeatherPreset->GetActiveItemUserData();
	if ( pData == NULL )
		return;

	KeyValues *pTransition = m_pComboWeatherTransition->GetActiveItemUserData();
	const char *pszSeconds = pTransition ? pTransition->GetString( "value", "30" ) : "30";
	engine->ClientCmd_Unrestricted( VarArgs( "sv_weather %s %s\n", pData->GetString( "value", "fair" ), pszSeconds ) );
}

void CVGUILightEditor_Timecycle::SelectItemByValue( ComboBox *pCombo, const char *pszValue )
{
	if ( pCombo == NULL || pszValue == NULL )
		return;

	for ( int i = 0; i < pCombo->GetItemCount(); i++ )
	{
		const int iItemID = pCombo->GetItemIDFromRow( i );
		KeyValues *pData = pCombo->GetItemUserData( iItemID );
		if ( pData != NULL && !Q_stricmp( pData->GetString( "value", "" ), pszValue ) )
		{
			pCombo->SilentActivateItem( iItemID );
			return;
		}
	}

	pCombo->SilentActivateItemByRow( 0 );
}

// ---------------------------------------------------------------------------
// Unified single window instance (shared by standalone F1 and Light Editor)
// ---------------------------------------------------------------------------
static vgui::DHANDLE< CVGUILightEditor_Timecycle > s_hTimeWeatherPanel;

void TimeWeatherPanel_Open()
{
	if ( !engine->IsInGame() )
		return;

	if ( !s_hTimeWeatherPanel.Get() )
	{
		CVGUILightEditor_Timecycle *pPanel = new CVGUILightEditor_Timecycle( NULL );
		VPANEL hParent = enginevgui->GetPanel( PANEL_INGAMESCREENS );
		if ( !hParent )
			hParent = enginevgui->GetPanel( PANEL_CLIENTDLL );
		if ( hParent )
			pPanel->SetParent( hParent );
		else if ( g_pClientMode && g_pClientMode->GetViewport() )
			pPanel->SetParent( g_pClientMode->GetViewport() );
		s_hTimeWeatherPanel = pPanel;
	}

	CVGUILightEditor_Timecycle *pPanel = s_hTimeWeatherPanel.Get();
	pPanel->MakePopup( false, false );
	pPanel->SetKeyBoardInputEnabled( true );
	pPanel->SetMouseInputEnabled( true );
	pPanel->OpenEditor();
	vgui::surface()->SetCursor( vgui::dc_arrow );
}

void TimeWeatherPanel_Close()
{
	if ( s_hTimeWeatherPanel.Get() && s_hTimeWeatherPanel->IsVisible() )
		s_hTimeWeatherPanel->Close();
}

void TimeWeatherPanel_Toggle()
{
	if ( TimeWeatherPanel_IsVisible() )
		TimeWeatherPanel_Close();
	else
		TimeWeatherPanel_Open();
}

bool TimeWeatherPanel_IsVisible()
{
	return s_hTimeWeatherPanel.Get() && s_hTimeWeatherPanel->IsVisible();
}

VPANEL TimeWeatherPanel_GetVPanel()
{
	return s_hTimeWeatherPanel.Get() ? s_hTimeWeatherPanel->GetVPanel() : (VPANEL)0;
}

void TimeWeatherPanel_Destroy()
{
	if ( s_hTimeWeatherPanel.Get() )
		s_hTimeWeatherPanel->MarkForDeletion();
	s_hTimeWeatherPanel = NULL;
}
