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
// Note: s12 is Valve Lightmap in FPLUS_BRUSH (!FLASHLIGHT) or Flashlight Cookie (FLASHLIGHT);
//       s13 is _rt_FPlusOrigSunDepth (!FLASHLIGHT) or Flashlight Depth (FLASHLIGHT).
//-----------------------------------------------------------------------------
sampler sCSMAtlas			: register( s7 );	// _rt_FPlusCSMAtlas (4096x4096 HW PCF)
sampler sLampAtlas			: register( s8 );	// _rt_FPlusLampAtlas (2048x2048 HW PCF)
sampler sFPGIAtlas			: register( s9 );	// _rt_FPlusGIActive (RGBA16F tiled L1 SH atlas)
samplerCUBE sCubemapA		: register( s10 );	// ToD PCC Cubemap Slot A or Material Stock $envmap
samplerCUBE sCubemapB		: register( s11 );	// ToD PCC Cubemap Slot B
#if FLASHLIGHT
sampler sFlashlightCookie	: register( s12 );	// Engine flashlight spotlight texture
sampler sFlashlightDepth	: register( s13 );	// Engine flashlight shadow depth (HW PCF)
#else
sampler sOrigSunDepth		: register( s13 );	// _rt_FPlusOrigSunDepth (1-time static orig-sun HW PCF)
#endif
sampler sRainMap			: register( s14 );	// _rt_FPlusRainMap (1024x1024 HW PCF)

//-----------------------------------------------------------------------------
// Shared Forward+ Pixel Shader Constants (c20..c26 + c32..c176; Flashlight uses c32..c40!)
// Leaves c0..c19 for per-material params, c27..c31 for engine, and
// c177..c223 (47 contiguous registers!) completely free for FXC's literal pool!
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
// Wave 3 OrigSun & ToD Ambient Ratio packed into c20..c26 + CSMStyle/ValveScales at c175..c176
// (keeps c177..c223 = 47 contiguous literal registers wide open for FXC!)
const float4 g_matOrigSunViewProj[3]: register( c20 );	// c20..c22: ortho World -> [0..1] UVZ
const float4 g_vecOrigSunDir		: register( c23 );	// xyz=toOrigSunDir, w=flOrigSunValid (0/1)
const float4 g_vecOrigSunColorHDR	: register( c24 );	// rgb=unclamped emit_skylight HDR, w=flSunShiftAmount (0..1)
const float4 g_vecOrigSunParams		: register( c25 );	// x=invOrigSunTexSize, y=origSunWorldSpan, z=blurTexels, w=bias
const float4 g_vecSkyAmbRatio		: register( c26 );	// rgb=clamp(LiveSkyAmb/OrigSkyAmb, 0.02..4.0), w=flEnvToDScale
const float4 g_vecCSMStyleParams	: register( c175 );	// x=style(0=Crisp,1=Soft HL2), y=tan(SunSpreadDeg), z=minLuxelBlurW, w=maxPenumbraW
const float4 g_vecValveScaleFlags	: register( c176 );	// x=flLightmapScale, y=envUseHDRScaleA, z=envUseHDRScaleB, w=envIsStock
const float4 g_vecOrigSkyAmbHDR		: register( c177 );	// rgb=native map ambient sky HDR (emit_ambient), w=iEngineLocalLightCount (0..4)

#endif

// Compact Valve $detail pre-lighting combine (reuses integer constants 0..9 to minimize ps_3_0 def pool!)
float4 FPlus_CombineDetail( float4 baseCol, float4 detCol, int m, float factor )
{
	if ( m == 0 )
		baseCol.rgb *= lerp( float3( 1.0f, 1.0f, 1.0f ), 2.0f * detCol.rgb, factor );
	else if ( m == 1 )
		baseCol.rgb += factor * detCol.rgb;
	else if ( m == 2 )
		baseCol.rgb = lerp( baseCol.rgb, detCol.rgb, saturate( factor * detCol.a ) );
	else if ( m == 3 )
		baseCol = lerp( baseCol, detCol, factor );
	else if ( m == 4 )
	{
		baseCol.rgb = lerp( baseCol.rgb, detCol.rgb, saturate( factor * ( 1.0f - baseCol.a ) ) );
		baseCol.a = detCol.a;
	}
	else if ( m == 7 )
	{
		const float dc = lerp( detCol.r, detCol.a, baseCol.a );
		baseCol.rgb *= lerp( float3( 1.0f, 1.0f, 1.0f ), ( 2.0f * dc ).xxx, factor );
	}
	else if ( m == 8 )
		baseCol = lerp( baseCol, baseCol * detCol, factor );
	else if ( m == 9 )
		baseCol.a = lerp( baseCol.a, baseCol.a * detCol.a, factor );
	return baseCol;
}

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
	return rsqrt( 1.0f + x * x );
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

