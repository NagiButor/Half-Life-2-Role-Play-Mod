
#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/vgui/vgui_deferred.h"
#include "deferred/vgui/vgui_editor_timecycle.h"
#include "hl2rpm_forwardplus.h"

#include "clientmode.h"
#include "ienginevgui.h"
#include "collisionutils.h"
#include <vgui/IVGui.h>
#undef GetCursorPos
#include <vgui/IInput.h>
#include <vgui/ISurface.h>

#include "vgui_controls/Label.h"
#include "vgui_controls/RadioButton.h"
#include "vgui_controls/TextEntry.h"

#include "tier0/memdbgon.h"

using namespace vgui;

namespace
{
	const KeyCode kEditorHotkeyMap[] =
	{
		KEY_DELETE,
		KEY_X,
		KEY_C,
		KEY_V,
		KEY_B,
		KEY_F,
		KEY_L,
		KEY_LBRACKET,
		KEY_RBRACKET,
		KEY_Z,
		KEY_Y,
		KEY_D,
		KEY_A,
		KEY_F5,
	};
	const int kNumEditorHotkeys = ARRAYSIZE( kEditorHotkeyMap );
}

class CVGUILightEditor : public Panel
{
	DECLARE_CLASS_SIMPLE( CVGUILightEditor, Panel );

public:

	static void DestroyEditor();
	static void ToggleEditor();
	static void OpenEditor();
	static void CloseEditor();
	static bool IsEditorVisible();
	static VPANEL GetEditorPanel();
	static CVGUILightEditor *GetInstance();

	~CVGUILightEditor();

	void ApplySchemeSettings( IScheme *scheme );
	void PerformLayout();

	void OnMousePressed( MouseCode code );
	void OnMouseReleased( MouseCode code );
	void OnMouseCaptureLost();
	void OnMouseWheeled( int delta );

	void OnCursorMoved_Internal( int &x, int &y );
	void OnHotkeyPressed( KeyCode code, bool bCtrl, bool bShift );

	void OnThink();
	void Paint();

	MESSAGE_FUNC( OnEditGlobalLight, "EditGlobalLight" );
	MESSAGE_FUNC( OnEditTimecycleWeather, "EditTimecycleWeather" );
	MESSAGE_FUNC( OnToggleEditorProperties, "ToggleEditorProperties" );
	MESSAGE_FUNC( OnCloseEditor, "CloseEditor" );
	MESSAGE_FUNC_PARAMS( OnPropertiesChanged_Light, "PropertiesChanged_Light", pKV );
	MESSAGE_FUNC_PARAMS( OnEditorAction, "EditorAction", pKV );
	MESSAGE_FUNC( OnLightSelectionChangedFromChild, "LightSelectionChanged" );

	MESSAGE_FUNC( OnVmfPathChanged, "VmfPathChanged" )
	{
		UpdateStatusBar();
		PostActionSignal( new KeyValues( "FileLoaded" ) );
	}

	// Helpers used by deferred_editor_cmd automated verification.
	void ExecuteCommandAction( const char *pszAction, const char *pszArg = NULL );
	void NotifySelectionChanged( bool bAutoShowProps = false );
	CVGUILightEditor_Properties *GetPropsPanel() const { return m_pEditorProps; }
	CVGUILightEditor_Controls *GetControlsPanel() const { return m_pMainControls; }
	KeyValues *GetCurrentPropertiesTemplate() const { return m_pCurrentProperties; }
	void UpdateStatusBar();

private:

	void SyncVisibilityState( bool bVisible );
	bool IsPanelPartOfEditorUI( VPANEL panel ) const;
	bool IsTextEntryFocused();
	void HandleEscapeKey();
	void HandleViewportMousePressed( MouseCode code );
	void HandleViewportMouseReleased( MouseCode code );

	void StartDrag( int mode );
	void StopDrag();
	void GetDragBounds( int *pi2_min, int *pi2_max );

	CVGUILightEditor( VPANEL pParent );

	CLightingEditor *m_pEditorSystem;

	enum
	{
		EDITORDRAG_NONE = 0,
		EDITORDRAG_VIEW,
		EDITORDRAG_TRANSLATE,
		EDITORDRAG_ROTATE,
		EDITORDRAG_SELECT,
	};

	int m_iDragMode;
	int m_iLastMouse_x, m_iLastMouse_y;
	int m_iDragStartPos[2];
	int m_iLastCursor[2];

	bool m_bDragSelectArmed;
	bool m_bDragDidTransform;
	bool m_bDragPushedUndo;
	bool m_bDragStartedOnScreenAxis;
	bool m_bMouseDownState[2];
	bool m_bEscLast;
	bool m_bKeyLast[kNumEditorHotkeys];

	Vector m_vecLastDragWorldPos;
	Vector m_vecUnsnappedMoveAccum;
	float m_flUnsnappedRotDegAccum;

	Vector GetDragWorldPos( int x, int y, bool &bValidOut );
	bool ActivateEditorInteractionMode( CLightingEditor::EDITORINTERACTION_MODE mode );

	CVGUILightEditor_Properties *m_pEditorProps;
	CVGUILightEditor_Controls *m_pMainControls;
	KeyValues *m_pCurrentProperties;

	Label *m_pStatusLabel;
	Label *m_pHintLabel;
	Label *m_pToastLabel;
	float m_flNextStatusRefresh;
};

static CVGUILightEditor *g_EditorInstance = NULL;

bool DeferredLightEditor_IsVisible()
{
	return CVGUILightEditor::IsEditorVisible();
}

void DeferredLightEditor_Open()
{
	CVGUILightEditor::OpenEditor();
}

CVGUILightEditor *CVGUILightEditor::GetInstance()
{
	return g_EditorInstance;
}

void CVGUILightEditor::DestroyEditor()
{
	if ( g_EditorInstance )
		g_EditorInstance->MarkForDeletion();
	g_EditorInstance = NULL;
}

void CVGUILightEditor::OpenEditor()
{
	if ( !IsEditorVisible() )
		ToggleEditor();
}

void CVGUILightEditor::CloseEditor()
{
	if ( IsEditorVisible() )
		ToggleEditor();
}

void CVGUILightEditor::ToggleEditor()
{
	const bool bWillOpen = ( g_EditorInstance == NULL ) || !g_EditorInstance->IsVisible();
	if ( bWillOpen )
	{
		if ( !engine->IsInGame() )
		{
			Warning( "LightEditor: must be in a map to open the deferred light editor.\n" );
			return;
		}
		const bool bRendererSupported =
			( GetDeferredManager() != NULL && GetDeferredManager()->IsDeferredRenderingEnabled() )
			|| ForwardPlus_IsEnabled();
		if ( !bRendererSupported )
		{
			Warning( "LightEditor: requires Deferred (r_deferred 1) or Forward+ (r_forwardplus 1) mode.\n" );
			return;
		}
		if ( !GetLightingEditor()->IsLightingEditorAllowed() )
		{
			Warning( "LightEditor: requires sv_cheats 1 in multiplayer sessions.\n" );
			return;
		}

		TimeWeatherPanel_Close();
	}

	if ( g_EditorInstance == NULL )
	{
		VPANEL editorParent = enginevgui->GetPanel( PANEL_INGAMESCREENS );
		if ( !editorParent )
			editorParent = enginevgui->GetPanel( PANEL_CLIENTDLL );
		if ( !editorParent )
			editorParent = enginevgui->GetPanel( PANEL_GAMEDLL );
		if ( !editorParent )
			return;

		g_EditorInstance = new CVGUILightEditor( editorParent );
		g_EditorInstance->MakeReadyForUse();
	}

	g_EditorInstance->SyncVisibilityState( bWillOpen );

	GetLightingEditor()->AbortEditorMovement( true );
	GetLightingEditor()->SetEditorActive( bWillOpen, true, true );

	if ( bWillOpen )
	{
		if ( g_EditorInstance->m_pMainControls )
			g_EditorInstance->m_pMainControls->SyncEditorState( true );
		g_EditorInstance->UpdateStatusBar();
	}
}

