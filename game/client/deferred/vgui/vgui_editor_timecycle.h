#ifndef C_VGUI_EDITOR_TIMECYCLE_H
#define C_VGUI_EDITOR_TIMECYCLE_H


#include "vgui_controls/Frame.h"

namespace vgui
{
	class ComboBox;
	class Label;
	class CheckButton;
	class Button;
	class Slider;
}


// HL2RPM: "Time of day and weather" window. Unified single instance used by both
// standalone F1 and the full deferred light editor.
class CVGUILightEditor_Timecycle : public vgui::Frame
{
	DECLARE_CLASS_SIMPLE( CVGUILightEditor_Timecycle, vgui::Frame );

public:

	CVGUILightEditor_Timecycle( vgui::Panel *pParent );
	~CVGUILightEditor_Timecycle();

	void OpenEditor();

protected:

	void OnThink();
	void PerformLayout();
	void OnCommand( const char *pszCommand );
	void OnKeyCodeTyped( vgui::KeyCode code );
	void OnClose();

	MESSAGE_FUNC_PTR( OnTextChanged, "TextChanged", panel );
	MESSAGE_FUNC_PTR( OnCheckButtonChecked, "CheckButtonChecked", panel );
	MESSAGE_FUNC_PARAMS( OnSliderMoved, "SliderMoved", data );
	MESSAGE_FUNC_PARAMS( OnSliderDragStart, "SliderDragStart", data );
	MESSAGE_FUNC_PARAMS( OnSliderDragEnd, "SliderDragEnd", data );

private:

	void PopulateCombos();
	void PopulateSkyboxCombo();
	void PopulateShadingModeCombo();
	void PopulateShadowStyleCombo();
	void UpdateForwardPlusControls();
	void RefreshFromTimecycle();
	void RefreshCurrentTimeDisplay();
	void RefreshWeatherDisplay();
	void RefreshForwardPlusDisplay();
	void ApplyTimeOfDay( int iQuarterHours );
	void ApplyTimeScale();
	void ApplyWeather();
	void ApplySkyboxPreset();
	void ApplyShadingMode();
	void ApplyShadowStyle();
	void SetSliderTimeLabel( int iQuarterHours );
	void SelectItemByValue( vgui::ComboBox *pCombo, const char *pszValue );

	bool m_bRefreshing;
	bool m_bDraggingTime;
	bool m_bPositioned;
	bool m_bLastForwardPlusUI;
	bool m_bWasBaking;
	float m_flNextTimeApply;
	float m_flIgnoreClockUntil;
	int m_iPendingQuarterHours;
	int m_iLastDisplayedHour;
	int m_iLastDisplayedMinute;
	int m_iLastWeatherTarget;
	int m_iLastWeatherPercent;
	int m_iLastShadingMode;
	int m_iLastShadowStyle;
	int m_iLastSkyboxCount;
	bool m_bLastShadingModeRu;
	bool m_bLastShadowStyleRu;
	char m_szLastSkyboxPreset[64];
	char m_szLastBakeStatus[192];

	vgui::Label *m_pLabelCurrentTimeTitle;
	vgui::Label *m_pLabelCurrentTimeValue;
	vgui::Label *m_pLabelTimeOfDay;
	vgui::Label *m_pLabelSliderTime;
	vgui::Label *m_pLabelTimeScale;
	vgui::Label *m_pLabelWeatherState;
	vgui::Label *m_pLabelWeatherPreset;
	vgui::Label *m_pLabelWeatherTransition;
	vgui::Label *m_pLabelSkyboxPreset;
	vgui::Label *m_pLabelShadingMode;
	vgui::Label *m_pLabelShadowStyle;
	vgui::Label *m_pLabelBakeStatus;

	vgui::Slider *m_pSliderTime;
	vgui::ComboBox *m_pComboTimeScale;
	vgui::ComboBox *m_pComboWeatherPreset;
	vgui::ComboBox *m_pComboWeatherTransition;
	vgui::ComboBox *m_pComboSkyboxPreset;
	vgui::ComboBox *m_pComboShadingMode;
	vgui::ComboBox *m_pComboShadowStyle;

	vgui::CheckButton *m_pCheckAutoWeather;
	vgui::Button *m_pButtonNextWeather;
	vgui::Button *m_pButtonLightning;
	vgui::Button *m_pButtonRebakeGIPCC;
	vgui::Button *m_pButtonLightEditor;
	vgui::Button *m_pButtonClose;
};

// Unified time/weather window (shared by standalone F1 and Light Editor button)
void TimeWeatherPanel_Toggle();
void TimeWeatherPanel_Open();
void TimeWeatherPanel_Close();
void TimeWeatherPanel_Destroy();
bool TimeWeatherPanel_IsVisible();
vgui::VPANEL TimeWeatherPanel_GetVPanel();

// Implemented in vgui_editor_root.cpp so "Light editor" button never accidentally closes an already-open Light Editor.
bool DeferredLightEditor_IsVisible();
void DeferredLightEditor_Open();


#endif
