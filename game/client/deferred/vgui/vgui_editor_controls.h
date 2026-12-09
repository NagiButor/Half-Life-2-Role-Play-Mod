#ifndef C_VGUI_EDITOR_CONTROLS_H
#define C_VGUI_EDITOR_CONTROLS_H


#include "vgui_controls/Frame.h"

namespace vgui
{
	class Button;
	class CheckButton;
	class ComboBox;
	class FileOpenDialog;
	class Label;
}


class CVGUILightEditor_Controls : public vgui::Frame
{
	DECLARE_CLASS_SIMPLE( CVGUILightEditor_Controls, vgui::Frame );

public:

	CVGUILightEditor_Controls( vgui::Panel *pParent );
	~CVGUILightEditor_Controls();

	void SyncEditorState( bool bActive );
	void RefreshActionButtons();

protected:

	void PerformLayout();
	void OnClose();
	void OnKeyCodeTyped( vgui::KeyCode code );

	MESSAGE_FUNC( OnLevelSpawn, "LevelSpawn" );

	MESSAGE_FUNC_PTR( OnRadioButtonChecked, "RadioButtonChecked", panel );
	MESSAGE_FUNC_PTR( OnCheckButtonChecked, "CheckButtonChecked", panel );
	MESSAGE_FUNC_PTR( OnTextChanged, "TextChanged", panel );

	MESSAGE_FUNC_PARAMS( OnFileSelected, "FileSelected", pKV );

	void OnCommand( const char *pCmd );

private:

	void OnLoadVmf();
	void LoadVmf( const char *pszPath );

	void BuildVmfPath( char *pszOut, int maxlen, bool bMakeRelative = true );
	bool BuildCurrentVmfPath( char *pszOut, int maxlen );
	void OpenVmfFileDialog();
	void OpenVmfFileDialogForSave();

	bool m_bFileDialogForSave;
	bool m_bSyncingState;
	bool m_bPositioned;

	vgui::FileOpenDialog *m_pFileVmf;
	vgui::ComboBox *m_pCBoxDbg;
	vgui::ComboBox *m_pCBoxPreset;
	vgui::ComboBox *m_pCBoxGridSnap;

	vgui::Label *m_pLabelActions;
	vgui::Label *m_pLabelPresets;
	vgui::Label *m_pLabelSnap;

	vgui::CheckButton *m_pCheckAngleSnap;
	vgui::CheckButton *m_pCheckShowCones;
	vgui::CheckButton *m_pCheckShowRadii;

	vgui::Button *m_pBtnApplyPreset;
	vgui::Button *m_pBtnDuplicate;
	vgui::Button *m_pBtnDelete;
	vgui::Button *m_pBtnUndo;
	vgui::Button *m_pBtnRedo;
	vgui::Button *m_pBtnAimCrosshair;
	vgui::Button *m_pBtnMatchCam;
	vgui::Button *m_pBtnFocus;
	vgui::Button *m_pBtnPlaceCrosshair;
	vgui::Button *m_pBtnPrevLight;
	vgui::Button *m_pBtnNextLight;

	vgui::Button *m_pBtnSaveAs;
	vgui::Button *m_pBtnRevertVmf;

	vgui::Button *m_pButtonTimecycleWeather;
	vgui::Button *m_pButtonShadowSettings;
	vgui::Button *m_pButtonCloseEditor;
};

#endif