void CVGUILightEditor::SyncVisibilityState( bool bVisible )
{
	StopDrag();
	m_bMouseDownState[0] = false;
	m_bMouseDownState[1] = false;
	m_bEscLast = input() ? input()->IsKeyDown( KEY_ESCAPE ) : false;
	memset( m_bKeyLast, 0, sizeof( m_bKeyLast ) );
	if ( input() )
		input()->GetCursorPos( m_iLastCursor[0], m_iLastCursor[1] );

	if ( bVisible )
	{
		SetVisible( true );
		SetMouseInputEnabled( true );
		SetKeyBoardInputEnabled( true );

		if ( m_pMainControls )
		{
			m_pMainControls->SyncEditorState( true );
			m_pMainControls->MakePopup( false, false );
			m_pMainControls->SetMouseInputEnabled( true );
			m_pMainControls->SetKeyBoardInputEnabled( true );
			m_pMainControls->SetVisible( true );
			m_pMainControls->Activate();
			m_pMainControls->MoveToFront();

			const bool bIsDeferred = ( GetDeferredManager() != NULL && GetDeferredManager()->IsDeferredRenderingEnabled() );
			if ( Panel *pDbgBox = m_pMainControls->FindChildByName( "cboxdbg" ) )
				pDbgBox->SetEnabled( bIsDeferred );
		}
		vgui::surface()->SetCursor( vgui::dc_arrow );
	}
	else
	{
		if ( m_pMainControls )
		{
			m_pMainControls->SyncEditorState( false );
			m_pMainControls->SetVisible( false );
		}
		if ( m_pEditorProps )
			m_pEditorProps->SetVisible( false );
		TimeWeatherPanel_Close();

		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetVisible( false );

		if ( input() )
		{
			input()->SetMouseCapture( (VPANEL)0 );
			input()->SetMouseFocus( (VPANEL)0 );
			input()->SetCursorOveride( dc_user );
		}
	}
}

bool CVGUILightEditor::IsPanelPartOfEditorUI( VPANEL panel ) const
{
	if ( !panel || panel == GetVPanel() )
		return false;

	if ( ipanel()->HasParent( panel, GetVPanel() ) )
		return true;

	if ( m_pMainControls && m_pMainControls->IsVisible() )
	{
		VPANEL h = m_pMainControls->GetVPanel();
		if ( panel == h || ipanel()->HasParent( panel, h ) )
			return true;
	}
	if ( m_pEditorProps && m_pEditorProps->IsVisible() )
	{
		VPANEL h = m_pEditorProps->GetVPanel();
		if ( panel == h || ipanel()->HasParent( panel, h ) )
			return true;
	}
	if ( TimeWeatherPanel_IsVisible() )
	{
		VPANEL h = TimeWeatherPanel_GetVPanel();
		if ( h && ( panel == h || ipanel()->HasParent( panel, h ) ) )
			return true;
	}
	return false;
}

bool CVGUILightEditor::IsTextEntryFocused()
{
	if ( !input() )
		return false;
	VPANEL hFocus = input()->GetFocus();
	if ( !hFocus )
		return false;
	Panel *pFocused = ipanel()->GetPanel( hFocus, GetModuleName() );
	return ( dynamic_cast<TextEntry*>( pFocused ) != NULL );
}

bool CVGUILightEditor::IsEditorVisible()
{
	return g_EditorInstance != NULL && g_EditorInstance->IsVisible();
}

VPANEL CVGUILightEditor::GetEditorPanel()
{
	return ( g_EditorInstance != NULL ) ? g_EditorInstance->GetVPanel() : (VPANEL)0;
}

CVGUILightEditor::CVGUILightEditor( VPANEL pParent )
	: BaseClass( NULL, "LightEditorRoot" )
	, m_pEditorSystem( GetLightingEditor() )
	, m_pEditorProps( NULL )
	, m_pMainControls( NULL )
	, m_pCurrentProperties( NULL )
	, m_pStatusLabel( NULL )
	, m_pHintLabel( NULL )
	, m_pToastLabel( NULL )
{
	SetParent( pParent );
	SetConsoleStylePanel( true );
	SetMouseInputEnabled( true );
	SetKeyBoardInputEnabled( true );

	m_pEditorSystem = GetLightingEditor();

	m_iDragMode = EDITORDRAG_NONE;
	m_bDragSelectArmed = false;
	m_bDragDidTransform = false;
	m_bDragPushedUndo = false;
	m_bDragStartedOnScreenAxis = false;
	m_bMouseDownState[0] = false;
	m_bMouseDownState[1] = false;
	m_bEscLast = false;
	memset( m_bKeyLast, 0, sizeof( m_bKeyLast ) );
	m_iLastMouse_x = 0;
	m_iLastMouse_y = 0;
	m_iDragStartPos[0] = 0;
	m_iDragStartPos[1] = 0;
	m_iLastCursor[0] = 0;
	m_iLastCursor[1] = 0;
	m_vecLastDragWorldPos.Init();
	m_vecUnsnappedMoveAccum.Init();
	m_flUnsnappedRotDegAccum = 0.0f;
	m_flNextStatusRefresh = 0.0f;

	m_pStatusLabel = new Label( this, "status_left", "" );
	m_pHintLabel = new Label( this, "status_right", "RMB+WASD/QE Fly | Wheel Speed | Ctrl+Z/Y Undo | Ctrl+D Dup | L Aim | F Focus | [/] Cycle | Esc Back" );
	m_pToastLabel = new Label( this, "status_toast", "" );

	m_pMainControls = new CVGUILightEditor_Controls( this );
	m_pMainControls->Activate();
	m_pMainControls->AddActionSignalTarget( this );
	GetLightingEditor()->SetEditorInteractionMode( CLightingEditor::EDITORINTERACTION_SELECT );
	GetLightingEditor()->SetEditorActive( true, true, false );

	m_pEditorProps = new CVGUILightEditor_Properties( this );
	m_pEditorProps->AddActionSignalTarget( this );
	AddActionSignalTarget( m_pEditorProps );

	m_pCurrentProperties = NULL;
	m_pEditorProps->SendPropertiesToRoot();
	UpdateStatusBar();
}

CVGUILightEditor::~CVGUILightEditor()
{
	if ( m_pCurrentProperties != NULL )
		m_pCurrentProperties->deleteThis();
}

void CVGUILightEditor::UpdateStatusBar()
{
	if ( !m_pStatusLabel || !m_pEditorSystem )
		return;

	const char *pszPath = m_pEditorSystem->GetCurrentVmfPath();
	char szFile[MAX_PATH] = "No VMF";
	if ( pszPath && *pszPath )
		Q_strncpy( szFile, Q_UnqualifiedFileName( pszPath ), sizeof( szFile ) );

	static const char *s_pszTools[] = { "Select", "Add", "Translate", "Rotate" };
	const int iMode = clamp( (int)m_pEditorSystem->GetEditorInteractionMode(), 0, ARRAYSIZE( s_pszTools ) - 1 );

	char szSnap[32];
	if ( m_pEditorSystem->GetGridSnap() > 0 )
		Q_snprintf( szSnap, sizeof( szSnap ), "%du", m_pEditorSystem->GetGridSnap() );
	else
		Q_strncpy( szSnap, "Off", sizeof( szSnap ) );

	if ( m_pEditorSystem->GetAngleSnap() > 0.0f )
		Q_strcat( szSnap, VarArgs( "/%.0fd", m_pEditorSystem->GetAngleSnap() ), sizeof( szSnap ) );

	m_pStatusLabel->SetText( VarArgs( " %s%s  |  Lights: %d  |  Sel: %d  |  Tool: %s  |  Snap: %s  |  Cam: %.0f u/s  |  Undo: %d/%d",
		szFile,
		m_pEditorSystem->HasUnsavedChanges() ? "*" : "",
		m_pEditorSystem->GetNumLights(),
		m_pEditorSystem->GetNumSelected(),
		s_pszTools[iMode],
		szSnap,
		m_pEditorSystem->GetEffectiveFlySpeed(),
		m_pEditorSystem->GetUndoCount(),
		m_pEditorSystem->GetRedoCount() ) );

	if ( m_pMainControls )
		m_pMainControls->RefreshActionButtons();
}

void CVGUILightEditor::NotifySelectionChanged( bool bAutoShowProps )
{
	if ( m_pEditorProps )
		m_pEditorProps->RefreshFromSelection( bAutoShowProps );
	UpdateStatusBar();
}

void CVGUILightEditor::OnLightSelectionChangedFromChild()
{
	NotifySelectionChanged( false );
}

void CVGUILightEditor::OnEditGlobalLight()
{
	const bool bRendererSupported =
		( GetDeferredManager() != NULL && GetDeferredManager()->IsDeferredRenderingEnabled() )
		|| ForwardPlus_IsEnabled();
	if ( !bRendererSupported )
		return;
	GetLightingEditor()->EnsureKVGlobalLight();
	GetLightingEditor()->SetEditorActive( true, true, true );
	m_pEditorProps->OnRequestPropertyLayout( CVGUILightEditor_Properties::PROPERTYMODE_GLOBAL );
	m_pEditorProps->Activate();
}

void CVGUILightEditor::OnEditTimecycleWeather()
{
	// Unified single instance (no duplicate window!).
	TimeWeatherPanel_Open();
}

void CVGUILightEditor::OnToggleEditorProperties()
{
	if ( m_pEditorProps->IsVisible() )
		m_pEditorProps->Close();
	else
	{
		if ( m_pEditorProps->GetPropertyMode() == CVGUILightEditor_Properties::PROPERTYMODE_GLOBAL &&
			m_pEditorSystem->IsAnythingSelected() )
			m_pEditorProps->RefreshFromSelection( false );
		m_pEditorProps->Activate();
	}
}

