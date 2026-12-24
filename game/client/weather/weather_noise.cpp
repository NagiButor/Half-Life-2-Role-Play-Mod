//========= HL2RPM ============================================================//
//
// Purpose: Procedural noise textures for the volumetric clouds.
//
// _rt_hl2rpm_cloudnoise : tileable 3D noise, 64 slices of 62x62 (+1 texel wrap
//                         border) packed 8x8 into a 512x512 RGBA8 atlas.
//                         R = convex Perlin-Worley (base shape)
//                         G = mid-scale billowing Worley fbm (w4/w8)
//                         B = fine cauliflower Worley fbm (w8/w12)
//                         A = wispy Perlin turbulence (6/12) for cloud bases/strata
// _rt_hl2rpm_weathermap : tileable 2D 256x256 RGBA8
//                         R = coverage variation, G = cloud type variation,
//                         B = cirrus streaks, A = ground detail (puddles)
//
// Generated once on the CPU (a fraction of a second) through a texture
// regenerator, so they survive device resets without any files on disk.
//
//=============================================================================//

#include "cbase.h"
#include "weather/weather_render.h"

#include "materialsystem/itexture.h"
#include "materialsystem/imaterialsystem.h"
#include "vtf/vtf.h"
#include "bitmap/imageformat.h"
#include "pixelwriter.h"

#include "weather/meridian_cloud_noise.h"

#include "tier0/memdbgon.h"

namespace
{
	// ------------------------------------------------------------------
	using MeridianNoise::WorleyPeriodic;
	using MeridianNoise::PerlinPeriodic;
	using MeridianNoise::WrapI;
	using MeridianNoise::ToByte;

	// 3D cloud noise atlas
	// ------------------------------------------------------------------
	class CCloudNoiseRegen : public ITextureRegenerator
	{
	public:
		enum { SLICES = 64, INNER = 62, TILE = 64, TILES_PER_ROW = 8, SIZE = TILE * TILES_PER_ROW };

		virtual void RegenerateTextureBits( ITexture *pTexture, IVTFTexture *pVTFTexture, Rect_t *pSubRect )
		{
			if ( pVTFTexture->Width() != SIZE || pVTFTexture->Height() != SIZE )
			{
				Warning( "cloud noise: unexpected texture size %dx%d\n", pVTFTexture->Width(), pVTFTexture->Height() );
				return;
			}

			// the texture system may hand us BGRA etc., the pixel writer converts
			CPixelWriter pixelWriter;
			pixelWriter.SetPixelMemory( pVTFTexture->Format(), pVTFTexture->ImageData( 0, 0, 0 ), pVTFTexture->RowSizeInBytes( 0 ) );

			for ( int s = 0; s < SLICES; s++ )
			{
				const int tx = ( s % TILES_PER_ROW ) * TILE;
				const int ty = ( s / TILES_PER_ROW ) * TILE;
				const float fz = s / (float)SLICES;	// noise space z in [0,1)

				for ( int j = 0; j < TILE; j++ )
				{
					// texel j holds voxel j-1 (1 texel wrap border on each side)
					const float fy = WrapI( j - 1, INNER ) / (float)INNER;
					pixelWriter.Seek( tx, ty + j );
					for ( int i = 0; i < TILE; i++ )
					{
						const float fx = WrapI( i - 1, INNER ) / (float)INNER;

						const MeridianNoise::Voxel v = MeridianNoise::Cloud( fx, fy, fz );
						pixelWriter.WritePixel( v.base, v.billow, v.fine, v.turbulence );
					}
				}
			}
		}

		virtual void Release() {}
	};

	// ------------------------------------------------------------------
	// 2D weather map
	// ------------------------------------------------------------------
	class CWeatherMapRegen : public ITextureRegenerator
	{
	public:
		enum { SIZE = 256 };

