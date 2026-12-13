
#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/vgui/vgui_deferred.h"
#include "deferred/deferred_verbose.h"

#include "vgui_controls/Button.h"
#include "vgui_controls/RadioButton.h"
#include "vgui_controls/CheckButton.h"
#include "vgui_controls/FileOpenDialog.h"
#include "vgui_controls/QueryBox.h"
#include "vgui_controls/ComboBox.h"
#include "vgui_controls/Label.h"
#include "vgui_controls/Tooltip.h"

#include "filesystem.h"

#include "tier0/memdbgon.h"

using namespace vgui;

ConVar r_deferred_light_editor_defaultvmfpath( "r_deferred_light_editor_defaultvmfpath", "", FCVAR_ARCHIVE );

namespace
{
	const int kGridSnapOptions[] = { 0, 4, 8, 16, 32 };

	void SetChildBoundsIfFound( Panel *pParent, const char *pszName, int x, int y, int w, int h )
	{
		Panel *pChild = pParent->FindChildByName( pszName );
		if ( pChild != NULL )
			pChild->SetBounds( x, y, w, h );
	}

	void SetTip( Panel *pPanel, const char *pszText )
	{
		if ( !pPanel || !pszText )
			return;
		BaseTooltip *pTip = pPanel->GetTooltip();
		if ( pTip )
		{
			pTip->SetText( pszText );
			pTip->SetEnabled( true );
		}
	}
}