void CVGUILightEditor::OnCloseEditor()
{
	if ( IsEditorVisible() )
		ToggleEditor();
}

void CVGUILightEditor::OnEditorAction( KeyValues *pKV )
{
	if ( !pKV )
		return;
	ExecuteCommandAction( pKV->GetString( "action", "" ), pKV->GetString( "preset", "" ) );
}

void CVGUILightEditor::ExecuteCommandAction( const char *pszAction, const char *pszArg )
{
	if ( !pszAction || !*pszAction || !m_pEditorSystem )
		return;

	if ( !Q_stricmp( pszAction, "editor_duplicate" ) )
	{
		if ( m_pEditorSystem->DuplicateSelectedLights() > 0 )
			NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszAction, "editor_delete" ) )
	{
		if ( m_pEditorSystem->IsAnythingSelected() )
		{
			m_pEditorSystem->DeleteSelectedLights();
			NotifySelectionChanged( false );
		}
	}
	else if ( !Q_stricmp( pszAction, "editor_undo" ) )
	{
		if ( m_pEditorSystem->Undo() )
			NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszAction, "editor_redo" ) )
	{
		if ( m_pEditorSystem->Redo() )
			NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszAction, "editor_aim" ) )
	{
		if ( m_pEditorSystem->AimSelectedAtCrosshair() )
			NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszAction, "editor_matchcam" ) )
	{
		if ( m_pEditorSystem->MatchSelectedToCamera() )
			NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszAction, "editor_focus" ) )
	{
		m_pEditorSystem->FocusCameraOnSelection();
		UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszAction, "editor_place_crosshair" ) )
	{
		m_pEditorSystem->AddLightAtCrosshair( m_pCurrentProperties );
		NotifySelectionChanged( true );
	}
	else if ( !Q_stricmp( pszAction, "editor_prev" ) )
	{
		if ( m_pEditorSystem->CycleSelection( -1 ) )
			NotifySelectionChanged( true );
	}
	else if ( !Q_stricmp( pszAction, "editor_next" ) )
	{
		if ( m_pEditorSystem->CycleSelection( +1 ) )
			NotifySelectionChanged( true );
	}
	else if ( !Q_stricmp( pszAction, "editor_apply_preset" ) )
	{
		if ( m_pEditorSystem->ApplyPresetToSelection( pszArg, true ) )
			NotifySelectionChanged( true );
	}
}

void CVGUILightEditor::ApplySchemeSettings( IScheme *scheme )
{
	BaseClass::ApplySchemeSettings( scheme );
	MakeReadyForUse();
	SetPaintBackgroundEnabled( false );
	SetMouseInputEnabled( true );
	SetKeyBoardInputEnabled( true );

	auto SetupOverlayLabel = []( Label *pLbl, Color fg, Label::Alignment align )
	{
		if ( !pLbl )
			return;
		pLbl->SetMouseInputEnabled( false );
		pLbl->SetKeyBoardInputEnabled( false );
		pLbl->SetProportional( false );
		pLbl->SetFgColor( fg );
		pLbl->SetPaintBackgroundEnabled( false );
		pLbl->SetContentAlignment( align );
	};

	SetupOverlayLabel( m_pStatusLabel, Color( 232, 238, 245, 255 ), Label::a_west );
	SetupOverlayLabel( m_pHintLabel, Color( 170, 185, 205, 235 ), Label::a_east );
	SetupOverlayLabel( m_pToastLabel, Color( 255, 248, 210, 255 ), Label::a_center );
}

void CVGUILightEditor::PerformLayout()
{
	BaseClass::PerformLayout();

	int w = 1920, h = 1080;
	engine->GetScreenSize( w, h );
	SetBounds( 0, 0, w, h );

	const int kBarH = 24;
	const int iSplit = Max( 420, (int)( w * 0.52f ) );
	if ( m_pStatusLabel )
		m_pStatusLabel->SetBounds( 6, h - kBarH, iSplit, kBarH );
	if ( m_pHintLabel )
		m_pHintLabel->SetBounds( iSplit + 6, h - kBarH, Max( 100, w - iSplit - 16 ), kBarH );

	const int kToastW = Min( 620, w - 40 );
	if ( m_pToastLabel )
		m_pToastLabel->SetBounds( ( w - kToastW ) / 2, h - kBarH - 34, kToastW, 24 );
}

void CVGUILightEditor::OnMousePressed( MouseCode code )
{
	if ( m_pEditorSystem->IsEditorActive() )
		HandleViewportMousePressed( code );
}

void CVGUILightEditor::OnMouseReleased( MouseCode code )
{
	HandleViewportMouseReleased( code );
}

void CVGUILightEditor::OnMouseWheeled( int delta )
{
	if ( m_pEditorSystem && m_pEditorSystem->IsEditorActive() && delta != 0 )
	{
		m_pEditorSystem->AdjustFlySpeedScale( delta );
		UpdateStatusBar();
	}
}

void CVGUILightEditor::HandleViewportMousePressed( MouseCode code )
{
	if ( !m_pEditorSystem->IsEditorActive() )
		return;

	const int idx = ( code == MOUSE_LEFT ) ? 0 : ( ( code == MOUSE_RIGHT ) ? 1 : -1 );
	if ( idx >= 0 )
	{
		if ( m_bMouseDownState[idx] )
			return;
		m_bMouseDownState[idx] = true;
	}

	StopDrag();

	if ( code == MOUSE_RIGHT )
	{
		Panel *pFocused = ipanel()->GetPanel( input()->GetFocus(), GetModuleName() );
		if ( pFocused && pFocused->GetParent() )
			pFocused->GetParent()->RequestFocus();

		input()->SetMouseCapture( GetVPanel() );
		StartDrag( EDITORDRAG_VIEW );

		m_iLastMouse_x = GetWide() / 2;
		m_iLastMouse_y = GetTall() / 2;
		input()->SetCursorPos( m_iLastMouse_x, m_iLastMouse_y );
		input()->SetCursorOveride( dc_none );
	}
	else if ( code == MOUSE_LEFT )
	{
		// Clear focus from any active TextEntry when clicking inside the 3D viewport.
		if ( IsTextEntryFocused() )
			RequestFocus();

		int mx = 0, my = 0;
		input()->GetCursorPos( mx, my );

		switch ( m_pEditorSystem->GetEditorInteractionMode() )
		{
		case CLightingEditor::EDITORINTERACTION_SELECT:
			m_iDragStartPos[0] = mx;
			m_iDragStartPos[1] = my;
			m_bDragSelectArmed = true;
			break;

		case CLightingEditor::EDITORINTERACTION_ADD:
			m_pEditorSystem->AddLightFromScreen( mx, my, m_pCurrentProperties );
			NotifySelectionChanged( true );
			break;

		case CLightingEditor::EDITORINTERACTION_TRANSLATE:
			{
				const CLightingEditor::EDITOR_SELECTEDAXIS axis = m_pEditorSystem->GetCurrentSelectedAxis();
				if ( axis != CLightingEditor::EDITORAXIS_NONE )
				{
					StartDrag( EDITORDRAG_TRANSLATE );
					m_bDragStartedOnScreenAxis = ( axis == CLightingEditor::EDITORAXIS_SCREEN );
					bool bValid = false;
					m_vecLastDragWorldPos = GetDragWorldPos( mx, my, bValid );
					if ( !bValid )
						m_vecLastDragWorldPos = m_pEditorSystem->GetSelectionCenter();
					m_vecUnsnappedMoveAccum.Init();
				}
				else
				{
					// Nothing selected: allow clicking a light directly even in Translate mode.
					const bool bShift = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
					const bool bCtrl = input()->IsKeyDown( KEY_LCONTROL ) || input()->IsKeyDown( KEY_RCONTROL );
					if ( m_pEditorSystem->SelectLight( mx, my, bShift, bCtrl ) )
						NotifySelectionChanged( true );
				}
			}
			break;

		case CLightingEditor::EDITORINTERACTION_ROTATE:
			{
				const CLightingEditor::EDITOR_SELECTEDAXIS axis = m_pEditorSystem->GetCurrentSelectedAxis();
				if ( axis != CLightingEditor::EDITORAXIS_NONE && axis < CLightingEditor::EDITORAXIS_FIRST_PLANE )
				{
					StartDrag( EDITORDRAG_ROTATE );
					m_bDragStartedOnScreenAxis = ( axis == CLightingEditor::EDITORAXIS_SCREEN );
					bool bValid = false;
					m_vecLastDragWorldPos = GetDragWorldPos( mx, my, bValid );
					if ( !bValid )
						m_vecLastDragWorldPos = m_pEditorSystem->GetSelectionCenter();
					m_flUnsnappedRotDegAccum = 0.0f;
					m_pEditorSystem->SetSelectionCenterLocked( true );
				}
				else
				{
					const bool bShift = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
					const bool bCtrl = input()->IsKeyDown( KEY_LCONTROL ) || input()->IsKeyDown( KEY_RCONTROL );
					if ( m_pEditorSystem->SelectLight( mx, my, bShift, bCtrl ) )
						NotifySelectionChanged( true );
				}
			}
			break;

		default:
			break;
		}
	}
}

