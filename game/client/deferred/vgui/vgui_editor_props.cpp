
#include "cbase.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/vgui/vgui_deferred.h"

#include "vgui_controls/Label.h"
#include "vgui_controls/Button.h"
#include "vgui_controls/ComboBox.h"
#include "vgui_controls/CheckButton.h"
#include "vgui_controls/Slider.h"
#include "vgui_controls/PanelListPanel.h"
#include "vgui_controls/ScrollBar.h"
#include "vgui_controls/TextEntry.h"
#include "vgui_controls/Tooltip.h"
#include "matsys_controls/colorpickerpanel.h"
#include "filesystem.h"

#include "tier0/memdbgon.h"

using namespace vgui;

namespace
{
	void ApplyTooltip( Panel *pPanel, const char *pszText )
	{
		if ( !pPanel || !pszText || !*pszText )
			return;
		BaseTooltip *pTip = pPanel->GetTooltip();
		if ( pTip )
		{
			pTip->SetText( pszText );
			pTip->SetEnabled( true );
		}
	}

	void FormatCompactFloat( float flVal, char *pszOut, int maxLen )
	{
		if ( !IsFinite( flVal ) )
			flVal = 0.0f;
		if ( fabsf( flVal ) < 0.0005f )
			flVal = 0.0f;

		Q_snprintf( pszOut, maxLen, "%.2f", flVal );
		char *pDot = strchr( pszOut, '.' );
		if ( pDot )
		{
			char *pEnd = pszOut + Q_strlen( pszOut ) - 1;
			while ( pEnd > pDot && *pEnd == '0' )
				*pEnd-- = '\0';
			if ( pEnd == pDot )
				*pEnd = '\0';
		}
	}

	int GetActiveVolumetricSampleCap()
	{
		static ConVarRef cvarVolSamples( "r_deferred_volumetrics_samples" );
		if ( cvarVolSamples.IsValid() )
			return Max( 12, cvarVolSamples.GetInt() );
		return 28;
	}
}

class VisibilityClient
{
public:
	virtual bool ShouldDraw() = 0;
	virtual VisibilityClient *ShallowCopy() = 0;
	virtual ~VisibilityClient() = default;
};

class Visibility_CheckButton : public VisibilityClient
{
public:
	Visibility_CheckButton( CheckButton *pTarget )
		: m_pTarget( pTarget )
	{
	}

	virtual bool ShouldDraw()
	{
		return m_pTarget && m_pTarget->IsSelected();
	}

	virtual VisibilityClient *ShallowCopy()
	{
		return new Visibility_CheckButton( *this );
	}
private:
	CheckButton *m_pTarget;
};

class Visibility_ComboBox : public VisibilityClient
{
public:
	Visibility_ComboBox( ComboBox *pTarget, int iValue )
		: m_pTarget( pTarget ), m_iValue( iValue )
	{
	}

	virtual bool ShouldDraw()
	{
		return m_pTarget && m_pTarget->GetActiveItem() == m_iValue;
	}

	virtual VisibilityClient *ShallowCopy()
	{
		return new Visibility_ComboBox( *this );
	}
private:
	ComboBox *m_pTarget;
	int m_iValue;
};

class PropertyClient
{
public:
	PropertyClient( KeyValues *pValue )
	{
		m_pValue = pValue;
		m_bMultiSelection = false;
		m_pLabel = NULL;
	}

	virtual ~PropertyClient()
	{
		delete m_pLabel;
		if ( m_pValue )
			m_pValue->deleteThis();
		m_hVisRules.PurgeAndDeleteElements();
		m_hEnabledRules.PurgeAndDeleteElements();
	}

	void CopyVisiblityRule( VisibilityClient *pRule )
	{
		m_hVisRules.AddToTail( pRule->ShallowCopy() );
	}

	void CopyEnabledRule( VisibilityClient *pRule )
	{
		m_hEnabledRules.AddToTail( pRule->ShallowCopy() );
	}

	bool ShouldDraw()
	{
		for ( int i = 0; i < m_hVisRules.Count(); i++ )
			if ( !m_hVisRules[i]->ShouldDraw() )
				return false;
		return true;
	}

	bool ShouldBeEnabled()
	{
		for ( int i = 0; i < m_hEnabledRules.Count(); i++ )
			if ( !m_hEnabledRules[i]->ShouldDraw() )
				return false;
		return true;
	}

	virtual KeyValues *GetValue()
	{
		return m_pValue;
	}

	virtual void OnValuesChanged( KeyValues **pValues, int iCount, bool bIsFullRefresh = true )
	{
		bool bFoundAnything = false;
		const bool bWasMultiSelected = m_bMultiSelection;
		m_bMultiSelection = false;

		for ( int i = 0; i < iCount; i++ )
		{
			bool bFoundValue = false;
			for ( KeyValues *pValue = pValues[i]->GetFirstValue(); pValue; pValue = pValue->GetNextValue() )
			{
				if ( !Q_stricmp( m_pValue->GetName(), pValue->GetName() ) )
				{
					if ( bFoundAnything && Q_stricmp( m_pValue->GetString(), pValue->GetString() ) )
						m_bMultiSelection = true;

					m_pValue->deleteThis();
					m_pValue = pValue->MakeCopy();
					bFoundAnything = true;
					bFoundValue = true;
					break;
				}
			}

			if ( !bFoundValue && bFoundAnything )
				m_bMultiSelection = true;
		}

		if ( !bFoundAnything )
		{
			if ( !bIsFullRefresh )
			{
				// Single-property sibling broadcast didn't touch this key: skip ReadValue()
				// so unrelated ComboBoxes/widgets don't fire redundant updates or async races.
				m_bMultiSelection = bWasMultiSelected;
				return;
			}
			OnMissingValueOnFullRefresh();
		}

		ReadValue();
	}

	virtual void OnMissingValueOnFullRefresh() {}

	bool IsMultiSelected() const { return m_bMultiSelection; }
	void SetMultiSelected( bool b ) { m_bMultiSelection = b; }
	void ResetMultiSelect() { m_bMultiSelection = false; }

	const Color GetWarningColor() const
	{
		return Color( 196, 68, 68, 210 );
	}

	void SetLabelName( const char *pszName )
	{
		if ( m_pLabel == NULL )
		{
			m_pLabel = new Label( NULL, "", "" );
			m_pLabel->SetContentAlignment( Label::a_west );
		}
		m_pLabel->SetText( pszName );
	}

	void SetPropertyTooltip( const char *pszText )
	{
		Panel *pSelf = dynamic_cast<Panel*>( this );
		ApplyTooltip( pSelf, pszText );
		if ( m_pLabel )
			ApplyTooltip( m_pLabel, pszText );
	}

	Label *GetLabel() { return m_pLabel; }

	virtual void ReadValue() = 0;
	virtual void WriteValue() = 0;

	void OnPropertyChanged()
	{
		Panel *panel = dynamic_cast<Panel*>( this );
		Assert( panel );
		if ( panel )
			panel->PostActionSignal( new KeyValues( "PropertyChanged" ) );
	}

protected:
	void ReplaceValue( KeyValues *pNew )
	{
		if ( m_pValue )
			m_pValue->deleteThis();
		m_pValue = pNew;
	}

private:
	KeyValues *m_pValue;
	bool m_bMultiSelection;
	Label *m_pLabel;

	CUtlVector< VisibilityClient* > m_hVisRules;
	CUtlVector< VisibilityClient* > m_hEnabledRules;
};

// ---------------------------------------------------------------------------
// PropertyComboBox - handles mouse clicks, keyboard arrows/Home/End/PgUp/PgDn,
// type-ahead, and mixed multi-selection without async ActivateItem storms.
// ---------------------------------------------------------------------------
class PropertyComboBox : public ComboBox, public PropertyClient
{
	DECLARE_CLASS_SIMPLE( PropertyComboBox, ComboBox );

public:
	PropertyComboBox( KeyValues *prop )
		: ComboBox( NULL, "", 10, false ), PropertyClient( prop )
	{
		m_iLastActivated = 0;
		m_bSuppressNotify = false;
	}

	virtual void ReadValue()
	{
		m_bSuppressNotify = true;
		const int iVal = GetValue()->GetInt();
		if ( iVal >= 0 && iVal < GetItemCount() )
			SilentActivateItemByRow( iVal );
		else if ( GetItemCount() > 0 )
			SilentActivateItemByRow( 0 );
		m_iLastActivated = GetActiveItem();
		m_bSuppressNotify = false;
	}

	virtual void WriteValue()
	{
		GetValue()->SetInt( NULL, GetActiveItem() );
	}

	virtual void OnMenuItemSelected()
	{
		// MUST call BaseClass BEFORE reading GetActiveItem() so ComboBox updates active item & text first.
		BaseClass::OnMenuItemSelected();

		if ( m_bSuppressNotify )
			return;

		const int id = GetActiveItem();
		const bool bUpdate = ( id != m_iLastActivated ) || IsMultiSelected();
		if ( bUpdate && id >= 0 )
		{
			m_iLastActivated = id;
			WriteValue();
			OnPropertyChanged();
		}
	}

	bool SyncFromDisplayedText( bool bPostSignal = true )
	{
		if ( m_bSuppressNotify )
			return false;

		char szCur[128];
		GetText( szCur, sizeof( szCur ) );

		int iMatchedID = -1;
		for ( int row = 0; row < GetItemCount(); ++row )
		{
			const int itemID = GetItemIDFromRow( row );
			char szItem[128];
			GetItemText( itemID, szItem, sizeof( szItem ) );
			if ( !Q_stricmp( szItem, szCur ) )
			{
				iMatchedID = itemID;
				break;
			}
		}

		if ( iMatchedID < 0 )
			return false;

		if ( GetActiveItem() != iMatchedID )
		{
			m_bSuppressNotify = true;
			SilentActivateItem( iMatchedID );
			m_bSuppressNotify = false;
		}

		if ( iMatchedID != m_iLastActivated || IsMultiSelected() )
		{
			m_iLastActivated = iMatchedID;
			WriteValue();
			if ( bPostSignal )
				OnPropertyChanged();
			return true;
		}
		return false;
	}

	virtual void OnKeyCodeTyped( KeyCode code )
	{
		BaseClass::OnKeyCodeTyped( code );
		if ( code == KEY_UP || code == KEY_DOWN || code == KEY_HOME ||
			code == KEY_END || code == KEY_PAGEUP || code == KEY_PAGEDOWN )
		{
			SyncFromDisplayedText();
		}
	}

	virtual void OnKeyTyped( wchar_t unichar )
	{
		BaseClass::OnKeyTyped( unichar );
		if ( unichar != '\t' )
			SyncFromDisplayedText();
	}

	// Test helper that exercises exact keyboard ComboBox::SelectMenuItem path.
	bool SimulateKeyboardSelectRow( int iRow )
	{
		if ( iRow < 0 || iRow >= GetItemCount() )
			return false;
		SelectMenuItem( iRow );
		return SyncFromDisplayedText( false );
	}

	bool SimulateClickRow( int iRow )
	{
		if ( iRow < 0 || iRow >= GetItemCount() )
			return false;
		const int itemID = GetItemIDFromRow( iRow );
		m_bSuppressNotify = true;
		SilentActivateItem( itemID );
		m_bSuppressNotify = false;
		if ( itemID != m_iLastActivated || IsMultiSelected() )
		{
			m_iLastActivated = itemID;
			WriteValue();
			return true;
		}
		return false;
	}