		virtual void RegenerateTextureBits( ITexture *pTexture, IVTFTexture *pVTFTexture, Rect_t *pSubRect )
		{
			if ( pVTFTexture->Width() != SIZE || pVTFTexture->Height() != SIZE )
			{
				Warning( "weather map: unexpected texture size %dx%d\n", pVTFTexture->Width(), pVTFTexture->Height() );
				return;
			}

			CPixelWriter pixelWriter;
			pixelWriter.SetPixelMemory( pVTFTexture->Format(), pVTFTexture->ImageData( 0, 0, 0 ), pVTFTexture->RowSizeInBytes( 0 ) );

			for ( int y = 0; y < SIZE; y++ )
			{
				const float fy = y / (float)SIZE;
				pixelWriter.Seek( 0, y );
				for ( int x = 0; x < SIZE; x++ )
				{
					const float fx = x / (float)SIZE;

					// High-contrast cellular + Perlin cloud clusters (isolated fair cumulus domes & dramatic storm crevices!)
					float flCov = 0.0f, flAmp = 1.0f, flNorm = 0.0f;
					for ( int o = 0; o < 4; o++ )
					{
						const int p = 4 << o;
						flCov += flAmp * PerlinPeriodic( fx * p, fy * p, 0.37f, p, 0x51u + o );
						flNorm += flAmp;
						flAmp *= 0.52f;
					}
					const float flCovW = WorleyPeriodic( fx * 5, fy * 5, 0.23f, 5, 0x61u ) * 0.65f
						+ WorleyPeriodic( fx * 10, fy * 10, 0.61f, 10, 0x62u ) * 0.35f;
					const float flCovP = clamp( flCov / flNorm * 1.15f + 0.5f, 0.0f, 1.0f );
					flCov = clamp( ( flCovP * 0.58f + flCovW * 0.42f - 0.14f ) / 0.72f, 0.0f, 1.0f );

					// cloud type variation (very low frequency)
					float flType = PerlinPeriodic( fx * 2, fy * 2, 0.71f, 2, 0x77u ) * 0.5f
						+ PerlinPeriodic( fx * 4, fy * 4, 0.13f, 4, 0x78u ) * 0.25f;
					flType = clamp( flType + 0.5f, 0.0f, 1.0f );

					// cirrus fbm (the shader stretches it into streaks along the wind)
					float flCirrus = 0.0f;
					flAmp = 1.0f; flNorm = 0.0f;
					for ( int o = 0; o < 4; o++ )
					{
						const int p = 4 << o;
						flCirrus += flAmp * PerlinPeriodic( fx * p, fy * p, 0.5f, p, 0x99u + o );
						flNorm += flAmp;
						flAmp *= 0.5f;
					}
					flCirrus = clamp( flCirrus / flNorm + 0.5f, 0.0f, 1.0f );

					// ground detail for puddles (medium frequency)
					float flGround = 0.0f;
					flAmp = 1.0f; flNorm = 0.0f;
					for ( int o = 0; o < 3; o++ )
					{
						const int p = 8 << o;
						flGround += flAmp * PerlinPeriodic( fx * p, fy * p, 0.9f, p, 0xE0u + o );
						flNorm += flAmp;
						flAmp *= 0.5f;
					}
					flGround = clamp( flGround / flNorm + 0.5f, 0.0f, 1.0f );

					pixelWriter.WritePixel( ToByte( flCov ), ToByte( flType ), ToByte( flCirrus ), ToByte( flGround ) );
				}
			}
		}

		virtual void Release() {}
	};

	CCloudNoiseRegen g_CloudNoiseRegen;
	CWeatherMapRegen g_WeatherMapRegen;
	CTextureReference g_tex_CloudNoise;
	CTextureReference g_tex_WeatherMap;
}

ITexture *GetWeatherTexture_CloudNoise()
{
	if ( !g_tex_CloudNoise.IsValid() )
	{
		ITexture *pTex = materials->CreateProceduralTexture( "_rt_hl2rpm_cloudnoise", TEXTURE_GROUP_OTHER,
			CCloudNoiseRegen::SIZE, CCloudNoiseRegen::SIZE, IMAGE_FORMAT_RGBA8888,
			TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_PROCEDURAL );
		if ( pTex )
		{
			pTex->SetTextureRegenerator( &g_CloudNoiseRegen );
			pTex->Download();
			g_tex_CloudNoise.Init( pTex );
			pTex->DecrementReferenceCount();
		}
	}
	return g_tex_CloudNoise;
}

ITexture *GetWeatherTexture_WeatherMap()
{
	if ( !g_tex_WeatherMap.IsValid() )
	{
		ITexture *pTex = materials->CreateProceduralTexture( "_rt_hl2rpm_weathermap", TEXTURE_GROUP_OTHER,
			CWeatherMapRegen::SIZE, CWeatherMapRegen::SIZE, IMAGE_FORMAT_RGBA8888,
			TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_PROCEDURAL );
		if ( pTex )
		{
			pTex->SetTextureRegenerator( &g_WeatherMapRegen );
			pTex->Download();
			g_tex_WeatherMap.Init( pTex );
			pTex->DecrementReferenceCount();
		}
	}
	return g_tex_WeatherMap;
}

void ShutdownWeatherTextures()
{
	if ( g_tex_CloudNoise.IsValid() )
	{
		g_tex_CloudNoise->SetTextureRegenerator( NULL );
		g_tex_CloudNoise.Shutdown();
	}
	if ( g_tex_WeatherMap.IsValid() )
	{
		g_tex_WeatherMap->SetTextureRegenerator( NULL );
		g_tex_WeatherMap.Shutdown();
	}
}
