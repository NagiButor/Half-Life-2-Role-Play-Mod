#ifndef DEFERRED_MAP_LIGHTING_H
#define DEFERRED_MAP_LIGHTING_H
#ifdef _WIN32
#pragma once
#endif

// Valid from LevelInitPreEntity through LevelShutdownPostEntity. The queued
// shader ConVar is not yet visible when the first light containers arrive.
bool DeferredMapUsesLightmaps();
bool DeferredMapRequestedLightmaps();
bool DeferredMapHasWater();
bool DeferredMapHasMountainPanorama();
class IClientRenderable;
float DeferredDaylightBeam( IClientRenderable *renderable );
struct dworldlight_t;
bool DeferredIsWindowEmitter( const dworldlight_t &light );

// Bitmask of the opaque draw lists that can safely dim a white backing
// panel with the sky. A mixture of fixtures and windows leaves a bit clear.
enum DeferredDaylightList_t
{
	DEFERRED_PLATE_WORLD = 1,
	DEFERRED_PLATE_BRUSH = 2
};
int DeferredDaylightPlateMask( const char *name );
float DeferredLampCoverage( const Vector &p );
float DeferredBakedFlameShare( const Vector &position );
bool DeferredBakedParticleCoverage( const Vector &p, float &fixed );
void DeferredUpdatePlumeLight( const Vector &p, Vector &light );
float DeferredWindowProbeFraction( const Vector &p );
struct deferredBakeField_t;
void DeferredUseSplitBake();
struct DeferredDaylightSource_t
{
	Vector center, normal;
	float area;
};
void DeferredBuildBakeField( const dworldlight_t *lights, int count,
	const DeferredDaylightSource_t *windows, int windowCount, bool convertedEnvironment );
struct lightData_Global_t;
void DeferredMatchMapLight( lightData_Global_t &light );
void DeferredBuildAmbientField( const Vector &mins, const Vector &maxs, const int *dims, const color32 *layers );
const deferredBakeField_t &DeferredGetBakeField();
void DeferredSampleViewLight( const Vector &eye, deferredBakeField_t &field );
void DeferredReleaseBakeField();
struct deferredLocalProbe_t;
deferredLocalProbe_t DeferredSelectLocalProbe( const Vector &eye );
class IMaterial;
bool DeferredBindFacadeVolume( IMaterial *material );
void DeferredReleaseLocalProbes();
enum DeferredProbeFormat_t
{
	DEFERRED_PROBE_LDR = 1,
	DEFERRED_PROBE_HDR = 2
};
int DeferredMapProbeFormats( int x, int y, int z );

#endif