CVGUILightEditor_Controls::CVGUILightEditor_Controls( Panel *pParent )
	: BaseClass( pParent, "LightEditorControls" )
	, m_bFileDialogForSave( false )
	, m_bSyncingState( false )
	, m_bPositioned( false )
	, m_pFileVmf( NULL )
	, m_pCBoxDbg( NULL )
	, m_pCBoxPreset( NULL )
	, m_pCBoxGridSnap( NULL )
	, m_pLabelActions( NULL )
	, m_pLabelPresets( NULL )
	, m_pLabelSnap( NULL )
	, m_pCheckAngleSnap( NULL )
	, m_pCheckShowCones( NULL )
	, m_pCheckShowRadii( NULL )
	, m_pBtnApplyPreset( NULL )
	, m_pBtnDuplicate( NULL )
	, m_pBtnDelete( NULL )
	, m_pBtnUndo( NULL )
	, m_pBtnRedo( NULL )
	, m_pBtnAimCrosshair( NULL )
	, m_pBtnMatchCam( NULL )
	, m_pBtnFocus( NULL )
	, m_pBtnPlaceCrosshair( NULL )
	, m_pBtnPrevLight( NULL )
	, m_pBtnNextLight( NULL )
	, m_pBtnSaveAs( NULL )
	, m_pBtnRevertVmf( NULL )
	, m_pButtonTimecycleWeather( NULL )
	, m_pButtonShadowSettings( NULL )
	, m_pButtonCloseEditor( NULL )
{

	m_pCBoxDbg = new ComboBox( this, "cboxdbg", 7, false );
	m_pCBoxDbg->AddItem( "Debug: None", NULL );
	m_pCBoxDbg->AddItem( "Debug: Lighting / Scene", NULL );
	m_pCBoxDbg->AddItem( "Debug: Depth (G-buf)", NULL );
	m_pCBoxDbg->AddItem( "Debug: Normals (G-buf)", NULL );
	m_pCBoxDbg->AddItem( "Debug: Albedo (G-buf)", NULL );
	m_pCBoxDbg->AddItem( "Debug: Volumetrics RT", NULL );

	LoadControlSettings( "resource/deferred/lighteditor_controls.res" );

	// Mapper quick action buttons
	m_pLabelActions = new Label( this, "label_quick_actions", "Quick actions:" );
	m_pBtnDuplicate = new Button( this, "btn_dup", "Dup (Ctrl+D)", this, "editor_duplicate" );
	m_pBtnDelete = new Button( this, "btn_del", "Del (Delete)", this, "editor_delete" );
	m_pBtnUndo = new Button( this, "btn_undo", "Undo (Ctrl+Z)", this, "editor_undo" );
	m_pBtnRedo = new Button( this, "btn_redo", "Redo (Ctrl+Y)", this, "editor_redo" );
	m_pBtnAimCrosshair = new Button( this, "btn_aim", "Aim Hit (L)", this, "editor_aim" );
	m_pBtnMatchCam = new Button( this, "btn_matchcam", "Match Cam", this, "editor_matchcam" );
	m_pBtnFocus = new Button( this, "btn_focus", "Focus (F)", this, "editor_focus" );
	m_pBtnPlaceCrosshair = new Button( this, "btn_place", "At Crosshair", this, "editor_place_crosshair" );
	m_pBtnPrevLight = new Button( this, "btn_prev", "< Prev ([)", this, "editor_prev" );
	m_pBtnNextLight = new Button( this, "btn_next", "Next (]) >", this, "editor_next" );

	SetTip( m_pBtnDuplicate, "Duplicate selected light(s) [Ctrl+D]" );
	SetTip( m_pBtnDelete, "Delete selected light(s) [Delete]" );
	SetTip( m_pBtnUndo, "Undo last light edit [Ctrl+Z]" );
	SetTip( m_pBtnRedo, "Redo light edit [Ctrl+Y]" );
	SetTip( m_pBtnAimCrosshair, "Aim selected light(s) at viewport crosshair hit [L]" );
	SetTip( m_pBtnMatchCam, "Move and rotate selected light(s) to match camera [Shift+L]" );
	SetTip( m_pBtnFocus, "Teleport editor camera to selected light(s) [F]" );
	SetTip( m_pBtnPlaceCrosshair, "Place a new light at viewport center crosshair" );

	// Quick presets
	m_pLabelPresets = new Label( this, "label_presets", "Light presets:" );
	m_pCBoxPreset = new ComboBox( this, "cbox_preset", CLightingEditor::GetPresetCount(), false );
	for ( int i = 0; i < CLightingEditor::GetPresetCount(); ++i )
		m_pCBoxPreset->AddItem( CLightingEditor::GetPresetDisplayName( i ), NULL );
	m_pCBoxPreset->SilentActivateItemByRow( 0 );
	m_pBtnApplyPreset = new Button( this, "btn_apply_preset", "Apply", this, "editor_apply_preset" );
	SetTip( m_pBtnApplyPreset, "Apply preset to selection (or create a new light at crosshair if none selected)" );

	// Snap and visualizer toggles (avoid '&&' due to SDK2013 VGUI2 TextImage::RecalculateEllipsesPosition kerning bug)
	m_pLabelSnap = new Label( this, "label_snap", "Snap / Overlays:" );
	m_pCBoxGridSnap = new ComboBox( this, "cbox_gridsnap", ARRAYSIZE( kGridSnapOptions ), false );
	m_pCBoxGridSnap->AddItem( "Grid: Off", NULL );
	m_pCBoxGridSnap->AddItem( "Grid: 4 u", NULL );
	m_pCBoxGridSnap->AddItem( "Grid: 8 u", NULL );
	m_pCBoxGridSnap->AddItem( "Grid: 16 u", NULL );
	m_pCBoxGridSnap->AddItem( "Grid: 32 u", NULL );
	m_pCBoxGridSnap->SilentActivateItemByRow( 0 );

	m_pCheckAngleSnap = new CheckButton( this, "check_angle_snap", "15 deg" );
	m_pCheckShowCones = new CheckButton( this, "check_show_cones", "Spot cones" );
	m_pCheckShowRadii = new CheckButton( this, "check_show_radii", "Point radii" );
	SetTip( m_pCheckAngleSnap, "Snap rotation gizmo to 15 degree increments" );
	SetTip( m_pCheckShowCones, "Draw wireframe inner/outer cones and aim arrow on selected spots" );
	SetTip( m_pCheckShowRadii, "Draw wireframe XY/XZ/YZ radius rings on selected point lights" );

	// Separate Save As & Revert buttons so Load VMF is NEVER locked after first save!
	m_pBtnSaveAs = new Button( this, "btn_saveas", "Save As...", this, "savevmf_as" );
	m_pBtnRevertVmf = new Button( this, "btn_revert", "Revert", this, "revertvmf" );
	SetTip( m_pBtnSaveAs, "Save lights into a chosen or new VMF file (with .bak backup)" );
	SetTip( m_pBtnRevertVmf, "Revert editor lights back to last loaded/saved snapshot" );

	// Companion windows (avoid '&&' due to SDK2013 VGUI2 TextImage::RecalculateEllipsesPosition kerning bug)
	m_pButtonTimecycleWeather = new Button( this, "button_timecycle_weather", "Time / Weather (F1)", this, "edittimecycleweather" );
	m_pButtonShadowSettings = new Button( this, "button_shadow_settings", "Shadow Quality...", this, "editshadowsettings" );
	m_pButtonCloseEditor = new Button( this, "button_close_editor", "Close Editor (Esc)", this, "closeeditor" );

	if ( Button *pLoadBtn = dynamic_cast<Button*>( FindChildByName( "Button1" ) ) )
		pLoadBtn->SetText( "Load VMF..." );
	if ( Button *pSaveBtn = dynamic_cast<Button*>( FindChildByName( "Button2" ) ) )
		pSaveBtn->SetText( "Save VMF" );

	SetDeleteSelfOnClose( false );
	SetSize( 284, 684 );
	SetCloseButtonVisible( true );
	SetSizeable( false );
	SetMoveable( true );
	SetTitle( "Deferred Light Editor", false );

	OnLevelSpawn();
}