float FPlus_SampleDiskPCF4( sampler sDepth, float3 uvz, float2 uvMin, float2 uvMax, float radiusUV, float2 rotDir )
{
	const float2 a = rotDir * radiusUV;
	const float2 b = float2( -rotDir.y, rotDir.x ) * radiusUV;
	float s = tex2Dlod( sDepth, float4( clamp( uvz.xy + a, uvMin, uvMax ), uvz.z, 0.0f ) ).x;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy - a, uvMin, uvMax ), uvz.z, 0.0f ) ).x;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy + b, uvMin, uvMax ), uvz.z, 0.0f ) ).x;
	s += tex2Dlod( sDepth, float4( clamp( uvz.xy - b, uvMin, uvMax ), uvz.z, 0.0f ) ).x;
	return s * 0.25f;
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
	const float borderMargin = 0.02f + ign * 0.05f; // Smooth IGN-dithered cascade border transition!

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
			     localUVZ.z > 0.001f && localUVZ.z < 0.999f )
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

	// Exact analytical receiver-plane depth gradient dz/dAtlasUV (scale ortho rows by 1024 so
	// |R|^2 stays far above 1e-8 even on 20,000-unit C2/C3 spans — fixes 45% sun-loss self-shadowing!)
	const float3 sR0 = bestR0 * 1024.0f;
	const float3 sR1 = bestR1 * 1024.0f;
	const float3 sR2 = bestR2 * 1024.0f;
	const float r0Sq = max( dot( sR0, sR0 ), 1e-8f );
	const float r1Sq = max( dot( sR1, sR1 ), 1e-8f );
	const float r2Sq = max( dot( sR2, sR2 ), 1e-8f );
	const float n0 = dot( geomNormal, sR0 ) / r0Sq;
	const float n1 = dot( geomNormal, sR1 ) / r1Sq;
	const float n2 = dot( geomNormal, sR2 ) / r2Sq;
	const float minN2 = 0.25f * rsqrt( r2Sq );
	const float invN2 = -1.0f / ( ( ( n2 >= 0.0f ) ? 1.0f : -1.0f ) * max( abs( n2 ), minN2 ) );
	const float2 dzdAtlasUV = float2( n0 * invN2 / max( bestRect.z, 1e-4f ), n1 * invN2 / max( bestRect.w, 1e-4f ) );

	const float atlasTexel = g_vecCSMAtlasInfo.x;
	const float worldToAtlasUV = ( sqrt( r0Sq ) * ( 1.0f / 1024.0f ) ) * max( bestRect.z, 1e-4f );
	const float worldToDepthZ = sqrt( r2Sq ) * ( 1.0f / 1024.0f );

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

			const float z1 = saturate( bestUVZ.z - 64.0f * worldToDepthZ );
			float t1 = tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy + offA, uvMin, uvMax ), z1, 0.0f ) ).x;
			t1 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy - offA, uvMin, uvMax ), z1, 0.0f ) ).x;
			t1 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy + offB, uvMin, uvMax ), z1, 0.0f ) ).x;
			t1 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy - offB, uvMin, uvMax ), z1, 0.0f ) ).x;
			const float occ1 = 1.0f - t1 * 0.25f;

			offA = ( rotDir + rotPerp ) * ( 0.70710678f * searchUV );
			offB = ( rotDir - rotPerp ) * ( 0.70710678f * searchUV );
			const float z2 = saturate( bestUVZ.z - 192.0f * worldToDepthZ );
			float t2 = tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy + offA, uvMin, uvMax ), z2, 0.0f ) ).x;
			t2 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy - offA, uvMin, uvMax ), z2, 0.0f ) ).x;
			t2 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy + offB, uvMin, uvMax ), z2, 0.0f ) ).x;
			t2 += tex2Dlod( sCSMAtlas, float4( clamp( bestUVZ.xy - offB, uvMin, uvMax ), z2, 0.0f ) ).x;
			const float occ2 = 1.0f - t2 * 0.25f;

			const float estBlockerDist = occ1 * 64.0f + occ2 * 192.0f;
			const float penumbraWorld = clamp( g_vecCSMStyleParams.z * ( 0.5f + 0.5f * NdotL ) + estBlockerDist * g_vecCSMStyleParams.y, 1.0f, g_vecCSMStyleParams.w );
			filterRad = clamp( penumbraWorld * worldToAtlasUV, 1.5f * atlasTexel, 6.0f * atlasTexel );
		}
		else
		{
			filterRad = clamp( bestFilterRad * 2.0f, 2.5f * atlasTexel, 4.0f * atlasTexel );
		}
	}

	const float maxPlaneDeltaZ = clamp( 4.0f * ( filterRad / max( worldToAtlasUV, 1e-6f ) ) * worldToDepthZ, 0.001f, 0.004f );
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
	const float3 r = clamp( R1 / max( 2.0f * L0, 1e-5f ), 0.0f, 0.9f ) * 0.85f;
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
// Wave 3/4: 1-Time Static Original-Sun Depth Map Sampler (s13) & Valve Indirect Strip
//-----------------------------------------------------------------------------
void FPlus_SampleOrigSunVis( float3 worldPos, float3 geomNormal, out float outVisSoft, out float outVisMax )
{
	outVisSoft = 0.0f;
	outVisMax = 0.0f;
	if ( g_vecOrigSunDir.w < 0.5f )
		return;
	const float origNdotL = dot( geomNormal, g_vecOrigSunDir.xyz );
	if ( origNdotL <= 0.01f )
		return;

	// Tight normal offset (s13 already applies hardware SLOPESCALEDEPTHBIAS during rasterization)
	// keeps shadow boundaries aligned with 4-CSM so road/wall shadow edges NEVER penetrate into shadows!
	const float sinTh = sqrt( max( 1.0f - origNdotL * origNdotL, 0.0f ) );
	const float normOff = min( 2.0f, g_vecOrigSunParams.y * 0.30f );
	const float4 wp = float4( worldPos + geomNormal * ( normOff * ( 0.35f + 0.65f * sinTh ) ), 1.0f );
	const float3 uvz = float3(
		dot( wp, g_matOrigSunViewProj[0] ),
		dot( wp, g_matOrigSunViewProj[1] ),
		dot( wp, g_matOrigSunViewProj[2] ) );
	if ( uvz.x <= 0.001f || uvz.x >= 0.999f || uvz.y <= 0.001f || uvz.y >= 0.999f || uvz.z <= 0.0f || uvz.z >= 1.0f )
		return;

	const float slope = min( sinTh / max( origNdotL, 0.15f ), 3.0f );
	const float zRef = saturate( uvz.z - g_vecOrigSunParams.w * ( 1.0f + slope ) );
	const float r = max( g_vecOrigSunParams.z * g_vecOrigSunParams.x, g_vecOrigSunParams.x * 1.25f );

	// Return BOTH smooth non-dilated visSoft (zero shadow-interior stripe!) and dilated visMax
	// (catches doorframe/grazing sunlit surfaces like #10 wall & piers ONLY when visEst proves direct sun!)
	const float v0 = tex2Dlod( sOrigSunDepth, float4( uvz.xy, zRef, 0.0f ) ).x;
	const float v1 = tex2Dlod( sOrigSunDepth, float4( saturate( uvz.xy + float2(  r,  r ) ), zRef, 0.0f ) ).x;
	const float v2 = tex2Dlod( sOrigSunDepth, float4( saturate( uvz.xy + float2( -r,  r ) ), zRef, 0.0f ) ).x;
	const float v3 = tex2Dlod( sOrigSunDepth, float4( saturate( uvz.xy + float2(  r, -r ) ), zRef, 0.0f ) ).x;
	const float v4 = tex2Dlod( sOrigSunDepth, float4( saturate( uvz.xy + float2( -r, -r ) ), zRef, 0.0f ) ).x;
	outVisSoft = ( v0 + v1 + v2 + v3 + v4 ) * 0.2f;
	outVisMax = max( v0, max( max( v1, v2 ), max( v3, v4 ) ) );
}