	virtual Color GetBgColor()
	{
		if ( IsMultiSelected() )
			return GetWarningColor();
		return BaseClass::GetBgColor();
	}

private:
	int m_iLastActivated;
	bool m_bSuppressNotify;
};

// ---------------------------------------------------------------------------
// PropertyCheckButton - single-bit multi-selection compare, no OnThink poll.
// ---------------------------------------------------------------------------
class PropertyCheckButton : public CheckButton, public PropertyClient
{
	DECLARE_CLASS_SIMPLE( PropertyCheckButton, CheckButton );

public:
	PropertyCheckButton( KeyValues *prop, int iFlag, const char *pszText )
		: CheckButton( NULL, "", pszText ), PropertyClient( prop )
	{
		m_iFlag = iFlag;
		m_bWasChecked = false;
		m_iPendingSilentSignals = 0;
	}

	// Compare ONLY this checkbox's single flag bit across multi-selected lights!
	virtual void OnValuesChanged( KeyValues **pValues, int iCount, bool bIsFullRefresh = true )
	{
		bool bFoundAny = false;
		bool bFirstBit = false;
		bool bMixed = false;
		int iLastVal = GetValue()->GetInt();

		for ( int i = 0; i < iCount; ++i )
		{
			KeyValues *pKey = pValues[i]->FindKey( GetValue()->GetName() );
			if ( !pKey )
				continue;

			const int val = pKey->GetInt();
			const bool bit = ( val & m_iFlag ) != 0;
			if ( !bFoundAny )
			{
				bFirstBit = bit;
				bFoundAny = true;
			}
			else if ( bit != bFirstBit )
			{
				bMixed = true;
			}
			iLastVal = val;
		}

		if ( !bFoundAny )
		{
			if ( !bIsFullRefresh )
				return;
			SetMultiSelected( false );
			return;
		}

		GetValue()->SetInt( NULL, iLastVal );
		SetMultiSelected( bMixed );
		ReadValue();
	}

	virtual void ReadValue()
	{
		const bool bTarget = ( GetValue()->GetInt() & m_iFlag ) != 0;
		if ( IsSelected() != bTarget )
		{
			++m_iPendingSilentSignals;
			SetSelected( bTarget );
		}
		m_bWasChecked = IsSelected();
	}

	void SetCheckedSilently( bool bChecked )
	{
		int val = GetValue()->GetInt();
		if ( bChecked )
			val |= m_iFlag;
		else
			val &= ~m_iFlag;
		GetValue()->SetInt( NULL, val );
		if ( IsSelected() != bChecked )
		{
			++m_iPendingSilentSignals;
			SetSelected( bChecked );
		}
		m_bWasChecked = bChecked;
	}

	virtual void WriteValue()
	{
		int iValue = GetValue()->GetInt();
		if ( IsSelected() )
			iValue |= m_iFlag;
		else
			iValue &= ~m_iFlag;
		GetValue()->SetInt( NULL, iValue );
	}

	bool HandleCheckButtonCheckedSignal()
	{
		if ( m_iPendingSilentSignals > 0 )
		{
			--m_iPendingSilentSignals;
			m_bWasChecked = IsSelected();
			return false;
		}

		if ( IsSelected() != m_bWasChecked || IsMultiSelected() )
		{
			m_bWasChecked = IsSelected();
			WriteValue();
			return true;
		}
		return false;
	}

	virtual Color GetFgColor()
	{
		if ( IsMultiSelected() )
			return GetWarningColor();
		return BaseClass::GetFgColor();
	}

	int GetFlag() const { return m_iFlag; }

private:
	int m_iFlag;
	bool m_bWasChecked;
	int m_iPendingSilentSignals;
};

// ---------------------------------------------------------------------------
// PropertyTextEntry - supports negative numbers, single decimal dot, compact
// float formatting, SendProp-safe bounds, and Enter / KillFocus commit.
// ---------------------------------------------------------------------------
class PropertyTextEntry : public TextEntry, public PropertyClient
{
	DECLARE_CLASS_SIMPLE( PropertyTextEntry, TextEntry );

public:
	enum PTENTRY_MODE
	{
		PTENTRY_FLOAT = 0,
		PTENTRY_INT,
		PTENTRY_STRING,
	};

	PropertyTextEntry( KeyValues *prop, PTENTRY_MODE mode, bool bAcceptChars = false )
		: TextEntry( NULL, "" ), PropertyClient( prop )
	{
		m_Mode = mode;
		m_bAcceptChars = bAcceptChars;
		bHasMin = false;
		bHasMax = false;
		flMin = 0.0f;
		flMax = 0.0f;
		iMin = 0;
		iMax = 0;
		m_pfnLiveDisplayCap = NULL;
		m_bDirty = false;
		m_bReading = false;
	}

	virtual void ReadValue()
	{
		m_bReading = true;
		switch ( m_Mode )
		{
		case PTENTRY_FLOAT:
			{
				char szNum[64];
				FormatCompactFloat( GetValue()->GetFloat(), szNum, sizeof( szNum ) );
				SetText( szNum );
			}
			break;
		case PTENTRY_INT:
			{
				int iVal = GetValue()->GetInt();
				if ( m_pfnLiveDisplayCap != NULL )
				{
					const int iCap = m_pfnLiveDisplayCap();
					const int iDisplayMin = bHasMin ? iMin : iVal;
					iVal = clamp( iVal, iDisplayMin, Max( iDisplayMin, iCap ) );
				}
				SetText( VarArgs( "%i", iVal ) );
			}
			break;
		case PTENTRY_STRING:
			SetText( GetValue()->GetString() );
			break;
		}
		m_bDirty = false;
		m_bReading = false;
	}

	virtual void WriteValue()
	{
		char text[256];
		GetText( text, sizeof( text ) );

		if ( !*text )
			Q_strncpy( text, "0", sizeof( text ) );

		switch ( m_Mode )
		{
		case PTENTRY_FLOAT:
			{
				float flData = (float)atof( text );
				if ( !IsFinite( flData ) )
					flData = 0.0f;
				if ( bHasMin )
					flData = Max( flMin, flData );
				if ( bHasMax )
					flData = Min( flMax, flData );
				GetValue()->SetFloat( NULL, flData );
			}
			break;
		case PTENTRY_INT:
			{
				int iData = atoi( text );
				if ( bHasMin )
					iData = Max( iMin, iData );
				if ( bHasMax )
				{
					const int iEffectiveMax = ( m_pfnLiveDisplayCap != NULL ) ? Max( iMax, m_pfnLiveDisplayCap() ) : iMax;
					iData = Min( iEffectiveMax, iData );
				}
				GetValue()->SetInt( NULL, iData );
			}
			break;
		case PTENTRY_STRING:
			GetValue()->SetString( NULL, text );
			break;
		}
	}

	void CommitEdit()
	{
		if ( !m_bDirty && !IsMultiSelected() )
			return;
		m_bDirty = false;
		WriteValue();
		ReadValue();
		OnPropertyChanged();
	}

	virtual void FireActionSignal()
	{
		BaseClass::FireActionSignal();
		if ( !m_bReading )
			m_bDirty = true;
	}

	virtual void OnKeyTyped( wchar_t unichar )
	{
		if ( !m_bAcceptChars && m_Mode != PTENTRY_STRING && unichar >= 32 )
		{
			const bool bIsDigit = ( unichar >= L'0' && unichar <= L'9' );
			const bool bIsMinus = ( unichar == L'-' );
			const bool bIsDot = ( unichar == L'.' );

			if ( bIsMinus )
			{
				const bool bAllowNeg = ( m_Mode == PTENTRY_FLOAT ) ? ( !bHasMin || flMin < 0.0f ) : ( !bHasMin || iMin < 0 );
				if ( !bAllowNeg )
					return;
			}
			else if ( bIsDot )
			{
				if ( m_Mode != PTENTRY_FLOAT )
					return;
				char szCur[256];
				GetText( szCur, sizeof( szCur ) );
				if ( strchr( szCur, '.' ) != NULL )
					return;
			}
			else if ( !bIsDigit )
			{
				return;
			}
		}

		BaseClass::OnKeyTyped( unichar );
		if ( !m_bReading )
			m_bDirty = true;
	}

	virtual void OnKeyCodeTyped( KeyCode code )
	{
		if ( code == KEY_ENTER || code == KEY_PAD_ENTER )
		{
			m_bDirty = true;
			CommitEdit();
			return;
		}
		if ( code == KEY_ESCAPE )
		{
			// Revert unsaved typing back to stored light value.
			ReadValue();
			if ( GetParent() )
				GetParent()->RequestFocus();
			return;
		}
		BaseClass::OnKeyCodeTyped( code );
	}

	virtual void OnKillFocus()
	{
		BaseClass::OnKillFocus();
		if ( m_bDirty )
			CommitEdit();
	}

	virtual Color GetBgColor()
	{
		if ( IsMultiSelected() )
			return GetWarningColor();
		return BaseClass::GetBgColor();
	}

	void SetBoundsFloat( bool bMin, float flBoundsMin, bool bMax = false, float flBoundsMax = 0 )
	{
		Assert( m_Mode == PTENTRY_FLOAT );
		bHasMin = bMin;
		bHasMax = bMax;
		flMin = flBoundsMin;
		flMax = flBoundsMax;
	}

	void SetBoundsInt( bool bMin, int iBoundsMin, bool bMax = false, int iBoundsMax = 0 )
	{
		Assert( m_Mode == PTENTRY_INT );
		bHasMin = bMin;
		bHasMax = bMax;
		iMin = iBoundsMin;
		iMax = iBoundsMax;
	}

	void SetLiveDisplayCapFn( int (*pfnCap)() )
	{
		Assert( m_Mode == PTENTRY_INT );
		m_pfnLiveDisplayCap = pfnCap;
	}

	PTENTRY_MODE GetEntryMode() const { return m_Mode; }

private:
	PTENTRY_MODE m_Mode;
	bool m_bAcceptChars;
	float flMin, flMax;
	int iMin, iMax;
	int (*m_pfnLiveDisplayCap)();
	bool bHasMin, bHasMax;
	bool m_bDirty;
	bool m_bReading;
};

// ---------------------------------------------------------------------------
// PropertySlider - Slider + inline live numeric readout + undo drag coalescing.
// ---------------------------------------------------------------------------
class PropertySlider : public Panel, public PropertyClient
{
	DECLARE_CLASS_SIMPLE( PropertySlider, Panel );

public:
	PropertySlider( KeyValues *prop, int iFloatScale = -1, bool bColorIntensity = false )
		: Panel( NULL, "" ), PropertyClient( prop )
		, m_pSlider( NULL )
		, m_pReadout( NULL )
	{
		m_bFloat = iFloatScale > 0;
		m_flFloatScale = ( iFloatScale > 0 ) ? (float)iFloatScale : 1.0f;
		m_iComponentIndex = 0;
		m_iComponentCount = 1;
		m_bColorIntensity = bColorIntensity;
		m_bSuppress = false;

		m_pSlider = new Slider( this, "inner_slider" );
		m_pSlider->AddActionSignalTarget( this );
		m_pSlider->SetDragOnRepositionNob( true );

		m_pReadout = new Label( this, "slider_val", "0" );
		m_pReadout->SetContentAlignment( Label::a_east );
		SetTall( 22 );
	}