CVGUILightEditor_Controls::~CVGUILightEditor_Controls()
{
}

void CVGUILightEditor_Controls::SyncEditorState( bool bActive )
{
	CLightingEditor *pEd = GetLightingEditor();
	m_bSyncingState = true;

	if ( CheckButton *pCheckEnabled = dynamic_cast<CheckButton*>( FindChildByName( "check_editor_enable" ) ) )
		pCheckEnabled->SetSelected( bActive );

	if ( CheckButton *pCheckDebugStats = dynamic_cast<CheckButton*>( FindChildByName( "check_def_stats" ) ) )
		pCheckDebugStats->SetSelected( r_deferred_light_stats.GetBool() );

	if ( m_pCBoxDbg && pEd )
		m_pCBoxDbg->SilentActivateItemByRow( clamp( (int)pEd->GetDebugMode(), 0, (int)CLightingEditor::EDITOR_DBG_COUNT - 1 ) );

	if ( m_pCBoxGridSnap && pEd )
	{
		int iRow = 0;
		for ( int i = 0; i < ARRAYSIZE( kGridSnapOptions ); ++i )
		{
			if ( kGridSnapOptions[i] == pEd->GetGridSnap() )
			{
				iRow = i;
				break;
			}
		}
		m_pCBoxGridSnap->SilentActivateItemByRow( iRow );
	}

	if ( m_pCheckAngleSnap && pEd )
		m_pCheckAngleSnap->SetSelected( pEd->GetAngleSnap() > 0.0f );
	if ( m_pCheckShowCones && pEd )
		m_pCheckShowCones->SetSelected( pEd->GetShowCones() );
	if ( m_pCheckShowRadii && pEd )
		m_pCheckShowRadii->SetSelected( pEd->GetShowRadii() );

	m_bSyncingState = false;
	RefreshActionButtons();
}

void CVGUILightEditor_Controls::RefreshActionButtons()
{
	CLightingEditor *pEd = GetLightingEditor();
	if ( !pEd )
		return;

	const bool bHasSel = pEd->IsAnythingSelected();
	const bool bHasLights = pEd->GetNumLights() > 0;

	if ( m_pBtnDuplicate ) m_pBtnDuplicate->SetEnabled( bHasSel );
	if ( m_pBtnDelete ) m_pBtnDelete->SetEnabled( bHasSel );
	if ( m_pBtnAimCrosshair ) m_pBtnAimCrosshair->SetEnabled( bHasSel );
	if ( m_pBtnMatchCam ) m_pBtnMatchCam->SetEnabled( bHasSel );
	if ( m_pBtnFocus ) m_pBtnFocus->SetEnabled( bHasSel );
	if ( m_pBtnPrevLight ) m_pBtnPrevLight->SetEnabled( bHasLights );
	if ( m_pBtnNextLight ) m_pBtnNextLight->SetEnabled( bHasLights );
	if ( m_pBtnUndo ) m_pBtnUndo->SetEnabled( pEd->CanUndo() );
	if ( m_pBtnRedo ) m_pBtnRedo->SetEnabled( pEd->CanRedo() );
	if ( m_pBtnRevertVmf ) m_pBtnRevertVmf->SetEnabled( pEd->HasLastSavedState() );
}

void CVGUILightEditor_Controls::OnClose()
{
	PostActionSignal( new KeyValues( "CloseEditor" ) );
}

void CVGUILightEditor_Controls::OnKeyCodeTyped( KeyCode code )
{
	if ( code == KEY_ESCAPE )
	{
		PostActionSignal( new KeyValues( "CloseEditor" ) );
		return;
	}
	BaseClass::OnKeyCodeTyped( code );
}