float3 FPlus_StripValveOrigSunAndScaleToD(
	float3 L_vrad, float3 worldPos, float3 shadingN, float3 geomN,
	float origNdotLOverride, float3 fpgiIndirect, float skyVis )
{
	// Blend smooth geometric NdotL with bumped NdotL when stripping un-ssbumped lightmaps so spiky
	// displacement cliff normals never overshoot coarse 16u VRAD luxels when ToD shifts!
	const float geomOrigNL = saturate( dot( geomN, g_vecOrigSunDir.xyz ) );
	const float shadeOrigNL = saturate( dot( shadingN, g_vecOrigSunDir.xyz ) );
	const float origNdotL = ( origNdotLOverride >= 0.0f ) ? origNdotLOverride : lerp( geomOrigNL, shadeOrigNL, 0.5f );

	float visSoft, visMax;
	FPlus_SampleOrigSunVis( worldPos, geomN, visSoft, visMax );

	// Outdoor sky-bounce scales with ToD sky ratio; indoor static map lamps (skyVis ~ 0) stay warm & bright!
	const float3 todScale = lerp( float3( 1.0f, 1.0f, 1.0f ), g_vecSkyAmbRatio.rgb, saturate( skyVis ) );

	// Wave 4.2 Analytical VRAD Luxel Deconvolution + Pure Zero-Shadow .fpgi Outdoor Transition:
	// Remove L_vrad*0.22 floor when .fpgi is loaded so old sunlit tiles can never stay brighter than
	// old VRAD-shadowed tiles (eliminates ghost pillar shadow when sun moves!).
	const float3 fpgiNative = ( g_vecGIOrigin.w > 0.5f )
		? ( fpgiIndirect / max( todScale, float3( 0.05f, 0.05f, 0.05f ) ) )
		: ( g_vecOrigSkyAmbHDR.rgb * max( saturate( skyVis ), 0.35f ) );
	const float3 L_sunUnit = g_vecOrigSunColorHDR.rgb * origNdotL;
	const float sunUnitSq = dot( L_sunUnit, L_sunUnit );
	const float3 L_indirBase = max( fpgiNative, g_vecOrigSkyAmbHDR.rgb * saturate( skyVis ) );
	const float3 L_indirRef = ( g_vecGIOrigin.w > 0.5f )
		? min( L_vrad, L_indirBase )
		: min( L_vrad, max( L_indirBase, L_vrad * 0.125f ) );
	const float3 L_safeFloor = L_indirRef;
	const float visEst = ( sunUnitSq > 1e-4f )
		? saturate( dot( max( L_vrad - L_indirRef, 0.0f ), L_sunUnit ) / sunUnitSq )
		: 0.0f;
	const float3 maxSub = max( L_vrad - L_safeFloor, 0.0f );
	const float visMaxSafe = min( min(
		( L_sunUnit.r > 1e-4f ) ? ( maxSub.r / L_sunUnit.r ) : 1.0f,
		( L_sunUnit.g > 1e-4f ) ? ( maxSub.g / L_sunUnit.g ) : 1.0f ),
		( L_sunUnit.b > 1e-4f ) ? ( maxSub.b / L_sunUnit.b ) : 1.0f );

	// Only use dilated visMax when L_vrad unmistakably carries strong direct sun (visEst > 0.50);
	// on shadow edges / shadowed bounce (visEst <= 0.50), use smooth non-dilated visSoft -> ZERO black stripe!
	const float visGateSoft = smoothstep( 0.05f, 0.45f, visSoft );
	const float visGateMax  = smoothstep( 0.0f,  0.15f, visMax );
	const float visGate = lerp( visGateSoft, visGateMax, smoothstep( 0.45f, 0.85f, visEst ) );
	const float visFinal = min( visEst, saturate( visMaxSafe ) ) * visGate;
	const float3 L_indirectNative = max( L_vrad - L_sunUnit * visFinal, L_safeFloor );
	const float3 L_liveSub = L_indirectNative * todScale;

	// Unit-consistent LIVE-ToD indirect floor + smooth transition to zero-shadow .fpgi outdoors
	// whenever sun/weather shifts away from baked light_environment (Native ToD stays 100% untouched;
	// closed indoor bulb corridors/tunnels with skyVis < 0.05 stay 100% on crisp 16u Valve lightmaps!).
	const float sunShift = saturate( g_vecOrigSunColorHDR.w );
	const float3 liveSkyAmb = max( g_vecSkyAmbHigh.rgb, g_vecSkyAmbLow.rgb );
	const float3 L_liveFloor = min( L_vrad * todScale, max( fpgiIndirect * 0.65f, liveSkyAmb * ( skyVis * 0.35f ) ) );
	const float3 L_subFloored = lerp( L_liveSub, max( L_liveSub, L_liveFloor ), saturate( sunShift * 2.0f ) );

	const float sunAngleDelta = ( g_vecOrigSunDir.w > 0.5f )
		? saturate( ( 1.0f - dot( g_vecSunDir.xyz, g_vecOrigSunDir.xyz ) ) * 9.0f )
		: 0.0f;
	const float sunMoved = max( saturate( sunShift * 2.0f ), sunAngleDelta );
	const float outdoorBlend = ( g_vecGIOrigin.w > 0.5f )
		? ( sunMoved * smoothstep( 0.05f, 0.35f, saturate( skyVis ) ) )
		: 0.0f;
	// Preserve genuinely dark Wave 4 midnight outdoors (cap old pre-Wave4 night .fpgi by live night sky)
	const float nightFactor = saturate( g_vecSunDir.w );
	const float3 fpgiOut = lerp( fpgiIndirect, min( fpgiIndirect, liveSkyAmb * 1.5f ), nightFactor );
	return lerp( L_subFloored, fpgiOut, outdoorBlend );
}

