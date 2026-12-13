//========= HL2RPM ============================================================//
//
// Purpose: Dynamic deferred lights for glowing weapons, projectiles, and
//          emissive items (Gravity Gun, Crossbow & hot bolts, Stunstick,
//          Combine balls, RPG rockets & laser dot, grenades, chargers, and
//          any weapon/entity carrying active glowing sprites).
//
//=============================================================================//

#include "cbase.h"
#include "c_baseplayer.h"
#include "c_basecombatweapon.h"
#include "c_baseviewmodel.h"
#include "cliententitylist.h"
#include "model_types.h"
#include "Sprite.h"
#include "iinput.h"
#include "view.h"
#include "deferred/deferred_shared_common.h"
#include "deferred/deferred_weaponlight.h"
#include "deferred/deferred_dlight_bridge.h"

#include "tier0/memdbgon.h"

static ConVar r_deferred_weaponlights( "r_deferred_weaponlights", "1", FCVAR_ARCHIVE,
	"HL2RPM: glowing weapons, projectiles and emissive items illuminate nearby surfaces" );
static ConVar r_deferred_weaponlights_scale( "r_deferred_weaponlights_scale", "1.0", FCVAR_ARCHIVE,
	"HL2RPM: brightness multiplier for glowing weapon/item deferred lights", true, 0.0f, true, 4.0f );
static ConVar r_deferred_weaponlights_max( "r_deferred_weaponlights_max", "12", FCVAR_ARCHIVE,
	"HL2RPM: maximum simultaneous glowing weapon/item deferred lights", true, 0.0f, true, 32.0f );
static ConVar r_deferred_weaponlights_debug( "r_deferred_weaponlights_debug", "0", 0,
	"HL2RPM: print active glowing weapon/item deferred lights" );

// Unique stable key per light source:
//   key == -1 : local player's held active weapon
//   key >=  0 : entity index (world projectile / item / NPC / parent of attached sprite)
struct WeaponLightSlot_t
{
	int iKey;
	def_light_t *pLight;
	Vector vecPos;
	Vector vecColor;
	float flRadius;
	float flFalloff;
	Vector vecLastTracedPos;
	float flLastTracedRadius;
	int iFrame;
};

struct WeaponLightCandidate_t
{
	int iKey;
	Vector vecPos;
	Vector vecColor;
	float flRadius;
	float flFalloff;
	float flScore;
	const char *pszTag;
};

static CUtlVector< WeaponLightSlot_t > s_WeaponLights;

static float s_flHeldPhysActivity = 0.0f;
static float s_flHeldCrossbowHeat = 0.0f;

static int CandidateSortDesc( const WeaponLightCandidate_t *a, const WeaponLightCandidate_t *b )
{
	return ( a->flScore > b->flScore ) ? -1 : ( ( a->flScore < b->flScore ) ? 1 : 0 );
}

static void RemoveSlot( int i )
{
	if ( s_WeaponLights[i].pLight )
	{
		GetLightingManager()->RemoveLight( s_WeaponLights[i].pLight );
		delete s_WeaponLights[i].pLight;
	}
	s_WeaponLights.Remove( i );
}

bool DeferredWeaponLights_IsWeaponLight( const def_light_t *l )
{
	for ( int i = 0; i < s_WeaponLights.Count(); i++ )
	{
		if ( s_WeaponLights[i].pLight == l )
			return true;
	}
	return false;
}

void DeferredWeaponLights_Clear()
{
	for ( int i = s_WeaponLights.Count() - 1; i >= 0; i-- )
		RemoveSlot( i );
	s_flHeldPhysActivity = 0.0f;
	s_flHeldCrossbowHeat = 0.0f;
}

static bool IsAdditiveSpriteMode( int iRenderMode )
{
	return iRenderMode == kRenderTransAdd ||
		iRenderMode == kRenderTransAddFrameBlend ||
		iRenderMode == kRenderGlow ||
		iRenderMode == kRenderWorldGlow;
}

