//========= HL2RPM ============================================================//
//
// Purpose: Unified Forward+ SM3.0 Pixel Shader Core Library (fplus_common_fxc.h)
//          Shared by FPLUS_BRUSH and FPLUS_MODEL:
//            - 4-Cascade 4096x4096 Unified CSM Atlas (s7, IGN 9-tap Vogel PCF)
//            - Wall-Aware Anti-Leak .fpgi 3D L1 SH Irradiance Volume (s9)
//            - Dual Time-of-Day Parallax-Corrected Cubemaps (s10 + s11)
//            - Up to 16 Dynamic Lights + 8 Shadowed Lamps Atlas (s8)
//            - Rain Occlusion Map Wetness & Puddle Response (s14)
//            - Dual Live-Switchable Shading via dynamic combo SHADING_MODE:
//                0 = Full Source Phong (Lambert/Half-Lambert + Blinn-Phong + Rim + PCC)
//                1 = Lightweight Forward+ PBR (Turquin Multi-Scat GGX + Karis Sphere + Skin)
//            - Source Engine Flashlight Additive Pass (s12 Cookie + s13 Depth)
//            - s15 strictly UNUSED (immune to shaderapidx9 NV_DST16 SAMPLER15 clobber)
//
//=============================================================================//
#ifndef FPLUS_COMMON_FXC_H
#define FPLUS_COMMON_FXC_H

#include "common_ps_fxc.h"
#include "common_pbr_fxc.h"

//-----------------------------------------------------------------------------
// Shared Forward+ Samplers (s7..s14; s0..s6 reserved for per-material textures; s15 UNUSED!)
//-----------------------------------------------------------------------------
sampler sCSMAtlas			: register( s7 );	// _rt_FPlusCSMAtlas (4096x4096 HW PCF)
sampler sLampAtlas			: register( s8 );	// _rt_FPlusLampAtlas (2048x2048 HW PCF)
sampler sFPGIAtlas			: register( s9 );	// _rt_FPlusGIActive (RGBA16F tiled L1 SH atlas)
samplerCUBE sCubemapA		: register( s10 );	// ToD PCC Cubemap Slot A (texCUBElod)
samplerCUBE sCubemapB		: register( s11 );	// ToD PCC Cubemap Slot B (texCUBElod)
sampler sFlashlightCookie	: register( s12 );	// Engine flashlight spotlight texture
sampler sFlashlightDepth	: register( s13 );	// Engine flashlight shadow depth (HW PCF)
sampler sRainMap			: register( s14 );	// _rt_FPlusRainMap (1024x1024 HW PCF)

//-----------------------------------------------------------------------------
// Shared Forward+ Pixel Shader Constants (c32..c177; Flashlight reuses c32..c40!)
// Leaves c0..c26 for per-material params, c27..c31 for engine, and c178..c223
// (46 registers!) completely free for FXC's automatic literal constant pool!
//-----------------------------------------------------------------------------
#if FLASHLIGHT

const float4 g_matFlashlight[4]		: register( c32 );	// c32..c35: World->Flashlight proj tex
const float4 g_vecFlashlightPos		: register( c36 );	// xyz=origin, w=farZ
const float4 g_vecFlashlightAtten	: register( c37 );	// x=const, y=linear, z=quad, w=enableShadows
const float4 g_vecFlashlightColor	: register( c38 );	// rgb=linear color, w=shadowAtten
const float4 g_vecFlashlightTweaks	: register( c39 );	// x=filterRadUV, y=shadowAtten, zw=unused
const float4 g_vecEyePosTime		: register( c40 );	// xyz=eyePos, w=curTime

#else

const float4 g_vecCSMData[20]		: register( c32 );	// c32..c51: 4 cascades x 5 regs (rows 0..2, uvRect, bias)
const float4 g_vecCSMAtlasInfo		: register( c52 );	// x=1/atlasW, y=1/atlasH, z=maxShadowDist, w=shadowStrength

const float4 g_vecSunDir			: register( c53 );	// xyz=toSun/Moon/Lightning, w=nightFactor
const float4 g_vecSunColor			: register( c54 );	// rgb=linear direct radiance, w=sunEnabled (0/1)
const float4 g_vecGIOrigin			: register( c55 );	// xyz=.fpgi grid world min, w=giEnabled (0/1)
const float4 g_vecGIInvExtent		: register( c56 );	// xyz=1/(max-min), w=giIntensity
const float4 g_vecGIDims			: register( c57 );	// x=nx, y=ny, z=nz, w=slicesPerRow
const float4 g_vecGIAtlasInfo		: register( c58 );	// x=1/atlasW, y=1/atlasH, z=atlasW, w=atlasH
const float4 g_vecPCCParams			: register( c59 );	// x=globalTodBlend, y=maxMip(5.0), z=pccEnabled, w=envmapScale
const float4 g_vecWeatherParams		: register( c60 );	// x=rain, y=wetness, z=puddles, w=time
const float4 g_vecFPlusFlags		: register( c61 );	// x=activeCascades, y=slotALightCount(0..8), z=debugCascades, w=csmValid
const float4 g_vecSkyAmbHigh		: register( c62 );	// rgb=linear sky zenith fallback, w=envmapWorldScale
const float4 g_vecSkyAmbLow			: register( c63 );	// rgb=linear ground fallback, w=exposureScale

// 16 Dynamic Lights x 4 float4s = c64..c127 (shadowed lights ordered FIRST: 0..iShadowCount-1!)
const float4 g_vecLights[64]		: register( c64 );
// 8 Shadowed Lamps: pre-baked atlas-space 4x4 matrices (c128..c159) + tile clamp rects (c160..c167)
const float4 g_matLampShadow[32]	: register( c128 );
const float4 g_vecLampAtlasClamp[8]	: register( c160 );	// xy=uvMin, zw=uvMax
const float4 g_vecLampShadowInfo	: register( c168 );	// x=iShadowCount(0..8), y=normalOffsetW, z=filterRadUV, w=shadowStrength

const float4 g_matRainMap[3]		: register( c169 );	// c169..c171: World->RainMap UVZ
const float4 g_vecRainMapParams		: register( c172 );	// x=depthBias, y=rainMapValid, z=texelSize, w=capturingCubemap
const float4 g_vecLightning			: register( c173 );	// xyz=flashDir, w=linear flash intensity
const float4 g_vecEyePosTime		: register( c174 );	// xyz=eyePos, w=curTime
const float4 g_vecFPlusFogColor		: register( c175 );	// rgb=linear fog color, w=maxOpacity
const float4 g_vecFPlusFogParams	: register( c176 );	// x=density/1000u, y=falloff/1000u, z=baseZ, w=isLinearHDRTarget
const float4 g_vecCSMStyleParams	: register( c177 );	// x=style(0=Crisp,1=Soft HL2), y=tan(SunSpreadDeg), z=minLuxelBlurW, w=maxPenumbraW

#endif

//-----------------------------------------------------------------------------
// Analytical Interleaved Gradient Noise (Jimenez 2014) - zero noise sampler needed!
//-----------------------------------------------------------------------------
float FPlus_IGN( float2 screenPos )
{
	return frac( 52.9829189f * frac( dot( screenPos, float2( 0.06711056f, 0.00583715f ) ) ) );
}

//-----------------------------------------------------------------------------
// Dynamic Light Falloff & Peak Limiter (matches DeferredLightFalloff / Peak)
//-----------------------------------------------------------------------------
float FPlus_LightFalloff( float flDist, float flRadius, float flPower )
{
	const float x = saturate( flDist / max( flRadius, 1.0f ) );
	const float x2 = x * x;
	const float x4 = x2 * x2;
	[branch]
	if ( flPower < 0.0f )
	{
		const float k = max( -flPower, 576.0f );
		const float w = 1.0f - x4;
		return ( k + 10000.0f ) / ( k + flDist * flDist ) * w * w;
	}
	return pow( max( 1.0f - x, 1e-6f ), max( flPower, 0.01f ) ) * ( 1.0f - x4 * x4 );
}