void CVGUILightEditor_Controls::OnLevelSpawn()
{
	m_bSyncingState = true;
	m_pCBoxDbg->SilentActivateItemByRow( 0 );

	if ( CheckButton *pCheckEnabled = dynamic_cast<CheckButton*>( FindChildByName( "check_editor_enable" ) ) )
		pCheckEnabled->SetSelected( true );

	if ( RadioButton *pSelectLight = dynamic_cast<RadioButton*>( FindChildByName( "action_select" ) ) )
		pSelectLight->SetSelected( true );

	if ( CheckButton *pCheckDebugStats = dynamic_cast<CheckButton*>( FindChildByName( "check_def_stats" ) ) )
		pCheckDebugStats->SetSelected( r_deferred_light_stats.GetBool() );

	if ( m_pCheckShowCones )
		m_pCheckShowCones->SetSelected( true );
	if ( m_pCheckShowRadii )
		m_pCheckShowRadii->SetSelected( true );
	if ( m_pCheckAngleSnap )
		m_pCheckAngleSnap->SetSelected( false );

	m_bSyncingState = false;
	RefreshActionButtons();
}

void CVGUILightEditor_Controls::PerformLayout()
{
	const int iFrameWide = 284;
	const int iFrameTall = 684;
	const int iX = 10;
	const int iW = iFrameWide - iX * 2;
	const int iGap = 6;
	const int iHalfW = ( iW - iGap ) / 2;

	if ( GetWide() != iFrameWide || GetTall() != iFrameTall )
		SetSize( iFrameWide, iFrameTall );

	BaseClass::PerformLayout();

	if ( !m_pButtonCloseEditor )
		return;

	int y = 26;
	SetChildBoundsIfFound( this, "check_editor_enable", iX, y, iW, 20 ); y += 22;

	// Tool radios (2x2 compact grid saves vertical space cleanly at 720p & 1080p)
	SetChildBoundsIfFound( this, "Label1", iX, y, iW, 16 ); y += 17;
	SetChildBoundsIfFound( this, "action_select",    iX,             y, iHalfW, 20 );
	SetChildBoundsIfFound( this, "action_add",       iX + iHalfW + iGap, y, iHalfW, 20 ); y += 21;
	SetChildBoundsIfFound( this, "action_translate", iX,             y, iHalfW, 20 );
	SetChildBoundsIfFound( this, "action_rotate",    iX + iHalfW + iGap, y, iHalfW, 20 ); y += 26;

	// Quick actions (5 clean 2-col rows)
	m_pLabelActions->SetBounds( iX, y, iW, 16 ); y += 17;
	m_pBtnDuplicate->SetBounds( iX, y, iHalfW, 22 );
	m_pBtnDelete->SetBounds( iX + iHalfW + iGap, y, iHalfW, 22 ); y += 25;
	m_pBtnUndo->SetBounds( iX, y, iHalfW, 22 );
	m_pBtnRedo->SetBounds( iX + iHalfW + iGap, y, iHalfW, 22 ); y += 25;
	m_pBtnAimCrosshair->SetBounds( iX, y, iHalfW, 22 );
	m_pBtnMatchCam->SetBounds( iX + iHalfW + iGap, y, iHalfW, 22 ); y += 25;
	m_pBtnFocus->SetBounds( iX, y, iHalfW, 22 );
	m_pBtnPlaceCrosshair->SetBounds( iX + iHalfW + iGap, y, iHalfW, 22 ); y += 25;
	m_pBtnPrevLight->SetBounds( iX, y, iHalfW, 22 );
	m_pBtnNextLight->SetBounds( iX + iHalfW + iGap, y, iHalfW, 22 ); y += 29;

	// Presets
	m_pLabelPresets->SetBounds( iX, y, iW, 16 ); y += 17;
	const int iApplyW = 58;
	m_pCBoxPreset->SetBounds( iX, y, iW - iApplyW - iGap, 22 );
	m_pBtnApplyPreset->SetBounds( iX + iW - iApplyW, y, iApplyW, 22 ); y += 29;

	// Snap & visualizers
	m_pLabelSnap->SetBounds( iX, y, iW, 16 ); y += 17;
	m_pCBoxGridSnap->SetBounds( iX, y, iW - 74 - iGap, 22 );
	m_pCheckAngleSnap->SetBounds( iX + iW - 74, y, 74, 22 ); y += 24;
	m_pCheckShowCones->SetBounds( iX, y, iHalfW, 20 );
	m_pCheckShowRadii->SetBounds( iX + iHalfW + iGap, y, iHalfW, 20 ); y += 27;

	// Windows
	SetChildBoundsIfFound( this, "Button3", iX, y, iHalfW, 23 ); // Properties
	SetChildBoundsIfFound( this, "Button4", iX + iHalfW + iGap, y, iHalfW, 23 ); y += 26; // Global light
	m_pButtonTimecycleWeather->SetBounds( iX, y, iW, 23 ); y += 26;
	m_pButtonShadowSettings->SetBounds( iX, y, iW, 23 ); y += 30;

	// VMF handling (Load, Revert, Save, Save As - never locked!)
	SetChildBoundsIfFound( this, "Label2", iX, y, iW, 16 ); y += 17;
	SetChildBoundsIfFound( this, "Button1", iX, y, iHalfW, 23 ); // Load VMF...
	m_pBtnRevertVmf->SetBounds( iX + iHalfW + iGap, y, iHalfW, 23 ); y += 26;
	SetChildBoundsIfFound( this, "Button2", iX, y, iHalfW, 23 ); // Save VMF
	m_pBtnSaveAs->SetBounds( iX + iHalfW + iGap, y, iHalfW, 23 ); y += 30;

	// Debug
	SetChildBoundsIfFound( this, "Label3", iX, y, iW, 16 ); y += 17;
	SetChildBoundsIfFound( this, "check_def_stats", iX, y, iW, 20 ); y += 22;
	m_pCBoxDbg->SetBounds( iX, y, iW, 23 ); y += 32;

	// Close editor (no dead gap!)
	m_pButtonCloseEditor->SetBounds( iX, iFrameTall - 34, iW, 25 );

	int sw = 1920, sh = 1080;
	engine->GetScreenSize( sw, sh );
	int x, py;
	GetPos( x, py );
	if ( !m_bPositioned )
	{
		m_bPositioned = true;
		SetPos( 10, Max( 8, ( sh - iFrameTall ) / 2 - 10 ) );
	}
	else if ( py + iFrameTall > sh - 26 )
	{
		SetPos( x, Max( 4, sh - iFrameTall - 28 ) );
	}
}