// Branchless 6-sided Valve Ambient Light Cube (zero ps_3_0 a0 address register overhead!)
float3 FPlus_EvalAmbientCube( float3 worldNormal, const float3 cCube[6] )
{
	const float3 n2 = worldNormal * worldNormal;
	const float3 cx = ( worldNormal.x >= 0.0f ) ? cCube[0] : cCube[1];
	const float3 cy = ( worldNormal.y >= 0.0f ) ? cCube[2] : cCube[3];
	const float3 cz = ( worldNormal.z >= 0.0f ) ? cCube[4] : cCube[5];
	return max( n2.x * cx + n2.y * cy + n2.z * cz, 0.0f );
}

// Unified High-Res Valve Indirect GI Resolver — call BEFORE building FPlusSurface_t so
// FPlus_SampleFPGI runs with < 18 live temp registers (zero ps_3_0 X4505 register pressure!).
float3 FPlus_ResolveIndirectGI(
	float3 worldPos, float3 worldN, float3 geomN,
	float3 valveIndirect, bool bUseValveIndirect, bool bNeedsOrigSunStrip, float origNdotLOverride )
{
	float skyVis = 1.0f;
	float3 fpgiIndirect = 0.0f;
	const float sunShift = saturate( g_vecOrigSunColorHDR.w );
	const float ambDiff = abs( g_vecSkyAmbRatio.x - 1.0f ) + abs( g_vecSkyAmbRatio.y - 1.0f ) + abs( g_vecSkyAmbRatio.z - 1.0f );
	const bool bNeedFPGI = ( !bUseValveIndirect ) || ( g_vecGIOrigin.w > 0.5f && bNeedsOrigSunStrip && g_vecOrigSunDir.w > 0.5f ) || ( sunShift > 0.001f ) || ( g_vecLightning.w > 0.001f ) || ( ambDiff > 0.005f );
	[branch]
	if ( bNeedFPGI )
	{
		fpgiIndirect = FPlus_SampleFPGI( worldPos, worldN, skyVis );
	}

	float3 indirectIrrad;
	if ( bUseValveIndirect )
	{
		if ( bNeedsOrigSunStrip )
			indirectIrrad = FPlus_StripValveOrigSunAndScaleToD( valveIndirect, worldPos, worldN, geomN, origNdotLOverride, fpgiIndirect, skyVis );
		else
			indirectIrrad = max( valveIndirect, 0.0f ) * lerp( float3( 1.0f, 1.0f, 1.0f ), g_vecSkyAmbRatio.rgb, saturate( skyVis ) );
	}
	else
	{
		indirectIrrad = fpgiIndirect;
	}

	if ( g_vecLightning.w > 0.001f )
	{
		const float lDot = saturate( dot( worldN, g_vecLightning.xyz ) * 0.5f + 0.5f );
		indirectIrrad += float3( 0.85f, 0.90f, 1.0f ) * ( g_vecLightning.w * skyVis * ( 0.25f + 0.75f * lDot ) );
	}
	return max( indirectIrrad, 0.0f );
}

