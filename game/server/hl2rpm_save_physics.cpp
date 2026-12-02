//========= HL2RPM ============================================================//
//
// Purpose: Implementation of standalone x64 physics & constraint save/restore.
//
//=============================================================================//
#include "cbase.h"
#include "hl2rpm_save_physics.h"
#include "physics.h"
#include "vphysics_interface.h"
#include "vphysics/constraints.h"
#include "physconstraint.h"
#include "physics_prop_ragdoll.h"
#include "vehicle_base.h"
#include "player_pickup.h"
#include "player.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define RPM_PHYS_BLOCK_MAGIC	MAKE_RPMSAVE_FOURCC( 'P', 'H', '6', '4' )
#define RPM_PHYS_BLOCK_VERSION	1u

enum RPMEntityPhysMode_t : uint8
{
	RPM_PHYSMODE_NONE		= 0,
	RPM_PHYSMODE_SHADOW		= 1,
	RPM_PHYSMODE_RIGIDLIST	= 2,
	RPM_PHYSMODE_RAGDOLL	= 3,
};

static void CaptureSinglePhysObj(
	IPhysicsObject *pObj,
	int32 subIndex,
	bool bUseLandmark,
	const Vector &vecLandmarkOrigin,
	RPMPhysicsRigidState_t &out )
{
	memset( &out, 0, sizeof( out ) );
	out.boneOrSubIndex = subIndex;
	if ( !pObj )
		return;

	matrix3x4_t mat;
	SetIdentityMatrix( mat );
	pObj->GetPositionMatrix( &mat );
	if ( bUseLandmark )
	{
		Vector pos;
		MatrixGetColumn( mat, 3, pos );
		pos -= vecLandmarkOrigin;
		MatrixSetColumn( pos, 3, mat );
	}
	memcpy( out.worldMatrix, mat.Base(), sizeof( out.worldMatrix ) );

	Vector vel = vec3_origin;
	AngularImpulse angVel = vec3_origin;
	pObj->GetVelocity( &vel, &angVel );
	out.velocity[0] = vel.x;
	out.velocity[1] = vel.y;
	out.velocity[2] = vel.z;
	out.angVelocity[0] = angVel.x;
	out.angVelocity[1] = angVel.y;
	out.angVelocity[2] = angVel.z;

	out.mass = pObj->GetMass();
	out.gameFlags = (uint32)( pObj->GetGameFlags() & ~FVPHYSICS_PLAYER_HELD );
	out.contents = pObj->GetContents();
	out.materialIndex = pObj->GetMaterialIndex();
	out.bMotionEnabled = pObj->IsMotionEnabled() ? 1u : 0u;
	out.bCollisionsEnabled = pObj->IsCollisionEnabled() ? 1u : 0u;
	out.bGravityEnabled = pObj->IsGravityEnabled() ? 1u : 0u;
	out.bDragEnabled = pObj->IsDragEnabled() ? 1u : 0u;
	out.bAsleep = pObj->IsAsleep() ? 1u : 0u;
}

static void ApplySinglePhysObj(
	IPhysicsObject *pObj,
	const RPMPhysicsRigidState_t &state,
	bool bUseLandmark,
	const Vector &vecLandmarkTarget )
{
	if ( !pObj || pObj->IsStatic() )
		return;

	matrix3x4_t mat;
	memcpy( mat.Base(), state.worldMatrix, sizeof( state.worldMatrix ) );
	if ( bUseLandmark )
	{
		Vector pos;
		MatrixGetColumn( mat, 3, pos );
		pos += vecLandmarkTarget;
		MatrixSetColumn( pos, 3, mat );
	}

	if ( state.mass > 0.0f && pObj->GetShadowController() == NULL )
		pObj->SetMass( state.mass );

	if ( state.materialIndex >= 0 )
		pObj->SetMaterialIndex( state.materialIndex );

	pObj->SetContents( state.contents );
	pObj->SetGameFlags( (unsigned short)state.gameFlags );
	pObj->EnableGravity( state.bGravityEnabled != 0 );
	pObj->EnableDrag( state.bDragEnabled != 0 );
	pObj->EnableCollisions( state.bCollisionsEnabled != 0 );

	if ( pObj->GetShadowController() != NULL )
	{
		Vector pos;
		QAngle ang;
		MatrixAngles( mat, ang, pos );
		pObj->SetPosition( pos, ang, true );
	}
	else
	{
		// Temporarily allow motion so SetPositionMatrix & SetVelocity take effect cleanly
		pObj->EnableMotion( true );
		pObj->SetPositionMatrix( mat, true );

		Vector vel = state.bAsleep ? vec3_origin : Vector( state.velocity[0], state.velocity[1], state.velocity[2] );
		AngularImpulse angVel = state.bAsleep ? vec3_origin : AngularImpulse( state.angVelocity[0], state.angVelocity[1], state.angVelocity[2] );
		pObj->SetVelocityInstantaneous( &vel, &angVel );

		pObj->EnableMotion( state.bMotionEnabled != 0 );
	}

	if ( state.bAsleep )
		pObj->Sleep();
	else
		pObj->Wake();
}