	void SetRange( int minVal, int maxVal ) { m_pSlider->SetRange( minVal, maxVal ); }
	void SetNumTicks( int ticks ) { m_pSlider->SetNumTicks( ticks ); }
	int GetSliderValue() const { return m_pSlider->GetValue(); }
	bool IsColorIntensitySlider() const { return m_bColorIntensity; }

	void SetComponentIndex( int numComponents, int index )
	{
		m_iComponentCount = numComponents;
		m_iComponentIndex = index;
	}

	virtual void PerformLayout()
	{
		BaseClass::PerformLayout();
		const int w = GetWide();
		const int h = Max( GetTall(), 20 );
		const int kReadoutW = 46;
		const int kGap = 4;
		if ( m_pSlider )
			m_pSlider->SetBounds( 0, 0, Max( 24, w - kReadoutW - kGap ), h );
		if ( m_pReadout )
			m_pReadout->SetBounds( Max( 24, w - kReadoutW ), 0, kReadoutW, h );
	}

	void UpdateReadout()
	{
		if ( m_bFloat )
		{
			char szBuf[32];
			FormatCompactFloat( m_pSlider->GetValue() / m_flFloatScale, szBuf, sizeof( szBuf ) );
			m_pReadout->SetText( szBuf );
		}
		else
		{
			m_pReadout->SetText( VarArgs( "%i", m_pSlider->GetValue() ) );
		}
	}

	virtual void ReadValue()
	{
		Assert( m_iComponentCount >= 1 && m_iComponentCount <= 4 );
		m_bSuppress = true;
		if ( m_bFloat )
		{
			float c[4] = { 0 };
			UTIL_StringToFloatArray( c, m_iComponentCount, PropertyClient::GetValue()->GetString() );
			m_pSlider->SetValue( (int)roundf( c[m_iComponentIndex] * m_flFloatScale ), false );
		}
		else
		{
			int c[4] = { 0 };
			UTIL_StringToIntArray( c, m_iComponentCount, PropertyClient::GetValue()->GetString() );
			m_pSlider->SetValue( c[m_iComponentIndex], false );
		}
		UpdateReadout();
		m_bSuppress = false;
	}

	virtual void WriteValue()
	{
		Assert( m_iComponentCount >= 1 && m_iComponentCount <= 4 );
		char tmp[128] = { 0 };

		if ( m_bFloat )
		{
			float c[4] = { 0 };
			UTIL_StringToFloatArray( c, m_iComponentCount, PropertyClient::GetValue()->GetString() );
			c[m_iComponentIndex] = m_pSlider->GetValue() / m_flFloatScale;
			for ( int i = 0; i < m_iComponentCount; i++ )
			{
				char szNum[32];
				FormatCompactFloat( c[i], szNum, sizeof( szNum ) );
				Q_strcat( tmp, szNum, sizeof( tmp ) );
				if ( i < m_iComponentCount - 1 )
					Q_strcat( tmp, " ", sizeof( tmp ) );
			}
		}
		else
		{
			int c[4] = { 0 };
			UTIL_StringToIntArray( c, m_iComponentCount, PropertyClient::GetValue()->GetString() );
			c[m_iComponentIndex] = m_pSlider->GetValue();
			for ( int i = 0; i < m_iComponentCount; i++ )
			{
				Q_strcat( tmp, VarArgs( "%i", c[i] ), sizeof( tmp ) );
				if ( i < m_iComponentCount - 1 )
					Q_strcat( tmp, " ", sizeof( tmp ) );
			}
		}

		PropertyClient::GetValue()->SetString( NULL, tmp );
	}

	MESSAGE_FUNC_PARAMS( OnInnerSliderDragStart, "SliderDragStart", data )
	{
		GetLightingEditor()->BeginContinuousEdit( "Adjust slider" );
	}

	MESSAGE_FUNC_PARAMS( OnInnerSliderDragEnd, "SliderDragEnd", data )
	{
		GetLightingEditor()->EndContinuousEdit();
	}

	MESSAGE_FUNC_PARAMS( OnInnerSliderMoved, "SliderMoved", data )
	{
		if ( m_bSuppress )
			return;
		UpdateReadout();
		WriteValue();
		OnPropertyChanged();
	}

	virtual Color GetBgColor()
	{
		if ( IsMultiSelected() )
			return GetWarningColor();
		return BaseClass::GetBgColor();
	}

private:
	Slider *m_pSlider;
	Label *m_pReadout;
	bool m_bFloat;
	float m_flFloatScale;
	int m_iComponentIndex;
	int m_iComponentCount;
	bool m_bColorIntensity;
	bool m_bSuppress;
};

// ---------------------------------------------------------------------------
// PropertyColorPicker - live swatch refresh, safe X-close handling, hue keep.
// ---------------------------------------------------------------------------
class PropertyColorPicker : public Panel, public PropertyClient
{
	DECLARE_CLASS_SIMPLE( PropertyColorPicker, Panel );

public:
	PropertyColorPicker( KeyValues *prop )
		: Panel( NULL, "" )
		, PropertyClient( prop )
		, m_pButton( new Button( this, "OpenPicker", "Choose", this, "OpenPicker" ) )
		, m_pPreviewPanel( new Panel( this, "ColorPreview" ) )
		, m_bPickerOpen( false )
	{
		m_pButton->SetDragEnabled( false );
		m_pButton->SetDropEnabled( false );
		m_pValues[0] = m_pValues[1] = m_pValues[2] = m_pValues[3] = 255;
		m_pOldValues[0] = m_pOldValues[1] = m_pOldValues[2] = m_pOldValues[3] = 255;
		m_iLastNonZeroRGB[0] = m_iLastNonZeroRGB[1] = m_iLastNonZeroRGB[2] = 255;
		SetTall( 22 );
	}

	bool IsPickerOpen()
	{
		return m_bPickerOpen && m_hColorPicker.Get() != NULL && m_hColorPicker->IsVisible();
	}

	virtual void PerformLayout()
	{
		BaseClass::PerformLayout();
		const int w = GetWide();
		const int h = Max( GetTall(), 20 );
		const int kBtnW = 64;
		if ( m_pButton )
			m_pButton->SetBounds( 0, 0, kBtnW, h );
		if ( m_pPreviewPanel )
			m_pPreviewPanel->SetBounds( kBtnW + 4, 1, Max( 24, w - kBtnW - 4 ), Max( 14, h - 2 ) );
	}

	virtual void OnThink()
	{
		BaseClass::OnThink();

		// Recover cleanly if CColorPickerFrame was closed via its titlebar 'X' button
		// (which does not emit ColorPickerCancel in SDK2013 matsys_controls!).
		if ( m_bPickerOpen && ( !m_hColorPicker.Get() || !m_hColorPicker->IsVisible() ) )
		{
			m_bPickerOpen = false;
			m_hColorPicker = NULL;
			m_pButton->SetEnabled( true );
			for ( int i = 0; i < 4; ++i )
				m_pValues[i] = m_pOldValues[i];
			WriteValue();
			UpdateSwatchColor();
			GetLightingEditor()->EndContinuousEdit();
			OnPropertyChanged();
		}
	}

	MESSAGE_FUNC_PARAMS( OnPreview, "ColorPickerPreview", data )
	{
		Color newColor( data->GetColor( "color" ) );
		m_pValues[0] = newColor.r();
		m_pValues[1] = newColor.g();
		m_pValues[2] = newColor.b();
		if ( m_pValues[0] || m_pValues[1] || m_pValues[2] )
		{
			m_iLastNonZeroRGB[0] = m_pValues[0];
			m_iLastNonZeroRGB[1] = m_pValues[1];
			m_iLastNonZeroRGB[2] = m_pValues[2];
		}

		WriteValue();
		UpdateSwatchColor();
		OnPropertyChanged();
	}

	MESSAGE_FUNC_PARAMS( OnPicked, "ColorPickerPicked", data )
	{
		m_bPickerOpen = false;
		m_hColorPicker = NULL;
		m_pButton->SetEnabled( true );

		Color newColor( data->GetColor( "color" ) );
		m_pValues[0] = newColor.r();
		m_pValues[1] = newColor.g();
		m_pValues[2] = newColor.b();
		if ( m_pValues[0] || m_pValues[1] || m_pValues[2] )
		{
			m_iLastNonZeroRGB[0] = m_pValues[0];
			m_iLastNonZeroRGB[1] = m_pValues[1];
			m_iLastNonZeroRGB[2] = m_pValues[2];
		}

		WriteValue();
		UpdateSwatchColor();
		GetLightingEditor()->EndContinuousEdit();
		OnPropertyChanged();
	}

	MESSAGE_FUNC( OnCancelled, "ColorPickerCancel" )
	{
		m_bPickerOpen = false;
		m_hColorPicker = NULL;
		m_pButton->SetEnabled( true );

		for ( int i = 0; i < 4; ++i )
			m_pValues[i] = m_pOldValues[i];

		WriteValue();
		UpdateSwatchColor();
		GetLightingEditor()->EndContinuousEdit();
		OnPropertyChanged();
	}

	virtual void OnCommand( const char *command )
	{
		if ( !Q_strcmp( command, "OpenPicker" ) )
		{
			ReadValue();
			m_pButton->SetEnabled( false );
			m_bPickerOpen = true;

			GetLightingEditor()->BeginContinuousEdit( "Change color" );

			CColorPickerFrame *pFrame = new CColorPickerFrame( this, "Select Color" );
			pFrame->AddActionSignalTarget( this );
			m_hColorPicker = pFrame;
			pFrame->DoModal( Color( m_pOldValues[0], m_pOldValues[1], m_pOldValues[2], 255 ) );
		}
		else
		{
			BaseClass::OnCommand( command );
		}
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		m_pPreviewPanel->SetPaintBackgroundEnabled( true );
		m_pPreviewPanel->SetBorder( pScheme->GetBorder( "GenericPanelListBorder" ) );
		UpdateSwatchColor();
	}

	virtual void ReadValue()
	{
		int parsed[4] = { 0, 0, 0, 0 };
		UTIL_StringToIntArray( parsed, 4, PropertyClient::GetValue()->GetString() );

		// Preserve last non-zero hue if intensity was temporarily dragged to 0.
		if ( parsed[3] == 0 && parsed[0] == 0 && parsed[1] == 0 && parsed[2] == 0 )
		{
			m_pValues[0] = m_iLastNonZeroRGB[0];
			m_pValues[1] = m_iLastNonZeroRGB[1];
			m_pValues[2] = m_iLastNonZeroRGB[2];
			m_pValues[3] = 0;
		}
		else
		{
			for ( int i = 0; i < 4; ++i )
				m_pValues[i] = parsed[i];
			if ( parsed[0] || parsed[1] || parsed[2] )
			{
				m_iLastNonZeroRGB[0] = clamp( parsed[0], 0, 255 );
				m_iLastNonZeroRGB[1] = clamp( parsed[1], 0, 255 );
				m_iLastNonZeroRGB[2] = clamp( parsed[2], 0, 255 );
			}
		}

		for ( int i = 0; i < 4; ++i )
			m_pOldValues[i] = m_pValues[i];

		UpdateSwatchColor();
	}