//-----------------------------------------------------------------------------
// Rain Occlusion Map Wetness & Puddle Surface Modifier (s14)
//-----------------------------------------------------------------------------
float FPlus_SampleRainExposure( float3 worldPos, float3 worldNormal )
{
	if ( g_vecRainMapParams.y < 0.5f || g_vecWeatherParams.y <= 0.01f )
		return 0.0f;

	const float4 wp4 = float4( worldPos + worldNormal * 4.0f, 1.0f );
	const float3 ruvz = float3( dot( g_matRainMap[0], wp4 ), dot( g_matRainMap[1], wp4 ), dot( g_matRainMap[2], wp4 ) );
	if ( ruvz.x <= 0.001f || ruvz.x >= 0.999f || ruvz.y <= 0.001f || ruvz.y >= 0.999f || ruvz.z <= 0.0f || ruvz.z >= 1.0f )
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
	const float scaleA = ( g_vecValveScaleFlags.y > 0.5f ) ? ENV_MAP_SCALE : 1.0f;
	float3 cA = texCUBElod( sCubemapA, float4( R, effMip ) ).rgb * scaleA;
	cA = ( cA >= 0.0f ) ? min( cA, 32.0f ) : 0.0f;

	// Stock Valve per-room $envmap: single tap, scaled smoothly by ToD sky ratio (1.0 at Native ToD!)
	if ( g_vecValveScaleFlags.w > 0.5f )
		return cA * g_vecSkyAmbRatio.w;

	const float blend = ( todBlendOverride >= 0.0f ) ? saturate( todBlendOverride ) : saturate( g_vecPCCParams.x );
	float3 cB = cA;
	if ( blend > 0.001f )
	{
		const float scaleB = ( g_vecValveScaleFlags.z > 0.5f ) ? ENV_MAP_SCALE : 1.0f;
		cB = texCUBElod( sCubemapB, float4( R, effMip ) ).rgb * scaleB;
		cB = ( cB >= 0.0f ) ? min( cB, 32.0f ) : 0.0f;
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

	// Full Source Phong & Rim properties (SHADING_MODE <= 1)
	float phongExp;
	float phongBoost;
	float phongMask;
	float3 fresnelRanges;
	float3 phongSpecTint;
	float halfLambert;
	float rimBoost;
	float rimExp;
	float rimMask;
	float3 rimTint;

	// Output back to caller for post-loop envmap/wetness
	float wetnessMask;
	float wetEnvBoost;
};

// Authentic Valve Source Engine 3-point Fresnel helper (common_vertexlitgeneric_dx9.h:229 — quadratic f2!)
float FPlus_SourceFresnel( float NdotV, float3 ranges )
{
	const float f = 1.0f - saturate( NdotV );
	const float f2 = f * f;
	return ( f2 < 0.5f )
		? lerp( ranges.x, ranges.y, f2 * 2.0f )
		: lerp( ranges.y, ranges.z, saturate( ( f2 - 0.5f ) * 2.0f ) );
}

//-----------------------------------------------------------------------------
// 3-Mode Direct Light BRDF (SHADING_MODE: 0 = Original Valve, 1 = Source Phong, 2 = Forward+ PBR)
//-----------------------------------------------------------------------------
float3 FPlus_ShadeDirect( FPlusSurface_t s, float3 L, float3 lightCol, float lightDist, float sourceRadius,
                          bool bPointSpot, float2 dfg, float skinCurv )
{
	const float rawNdotL = dot( s.N, L );
	const float NdotL = saturate( rawNdotL );

#if SHADING_MODE == 2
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
	// Authentic Valve Source Phong (Lambert / Half-Lambert / LightWarp + LdotR Phong + f2 Fresnel)
	const float hl = rawNdotL * 0.5f + 0.5f;
#ifdef FPLUS_HAS_LIGHTWARP
	float3 diffTerm = ( ( s.halfLambert > 0.5f ) ? ( hl * hl ) : NdotL ).xxx;
	if ( g_vecModelExtra.y > 0.5f )
		diffTerm = tex2Dlod( sMRAOOrLightWarp, float4( saturate( hl ), 0.5f, 0.0f, 0.0f ) ).rgb * 2.0f;
	float3 diffuse = s.albedo * diffTerm;
#else
	const float diffTerm = ( s.halfLambert > 0.5f ) ? ( hl * hl ) : NdotL;
	float3 diffuse = s.albedo * diffTerm;
#endif

	float3 spec = 0.0f;
	if ( s.phongBoost > 0.001f && s.phongMask > 0.001f && NdotL > 0.0f )
	{
		const float3 R = reflect( -s.V, s.N );
		const float LdotR = saturate( dot( R, L ) );
		const float NdotV = saturate( dot( s.N, s.V ) );
		const float fresnel = FPlus_SourceFresnel( NdotV, s.fresnelRanges );
		const float specPow = pow( max( LdotR, 1e-5f ), max( s.phongExp, 1.0f ) );
		spec = s.phongSpecTint * ( specPow * fresnel * s.phongBoost * s.phongMask * NdotL );
	}
	return ( diffuse + spec ) * lightCol;
#endif
}

#if SHADING_MODE <= 1
// Authentic Valve Direct Light + Specular + Direct-Rim Accumulator (matches skin_ps20b.fxc 1:1!)
void FPlus_AccumValveDirect(
	FPlusSurface_t s, float3 L, float3 lightCol, float3 reflV,
	bool bDoSpec, bool bDoRim, bool bAllowLightWarp,
	inout float3 diffOut, inout float3 specAccum, inout float3 rimAccum )
{
	const float rawNdotL = dot( s.N, L );
	const float NdotL = saturate( rawNdotL );
	const float hl = rawNdotL * 0.5f + 0.5f;
#ifdef FPLUS_HAS_LIGHTWARP
	float3 diffTerm = ( ( s.halfLambert > 0.5f ) ? ( hl * hl ) : NdotL ).xxx;
	if ( bAllowLightWarp && g_vecModelExtra.y > 0.5f )
		diffTerm = tex2Dlod( sMRAOOrLightWarp, float4( saturate( hl ), 0.5f, 0.0f, 0.0f ) ).rgb * 2.0f;
#else
	const float3 diffTerm = ( ( s.halfLambert > 0.5f ) ? ( hl * hl ) : NdotL ).xxx;
#endif
	diffOut += s.albedo * diffTerm * lightCol;

	if ( NdotL > 0.0f && ( bDoSpec || bDoRim ) )
	{
		const float LdotR = saturate( dot( reflV, L ) );
		const float3 lN = lightCol * NdotL;
		if ( bDoSpec )
			specAccum += pow( max( LdotR, 1e-5f ), max( s.phongExp, 1.0f ) ) * lN;
		if ( bDoRim )
			rimAccum += pow( max( LdotR, 1e-5f ), max( s.rimExp, 1.0f ) ) * lN;
	}
}
#endif

// Hoisted fast per-light PBR evaluator for unrolled point/spot loops (keeps ps_3_0 strictly <= 3950 slots!)
#if SHADING_MODE == 2
float3 FPlus_ShadeDynamicLightFastPBR(
	FPlusSurface_t s, float3 L, float3 lightCol, float invLightDist, float halfSourceRadius,
	float NdotV, float3 F0, float a, float3 energyComp, float F90 )
{
	const float NdotL = saturate( dot( s.N, L ) );
	if ( NdotL <= 0.0f )
		return 0.0f;
	const float3 Hraw = s.V + L;
	const float3 H = Hraw * rsqrt( max( dot( Hraw, Hraw ), 1e-8f ) );
	const float NdotH = saturate( dot( s.N, H ) );
	const float VdotH = saturate( dot( s.V, H ) );
	const float aPrime = saturate( a + halfSourceRadius * invLightDist );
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
}
#endif

#if !FLASHLIGHT
//-----------------------------------------------------------------------------
// Full Forward+ Base Pass Direct + Indirect GI Lighting Evaluator
// (Returns indirectIrrad & csmCascadeIdx for separate post-loop PCC/Rim pass
//  so PCC OBB matrices never occupy r0..r31 temp registers during light loops!)
//-----------------------------------------------------------------------------
float3 FPlus_EvaluateBaseLighting(
	inout FPlusSurface_t s, float3 geomN, float3 indirectIrrad, out int outCascadeIdx )
{
	// 1. Weather wetness / patchy puddles via Rain Occlusion Map (s14)
	s.wetEnvBoost = 0.0f;
	if ( g_vecWeatherParams.y > 0.01f && s.wetnessMask > 0.01f )
	{
		const float rainExp = FPlus_SampleRainExposure( s.worldPos, geomN ) * s.wetnessMask;
		const float wet = saturate( g_vecWeatherParams.y * rainExp * saturate( geomN.z * 0.65f + 0.35f ) );
		// Patchy world-space puddles ONLY on nearly flat ground (geomN.z > 0.85)
		const float puddleNoise = saturate( sin( s.worldPos.x * 0.02f + cos( s.worldPos.y * 0.02f ) ) * 0.5f + 0.5f );
		const float puddle = saturate( g_vecWeatherParams.z * rainExp * smoothstep( 0.85f, 0.95f, geomN.z ) * smoothstep( 0.4f, 0.7f, puddleNoise ) );
		const float darken = lerp( 1.0f, 0.6f, wet * ( 1.0f - s.metalness ) );
		s.albedo *= darken;
#if SHADING_MODE == 2
		const float dampRough = lerp( s.roughness, clamp( s.roughness * 0.5f, 0.3f, 0.6f ), wet * 0.75f );
		s.roughness = lerp( dampRough, min( dampRough, 0.15f ), puddle );
		const float3 wetN = lerp( s.N, geomN, puddle * 0.65f );
		s.N = wetN * rsqrt( max( dot( wetN, wetN ), 1e-8f ) );
#else
#if SHADING_MODE == 1
		s.phongExp = lerp( s.phongExp, max( s.phongExp, 42.0f ), max( wet * 0.65f, puddle * 0.9f ) );
		s.phongBoost = max( s.phongBoost, max( wet * 0.3f, puddle * 0.65f ) );
		s.phongMask = max( s.phongMask, max( wet * 0.45f, puddle * 0.8f ) );
#endif
		s.wetEnvBoost = max( wet * 0.15f, puddle * 0.35f );
#endif
	}

	const float NdotV = max( dot( s.N, s.V ), 1e-3f );
#if SHADING_MODE == 2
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

	float3 totalLight = 0.0f;

#if SHADING_MODE == 2
	const float3 F0 = lerp( s.dielectricF0.xxx, s.albedo, s.metalness );
	const float roughDamp = lerp( 1.0f, 1.0f - s.roughness * 0.65f, 1.0f - s.metalness );
	const float F90 = saturate( dot( F0, float3( 16.666f, 16.666f, 16.666f ) ) ) * roughDamp;
	const float3 kS_ibl = F0 * dfg.x + F90 * dfg.y;
	const float3 kD_ibl = max( 1.0f - kS_ibl, 0.0f ) * ( 1.0f - s.metalness * 0.88f );
	totalLight += kD_ibl * s.albedo * indirectIrrad * MultiBounceAO( s.ao, s.albedo );
#else
	totalLight += s.albedo * indirectIrrad * s.ao;
	const float3 reflV = reflect( -s.V, s.N );
	const float phongFresnel = FPlus_SourceFresnel( NdotV, s.fresnelRanges );
	const float omNV = 1.0f - saturate( NdotV );
	const float omNV2 = omNV * omNV;
	const float fRimFresnel = omNV2 * omNV2; // Authentic Valve Fresnel4!
	const bool bDoSpec = ( s.phongBoost > 0.001f && s.phongMask > 0.001f );
	const bool bDoRim = ( s.rimBoost > 0.001f && s.rimMask > 0.001f );
	float3 specAccum = 0.0f;
	float3 rimDirectAccum = 0.0f;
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
#if SHADING_MODE == 2
			totalLight += FPlus_ShadeDirect( s, toSun, g_vecSunColor.rgb * csmVis, 10000.0f, 0.0f, false, dfg, skinCurv );
#else
			FPlus_AccumValveDirect( s, toSun, g_vecSunColor.rgb * csmVis, reflV, bDoSpec, bDoRim, true, totalLight, specAccum, rimDirectAccum );
#endif
		}
	}

	// 4. Forward+ Dynamic Point & Spot Lights (c64..c127) + Engine Static BSP Local Lights (FPLUS_MODEL c112..c127)
