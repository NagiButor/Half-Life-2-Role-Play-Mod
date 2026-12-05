//========= HL2RPM (Phase 3) ==================================================//
//
// Unified Hierarchical Depth-Pyramid Screen-Space Reflections (hl2rpm_ssr_fxc.h)
// Shared by Unified 2-Tier IBL+SSR (hl2rpm_mirror_ps30) and DEFERRED_GLASS (deferred_glass_ps30).
//
// Depth Pyramid Atlas layout (_rt_hl2rpm_depth_mip, R32F conservative min non-sky depth):
//   atlasInfo = (wHalf, hHalf, atlasW, atlasH) where atlasW = wHalf + wQuarter, atlasH = hHalf
//   Mip 1 (W/2 x H/2): [0,       0,       wHalf,     hHalf    ]
//   Mip 2 (W/4 x H/4): [wHalf,   0,       wHalf/2,   hHalf/2  ]
//   Mip 3 (W/8 x H/8): [wHalf,   hHalf/2, wHalf/4,   hHalf/4  ]
//
//=============================================================================//

#ifndef HL2RPM_SSR_FXC_H
#define HL2RPM_SSR_FXC_H

#include "common_pbr_fxc.h"

// Fast Interleaved Gradient Noise (Jorge Jimenez 2014) - stable without TAA!
float SSR_IGN( float2 screenPx )
{
	return frac( 52.9829189f * frac( dot( screenPx, float2( 0.06711056f, 0.00583715f ) ) ) );
}

// Sample conservative min non-sky depth from the Depth Pyramid atlas (level 1 = half, 2 = quarter, 3 = eighth)
float SampleDepthPyramid( sampler sDepthMip, float2 uv, int level, float4 atlasInfo )
{
	const float wH = atlasInfo.x;
	const float hH = atlasInfo.y;
	const float invAW = 1.0f / max( atlasInfo.z, 1.0f );
	const float invAH = 1.0f / max( atlasInfo.w, 1.0f );
	const float wQ = floor( wH * 0.5f );
	const float hQ = floor( hH * 0.5f );

	float2 originPx, sizePx;
	if ( level <= 1 )
	{
		originPx = float2( 0.0f, 0.0f );
		sizePx = float2( wH, hH );
	}
	else if ( level == 2 )
	{
		originPx = float2( wH, 0.0f );
		sizePx = float2( wQ, hQ );
	}
	else
	{
		originPx = float2( wH, hQ );
		sizePx = float2( max( floor( wQ * 0.5f ), 1.0f ), max( floor( hQ * 0.5f ), 1.0f ) );
	}

	const float2 px = originPx + clamp( uv * sizePx, 0.5f, sizePx - 0.5f );
	return tex2Dlod( sDepthMip, float4( px.x * invAW, px.y * invAH, 0.0f, 0.0f ) ).x;
}

