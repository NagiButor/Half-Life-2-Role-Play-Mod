
#include "cbase.h"
#include "deferred/deferred_shared_common.h"

#include "ienginevgui.h"
#include "igamesystem.h"
#include <vgui/IVGui.h>
#include <vgui/ISurface.h>
#include <vgui_controls/Frame.h>
#include <vgui_controls/ComboBox.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/MessageBox.h>

#include "tier0/memdbgon.h"

using namespace vgui;

extern ConVar r_csm_quality;
extern ConVar r_deferred_shadow_quality_pointspot;

namespace
{
	void AddQualityItems( ComboBox *pCombo )
	{
		static const char *s_pszNames[] = { "Very Low", "Low", "Medium", "High", "Very High", "Ultra" };
		for ( int i = 0; i < ARRAYSIZE( s_pszNames ); ++i )
		{
			KeyValues *pKV = new KeyValues( "q", "val", VarArgs( "%d", i ) );
			pCombo->AddItem( s_pszNames[i], pKV );
			pKV->deleteThis(); // MenuItem::SetUserData copies the KeyValues.
		}
	}
}

// ---------------------------------------------------------------
// Shadow settings panel - opened via "deferred_shadow_settings"
// console command or from the Deferred Light Editor panel.
// ---------------------------------------------------------------
class CDeferredShadowSettings : public Frame
{
	DECLARE_CLASS_SIMPLE( CDeferredShadowSettings, Frame );

public:
	CDeferredShadowSettings( VPANEL parent );
	~CDeferredShadowSettings() {}

	virtual void Activate();
	virtual void OnCommand( const char *command );
	virtual void OnKeyCodeTyped( KeyCode code );

private:
	ComboBox *m_pCSMQuality;
	ComboBox *m_pPointSpotQuality;
	int m_iOrigCSMQuality;
	int m_iOrigPointSpotQuality;
};

static vgui::DHANDLE< CDeferredShadowSettings > g_hShadowSettingsPanel;

static class CShadowSettingsCleanup : public CAutoGameSystem
{
public:
	CShadowSettingsCleanup() : CAutoGameSystem( "ShadowSettingsCleanup" ) {}
	virtual void Shutdown()
	{
		if ( g_hShadowSettingsPanel.Get() )
			g_hShadowSettingsPanel->MarkForDeletion();
		g_hShadowSettingsPanel = NULL;
	}
} s_ShadowSettingsCleanup;

// ---------------------------------------------------------------
CDeferredShadowSettings::CDeferredShadowSettings( VPANEL parent )
	: BaseClass( NULL, "DeferredShadowSettings" )
	, m_pCSMQuality( NULL )
	, m_pPointSpotQuality( NULL )
	, m_iOrigCSMQuality( 5 )
	, m_iOrigPointSpotQuality( 5 )
{
	SetParent( parent );
	SetTitle( "Shadow Settings", true );
	SetSizeable( false );
	SetMoveable( true );
	SetDeleteSelfOnClose( false );
	SetVisible( false );
	SetCloseButtonVisible( true );

	SetSize( 352, 184 );
	MoveToCenterOfScreen();

	Label *pCSMLabel = new Label( this, "CSMQualityLabel", "Sun Shadow Quality:" );
	pCSMLabel->SetBounds( 20, 38, 162, 24 );

	m_pCSMQuality = new ComboBox( this, "CSMQualityCombo", 6, false );
	AddQualityItems( m_pCSMQuality );
	m_pCSMQuality->SetBounds( 192, 38, 140, 24 );

	Label *pPointSpotLabel = new Label( this, "PointSpotShadowQualityLabel", "Point/Spot Shadow Quality:" );
	pPointSpotLabel->SetBounds( 20, 72, 162, 24 );

	m_pPointSpotQuality = new ComboBox( this, "PointSpotShadowQualityCombo", 6, false );
	AddQualityItems( m_pPointSpotQuality );
	m_pPointSpotQuality->SetBounds( 192, 72, 140, 24 );

	Button *pOK = new Button( this, "OKButton", "OK", this, "OK" );
	pOK->SetBounds( 162, 134, 80, 26 );

	Button *pCancel = new Button( this, "CancelButton", "Cancel", this, "Cancel" );
	pCancel->SetBounds( 252, 134, 80, 26 );

	m_iOrigCSMQuality = 5;
	m_iOrigPointSpotQuality = 5;
}