#ifdef FPLUS_ENABLE_ENGINE_LIGHTS
	#define FPLUS_F1_LOOP_MAX 12
	const int iEngLights = clamp( (int)( g_vecOrigSkyAmbHDR.w + 0.5f ), 0, 4 );
#else
	#define FPLUS_F1_LOOP_MAX 16
	const int iEngLights = 0;
#endif
	const int iLightCount = clamp( (int)( g_vecFPlusFlags.y + 0.5f ), 0, FPLUS_F1_LOOP_MAX );
	const int iShadowCount = clamp( (int)( g_vecLampShadowInfo.x + 0.5f ), 0, 8 );

#if SHADING_MODE == 2
	// Hoist per-pixel PBR invariants once outside both F1 and Engine BSP local light loops!
	const float effDielF0 = ( s.shadingModel == SHADINGMODEL_SKIN ) ? 0.028f : s.dielectricF0;
	const float3 dynF0 = lerp( effDielF0.xxx, s.albedo, s.metalness );
	const float dynA = max( s.roughness * s.roughness, 0.0025f );
	const float dynEss = max( dfg.x + dfg.y, 1e-3f );
	const float3 dynEnergyComp = 1.0f + dynF0 * ( ( 1.0f - dynEss ) / dynEss );
	const float dynF90 = saturate( dot( dynF0, float3( 16.666f, 16.666f, 16.666f ) ) );