// Hierarchical Depth-Pyramid SSR Marcher (for Tier-2 glossy & deferred glass)
float3 TraceSSR_DepthPyramid(
	sampler sDepthFull, sampler sDepthMip, sampler sScene,
	float3 P, float3 R, float3 V,
	float3 camPos, float3 camFwd,
	float4 matW2S_0, float4 matW2S_1, float4 matW2S_3,
	float4 atlasInfo, float2 screenPx,
	int maxSteps, float baseStep, float thicknessScale, float flMaxHDR,
	out float outConf )
{
	outConf = 0.0f;

	// Only fade rays reflecting steeply back toward the camera (> ~72 deg down-tilt on horizontal floors)
	const float flCamFace = saturate( ( dot( R, V ) - 0.78f ) * ( 1.0f / 0.18f ) );
	const float flDirFade = 1.0f - flCamFace;
	if ( flDirFade < 0.01f )
		return 0.0f;

	const float4 P4 = float4( P, 1.0f );
	const float3 clipP = float3( dot( matW2S_0, P4 ), dot( matW2S_1, P4 ), dot( matW2S_3, P4 ) );
	const float3 clipR = float3( dot( matW2S_0.xyz, R ), dot( matW2S_1.xyz, R ), dot( matW2S_3.xyz, R ) );

	// Exact view-forward linear depth along ray: rayZ(t) = zP + zR * t (matches _rt_defProjDepth!)
	const float zP = dot( P - camPos, camFwd );
	const float zR = dot( R, camFwd );

	const float flJitter = SSR_IGN( screenPx );
	float tPrev = 0.0f;
	float stepSize = baseStep;
	float t = baseStep * ( 0.40f + 0.60f * flJitter );
	int mipLevel = 0;
	int maxMip = 2;

	[loop]
	for ( int i = 0; i < 32; i++ )
	{
		if ( i >= maxSteps )
			break;

		const float3 clip = clipP + clipR * t;
		if ( clip.z < 1.0f )
			break;

		const float2 uv = clip.xy / clip.z;
		if ( any( uv < 0.0f ) || any( uv > 1.0f ) )
			break;

		const float rayZ = zP + zR * t;
		const float mipD = ( mipLevel <= 0 )
			? tex2Dlod( sDepthFull, float4( uv, 0.0f, 0.0f ) ).x
			: SampleDepthPyramid( sDepthMip, uv, mipLevel, atlasInfo );

		// Exclude sky (<=0.1) and first-person viewmodel (<2.5)
		const bool bValidOcc = ( mipD > 2.5f );
		const float behind = rayZ - mipD;

		if ( bValidOcc && behind > 0.0f )
		{
			if ( mipLevel > 0 )
			{
				// Conservative Hi-Z candidate hit: step back & refine at finer mip without locking maxMip permanently at 0
				t = tPrev + ( t - tPrev ) * 0.5f;
				stepSize = max( stepSize * 0.5f, baseStep * 0.75f );
				mipLevel = ( mipLevel > 1 ) ? ( mipLevel - 1 ) : 0;
				continue;
			}

			// Crossing test handling both forward (zR >= 0) and camera-facing (zR < 0) reflected rays
			const float stepDZ = abs( ( t - tPrev ) * zR );
			const float flCrossMargin = ( 3.0f + rayZ * 0.012f ) * thicknessScale;
			const float prevRayZ = zP + zR * tPrev;
			const bool bCrossed = ( zR >= 0.0f ) ? ( prevRayZ < mipD + flCrossMargin ) : ( behind < flCrossMargin * 2.0f );
			if ( bCrossed && behind < stepDZ * 1.15f + flCrossMargin )
			{
				// 4-step binary refinement on Full-Res _rt_defProjDepth (handles BOTH zR >= 0 and camera-facing zR < 0 rays!)
				float a = tPrev;
				float b = t;
				float2 uvHit = uv;
				const bool bForwardRay = ( zR >= 0.0f );
				[unroll]
				for ( int k = 0; k < 4; k++ )
				{
					const float m = ( a + b ) * 0.5f;
					const float3 cm = clipP + clipR * m;
					const float2 uvm = cm.xy / max( cm.z, 1.0f );
					const float dm = tex2Dlod( sDepthFull, float4( uvm, 0.0f, 0.0f ) ).x;
					const float diffM = ( zP + zR * m ) - dm;
					const bool bMoveHi = bForwardRay ? ( dm > 2.5f && diffM > 0.0f ) : ( dm <= 2.5f || diffM < 0.0f );
					if ( bMoveHi )
					{
						b = m;
						if ( bForwardRay ) uvHit = uvm;
					}
					else
					{
						a = m;
						if ( !bForwardRay ) uvHit = uvm;
					}
				}
				const float tFinal = bForwardRay ? b : a;

				const float rayZf = zP + zR * tFinal;
				const float dFinal = tex2Dlod( sDepthFull, float4( uvHit, 0.0f, 0.0f ) ).x;
				const float behindFinal = rayZf - dFinal;
				const float flFinalThick = clamp( 5.0f + rayZf * 0.020f, 5.0f, 28.0f ) * thicknessScale + stepDZ * 0.12f;
				if ( dFinal > 2.5f && behindFinal > -3.0f && behindFinal < flFinalThick )
				{
					const float2 edge = min( uvHit, 1.0f - uvHit );
					const float edgeFade = smoothstep( 0.0f, 0.06f, edge.x ) * smoothstep( 0.0f, 0.06f, edge.y );
					const float distFade = saturate( 1.0f - (float)i / max( (float)maxSteps, 1.0f ) * 0.25f );
					outConf = edgeFade * distFade * flDirFade;
					const float3 hitCol = tex2Dlod( sScene, float4( uvHit, 0.0f, 0.0f ) ).rgb;
					return min( max( hitCol, 0.0f ), flMaxHDR.xxx );
				}
			}

			// Passed behind foreground object: step forward cleanly
			tPrev = t;
			stepSize = min( stepSize * 1.20f + 1.5f, 48.0f );
			t += stepSize;
			mipLevel = 0;
		}
		else
		{
			// Open space! Smooth bounded stride & gentle mip climb
			tPrev = t;
			stepSize = min( stepSize * 1.26f + 2.0f, 64.0f );
			t += stepSize;
			if ( mipLevel < maxMip && i >= 3 )
				mipLevel++;
		}
	}

	return 0.0f;
}

