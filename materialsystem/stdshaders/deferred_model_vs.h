// Movable models receive sunlight in the shadowed lighting pass.
// Directional sources in the studio-light list would duplicate it here.
float3 DeferredModelLighting( float3 worldPos, float3 worldNormal, bool halfLambert )
{
	float3 irradiance = AmbientLight( worldNormal );
	for ( int i = 0; i < g_nLightCount; ++i )
	{
		if ( cLightInfo[i].color.w < 0.5f )
			irradiance += DoLightInternal( worldPos, worldNormal, i, halfLambert );
	}
	return irradiance;
}