#endif

	[branch]
	if ( iLightCount > 0 )
	{
		const float ign = FPlus_IGN( s.screenPos );
		float sRot, cRot;
		sincos( ign * 6.2831853f, sRot, cRot );
		const float2 lampRot = float2( cRot, sRot );

		[unroll]
		for ( int i = 0; i < FPLUS_F1_LOOP_MAX; ++i )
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
										// Top 4 closest lamps use 4-tap IGN rotated PCF; lamps 4..7 use hardware 2x2 bilinear PCF!
										const float pcf = ( i < 4 )
											? FPlus_SampleDiskPCF4( sLampAtlas, uvzL, uvClamp.xy, uvClamp.zw, g_vecLampShadowInfo.z, lampRot )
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

						if ( i >= 8 || shadowVis > 0.001f )
						{
							const float3 lCol = diffPow.rgb * ( falloff * shadowVis );
#if SHADING_MODE == 2
							totalLight += FPlus_ShadeDynamicLightFastPBR( s, L, lCol, invDist, min( rad * 0.01f, 6.0f ),
								NdotV, dynF0, dynA, dynEnergyComp, dynF90 );
#else
							FPlus_AccumValveDirect( s, L, lCol, reflV, bDoSpec, bDoRim, false, totalLight, specAccum, rimDirectAccum );
#endif
						}
						totalLight += s.albedo * ambAux.rgb * ( falloff * 0.25f );
					}
				}
			}
		}
	}

#ifdef FPLUS_ENABLE_ENGINE_LIGHTS
	// 4b. Engine Static BSP Local Lights (POINT / SPOT from studio LightState, slots 12..15 = c112..c127)
	// Restores authentic indoor corridor bulbs & lamps on Vortigaunt, Alyx, Combine & viewmodels!
	[branch]
	if ( iEngLights > 0 )
	{
		[unroll]
		for ( int k = 0; k < 4; ++k )
		{
			[branch]
			if ( k < iEngLights )
			{
				const int eb = ( 12 + k ) * 4;
				const float4 ePosRad = g_vecLights[ eb + 0 ];
				const float3 toE = ePosRad.xyz - s.worldPos;
				const float eDist2 = dot( toE, toE );
				const float eRad = max( ePosRad.w, 1.0f );

				[branch]
				if ( eDist2 < eRad * eRad && eDist2 > 1e-4f )
				{
					const float eInvDist = rsqrt( eDist2 );
					const float eDist = eDist2 * eInvDist;
					const float3 eL = toE * eInvDist;

					const float4 eColFall   = g_vecLights[ eb + 1 ];
					const float4 eAttenPhi  = g_vecLights[ eb + 2 ];
					const float4 eSpotTheta = g_vecLights[ eb + 3 ];

					float eCone = 1.0f;
					if ( eSpotTheta.w > -1.5f )
					{
						const float eSpotDot = dot( eSpotTheta.xyz, eL );
						const float eSpotLin = saturate( ( eSpotDot - eAttenPhi.w ) / max( eSpotTheta.w - eAttenPhi.w, 1e-4f ) );
						eCone = pow( max( eSpotLin, 1e-4f ), max( eColFall.w, 0.01f ) ) * ( ( eSpotDot > eAttenPhi.w ) ? 1.0f : 0.0f );
					}

					if ( eCone > 0.001f )
					{
						const float eAtten = eCone / max( dot( eAttenPhi.xyz, float3( 1.0f, eDist, eDist2 ) ), 1e-4f );
						const float3 eCol = min( eColFall.rgb * eAtten, 16.0f );
#if SHADING_MODE == 2
						totalLight += FPlus_ShadeDynamicLightFastPBR( s, eL, eCol, eInvDist, 2.0f,
							NdotV, dynF0, dynA, dynEnergyComp, dynF90 );
#else
						FPlus_AccumValveDirect( s, eL, eCol, reflV, bDoSpec, bDoRim, true, totalLight, specAccum, rimDirectAccum );
#endif
					}
				}
			}
		}
	}