void HL2RPMSavePhysics::ForceDropPlayerCarriedObjects()
{
	CBasePlayer *pPlayer = UTIL_GetLocalPlayer();
	if ( !pPlayer )
		return;

	for ( CBaseEntity *pEnt = gEntList.FirstEnt(); pEnt != NULL; pEnt = gEntList.NextEnt( pEnt ) )
	{
		IPhysicsObject *pPhys = pEnt->VPhysicsGetObject();
		if ( pPhys && ( pPhys->GetGameFlags() & FVPHYSICS_PLAYER_HELD ) )
		{
			pPlayer->ForceDropOfCarriedPhysObjects( pEnt );
		}
	}
}

void HL2RPMSavePhysics::WritePhysicsBlock(
	CUtlBuffer &buf,
	const CUtlVector<RPMSavePhysicsTarget_t> &targets,
	bool bUseLandmark,
	const Vector &vecLandmarkOrigin )
{
	buf.PutUnsignedInt( RPM_PHYS_BLOCK_MAGIC );
	buf.PutUnsignedInt( RPM_PHYS_BLOCK_VERSION );

	CUtlVector<RPMConstraintSavedState_t> savedConstraints;

	const int countPos = buf.TellPut();
	buf.PutUnsignedInt( 0u ); // entity physics record count placeholder
	uint32 nWrittenEntities = 0;

	for ( int i = 0; i < targets.Count(); ++i )
	{
		const RPMSavePhysicsTarget_t &tgt = targets[i];
		CBaseEntity *pEnt = tgt.pEntity;
		if ( !pEnt || pEnt->IsWorld() || pEnt->IsPlayer() )
			continue;

		// 1. Check if entity is a CPhysConstraint
		if ( CPhysConstraint *pConstraintEnt = dynamic_cast<CPhysConstraint *>( pEnt ) )
		{
			RPMConstraintSavedState_t cs;
			memset( &cs, 0, sizeof( cs ) );
			cs.entityPersistId = tgt.persistId;
			cs.bIsDynamicConstraint = tgt.bIsDynamic ? 1u : 0u;

			IPhysicsConstraint *pPhysConstraint = pConstraintEnt->GetPhysConstraint();
			if ( !pPhysConstraint )
			{
				cs.bWasBroken = 1u;
				cs.bIsActive = 0u;
			}
			else
			{
				cs.bWasBroken = 0u;
				constraint_breakableparams_t bp;
				bp.Defaults();
				if ( pPhysConstraint->GetConstraintParams( &bp ) )
					cs.bIsActive = bp.isActive ? 1u : 0u;
				else
					cs.bIsActive = 1u;

				matrix3x4_t c2r, c2a;
				SetIdentityMatrix( c2r );
				SetIdentityMatrix( c2a );
				if ( pPhysConstraint->GetConstraintTransform( &c2r, &c2a ) )
				{
					cs.bHasTransforms = 1u;
					memcpy( cs.constraintToRef, c2r.Base(), sizeof( cs.constraintToRef ) );
					memcpy( cs.constraintToAttached, c2a.Base(), sizeof( cs.constraintToAttached ) );
				}

				if ( IPhysicsObject *pRef = pPhysConstraint->GetReferenceObject() )
				{
					matrix3x4_t m;
					pRef->GetPositionMatrix( &m );
					if ( bUseLandmark )
					{
						Vector p;
						MatrixGetColumn( m, 3, p );
						p -= vecLandmarkOrigin;
						MatrixSetColumn( p, 3, m );
					}
					memcpy( cs.refObjMatrixAtSave, m.Base(), sizeof( cs.refObjMatrixAtSave ) );
				}
				if ( IPhysicsObject *pAtt = pPhysConstraint->GetAttachedObject() )
				{
					matrix3x4_t m;
					pAtt->GetPositionMatrix( &m );
					if ( bUseLandmark )
					{
						Vector p;
						MatrixGetColumn( m, 3, p );
						p -= vecLandmarkOrigin;
						MatrixSetColumn( p, 3, m );
					}
					memcpy( cs.attObjMatrixAtSave, m.Base(), sizeof( cs.attObjMatrixAtSave ) );
				}
			}
			savedConstraints.AddToTail( cs );
			continue;
		}

		// 2. Check ragdoll physics
		if ( CRagdollProp *pRagdoll = dynamic_cast<CRagdollProp *>( pEnt ) )
		{
			ragdoll_t *pRag = pRagdoll->GetRagdoll();
			const int boneCount = pRag ? clamp( pRag->listCount, 0, RAGDOLL_MAX_ELEMENTS ) : 0;
			buf.PutUnsignedInt( tgt.persistId );
			buf.PutUnsignedChar( (uint8)RPM_PHYSMODE_RAGDOLL );
			buf.PutUnsignedInt( (uint32)boneCount );
			for ( int b = 0; b < boneCount; ++b )
			{
				RPMPhysicsRigidState_t rs;
				CaptureSinglePhysObj( pRag->list[b].pObject, b, bUseLandmark, vecLandmarkOrigin, rs );
				buf.Put( &rs, sizeof( rs ) );
			}
			++nWrittenEntities;
			continue;
		}

		// 3. Check standard / multi-object / shadow physics (props, vehicles, doors, NPCs, items)
		IPhysicsObject *pList[64];
		const int nObjs = pEnt->VPhysicsGetObjectList( pList, ARRAYSIZE( pList ) );
		if ( nObjs <= 0 )
		{
			if ( pEnt->GetMoveType() == MOVETYPE_VPHYSICS )
			{
				// Record explicit 0-object state in case Spawn() creates one that was later destroyed
				buf.PutUnsignedInt( tgt.persistId );
				buf.PutUnsignedChar( (uint8)RPM_PHYSMODE_NONE );
				buf.PutUnsignedInt( 0u );
				++nWrittenEntities;
			}
			continue;
		}

		const bool bIsShadowPusher = ( nObjs == 1 && pList[0] && pList[0]->GetShadowController() != NULL && pEnt->GetMoveType() != MOVETYPE_VPHYSICS );
		buf.PutUnsignedInt( tgt.persistId );
		buf.PutUnsignedChar( (uint8)( bIsShadowPusher ? RPM_PHYSMODE_SHADOW : RPM_PHYSMODE_RIGIDLIST ) );
		buf.PutUnsignedInt( (uint32)nObjs );

		for ( int k = 0; k < nObjs; ++k )
		{
			RPMPhysicsRigidState_t rs;
			CaptureSinglePhysObj( pList[k], k, bUseLandmark, vecLandmarkOrigin, rs );
			buf.Put( &rs, sizeof( rs ) );
		}
		++nWrittenEntities;
	}

	const int afterEntsPos = buf.TellPut();
	buf.SeekPut( CUtlBuffer::SEEK_HEAD, countPos );
	buf.PutUnsignedInt( nWrittenEntities );
	buf.SeekPut( CUtlBuffer::SEEK_HEAD, afterEntsPos );

	// Write constraint records at tail of physics block
	const uint32 nConstraints = (uint32)savedConstraints.Count();
	buf.PutUnsignedInt( nConstraints );
	if ( nConstraints > 0 )
	{
		buf.Put( savedConstraints.Base(), (int)( nConstraints * sizeof( RPMConstraintSavedState_t ) ) );
	}
}