float FPlus_LightPeak( float3 vecColor, float flFalloff )
{
	const float x = dot( vecColor, float3( 0.3f, 0.59f, 0.11f ) ) * flFalloff * ( 1.0f / 16.0f );
	const float x2 = x * x;
	return rsqrt( sqrt( 1.0f + x2 * x2 ) );
}

//-----------------------------------------------------------------------------
// IGN-Rotated Concentric 9-Tap & 5-Tap Disk PCF (with Receiver-Plane Depth Bias!)
//-----------------------------------------------------------------------------
float FPlus_SampleDiskPCF9( sampler sDepth, float3 uvz, float2 uvMin, float2 uvMax, float radiusUV, float2 rotDir, float2 dzdAtlasUV, float maxPlaneDeltaZ )
{
	const float2 rotPerp = float2( -rotDir.y, rotDir.x );
	const float2 a = rotDir * radiusUV;
	const float2 b = rotPerp * radiusUV;
	const float2 c = ( rotDir + rotPerp ) * ( 0.35355339f * radiusUV );
	const float2 d = ( rotDir - rotPerp ) * ( 0.35355339f * radiusUV );

	const float dza = clamp( dot( a, dzdAtlasUV ), -maxPlaneDeltaZ, maxPlaneDeltaZ );
	const float dzb = clamp( dot( b, dzdAtlasUV ), -maxPlaneDeltaZ, maxPlaneDeltaZ );
	const float dzc = clamp( dot( c, dzdAtlasUV ), -maxPlaneDeltaZ, maxPlaneDeltaZ );
	const float dzd = clamp( dot( d, dzdAtlasUV ), -maxPlaneDeltaZ, maxPlaneDeltaZ );

	float s = tex2Dlod( sDepth, float4( clamp( uvz.xy, uvMin, uvMax ), uvz.z, 0.0f ) ).x * 1.30f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy + a, uvMin, uvMax ), saturate( uvz.z + dza ), 0.0f ) ).x * 0.85f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy - a, uvMin, uvMax ), saturate( uvz.z - dza ), 0.0f ) ).x * 0.85f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy + b, uvMin, uvMax ), saturate( uvz.z + dzb ), 0.0f ) ).x * 0.85f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy - b, uvMin, uvMax ), saturate( uvz.z - dzb ), 0.0f ) ).x * 0.85f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy + c, uvMin, uvMax ), saturate( uvz.z + dzc ), 0.0f ) ).x * 1.075f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy - c, uvMin, uvMax ), saturate( uvz.z - dzc ), 0.0f ) ).x * 1.075f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy + d, uvMin, uvMax ), saturate( uvz.z + dzd ), 0.0f ) ).x * 1.075f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy - d, uvMin, uvMax ), saturate( uvz.z - dzd ), 0.0f ) ).x * 1.075f;
	return s * ( 1.0f / 9.0f );
}

float FPlus_SampleDiskPCF5( sampler sDepth, float3 uvz, float2 uvMin, float2 uvMax, float radiusUV, float2 rotDir )
{
	const float2 a = rotDir * radiusUV;
	const float2 b = float2( -rotDir.y, rotDir.x ) * radiusUV;
	float s = tex2Dlod( sDepth, float4( clamp( uvz.xy, uvMin, uvMax ), uvz.z, 0.0f ) ).x * 1.4f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy + a, uvMin, uvMax ), uvz.z, 0.0f ) ).x * 0.9f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy - a, uvMin, uvMax ), uvz.z, 0.0f ) ).x * 0.9f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy + b, uvMin, uvMax ), uvz.z, 0.0f ) ).x * 0.9f;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy - b, uvMin, uvMax ), uvz.z, 0.0f ) ).x * 0.9f;
	return s * 0.2f;
}