	virtual void WriteValue()
	{
		PropertyClient::GetValue()->SetString( NULL,
			VarArgs( "%i %i %i %i",
				clamp( m_pValues[0], 0, 255 ),
				clamp( m_pValues[1], 0, 255 ),
				clamp( m_pValues[2], 0, 255 ),
				Max( 0, m_pValues[3] ) ) );
	}

	virtual Color GetBgColor()
	{
		if ( IsMultiSelected() )
			return GetWarningColor();
		return BaseClass::GetBgColor();
	}

private:
	void UpdateSwatchColor()
	{
		if ( !m_pPreviewPanel )
			return;
		m_pPreviewPanel->SetBgColor( Color(
			clamp( m_pValues[0], 0, 255 ),
			clamp( m_pValues[1], 0, 255 ),
			clamp( m_pValues[2], 0, 255 ),
			255 ) );
		m_pPreviewPanel->Repaint();
	}

	Button *m_pButton;
	Panel *m_pPreviewPanel;
	vgui::DHANDLE< CColorPickerFrame > m_hColorPicker;
	bool m_bPickerOpen;

	int m_pValues[4];
	int m_pOldValues[4];
	int m_iLastNonZeroRGB[3];
};

// ---------------------------------------------------------------------------
// PropertyCookieComboBox - filters 2D vs cubemap textures, scans subfolders,
// preserves custom cookies, allows clearing to (none), fixes keyboard nav.
// ---------------------------------------------------------------------------
class PropertyCookieComboBox : public ComboBox, public PropertyClient
{
	DECLARE_CLASS_SIMPLE( PropertyCookieComboBox, ComboBox );

public:
	enum CookieFilterMode
	{
		COOKIE_FILTER_2D = 0,
		COOKIE_FILTER_CUBEMAP,
	};

	PropertyCookieComboBox( KeyValues *prop, CookieFilterMode filterMode )
		: ComboBox( NULL, "", 20, false ), PropertyClient( prop )
		, m_FilterMode( filterMode )
		, m_iLastActivated( 0 )
		, m_bSuppressNotify( false )
	{
		PopulateCookieList();
	}

	void ScanVtfDirectory( const char *pszFsDir, const char *pszTexPrefix, int iDepth )
	{
		if ( iDepth > 2 )
			return;

		char szWildcard[MAX_PATH];
		Q_snprintf( szWildcard, sizeof( szWildcard ), "%s/*", pszFsDir );

		FileFindHandle_t findHandle;
		const char *pEntry = g_pFullFileSystem->FindFirstEx( szWildcard, "GAME", &findHandle );
		while ( pEntry )
		{
			if ( Q_strcmp( pEntry, "." ) != 0 && Q_strcmp( pEntry, ".." ) != 0 )
			{
				if ( g_pFullFileSystem->FindIsDirectory( findHandle ) )
				{
					if ( Q_stricmp( pEntry, "delete" ) != 0 )
					{
						char szSubFs[MAX_PATH], szSubPrefix[MAX_PATH];
						Q_snprintf( szSubFs, sizeof( szSubFs ), "%s/%s", pszFsDir, pEntry );
						Q_snprintf( szSubPrefix, sizeof( szSubPrefix ), "%s/%s", pszTexPrefix, pEntry );
						ScanVtfDirectory( szSubFs, szSubPrefix, iDepth + 1 );
					}
				}
				else
				{
					const char *pszExt = Q_GetFileExtension( pEntry );
					if ( pszExt && !Q_stricmp( pszExt, "vtf" ) )
					{
						char szBase[MAX_PATH];
						Q_StripExtension( pEntry, szBase, sizeof( szBase ) );

						char szPath[MAX_PATH];
						Q_snprintf( szPath, sizeof( szPath ), "%s/%s", pszTexPrefix, szBase );

						bool bIsCube = false;
						if ( CLightingEditor::InspectCookieVtfHeader( szPath, bIsCube ) )
						{
							const bool bWantCube = ( m_FilterMode == COOKIE_FILTER_CUBEMAP );
							if ( bIsCube == bWantCube )
							{
								char szLabel[MAX_PATH];
								Q_snprintf( szLabel, sizeof( szLabel ), bIsCube ? "[cube] %s" : "[2D] %s", szPath );
								AddItem( szLabel, NULL );
								CookieEntry &e = m_CookiePaths[ m_CookiePaths.AddToTail() ];
								Q_strncpy( e.szPath, szPath, sizeof( e.szPath ) );
							}
						}
					}
				}
			}
			pEntry = g_pFullFileSystem->FindNext( findHandle );
		}
		g_pFullFileSystem->FindClose( findHandle );
	}

	void PopulateCookieList()
	{
		RemoveAll();
		m_CookiePaths.RemoveAll();

		AddItem( "(none)", NULL );
		m_CookiePaths.AddToTail();

		ScanVtfDirectory( "materials/cookies", "cookies", 0 );

		// Include common Source flashlight 2D textures if present.
		if ( m_FilterMode == COOKIE_FILTER_2D )
		{
			FileFindHandle_t findHandle;
			const char *pEntry = g_pFullFileSystem->FindFirstEx( "materials/effects/flashlight*.vtf", "GAME", &findHandle );
			while ( pEntry )
			{
				char szBase[MAX_PATH];
				Q_StripExtension( pEntry, szBase, sizeof( szBase ) );
				char szPath[MAX_PATH];
				Q_snprintf( szPath, sizeof( szPath ), "effects/%s", szBase );
				bool bIsCube = false;
				if ( CLightingEditor::InspectCookieVtfHeader( szPath, bIsCube ) && !bIsCube )
				{
					char szLabel[MAX_PATH];
					Q_snprintf( szLabel, sizeof( szLabel ), "[2D] %s", szPath );
					AddItem( szLabel, NULL );
					CookieEntry &e = m_CookiePaths[ m_CookiePaths.AddToTail() ];
					Q_strncpy( e.szPath, szPath, sizeof( e.szPath ) );
				}
				pEntry = g_pFullFileSystem->FindNext( findHandle );
			}
			g_pFullFileSystem->FindClose( findHandle );

			// VGUI projectable scripts render into 2D render targets - valid for Spot only.
			pEntry = g_pFullFileSystem->FindFirstEx( "scripts/vguiprojected/*.txt", "GAME", &findHandle );
			while ( pEntry )
			{
				char szName[MAX_PATH];
				Q_StripExtension( pEntry, szName, sizeof( szName ) );
				char szLabel[MAX_PATH];
				Q_snprintf( szLabel, sizeof( szLabel ), "[proj] %s", szName );
				AddItem( szLabel, NULL );
				CookieEntry &e = m_CookiePaths[ m_CookiePaths.AddToTail() ];
				Q_strncpy( e.szPath, szName, sizeof( e.szPath ) );
				pEntry = g_pFullFileSystem->FindNext( findHandle );
			}
			g_pFullFileSystem->FindClose( findHandle );
		}
	}

	virtual void OnMissingValueOnFullRefresh()
	{
		GetValue()->SetString( NULL, "" );
	}

	virtual void ReadValue()
	{
		m_bSuppressNotify = true;
		const char *pszCur = GetValue()->GetString();
		int iFound = 0;

		if ( pszCur && *pszCur )
		{
			iFound = -1;
			for ( int i = 0; i < m_CookiePaths.Count(); i++ )
			{
				if ( !Q_stricmp( m_CookiePaths[i].szPath, pszCur ) )
				{
					iFound = i;
					break;
				}
			}
			if ( iFound < 0 )
			{
				// Preserve custom/external cookie path already authored on the entity.
				char szLabel[MAX_PATH];
				Q_snprintf( szLabel, sizeof( szLabel ), "[custom] %s", pszCur );
				AddItem( szLabel, NULL );
				iFound = m_CookiePaths.AddToTail();
				Q_strncpy( m_CookiePaths[iFound].szPath, pszCur, sizeof( m_CookiePaths[iFound].szPath ) );
			}
		}

		SilentActivateItemByRow( iFound );
		m_iLastActivated = GetActiveItem();
		m_bSuppressNotify = false;
	}

	virtual void WriteValue()
	{
		const int row = GetActiveItem();
		if ( row >= 0 && row < m_CookiePaths.Count() )
			GetValue()->SetString( NULL, m_CookiePaths[row].szPath );
		else
			GetValue()->SetString( NULL, "" );
	}

	virtual void OnMenuItemSelected()
	{
		BaseClass::OnMenuItemSelected();
		if ( m_bSuppressNotify )
			return;

		const int id = GetActiveItem();
		if ( id >= 0 && ( id != m_iLastActivated || IsMultiSelected() ) )
		{
			m_iLastActivated = id;
			WriteValue();
			OnPropertyChanged();
		}
	}

	bool SyncFromDisplayedText()
	{
		if ( m_bSuppressNotify )
			return false;

		char szCur[MAX_PATH];
		GetText( szCur, sizeof( szCur ) );

		int iMatchedID = -1;
		for ( int row = 0; row < GetItemCount(); ++row )
		{
			const int itemID = GetItemIDFromRow( row );
			char szItem[MAX_PATH];
			GetItemText( itemID, szItem, sizeof( szItem ) );
			if ( !Q_stricmp( szItem, szCur ) )
			{
				iMatchedID = itemID;
				break;
			}
		}

		if ( iMatchedID < 0 )
			return false;

		if ( GetActiveItem() != iMatchedID )
		{
			m_bSuppressNotify = true;
			SilentActivateItem( iMatchedID );
			m_bSuppressNotify = false;
		}

		if ( iMatchedID != m_iLastActivated || IsMultiSelected() )
		{
			m_iLastActivated = iMatchedID;
			WriteValue();
			OnPropertyChanged();
			return true;
		}
		return false;
	}

	virtual void OnKeyCodeTyped( KeyCode code )
	{
		BaseClass::OnKeyCodeTyped( code );
		if ( code == KEY_UP || code == KEY_DOWN || code == KEY_HOME ||
			code == KEY_END || code == KEY_PAGEUP || code == KEY_PAGEDOWN )
		{
			SyncFromDisplayedText();
		}
	}

	virtual void OnKeyTyped( wchar_t unichar )
	{
		BaseClass::OnKeyTyped( unichar );
		if ( unichar != '\t' )
			SyncFromDisplayedText();
	}

	bool SelectCookiePathViaUI( const char *pszPath )
	{
		const char *pszWant = ( pszPath && *pszPath && Q_stricmp( pszPath, "none" ) != 0 ) ? pszPath : "";
		int iFound = 0;
		if ( *pszWant )
		{
			iFound = -1;
			for ( int i = 0; i < m_CookiePaths.Count(); ++i )
			{
				if ( !Q_stricmp( m_CookiePaths[i].szPath, pszWant ) )
				{
					iFound = i;
					break;
				}
			}
			if ( iFound < 0 )
			{
				char szLabel[MAX_PATH];
				Q_snprintf( szLabel, sizeof( szLabel ), "[custom] %s", pszWant );
				AddItem( szLabel, NULL );
				iFound = m_CookiePaths.AddToTail();
				Q_strncpy( m_CookiePaths[iFound].szPath, pszWant, sizeof( m_CookiePaths[iFound].szPath ) );
			}
		}

		m_bSuppressNotify = true;
		SilentActivateItemByRow( iFound );
		m_iLastActivated = GetActiveItem();
		m_bSuppressNotify = false;
		WriteValue();
		return true;
	}