void CVGUILightEditor::HandleViewportMouseReleased( MouseCode code )
{
	const int idx = ( code == MOUSE_LEFT ) ? 0 : ( ( code == MOUSE_RIGHT ) ? 1 : -1 );
	if ( idx >= 0 )
	{
		if ( !m_bMouseDownState[idx] && m_iDragMode == EDITORDRAG_NONE && !m_bDragSelectArmed )
			return;
		m_bMouseDownState[idx] = false;
	}

	const int iPrevDrag = m_iDragMode;
	const bool bDidTransform = m_bDragDidTransform;
	const bool bStartedScreenAxis = m_bDragStartedOnScreenAxis;
	const int startX = m_iDragStartPos[0];
	const int startY = m_iDragStartPos[1];

	bool bDoLightUpdate = ( code == MOUSE_LEFT && bDidTransform &&
		( iPrevDrag == EDITORDRAG_TRANSLATE || iPrevDrag == EDITORDRAG_ROTATE ) );

	StopDrag();

	if ( code == MOUSE_LEFT && m_pEditorSystem->IsEditorActive() )
	{
		int mx = 0, my = 0;
		input()->GetCursorPos( mx, my );

		const bool bShift = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
		const bool bCtrl = input()->IsKeyDown( KEY_LCONTROL ) || input()->IsKeyDown( KEY_RCONTROL );
		const CLightingEditor::EDITORINTERACTION_MODE mode = m_pEditorSystem->GetEditorInteractionMode();

		if ( mode == CLightingEditor::EDITORINTERACTION_SELECT )
		{
			if ( iPrevDrag == EDITORDRAG_SELECT )
			{
				int dragMin[2], dragMax[2];
				dragMin[0] = Min( mx, startX );
				dragMin[1] = Min( my, startY );
				dragMax[0] = Max( mx, startX );
				dragMax[1] = Max( my, startY );
				if ( m_pEditorSystem->SelectLights( dragMin, dragMax, bShift, bCtrl ) )
					bDoLightUpdate = true;
			}
			else if ( m_pEditorSystem->SelectLight( mx, my, bShift, bCtrl ) )
			{
				bDoLightUpdate = true;
			}
		}
		else if ( ( mode == CLightingEditor::EDITORINTERACTION_TRANSLATE || mode == CLightingEditor::EDITORINTERACTION_ROTATE ) &&
			bStartedScreenAxis && !bDidTransform &&
			abs( mx - startX ) < 5 && abs( my - startY ) < 5 )
		{
			// Short click off explicit gizmo axes selects another light cleanly!
			if ( m_pEditorSystem->SelectLight( mx, my, bShift, bCtrl ) )
				bDoLightUpdate = true;
		}
	}

	if ( bDoLightUpdate )
		NotifySelectionChanged( m_pEditorSystem->IsAnythingSelected() );
	else
		UpdateStatusBar();
}

void CVGUILightEditor::OnMouseCaptureLost()
{
	m_bMouseDownState[0] = false;
	m_bMouseDownState[1] = false;
	const bool bHadTransform = m_bDragDidTransform;
	StopDrag();
	if ( bHadTransform )
		NotifySelectionChanged( false );
	BaseClass::OnMouseCaptureLost();
}

// Bounded, degenerate-safe ray/plane & ray/ray drag projection (prevents +/-56,755u teleports!).
Vector CVGUILightEditor::GetDragWorldPos( int x, int y, bool &bValidOut )
{
	bValidOut = false;
	if ( !m_pEditorSystem->IsAnythingSelected() )
		return m_vecLastDragWorldPos;

	const Vector picker = m_pEditorSystem->GetPickingRay( x, y );
	const Vector viewOrigin = m_pEditorSystem->GetViewOrigin();
	const Vector center = m_pEditorSystem->GetSelectionCenter();
	const QAngle orientation = m_pEditorSystem->GetSelectionOrientation();

	const float flCamDist = ( center - viewOrigin ).Length();
	const float flMaxRayDist = Max( flCamDist * 8.0f, 4096.0f );

	Vector viewFwd;
	AngleVectors( m_pEditorSystem->GetViewAngles(), &viewFwd );

	const CLightingEditor::EDITOR_SELECTEDAXIS axis = m_pEditorSystem->GetCurrentSelectedAxis();
	if ( axis < CLightingEditor::EDITORAXIS_FIRST || axis >= CLightingEditor::EDITORAXIS_COUNT )
		return m_vecLastDragWorldPos;

	switch ( m_iDragMode )
	{
	case EDITORDRAG_TRANSLATE:
		{
			const bool bMoveScreen = ( axis == CLightingEditor::EDITORAXIS_SCREEN );
			const bool bMovePlane = ( axis >= CLightingEditor::EDITORAXIS_FIRST_PLANE );

			if ( bMovePlane || bMoveScreen )
			{
				static const Vector normals[3] = {
					Vector( 0, 0, 1 ),
					Vector( 0, 1, 0 ),
					Vector( 1, 0, 0 ),
				};

				const Vector planeNormal = bMoveScreen ? viewFwd : normals[axis - CLightingEditor::EDITORAXIS_FIRST_PLANE];
				const float denom = DotProduct( picker, planeNormal );
				if ( fabsf( denom ) < 0.05f )
					return m_vecLastDragWorldPos;

				const float flDist = DotProduct( center - viewOrigin, planeNormal ) / denom;
				if ( flDist <= 1.0f || flDist > flMaxRayDist || !IsFinite( flDist ) )
					return m_vecLastDragWorldPos;

				bValidOut = true;
				return viewOrigin + picker * flDist;
			}
			else
			{
				Vector direction( vec3_origin );
				direction[axis - CLightingEditor::EDITORAXIS_FIRST] = 1.0f;

				const Vector cross = picker.Cross( direction );
				if ( cross.LengthSqr() < 1e-4f )
					return m_vecLastDragWorldPos;

				Ray_t pickingRay, axisRay;
				pickingRay.Init( viewOrigin, viewOrigin + picker * flMaxRayDist );
				axisRay.Init( center, center + direction );

				float t = 0.0f, s = 0.0f;
				IntersectRayWithRay( pickingRay, axisRay, t, s );
				if ( t <= 1.0f || t > flMaxRayDist || fabsf( s ) > flMaxRayDist || !IsFinite( s ) )
					return m_vecLastDragWorldPos;

				bValidOut = true;
				return center + direction * s;
			}
		}

	case EDITORDRAG_ROTATE:
		{
			Vector normals[4];
			AngleVectors( orientation, &normals[2], &normals[0], &normals[1] );
			normals[3] = viewOrigin - center;
			if ( normals[3].LengthSqr() < 1e-4f )
				normals[3] = -viewFwd;
			else
				normals[3].NormalizeInPlace();

			const int iAxis = axis - CLightingEditor::EDITORAXIS_FIRST;
			if ( iAxis < 0 || iAxis >= 4 )
				return m_vecLastDragWorldPos;

			const Vector &planeNormal = normals[iAxis];
			const float denom = DotProduct( picker, planeNormal );
			if ( fabsf( denom ) < 0.05f )
				return m_vecLastDragWorldPos;

			const float t = DotProduct( center - viewOrigin, planeNormal ) / denom;
			if ( t <= 1.0f || t > flMaxRayDist || !IsFinite( t ) )
				return m_vecLastDragWorldPos;

			bValidOut = true;
			return viewOrigin + picker * t;
		}

	default:
		return m_vecLastDragWorldPos;
	}
}

void CVGUILightEditor::GetDragBounds( int *pi2_min, int *pi2_max )
{
	int iCurPos[2] = { 0, 0 };
	input()->GetCursorPos( iCurPos[0], iCurPos[1] );
	pi2_min[0] = Min( iCurPos[0], m_iDragStartPos[0] );
	pi2_min[1] = Min( iCurPos[1], m_iDragStartPos[1] );
	pi2_max[0] = Max( iCurPos[0], m_iDragStartPos[0] );
	pi2_max[1] = Max( iCurPos[1], m_iDragStartPos[1] );
}

void CVGUILightEditor::StartDrag( int mode )
{
	m_iDragMode = mode;
	m_bDragDidTransform = false;
	m_bDragPushedUndo = false;
	m_bDragStartedOnScreenAxis = false;
	input()->SetMouseCapture( GetVPanel() );
	input()->GetCursorPos( m_iDragStartPos[0], m_iDragStartPos[1] );
}

