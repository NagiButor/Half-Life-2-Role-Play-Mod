#include "cbase.h"
#include "filesystem.h"
#include "materialsystem/deferred_pose_motion.h"
#include "deferred/deferred_shared_common.h"

#include "tier0/memdbgon.h"


CSysModule *__g_pDeferredShaderModule = NULL;
static IDeferredExtension *__g_defExt = NULL;
static IDeferredPoseMotion *s_PoseMotion = NULL;
IDeferredPoseMotion *GetDeferredPoseMotion()
{
	return s_PoseMotion;
}

IDeferredExtension *GetDeferredExt()
{
	return __g_defExt;
}

bool ConnectDeferredExt()
{
	__g_pDeferredShaderModule = g_pFullFileSystem ? g_pFullFileSystem->LoadModule( "game_shader_dx9", "GAMEBIN", false ) : NULL;
	CreateInterfaceFn factory = __g_pDeferredShaderModule ? Sys_GetFactory( __g_pDeferredShaderModule ) : NULL;
	__g_defExt = factory ? reinterpret_cast<IDeferredExtension *>( factory( DEFERRED_EXTENSION_VERSION, NULL ) ) : NULL;
	s_PoseMotion = factory ? static_cast<IDeferredPoseMotion *>( factory( DEFERRED_POSE_INTERFACE, NULL ) ) : NULL;
	if ( !__g_defExt )
		Warning( "Unable to pull IDeferredExtension interface.\n" );

	return __g_defExt != NULL;
}

void ShutdownDeferredExt()
{
	s_PoseMotion = NULL;
	if ( !__g_defExt )
		return;

	__g_defExt->CommitLightData_Common( NULL );

	__g_defExt = NULL;

	if ( __g_pDeferredShaderModule && g_pFullFileSystem )
		g_pFullFileSystem->UnloadModule( __g_pDeferredShaderModule );
	__g_pDeferredShaderModule = NULL;
}