#if !FLASHLIGHT
//-----------------------------------------------------------------------------
// 4-Cascade Unified CSM Atlas Sampling (s7, 4096x4096 2x2 HW PCF)
//-----------------------------------------------------------------------------
float FPlus_SampleCSM4( float3 worldPos, float3 geomNormal, float3 toLight, float2 screenPos, out int outCascadeIdx )
{
	outCascadeIdx = -1;
	if ( g_vecFPlusFlags.w < 0.5f || g_vecFPlusFlags.x < 0.5f )
		return 1.0f;

	const int iNumCascades = clamp( (int)( g_vecFPlusFlags.x + 0.5f ), 1, 4 );
	const float ign = FPlus_IGN( screenPos );
	const float borderMargin = 0.025f + ign * 0.055f; // Smooth IGN-dithered cascade border transition!

	const float NdotL = saturate( dot( geomNormal, toLight ) );
	const float sinTheta = sqrt( max( 1.0f - NdotL * NdotL, 0.0f ) );
	const float slopeFactor = sinTheta / max( NdotL, 0.15f );

	float3 bestUVZ = float3( 0.0f, 0.0f, 0.0f );
	float4 bestRect = float4( 0.0f, 0.0f, 0.5f, 0.5f );
	float3 bestR0 = float3( 1.0f, 0.0f, 0.0f );
	float3 bestR1 = float3( 0.0f, 1.0f, 0.0f );
	float3 bestR2 = float3( 0.0f, 0.0f, 1.0f );
	float bestFilterRad = g_vecCSMAtlasInfo.x * 1.5f;

	// Unrolled 4-cascade selection (zero constant-index muxing in ps_3_0!)
	// Pure sinTheta geometric normal-offset eliminates sun-facing floor lift & brush-corner leaks!
	[unroll]
	for ( int c = 0; c < 4; ++c )
	{
		if ( c < iNumCascades && outCascadeIdx < 0 )
		{
			const int cb = c * 5;
			const float4 biasP = g_vecCSMData[ cb + 4 ];
			const float4 biasedPos = float4( worldPos + geomNormal * ( biasP.z * sinTheta ), 1.0f );
			const float3 localUVZ = float3(
				dot( biasedPos, g_vecCSMData[ cb + 0 ] ),
				dot( biasedPos, g_vecCSMData[ cb + 1 ] ),
				dot( biasedPos, g_vecCSMData[ cb + 2 ] ) );
			const float m = ( c < iNumCascades - 1 ) ? borderMargin : 0.01f;
			if ( localUVZ.x > m && localUVZ.x < ( 1.0f - m ) &&
			     localUVZ.y > m && localUVZ.y < ( 1.0f - m ) &&
			     localUVZ.z > 0.0005f && localUVZ.z < 0.9995f )
			{
				outCascadeIdx = c;
				bestR0 = g_vecCSMData[ cb + 0 ].xyz;
				bestR1 = g_vecCSMData[ cb + 1 ].xyz;
				bestR2 = g_vecCSMData[ cb + 2 ].xyz;
				bestRect = g_vecCSMData[ cb + 3 ];
				const float depthBias = biasP.x + biasP.y * min( slopeFactor, 3.0f );
				bestUVZ = float3(
					localUVZ.xy * bestRect.zw + bestRect.xy,
					saturate( localUVZ.z - depthBias ) );
				bestFilterRad = max( biasP.w, g_vecCSMAtlasInfo.x * 1.25f );
			}
		}
	}

	if ( outCascadeIdx < 0 )
		return 1.0f;

	const float2 pad = g_vecCSMAtlasInfo.xy * 1.5f;
	const float2 uvMin = bestRect.xy + pad;
	const float2 uvMax = bestRect.xy + bestRect.zw - pad;

	// Exact analytical receiver-plane depth gradient dz/dAtlasUV (zero ddx/ddy quad-edge spikes!)
	const float r0Sq = max( dot( bestR0, bestR0 ), 1e-12f );
	const float r1Sq = max( dot( bestR1, bestR1 ), 1e-12f );
	const float r2Sq = max( dot( bestR2, bestR2 ), 1e-12f );
	const float n0 = dot( geomNormal, bestR0 ) / r0Sq;
	const float n1 = dot( geomNormal, bestR1 ) / r1Sq;
	const float n2 = dot( geomNormal, bestR2 ) / r2Sq;
	const float minN2 = 0.15f * rsqrt( r2Sq );
	const float invN2 = -1.0f / ( ( ( n2 >= 0.0f ) ? 1.0f : -1.0f ) * max( abs( n2 ), minN2 ) );
	const float2 dzdAtlasUV = float2( n0 * invN2 / max( bestRect.z, 1e-4f ), n1 * invN2 / max( bestRect.w, 1e-4f ) );

	const float atlasTexel = g_vecCSMAtlasInfo.x;
	const float worldToAtlasUV = sqrt( r0Sq ) * max( bestRect.z, 1e-4f );
	const float worldToDepthZ = sqrt( r2Sq );

	const float angle = ign * 6.2831853f;
	float sRot, cRot;
	sincos( angle, sRot, cRot );
	const float2 rotDir = float2( cRot, sRot );

	// Dual Sun Shadow Style: 0 = Crisp 4-CSM, 1 = Soft HL2 VRAD-style dynamic 4-CSM
	float filterRad = bestFilterRad;
	[branch]
	if ( g_vecCSMStyleParams.x >= 0.5f )
	{
		[branch]
		if ( outCascadeIdx <= 1 )
		{
			const float2 rotPerp = float2( -sRot, cRot );
			const float searchUV = clamp( 9.0f * worldToAtlasUV, 2.5f * atlasTexel, 7.5f * atlasTexel );
			float2 offA = rotDir * searchUV;
			float2 offB = rotPerp * searchUV;

			const float z1 = saturate( bestUVZ.z - 55.0f * worldToDepthZ );
			float t1 = tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy + offA, uvMin, uvMax ), z1, 0.0f ) ).x;
			t1 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy - offA, uvMin, uvMax ), z1, 0.0f ) ).x;
			t1 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy + offB, uvMin, uvMax ), z1, 0.0f ) ).x;
			t1 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy - offB, uvMin, uvMax ), z1, 0.0f ) ).x;
			const float occ1 = 1.0f - t1 * 0.25f;

			offA = ( rotDir + rotPerp ) * ( 0.70710678f * searchUV );
			offB = ( rotDir - rotPerp ) * ( 0.70710678f * searchUV );
			const float z2 = saturate( bestUVZ.z - 190.0f * worldToDepthZ );
			float t2 = tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy + offA, uvMin, uvMax ), z2, 0.0f ) ).x;
			t2 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy - offA, uvMin, uvMax ), z2, 0.0f ) ).x;
			t2 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy + offB, uvMin, uvMax ), z2, 0.0f ) ).x;
			t2 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy - offB, uvMin, uvMax ), z2, 0.0f ) ).x;
			const float occ2 = 1.0f - t2 * 0.25f;

			const float estBlockerDist = occ1 * 65.0f + occ2 * 185.0f;
			const float penumbraWorld = clamp( g_vecCSMStyleParams.z * ( 0.45f + 0.55f * NdotL ) + estBlockerDist * g_vecCSMStyleParams.y, 1.2f, g_vecCSMStyleParams.w );
			filterRad = clamp( penumbraWorld * worldToAtlasUV, 1.35f * atlasTexel, 6.5f * atlasTexel );
		}
		else
		{
			filterRad = clamp( bestFilterRad * 1.9f, 2.2f * atlasTexel, 4.0f * atlasTexel );
		}
	}

	const float maxPlaneDeltaZ = clamp( 4.0f * ( filterRad / max( worldToAtlasUV, 1e-6f ) ) * worldToDepthZ, 0.0008f, 0.006f );
	const float vis = FPlus_SampleDiskPCF9( sCSMAtlas, bestUVZ, uvMin, uvMax, filterRad, rotDir, dzdAtlasUV, maxPlaneDeltaZ );

	// Distance fade at far edge of maxShadowDist
	const float camDist = length( worldPos - g_vecEyePosTime.xyz );
	const float distFade = 1.0f - smoothstep( g_vecCSMAtlasInfo.z * 0.85f, g_vecCSMAtlasInfo.z, camDist );
	return lerp( 1.0f, vis, g_vecCSMAtlasInfo.w * distFade );
}

float3 FPlus_DebugCascadeColor( int cIdx )
{
	if ( cIdx == 0 ) return float3( 0.25f, 1.00f, 0.35f ); // C0: Green
	if ( cIdx == 1 ) return float3( 1.00f, 0.90f, 0.20f ); // C1: Yellow
	if ( cIdx == 2 ) return float3( 1.00f, 0.45f, 0.15f ); // C2: Orange
	if ( cIdx == 3 ) return float3( 0.95f, 0.20f, 0.25f ); // C3: Red
	return float3( 0.40f, 0.55f, 1.00f );                  // Out of range: Blue
}

// Energy-conserving Geomerics Nonlinear L1 SH evaluation (vectorized RGB SIMD, strictly non-negative, zero ringing!)
float3 FPlus_EvalSHL1_GeomericsRGB( float4 shR, float4 shG, float4 shB, float3 N )
{
	const float3 L0 = max( float3( shR.x, shG.x, shB.x ), 0.0f );
	const float3 R1 = float3( length( shR.yzw ), length( shG.yzw ), length( shB.yzw ) );
	const float3 invR1 = 1.0f / max( R1, 1e-5f );
	const float3 r = clamp( R1 / max( 2.0f * L0, 1e-5f ), 0.0f, 0.90f ) * 0.88f;
	const float3 dotDirN = float3( dot( shR.yzw, N ), dot( shG.yzw, N ), dot( shB.yzw, N ) ) * invR1;
	const float3 q = saturate( 0.5f * ( 1.0f + ( ( R1 > 1e-5f ) ? dotDirN : N.zzz ) ) );
	const float3 p = 1.0f + 2.0f * r;
	const float3 a = ( 1.0f - r ) / ( 1.0f + r );
	const float3 res = L0 * ( a + ( 1.0f - a ) * ( p + 1.0f ) * pow( max( q, 1e-4f ), p ) );
	return ( L0 > 1e-5f ) ? res : 0.0f;
}