void CVGUILightEditor::StopDrag()
{
	m_bDragSelectArmed = false;

	if ( m_iDragMode == EDITORDRAG_NONE )
		return;

	const bool bView = ( m_iDragMode == EDITORDRAG_VIEW );
	if ( m_bDragPushedUndo )
	{
		m_pEditorSystem->EndContinuousEdit();
		m_bDragPushedUndo = false;
	}

	if ( input()->GetMouseCapture() == GetVPanel() )
		input()->SetMouseCapture( 0 );

	m_iDragMode = EDITORDRAG_NONE;
	m_bDragDidTransform = false;
	m_bDragStartedOnScreenAxis = false;

	if ( bView )
	{
		m_pEditorSystem->AbortEditorMovement( false );
		input()->SetCursorPos( m_iDragStartPos[0], m_iDragStartPos[1] );
	}

	input()->SetCursorOveride( dc_user );
	m_pEditorSystem->SetSelectionCenterLocked( false );
}

void CVGUILightEditor::OnCursorMoved_Internal( int &x, int &y )
{
	const float delta_x = (float)( x - m_iLastMouse_x );
	const float delta_y = (float)( y - m_iLastMouse_y );
	bool bShouldReset = false;

	if ( m_bDragSelectArmed )
	{
		if ( abs( x - m_iDragStartPos[0] ) >= 6 || abs( y - m_iDragStartPos[1] ) >= 6 )
		{
			m_bDragSelectArmed = false;
			int iSavedStart[2] = { m_iDragStartPos[0], m_iDragStartPos[1] };
			StartDrag( EDITORDRAG_SELECT );
			m_iDragStartPos[0] = iSavedStart[0];
			m_iDragStartPos[1] = iSavedStart[1];
		}
	}

	switch ( m_iDragMode )
	{
	default:
		m_pEditorSystem->UpdateCurrentSelectedAxis( x, y );
		break;

	case EDITORDRAG_VIEW:
		{
			QAngle angles;
			m_pEditorSystem->GetEditorView( NULL, &angles );
			normalizeAngles( angles );

			static ConVarRef cvarSens( "sensitivity" );
			const float flSens = cvarSens.IsValid() ? clamp( cvarSens.GetFloat() * 0.12f, 0.05f, 1.5f ) : 0.35f;
			angles.x = clamp( angles.x + delta_y * flSens, -89.0f, 89.0f );
			angles.y = AngleNormalize( angles.y - delta_x * flSens );

			m_pEditorSystem->SetEditorView( NULL, &angles );
			bShouldReset = true;
		}
		break;

	case EDITORDRAG_TRANSLATE:
	case EDITORDRAG_ROTATE:
		{
			// Require a small deadzone on screen-axis drag so short clicks can re-select lights cleanly.
			if ( m_bDragStartedOnScreenAxis && !m_bDragDidTransform &&
				abs( x - m_iDragStartPos[0] ) < 5 && abs( y - m_iDragStartPos[1] ) < 5 )
			{
				break;
			}

			bool bValid = false;
			const Vector vecCurrentDragPos = GetDragWorldPos( x, y, bValid );
			if ( !bValid )
				break;

			if ( !m_bDragPushedUndo )
			{
				m_pEditorSystem->BeginContinuousEdit( m_iDragMode == EDITORDRAG_TRANSLATE ? "Move light(s)" : "Rotate light(s)" );
				m_bDragPushedUndo = true;
			}

			if ( m_iDragMode == EDITORDRAG_TRANSLATE )
			{
				Vector vecMove = vecCurrentDragPos - m_vecLastDragWorldPos;
				const float flMoveLen = vecMove.Length();
				// Hard per-frame jump safety clamp (never teleport across the map).
				if ( flMoveLen > 2048.0f )
					vecMove *= ( 2048.0f / flMoveLen );

				const int iSnap = m_pEditorSystem->GetGridSnap();
				if ( iSnap > 0 )
				{
					m_vecUnsnappedMoveAccum += vecMove;
					const float s = (float)iSnap;
					Vector snapped(
						floorf( m_vecUnsnappedMoveAccum.x / s + 0.5f ) * s,
						floorf( m_vecUnsnappedMoveAccum.y / s + 0.5f ) * s,
						floorf( m_vecUnsnappedMoveAccum.z / s + 0.5f ) * s );
					if ( !snapped.IsZero() )
					{
						m_pEditorSystem->MoveSelectedLights( snapped );
						m_vecUnsnappedMoveAccum -= snapped;
						m_bDragDidTransform = true;
					}
				}
				else if ( !vecMove.IsZero() )
				{
					m_pEditorSystem->MoveSelectedLights( vecMove );
					m_bDragDidTransform = true;
				}
			}
			else
			{
				const Vector center = m_pEditorSystem->GetSelectionCenter();
				const QAngle orientation = m_pEditorSystem->GetSelectionOrientation();
				const CLightingEditor::EDITOR_SELECTEDAXIS axis = m_pEditorSystem->GetCurrentSelectedAxis();
				const int iAxis = axis - CLightingEditor::EDITORAXIS_FIRST;
				if ( iAxis < 0 || iAxis >= 4 )
					break;

				Vector vecDelta0 = m_vecLastDragWorldPos - center;
				Vector vecDelta1 = vecCurrentDragPos - center;
				if ( vecDelta0.LengthSqr() < 1e-4f || vecDelta1.LengthSqr() < 1e-4f )
					break;
				vecDelta0.NormalizeInPlace();
				vecDelta1.NormalizeInPlace();

				Vector vDirections[6];
				AngleVectors( orientation, &vDirections[0], &vDirections[1], &vDirections[2] );
				Vector vecViewCenter = center - m_pEditorSystem->GetViewOrigin();
				if ( vecViewCenter.LengthSqr() < 1e-4f )
					break;
				vecViewCenter.NormalizeInPlace();
				VectorVectors( vecViewCenter, vDirections[3], vDirections[4] );
				vDirections[5] = vecViewCenter;

				static const int iDirIndices[4][3] = {
					{ 2, 0, 1 },
					{ 0, 1, 2 },
					{ 1, 2, 0 },
					{ 3, 4, 5 },
				};

				const float flA0 = atan2f( DotProduct( vDirections[iDirIndices[iAxis][0]], vecDelta0 ),
					DotProduct( vDirections[iDirIndices[iAxis][1]], vecDelta0 ) );
				const float flA1 = atan2f( DotProduct( vDirections[iDirIndices[iAxis][0]], vecDelta1 ),
					DotProduct( vDirections[iDirIndices[iAxis][1]], vecDelta1 ) );

				float flRotDeg = RAD2DEG( flA1 - flA0 );
				if ( flRotDeg > 180.0f ) flRotDeg -= 360.0f;
				if ( flRotDeg < -180.0f ) flRotDeg += 360.0f;

				const bool bShift = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
				const float flSnap = ( m_pEditorSystem->GetAngleSnap() > 0.0f ) ? m_pEditorSystem->GetAngleSnap() : ( bShift ? 15.0f : 0.0f );

				float flApplyDeg = flRotDeg;
				if ( flSnap > 0.0f )
				{
					m_flUnsnappedRotDegAccum += flRotDeg;
					flApplyDeg = floorf( m_flUnsnappedRotDegAccum / flSnap + 0.5f ) * flSnap;
					m_flUnsnappedRotDegAccum -= flApplyDeg;
				}

				if ( fabsf( flApplyDeg ) > 1e-4f )
				{
					VMatrix matRotate;
					matRotate.Identity();
					MatrixBuildRotationAboutAxis( matRotate, vDirections[iDirIndices[iAxis][2]], flApplyDeg );
					m_pEditorSystem->RotateSelectedLights( matRotate );
					m_bDragDidTransform = true;
				}
			}

			m_vecLastDragWorldPos = vecCurrentDragPos;
		}
		break;
	}

	m_iLastMouse_x = x;
	m_iLastMouse_y = y;

	if ( bShouldReset )
	{
		const int whalf = GetWide() / 2;
		const int thalf = GetTall() / 2;
		m_iLastMouse_x = whalf;
		m_iLastMouse_y = thalf;
		x = whalf;
		y = thalf;
		input()->SetCursorPos( whalf, thalf );
	}
}

void CVGUILightEditor::HandleEscapeKey()
{
	// 1) Active transform drag: cancel AND revert lights to pre-drag state!
	if ( m_iDragMode == EDITORDRAG_TRANSLATE || m_iDragMode == EDITORDRAG_ROTATE )
	{
		const bool bRevert = m_bDragPushedUndo;
		StopDrag();
		if ( bRevert )
		{
			m_pEditorSystem->CancelAndRevertLastUndo();
			NotifySelectionChanged( false );
		}
		return;
	}

	if ( m_iDragMode != EDITORDRAG_NONE )
	{
		StopDrag();
		return;
	}

	// 2) Active ColorPicker modal lets the dialog close itself.
	if ( m_pEditorProps && m_pEditorProps->IsAnyModalChildOpen() )
		return;

	// 3) Close topmost companion popup before closing the entire Light Editor!
	if ( TimeWeatherPanel_IsVisible() )
	{
		TimeWeatherPanel_Close();
		return;
	}

	if ( m_pEditorProps && m_pEditorProps->IsVisible() )
	{
		m_pEditorProps->Close();
		return;
	}

	// 4) Otherwise close the Light Editor cleanly.
	ToggleEditor();
}

