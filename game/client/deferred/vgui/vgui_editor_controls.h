#ifndef C_VGUI_EDITOR_CONTROLS_H
#define C_VGUI_EDITOR_CONTROLS_H


#include "vgui_controls/Frame.h"

namespace vgui
{
	class Button;
	class ComboBox;
	class DirectorySelectDialog;
	class FileOpenDialog;
}


class CVGUILightEditor_Controls : public vgui::Frame
{
	DECLARE_CLASS_SIMPLE( CVGUILightEditor_Controls, vgui::Frame );

public:

	CVGUILightEditor_Controls( vgui::Panel *pParent );
	~CVGUILightEditor_Controls();

	void SyncEditorState( bool bActive );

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
	vgui::DirectorySelectDialog *m_pDirVmf;
	vgui::ComboBox *m_pCBoxDbg;
	vgui::Button *m_pButtonTimecycleWeather;
	vgui::Button *m_pButtonCloseEditor;
};

#endif
