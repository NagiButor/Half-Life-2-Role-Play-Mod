//========= HL2RPM ============================================================//
//
// Purpose: Dynamic deferred lights for glowing weapons, projectiles, and
//          emissive items (Gravity Gun, Crossbow & hot bolts, Stunstick,
//          Combine balls, RPG rockets & laser dot, grenades, chargers, and
//          any weapon/entity carrying active glowing sprites).
//
//=============================================================================//

#ifndef DEFERRED_WEAPONLIGHT_H
#define DEFERRED_WEAPONLIGHT_H
#pragma once

// Updates weapon / projectile / emissive item deferred lights (once per frame,
// before CLightingManager::PrepareLights).
void DeferredWeaponLights_Update( const Vector &vecViewOrigin );

// Removes all weapon / item deferred lights (level shutdown).
void DeferredWeaponLights_Clear();

// Returns true if this deferred light is owned by the weapon/item light system
// (skipped by Light Editor, shadow budget, bounce lights, and light-reach baking).
struct def_light_t;
bool DeferredWeaponLights_IsWeaponLight( const def_light_t *l );

#endif // DEFERRED_WEAPONLIGHT_H