// Convert sprite sRGB render color to linear, inferring hue from the sprite material name
// when m_clrRender is neutral white (e.g. sprites/orangecore1.vmt encodes orange in the VTF).
static Vector InferSpriteLinearColor( CSprite *pSprite, const char *pszModelName )
{
	const color32 clr = pSprite->GetRenderColor();
	float r = powf( clamp( clr.r / 255.0f, 0.0f, 1.0f ), 2.2f );
	float g = powf( clamp( clr.g / 255.0f, 0.0f, 1.0f ), 2.2f );
	float b = powf( clamp( clr.b / 255.0f, 0.0f, 1.0f ), 2.2f );

	const float flMin = Min( r, Min( g, b ) );
	const float flMax = Max( r, Max( g, b ) );
	const bool bNearWhite = ( flMax > 0.25f && ( flMax - flMin ) < 0.15f * flMax );

	if ( bNearWhite && pszModelName && pszModelName[0] )
	{
		if ( V_stristr( pszModelName, "orange" ) || V_stristr( pszModelName, "fire" ) || V_stristr( pszModelName, "flame" ) || V_stristr( pszModelName, "amber" ) )
			return Vector( 1.0f, 0.42f, 0.08f );
		if ( V_stristr( pszModelName, "red" ) || V_stristr( pszModelName, "laser" ) )
			return Vector( 1.0f, 0.10f, 0.04f );
		if ( V_stristr( pszModelName, "blue" ) || V_stristr( pszModelName, "cyan" ) || V_stristr( pszModelName, "lgtning" ) || V_stristr( pszModelName, "plasma" ) || V_stristr( pszModelName, "ar2" ) )
			return Vector( 0.28f, 0.72f, 1.0f );
		if ( V_stristr( pszModelName, "green" ) || V_stristr( pszModelName, "vort" ) || V_stristr( pszModelName, "acid" ) )
			return Vector( 0.25f, 1.0f, 0.35f );
		if ( V_stristr( pszModelName, "yellow" ) )
			return Vector( 1.0f, 0.80f, 0.22f );
		if ( V_stristr( pszModelName, "purple" ) || V_stristr( pszModelName, "violet" ) )
			return Vector( 0.75f, 0.25f, 1.0f );
	}

	return Vector( r, g, b );
}

// Compute a wall-safe light origin in front of the local player's active weapon
static Vector ComputeHeldWeaponLightOrigin( C_BasePlayer *pLocal, const Vector &vecViewOrigin )
{
	if ( ::input && ::input->CAM_IsThirdPerson() )
	{
		C_BaseCombatWeapon *pWpn = pLocal->GetActiveWeapon();
		Vector vecFwd;
		AngleVectors( pLocal->GetAbsAngles(), &vecFwd );
		Vector vecPos = ( pWpn ? pWpn->WorldSpaceCenter() : pLocal->WorldSpaceCenter() ) + vecFwd * 12.0f + Vector( 0, 0, 8.0f );
		return vecPos;
	}

	const Vector &vecEye = vecViewOrigin;
	const Vector vecFwd = MainViewForward();
	const Vector vecRight = MainViewRight();
	const Vector vecUp = MainViewUp();

	const Vector vecDesired = vecEye + vecFwd * 24.0f + vecRight * 6.5f - vecUp * 6.0f;
	trace_t tr;
	UTIL_TraceLine( vecEye, vecDesired, MASK_SOLID_BRUSHONLY, pLocal, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction < 1.0f )
	{
		Vector vecDir = vecDesired - vecEye;
		const float flDist = VectorNormalize( vecDir );
		const float flPullback = Min( 6.0f, flDist * tr.fraction * 0.5f );
		return tr.endpos - vecDir * flPullback;
	}
	return vecDesired;
}

static bool HasExplicitCandidateForKey( const CUtlVector< WeaponLightCandidate_t > &candidates, int iKey )
{
	for ( int i = 0; i < candidates.Count(); i++ )
	{
		if ( candidates[i].iKey == iKey )
			return true;
	}
	return false;
}