bool HL2RPMSavePhysics::RestorePhysicsBlock(
	CUtlBuffer &buf,
	const CRPMEntityRemapTable &remap,
	bool bUseLandmark,
	const Vector &vecLandmarkTarget )
{
	if ( buf.GetBytesRemaining() < (int)( 3 * sizeof( uint32 ) ) )
		return false;

	const uint32 magic = buf.GetUnsignedInt();
	const uint32 version = buf.GetUnsignedInt();
	if ( magic != RPM_PHYS_BLOCK_MAGIC || version != RPM_PHYS_BLOCK_VERSION )
	{
		Warning( "[hl2rpm_save] Invalid physics block header (magic=0x%08X ver=%u)\n", magic, version );
		return false;
	}

	const uint32 nEntRecords = buf.GetUnsignedInt();
	for ( uint32 i = 0; i < nEntRecords; ++i )
	{
		if ( buf.GetBytesRemaining() < (int)( sizeof( uint32 ) + sizeof( uint8 ) + sizeof( uint32 ) ) )
			return false;

		const uint32 persistId = buf.GetUnsignedInt();
		const RPMEntityPhysMode_t mode = (RPMEntityPhysMode_t)buf.GetUnsignedChar();
		const uint32 objCount = buf.GetUnsignedInt();

		CUtlVector<RPMPhysicsRigidState_t> states;
		if ( objCount > 0 )
		{
			if ( buf.GetBytesRemaining() < (int)( objCount * sizeof( RPMPhysicsRigidState_t ) ) )
				return false;
			states.SetCount( (int)objCount );
			buf.Get( states.Base(), (int)( objCount * sizeof( RPMPhysicsRigidState_t ) ) );
		}

		CBaseEntity *pEnt = remap.ResolveEntity( persistId );
		if ( !pEnt || pEnt->IsPlayer() )
			continue;

		if ( mode == RPM_PHYSMODE_NONE )
		{
			if ( pEnt->VPhysicsGetObject() != NULL )
				pEnt->VPhysicsDestroyObject();
			continue;
		}

		if ( mode == RPM_PHYSMODE_RAGDOLL )
		{
			CRagdollProp *pRagdoll = dynamic_cast<CRagdollProp *>( pEnt );
			ragdoll_t *pRag = pRagdoll ? pRagdoll->GetRagdoll() : NULL;
			if ( pRagdoll && pRag )
			{
				if ( objCount == 0 )
				{
					if ( pRag->listCount > 0 )
						pRagdoll->DestroyRagdollPhysicsOnRestore();
				}
				else if ( pRag->listCount > 0 )
				{
					const int nApply = Min( pRag->listCount, (int)objCount );
					bool bAnyAwake = false;
					for ( int b = 0; b < nApply; ++b )
					{
						ApplySinglePhysObj( pRag->list[b].pObject, states[b], bUseLandmark, vecLandmarkTarget );
						if ( !states[b].bAsleep )
							bAnyAwake = true;
					}
					pRagdoll->SyncFromRestoredPhysics( bAnyAwake );
				}
			}
			continue;
		}

		if ( mode == RPM_PHYSMODE_SHADOW )
		{
			IPhysicsObject *pPhys = pEnt->VPhysicsGetObject();
			if ( pPhys && !pPhys->IsStatic() )
			{
				// Sync shadow pusher directly to the entity's restored AbsOrigin / AbsAngles
				pPhys->SetPosition( pEnt->GetAbsOrigin(), pEnt->GetAbsAngles(), true );
				if ( objCount > 0 )
				{
					pPhys->EnableCollisions( states[0].bCollisionsEnabled != 0 );
					if ( states[0].bAsleep )
						pPhys->Sleep();
					else
						pPhys->Wake();
				}
			}
			continue;
		}

		// RPM_PHYSMODE_RIGIDLIST (prop_physics, vehicles, dropped weapons, rpm_item, etc.)
		IPhysicsObject *pList[64];
		const int nCurObjs = pEnt->VPhysicsGetObjectList( pList, ARRAYSIZE( pList ) );
		const int nApply = Min( nCurObjs, (int)objCount );
		for ( int k = 0; k < nApply; ++k )
		{
			ApplySinglePhysObj( pList[k], states[k], bUseLandmark, vecLandmarkTarget );
		}
		if ( nApply > 0 && pList[0] )
		{
			pEnt->VPhysicsUpdate( pList[0] );
		}
	}

	// Reconcile CPhysConstraint entities (zero vphysics.dll binary stream calls)
	if ( buf.GetBytesRemaining() < (int)sizeof( uint32 ) )
		return true;

	const uint32 nConstraints = buf.GetUnsignedInt();
	for ( uint32 c = 0; c < nConstraints; ++c )
	{
		if ( buf.GetBytesRemaining() < (int)sizeof( RPMConstraintSavedState_t ) )
			return false;

		RPMConstraintSavedState_t cs;
		buf.Get( &cs, sizeof( cs ) );

		CBaseEntity *pEnt = remap.ResolveEntity( cs.entityPersistId );
		CPhysConstraint *pConstraintEnt = dynamic_cast<CPhysConstraint *>( pEnt );
		if ( !pConstraintEnt )
			continue;

		// Dynamic constraints deferred Activate() until all target rigid bodies were spawned & positioned
		if ( cs.bIsDynamicConstraint && !cs.bWasBroken && pConstraintEnt->GetPhysConstraint() == NULL )
		{
			pConstraintEnt->Activate();
		}

		if ( cs.bWasBroken )
		{
			if ( pConstraintEnt->GetPhysConstraint() != NULL )
				pConstraintEnt->Deactivate();
			continue;
		}

		// If constraint had SF_CONSTRAINT_NO_CONNECT_UNTIL_ACTIVATED and was turned on before save:
		if ( pConstraintEnt->GetPhysConstraint() == NULL )
		{
			inputdata_t dummy;
			memset( &dummy, 0, sizeof( dummy ) );
			pConstraintEnt->InputTurnOn( dummy );
		}

		if ( IPhysicsConstraint *pPhysConstraint = pConstraintEnt->GetPhysConstraint() )
		{
			if ( cs.bIsActive )
				pPhysConstraint->Activate();
			else
				pPhysConstraint->Deactivate();
		}
	}

	return true;
}