// ---------------------------------------------------------------
void CDeferredShadowSettings::Activate()
{
	BaseClass::Activate();
	MakePopup();
	MoveToFront();
	RequestFocus();

	m_iOrigCSMQuality = r_csm_quality.GetInt();
	m_iOrigPointSpotQuality = r_deferred_shadow_quality_pointspot.GetInt();
	m_pCSMQuality->SilentActivateItemByRow( clamp( m_iOrigCSMQuality, 0, 5 ) );
	m_pPointSpotQuality->SilentActivateItemByRow( clamp( m_iOrigPointSpotQuality, 0, 5 ) );
}

// ---------------------------------------------------------------
void CDeferredShadowSettings::OnKeyCodeTyped( KeyCode code )
{
	if ( code == KEY_ESCAPE )
	{
		OnCommand( "Cancel" );
		return;
	}
	BaseClass::OnKeyCodeTyped( code );
}

// ---------------------------------------------------------------
void CDeferredShadowSettings::OnCommand( const char *command )
{
	if ( !Q_stricmp( command, "OK" ) )
	{
		int newCSMQuality = m_iOrigCSMQuality;
		int newPointSpotQuality = m_iOrigPointSpotQuality;

		int idx = m_pCSMQuality->GetActiveItem();
		if ( idx >= 0 )
		{
			KeyValues *pKV = m_pCSMQuality->GetItemUserData( idx );
			if ( pKV )
				newCSMQuality = pKV->GetInt( "val", 5 );
		}

		idx = m_pPointSpotQuality->GetActiveItem();
		if ( idx >= 0 )
		{
			KeyValues *pKV = m_pPointSpotQuality->GetItemUserData( idx );
			if ( pKV )
				newPointSpotQuality = pKV->GetInt( "val", 5 );
		}

		r_csm_quality.SetValue( newCSMQuality );
		r_deferred_shadow_quality_pointspot.SetValue( newPointSpotQuality );

		const bool bSettingsChanged = newCSMQuality != m_iOrigCSMQuality || newPointSpotQuality != m_iOrigPointSpotQuality;
		if ( bSettingsChanged )
		{
			vgui::MessageBox *pRestartWarning = new vgui::MessageBox(
				"Restart Required",
				"For full shadow quality changes to take effect, restart the game.",
				this );
			pRestartWarning->AddActionSignalTarget( this );
			pRestartWarning->SetCommand( "ShadowRestartWarningAck" );
			pRestartWarning->DoModal();
			return;
		}

		Close();
	}
	else if ( !Q_stricmp( command, "ShadowRestartWarningAck" ) )
	{
		Close();
	}
	else if ( !Q_stricmp( command, "Cancel" ) )
	{
		r_csm_quality.SetValue( m_iOrigCSMQuality );
		r_deferred_shadow_quality_pointspot.SetValue( m_iOrigPointSpotQuality );
		Close();
	}
	else
	{
		BaseClass::OnCommand( command );
	}
}

// ---------------------------------------------------------------
CON_COMMAND( deferred_shadow_settings, "Open the deferred shadow settings panel" )
{
	if ( !g_hShadowSettingsPanel.Get() )
	{
		VPANEL parent = enginevgui->GetPanel( PANEL_INGAMESCREENS );
		if ( !parent )
			parent = enginevgui->GetPanel( PANEL_GAMEUIDLL );
		if ( !parent )
			parent = enginevgui->GetPanel( PANEL_CLIENTDLL );
		if ( !parent )
		{
			Warning( "deferred_shadow_settings: no suitable VGUI parent found.\n" );
			return;
		}
		g_hShadowSettingsPanel = new CDeferredShadowSettings( parent );
	}
	g_hShadowSettingsPanel->Activate();
}
