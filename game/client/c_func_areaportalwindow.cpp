//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//
//=============================================================================//
#include "cbase.h"
#include "view.h"
#include "viewrender.h"
#include "model_types.h"
#include "ivrenderview.h"
#include "engine/ivmodelinfo.h"
#include "materialsystem/imaterial.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_map_lighting.h"
#include "weather/c_weather_system.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define VIEWER_PADDING	80.0f

extern int DeferredMaterials_GetReplaceGeneration();

class C_FuncAreaPortalWindow : public C_BaseEntity
{
public:
	DECLARE_CLIENTCLASS();
	DECLARE_CLASS( C_FuncAreaPortalWindow, C_BaseEntity );


// Overrides.
public:

	virtual void	ComputeFxBlend();
	virtual bool	IsTransparent();
	virtual RenderGroup_t GetRenderGroup() OVERRIDE;
	virtual int		DrawModel( int flags );
	virtual void	GetColorModulation( float *color ) OVERRIDE;
	virtual bool	ShouldReceiveProjectedTextures( int flags );

private:

	float			GetDistanceBlend();
	void			ClassifyPanel();
	bool			IsDeferredPanel();

	const model_t	*m_pProxyModel = NULL;
	int				m_nMaterialGeneration = -1;
	bool			m_bWindowProxy = false;
	bool			m_bDeferredBrush = false;
	bool			m_bRoomPass = false;



public:
	float			m_flFadeStartDist;	// Distance at which it starts fading (when <= this, alpha=m_flTranslucencyLimit).
	float			m_flFadeDist;		// Distance at which it becomes solid.

	// 0-1 value - minimum translucency it's allowed to get to.
	float			m_flTranslucencyLimit;

	int				m_iBackgroundModelIndex;
};



IMPLEMENT_CLIENTCLASS_DT( C_FuncAreaPortalWindow, DT_FuncAreaPortalWindow, CFuncAreaPortalWindow )
	RecvPropFloat( RECVINFO( m_flFadeStartDist ) ),
	RecvPropFloat( RECVINFO( m_flFadeDist ) ),
	RecvPropFloat( RECVINFO( m_flTranslucencyLimit ) ),
	RecvPropInt( RECVINFO( m_iBackgroundModelIndex ) )
END_RECV_TABLE()



void C_FuncAreaPortalWindow::ComputeFxBlend()
{
	// We reset our blend down below so pass anything except 0 to the renderer.
	m_nRenderFXBlend = 255;

#ifdef _DEBUG
	m_nFXComputeFrame = gpGlobals->framecount;
#endif

}


bool C_FuncAreaPortalWindow::IsTransparent()
{
	return true;
}


// Mappers also use an areaportalwindow for doors, shutters and light
// panels. Classify the target brush once, at the point it can be drawn.
void C_FuncAreaPortalWindow::ClassifyPanel()
{
	const model_t *model = GetModel();
	const int generation = DeferredMaterials_GetReplaceGeneration();
	if ( model && ( model != m_pProxyModel || generation != m_nMaterialGeneration ) )
	{
		m_bWindowProxy = false;
		m_pProxyModel = model;
		m_nMaterialGeneration = generation;
		m_bRoomPass = false;
		m_bDeferredBrush = false;
		IMaterial *mats[64] = {};
		const int count = modelinfo->GetModelMaterialCount( model );
		if ( count > 0 && count <= ARRAYSIZE( mats ) )
		{
			modelinfo->GetModelMaterials( model, count, mats );
			for ( int i = 0; i < count; ++i )
			{
				if ( !mats[i] || mats[i]->IsErrorMaterial() )
					continue;
				const char *name = mats[i]->GetName();
				const char *shader = mats[i]->GetShaderName();
				if ( shader && !V_stricmp( shader, "DEFERRED_WINDOWPORTAL" ) )
					m_bRoomPass = true;
				if ( shader && !V_stricmp( shader, "DEFERRED_BRUSH" ) )
					m_bDeferredBrush = true;
				if ( ( shader && V_stristr( shader, "WindowImposter" ) ) ||
					( name && ( V_stristr( name, "dev/dev_windowportal" ) || V_stristr( name, "dev/reflectivity_" ) ||
						V_stristr( name, "nature/blue_sky" ) || V_stristr( name, "glass/glasswindow" ) ) ) )
				{
					m_bWindowProxy = true;
				}
			}
		}
	}
}

bool C_FuncAreaPortalWindow::IsDeferredPanel()
{
	if ( !GetModel() || m_iBackgroundModelIndex >= 0 || !GetDeferredManager() ||
		!GetDeferredManager()->IsDeferredRenderingEnabled() )
		return false;
	ClassifyPanel();
	return m_bDeferredBrush || m_bRoomPass;
}