void CVGUILightEditor_Controls::OnRadioButtonChecked( Panel *panel )
{
	if ( m_bSyncingState || !panel )
		return;

	RadioButton *pRadioButton = dynamic_cast<RadioButton*>( panel );
	if ( !pRadioButton )
		return;

	const int iSubPos = pRadioButton->GetSubTabPosition();
	if ( iSubPos < 0 || iSubPos >= CLightingEditor::EDITORINTERACTION_COUNT )
		return;

	const CLightingEditor::EDITORINTERACTION_MODE mode = (CLightingEditor::EDITORINTERACTION_MODE)iSubPos;
	GetLightingEditor()->SetEditorInteractionMode( mode );

	if ( mode != CLightingEditor::EDITORINTERACTION_SELECT && !GetLightingEditor()->IsEditorActive() )
	{
		m_bSyncingState = true;
		if ( CheckButton *pCheckEnabled = dynamic_cast<CheckButton*>( FindChildByName( "check_editor_enable" ) ) )
			pCheckEnabled->SetSelected( true );
		m_bSyncingState = false;
		GetLightingEditor()->SetEditorActive( true, true, true );
	}
}

void CVGUILightEditor_Controls::OnCheckButtonChecked( Panel *panel )
{
	if ( !panel || m_bSyncingState )
		return;

	const char *pszName = panel->GetName();
	CheckButton *pCheck = dynamic_cast<CheckButton*>( panel );
	if ( !pCheck )
		return;
	const bool bChecked = pCheck->IsSelected();

	if ( !Q_stricmp( pszName, "check_editor_enable" ) )
	{
		GetLightingEditor()->SetEditorActive( bChecked, true, true );
		GetLightingEditor()->SetStatusMessage( bChecked ? "Editor active" : "Editor preview paused (world lights)" );
	}
	else if ( !Q_stricmp( pszName, "check_def_stats" ) )
	{
		r_deferred_light_stats.SetValue( bChecked ? 1 : 0 );
	}
	else if ( panel == m_pCheckAngleSnap )
	{
		GetLightingEditor()->SetAngleSnap( bChecked ? 15.0f : 0.0f );
	}
	else if ( panel == m_pCheckShowCones )
	{
		GetLightingEditor()->SetShowCones( bChecked );
	}
	else if ( panel == m_pCheckShowRadii )
	{
		GetLightingEditor()->SetShowRadii( bChecked );
	}
}

