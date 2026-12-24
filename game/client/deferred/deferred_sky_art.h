// Reuse the installed Forward+ family manifest. No renderer state is
// shared: a family is just a set of Source file names and local hours.
#ifndef MERIDIAN_SKY_ART_H
#define MERIDIAN_SKY_ART_H
#pragma once
struct weatherData_t;
enum { ART_NIGHT, ART_DAWN, ART_DAY, ART_DUSK, ART_STORM, ART_COUNT };
struct DeferredSkyFamily
{
	const char *faceBase[ART_COUNT];
	int native;
	int current, next;
	float fraction;
};
bool DeferredReadSkyFamily( int profile, float hour, DeferredSkyFamily &out );
void DeferredSkyArt_Update( weatherData_t &weather );
void DeferredSkyArt_Shutdown();
#endif