//-----------------------------------------------------------------------------
// Wall-Aware Anti-Leak .fpgi 3D L1 SH Irradiance Volume Sampling (s9)
// Packing: 2x2 texels/probe in RGBA16F tiled slice atlas:
//   (px+0, py+0) = pre-convolved L1 SH_R (dc, x, y, z)
//   (px+1, py+0) = pre-convolved L1 SH_G (dc, x, y, z)
//   (px+0, py+1) = pre-convolved L1 SH_B (dc, x, y, z)
//   (px+1, py+1) = float4( DominantOpenDir.xyz, bValid ? flSkyVis : -1.0 )
//-----------------------------------------------------------------------------
float3 FPlus_SampleFPGI( float3 worldPos, float3 worldNormal, out float outSkyVis )
{
	outSkyVis = 1.0f;

	[branch]
	if ( g_vecGIOrigin.w < 0.5f )
		return lerp( g_vecSkyAmbLow.rgb, g_vecSkyAmbHigh.rgb, worldNormal.z * 0.5f + 0.5f );

	const float3 dims = max( g_vecGIDims.xyz, float3( 1.0f, 1.0f, 1.0f ) );
	const float3 dimsM1 = max( dims - 1.0f, float3( 1.0f, 1.0f, 1.0f ) );
	const float3 uvwRaw = ( worldPos - g_vecGIOrigin.xyz ) * g_vecGIInvExtent.xyz;

	// If far outside the baked playable grid, smoothly fall back to sky hemisphere
	const float3 outDist = max( max( -uvwRaw, uvwRaw - 1.0f ), 0.0f );
	const float outsideBlend = saturate( max( outDist.x, max( outDist.y, outDist.z ) ) * 4.0f );

	const float3 gridCoord = saturate( uvwRaw ) * dimsM1;
	const float3 baseF = floor( gridCoord );
	const float3 fracC = gridCoord - baseF;
	const float3 cellWorldStep = 1.0f / max( g_vecGIInvExtent.xyz * dimsM1, float3( 1e-5f, 1e-5f, 1e-5f ) );
	const float slicesPerRow = max( g_vecGIDims.w, 1.0f );

	float4 shR = 0.0f;
	float4 shG = 0.0f;
	float4 shB = 0.0f;
	float skyVisAcc = 0.0f;
	float wSum = 0.0f;

	// Compact [loop] over all 8 trilinear grid corners (minimal live temp registers!)
	[loop]
	for ( int corner = 0; corner < 8; ++corner )
	{
		const float fc = (float)corner;
		const float dz = floor( fc * 0.25f );
		const float rem = fc - dz * 4.0f;
		const float dy = floor( rem * 0.5f );
		const float3 d3 = float3( rem - dy * 2.0f, dy, dz );

		const float3 cell = min( baseF + d3, dimsM1 );
		const float3 tw3 = lerp( 1.0f - fracC, fracC, d3 );
		const float trilinW = tw3.x * tw3.y * tw3.z;

		// Tiled Z-slice atlas addressing
		const float sliceRow = floor( cell.z / slicesPerRow );
		const float sliceCol = cell.z - sliceRow * slicesPerRow;
		const float2 uv00 = float2(
			( sliceCol * dims.x + cell.x ) * 2.0f + 0.5f,
			( sliceRow * dims.y + cell.y ) * 2.0f + 0.5f ) * g_vecGIAtlasInfo.xy;

		const float4 meta = tex2Dlod( sFPGIAtlas, float4( uv00 + g_vecGIAtlasInfo.xy, 0.0f, 0.0f ) );
		if ( meta.w >= 0.0f )
		{
			const float3 toProbe = ( g_vecGIOrigin.xyz + cell * cellWorldStep ) - worldPos;
			const float dist2 = dot( toProbe, toProbe );
			const float3 dirToProbe = ( dist2 > 1e-3f ) ? ( toProbe * rsqrt( dist2 ) ) : worldNormal;

			// Wall-aware anti-leak weight: strongly prefers probes in the surface's front hemisphere
			const float nAlign = saturate( dot( worldNormal, dirToProbe ) * 0.5f + 0.5f );
			const float openLen2 = dot( meta.xyz, meta.xyz );
			const float openAlign = ( openLen2 > 0.01f )
				? saturate( dot( -dirToProbe, meta.xyz * rsqrt( openLen2 ) ) * 0.5f + 0.5f )
				: 1.0f;
			const float w = trilinW * ( 0.04f + 0.96f * nAlign * nAlign ) * ( 0.30f + 0.70f * openAlign );

			float4 tap = tex2Dlod( sFPGIAtlas, float4( uv00, 0.0f, 0.0f ) );
			shR += ( ( tap >= -16.0f ) ? min( tap, 16.0f ) : 0.0f ) * w;
			tap = tex2Dlod( sFPGIAtlas, float4( uv00 + float2( g_vecGIAtlasInfo.x, 0.0f ), 0.0f, 0.0f ) );
			shG += ( ( tap >= -16.0f ) ? min( tap, 16.0f ) : 0.0f ) * w;
			tap = tex2Dlod( sFPGIAtlas, float4( uv00 + float2( 0.0f, g_vecGIAtlasInfo.y ), 0.0f, 0.0f ) );
			shB += ( ( tap >= -16.0f ) ? min( tap, 16.0f ) : 0.0f ) * w;
			skyVisAcc += saturate( meta.w ) * w;
			wSum += w;
		}
	}

	const float3 hemiFallback = lerp( g_vecSkyAmbLow.rgb, g_vecSkyAmbHigh.rgb, worldNormal.z * 0.5f + 0.5f );
	if ( wSum > 1e-4f )
	{
		const float invW = 1.0f / wSum;
		shR *= invW;
		shG *= invW;
		shB *= invW;
		outSkyVis = saturate( skyVisAcc * invW );

		const float3 rawGI = FPlus_EvalSHL1_GeomericsRGB( shR, shG, shB, worldNormal ) * g_vecGIInvExtent.w;
		const float3 giColor = ( rawGI >= 0.0f ) ? min( rawGI, 16.0f ) : 0.0f;
		return lerp( giColor, hemiFallback, outsideBlend );
	}

	return hemiFallback;
}

//-----------------------------------------------------------------------------
// Rain Occlusion Map Wetness & Puddle Surface Modifier (s14)
//-----------------------------------------------------------------------------
float FPlus_SampleRainExposure( float3 worldPos, float3 worldNormal )
{
	if ( g_vecRainMapParams.y < 0.5f || g_vecWeatherParams.y <= 0.005f )
		return 0.0f;

	const float4 wp4 = float4( worldPos + worldNormal * 4.0f, 1.0f );
	const float3 ruvz = float3( dot( g_matRainMap[0], wp4 ), dot( g_matRainMap[1], wp4 ), dot( g_matRainMap[2], wp4 ) );
	if ( ruvz.x <= 0.002f || ruvz.x >= 0.998f || ruvz.y <= 0.002f || ruvz.y >= 0.998f || ruvz.z <= 0.0f || ruvz.z >= 1.0f )
		return saturate( worldNormal.z * 0.5f + 0.5f ) * 0.5f;

	return tex2Dlod( sRainMap, float4( ruvz.xy, ruvz.z - g_vecRainMapParams.x, 0.0f ) ).x;
}

//-----------------------------------------------------------------------------
// Dual Time-of-Day Parallax-Corrected Cubemap Sampling (s10 + s11)
//-----------------------------------------------------------------------------
float3 FPlus_SampleToDPCC( float3 worldPos, float3 N, float3 V, float mipLevel,
                           bool bParallax, float3 cubemapOrigin, float4 obb1, float4 obb2, float4 obb3,
                           float todBlendOverride )
{
	float3 R = reflect( -V, N );

	[branch]
	if ( bParallax && g_vecPCCParams.z > 0.5f )
	{
		// Sebastien Lagarde OBB Parallax-Corrected Cubemap ray intersection (sign-preserving safe denom)
		const float4 wp4 = float4( worldPos, 1.0f );
		const float3 posLS = float3( dot( wp4, obb1 ), dot( wp4, obb2 ), dot( wp4, obb3 ) );
		const float3 rayLS = float3( dot( R, obb1.xyz ), dot( R, obb2.xyz ), dot( R, obb3.xyz ) );
		const float3 raySgn = ( rayLS >= 0.0f ) ? float3( 1.0f, 1.0f, 1.0f ) : float3( -1.0f, -1.0f, -1.0f );
		const float3 safeRayLS = raySgn * max( abs( rayLS ), 1e-4f );
		const float3 t1 = ( float3( 1.0f, 1.0f, 1.0f ) - posLS ) / safeRayLS;
		const float3 t2 = ( -posLS ) / safeRayLS;
		const float3 tFar = max( t1, t2 );
		const float dist = clamp( min( tFar.x, min( tFar.y, tFar.z ) ), 0.0f, 4096.0f );
		const float3 corrR = ( worldPos + R * dist ) - cubemapOrigin;
		if ( dot( corrR, corrR ) > 1e-4f )
			R = corrR;
	}

	const float effMip = clamp( mipLevel, 0.0f, max( g_vecPCCParams.y, 0.0f ) );
	const float blend = ( todBlendOverride >= 0.0f ) ? saturate( todBlendOverride ) : saturate( g_vecPCCParams.x );
	float3 cA = texCUBElod( sCubemapA, float4( R, effMip ) ).rgb;
	cA = ( cA >= 0.0f ) ? min( cA, 8.0f ) : 0.0f;
	float3 cB = cA;
	if ( blend > 0.001f )
	{
		cB = texCUBElod( sCubemapB, float4( R, effMip ) ).rgb;
		cB = ( cB >= 0.0f ) ? min( cB, 8.0f ) : 0.0f;
	}
	return lerp( cA, cB, blend );
}
#endif // !FLASHLIGHT