void CVGUILightEditor_Controls::OnTextChanged( Panel *panel )
{
	if ( m_bSyncingState || !panel )
		return;

	if ( m_pCBoxDbg == panel )
	{
		const int idx = clamp( m_pCBoxDbg->GetActiveItem(), 0, (int)CLightingEditor::EDITOR_DBG_COUNT - 1 );
		GetLightingEditor()->SetDebugMode( (CLightingEditor::EDITOR_DBG_MODES)idx );
		RequestFocus();
	}
	else if ( m_pCBoxGridSnap == panel )
	{
		const int idx = clamp( m_pCBoxGridSnap->GetActiveItem(), 0, ARRAYSIZE( kGridSnapOptions ) - 1 );
		GetLightingEditor()->SetGridSnap( kGridSnapOptions[idx] );
		RequestFocus();
	}
}

void CVGUILightEditor_Controls::OnCommand( const char *pCmd )
{
	if ( DeferredVerboseLevel() >= 2 )
		DevMsg( "CVGUILightEditor_Controls::OnCommand: %s\n", pCmd );

	// Radio buttons already dispatch via OnRadioButtonChecked - avoid double dispatch.
	if ( !Q_stricmp( pCmd, "select" ) || !Q_stricmp( pCmd, "add" ) ||
		!Q_stricmp( pCmd, "translate" ) || !Q_stricmp( pCmd, "rotate" ) )
	{
		return;
	}

	if ( !Q_stricmp( pCmd, "loadvmf" ) )
	{
		OnLoadVmf();
	}
	else if ( !Q_stricmp( pCmd, "revertvmf" ) )
	{
		if ( GetLightingEditor()->HasLastSavedState() )
		{
			QueryBox *pQueryBox = new QueryBox( "Revert Lights",
				"Revert all editor lights back to the last loaded/saved state?", this );
			pQueryBox->AddActionSignalTarget( this );
			pQueryBox->SetOKCommand( new KeyValues( "Command", "command", "loadlast_confirm" ) );
			pQueryBox->SetCancelCommand( new KeyValues( "Command", "command", "loadlast_abort" ) );
			pQueryBox->DoModal();
		}
	}
	else if ( !Q_stricmp( pCmd, "savevmf" ) )
	{
		if ( GetLightingEditor()->GetCurrentVmfPath() && *GetLightingEditor()->GetCurrentVmfPath() )
		{
			QueryBox *pQueryBox = new QueryBox( "Save VMF",
				VarArgs( "Patch light entities in:\n%s\n\n(A .bak backup will be written first.)", GetLightingEditor()->GetCurrentVmfPath() ), this );
			pQueryBox->AddActionSignalTarget( this );
			pQueryBox->SetOKCommand( new KeyValues( "Command", "command", "savevmf_confirm" ) );
			pQueryBox->SetCancelCommand( new KeyValues( "Command", "command", "savevmf_abort" ) );
			pQueryBox->DoModal();
		}
		else
		{
			OpenVmfFileDialogForSave();
		}
	}
	else if ( !Q_stricmp( pCmd, "savevmf_as" ) )
	{
		OpenVmfFileDialogForSave();
	}
	else if ( !Q_stricmp( pCmd, "savevmf_confirm" ) )
	{
		if ( GetLightingEditor()->GetCurrentVmfPath() && *GetLightingEditor()->GetCurrentVmfPath() )
		{
			GetLightingEditor()->SaveToVmf( GetLightingEditor()->GetCurrentVmfPath(), true );
			PostActionSignal( new KeyValues( "VmfPathChanged" ) );
			RefreshActionButtons();
		}
	}
	else if ( !Q_stricmp( pCmd, "savevmf_abort" ) || !Q_stricmp( pCmd, "loadlast_abort" ) )
	{
		// no-op
	}
	else if ( !Q_stricmp( pCmd, "autoload_confirm" ) )
	{
		char tmp[MAX_PATH * 4];
		if ( BuildCurrentVmfPath( tmp, sizeof( tmp ) ) && g_pFullFileSystem->FileExists( tmp ) )
			LoadVmf( tmp );
		else
			OpenVmfFileDialog();
	}
	else if ( !Q_stricmp( pCmd, "autoload_abort" ) )
	{
		OpenVmfFileDialog();
	}
	else if ( !Q_stricmp( pCmd, "loadlast_confirm" ) )
	{
		if ( GetLightingEditor()->LoadLastSavedState() )
		{
			PostActionSignal( new KeyValues( "VmfPathChanged" ) );
			PostActionSignal( new KeyValues( "LightSelectionChanged" ) );
			RefreshActionButtons();
		}
	}
	else if ( !Q_stricmp( pCmd, "toggleprops" ) )
	{
		PostActionSignal( new KeyValues( "ToggleEditorProperties" ) );
	}
	else if ( !Q_stricmp( pCmd, "editglobal" ) )
	{
		PostActionSignal( new KeyValues( "EditGlobalLight" ) );
	}
	else if ( !Q_stricmp( pCmd, "edittimecycleweather" ) )
	{
		PostActionSignal( new KeyValues( "EditTimecycleWeather" ) );
	}
	else if ( !Q_stricmp( pCmd, "editshadowsettings" ) )
	{
		engine->ClientCmd_Unrestricted( "deferred_shadow_settings\n" );
	}
	else if ( !Q_stricmp( pCmd, "closeeditor" ) )
	{
		PostActionSignal( new KeyValues( "CloseEditor" ) );
	}
	else if ( !Q_stricmp( pCmd, "editor_duplicate" ) ||
		!Q_stricmp( pCmd, "editor_delete" ) ||
		!Q_stricmp( pCmd, "editor_undo" ) ||
		!Q_stricmp( pCmd, "editor_redo" ) ||
		!Q_stricmp( pCmd, "editor_aim" ) ||
		!Q_stricmp( pCmd, "editor_matchcam" ) ||
		!Q_stricmp( pCmd, "editor_focus" ) ||
		!Q_stricmp( pCmd, "editor_place_crosshair" ) ||
		!Q_stricmp( pCmd, "editor_prev" ) ||
		!Q_stricmp( pCmd, "editor_next" ) )
	{
		KeyValues *pMsg = new KeyValues( "EditorAction" );
		pMsg->SetString( "action", pCmd );
		PostActionSignal( pMsg );
	}
	else if ( !Q_stricmp( pCmd, "editor_apply_preset" ) )
	{
		const int idx = m_pCBoxPreset ? clamp( m_pCBoxPreset->GetActiveItem(), 0, CLightingEditor::GetPresetCount() - 1 ) : 0;
		KeyValues *pMsg = new KeyValues( "EditorAction" );
		pMsg->SetString( "action", "editor_apply_preset" );
		pMsg->SetString( "preset", CLightingEditor::GetPresetId( idx ) );
		PostActionSignal( pMsg );
	}
	else
	{
		BaseClass::OnCommand( pCmd );
	}
}