void CVGUILightEditor::OnHotkeyPressed( KeyCode code, bool bCtrl, bool bShift )
{
	if ( m_iDragMode != EDITORDRAG_NONE || !m_pEditorSystem->IsEditorActive() )
		return;

	// NEVER hijack keyboard typing when a TextEntry or ComboBox has keyboard focus!
	if ( IsTextEntryFocused() )
		return;

	if ( bCtrl )
	{
		if ( code == KEY_Z )
		{
			ExecuteCommandAction( bShift ? "editor_redo" : "editor_undo" );
			return;
		}
		if ( code == KEY_Y )
		{
			ExecuteCommandAction( "editor_redo" );
			return;
		}
		if ( code == KEY_D )
		{
			ExecuteCommandAction( "editor_duplicate" );
			return;
		}
		if ( code == KEY_A )
		{
			m_pEditorSystem->SelectAllLights();
			NotifySelectionChanged( m_pEditorSystem->IsAnythingSelected() );
			return;
		}
		return;
	}

	switch ( code )
	{
	case KEY_DELETE:
		ExecuteCommandAction( "editor_delete" );
		break;
	case KEY_X:
		ActivateEditorInteractionMode( CLightingEditor::EDITORINTERACTION_SELECT );
		UpdateStatusBar();
		break;
	case KEY_C:
		ActivateEditorInteractionMode( CLightingEditor::EDITORINTERACTION_ROTATE );
		UpdateStatusBar();
		break;
	case KEY_V:
		ActivateEditorInteractionMode( CLightingEditor::EDITORINTERACTION_TRANSLATE );
		UpdateStatusBar();
		break;
	case KEY_B:
		ActivateEditorInteractionMode( CLightingEditor::EDITORINTERACTION_ADD );
		UpdateStatusBar();
		break;
	case KEY_F:
		ExecuteCommandAction( "editor_focus" );
		break;
	case KEY_L:
		ExecuteCommandAction( bShift ? "editor_matchcam" : "editor_aim" );
		break;
	case KEY_LBRACKET:
		ExecuteCommandAction( "editor_prev" );
		break;
	case KEY_RBRACKET:
		ExecuteCommandAction( "editor_next" );
		break;
	case KEY_F5:
		// Never run "clear;" - preserve developer console logs!
		engine->ClientCmd( "jpeg" );
		m_pEditorSystem->SetStatusMessage( "Saved screenshot (jpeg)" );
		break;
	default:
		break;
	}
}

bool CVGUILightEditor::ActivateEditorInteractionMode( CLightingEditor::EDITORINTERACTION_MODE mode )
{
	const char *pszTarget = NULL;
	switch ( mode )
	{
	case CLightingEditor::EDITORINTERACTION_SELECT:    pszTarget = "action_select"; break;
	case CLightingEditor::EDITORINTERACTION_ADD:       pszTarget = "action_add"; break;
	case CLightingEditor::EDITORINTERACTION_TRANSLATE: pszTarget = "action_translate"; break;
	case CLightingEditor::EDITORINTERACTION_ROTATE:    pszTarget = "action_rotate"; break;
	default: return false;
	}

	if ( m_pMainControls )
	{
		RadioButton *pButton = dynamic_cast<RadioButton*>( m_pMainControls->FindChildByName( pszTarget ) );
		if ( pButton != NULL )
		{
			pButton->SetSelected( true );
			m_pEditorSystem->SetEditorInteractionMode( mode );
			return true;
		}
	}
	return false;
}

void CVGUILightEditor::OnPropertiesChanged_Light( KeyValues *pKV )
{
	KeyValues *pProperties = (KeyValues*)pKV->GetPtr( "properties" );
	if ( pProperties == NULL )
		return;

	if ( m_pCurrentProperties )
		m_pCurrentProperties->deleteThis();

	m_pCurrentProperties = pProperties->MakeCopy();
	pProperties->deleteThis();
	UpdateStatusBar();
}

void CVGUILightEditor::Paint()
{
	BaseClass::Paint();

	const int w = GetWide();
	const int h = GetTall();
	const int kBarH = 24;

	// Crisp dark bottom status bar (1080p readable)
	surface()->DrawSetColor( Color( 14, 18, 24, 210 ) );
	surface()->DrawFilledRect( 0, h - kBarH, w, h );
	surface()->DrawSetColor( Color( 68, 142, 214, 185 ) );
	surface()->DrawFilledRect( 0, h - kBarH, w, h - kBarH + 1 );

	// Subtle center crosshair dot when in Add mode or flying
	if ( m_pEditorSystem && m_pEditorSystem->IsEditorActive() )
	{
		const int cx = w / 2;
		const int cy = h / 2;
		surface()->DrawSetColor( Color( 255, 255, 255, 130 ) );
		surface()->DrawFilledRect( cx - 5, cy, cx + 6, cy + 1 );
		surface()->DrawFilledRect( cx, cy - 5, cx + 1, cy + 6 );
	}

	// Fading status toast pill above status bar
	if ( m_pEditorSystem && m_pToastLabel )
	{
		float flAge = 999.0f;
		const char *pszMsg = m_pEditorSystem->GetStatusMessage( &flAge );
		if ( pszMsg && *pszMsg && flAge >= 0.0f && flAge < 3.5f )
		{
			const float flAlpha = ( flAge > 2.6f ) ? clamp( ( 3.5f - flAge ) / 0.9f, 0.0f, 1.0f ) : 1.0f;
			int tx, ty, tw, th;
			m_pToastLabel->GetBounds( tx, ty, tw, th );
			surface()->DrawSetColor( Color( 20, 26, 36, (int)( 215 * flAlpha ) ) );
			surface()->DrawFilledRect( tx, ty, tx + tw, ty + th );
			surface()->DrawSetColor( Color( 90, 175, 240, (int)( 200 * flAlpha ) ) );
			surface()->DrawOutlinedRect( tx, ty, tx + tw, ty + th );
			m_pToastLabel->SetFgColor( Color( 255, 248, 210, (int)( 255 * flAlpha ) ) );
			m_pToastLabel->SetText( pszMsg );
			m_pToastLabel->SetVisible( true );
		}
		else if ( m_pToastLabel->IsVisible() )
		{
			m_pToastLabel->SetVisible( false );
		}
	}

	if ( m_iDragMode != EDITORDRAG_SELECT )
		return;

	int dragMin[2], dragMax[2];
	GetDragBounds( dragMin, dragMax );

	surface()->DrawSetColor( Color( 0, 110, 220, 48 ) );
	surface()->DrawFilledRect( dragMin[0], dragMin[1], dragMax[0], dragMax[1] );

	surface()->DrawSetColor( Color( 60, 165, 255, 215 ) );
	surface()->DrawOutlinedRect( dragMin[0], dragMin[1], dragMax[0], dragMax[1] );
}