//-----------------------------------------------------------------------------
// Compact Surface Descriptor (keeps live ps_3_0 temp registers ultra-lean!)
// Envmap/PCC/Rim constants stay in c-registers & are evaluated AFTER light loops.
//-----------------------------------------------------------------------------
struct FPlusSurface_t
{
	float3 worldPos;
	float3 N;
	float3 V;
	float2 screenPos;
	float3 albedo;

	// PBR properties (SHADING_MODE == 1)
	float roughness;
	float metalness;
	float dielectricF0;
	float ao;
	int shadingModel;
	float transmission;

	// Full Source Phong properties (SHADING_MODE == 0)
	float phongExp;
	float phongBoost;
	float phongMask;
	float3 fresnelRanges;
	float phongAlbedoTint;
	float halfLambert;

	// Output back to caller for post-loop envmap/rim/wetness
	float wetnessMask;
	float wetEnvBoost;
};

// Source Engine 3-point Fresnel helper for Phong ($phongfresnelranges)
float FPlus_SourceFresnel( float NdotV, float3 ranges )
{
	const float f = 1.0f - saturate( NdotV );
	const float f2 = f * f;
	const float f5 = f2 * f2 * f;
	return ( f < 0.5f )
		? lerp( ranges.x, ranges.y, f * 2.0f )
		: lerp( ranges.y, ranges.z, saturate( ( f - 0.5f ) * 2.0f ) );
}

//-----------------------------------------------------------------------------
// Dual Direct Light BRDF (SHADING_MODE 0 = Full Source Phong, 1 = Lightweight PBR)
//-----------------------------------------------------------------------------
float3 FPlus_ShadeDirect( FPlusSurface_t s, float3 L, float3 lightCol, float lightDist, float sourceRadius,
                          bool bPointSpot, float2 dfg, float skinCurv )
{
	const float rawNdotL = dot( s.N, L );
	const float NdotL = saturate( rawNdotL );

#if SHADING_MODE == 1
	// Lightweight Forward+ PBR (Turquin Multi-Scattering GGX + Karis Sphere Area Light + Skin)
	float3 direct = 0.0f;
#ifdef FPLUS_ENABLE_SKIN
	if ( !bPointSpot && s.shadingModel == SHADINGMODEL_SKIN )
	{
		const float3 skinDiff = EvaluateSkinDiffuse( rawNdotL, skinCurv ) * s.albedo;
		const float3 skinSpec = ( NdotL > 0.0f )
			? EvaluateSkinDualLobeSpec( s.roughness, s.N, s.V, L, NdotL, lightDist, 0.0f )
			: 0.0f;
		direct = ( skinDiff + skinSpec ) * lightCol;
	}
	else
#endif
	{
		if ( NdotL > 0.0f )
		{
			direct = bPointSpot
				? EvaluatePBRPointSpot( s.albedo, s.roughness, s.metalness, s.dielectricF0, s.N, s.V, L, lightCol, NdotL, lightDist, sourceRadius, dfg )
				: EvaluatePBRDirect( s.albedo, s.roughness, s.metalness, s.dielectricF0, s.N, s.V, L, lightCol, NdotL, dfg );
		}
		if ( s.transmission > 0.01f )
		{
			const float backWrap = saturate( -rawNdotL ) * 0.45f + saturate( dot( -L, s.V ) ) * 0.25f;
			direct += s.albedo * lightCol * ( s.transmission * backWrap );
		}
	}
	return direct;
#else
	// Full Source Phong (Authentic Lambert / Half-Lambert / LightWarp + Blinn-Phong + Fresnel + Albedo Tint)
	const float hl = rawNdotL * 0.5f + 0.5f;
#ifdef FPLUS_USE_LIGHTWARP
	const float3 diffTerm = tex2Dlod( sLightWarp, float4( saturate( hl ), 0.5f, 0.0f, 0.0f ) ).rgb * 2.0f;
	float3 diffuse = s.albedo * diffTerm;
#else
	const float diffTerm = ( s.halfLambert > 0.5f ) ? ( hl * hl ) : NdotL;
	float3 diffuse = s.albedo * diffTerm;
#endif

	float3 spec = 0.0f;
	if ( s.phongBoost > 0.001f && s.phongMask > 0.001f && NdotL > 0.0f )
	{
		const float3 Hraw = s.V + L;
		const float3 H = Hraw * rsqrt( max( dot( Hraw, Hraw ), 1e-8f ) );
		const float NdotH = saturate( dot( s.N, H ) );
		const float NdotV = saturate( dot( s.N, s.V ) );
		const float fresnel = FPlus_SourceFresnel( NdotV, s.fresnelRanges );
		const float expVal = max( s.phongExp, 1.0f );
		const float specPow = pow( max( NdotH, 1e-5f ), expVal );
		const float3 specTint = lerp( float3( 1.0f, 1.0f, 1.0f ), s.albedo, saturate( s.phongAlbedoTint ) );
		spec = specTint * ( specPow * fresnel * s.phongBoost * s.phongMask * NdotL );
	}
	return ( diffuse + spec ) * lightCol;
#endif
}

// Hoisted fast per-light evaluator for the unrolled 16-light loop (keeps ps_3_0 under 4096 slots!)
float3 FPlus_ShadeDynamicLightFast(
	FPlusSurface_t s, float3 L, float3 lightCol, float lightDist, float sourceRadius,
	float NdotV, float3 F0, float a, float3 energyComp, float F90, float skinWrapScale, float phongFresnel, float3 phongSpecTint )
{
	const float rawNdotL = dot( s.N, L );
	const float NdotL = saturate( rawNdotL );
#if SHADING_MODE == 1
	if ( NdotL <= 0.0f )
	{
#ifdef FPLUS_ENABLE_SKIN
		const float3 wrap = saturate( rawNdotL * float3( 0.819672f, 0.917431f, 0.970874f ) + float3( 0.180328f, 0.082569f, 0.029126f ) );
		return s.albedo * wrap * lightCol * skinWrapScale;
#else
		return 0.0f;
#endif
	}
	const float3 Hraw = s.V + L;
	const float3 H = Hraw * rsqrt( max( dot( Hraw, Hraw ), 1e-8f ) );
	const float NdotH = saturate( dot( s.N, H ) );
	const float VdotH = saturate( dot( s.V, H ) );
	const float aPrime = saturate( a + ( 0.5f * sourceRadius ) / max( lightDist, sourceRadius ) );
	const float aP2 = aPrime * aPrime;
	const float denom = NdotH * NdotH * ( aP2 - 1.0f ) + 1.0f;
	const float D = aP2 / max( denom * denom, 1e-6f );
	const float omAP = 1.0f - aPrime;
	const float visV = NdotL * ( NdotV * omAP + aPrime );
	const float visL = NdotV * ( NdotL * omAP + aPrime );
	const float Vis = 0.5f / max( visV + visL, 1e-4f );
	const float om = 1.0f - VdotH;
	const float om2 = om * om;
	const float3 F = F0 + ( F90 - F0 ) * ( om2 * om2 * om );
	const float3 spec = min( D * Vis, 96.0f ) * F * energyComp;
	const float3 kD = ( 1.0f - F ) * ( 1.0f - s.metalness );
	return ( kD * s.albedo + spec ) * lightCol * NdotL;
#else
	const float hl = rawNdotL * 0.5f + 0.5f;
	const float diffTerm = ( s.halfLambert > 0.5f ) ? ( hl * hl ) : NdotL;
	float3 spec = 0.0f;
	if ( s.phongBoost > 0.001f && s.phongMask > 0.001f && NdotL > 0.0f )
	{
		const float3 Hraw = s.V + L;
		const float3 H = Hraw * rsqrt( max( dot( Hraw, Hraw ), 1e-8f ) );
		const float NdotH = saturate( dot( s.N, H ) );
		const float specPow = pow( max( NdotH, 1e-5f ), max( s.phongExp, 1.0f ) );
		spec = phongSpecTint * ( specPow * phongFresnel * s.phongBoost * s.phongMask * NdotL );
	}
	return ( s.albedo * diffTerm + spec ) * lightCol;
#endif
}