	virtual Color GetBgColor()
	{
		if ( IsMultiSelected() )
			return GetWarningColor();
		return BaseClass::GetBgColor();
	}

private:
	CookieFilterMode m_FilterMode;
	int m_iLastActivated;
	bool m_bSuppressNotify;

	struct CookieEntry
	{
		CookieEntry() { szPath[0] = '\0'; }
		char szPath[MAX_PATH];
	};
	CUtlVector< CookieEntry > m_CookiePaths;
};

// ---------------------------------------------------------------------------
// CVGUILightEditor_Properties
// ---------------------------------------------------------------------------
CVGUILightEditor_Properties::CVGUILightEditor_Properties( Panel *pParent )
	: BaseClass( pParent, "LightEditorProperties" )
	, m_iPropMode( PROPERTYMODE_LIGHT )
	, m_bUpdatingUI( false )
	, m_pListRoot( NULL )
{
	SetMinimumSize( 340, 260 );
	SetPropertyMode( PROPERTYMODE_LIGHT );

	m_pListRoot = new PanelListPanel( this, "list_root" );
	m_pListRoot->GetScrollbar()->SetVisible( true );
	m_pListRoot->SetNumColumns( 1 );
	m_pListRoot->SetFirstColumnWidth( 138 );
	m_pListRoot->SetVerticalBufferPixels( 4 );

	LoadControlSettings( "resource/deferred/lighteditor_properties.res" );

	SetDeleteSelfOnClose( false );
	SetCloseButtonVisible( true );
	SetSizeable( true );
	SetMoveable( true );
	SetTitle( "Properties", false );

	CreateProperties();
	MakeReadyForUse();

	int sw = 1920, sh = 1080;
	engine->GetScreenSize( sw, sh );

	const int w = 380;
	const int h = clamp( (int)( sh * 0.80f ), 420, sh - 64 );
	SetSize( w, h );
	SetPos( Max( 8, sw - w - 10 ), Max( 16, ( sh - h ) / 2 - 8 ) );
	SetVisible( false );
}

CVGUILightEditor_Properties::~CVGUILightEditor_Properties()
{
	FlushProperties();
}

CVGUILightEditor_Properties::PROPERTYMODE CVGUILightEditor_Properties::GetPropertyMode()
{
	return m_iPropMode;
}

void CVGUILightEditor_Properties::OnRequestPropertyLayout( PROPERTYMODE mode )
{
	if ( GetPropertyMode() == mode )
	{
		UpdateWindowTitle();
		return;
	}

	SetPropertyMode( mode );
	CreateProperties();
	UpdateWindowTitle();
}

void CVGUILightEditor_Properties::SetPropertyMode( PROPERTYMODE mode )
{
	m_iPropMode = mode;
}

void CVGUILightEditor_Properties::OnSizeChanged( int newWide, int newTall )
{
	BaseClass::OnSizeChanged( newWide, newTall );

	if ( m_pListRoot )
	{
		m_pListRoot->SetBounds( 10, 32, Max( 200, newWide - 20 ), Max( 120, newTall - 42 ) );
		m_pListRoot->InvalidateLayout();
	}
}

void CVGUILightEditor_Properties::OnKeyCodeTyped( KeyCode code )
{
	if ( code == KEY_ESCAPE )
	{
		Close();
		return;
	}
	BaseClass::OnKeyCodeTyped( code );
}

void CVGUILightEditor_Properties::PerformLayout()
{
	BaseClass::PerformLayout();
	if ( m_pListRoot )
	{
		m_pListRoot->SetBounds( 10, 32, Max( 200, GetWide() - 20 ), Max( 120, GetTall() - 42 ) );
	}
}

void CVGUILightEditor_Properties::FlushProperties()
{
	m_pListRoot->RemoveAll();
	m_hProperties.PurgeAndDeleteElements();
}

void CVGUILightEditor_Properties::CreateProperties()
{
	FlushProperties();

	if ( GetPropertyMode() == PROPERTYMODE_LIGHT )
		CreateProperties_LightEntity();
	else
		CreateProperties_GlobalLight();

	for ( int i = 0; i < m_hProperties.Count(); i++ )
		m_hProperties[i]->AddActionSignalTarget( this );

	PropertiesReadAll();
	UpdateVolumeSamplesLabel();
	UpdatePropertyVisibility();
	UpdateWindowTitle();
}

void CVGUILightEditor_Properties::UpdateWindowTitle()
{
	if ( GetPropertyMode() == PROPERTYMODE_GLOBAL )
	{
		SetTitle( "Properties - Global Light (Sun)", false );
		return;
	}

	CLightingEditor *pEditor = GetLightingEditor();
	const int nSel = pEditor ? pEditor->GetNumSelected() : 0;
	if ( nSel <= 0 )
	{
		SetTitle( "Properties - New Light Template", false );
	}
	else if ( nSel == 1 )
	{
		def_light_editor_t *pE = static_cast<def_light_editor_t*>( pEditor->GetSelectedLight( 0 ) );
		if ( pE )
		{
			if ( pE->iEditorId >= 0 )
				SetTitle( VarArgs( "Properties - %s (id %d)", pE->IsSpot() ? "Spot" : "Point", pE->iEditorId ), false );
			else
				SetTitle( VarArgs( "Properties - %s (unsaved)", pE->IsSpot() ? "Spot" : "Point" ), false );
		}
	}
	else
	{
		int nPoints = 0, nSpots = 0;
		for ( int i = 0; i < nSel; ++i )
		{
			def_light_t *l = pEditor->GetSelectedLight( i );
			if ( l )
				l->IsSpot() ? ++nSpots : ++nPoints;
		}
		if ( nPoints > 0 && nSpots > 0 )
			SetTitle( VarArgs( "Properties - %d Lights (%d Pt, %d Spot)", nSel, nPoints, nSpots ), false );
		else
			SetTitle( VarArgs( "Properties - %d %s Lights", nSel, nSpots > 0 ? "Spot" : "Point" ), false );
	}
}

void CVGUILightEditor_Properties::UpdateVolumeSamplesLabel()
{
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	const char *pszKey = GetLightParamName( LPARAM_VOLUME_SAMPLES );
	const int iCap = GetActiveVolumetricSampleCap();
	const int iMaxAllowed = Max( 48, iCap );
	for ( int i = 0; i < m_hProperties.Count(); ++i )
	{
		PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
		if ( pClient && !Q_stricmp( pClient->GetValue()->GetName(), pszKey ) )
		{
			pClient->SetLabelName( VarArgs( "Vol. samples (12-%d)", iCap ) );
			pClient->SetPropertyTooltip( VarArgs( "Raymarch samples per pixel [12..%d]. Effective value capped at %d by r_deferred_volumetrics_samples.", iMaxAllowed, iCap ) );
			if ( PropertyTextEntry *pEntry = dynamic_cast<PropertyTextEntry*>( m_hProperties[i] ) )
			{
				pEntry->SetBoundsInt( true, 12, true, iMaxAllowed );
				if ( !pEntry->HasFocus() )
				{
					const bool bPrevUpdating = m_bUpdatingUI;
					m_bUpdatingUI = true;
					pEntry->ReadValue();
					m_bUpdatingUI = bPrevUpdating;
				}
			}
			break;
		}
	}
#endif
}

bool CVGUILightEditor_Properties::IsAnyModalChildOpen()
{
	for ( int i = 0; i < m_hProperties.Count(); ++i )
	{
		PropertyColorPicker *pPicker = dynamic_cast<PropertyColorPicker*>( m_hProperties[i] );
		if ( pPicker && pPicker->IsPickerOpen() )
			return true;
	}
	return false;
}

void CVGUILightEditor_Properties::OnTextChanged( Panel *panel )
{
	if ( m_bUpdatingUI || !panel )
		return;

	if ( PropertyComboBox *pCombo = dynamic_cast<PropertyComboBox*>( panel ) )
	{
		pCombo->SyncFromDisplayedText();
	}
	else if ( PropertyCookieComboBox *pCookie = dynamic_cast<PropertyCookieComboBox*>( panel ) )
	{
		pCookie->SyncFromDisplayedText();
	}
}

void CVGUILightEditor_Properties::OnCheckButtonChecked( Panel *panel )
{
	if ( m_bUpdatingUI || !panel )
		return;

	if ( PropertyCheckButton *pCheck = dynamic_cast<PropertyCheckButton*>( panel ) )
	{
		if ( pCheck->HandleCheckButtonCheckedSignal() )
			OnPropertyChanged( panel );
	}
}

void CVGUILightEditor_Properties::SyncPropertiesFromSelectionValues()
{
	CLightingEditor *pEditor = GetLightingEditor();
	if ( !pEditor )
		return;

	CUtlVector< KeyValues* > hKeyValues;
	pEditor->GetKVFromSelection( hKeyValues );
	if ( hKeyValues.Count() <= 0 )
		return;

	m_bUpdatingUI = true;
	FOR_EACH_VEC( m_hProperties, i )
	{
		PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
		if ( pClient )
			pClient->OnValuesChanged( hKeyValues.Base(), hKeyValues.Count(), true );
	}
	m_bUpdatingUI = false;

	FOR_EACH_VEC( hKeyValues, i )
		hKeyValues[i]->deleteThis();
}

