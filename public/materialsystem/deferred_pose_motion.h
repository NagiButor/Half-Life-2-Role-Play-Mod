#pragma once

// Optional interface. Client and shader DLLs built without it keep the
// ordinary object transform. Submit runs on the material draw queue.
#define DEFERRED_POSE_INTERFACE "DeferredPoseMotion001"

struct DeferredPosePacket
{
	enum { COUNT = 17 };
	float centres[COUNT][4]; // world position, support radius
	float steps[COUNT][4];   // previous minus current
	int token;
};

class IDeferredPoseMotion
{
public:
	virtual void Submit( const DeferredPosePacket &packet ) = 0;
};

IDeferredPoseMotion *GetDeferredPoseMotion();