#if !FLASHLIGHT
//-----------------------------------------------------------------------------
// Full Forward+ Base Pass Direct + Indirect GI Lighting Evaluator
// (Returns indirectIrrad & csmCascadeIdx for separate post-loop PCC/Rim pass
//  so PCC OBB matrices never occupy r0..r31 temp registers during light loops!)
//-----------------------------------------------------------------------------
float3 FPlus_EvaluateBaseLighting( inout FPlusSurface_t s, float3 geomN, out float3 outIndirectIrrad, out int outCascadeIdx )
{
	// 1. Weather wetness / patchy puddles via Rain Occlusion Map (s14)
	s.wetEnvBoost = 0.0f;
	if ( g_vecWeatherParams.y > 0.005f && s.wetnessMask > 0.01f )
	{
		const float rainExp = FPlus_SampleRainExposure( s.worldPos, geomN ) * s.wetnessMask;
		const float wet = saturate( g_vecWeatherParams.y * rainExp * saturate( geomN.z * 0.65f + 0.35f ) );
		// Patchy world-space puddles ONLY on nearly flat ground (geomN.z > 0.86) — never turns sloped boulders/roads into solid white mirrors!
		const float puddleNoise = saturate( sin( s.worldPos.x * 0.017f + cos( s.worldPos.y * 0.021f ) * 1.4f ) * 0.5f + 0.5f );
		const float puddle = saturate( g_vecWeatherParams.z * rainExp * smoothstep( 0.86f, 0.97f, geomN.z ) * smoothstep( 0.38f, 0.72f, puddleNoise ) );
		const float darken = lerp( 1.0f, 0.58f, wet * ( 1.0f - s.metalness ) );
		s.albedo *= darken;
#if SHADING_MODE == 1
		const float dampRough = lerp( s.roughness, clamp( s.roughness * 0.52f, 0.28f, 0.62f ), wet * 0.75f );
		s.roughness = lerp( dampRough, min( dampRough, 0.15f ), puddle );
		const float3 wetN = lerp( s.N, geomN, puddle * 0.65f );
		s.N = wetN * rsqrt( max( dot( wetN, wetN ), 1e-8f ) );
#else
		s.phongExp = lerp( s.phongExp, max( s.phongExp, 42.0f ), max( wet * 0.65f, puddle * 0.90f ) );
		s.phongBoost = max( s.phongBoost, max( wet * 0.32f, puddle * 0.65f ) );
		s.phongMask = max( s.phongMask, max( wet * 0.45f, puddle * 0.80f ) );
		s.wetEnvBoost = max( wet * 0.16f, puddle * 0.42f );
#endif
	}

	const float NdotV = max( dot( s.N, s.V ), 1e-3f );
#if SHADING_MODE == 1
	s.roughness = ApplyGeometricSpecularAA( s.N, s.roughness );
	const float2 dfg = EnvBRDFApprox( NdotV, s.roughness );
#ifdef FPLUS_ENABLE_SKIN
	const float skinCurv = ( s.shadingModel == SHADINGMODEL_SKIN ) ? EstimateSkinCurvature( s.N, s.worldPos ) : 0.0f;
#else
	const float skinCurv = 0.0f;
#endif
#else
	const float2 dfg = float2( 0.0f, 0.0f );
	const float skinCurv = 0.0f;
#endif

	// 2. Wall-Aware Anti-Leak .fpgi 3D L1 SH Indirect Irradiance (s9)
	float skyVis = 1.0f;
	float3 indirectIrrad = FPlus_SampleFPGI( s.worldPos, s.N, skyVis );

	if ( g_vecLightning.w > 0.001f )
	{
		const float lDot = saturate( dot( s.N, g_vecLightning.xyz ) * 0.5f + 0.5f );
		indirectIrrad += float3( 0.78f, 0.88f, 1.05f ) * ( g_vecLightning.w * skyVis * ( 0.25f + 0.75f * lDot ) );
	}
	outIndirectIrrad = indirectIrrad;

	float3 totalLight = 0.0f;

#if SHADING_MODE == 1
	const float3 F0 = lerp( s.dielectricF0.xxx, s.albedo, s.metalness );
	const float roughDamp = lerp( 1.0f, 1.0f - s.roughness * 0.65f, 1.0f - s.metalness );
	const float F90 = saturate( dot( F0, float3( 16.666f, 16.666f, 16.666f ) ) ) * roughDamp;
	const float3 kS_ibl = F0 * dfg.x + F90 * dfg.y;
	// 1.15x diffuse GI balance + gentle weathered-metal ambient fill keeps dark PBR walls matching Phong/Deferred!
	const float3 kD_ibl = max( 1.0f - kS_ibl, 0.0f ) * ( 1.0f - s.metalness * 0.85f );
	totalLight += kD_ibl * s.albedo * indirectIrrad * ( MultiBounceAO( s.ao, s.albedo ) * 1.15f );
#else
	totalLight += s.albedo * indirectIrrad * s.ao;
#endif

	// 3. Direct Sun / Moon + 4-Cascade Unified CSM (s7)
	outCascadeIdx = -1;
	[branch]
	if ( g_vecSunColor.w > 0.5f )
	{
		const float3 toSun = g_vecSunDir.xyz;
		// Geometric horizon mask stops normal-mapped back-facing wall bevels from leaking sunlit seams!
		const float geomHorizon = smoothstep( -0.02f, 0.04f, dot( geomN, toSun ) );
		const float csmVis = FPlus_SampleCSM4( s.worldPos, geomN, toSun, s.screenPos, outCascadeIdx ) * geomHorizon;
		if ( csmVis > 0.001f )
		{
			totalLight += FPlus_ShadeDirect( s, toSun, g_vecSunColor.rgb * csmVis, 10000.0f, 0.0f, false, dfg, skinCurv );
		}
	}

	// 4. Forward+ Dynamic Point & Spot Lights (up to 16 lights in c64..c127, up to 8 shadowed in c128..c167)
	// [unroll] eliminates ps_3_0 constant-array cmp-mux temp-register explosion completely!
	// [branch] skips inactive and out-of-radius lights at full GPU hardware speed!
	const int iLightCount = clamp( (int)( g_vecFPlusFlags.y + 0.5f ), 0, 16 );
	const int iShadowCount = clamp( (int)( g_vecLampShadowInfo.x + 0.5f ), 0, 8 );

	[branch]
	if ( iLightCount > 0 )
	{
		// Hoist per-pixel BRDF invariants outside the 16-light unrolled loop!
#if SHADING_MODE == 1
		const float effDielF0 = ( s.shadingModel == SHADINGMODEL_SKIN ) ? 0.028f : s.dielectricF0;
		const float3 dynF0 = lerp( effDielF0.xxx, s.albedo, s.metalness );
		const float dynA = max( s.roughness * s.roughness, 0.0025f );
		const float dynEss = max( dfg.x + dfg.y, 1e-3f );
		const float3 dynEnergyComp = 1.0f + dynF0 * ( ( 1.0f - dynEss ) / dynEss );
		const float dynF90 = saturate( dot( dynF0, float3( 16.666f, 16.666f, 16.666f ) ) );
		const float dynSkinWrapScale = ( s.shadingModel == SHADINGMODEL_SKIN ) ? 0.55f : 0.0f;
		const float dynPhongFresnel = 0.0f;
		const float3 dynPhongTint = 0.0f;
#else
		const float3 dynF0 = 0.0f;
		const float dynA = 0.5f;
		const float3 dynEnergyComp = 1.0f;
		const float dynF90 = 1.0f;
		const float dynSkinWrapScale = 0.0f;
		const float dynPhongFresnel = FPlus_SourceFresnel( NdotV, s.fresnelRanges );
		const float3 dynPhongTint = lerp( float3( 1.0f, 1.0f, 1.0f ), s.albedo, saturate( s.phongAlbedoTint ) );
#endif
		const float ign = FPlus_IGN( s.screenPos );
		float sRot, cRot;
		sincos( ign * 6.2831853f, sRot, cRot );
		const float2 lampRot = float2( cRot, sRot );

		[unroll]
		for ( int i = 0; i < 16; ++i )
		{
			[branch]
			if ( i < iLightCount )
			{
				const int b = i * 4;
				const float4 posRad = g_vecLights[ b + 0 ];
				const float3 toLightRaw = posRad.xyz - s.worldPos;
				const float dist2 = dot( toLightRaw, toLightRaw );
				const float rad = max( posRad.w, 1.0f );

				[branch]
				if ( dist2 < rad * rad && dist2 > 1e-4f )
				{
					const float invDist = rsqrt( dist2 );
					const float dist = dist2 * invDist;
					const float3 L = toLightRaw * invDist;

					const float4 diffPow = g_vecLights[ b + 1 ];
					const float4 ambAux  = g_vecLights[ b + 2 ];
					const float4 spotDir = g_vecLights[ b + 3 ];

					float coneMask = 1.0f;
					if ( spotDir.w > -1.5f )
					{
						const float spotDot = dot( spotDir.xyz, L );
						coneMask = smoothstep( ambAux.w, max( spotDir.w, ambAux.w + 0.005f ), spotDot );
					}

					if ( coneMask > 0.001f )
					{
						float falloff = FPlus_LightFalloff( dist, rad, diffPow.w );
						falloff *= FPlus_LightPeak( diffPow.rgb, falloff ) * coneMask;

						float shadowVis = 1.0f;
						if ( i < 8 )
						{
							[branch]
							if ( i < iShadowCount )
							{
								const float4 wp = float4( s.worldPos + s.N * g_vecLampShadowInfo.y, 1.0f );
								const int m = i * 4;
								const float4 proj = float4(
									dot( wp, g_matLampShadow[ m + 0 ] ),
									dot( wp, g_matLampShadow[ m + 1 ] ),
									dot( wp, g_matLampShadow[ m + 2 ] ),
									dot( wp, g_matLampShadow[ m + 3 ] ) );
								const float4 uvClamp = g_vecLampAtlasClamp[ i ];
								if ( proj.w > 1e-4f )
								{
									const float3 uvzL = proj.xyz / proj.w;
									if ( uvzL.x > uvClamp.x && uvzL.x < uvClamp.z && uvzL.y > uvClamp.y && uvzL.y < uvClamp.w && uvzL.z > 0.0f && uvzL.z < 1.0f )
									{
										// Top 4 closest lamps use 5-tap IGN rotated PCF; lamps 4..7 use hardware 2x2 bilinear PCF!
										const float pcf = ( i < 4 )
											? FPlus_SampleDiskPCF5( sLampAtlas, uvzL, uvClamp.xy, uvClamp.zw, g_vecLampShadowInfo.z, lampRot )
											: tex2Dlod( sLampAtlas, float4( clamp( uvzL.xy, uvClamp.xy, uvClamp.zw ), uvzL.z, 0.0f ) ).x;
										shadowVis = lerp( 1.0f, pcf, g_vecLampShadowInfo.w );
									}
									else
									{
										shadowVis = 0.0f;
									}
								}
								else
								{
									shadowVis = 0.0f;
								}
							}
						}

						if ( shadowVis > 0.001f )
						{
							const float3 lCol = diffPow.rgb * ( falloff * shadowVis );
							totalLight += FPlus_ShadeDynamicLightFast( s, L, lCol, dist, clamp( rad * 0.025f, 3.0f, 12.0f ),
								NdotV, dynF0, dynA, dynEnergyComp, dynF90, dynSkinWrapScale, dynPhongFresnel, dynPhongTint );
						}
						totalLight += s.albedo * ambAux.rgb * ( falloff * 0.25f );
					}
				}
			}
		}
	}

	return ( totalLight >= 0.0f ) ? min( totalLight, 64.0f ) : 0.0f;
}

