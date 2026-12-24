#ifndef DEFPASS_GBUFFER_H
#define DEFPASS_GBUFFER_H

class CDeferredPerMaterialContextData;

struct defParms_gBuffer
{
	defParms_gBuffer()
	{
		Q_memset( this, 0xFF, sizeof( defParms_gBuffer ) );

		bModel = false;
		bDepthBias = false;
	};

	// textures
	int iAlbedo;
	int iAlbedo2;
	int iAlbedo3;
	int iAlbedo4;
	int iAlbedoHD;
	int iAlbedo2HD;

	int iBumpmap;
	int iBumpmap2;
	int iBumpMask;
	int iBumpTransform;
	int iBumpTransform2;
	int iBumpmap3;
	int iBumpmap4;
	int iPhongmap;
	int iPhongExpTex;	// HL2RPM (Phase 7): legacy Source $phongexponenttexture (Blinn-Phong n/150 -> GGX!)
	int iAgedPaint;
	int iGeneratedAO;
	int iGeneratedMetal;
	int iMRAO2;
	int iMRAO;			// HL2RPM (Phase 2): packed R=AO, G=Roughness, B=Metalness
	int iBlendmodulate;
	int iBlendmodulate2;
	int iBlendmodulate3;
	int iDetail;
	int iDetailScale;
	int iDetailBlendFactor;
	int iDetailBlendMode;

	// PBR material properties written to 4-RT G-Buffer
	int iMetalness;
	int iSpecular;
	int iTransmission;
	int iGlassMask;
	int iShadingModel;
	int iBaseAlphaEnvmapMask;
	int iBaseAlphaPhongMask;

	// Emissive ($selfillum -> RT3.a HDR intensity)
	int iSelfIllumTint;
	int iSelfIllumMask;
	int iSelfIllumMaskInEnvmapAlpha;
	int iEnvmapMask;

	// control
	int iAlphatestRef;
	int iLitface;
	int iPhongExp;		// HL2RPM (PBR): the gloss of the surface, 0 .. 1 (hl2rpm_pbr.h)
	int iPhongExp2;
	int iGlossMask;		// HL2RPM (PBR): the alpha of the bump map scales it
	int iSSBump;
	int iNoPuddle;
	int iDaylight;
	int iDetailProp;
	// HL2RPM: the relief of a brush material (hl2rpm_pom_fxc.h), the wind in a tree (hl2rpm_sway_fxc.h)
	int iPomHeightmap;
	int iPomScale;
	// HL2RPM: the relief of the second layer of a blend, and whether it is made of $basetexture2
	// (then on its $basetexturetransform2)
	int iPomHeightmap2;
	int iPomTextureRelief2;
	int iBaseTransform2;
	int iTreeSway;

	// blending
	int iBlendmodulateTransform;
	int iBlendmodulateTransform2;
	int iBlendmodulateTransform3;
	int iMultiblend;

	// config
	bool bModel;
	bool bDepthBias;
};


void InitParmsGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params );
void InitPassGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params );
void DrawPassGBuffer( const defParms_gBuffer &info, CBaseVSShader *pShader, IMaterialVar **params,
	IShaderShadow* pShaderShadow, IShaderDynamicAPI* pShaderAPI,
	VertexCompressionType_t vertexCompression, CDeferredPerMaterialContextData *pDeferredContext );


#endif