void CVGUILightEditor_Properties::OnPropertyChanged( Panel *panel )
{
	if ( m_bUpdatingUI || !panel )
		return;

	PropertyClient *pActivator = dynamic_cast< PropertyClient* >( panel );
	Assert( pActivator != NULL );
	if ( pActivator == NULL )
		return;

	CLightingEditor *pEditor = GetLightingEditor();
	const char *pszKeyName = pActivator->GetValue()->GetName();
	const bool bIsLightMode = ( GetPropertyMode() == PROPERTYMODE_LIGHT );
	const bool bHasSel = bIsLightMode && pEditor->IsAnythingSelected();

	PropertyCheckButton *pActCheck = dynamic_cast< PropertyCheckButton* >( panel );
	PropertySlider *pActSlider = dynamic_cast< PropertySlider* >( panel );

	if ( pActCheck != NULL && !Q_stricmp( pszKeyName, GetLightParamName( LPARAM_SPAWNFLAGS ) ) )
	{
		const int iBit = pActCheck->GetFlag();
		const bool bChecked = pActCheck->IsSelected();

		if ( bIsLightMode )
		{
			if ( bHasSel )
			{
				pEditor->PushUndoState( "Toggle flag" );
				pEditor->ApplySpawnflagBitToSelection( iBit, bChecked );
				SyncPropertiesFromSelectionValues();
			}
			else
			{
				// Editing the new-light placement template: enforce volumetric <-> shadow coupling directly on UI checkboxes!
				m_bUpdatingUI = true;
				if ( iBit == DEFLIGHT_VOLUMETRICS_ENABLED && bChecked )
				{
					FOR_EACH_VEC( m_hProperties, i )
					{
						PropertyCheckButton *pC = dynamic_cast<PropertyCheckButton*>( m_hProperties[i] );
						if ( pC && pC->GetFlag() == DEFLIGHT_SHADOW_ENABLED )
							pC->SetCheckedSilently( true );
					}
				}
				else if ( iBit == DEFLIGHT_SHADOW_ENABLED && !bChecked )
				{
					FOR_EACH_VEC( m_hProperties, i )
					{
						PropertyCheckButton *pC = dynamic_cast<PropertyCheckButton*>( m_hProperties[i] );
						if ( pC && pC->GetFlag() == DEFLIGHT_VOLUMETRICS_ENABLED )
							pC->SetCheckedSilently( false );
					}
				}
				m_bUpdatingUI = false;
			}
		}
		else
		{
			pEditor->ApplySpawnflagBitToGlobalLight( iBit, bChecked );
			RefreshGlobalLightData();
		}

		pActivator->ResetMultiSelect();
	}
	else if ( bIsLightMode && bHasSel && pActSlider != NULL && pActSlider->IsColorIntensitySlider() && pEditor->GetNumSelected() > 1 )
	{
		// Multi-selection color intensity preserves each individual light's RGB hue!
		const LIGHT_PARAM_ID param = !Q_stricmp( pszKeyName, GetLightParamName( LPARAM_DIFFUSE ) ) ? LPARAM_DIFFUSE : LPARAM_AMBIENT;
		pEditor->PushUndoState( "Change intensity" );
		pEditor->ApplyColorIntensityToSelection( param, pActSlider->GetSliderValue() );
		pActivator->ResetMultiSelect();
	}
	else
	{
		KeyValues *pChangeValues = new KeyValues( "" );
		pChangeValues->SetString( pszKeyName, pActivator->GetValue()->GetString() );

		if ( bIsLightMode )
		{
			if ( bHasSel )
			{
				pEditor->PushUndoState( VarArgs( "Edit %s", pszKeyName ) );
				pEditor->ApplyKVToSelection( pChangeValues );

				// Re-read authoritative state when type or cone changed (reflects default 30/45 cones, clamps, or cleared incompatible cookies).
				const bool bNeedsFullResync =
					!Q_stricmp( pszKeyName, GetLightParamName( LPARAM_LIGHTTYPE ) ) ||
					!Q_stricmp( pszKeyName, GetLightParamName( LPARAM_SPOTCONE_INNER ) ) ||
					!Q_stricmp( pszKeyName, GetLightParamName( LPARAM_SPOTCONE_OUTER ) ) ||
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
					!Q_stricmp( pszKeyName, GetLightParamName( LPARAM_VOLUME_SAMPLES ) ) ||
#endif
					!Q_stricmp( pszKeyName, GetLightParamName( LPARAM_COOKIETEX ) );

				if ( bNeedsFullResync )
				{
					SyncPropertiesFromSelectionValues();
				}
				else
				{
					m_bUpdatingUI = true;
					for ( int i = 0; i < m_hProperties.Count(); i++ )
					{
						PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
						if ( !pClient )
							continue;
						if ( panel == m_hProperties[i] )
						{
							pClient->ResetMultiSelect();
							continue;
						}
						pClient->OnValuesChanged( &pChangeValues, 1, false );
					}
					m_bUpdatingUI = false;
				}
			}
			else
			{
				m_bUpdatingUI = true;
				for ( int i = 0; i < m_hProperties.Count(); i++ )
				{
					PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
					if ( !pClient || panel == m_hProperties[i] )
						continue;
					pClient->OnValuesChanged( &pChangeValues, 1, false );
				}
				m_bUpdatingUI = false;
			}
		}
		else
		{
			pEditor->ApplyKVToGlobalLight( pChangeValues );
			m_bUpdatingUI = true;
			for ( int i = 0; i < m_hProperties.Count(); i++ )
			{
				PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
				if ( !pClient || panel == m_hProperties[i] )
					continue;
				pClient->OnValuesChanged( &pChangeValues, 1, false );
			}
			m_bUpdatingUI = false;
		}

		pChangeValues->deleteThis();
	}

	UpdateVolumeSamplesLabel();
	UpdatePropertyVisibility();
	UpdateWindowTitle();

	// NEVER overwrite the local-light placement template when editing Global Light!
	if ( bIsLightMode )
		SendPropertiesToRoot();
}

void CVGUILightEditor_Properties::OnFileLoaded()
{
	RefreshGlobalLightData();
	if ( GetPropertyMode() == PROPERTYMODE_LIGHT )
		RefreshFromSelection( false );
}

void CVGUILightEditor_Properties::RefreshGlobalLightData()
{
	if ( GetPropertyMode() != PROPERTYMODE_GLOBAL )
		return;

	KeyValues *pKVGlobal = GetLightingEditor()->GetKVGlobalLight();
	if ( !pKVGlobal )
		return;

	m_bUpdatingUI = true;
	FOR_EACH_VEC( m_hProperties, i )
	{
		PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
		if ( pClient )
			pClient->OnValuesChanged( &pKVGlobal, 1, true );
	}
	m_bUpdatingUI = false;
	UpdateWindowTitle();
}

void CVGUILightEditor_Properties::RefreshFromSelection( bool bAutoShow )
{
	OnRequestPropertyLayout( PROPERTYMODE_LIGHT );

	CLightingEditor *pEditor = GetLightingEditor();
	CUtlVector< KeyValues* > hKeyValues;
	pEditor->GetKVFromSelection( hKeyValues );

	if ( hKeyValues.Count() <= 0 )
	{
		// Clear stale multi-select red warning highlights when everything is deselected!
		FOR_EACH_VEC( m_hProperties, i )
		{
			PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
			if ( pClient )
				pClient->ResetMultiSelect();
		}
		UpdateVolumeSamplesLabel();
		UpdateWindowTitle();
		Repaint();
		return;
	}

	m_bUpdatingUI = true;
	FOR_EACH_VEC( m_hProperties, i )
	{
		PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
		if ( pClient )
			pClient->OnValuesChanged( hKeyValues.Base(), hKeyValues.Count(), true );
	}
	m_bUpdatingUI = false;

	FOR_EACH_VEC( hKeyValues, i )
		hKeyValues[i]->deleteThis();

	UpdateVolumeSamplesLabel();
	UpdatePropertyVisibility();
	UpdateWindowTitle();
	SendPropertiesToRoot();

	if ( bAutoShow && !IsVisible() )
		Activate();
}

void CVGUILightEditor_Properties::OnLightSelectionChanged()
{
	RefreshFromSelection( GetLightingEditor()->IsAnythingSelected() );
}

void CVGUILightEditor_Properties::SendPropertiesToRoot()
{
	if ( GetPropertyMode() != PROPERTYMODE_LIGHT )
		return;

	KeyValues *pActiveKV = AllocKVFromVisible();
	KeyValues *pMsg = new KeyValues( "PropertiesChanged_Light" );
	pMsg->SetPtr( "properties", pActiveKV );
	PostActionSignal( pMsg );
}

// ---------------------------------------------------------------------------
// Programmatic UI-path helpers for automated deferred_editor_cmd verification
// ---------------------------------------------------------------------------
bool CVGUILightEditor_Properties::SetLightTypeViaUI( int iType, bool bSimulateKeyboard )
{
	OnRequestPropertyLayout( PROPERTYMODE_LIGHT );
	const char *pszKey = GetLightParamName( LPARAM_LIGHTTYPE );
	FOR_EACH_VEC( m_hProperties, i )
	{
		PropertyComboBox *pCombo = dynamic_cast<PropertyComboBox*>( m_hProperties[i] );
		if ( pCombo && !Q_stricmp( pCombo->GetValue()->GetName(), pszKey ) )
		{
			const bool bChanged = bSimulateKeyboard ? pCombo->SimulateKeyboardSelectRow( iType ) : pCombo->SimulateClickRow( iType );
			if ( bChanged || pCombo->IsMultiSelected() )
				OnPropertyChanged( pCombo );
			return true;
		}
	}
	return false;
}

bool CVGUILightEditor_Properties::SetSpawnflagViaUI( int iFlagBit, bool bSet )
{
	OnRequestPropertyLayout( PROPERTYMODE_LIGHT );
	const char *pszKey = GetLightParamName( LPARAM_SPAWNFLAGS );
	FOR_EACH_VEC( m_hProperties, i )
	{
		PropertyCheckButton *pCheck = dynamic_cast<PropertyCheckButton*>( m_hProperties[i] );
		if ( pCheck && !Q_stricmp( pCheck->GetValue()->GetName(), pszKey ) && pCheck->GetFlag() == iFlagBit )
		{
			pCheck->SetCheckedSilently( bSet );
			pCheck->WriteValue();
			OnPropertyChanged( pCheck );
			return true;
		}
	}
	return false;
}

bool CVGUILightEditor_Properties::SetConeViaUI( float flInnerDeg, float flOuterDeg )
{
	// Apply outer first when widening, or inner first when narrowing, so clamp never fights the target pair.
	bool bOk = true;
	if ( flOuterDeg >= flInnerDeg )
	{
		bOk &= SetFloatParamViaUI( LPARAM_SPOTCONE_OUTER, flOuterDeg );
		bOk &= SetFloatParamViaUI( LPARAM_SPOTCONE_INNER, flInnerDeg );
	}
	else
	{
		bOk &= SetFloatParamViaUI( LPARAM_SPOTCONE_INNER, flInnerDeg );
		bOk &= SetFloatParamViaUI( LPARAM_SPOTCONE_OUTER, flOuterDeg );
	}
	return bOk;
}

bool CVGUILightEditor_Properties::SetFloatParamViaUI( int param, float flVal )
{
	OnRequestPropertyLayout( PROPERTYMODE_LIGHT );
	const char *pszKey = GetLightParamName( (LIGHT_PARAM_ID)param );
	FOR_EACH_VEC( m_hProperties, i )
	{
		PropertyTextEntry *pEntry = dynamic_cast<PropertyTextEntry*>( m_hProperties[i] );
		if ( pEntry && !Q_stricmp( pEntry->GetValue()->GetName(), pszKey ) )
		{
			char szBuf[64];
			FormatCompactFloat( flVal, szBuf, sizeof( szBuf ) );
			pEntry->SetText( szBuf );
			pEntry->WriteValue();
			pEntry->ReadValue();
			OnPropertyChanged( pEntry );
			return true;
		}
	}
	return false;
}

bool CVGUILightEditor_Properties::SetIntParamViaUI( int param, int iVal )
{
	OnRequestPropertyLayout( PROPERTYMODE_LIGHT );
#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	if ( param == LPARAM_VOLUME_SAMPLES )
		UpdateVolumeSamplesLabel();
#endif
	const char *pszKey = GetLightParamName( (LIGHT_PARAM_ID)param );
	FOR_EACH_VEC( m_hProperties, i )
	{
		PropertyTextEntry *pEntry = dynamic_cast<PropertyTextEntry*>( m_hProperties[i] );
		if ( pEntry && !Q_stricmp( pEntry->GetValue()->GetName(), pszKey ) )
		{
			pEntry->SetText( VarArgs( "%i", iVal ) );
			pEntry->WriteValue();
			pEntry->ReadValue();
			OnPropertyChanged( pEntry );
			return true;
		}
	}
	return false;
}