// Perspective-Exact Screen-Space Full-Res Mirror/Puddle SSR Marcher (Tier-1)
// Marches screen-space steps clipped cleanly to [0,1]^2 with exact rational-linear Z,
// true front-to-back crossing detection (eliminating Venetian-blind step-skipping stripes),
// and 6-step full-res binary refinement for crisp, continuous building reflections!
float3 TraceSSR_MirrorScreenSpace(
	sampler sDepthFull, sampler sScene, sampler sNormalsFull,
	float3 P, float3 R, float3 V,
	float3 camPos, float3 camFwd,
	float4 matW2S_0, float4 matW2S_1, float4 matW2S_3,
	float2 screenPx, int maxSteps, float flMaxHDR,
	out float outConf )
{
	outConf = 0.0f;

	// Keep horizontal puddles reflecting strongly even at steep camera down-tilt (fade only past ~73 deg)
	const float flCamFace = saturate( ( dot( R, V ) - 0.82f ) * ( 1.0f / 0.16f ) );
	const float flDirFade = 1.0f - flCamFace;
	if ( flDirFade < 0.01f )
		return 0.0f;

	const float4 P4 = float4( P, 1.0f );
	const float3 clip0 = float3( dot( matW2S_0, P4 ), dot( matW2S_1, P4 ), dot( matW2S_3, P4 ) );
	if ( clip0.z < 1.0f )
		return 0.0f;

	const float3 clipR = float3( dot( matW2S_0.xyz, R ), dot( matW2S_1.xyz, R ), dot( matW2S_3.xyz, R ) );

	// Trace up to 3500 world units (covers wide streets & plazas), clamped cleanly in front of the near plane
	float flMaxDist = 3500.0f;
	if ( clipR.z < -1e-4f )
	{
		const float tNear = ( 2.0f - clip0.z ) / clipR.z;
		if ( tNear <= 1.0f )
			return 0.0f;
		flMaxDist = min( flMaxDist, tNear );
	}

	const float3 clip1 = clip0 + clipR * flMaxDist;
	const float q0 = 1.0f / clip0.z;
	const float q1 = 1.0f / max( clip1.z, 1.0f );
	const float2 uv0 = clip0.xy * q0;
	const float2 uv1 = clip1.xy * q1;

	const float z0 = dot( P - camPos, camFwd );
	const float z1 = z0 + dot( R, camFwd ) * flMaxDist;
	const float zq0 = z0 * q0;
	const float zq1 = z1 * q1;

	// Clip 2D screen ray uv0 -> uv1 strictly to the visible viewport [0.001, 0.999]^2 so all steps stay on-screen!
	const float2 duv = uv1 - uv0;
	float sEnd = 1.0f;
	if ( duv.x > 1e-5f )       sEnd = min( sEnd, ( 0.999f - uv0.x ) / duv.x );
	else if ( duv.x < -1e-5f ) sEnd = min( sEnd, ( 0.001f - uv0.x ) / duv.x );
	if ( duv.y > 1e-5f )       sEnd = min( sEnd, ( 0.999f - uv0.y ) / duv.y );
	else if ( duv.y < -1e-5f ) sEnd = min( sEnd, ( 0.001f - uv0.y ) / duv.y );

	if ( sEnd <= 1e-4f )
		return 0.0f;

	const float fSteps = max( (float)maxSteps, 16.0f );
	const float invSteps = 1.0f / fSteps;
	const float flJit = ( SSR_IGN( screenPx ) - 0.5f ) * 0.15f;

	float sPrev = 0.0f;
	float prevRayZ = z0;
	bool bHit = false;
	float hitA = 0.0f;
	float hitB = 0.0f;
	float hitStepDZ = 16.0f;
	int hitStep = 0;
	bool bHitFwd = true;

	[loop]
	for ( int i = 1; i <= 48; i++ )
	{
		if ( i > maxSteps )
			break;

		// Slightly denser stepping near origin (pow 1.28) catches thin contact bases (curbs/feet/walls) without 20px gaps!
		const float uStep = saturate( ( (float)i + flJit ) * invSteps );
		const float s = sEnd * pow( max( uStep, 1e-4f ), 1.28f );
		const float2 uv = uv0 + duv * s;
		const float invW = lerp( q0, q1, s );
		const float rayZ = lerp( zq0, zq1, s ) / max( invW, 1e-6f );

		const float d = tex2Dlod( sDepthFull, float4( uv, 0.0f, 0.0f ) ).x;
		const float stepDZ = abs( rayZ - prevRayZ );
		const float behind = rayZ - d;
		// Crossing test handling both rays heading away (rayZ >= prevRayZ) and toward camera (rayZ < prevRayZ, e.g. vertical windows/mirrors)
		const float flCrossMargin = 2.0f + rayZ * 0.010f;
		const float flCoarseMaxThick = stepDZ * 1.15f + flCrossMargin;
		const bool bCrossed = ( rayZ >= prevRayZ ) ? ( prevRayZ < d + flCrossMargin ) : ( behind < flCrossMargin * 2.5f );

		if ( d > 2.5f && behind > ( ( i == 1 ) ? 0.5f : 0.0f ) && bCrossed && behind < flCoarseMaxThick )
		{
			bHit = true;
			hitA = sPrev;
			hitB = s;
			hitStepDZ = stepDZ;
			hitStep = i;
			bHitFwd = ( rayZ >= prevRayZ );
			break;
		}

		sPrev = s;
		prevRayZ = rayZ;
	}

	if ( !bHit )
		return 0.0f;

	// 6-step binary refinement (64x precision) on Full-Res _rt_defProjDepth (handles BOTH forward and camera-facing rays!)
	float a = hitA;
	float b = hitB;
	float2 uvHit = uv0 + duv * b;
	[unroll]
	for ( int k = 0; k < 6; k++ )
	{
		const float m = ( a + b ) * 0.5f;
		const float2 uvm = uv0 + duv * m;
		const float invWm = lerp( q0, q1, m );
		const float rayZm = lerp( zq0, zq1, m ) / max( invWm, 1e-6f );
		const float dm = tex2Dlod( sDepthFull, float4( uvm, 0.0f, 0.0f ) ).x;
		const float diffM = rayZm - dm;
		const bool bMoveHi = bHitFwd ? ( dm > 2.5f && diffM > 0.0f ) : ( dm <= 2.5f || diffM < 0.0f );
		if ( bMoveHi )
		{
			b = m;
			if ( bHitFwd ) uvHit = uvm;
		}
		else
		{
			a = m;
			if ( !bHitFwd ) uvHit = uvm;
		}
	}

	const float sFinal = bHitFwd ? b : a;
	const float invWf = lerp( q0, q1, sFinal );
	const float rayZf = lerp( zq0, zq1, sFinal ) / max( invWf, 1e-6f );
	const float dFinal = tex2Dlod( sDepthFull, float4( uvHit, 0.0f, 0.0f ) ).x;
	const float behindFinal = rayZf - dFinal;
	const float flFinalThick = clamp( 4.0f + rayZf * 0.018f, 4.0f, 30.0f ) + hitStepDZ * 0.10f;
	if ( dFinal <= 2.5f || behindFinal < -2.0f || behindFinal > flFinalThick )
		return 0.0f;

	// Reject backface hits (e.g., an upward reflected ray under a table hitting the sky-lit top face of the tabletop)
	const float3 nHit = DecodeOctNormal( tex2Dlod( sNormalsFull, float4( uvHit, 0.0f, 0.0f ) ).rg );
	const float flBackface = saturate( ( 0.25f - dot( R, nHit ) ) * ( 1.0f / 0.35f ) );
	if ( flBackface < 0.01f )
		return 0.0f;

	// Tight viewport border feather (4.5% top/bottom, 5% sides) so tilted-down cameras retain reflections
	// all the way until geometry actually leaves the top of the frame.
	const float2 edge = min( uvHit, 1.0f - uvHit );
	const float edgeFade = smoothstep( 0.0f, 0.05f, edge.x ) * smoothstep( 0.0f, 0.045f, edge.y );
	const float distFade = saturate( 1.0f - (float)hitStep / fSteps * 0.15f );
	outConf = edgeFade * distFade * flDirFade * flBackface;
	const float3 hitCol = tex2Dlod( sScene, float4( uvHit, 0.0f, 0.0f ) ).rgb;
	return min( max( hitCol, 0.0f ), flMaxHDR.xxx );
}

#endif // HL2RPM_SSR_FXC_H