// The opaque end of a window fade is a view of the room captured during
// the map build. DrawBrushModelEx supplies the entity modulation each draw,
// overriding the window material's $color. Scale its RGB here, leaving the
// distance fade (including portal occlusion and FOV) under engine control.
void C_FuncAreaPortalWindow::GetColorModulation( float *color )
{
	BaseClass::GetColorModulation( color );
	if ( !GetDeferredManager() || !GetDeferredManager()->IsDeferredRenderingEnabled() ||
		!GetWeatherSystem() || !GetWeatherSystem()->IsActive() || !GetModel() )
		return;
	ClassifyPanel();
	if ( !m_bWindowProxy )
		return;
	const float day = clamp( GetWeatherSystem()->GetEnvLightScale(), 0.0f, 1.0f );
	float gain = 0.44f + 0.56f * day;
	if ( m_bRoomPass && !m_bDeferredBrush )
	{
		// The room texture, unlike the legacy fade, is sampled in linear
		// space. Follow the same exterior fill + local light split as the
		// near room. The moon fill fades before the sun has risen.
		const Vector center = WorldSpaceCenter();
		const float lamp = clamp( DeferredLampCoverage( center ), 0.0f, 1.0f );
		const float opening = DeferredWindowProbeFraction( center );
		const float night = clamp( GetWeatherSystem()->GetNightFactor(), 0.0f, 1.0f );
		const float sky = day * ( 1.0f + 0.18f * opening ) + night * ( 0.10f + 0.05f * opening );
		gain = sqrtf( clamp( Lerp( lamp, sky, 0.75f + 0.25f * day ), 0.0f, 1.0f ) );
	}
	for ( int k = 0; k < 3; ++k )
		color[k] *= gain;
}


// The engine normally submits a single-material window only as a
// translucent entity. A closed area also needs a depth surface so the
// volumetric pass cannot illuminate it from the landscape behind it.
RenderGroup_t C_FuncAreaPortalWindow::GetRenderGroup()
{
	return IsDeferredPanel() ? RENDER_GROUP_TWOPASS : BaseClass::GetRenderGroup();
}

int C_FuncAreaPortalWindow::DrawModel( int flags )
{
	if ( !m_bReadyToDraw )
		return 0;

	if( !GetModel() )
		return 0;

	// Make sure we're a brush model.
	int modelType = modelinfo->GetModelType( GetModel() );
	if( modelType != mod_brush )
		return 0;

	const bool panel = IsDeferredPanel();
	const bool solidPass = ( flags & STUDIO_TWOPASS ) && !( flags & STUDIO_TRANSPARENCY );
	const float blend = GetDistanceBlend();
	if ( panel )
	{
		// The panel conceals an area removed from the eye's visibility set.
		// Never turn that occlusion helper into a physical sun or rain caster.
		if ( blend <= 0.0f || ( solidPass && blend < 1.0f ) ||
			CurrentViewID() == VIEW_DEFERRED_SHADOW || CurrentViewID() == VIEW_SHADOW_DEPTH_TEXTURE )
			return 0;
	}

	// Both the solid and WindowImposter faces fade in the sorted colour
	// pass. Keep the alpha-modulated material snapshot at the endpoint,
	// where the colour shader maps 254/255 to full coverage.
	render->SetBlend( panel && !solidPass ? Min( blend, 254.0f / 255.0f ) : blend );
	DrawBrushModelMode_t mode = DBM_DRAW_ALL;
	if ( flags & STUDIO_TWOPASS )
	{
		// A closed room proxy is flagged translucent. In the solid pass
		// its shader writes the panel depth and leaves colour to the fade.
		if ( !panel )
			mode = solidPass ? DBM_DRAW_OPAQUE_ONLY : DBM_DRAW_TRANSLUCENT_ONLY;
		else if ( solidPass && !m_bRoomPass )
			mode = DBM_DRAW_OPAQUE_ONLY;
	}

	render->DrawBrushModelEx( 
		this, 
		(model_t *)GetModel(), 
		GetAbsOrigin(), 
		GetAbsAngles(), 
		mode );

	// Draw the optional foreground model next.
	// Only use the alpha in the texture from the thing in the front.
	if (m_iBackgroundModelIndex >= 0)
	{
		render->SetBlend( 1 );
		model_t *pBackground = ( model_t * )modelinfo->GetModel( m_iBackgroundModelIndex );
		if( pBackground && modelinfo->GetModelType( pBackground ) == mod_brush )
		{
			render->DrawBrushModelEx( 
				this, 
				pBackground, 
				GetAbsOrigin(), 
				GetAbsAngles(), 
				mode );
		}
	}

	return 1;
}


float C_FuncAreaPortalWindow::GetDistanceBlend()
{
	// Get the viewer's distance to us.
	float flDist = CollisionProp()->CalcDistanceFromPoint( CurrentViewOrigin() );
	C_BasePlayer *local = C_BasePlayer::GetLocalPlayer();
	if ( local )
	{
		flDist *= local->GetFOVDistanceAdjustFactor();
	}
	
	return RemapValClamped( flDist, m_flFadeStartDist, m_flFadeDist, m_flTranslucencyLimit, 1 );
}

bool C_FuncAreaPortalWindow::ShouldReceiveProjectedTextures( int flags )
{
	return false;
}