static void AddCandidate( CUtlVector< WeaponLightCandidate_t > &candidates, const Vector &vecViewOrigin,
	int iKey, const Vector &vecPos, const Vector &vecColor, float flRadius, float flFalloff, const char *pszTag, bool bPriorityHeld = false )
{
	const float flLum = vecColor.x * 0.30f + vecColor.y * 0.59f + vecColor.z * 0.11f;
	if ( flLum < 0.015f || flRadius < 24.0f )
		return;

	const float flDist = vecPos.DistTo( vecViewOrigin );
	if ( !bPriorityHeld && flDist > flRadius + 1600.0f )
		return;

	WeaponLightCandidate_t &c = candidates[ candidates.AddToTail() ];
	c.iKey = iKey;
	c.vecPos = vecPos;
	c.vecColor = vecColor;
	c.flRadius = flRadius;
	c.flFalloff = flFalloff;
	c.pszTag = pszTag;
	c.flScore = bPriorityHeld
		? ( 1.0e6f + flLum * flRadius )
		: ( flLum * flRadius / ( 1.0f + flDist / Max( flRadius, 1.0f ) ) );
}

void DeferredWeaponLights_Update( const Vector &vecViewOrigin )
{
	static int s_iLastFrame = -1;
	if ( gpGlobals->framecount == s_iLastFrame )
		return;
	s_iLastFrame = gpGlobals->framecount;

	if ( !r_deferred_weaponlights.GetBool() || !GetDeferredManager() || !GetDeferredManager()->IsDeferredRenderingEnabled() )
	{
		if ( s_WeaponLights.Count() )
			DeferredWeaponLights_Clear();
		return;
	}

	const float flScale = r_deferred_weaponlights_scale.GetFloat();
	if ( flScale <= 1e-4f )
	{
		if ( s_WeaponLights.Count() )
			DeferredWeaponLights_Clear();
		return;
	}

	const float flNow = gpGlobals->curtime;
	const float flDt = clamp( gpGlobals->frametime, 0.0f, 0.1f );

	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	C_BaseViewModel *pLocalVM = ( pLocal && pLocal->IsAlive() ) ? pLocal->GetViewModel() : NULL;
	C_BaseCombatWeapon *pActiveWpn = ( pLocal && pLocal->IsAlive() ) ? pLocal->GetActiveWeapon() : NULL;

	// Aggregated sprite glow attached to the local player's viewmodel
	Vector vecVMSpriteColor( 0, 0, 0 );
	float flVMSpriteWeight = 0.0f;
	float flVMSpriteMaxBright = 0.0f;
	float flVMSpriteMaxScale = 0.0f;
	bool bVMSpriteHasBlue = false;
	bool bVMSpriteHasCore = false;
	int nVMSprites = 0;

	CUtlVector< WeaponLightCandidate_t > candidates;
	// Attached world sprites (collected during the single entity scan, then merged per move-parent)
	struct ParentSpriteAccum_t
	{
		int iParentEntIndex;
		Vector vecPosSum;
		Vector vecColSum;
		float flWeightSum;
		float flMaxScale;
		int nCount;
	};
	CUtlVector< ParentSpriteAccum_t > worldSpriteParents;

	const int iMaxEnt = ClientEntityList().GetHighestEntityIndex();
	for ( int i = 1; i <= iMaxEnt; i++ )
	{
		IClientEntity *pClientEnt = ClientEntityList().GetClientEntity( i );
		if ( !pClientEnt || pClientEnt->IsDormant() )
			continue;

		C_BaseEntity *pEnt = pClientEnt->GetBaseEntity();
		if ( !pEnt || pEnt->IsEffectActive( EF_NODRAW ) )
			continue;

		const model_t *pModel = pEnt->GetModel();
		ClientClass *pCC = pEnt->GetClientClass();
		const char *pszClass = ( pCC && pCC->GetName() ) ? pCC->GetName() : "";
		const char *pszModel = pModel ? modelinfo->GetModelName( pModel ) : "";

		// 1) Active glowing CSprite entities (viewmodel-attached or attached to world weapons/projectiles/props)
		if ( pModel && modelinfo->GetModelType( pModel ) == mod_sprite )
		{
			CSprite *pSprite = dynamic_cast< CSprite * >( pEnt );
			if ( !pSprite || !pSprite->IsVisible() || !IsAdditiveSpriteMode( pSprite->GetRenderMode() ) )
				continue;

			const float flBright = clamp( pSprite->GetRenderBrightness() / 255.0f, 0.0f, 1.0f );
			const float flSprScale = pSprite->GetRenderScale();
			if ( flBright < 0.03f || flSprScale < 0.01f )
				continue;

			C_BaseEntity *pParent = pSprite->m_hAttachedToEntity.Get();
			if ( !pParent )
				pParent = pSprite->GetMoveParent();

			const Vector vecSprCol = InferSpriteLinearColor( pSprite, pszModel );
			const float flWeight = flBright * clamp( flSprScale * 3.0f, 0.15f, 2.5f );

			if ( pLocalVM && pParent == pLocalVM )
			{
				vecVMSpriteColor += vecSprCol * flWeight;
				flVMSpriteWeight += flWeight;
				flVMSpriteMaxBright = Max( flVMSpriteMaxBright, flBright );
				flVMSpriteMaxScale = Max( flVMSpriteMaxScale, flSprScale );
				if ( vecSprCol.z > vecSprCol.x * 1.3f || ( pszModel && ( V_stristr( pszModel, "blue" ) || V_stristr( pszModel, "lgtning" ) ) ) )
					bVMSpriteHasBlue = true;
				if ( pszModel && ( V_stristr( pszModel, "core" ) || V_stristr( pszModel, "flare" ) ) )
					bVMSpriteHasCore = true;
				nVMSprites++;
				continue;
			}

			// World sprite attached to a moving/weapon/item/NPC parent entity
			// Skip vehicles: vehicles manage their own per-lamp deferred headlights, brake lights, and hazard blinkers
			// (averaging corner hazard sprites would otherwise place a bogus orange blob in the center of the car!).
			if ( pParent && !pParent->IsDormant() && pParent != pLocal && pParent->GetClientVehicle() == NULL )
			{
				const int iParentIdx = pParent->entindex();
				Vector vecSprPos = pSprite->GetRenderOrigin();
				if ( vecSprPos.IsZero() )
					vecSprPos = pParent->WorldSpaceCenter();

				int iFound = -1;
				for ( int p = 0; p < worldSpriteParents.Count(); p++ )
				{
					if ( worldSpriteParents[p].iParentEntIndex == iParentIdx )
					{
						iFound = p;
						break;
					}
				}
				if ( iFound < 0 )
				{
					iFound = worldSpriteParents.AddToTail();
					worldSpriteParents[iFound].iParentEntIndex = iParentIdx;
					worldSpriteParents[iFound].vecPosSum.Init();
					worldSpriteParents[iFound].vecColSum.Init();
					worldSpriteParents[iFound].flWeightSum = 0.0f;
					worldSpriteParents[iFound].flMaxScale = 0.0f;
					worldSpriteParents[iFound].nCount = 0;
				}
				ParentSpriteAccum_t &acc = worldSpriteParents[iFound];
				acc.vecPosSum += vecSprPos * flWeight;
				acc.vecColSum += vecSprCol * flWeight;
				acc.flWeightSum += flWeight;
				acc.flMaxScale = Max( acc.flMaxScale, flSprScale );
				acc.nCount++;
			}
			continue;
		}

		// 2) Glowing world projectiles & laser dots
		if ( !V_stricmp( pszClass, "CCrossbowBolt" ) )
		{
			// Pull slightly back along bolt forward axis so a bolt pinned in a brick wall
			// illuminates the wall face cleanly instead of sitting inside the brush plane.
			Vector vecFwd;
			AngleVectors( pEnt->GetAbsAngles(), &vecFwd );
			const Vector vecPos = pEnt->GetAbsOrigin() - vecFwd * 5.0f;
			const float flShimmer = 0.94f + 0.06f * sinf( flNow * 14.0f + i * 1.7f );
			AddCandidate( candidates, vecViewOrigin, i, vecPos,
				Vector( 1.0f, 0.30f, 0.03f ) * ( 0.68f * flShimmer * flScale ),
				78.0f, 2.30f, "crossbow_bolt" );
			continue;
		}

		if ( !V_stricmp( pszClass, "CPropCombineBall" ) )
		{
			const float flFlicker = 0.90f + 0.10f * sinf( flNow * 27.0f + i * 2.3f );
			AddCandidate( candidates, vecViewOrigin, i, pEnt->GetAbsOrigin(),
				Vector( 1.0f, 0.84f, 0.44f ) * ( 2.10f * flFlicker * flScale ),
				240.0f, 1.90f, "combine_ball" );
			continue;
		}

		if ( !V_stricmp( pszClass, "CRPGMissile" ) || !V_stricmp( pszClass, "CMissile" ) ||
			( pszModel && V_stristr( pszModel, "w_missile_launch" ) ) )
		{
			const float flFlicker = 0.88f + 0.12f * sinf( flNow * 33.0f + i * 3.1f );
			AddCandidate( candidates, vecViewOrigin, i, pEnt->GetAbsOrigin(),
				Vector( 1.0f, 0.48f, 0.10f ) * ( 1.90f * flFlicker * flScale ),
				220.0f, 2.00f, "rpg_missile" );
			continue;
		}

		if ( !V_stricmp( pszClass, "CLaserDot" ) )
		{
			Vector vecToEye = vecViewOrigin - pEnt->GetAbsOrigin();
			VectorNormalize( vecToEye );
			AddCandidate( candidates, vecViewOrigin, i, pEnt->GetAbsOrigin() + vecToEye * 3.0f,
				Vector( 1.0f, 0.05f, 0.01f ) * ( 0.55f * flScale ),
				34.0f, 2.40f, "laser_dot" );
			continue;
		}

		if ( !V_stricmp( pszClass, "CGrenadeFrag" ) || !V_stricmp( pszClass, "CBaseGrenade" ) ||
			!V_stricmp( pszClass, "CNPC_Satchel" ) || !V_stricmp( pszClass, "CNPC_Tripmine" ) )
		{
			const float flPulse = 0.45f + 0.55f * ( 0.5f + 0.5f * sinf( flNow * 12.0f + i * 1.3f ) );
			AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + Vector( 0, 0, 3.0f ),
				Vector( 1.0f, 0.08f, 0.03f ) * ( 0.38f * flPulse * flScale ),
				42.0f, 2.40f, "grenade" );
			continue;
		}

		if ( !V_stricmp( pszClass, "CBounceBomb" ) || ( pszModel && V_stristr( pszModel, "combine_mine" ) ) )
		{
			const float flPulse = 0.55f + 0.45f * sinf( flNow * 7.0f + i );
			AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + Vector( 0, 0, 4.0f ),
				Vector( 0.25f, 0.78f, 1.0f ) * ( 0.42f * flPulse * flScale ),
				52.0f, 2.35f, "combine_mine" );
			continue;
		}

		// 3) Dropped / NPC-held glowing weapons & classic emissive HL2 pickups/chargers
		if ( pEnt != pActiveWpn && pszModel && pszModel[0] )
		{
			if ( V_stristr( pszModel, "w_physics" ) || V_stristr( pszModel, "physcannon" ) )
			{
				const bool bSuper = V_stristr( pszModel, "super" ) != NULL;
				const Vector vecCol = bSuper ? Vector( 0.24f, 0.70f, 1.0f ) : Vector( 1.0f, 0.36f, 0.05f );
				AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + Vector( 0, 0, 5.0f ),
					vecCol * ( 0.38f * flScale ), 85.0f, 2.30f, "world_physcannon" );
				continue;
			}
			if ( V_stristr( pszModel, "w_crossbow" ) )
			{
				AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + Vector( 0, 0, 4.0f ),
					Vector( 1.0f, 0.28f, 0.03f ) * ( 0.28f * flScale ), 62.0f, 2.35f, "world_crossbow" );
				continue;
			}
			if ( V_stristr( pszModel, "items/battery" ) )
			{
				AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + Vector( 0, 0, 4.0f ),
					Vector( 0.22f, 0.74f, 1.0f ) * ( 0.22f * flScale ), 42.0f, 2.40f, "item_battery" );
				continue;
			}
			if ( V_stristr( pszModel, "healthvial" ) || V_stristr( pszModel, "healthkit" ) )
			{
				AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + Vector( 0, 0, 4.0f ),
					Vector( 0.22f, 1.0f, 0.55f ) * ( 0.22f * flScale ), 42.0f, 2.40f, "item_health" );
				continue;
			}
			if ( V_stristr( pszModel, "suit_charger" ) )
			{
				Vector vecFwd;
				AngleVectors( pEnt->GetAbsAngles(), &vecFwd );
				AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + vecFwd * 8.0f,
					Vector( 0.24f, 0.72f, 1.0f ) * ( 0.38f * flScale ), 68.0f, 2.30f, "suit_charger" );
				continue;
			}
			if ( V_stristr( pszModel, "health_charger" ) )
			{
				Vector vecFwd;
				AngleVectors( pEnt->GetAbsAngles(), &vecFwd );
				AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + vecFwd * 8.0f,
					Vector( 0.20f, 1.0f, 0.55f ) * ( 0.38f * flScale ), 68.0f, 2.30f, "health_charger" );
				continue;
			}
			if ( V_stristr( pszModel, "manhack" ) || V_stristr( pszModel, "roller" ) )
			{
				const bool bRoller = V_stristr( pszModel, "roller" ) != NULL;
				AddCandidate( candidates, vecViewOrigin, i, pEnt->WorldSpaceCenter() + Vector( 0, 0, 4.0f ),
					( bRoller ? Vector( 0.25f, 0.72f, 1.0f ) : Vector( 1.0f, 0.16f, 0.06f ) ) * ( 0.35f * flScale ),
					60.0f, 2.30f, bRoller ? "rollermine" : "manhack" );
				continue;
			}
		}
	}

	// 4) Generic attached world sprites on entities that didn't already get an explicit profile
	for ( int p = 0; p < worldSpriteParents.Count(); p++ )
	{
		const ParentSpriteAccum_t &acc = worldSpriteParents[p];
		if ( acc.flWeightSum <= 0.08f || HasExplicitCandidateForKey( candidates, acc.iParentEntIndex ) )
			continue;

		const Vector vecPos = acc.vecPosSum / acc.flWeightSum;
		Vector vecCol = acc.vecColSum / acc.flWeightSum;
		const float flMaxC = Max( vecCol.x, Max( vecCol.y, vecCol.z ) );
		if ( flMaxC > 1e-4f )
			vecCol /= flMaxC;

		const float flStrength = clamp( acc.flWeightSum * 0.38f, 0.20f, 0.85f ) * flScale;
		const float flRad = clamp( 55.0f + acc.flMaxScale * 90.0f, 55.0f, 130.0f );
		AddCandidate( candidates, vecViewOrigin, acc.iParentEntIndex, vecPos,
			vecCol * flStrength, flRad, 2.30f, "attached_sprite" );
	}

	// 5) Local player's held active weapon (first-person or third-person)
	// Calibrated to physically believable real-world light output (inverse-square falloff):
	// weapons without a real light emitter (RPG tube, AR2, Frag, SLAM) emit NO fake room light.
	if ( pActiveWpn && pLocal )
	{
		ClientClass *pWpnCC = pActiveWpn->GetClientClass();
		const char *pszWpnClass = ( pWpnCC && pWpnCC->GetName() ) ? pWpnCC->GetName() : "";
		const char *pszWpnName = pActiveWpn->GetClassname() ? pActiveWpn->GetClassname() : "";
		const char *pszVMModel = ( pLocalVM && pLocalVM->GetModel() ) ? modelinfo->GetModelName( pLocalVM->GetModel() ) : "";
		const Vector vecHeldPos = ComputeHeldWeaponLightOrigin( pLocal, vecViewOrigin );

		const bool bPhysCannon = V_stristr( pszWpnClass, "PhysCannon" ) || V_stristr( pszWpnName, "physcannon" ) || V_stristr( pszVMModel, "physcannon" );
		const bool bCrossbow = V_stristr( pszWpnClass, "Crossbow" ) || V_stristr( pszWpnName, "crossbow" ) || V_stristr( pszVMModel, "crossbow" );
		const bool bStunstick = V_stristr( pszWpnClass, "StunStick" ) || V_stristr( pszWpnName, "stunstick" ) || V_stristr( pszVMModel, "stunbaton" );
		const bool bNoIdleLight =
			V_stristr( pszWpnClass, "WeaponRPG" ) || V_stristr( pszWpnName, "weapon_rpg" ) || V_stristr( pszVMModel, "v_rpg" ) ||
			V_stristr( pszWpnClass, "WeaponAR2" ) || V_stristr( pszWpnName, "weapon_ar2" ) || V_stristr( pszVMModel, "v_irifle" ) ||
			V_stristr( pszWpnClass, "WeaponFrag" ) || V_stristr( pszWpnName, "weapon_frag" ) || V_stristr( pszVMModel, "v_grenade" ) ||
			V_stristr( pszWpnClass, "SLAM" ) || V_stristr( pszWpnName, "weapon_slam" ) || V_stristr( pszVMModel, "v_slam" );

		if ( bPhysCannon )
		{
			const bool bSuper = ( pszVMModel && V_stristr( pszVMModel, "super" ) != NULL ) || bVMSpriteHasBlue;
			// Activity 0 = idle closed, ~0.5 = open/ready, 1.0 = holding/charging
			float flTargetAct = 0.0f;
			if ( bVMSpriteHasCore )
				flTargetAct = clamp( ( flVMSpriteMaxBright - 0.55f ) / 0.45f, 0.0f, 1.0f );

			const float flBlend = clamp( flDt * 8.0f, 0.0f, 1.0f );
			s_flHeldPhysActivity = Lerp( flBlend, s_flHeldPhysActivity, flTargetAct );

			const float flHum = 0.97f + 0.03f * sinf( flNow * 11.3f ) * cosf( flNow * 6.7f );
			const Vector vecCol = bSuper
				? Vector( 0.24f, 0.70f, 1.0f )
				: Lerp( s_flHeldPhysActivity, Vector( 1.0f, 0.36f, 0.05f ), Vector( 1.0f, 0.44f, 0.09f ) );
			const float flInt = ( bSuper ? Lerp( s_flHeldPhysActivity, 0.65f, 1.35f ) : Lerp( s_flHeldPhysActivity, 0.48f, 1.15f ) ) * flHum * flScale;
			const float flRad = bSuper ? Lerp( s_flHeldPhysActivity, 145.0f, 210.0f ) : Lerp( s_flHeldPhysActivity, 120.0f, 185.0f );
			const float flFall = Lerp( s_flHeldPhysActivity, 2.30f, 2.05f );

			AddCandidate( candidates, vecViewOrigin, -1, vecHeldPos, vecCol * flInt, flRad, flFall,
				bSuper ? "held_superphyscannon" : "held_physcannon", true );
		}
		else if ( bCrossbow )
		{
			// Heated rebar (~800 C glowing iron rod): intimate warm orange glow within arm's reach
			const bool bLoaded = ( pActiveWpn->Clip1() > 0 ) || ( pLocalVM && pLocalVM->m_nSkin == 1 ) || ( nVMSprites > 0 && flVMSpriteMaxBright > 0.05f );
			const float flTargetHeat = bLoaded ? 1.0f : 0.0f;
			s_flHeldCrossbowHeat = Lerp( clamp( flDt * ( bLoaded ? 4.0f : 10.0f ), 0.0f, 1.0f ), s_flHeldCrossbowHeat, flTargetHeat );

			if ( s_flHeldCrossbowHeat > 0.02f )
			{
				const float flShimmer = 0.96f + 0.04f * sinf( flNow * 9.5f );
				AddCandidate( candidates, vecViewOrigin, -1, vecHeldPos,
					Vector( 1.0f, 0.28f, 0.03f ) * ( 0.42f * s_flHeldCrossbowHeat * flShimmer * flScale ),
					100.0f, 2.35f, "held_crossbow", true );
			}
		}
		else if ( bStunstick )
		{
			const float flCrackle = 0.85f + 0.15f * sinf( flNow * 29.0f ) * sinf( flNow * 13.7f );
			AddCandidate( candidates, vecViewOrigin, -1, vecHeldPos,
				Vector( 0.36f, 0.76f, 1.0f ) * ( 0.38f * flCrackle * flScale ),
				95.0f, 2.30f, "held_stunstick", true );
		}
		else if ( !bNoIdleLight && nVMSprites > 0 && flVMSpriteWeight > 0.10f )
		{
			// Universal fallback for any custom glowing weapon/lantern/tool with an active viewmodel sprite
			Vector vecCol = vecVMSpriteColor / flVMSpriteWeight;
			const float flMaxC = Max( vecCol.x, Max( vecCol.y, vecCol.z ) );
			if ( flMaxC > 1e-4f )
				vecCol /= flMaxC;
			const float flInt = clamp( flVMSpriteWeight * 0.42f, 0.22f, 0.85f ) * flScale;
			const float flRad = clamp( 75.0f + flVMSpriteMaxScale * 110.0f, 75.0f, 145.0f );
			AddCandidate( candidates, vecViewOrigin, -1, vecHeldPos, vecCol * flInt, flRad, 2.30f, "held_sprite_weapon", true );
		}
	}

	// Keep the top N closest/strongest lights
	candidates.Sort( CandidateSortDesc );
	const int nMax = clamp( r_deferred_weaponlights_max.GetInt(), 0, 32 );
	if ( candidates.Count() > nMax )
		candidates.SetCountNonDestructively( nMax );

	const int iFrame = gpGlobals->framecount;
	for ( int i = 0; i < candidates.Count(); i++ )
	{
		const WeaponLightCandidate_t &c = candidates[i];
		int iSlot = -1;
		for ( int j = 0; j < s_WeaponLights.Count(); j++ )
		{
			if ( s_WeaponLights[j].iKey == c.iKey )
			{
				iSlot = j;
				break;
			}
		}

		const bool bNew = ( iSlot < 0 );
		if ( bNew )
		{
			iSlot = s_WeaponLights.AddToTail();
			WeaponLightSlot_t &s = s_WeaponLights[iSlot];
			s.iKey = c.iKey;
			s.pLight = new def_light_t();
			s.vecPos = c.vecPos;
			s.vecColor = c.vecColor;
			s.flRadius = c.flRadius;
			s.flFalloff = c.flFalloff;
			s.vecLastTracedPos = c.vecPos;
			s.flLastTracedRadius = -1.0f;
			GetLightingManager()->AddLight( s.pLight );
		}

		WeaponLightSlot_t &s = s_WeaponLights[iSlot];
		s.iFrame = iFrame;
		s.vecPos = c.vecPos;
		s.vecColor = c.vecColor;
		s.flRadius = c.flRadius;
		s.flFalloff = c.flFalloff;

		def_light_t *l = s.pLight;
		l->pos = s.vecPos;
		l->ang.Init();
		l->col_diffuse = s.vecColor;
		l->col_ambient.Init();
		l->flRadius = s.flRadius;
		l->flFalloffPower = s.flFalloff;
		l->iLighttype = DEFLIGHTTYPE_POINT;
		l->iVisible_Dist = (uint16)Min( (int)( l->flRadius * 4.0f + 512.0f ), 0xFFFF );
		l->iVisible_Range = (uint16)Min( (int)( l->flRadius * 2.0f + 256.0f ), 0xFFFF );
		l->iShadow_Dist = 0;
		l->iShadow_Range = 0;
		l->iFlags &= ~( DEFLIGHT_SHADOW_ENABLED | DEFLIGHT_VOLUMETRICS_ENABLED | DEFLIGHT_COOKIE_ENABLED | DEFLIGHT_LIGHTSTYLE_ENABLED );
		l->iFlags |= DEFLIGHT_ENABLED;

		// Fast transform update when moving smoothly (< 16u); avoid 14 world traces every frame
		if ( bNew )
		{
			l->MakeDirtyAll();
			s.vecLastTracedPos = l->pos;
			s.flLastTracedRadius = l->flRadius;
		}
		else if ( l->pos.DistToSqr( s.vecLastTracedPos ) >= 256.0f || fabsf( l->flRadius - s.flLastTracedRadius ) >= 12.0f )
		{
			l->MakeDirtyXForms();
			s.vecLastTracedPos = l->pos;
			s.flLastTracedRadius = l->flRadius;
		}
		else
		{
			l->UpdatePointTransformFast();
		}

		if ( r_deferred_weaponlights_debug.GetBool() )
		{
			Msg( "[weaponlight] %s key %d pos %.0f %.0f %.0f r %.0f col %.2f %.2f %.2f\n",
				c.pszTag, c.iKey, XYZ( l->pos ), l->flRadius, XYZ( l->col_diffuse ) );
		}
	}

	for ( int j = s_WeaponLights.Count() - 1; j >= 0; j-- )
	{
		if ( s_WeaponLights[j].iFrame != iFrame )
			RemoveSlot( j );
	}
}