void CVGUILightEditor::OnThink()
{
	// Zero per-frame work while hidden!
	if ( !IsVisible() )
		return;

	if ( !m_pEditorSystem->IsLightingEditorAllowed() )
	{
		CloseEditor();
		return;
	}

	if ( gpGlobals && gpGlobals->realtime >= m_flNextStatusRefresh )
	{
		UpdateStatusBar();
		m_flNextStatusRefresh = gpGlobals->realtime + 0.25f;
	}

	if ( engine->Con_IsVisible() || enginevgui->IsGameUIVisible() )
	{
		m_pEditorSystem->AbortEditorMovement( false );
		m_bEscLast = input()->IsKeyDown( KEY_ESCAPE );
		return;
	}

	const bool bHasModal = ( input()->GetAppModalSurface() != (VPANEL)0 );
	const bool bEscCur = input()->IsKeyDown( KEY_ESCAPE );
	if ( bEscCur && !m_bEscLast && !bHasModal && !IsTextEntryFocused() )
	{
		m_bEscLast = true;
		HandleEscapeKey();
		return;
	}
	m_bEscLast = bEscCur;

	// If user unchecked "Editor enabled", do not intercept viewport clicks or hotkeys!
	if ( !m_pEditorSystem->IsEditorActive() )
	{
		m_bMouseDownState[0] = input()->IsMouseDown( MOUSE_LEFT );
		m_bMouseDownState[1] = input()->IsMouseDown( MOUSE_RIGHT );
		return;
	}

	// Poll direct held movement keys during free-fly (fixes W+S opposing-key release stop bug!).
	if ( m_iDragMode == EDITORDRAG_VIEW )
	{
		float fFwd = 0.0f, fRight = 0.0f, fUp = 0.0f;
		if ( input()->IsKeyDown( KEY_W ) || input()->IsKeyDown( KEY_UP ) )    fFwd += 1.0f;
		if ( input()->IsKeyDown( KEY_S ) || input()->IsKeyDown( KEY_DOWN ) )  fFwd -= 1.0f;
		if ( input()->IsKeyDown( KEY_D ) || input()->IsKeyDown( KEY_RIGHT ) ) fRight += 1.0f;
		if ( input()->IsKeyDown( KEY_A ) || input()->IsKeyDown( KEY_LEFT ) )  fRight -= 1.0f;
		if ( input()->IsKeyDown( KEY_E ) || input()->IsKeyDown( KEY_SPACE ) ) fUp += 1.0f;
		if ( input()->IsKeyDown( KEY_Q ) || input()->IsKeyDown( KEY_LCONTROL ) ) fUp -= 1.0f;
		const bool bBoost = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
		m_pEditorSystem->SetMoveInput( fFwd, fRight, fUp, bBoost );
	}

	// Hotkeys work across the editor EXCEPT when a modal is open or a TextEntry/ComboBox has focus.
	const bool bCtrl = input()->IsKeyDown( KEY_LCONTROL ) || input()->IsKeyDown( KEY_RCONTROL );
	const bool bShift = input()->IsKeyDown( KEY_LSHIFT ) || input()->IsKeyDown( KEY_RSHIFT );
	if ( !bHasModal && m_iDragMode == EDITORDRAG_NONE && !IsTextEntryFocused() )
	{
		for ( int i = 0; i < kNumEditorHotkeys; ++i )
		{
			const bool bCur = input()->IsKeyDown( kEditorHotkeyMap[i] );
			if ( bCur && !m_bKeyLast[i] )
				OnHotkeyPressed( kEditorHotkeyMap[i], bCtrl, bShift );
			m_bKeyLast[i] = bCur;
		}
	}
	else
	{
		for ( int i = 0; i < kNumEditorHotkeys; ++i )
			m_bKeyLast[i] = input()->IsKeyDown( kEditorHotkeyMap[i] );
	}

	VPANEL gamedll = enginevgui->GetPanel( PANEL_GAMEDLL );
	if ( !gamedll )
		gamedll = enginevgui->GetPanel( PANEL_CLIENTDLL );
	VPANEL ingamescreens = enginevgui->GetPanel( PANEL_INGAMESCREENS );
	VPANEL panel_over = input()->GetMouseOver();
	VPANEL panel_capture = input()->GetMouseCapture();
	VPANEL panel_self = GetVPanel();

	const bool bCapturingMouse = ( panel_capture == panel_self );
	const bool bOverSelf = ( panel_over == panel_self );
	const bool bOverEditorUI = IsPanelPartOfEditorUI( panel_over );
	const bool bOverGame = panel_over && gamedll && ( panel_over == gamedll || ipanel()->HasParent( panel_over, gamedll ) );
	const bool bOverIngameScreens = panel_over && ingamescreens &&
		( panel_over == ingamescreens || ipanel()->HasParent( panel_over, ingamescreens ) );

	if ( bHasModal ||
		( panel_capture != 0 && !bCapturingMouse ) ||
		( !bCapturingMouse && bOverEditorUI ) ||
		( !bCapturingMouse && panel_over && !bOverSelf && !bOverGame && !bOverIngameScreens ) )
	{
		m_pEditorSystem->AbortEditorMovement( false );
		m_bMouseDownState[0] = input()->IsMouseDown( MOUSE_LEFT );
		m_bMouseDownState[1] = input()->IsMouseDown( MOUSE_RIGHT );
		return;
	}

	static const MouseCode iMouse_Map[2] = { MOUSE_LEFT, MOUSE_RIGHT };
	if ( !bCapturingMouse )
	{
		for ( int i = 0; i < 2; i++ )
		{
			const bool bCur = input()->IsMouseDown( iMouse_Map[i] );
			if ( bCur != m_bMouseDownState[i] )
			{
				if ( bCur )
					HandleViewportMousePressed( iMouse_Map[i] );
				else
					HandleViewportMouseReleased( iMouse_Map[i] );
			}
		}
	}

	int m_cur[2] = { 0, 0 };
	input()->GetCursorPos( m_cur[0], m_cur[1] );
	if ( m_iLastCursor[0] != m_cur[0] || m_iLastCursor[1] != m_cur[1] )
		OnCursorMoved_Internal( m_cur[0], m_cur[1] );
	m_iLastCursor[0] = m_cur[0];
	m_iLastCursor[1] = m_cur[1];

	BaseClass::OnThink();
}

// ---------------------------------------------------------------------------
// Console commands + automated UI-path verification command
// ---------------------------------------------------------------------------
CON_COMMAND( r_deferred_light_editor_toggle, "Toggle the deferred light editor" )
{
	CVGUILightEditor::ToggleEditor();
}

CON_COMMAND( r_deferred_light_editor, "Toggle the deferred light editor" )
{
	CVGUILightEditor::ToggleEditor();
}

CON_COMMAND( r_deferred_timecycle_editor, "Open the time of day / weather window" )
{
	TimeWeatherPanel_Open();
}

