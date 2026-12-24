// 3 local VTF cubemaps. Hardware does the sRGB conversion. The weights
// change with the map clock and the continuous weather (even mid-blend).
samplerCUBE sArtA : register( s7 );
samplerCUBE sArtB : register( s8 );
samplerCUBE sArtStorm : register( s9 );
const float4 g_SkyArt : register( c35 );

float3 AuthoredRadiance( float3 dir )
{
	float4 uv = float4( dir, 0.0 );
	// Alpha is the linear multiplier on HDR faces, 1 on LDR faces.
	// The range and time weights are folded together at upload.
	float4 a = texCUBElod( sArtA, uv );
	float4 b = texCUBElod( sArtB, uv );
	float4 c = texCUBElod( sArtStorm, uv );
	return a.rgb * ( a.a * g_SkyArt.x ) + b.rgb * ( b.a * g_SkyArt.y )
		+ c.rgb * ( c.a * g_SkyArt.z );
}

// A negative W is a 32-square colour guide, never a background.
// Preserve the moving cloud's light/dark structure and celestial disks.
// The map contributes most strongly at the horizon.
float3 ApplyMapPalette( float3 dir, float3 sky, bool hdr )
{
	float3 guide = texCUBElod( sArtA, float4( dir, 0 ) ).rgb * g_SkyArt.x;
	if ( !hdr )
		guide /= 1.0 + guide;
	const float3 rec709 = float3( 0.2126, 0.7152, 0.0722 );
	float light = dot( max( sky, 0.0 ), rec709 );
	float reference = dot( guide, rec709 );
	float3 tint = clamp( ( guide + 0.043 ) / ( reference + 0.043 ), 0.28, 1.95 );
	float3 dynamicColor = lerp( sky, light.xxx, 0.45 ) * tint;
	float horizon = 1.0 - smoothstep( 0.02, 0.42, dir.z );
	float3 mapped = lerp( dynamicColor, guide, 0.28 + 0.52 * horizon );
	float3 legacy = lerp( sky, mapped, saturate( -g_SkyArt.w ) * ( 1.0 - smoothstep( 1.7, 4.0, light ) ) );
	// Keep local changes in cloud lighting, but anchor the broad-scale
	// luminance to the same HDR values as the installed panorama. Exempt
	// bright celestial discs from the cloud shoulder.
	float3 chroma = lerp( guide, dynamicColor * ( reference / ( light + 0.012 ) ), 0.48 - 0.30 * horizon );
	float response = hdr ? ( 0.12 + 1.42 * light / ( 0.98 + light ) ) : ( 0.26 + 1.28 * light );
	float3 shaped = chroma * lerp( response, 0.89, 0.45 * horizon );
	float mix = saturate( -g_SkyArt.w ) * ( 1.0 - smoothstep( 4.0, 9.0, light ) );
	return lerp( legacy, shaped, g_SkyArt.y * mix );
}