void CVGUILightEditor_Controls::OnLoadVmf()
{
	// Always allow picking ANY VMF file (Revert is now its own dedicated button!).
	char tmp[MAX_PATH * 4];
	const bool bHasCurrent = ( GetLightingEditor()->GetCurrentVmfPath() && *GetLightingEditor()->GetCurrentVmfPath() );
	bool bValidAutoPath = false;

	if ( !bHasCurrent && BuildCurrentVmfPath( tmp, sizeof( tmp ) ) )
		bValidAutoPath = g_pFullFileSystem->FileExists( tmp );

	if ( bValidAutoPath )
	{
		QueryBox *pQueryBox = new QueryBox( "Load VMF",
			VarArgs( "Load matching map VMF?\n%s\n\n(Click Cancel to browse for another file.)", tmp ), this );
		pQueryBox->AddActionSignalTarget( this );
		pQueryBox->SetOKCommand( new KeyValues( "Command", "command", "autoload_confirm" ) );
		pQueryBox->SetCancelCommand( new KeyValues( "Command", "command", "autoload_abort" ) );
		pQueryBox->DoModal();
	}
	else
	{
		OpenVmfFileDialog();
	}
}

void CVGUILightEditor_Controls::BuildVmfPath( char *pszOut, int maxlen, bool bMakeRelative )
{
	char tmp[MAX_PATH * 4];
	char tmp2[MAX_PATH * 4];

	if ( Q_strcmp( r_deferred_light_editor_defaultvmfpath.GetString(), "" ) != 0 &&
		g_pFullFileSystem->IsDirectory( r_deferred_light_editor_defaultvmfpath.GetString() ) )
	{
		Q_strncpy( tmp, r_deferred_light_editor_defaultvmfpath.GetString(), sizeof( tmp ) );
	}
	else
	{
		Q_snprintf( tmp, sizeof( tmp ), "%s/mapsrc", engine->GetGameDirectory() );
		Q_FixSlashes( tmp );
	}

	if ( bMakeRelative && g_pFullFileSystem->FullPathToRelativePath( tmp, tmp2, sizeof( tmp2 ) ) )
		Q_strncpy( tmp, tmp2, sizeof( tmp ) );
	else if ( !bMakeRelative && g_pFullFileSystem->RelativePathToFullPath( tmp, "MOD", tmp2, sizeof( tmp2 ) ) )
		Q_strncpy( tmp, tmp2, sizeof( tmp ) );

	Q_snprintf( pszOut, maxlen, "%s", tmp );
}