//-----------------------------------------------------------------------------
// Post-Loop Dual ToD PCC Envmap + Rim + Cascade Debug Helper (zero temp pressure!)
//-----------------------------------------------------------------------------
float3 FPlus_EvaluateEnvAndDebug(
	FPlusSurface_t s, float3 geomN, float3 litColor, float3 indirectIrrad, int csmCascadeIdx,
	float envmapMask, float3 envmapTint, float envmapContrast, float envmapSaturation,
	float envmapFresnel, bool bHasEnvmap, bool bParallax,
	float3 cubemapOrigin, float4 obb1, float4 obb2, float4 obb3, float todBlendOverride,
	float rimBoost, float rimExp, float rimMask, float3 rimTint )
{
	const float NdotV = max( dot( s.N, s.V ), 1e-3f );

	[branch]
	if ( g_vecRainMapParams.w < 0.5f )
	{
#if SHADING_MODE == 1
		const float mip = saturate( s.roughness ) * g_vecPCCParams.y;
		float3 envCol = FPlus_SampleToDPCC( s.worldPos, s.N, s.V, mip,
			bParallax, cubemapOrigin, obb1, obb2, obb3, todBlendOverride ) * g_vecPCCParams.w;
		// Attenuate bright sky cubemap reflection slightly during rain/storm wetness to prevent blinding glare
		const float stormWetDamp = lerp( 1.0f, 0.55f, saturate( g_vecWeatherParams.y * 0.65f + g_vecWeatherParams.x * 0.45f ) );
		envCol = min( envCol * stormWetDamp, 1.8f );
		// Keep shadowed metallic walls/props from crushing to black when reflecting a dark corner
		envCol = max( envCol, indirectIrrad * ( 0.22f * s.metalness ) );
		const float2 dfg = EnvBRDFApprox( NdotV, s.roughness );
		const float3 F0 = lerp( s.dielectricF0.xxx, s.albedo, s.metalness );
		// Roughness-damped dielectric grazing F90 eliminates fake silvery glare on dry granite rocks & rough terrain
		const float roughDamp = lerp( 1.0f, 1.0f - s.roughness * 0.65f, 1.0f - s.metalness );
		const float F90 = saturate( dot( F0, float3( 16.666f, 16.666f, 16.666f ) ) ) * roughDamp;
		const float3 kS_ibl = F0 * dfg.x + F90 * dfg.y;
		const float specOcc = ComputeSpecularOcclusion( NdotV, s.ao, s.roughness );
		const float horizonVis = saturate( 1.0f + 1.2f * dot( reflect( -s.V, s.N ), geomN ) );
		const float horizonOcc = horizonVis * horizonVis;
		const float Ess = max( dfg.x + dfg.y, 1e-3f );
		const float3 energyComp = 1.0f + F0 * ( ( 1.0f - Ess ) / Ess );
		litColor += min( envCol * kS_ibl * energyComp * ( specOcc * horizonOcc ), 0.85f );
#else
		const float effEnvMask = max( bHasEnvmap ? envmapMask : 0.0f, s.wetEnvBoost );
		if ( effEnvMask > 0.001f )
		{
			float3 envCol = FPlus_SampleToDPCC( s.worldPos, s.N, s.V, 0.0f,
				bParallax, cubemapOrigin, obb1, obb2, obb3, todBlendOverride );
			envCol *= envmapTint * effEnvMask * g_vecPCCParams.w;
			envCol = lerp( envCol, envCol * envCol, saturate( envmapContrast ) );
			const float envLum = dot( envCol, float3( 0.299f, 0.587f, 0.114f ) );
			envCol = lerp( envLum.xxx, envCol, saturate( envmapSaturation ) );
			if ( envmapFresnel > 0.001f )
			{
				const float fres = FPlus_SourceFresnel( NdotV, s.fresnelRanges );
				envCol *= lerp( 1.0f, fres, saturate( envmapFresnel ) );
			}
			litColor += envCol;
		}
		if ( rimBoost > 0.001f && rimMask > 0.001f )
		{
			const float rimTerm = pow( max( saturate( 1.0f - NdotV ), 1e-5f ), max( rimExp, 1.0f ) );
			const float3 rimEnv = indirectIrrad * 0.75f + g_vecSunColor.rgb * 0.25f;
			litColor += rimEnv * rimTint * ( rimTerm * rimBoost * rimMask );
		}
#endif
	}

	if ( g_vecFPlusFlags.z > 0.5f )
	{
		litColor = lerp( litColor, FPlus_DebugCascadeColor( csmCascadeIdx ) * max( dot( litColor, float3( 0.3f, 0.59f, 0.11f ) ) + 0.15f, 0.2f ), 0.55f );
	}

	return ( litColor >= 0.0f ) ? min( litColor, 64.0f ) : 0.0f;
}

