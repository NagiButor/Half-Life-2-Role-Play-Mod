#pragma once

// The automatic pbr/<base>_delit companion belongs to a specific texture.
// Proxies and the viewmodel suit can swap $basetexture without rebuilding
// the material. Choose again when rebuilding its cached draw commands.
// Explicit HD packs with other naming conventions keep their precedence.
inline int DeferredAlbedoSlot( IMaterialVar **params, int base, int alternate )
{
	if ( !PARM_TEX( alternate ) )
		return base;
	if ( !PARM_TEX( base ) )
		return alternate;

	ITexture *alt = params[alternate]->GetTextureValue();
	if ( !alt || alt->IsError() )
		return base;
	const char *path = alt->GetName();
	if ( !path || ( V_strnicmp( path, "pbr/", 4 ) && V_strnicmp( path, "pbr\\", 4 ) ) )
		return alternate;
	path += 4;
	const int n = V_strlen( path ) - 6;
	if ( n <= 0 || V_stricmp( path + n, "_delit" ) )
		return alternate;
	ITexture *src = params[base]->GetTextureValue();
	const char *source = src ? src->GetName() : NULL;
	if ( !source || V_strnicmp( source, path, n ) || source[n] )
		return base;
	return alternate;
}