bool CVGUILightEditor_Controls::BuildCurrentVmfPath( char *pszOut, int maxlen )
{
	const char *pszLevelname = UTIL_GetLevelFileName();
	if ( !pszLevelname || !*pszLevelname )
		return false;

	char szBaseLevelName[MAX_PATH];
	Q_FileBase( pszLevelname, szBaseLevelName, sizeof( szBaseLevelName ) );

	char tmp[MAX_PATH * 4];
	char tmp2[MAX_PATH * 4];

	BuildVmfPath( tmp2, sizeof( tmp2 ) );
	Q_snprintf( tmp, sizeof( tmp ), "%s/%s.vmf", tmp2, szBaseLevelName );
	Q_FixSlashes( tmp );

	if ( g_pFullFileSystem->FullPathToRelativePath( tmp, tmp2, sizeof( tmp2 ) ) )
		Q_strncpy( tmp, tmp2, sizeof( tmp ) );

	Q_snprintf( pszOut, maxlen, "%s", tmp );
	return true;
}

void CVGUILightEditor_Controls::OpenVmfFileDialog()
{
	m_bFileDialogForSave = false;

	char szVmfPath[MAX_PATH * 4];
	BuildVmfPath( szVmfPath, sizeof( szVmfPath ), false );

	if ( m_pFileVmf != NULL )
		m_pFileVmf->DeletePanel();

	m_pFileVmf = new FileOpenDialog( this, "Open VMF", FOD_OPEN );
	m_pFileVmf->SetDeleteSelfOnClose( false );
	m_pFileVmf->AddFilter( "*.vmf", "*.vmf", true );
	m_pFileVmf->AddActionSignalTarget( this );
	m_pFileVmf->SetStartDirectoryContext( "VMFContext", szVmfPath );
	m_pFileVmf->DoModal( false );
	m_pFileVmf->Activate();
}

void CVGUILightEditor_Controls::OpenVmfFileDialogForSave()
{
	m_bFileDialogForSave = true;

	char szVmfPath[MAX_PATH * 4];
	BuildVmfPath( szVmfPath, sizeof( szVmfPath ), false );

	if ( m_pFileVmf != NULL )
		m_pFileVmf->DeletePanel();

	m_pFileVmf = new FileOpenDialog( this, "Save VMF As", FOD_SAVE );
	m_pFileVmf->SetDeleteSelfOnClose( false );
	m_pFileVmf->AddFilter( "*.vmf", "*.vmf", true );
	m_pFileVmf->AddActionSignalTarget( this );
	m_pFileVmf->SetStartDirectoryContext( "VMFContext", szVmfPath );
	m_pFileVmf->DoModal( false );
	m_pFileVmf->Activate();
}

void CVGUILightEditor_Controls::OnFileSelected( KeyValues *pKV )
{
	const char *pszFullpath = pKV->GetString( "fullpath" );

	if ( m_bFileDialogForSave )
	{
		m_bFileDialogForSave = false;
		if ( GetLightingEditor()->SaveToVmf( pszFullpath, true ) )
			PostActionSignal( new KeyValues( "VmfPathChanged" ) );
		RefreshActionButtons();
	}
	else
	{
		LoadVmf( pszFullpath );
	}
}

void CVGUILightEditor_Controls::LoadVmf( const char *pszPath )
{
	if ( GetLightingEditor()->LoadVmf( pszPath ) )
	{
		PostActionSignal( new KeyValues( "VmfPathChanged" ) );
		PostActionSignal( new KeyValues( "LightSelectionChanged" ) );
	}
	RefreshActionButtons();
}