bool CVGUILightEditor_Properties::SetCookieViaUI( const char *pszCookiePath )
{
	OnRequestPropertyLayout( PROPERTYMODE_LIGHT );
	const char *pszKey = GetLightParamName( LPARAM_COOKIETEX );
	// Prefer the currently visible cookie combo (Spot vs Point).
	PropertyCookieComboBox *pFallback = NULL;
	FOR_EACH_VEC( m_hProperties, i )
	{
		PropertyCookieComboBox *pCookie = dynamic_cast<PropertyCookieComboBox*>( m_hProperties[i] );
		if ( pCookie && !Q_stricmp( pCookie->GetValue()->GetName(), pszKey ) )
		{
			if ( pCookie->IsVisible() )
			{
				pCookie->SelectCookiePathViaUI( pszCookiePath );
				OnPropertyChanged( pCookie );
				return true;
			}
			if ( !pFallback )
				pFallback = pCookie;
		}
	}
	if ( pFallback )
	{
		pFallback->SelectCookiePathViaUI( pszCookiePath );
		OnPropertyChanged( pFallback );
		return true;
	}
	return false;
}

static KeyValues *MakeKey( const char *pszName, const char *pszValue )
{
	KeyValues *pDummy = new KeyValues( "" );
	pDummy->SetString( pszName, pszValue );
	KeyValues *pRet = pDummy->GetFirstValue();
	pDummy->RemoveSubKey( pRet );
	pDummy->deleteThis();
	return pRet;
}

void CVGUILightEditor_Properties::CreateProperties_LightEntity()
{
	PropertyTextEntry *pTextEntry = NULL;
	PropertyCheckButton *pCheckButton = NULL;
	PropertySlider *pSlider = NULL;
	PropertyComboBox *pComboBox = NULL;
	PropertyColorPicker *pColorPickerPanel = NULL;

	// Enabled checkbox (stops forcibly enabling disabled lights!)
	pCheckButton = new PropertyCheckButton(
		MakeKey( GetLightParamName( LPARAM_SPAWNFLAGS ), "1" ),
		DEFLIGHT_ENABLED, "Light enabled" );
	pCheckButton->SetPropertyTooltip( "Toggle whether this light is turned on in the world." );
	m_hProperties.AddToTail( pCheckButton );

	pComboBox = new PropertyComboBox( MakeKey( GetLightParamName( LPARAM_LIGHTTYPE ), "0" ) );
	pComboBox->SetLabelName( "Light type:" );
	pComboBox->SetPropertyTooltip( "Switch between omnidirectional Point and directional Spot cone (mouse or arrow keys)." );
	pComboBox->AddItem( "Point", NULL );
	pComboBox->AddItem( "Spot", NULL );
	m_hProperties.AddToTail( pComboBox );

	Visibility_ComboBox vis_spotlight( pComboBox, DEFLIGHTTYPE_SPOT );
	Visibility_ComboBox vis_pointlight( pComboBox, DEFLIGHTTYPE_POINT );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_ORIGIN ), "0 0 0" ),
		PropertyTextEntry::PTENTRY_STRING, true );
	pTextEntry->SetLabelName( "Origin" );
	pTextEntry->SetPropertyTooltip( "World position (X Y Z). Press Enter to apply." );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_ANGLES ), "0 0 0" ),
		PropertyTextEntry::PTENTRY_STRING, true );
	pTextEntry->SetLabelName( "Angles" );
	pTextEntry->SetPropertyTooltip( "Orientation (Pitch Yaw Roll). Press L in viewport to aim at crosshair." );
	m_hProperties.AddToTail( pTextEntry );

	pColorPickerPanel = new PropertyColorPicker( MakeKey( GetLightParamName( LPARAM_DIFFUSE ), "255 255 255 255" ) );
	pColorPickerPanel->SetLabelName( "Diffuse" );
	m_hProperties.AddToTail( pColorPickerPanel );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_DIFFUSE ), "255 255 255 255" ), -1, true );
	pSlider->SetLabelName( "Diffuse Intensity" );
	pSlider->SetRange( 0, 4096 );
	pSlider->SetNumTicks( 16 );
	pSlider->SetComponentIndex( 4, 3 );
	m_hProperties.AddToTail( pSlider );

	pColorPickerPanel = new PropertyColorPicker( MakeKey( GetLightParamName( LPARAM_AMBIENT ), "255 255 255 0" ) );
	pColorPickerPanel->SetLabelName( "Ambient" );
	m_hProperties.AddToTail( pColorPickerPanel );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_AMBIENT ), "255 255 255 0" ), -1, true );
	pSlider->SetLabelName( "Ambient Intensity" );
	pSlider->SetRange( 0, 2550 );
	pSlider->SetNumTicks( 10 );
	pSlider->SetComponentIndex( 4, 3 );
	m_hProperties.AddToTail( pSlider );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_RADIUS ), "256" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Radius" );
	pTextEntry->SetBoundsFloat( true, 1.0f, true, 32768.0f );
	pTextEntry->SetPropertyTooltip( "Maximum light reach in Hammer units [1..32768]." );
	m_hProperties.AddToTail( pTextEntry );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_RADIUS ), "256" ) );
	pSlider->SetRange( 16, 2560 );
	pSlider->SetNumTicks( 10 );
	m_hProperties.AddToTail( pSlider );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_POWER ), "2" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Falloff" );
	pTextEntry->SetBoundsFloat( true, -100000.0f, true, 32.0f );
	pTextEntry->SetPropertyTooltip( "Positive: (1-d/r)^power. Negative: classic Source inverse-square attenuation." );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_SPOTCONE_INNER ), "30" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Cone inner (deg)" );
	pTextEntry->SetBoundsFloat( true, 1.0f, true, 178.0f );
	pTextEntry->CopyVisiblityRule( &vis_spotlight );
	pTextEntry->SetPropertyTooltip( "Full-brightness inner cone angle in degrees (< outer cone)." );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_SPOTCONE_OUTER ), "45" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Cone outer (deg)" );
	pTextEntry->SetBoundsFloat( true, 2.0f, true, 179.0f );
	pTextEntry->CopyVisiblityRule( &vis_spotlight );
	pTextEntry->SetPropertyTooltip( "Outer spot cone cutoff angle in degrees [2..179]." );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_VIS_DIST ), "2048" ),
		PropertyTextEntry::PTENTRY_INT );
	pTextEntry->SetLabelName( "Vis dist" );
	pTextEntry->SetBoundsInt( true, 0, true, 32767 );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_VIS_RANGE ), "512" ),
		PropertyTextEntry::PTENTRY_INT );
	pTextEntry->SetLabelName( "Vis range" );
	pTextEntry->SetBoundsInt( true, 0, true, 32767 );
	m_hProperties.AddToTail( pTextEntry );

	pCheckButton = new PropertyCheckButton(
		MakeKey( GetLightParamName( LPARAM_SPAWNFLAGS ), "1" ),
		DEFLIGHT_SHADOW_ENABLED, "Enable shadows" );
	pCheckButton->SetPropertyTooltip( "Cast real-time dynamic shadows. Disabling also disables volumetrics." );
	m_hProperties.AddToTail( pCheckButton );

	Visibility_CheckButton vis_shadows( pCheckButton );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_SHADOW_DIST ), "1536" ),
		PropertyTextEntry::PTENTRY_INT );
	pTextEntry->SetLabelName( "Shadow dist" );
	pTextEntry->SetBoundsInt( true, 0, true, 32767 );
	pTextEntry->CopyVisiblityRule( &vis_shadows );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_SHADOW_RANGE ), "512" ),
		PropertyTextEntry::PTENTRY_INT );
	pTextEntry->SetLabelName( "Shadow range" );
	pTextEntry->SetBoundsInt( true, 0, true, 32767 );
	pTextEntry->CopyVisiblityRule( &vis_shadows );
	m_hProperties.AddToTail( pTextEntry );

	// Always clickable: checking auto-enables shadows so volumetric fog is occluded by models!
	pCheckButton = new PropertyCheckButton(
		MakeKey( GetLightParamName( LPARAM_SPAWNFLAGS ), "1" ),
		DEFLIGHT_VOLUMETRICS_ENABLED, "Volumetrics (auto shadow)" );
	pCheckButton->SetPropertyTooltip( "Volumetric scattering beam. Automatically enables shadows so light does not bleed through models." );
	m_hProperties.AddToTail( pCheckButton );

#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD || DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	Visibility_CheckButton vis_volume( pCheckButton );
#endif

#if DEFCFG_CONFIGURABLE_VOLUMETRIC_LOD
	{
		const int iCap = GetActiveVolumetricSampleCap();
		const int iMaxAllowed = Max( 48, iCap );
		const int iDefaultSamples = clamp( 28, 12, iCap );
		pTextEntry = new PropertyTextEntry(
			MakeKey( GetLightParamName( LPARAM_VOLUME_SAMPLES ), VarArgs( "%d", iDefaultSamples ) ),
			PropertyTextEntry::PTENTRY_INT );
		pTextEntry->SetLabelName( VarArgs( "Vol. samples (12-%d)", iCap ) );
		pTextEntry->SetBoundsInt( true, 12, true, iMaxAllowed );
		pTextEntry->SetLiveDisplayCapFn( GetActiveVolumetricSampleCap );
		pTextEntry->CopyVisiblityRule( &vis_volume );
		m_hProperties.AddToTail( pTextEntry );
	}
#endif

#if DEFCFG_ADAPTIVE_VOLUMETRIC_LOD
	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_VOLUME_LOD0_DIST ), "256" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Volume LOD 0" );
	pTextEntry->SetBoundsFloat( true, 0.0f, true, 32767.0f );
	pTextEntry->CopyVisiblityRule( &vis_volume );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_VOLUME_LOD1_DIST ), "512" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Volume LOD 1" );
	pTextEntry->SetBoundsFloat( true, 0.0f, true, 32767.0f );
	pTextEntry->CopyVisiblityRule( &vis_volume );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_VOLUME_LOD2_DIST ), "1024" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Volume LOD 2" );
	pTextEntry->SetBoundsFloat( true, 0.0f, true, 32767.0f );
	pTextEntry->CopyVisiblityRule( &vis_volume );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_VOLUME_LOD3_DIST ), "2048" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Volume LOD 3" );
	pTextEntry->SetBoundsFloat( true, 0.0f, true, 32767.0f );
	pTextEntry->CopyVisiblityRule( &vis_volume );
	m_hProperties.AddToTail( pTextEntry );