//-----------------------------------------------------------------------------
// Forward+ Post-Exposure Filmic Highlight Shoulder + Sky-Matched Engine Fog
//   - Prevents HDR_TYPE_INTEGER hard-clipping & bloom blowout on sunlit sand,
//     wet road/rock speculars, and auto-exposed 3D skybox foliage/mountains!
//   - Keeps shadows, interiors, and night (< 0.52 lin) 100% untouched linear.
//   - Compresses engine g_LinearFogColor (c29) with the exact 0.24..0.48 sky-horizon
//     shoulder of fplus_sky_ps30.fxc so distant 3D skybox trees & hills melt
//     seamlessly into the skybox with ZERO pure-white fog blowout!
//-----------------------------------------------------------------------------
float4 FPlus_FinalizeBaseOutput( float3 litColor, float outAlpha, float fogFactor, int iPixelFogType )
{
	float3 exposed = ( litColor >= 0.0f ) ? ( litColor * LINEAR_LIGHT_SCALE ) : 0.0f;
	const float expLum = dot( exposed, float3( 0.2126f, 0.7152f, 0.0722f ) );
	if ( expLum > 0.52f )
	{
		const float ex = expLum - 0.52f;
		const float comp = 0.52f + ( ex * 0.53f ) / ( ex + 0.53f );
		exposed *= ( comp / max( expLum, 1e-5f ) );
	}

	float3 fogCol = max( g_LinearFogColor.rgb, 0.0f );
	const float fogLum = dot( fogCol, float3( 0.2126f, 0.7152f, 0.0722f ) );
	if ( fogLum > 0.24f )
	{
		const float fex = fogLum - 0.24f;
		const float fcomp = 0.24f + ( fex * 0.24f ) / ( fex + 0.24f );
		fogCol *= ( fcomp / max( fogLum, 1e-5f ) );
	}

	exposed = BlendPixelFog( exposed, fogFactor, fogCol, iPixelFogType );
	exposed = ( exposed >= 0.0f ) ? min( exposed, 8.0f ) : 0.0f;
	return FinalOutput( float4( exposed, outAlpha ), 0.0f, PIXEL_FOG_TYPE_NONE, TONEMAP_SCALE_NONE );
}

#else // FLASHLIGHT == 1

//-----------------------------------------------------------------------------
// Source Engine [F] Flashlight Additive Pass Evaluator (s12 Cookie + s13 Depth)
//-----------------------------------------------------------------------------
float3 FPlus_EvaluateFlashlight( FPlusSurface_t s )
{
	const float4 wp4 = float4( s.worldPos, 1.0f );
	const float4 proj = float4(
		dot( wp4, g_matFlashlight[0] ),
		dot( wp4, g_matFlashlight[1] ),
		dot( wp4, g_matFlashlight[2] ),
		dot( wp4, g_matFlashlight[3] ) );
	if ( proj.w <= 1e-4f )
		return 0.0f;

	const float3 uvz = proj.xyz / proj.w;
	if ( uvz.x <= 0.0f || uvz.x >= 1.0f || uvz.y <= 0.0f || uvz.y >= 1.0f || uvz.z <= 0.0f || uvz.z >= 1.0f )
		return 0.0f;

	const float3 toFlash = g_vecFlashlightPos.xyz - s.worldPos;
	const float dist2 = dot( toFlash, toFlash );
	const float dist = sqrt( max( dist2, 1e-4f ) );
	const float3 L = toFlash / dist;

	const float farZ = max( g_vecFlashlightPos.w, 1.0f );
	const float distAtten = 1.0f / max( g_vecFlashlightAtten.x + g_vecFlashlightAtten.y * dist + g_vecFlashlightAtten.z * dist2, 1e-4f );
	const float farFade = saturate( 1.0f - ( dist / farZ ) );
	const float3 cookie = tex2Dlod( sFlashlightCookie, float4( uvz.xy, 0.0f, 0.0f ) ).rgb;

	float shadowVis = 1.0f;
	if ( g_vecFlashlightAtten.w > 0.5f )
	{
		const float ign = FPlus_IGN( s.screenPos );
		float sr, cr;
		sincos( ign * 6.2831853f, sr, cr );
		const float radUV = max( g_vecFlashlightTweaks.x, 1.0f / 1024.0f );
		const float pcf = FPlus_SampleDiskPCF9( sFlashlightDepth, float3( uvz.xy, saturate( uvz.z - 0.0004f ) ),
			float2( 0.001f, 0.001f ), float2( 0.999f, 0.999f ), radUV, float2( cr, sr ), float2( 0.0f, 0.0f ), 0.0f );
		shadowVis = lerp( g_vecFlashlightTweaks.y, 1.0f, pcf );
	}

	const float3 lightCol = g_vecFlashlightColor.rgb * cookie * ( distAtten * farFade * shadowVis );
	const float NdotV = max( dot( s.N, s.V ), 1e-3f );
#if SHADING_MODE == 1
	const float2 dfg = EnvBRDFApprox( NdotV, s.roughness );
	const float skinCurv = ( s.shadingModel == SHADINGMODEL_SKIN ) ? EstimateSkinCurvature( s.N, s.worldPos ) : 0.0f;
#else
	const float2 dfg = float2( 0.0f, 0.0f );
	const float skinCurv = 0.0f;
#endif
	return FPlus_ShadeDirect( s, L, lightCol, dist, 4.0f, true, dfg, skinCurv );
}

#endif // FLASHLIGHT

#endif // FPLUS_COMMON_FXC_H