CON_COMMAND( deferred_editor_cmd, "Scriptable deferred light editor command (routes through UI code paths)" )
{
	if ( args.ArgC() < 2 )
	{
		Msg( "Usage: deferred_editor_cmd <open|close|toggle|open_props|close_props|global|create [point|spot]|"
			"select_all|select <idx>|clear_sel|next|prev|set_type point|spot|set_type_key point|spot|"
			"set_shadows 0|1|set_volumetric 0|1|set_enabled 0|1|set_cookie <name|none>|set_samples <n>|"
			"set_radius <r>|set_cone <in> <out>|move <dx> <dy> <dz>|set_pos <x> <y> <z>|set_ang <p> <y> <r>|"
			"aim_camera|match_camera|focus|preset <name>|duplicate|delete|undo|redo|snap <u>|angsnap <deg>|"
			"debug <0..5>|save_vmf <path>|load_vmf <path>|revert|dump>\n" );
		return;
	}

	const char *pszSub = args[1];
	CLightingEditor *pEd = GetLightingEditor();

	if ( !Q_stricmp( pszSub, "open" ) )
	{
		CVGUILightEditor::OpenEditor();
		return;
	}
	if ( !Q_stricmp( pszSub, "close" ) )
	{
		CVGUILightEditor::CloseEditor();
		return;
	}
	if ( !Q_stricmp( pszSub, "toggle" ) )
	{
		CVGUILightEditor::ToggleEditor();
		return;
	}
	if ( !Q_stricmp( pszSub, "dump" ) )
	{
		pEd->DumpEditorState();
		return;
	}

	// Ensure editor UI instance is open so commands route through real VGUI panels.
	if ( !CVGUILightEditor::IsEditorVisible() )
	{
		CVGUILightEditor::OpenEditor();
		if ( !CVGUILightEditor::IsEditorVisible() )
			return;
	}

	CVGUILightEditor *pRoot = CVGUILightEditor::GetInstance();
	CVGUILightEditor_Properties *pProps = pRoot ? pRoot->GetPropsPanel() : NULL;
	if ( !pRoot || !pProps )
		return;

	if ( !Q_stricmp( pszSub, "open_props" ) )
	{
		pProps->RefreshFromSelection( false );
		pProps->Activate();
	}
	else if ( !Q_stricmp( pszSub, "close_props" ) )
	{
		pProps->Close();
	}
	else if ( !Q_stricmp( pszSub, "global" ) )
	{
		pRoot->OnEditGlobalLight();
	}
	else if ( !Q_stricmp( pszSub, "create" ) )
	{
		pEd->AddLightAtCrosshair( pRoot->GetCurrentPropertiesTemplate() );
		pRoot->NotifySelectionChanged( true );
		if ( args.ArgC() >= 3 )
		{
			const int iType = !Q_stricmp( args[2], "spot" ) ? DEFLIGHTTYPE_SPOT : DEFLIGHTTYPE_POINT;
			pProps->SetLightTypeViaUI( iType, false );
			pRoot->UpdateStatusBar();
		}
	}
	else if ( !Q_stricmp( pszSub, "select_all" ) )
	{
		pEd->SelectAllLights();
		pRoot->NotifySelectionChanged( pEd->IsAnythingSelected() );
	}
	else if ( !Q_stricmp( pszSub, "select" ) && args.ArgC() >= 3 )
	{
		if ( pEd->SelectLightByIndex( atoi( args[2] ), true ) )
			pRoot->NotifySelectionChanged( true );
		else
			Warning( "deferred_editor_cmd: invalid light index %s (total=%d)\n", args[2], pEd->GetNumLights() );
	}
	else if ( !Q_stricmp( pszSub, "clear_sel" ) )
	{
		pEd->ClearSelection();
		pRoot->NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszSub, "next" ) )
	{
		pRoot->ExecuteCommandAction( "editor_next" );
	}
	else if ( !Q_stricmp( pszSub, "prev" ) )
	{
		pRoot->ExecuteCommandAction( "editor_prev" );
	}
	else if ( ( !Q_stricmp( pszSub, "set_type" ) || !Q_stricmp( pszSub, "set_type_key" ) ) && args.ArgC() >= 3 )
	{
		const bool bKey = !Q_stricmp( pszSub, "set_type_key" );
		int iType = -1;
		if ( !Q_stricmp( args[2], "point" ) || !Q_strcmp( args[2], "0" ) )
			iType = DEFLIGHTTYPE_POINT;
		else if ( !Q_stricmp( args[2], "spot" ) || !Q_strcmp( args[2], "1" ) )
			iType = DEFLIGHTTYPE_SPOT;
		if ( iType < 0 )
		{
			Warning( "deferred_editor_cmd: expected point|spot, got '%s'\n", args[2] );
			return;
		}
		pProps->SetLightTypeViaUI( iType, bKey );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "set_shadows" ) && args.ArgC() >= 3 )
	{
		pProps->SetSpawnflagViaUI( DEFLIGHT_SHADOW_ENABLED, atoi( args[2] ) != 0 );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "set_volumetric" ) && args.ArgC() >= 3 )
	{
		pProps->SetSpawnflagViaUI( DEFLIGHT_VOLUMETRICS_ENABLED, atoi( args[2] ) != 0 );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "set_enabled" ) && args.ArgC() >= 3 )
	{
		pProps->SetSpawnflagViaUI( DEFLIGHT_ENABLED, atoi( args[2] ) != 0 );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "set_cookie" ) && args.ArgC() >= 3 )
	{
		const bool bClear = ( !Q_stricmp( args[2], "none" ) || args[2][0] == '\0' );
		if ( !bClear )
			pProps->SetSpawnflagViaUI( DEFLIGHT_COOKIE_ENABLED, true );
		pProps->SetCookieViaUI( bClear ? "" : args[2] );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "set_samples" ) && args.ArgC() >= 3 )
	{
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
		pProps->SetIntParamViaUI( LPARAM_VOLUME_SAMPLES, atoi( args[2] ) );
		pRoot->UpdateStatusBar();
#endif
	}
	else if ( !Q_stricmp( pszSub, "set_radius" ) && args.ArgC() >= 3 )
	{
		pProps->SetFloatParamViaUI( LPARAM_RADIUS, (float)atof( args[2] ) );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "set_cone" ) && args.ArgC() >= 4 )
	{
		pProps->SetConeViaUI( (float)atof( args[2] ), (float)atof( args[3] ) );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "move" ) && args.ArgC() >= 5 )
	{
		pEd->PushUndoState( "Move" );
		pEd->MoveSelectedLights( Vector( (float)atof( args[2] ), (float)atof( args[3] ), (float)atof( args[4] ) ) );
		pRoot->NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszSub, "set_pos" ) && args.ArgC() >= 5 )
	{
		KeyValues *pKV = new KeyValues( "" );
		pKV->SetString( GetLightParamName( LPARAM_ORIGIN ), VarArgs( "%s %s %s", args[2], args[3], args[4] ) );
		pEd->PushUndoState( "Set origin" );
		pEd->ApplyKVToSelection( pKV );
		pKV->deleteThis();
		pRoot->NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszSub, "set_ang" ) && args.ArgC() >= 5 )
	{
		KeyValues *pKV = new KeyValues( "" );
		pKV->SetString( GetLightParamName( LPARAM_ANGLES ), VarArgs( "%s %s %s", args[2], args[3], args[4] ) );
		pEd->PushUndoState( "Set angles" );
		pEd->ApplyKVToSelection( pKV );
		pKV->deleteThis();
		pRoot->NotifySelectionChanged( false );
	}
	else if ( !Q_stricmp( pszSub, "aim_camera" ) )
	{
		pRoot->ExecuteCommandAction( "editor_aim" );
	}
	else if ( !Q_stricmp( pszSub, "match_camera" ) )
	{
		pRoot->ExecuteCommandAction( "editor_matchcam" );
	}
	else if ( !Q_stricmp( pszSub, "focus" ) )
	{
		pRoot->ExecuteCommandAction( "editor_focus" );
	}
	else if ( !Q_stricmp( pszSub, "preset" ) && args.ArgC() >= 3 )
	{
		pRoot->ExecuteCommandAction( "editor_apply_preset", args[2] );
	}
	else if ( !Q_stricmp( pszSub, "duplicate" ) )
	{
		pRoot->ExecuteCommandAction( "editor_duplicate" );
	}
	else if ( !Q_stricmp( pszSub, "delete" ) )
	{
		pRoot->ExecuteCommandAction( "editor_delete" );
	}
	else if ( !Q_stricmp( pszSub, "undo" ) )
	{
		pRoot->ExecuteCommandAction( "editor_undo" );
	}
	else if ( !Q_stricmp( pszSub, "redo" ) )
	{
		pRoot->ExecuteCommandAction( "editor_redo" );
	}
	else if ( !Q_stricmp( pszSub, "snap" ) && args.ArgC() >= 3 )
	{
		pEd->SetGridSnap( atoi( args[2] ) );
		if ( pRoot->GetControlsPanel() )
			pRoot->GetControlsPanel()->SyncEditorState( pEd->IsEditorActive() );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "angsnap" ) && args.ArgC() >= 3 )
	{
		pEd->SetAngleSnap( (float)atof( args[2] ) );
		if ( pRoot->GetControlsPanel() )
			pRoot->GetControlsPanel()->SyncEditorState( pEd->IsEditorActive() );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "debug" ) && args.ArgC() >= 3 )
	{
		pEd->SetDebugMode( (CLightingEditor::EDITOR_DBG_MODES)atoi( args[2] ) );
		if ( pRoot->GetControlsPanel() )
			pRoot->GetControlsPanel()->SyncEditorState( pEd->IsEditorActive() );
		pRoot->UpdateStatusBar();
	}
	else if ( !Q_stricmp( pszSub, "save_vmf" ) && args.ArgC() >= 3 )
	{
		pEd->SaveToVmf( args[2], true );
		pRoot->OnVmfPathChanged();
	}
	else if ( !Q_stricmp( pszSub, "load_vmf" ) && args.ArgC() >= 3 )
	{
		if ( pEd->LoadVmf( args[2] ) )
		{
			pRoot->OnVmfPathChanged();
			pRoot->NotifySelectionChanged( false );
		}
	}
	else if ( !Q_stricmp( pszSub, "revert" ) )
	{
		if ( pEd->LoadLastSavedState() )
		{
			pRoot->OnVmfPathChanged();
			pRoot->NotifySelectionChanged( false );
		}
	}
	else
	{
		Warning( "deferred_editor_cmd: unknown subcommand or missing arguments '%s'\n", pszSub );
	}
}

// ---------------------------------------------------------------------------
// F1 listener (zero overhead when closed; defers to vote UI if active)
// ---------------------------------------------------------------------------
static class CLightEditorHelper : public CAutoGameSystemPerFrame
{
public:
	CLightEditorHelper()
		: CAutoGameSystemPerFrame( "CLightEditorHelper" )
		, m_bWasF1Down( false )
	{
	}

	void LevelShutdownPostEntity()
	{
		CVGUILightEditor::DestroyEditor();
		TimeWeatherPanel_Destroy();
		m_bWasF1Down = false;
	}

	void Update( float ft )
	{
		if ( !engine->IsInGame() )
		{
			if ( g_EditorInstance && CVGUILightEditor::IsEditorVisible() )
				CVGUILightEditor::ToggleEditor();
			TimeWeatherPanel_Close();
			m_bWasF1Down = false;
			return;
		}

		const bool bIsF1Down = vgui::input()->IsKeyDown( KEY_F1 );

		if ( engine->Con_IsVisible() || enginevgui->IsGameUIVisible() )
		{
			m_bWasF1Down = bIsF1Down;
			return;
		}

		// Do not hijack F1 if a vote HUD panel is actively displayed (hud_vote.cpp Yes vote).
		if ( bIsF1Down && !m_bWasF1Down && !CVGUILightEditor::IsEditorVisible() &&
			g_pClientMode && g_pClientMode->GetViewport() )
		{
			Panel *pVote = g_pClientMode->GetViewport()->FindChildByName( "VoteHud" );
			if ( pVote && pVote->IsVisible() )
			{
				m_bWasF1Down = bIsF1Down;
				return;
			}
		}

		if ( bIsF1Down && !m_bWasF1Down )
		{
			if ( CVGUILightEditor::IsEditorVisible() )
				CVGUILightEditor::ToggleEditor();
			else
				TimeWeatherPanel_Toggle();
		}

		m_bWasF1Down = bIsF1Down;
	}

private:
	bool m_bWasF1Down;
} __g_lightEditorHelper;