#endif

	pCheckButton = new PropertyCheckButton(
		MakeKey( GetLightParamName( LPARAM_SPAWNFLAGS ), "1" ),
		DEFLIGHT_COOKIE_ENABLED, "Enable cookie" );
	pCheckButton->SetPropertyTooltip( "Project a 2D texture / VGUI panel (Spot) or cubemap (Point)." );
	m_hProperties.AddToTail( pCheckButton );

	Visibility_CheckButton vis_cookie( pCheckButton );

	PropertyCookieComboBox *pCookieCombo = new PropertyCookieComboBox(
		MakeKey( GetLightParamName( LPARAM_COOKIETEX ), "" ),
		PropertyCookieComboBox::COOKIE_FILTER_2D );
	pCookieCombo->SetLabelName( "Spot cookie (2D)" );
	pCookieCombo->CopyVisiblityRule( &vis_cookie );
	pCookieCombo->CopyVisiblityRule( &vis_spotlight );
	m_hProperties.AddToTail( pCookieCombo );

	pCookieCombo = new PropertyCookieComboBox(
		MakeKey( GetLightParamName( LPARAM_COOKIETEX ), "" ),
		PropertyCookieComboBox::COOKIE_FILTER_CUBEMAP );
	pCookieCombo->SetLabelName( "Point cookie (Cube)" );
	pCookieCombo->CopyVisiblityRule( &vis_cookie );
	pCookieCombo->CopyVisiblityRule( &vis_pointlight );
	m_hProperties.AddToTail( pCookieCombo );

	pCheckButton = new PropertyCheckButton(
		MakeKey( GetLightParamName( LPARAM_SPAWNFLAGS ), "1" ),
		DEFLIGHT_LIGHTSTYLE_ENABLED, "Enable lightstyle" );
	m_hProperties.AddToTail( pCheckButton );

	Visibility_CheckButton vis_style( pCheckButton );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_STYLE_SEED ), "-1" ),
		PropertyTextEntry::PTENTRY_INT );
	pTextEntry->SetLabelName( "Style seed" );
	pTextEntry->CopyVisiblityRule( &vis_style );
	pTextEntry->SetBoundsInt( true, -1, true, DEFLIGHT_SEED_MAX );
	pTextEntry->SetPropertyTooltip( "Noise seed [-1 = random, 0..32767]." );
	m_hProperties.AddToTail( pTextEntry );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_STYLE_AMT ), "0.5" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Style amount" );
	pTextEntry->CopyVisiblityRule( &vis_style );
	pTextEntry->SetBoundsFloat( true, 0.0f, true, 1.0f );
	m_hProperties.AddToTail( pTextEntry );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_STYLE_AMT ), "0.5" ), 100 );
	pSlider->SetRange( 0, 100 );
	pSlider->SetNumTicks( 5 );
	pSlider->CopyVisiblityRule( &vis_style );
	m_hProperties.AddToTail( pSlider );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_STYLE_SPEED ), "2.0" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Style speed" );
	pTextEntry->CopyVisiblityRule( &vis_style );
	pTextEntry->SetBoundsFloat( true, 0.0f, false );
	m_hProperties.AddToTail( pTextEntry );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_STYLE_SPEED ), "2.0" ), 100 );
	pSlider->SetRange( 0, 5000 );
	pSlider->SetNumTicks( 10 );
	pSlider->CopyVisiblityRule( &vis_style );
	m_hProperties.AddToTail( pSlider );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_STYLE_SMOOTH ), "0.5" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Style smooth" );
	pTextEntry->CopyVisiblityRule( &vis_style );
	pTextEntry->SetBoundsFloat( true, 0.0f, true, 1.0f );
	m_hProperties.AddToTail( pTextEntry );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_STYLE_SMOOTH ), "0.5" ), 100 );
	pSlider->SetRange( 0, 100 );
	pSlider->SetNumTicks( 5 );
	pSlider->CopyVisiblityRule( &vis_style );
	m_hProperties.AddToTail( pSlider );

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_STYLE_RANDOM ), "0.5" ),
		PropertyTextEntry::PTENTRY_FLOAT );
	pTextEntry->SetLabelName( "Style random" );
	pTextEntry->CopyVisiblityRule( &vis_style );
	pTextEntry->SetBoundsFloat( true, 0.0f, true, 1.0f );
	m_hProperties.AddToTail( pTextEntry );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_STYLE_RANDOM ), "0.5" ), 100 );
	pSlider->SetRange( 0, 100 );
	pSlider->SetNumTicks( 5 );
	pSlider->CopyVisiblityRule( &vis_style );
	m_hProperties.AddToTail( pSlider );
}

void CVGUILightEditor_Properties::CreateProperties_GlobalLight()
{
	PropertyTextEntry *pTextEntry = NULL;
	PropertyCheckButton *pCheckButton = NULL;
	PropertySlider *pSlider = NULL;
	PropertyColorPicker *pColorPickerPanel = NULL;

	pTextEntry = new PropertyTextEntry(
		MakeKey( GetLightParamName( LPARAM_ANGLES ), "45 0 0" ),
		PropertyTextEntry::PTENTRY_STRING, true );
	pTextEntry->SetLabelName( "Angles" );
	m_hProperties.AddToTail( pTextEntry );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_ANGLES ), "45 0 0" ) );
	pSlider->SetRange( -180, 180 );
	pSlider->SetNumTicks( 12 );
	pSlider->SetLabelName( "Yaw" );
	pSlider->SetComponentIndex( 3, 1 );
	m_hProperties.AddToTail( pSlider );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_ANGLES ), "45 0 0" ) );
	pSlider->SetRange( -90, 90 );
	pSlider->SetNumTicks( 12 );
	pSlider->SetLabelName( "Pitch" );
	pSlider->SetComponentIndex( 3, 0 );
	m_hProperties.AddToTail( pSlider );

	pColorPickerPanel = new PropertyColorPicker( MakeKey( GetLightParamName( LPARAM_DIFFUSE ), "128 128 128 255" ) );
	pColorPickerPanel->SetLabelName( "Diffuse" );
	m_hProperties.AddToTail( pColorPickerPanel );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_DIFFUSE ), "255 255 255 255" ) );
	pSlider->SetLabelName( "Diffuse Intensity" );
	pSlider->SetRange( 0, 1275 );
	pSlider->SetNumTicks( 10 );
	pSlider->SetComponentIndex( 4, 3 );
	m_hProperties.AddToTail( pSlider );

	pColorPickerPanel = new PropertyColorPicker( MakeKey( GetLightParamName( LPARAM_AMBIENT_LOW ), "0 0 0 0" ) );
	pColorPickerPanel->SetLabelName( "Ambient Low" );
	m_hProperties.AddToTail( pColorPickerPanel );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_AMBIENT_LOW ), "0 0 0 0" ) );
	pSlider->SetLabelName( "Ambient Low Int." );
	pSlider->SetRange( 0, 1275 );
	pSlider->SetNumTicks( 10 );
	pSlider->SetComponentIndex( 4, 3 );
	m_hProperties.AddToTail( pSlider );

	pColorPickerPanel = new PropertyColorPicker( MakeKey( GetLightParamName( LPARAM_AMBIENT_HIGH ), "0 0 0 0" ) );
	pColorPickerPanel->SetLabelName( "Ambient High" );
	m_hProperties.AddToTail( pColorPickerPanel );

	pSlider = new PropertySlider( MakeKey( GetLightParamName( LPARAM_AMBIENT_HIGH ), "0 0 0 0" ) );
	pSlider->SetLabelName( "Ambient High Int." );
	pSlider->SetRange( 0, 1275 );
	pSlider->SetNumTicks( 10 );
	pSlider->SetComponentIndex( 4, 3 );
	m_hProperties.AddToTail( pSlider );

	pCheckButton = new PropertyCheckButton(
		MakeKey( GetLightParamName( LPARAM_SPAWNFLAGS ), "1" ),
		DEFLIGHTGLOBAL_ENABLED, "Enable global light" );
	m_hProperties.AddToTail( pCheckButton );

	pCheckButton = new PropertyCheckButton(
		MakeKey( GetLightParamName( LPARAM_SPAWNFLAGS ), "1" ),
		DEFLIGHTGLOBAL_SHADOW_ENABLED, "Enable CSM shadows" );
	m_hProperties.AddToTail( pCheckButton );

	pCheckButton = new PropertyCheckButton(
		MakeKey( GetLightParamName( LPARAM_SPAWNFLAGS ), "0" ),
		DEFLIGHTGLOBAL_TRANSITION_FADE, "Transition fade" );
	pCheckButton->SetPropertyTooltip( "Smoothly fade global light transitions (DEFLIGHTGLOBAL_TRANSITION_FADE)." );
	m_hProperties.AddToTail( pCheckButton );

	RefreshGlobalLightData();
}

void CVGUILightEditor_Properties::UpdatePropertyVisibility()
{
	const int iSliderPos = m_pListRoot->GetScrollbar()->GetValue();
	m_pListRoot->RemoveAll();

	for ( int i = 0; i < m_hProperties.Count(); i++ )
	{
		PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
		Assert( pClient != NULL );
		if ( !pClient )
			continue;

		Label *pLabel = pClient->GetLabel();
		if ( !pClient->ShouldDraw() )
		{
			m_hProperties[i]->SetVisible( false );
			if ( pLabel )
				pLabel->SetVisible( false );
			continue;
		}

		m_hProperties[i]->SetVisible( true );
		if ( pLabel )
			pLabel->SetVisible( true );

		const bool bShouldBeEnabled = pClient->ShouldBeEnabled();
		if ( bShouldBeEnabled != m_hProperties[i]->IsEnabled() )
			m_hProperties[i]->SetEnabled( bShouldBeEnabled );

		AddPropertyToList( m_hProperties[i] );
	}

	m_pListRoot->GetScrollbar()->SetValue( iSliderPos );
	m_pListRoot->InvalidateLayout();
}

void CVGUILightEditor_Properties::AddPropertyToList( Panel *panel )
{
	const int w = m_pListRoot->GetWide();
	panel->SetWide( w );

	PropertyClient *pClient = dynamic_cast<PropertyClient*>( panel );
	Assert( pClient != NULL );
	m_pListRoot->AddItem( pClient->GetLabel(), panel );
}

void CVGUILightEditor_Properties::PropertiesReadAll()
{
	m_bUpdatingUI = true;
	for ( int i = 0; i < m_hProperties.Count(); i++ )
	{
		PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
		if ( pClient )
			pClient->ReadValue();
	}
	m_bUpdatingUI = false;
}

KeyValues *CVGUILightEditor_Properties::AllocKVFromVisible()
{
	KeyValues *pRet = new KeyValues( "" );

	bool bHasSpawnflags = false;
	int iMergedSpawnflags = 0;

	for ( int i = 0; i < m_hProperties.Count(); i++ )
	{
		if ( !m_hProperties[i]->IsVisible() )
			continue;

		PropertyClient *pClient = dynamic_cast<PropertyClient*>( m_hProperties[i] );
		if ( !pClient )
			continue;

		const char *pszName = pClient->GetValue()->GetName();

		PropertyCheckButton *pCheck = dynamic_cast<PropertyCheckButton*>( m_hProperties[i] );
		if ( pCheck != NULL && !Q_stricmp( pszName, GetLightParamName( LPARAM_SPAWNFLAGS ) ) )
		{
			bHasSpawnflags = true;
			if ( pCheck->IsSelected() )
				iMergedSpawnflags |= pCheck->GetFlag();
			else
				iMergedSpawnflags &= ~pCheck->GetFlag();
			continue;
		}

		// Never let clamped sliders overwrite exact PropertyTextEntry values (radius, style_speed, etc.).
		if ( dynamic_cast<PropertySlider*>( m_hProperties[i] ) != NULL &&
			( !Q_stricmp( pszName, GetLightParamName( LPARAM_RADIUS ) ) ||
			  !Q_stricmp( pszName, GetLightParamName( LPARAM_STYLE_SPEED ) ) ) &&
			pRet->FindKey( pszName ) != NULL )
		{
			continue;
		}

		pRet->SetString( pszName, pClient->GetValue()->GetString() );
	}

	if ( bHasSpawnflags )
	{
		if ( ( iMergedSpawnflags & DEFLIGHT_VOLUMETRICS_ENABLED ) && GetPropertyMode() == PROPERTYMODE_LIGHT )
			iMergedSpawnflags |= DEFLIGHT_SHADOW_ENABLED;
		pRet->SetInt( GetLightParamName( LPARAM_SPAWNFLAGS ), iMergedSpawnflags );
	}

	return pRet;
}
