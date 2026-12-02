//========= HL2RPM ============================================================//
//
// Purpose: Standalone 64-bit VPhysics object, ragdoll, vehicle, shadow-pusher,
//          and CPhysConstraint state serializer & post-spawn reconciler.
//
// Completely bypasses closed bin\x64\vphysics.dll's broken 32-bit pointer ID
// save/restore stream (vphysicsID = FIELD_INTEGER) by allowing entities to
// create native 64-bit IPhysicsObject / IPhysicsConstraint instances via
// Spawn()/Activate() and deterministically applying world transforms, linear
// & angular velocities, mass, material, gameflags, sleep state, and constraint
// active/broken state.
//
//=============================================================================//
#ifndef HL2RPM_SAVE_PHYSICS_H
#define HL2RPM_SAVE_PHYSICS_H
#pragma once

#include "tier1/utlbuffer.h"
#include "tier1/utlvector.h"
#include "hl2rpm_save_format.h"
#include "hl2rpm_save_adapter.h"

class CBaseEntity;

struct RPMSavePhysicsTarget_t
{
	uint32		persistId;
	CBaseEntity	*pEntity;
	bool		bIsDynamic;
};

namespace HL2RPMSavePhysics
{
	// Drop any transient +use player-carried object cleanly prior to serializing
	void ForceDropPlayerCarriedObjects();

	// Serialize physics & constraint state for a list of entities into buf
	void WritePhysicsBlock(
		CUtlBuffer &buf,
		const CUtlVector<RPMSavePhysicsTarget_t> &targets,
		bool bUseLandmark = false,
		const Vector &vecLandmarkOrigin = vec3_origin );

	// Restore physics & constraint state after entities have spawned & restored datamaps
	bool RestorePhysicsBlock(
		CUtlBuffer &buf,
		const CRPMEntityRemapTable &remap,
		bool bUseLandmark = false,
		const Vector &vecLandmarkTarget = vec3_origin );
}

#endif // HL2RPM_SAVE_PHYSICS_H