#endif

#if SHADING_MODE <= 1
	// Authentic Valve skin_ps20b.fxc:341-355 Phong + Rim combination:
	// Fold shadowed direct-light rim via max() (never double-adds light) + upward-only ambient rim (saturate(N.z))!
	float3 specFinal = specAccum * ( phongFresnel * s.phongBoost * s.phongMask );
	if ( bDoRim )
	{
		const float fRimMultiply = s.rimMask * fRimFresnel;
		specFinal = max( specFinal, rimDirectAccum * ( fRimMultiply * s.rimTint ) );
		specFinal += ( indirectIrrad * s.rimBoost ) * s.rimTint * saturate( fRimMultiply * s.N.z );
	}
	totalLight += specFinal * s.phongSpecTint;
#endif

	return ( totalLight >= 0.0f ) ? min( totalLight, 64.0f ) : 0.0f;
}

//-----------------------------------------------------------------------------
// Post-Loop Authentic Valve Envmap / Dual ToD PCC + Cascade Debug Helper
//-----------------------------------------------------------------------------
float3 FPlus_EvaluateEnvAndDebug(
	FPlusSurface_t s, float3 geomN, float3 litColor, float3 indirectIrrad, int csmCascadeIdx,
	float envmapMask, float3 envmapTint, float envmapContrast, float envmapSaturation,
	float envmapFresnel, bool bBrushFresnelRefl, bool bHasEnvmap, bool bParallax,
	float3 cubemapOrigin, float4 obb1, float4 obb2, float4 obb3, float todBlendOverride )
{
	const float NdotV = max( dot( s.N, s.V ), 1e-3f );

	[branch]
	if ( g_vecRainMapParams.w < 0.5f )
	{
		const float envScaleMul = ( g_vecValveScaleFlags.w > 0.5f ) ? 1.0f : g_vecPCCParams.w;
#if SHADING_MODE == 2
		const float mip = saturate( s.roughness ) * g_vecPCCParams.y;
		float3 envCol = FPlus_SampleToDPCC( s.worldPos, s.N, s.V, mip,
			bParallax, cubemapOrigin, obb1, obb2, obb3, todBlendOverride ) * envScaleMul;
		const float stormWetDamp = lerp( 1.0f, 0.5f, saturate( g_vecWeatherParams.y * 0.65f + g_vecWeatherParams.x * 0.45f ) );
		envCol = min( envCol * stormWetDamp, 12.0f );
		envCol = max( envCol, indirectIrrad * ( 0.2f * s.metalness ) );
		const float2 dfg = EnvBRDFApprox( NdotV, s.roughness );
		const float3 F0 = lerp( s.dielectricF0.xxx, s.albedo, s.metalness );
		const float roughDamp = lerp( 1.0f, 1.0f - s.roughness * 0.65f, 1.0f - s.metalness );
		const float F90 = saturate( dot( F0, float3( 16.666f, 16.666f, 16.666f ) ) ) * roughDamp;
		const float3 kS_ibl = F0 * dfg.x + F90 * dfg.y;
		const float specOcc = ComputeSpecularOcclusion( NdotV, s.ao, s.roughness );
		const float horizonVis = saturate( 1.0f + 1.2f * dot( reflect( -s.V, s.N ), geomN ) );
		const float horizonOcc = horizonVis * horizonVis;
		const float Ess = max( dfg.x + dfg.y, 1e-3f );
		const float3 energyComp = 1.0f + F0 * ( ( 1.0f - Ess ) / Ess );
		litColor += min( envCol * kS_ibl * energyComp * ( specOcc * horizonOcc ), 16.0f );
#else
		const float effEnvMask = max( bHasEnvmap ? envmapMask : 0.0f, s.wetEnvBoost );
		if ( effEnvMask > 0.001f )
		{
			float3 envCol = FPlus_SampleToDPCC( s.worldPos, s.N, s.V, 0.0f,
				bParallax, cubemapOrigin, obb1, obb2, obb3, todBlendOverride );
			envCol *= envmapTint * effEnvMask * envScaleMul;
			envCol = lerp( envCol, envCol * envCol, saturate( envmapContrast ) );
			const float envLum = dot( envCol, float3( 0.299f, 0.587f, 0.114f ) );
			envCol = lerp( envLum.xxx, envCol, saturate( envmapSaturation ) );
			if ( bBrushFresnelRefl )
			{
				// Exact Valve LightmappedGeneric $fresnelreflection (default 1.0 = flat, <1.0 = Fresnel!)
				const float f5 = pow( max( 1.0f - NdotV, 1e-5f ), 5.0f );
				const float fres = f5 * ( 1.0f - envmapFresnel ) + envmapFresnel;
				envCol *= fres;
			}
			else if ( envmapFresnel > 0.001f )
			{
				const float fres = FPlus_SourceFresnel( NdotV, s.fresnelRanges );
				envCol *= lerp( 1.0f, fres, saturate( envmapFresnel ) );
			}
			litColor += envCol;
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
// Exact Valve Source Output (TONEMAP_SCALE_LINEAR + Exact Engine Fog — ZERO fake crush!)
//-----------------------------------------------------------------------------
float4 FPlus_FinalizeBaseOutput( float3 litColor, float outAlpha, float fogFactor, int iPixelFogType )
{
	const float3 safeCol = ( litColor >= 0.0f ) ? min( litColor, 64.0f ) : 0.0f;
	return FinalOutput( float4( safeCol, outAlpha ), fogFactor, iPixelFogType, TONEMAP_SCALE_LINEAR );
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
#if SHADING_MODE == 2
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
