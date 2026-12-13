#ifndef C_VGUI_EDITOR_PROPS_H
#define C_VGUI_EDITOR_PROPS_H


#include "vgui_controls/Frame.h"


class CVGUILightEditor_Properties : public vgui::Frame
{
	DECLARE_CLASS_SIMPLE( CVGUILightEditor_Properties, vgui::Frame );

public:

	CVGUILightEditor_Properties( vgui::Panel *pParent );
	~CVGUILightEditor_Properties();

	void SendPropertiesToRoot();

	enum PROPERTYMODE
	{
		PROPERTYMODE_LIGHT = 0,
		PROPERTYMODE_GLOBAL,
	};

	PROPERTYMODE GetPropertyMode();
	void SetPropertyMode( PROPERTYMODE mode );
	void OnRequestPropertyLayout( PROPERTYMODE mode );

	void RefreshFromSelection( bool bAutoShow = false );
	bool IsAnyModalChildOpen();

	// Programmatic UI-path entrypoints (used by automated deferred_editor_cmd tests so they
	// exercise the exact same VGUI property widgets as interactive mouse/keyboard input).
	bool SetLightTypeViaUI( int iType, bool bSimulateKeyboard = false );
	bool SetSpawnflagViaUI( int iFlagBit, bool bSet );
	bool SetConeViaUI( float flInnerDeg, float flOuterDeg );
	bool SetFloatParamViaUI( int param, float flVal );
	bool SetIntParamViaUI( int param, int iVal );
	bool SetCookieViaUI( const char *pszCookiePath );

protected:

	void OnSizeChanged( int newWide, int newTall );
	void OnKeyCodeTyped( vgui::KeyCode code );
	void PerformLayout();

	MESSAGE_FUNC_PTR( OnPropertyChanged, "PropertyChanged", panel );
	MESSAGE_FUNC_PTR( OnTextChanged, "TextChanged", panel );
	MESSAGE_FUNC_PTR( OnCheckButtonChecked, "CheckButtonChecked", panel );
	MESSAGE_FUNC( OnLightSelectionChanged, "LightSelectionChanged" );
	MESSAGE_FUNC( OnFileLoaded, "FileLoaded" );

private:

	PROPERTYMODE m_iPropMode;
	bool m_bUpdatingUI;

	vgui::PanelListPanel *m_pListRoot;

	CUtlVector< Panel* > m_hProperties;

	void FlushProperties();
	void UpdatePropertyVisibility();
	void UpdateWindowTitle();
	void UpdateVolumeSamplesLabel();

	void CreateProperties();
	void CreateProperties_LightEntity();
	void CreateProperties_GlobalLight();
	void AddPropertyToList( Panel *panel );

	void PropertiesReadAll();
	void RefreshGlobalLightData();
	void SyncPropertiesFromSelectionValues();

	KeyValues *AllocKVFromVisible();
};


#endif
