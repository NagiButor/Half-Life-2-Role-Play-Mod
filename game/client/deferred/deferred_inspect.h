#pragma once

// A value snapshot, never keep a material or map texture alive across a
// level boundary. On studio props a collision hit can cover multiple skins.
struct DeferredInspection
{
	enum Target { NONE, SKY, WATER, WORLD, PROP };
	Target target;
	char name[260];
	char shader[64];
	int candidates, opaque, packed, phong, multi, normals, height, glass;
	bool pbr, pom, glassActive, baked, split, field, hasField;
	int probes, local, texels;
	bool parallax, timed;
};
bool DeferredInspectorActive();
void DeferredInspectAim( DeferredInspection &out );
void DeferredInspectLocalProbe( DeferredInspection &out );
void DeferredInspectLightmaps( DeferredInspection &out );
