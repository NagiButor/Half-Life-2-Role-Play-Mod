// HL2RPM: physically based materials for the deferred renderer - what a stock material is made
// of (see hl2rpm_pbr.h)

#include "deferred_includes.h"
#include "hl2rpm_pbr.h"
#include "tier1/fmtstr.h"

#include "tier0/memdbgon.h"

static ConVar r_deferred_pbr_list( "r_deferred_pbr_list", "", 0,
	"Dev: print the roughness / metalness / specular level given to the materials whose name holds this text, as they load (* = all)" );

bool PBR_ShouldReport( const char *pszMaterialName )
{
	const char *pszFilter = r_deferred_pbr_list.GetString();
	if ( !pszFilter || !pszFilter[0] || !pszMaterialName )
		return false;
	return pszFilter[0] == '*' || V_stristr( pszMaterialName, pszFilter ) != NULL;
}

struct pbrSurface_t
{
	float flRoughness;
	float flMetalness;
	float flSpecular;
};

struct pbrKeyword_t
{
	const char *pszKey;
	pbrSurface_t surface;
};

// Metals of the stock games are painted, rusty, dusty: half a metal. What is left bare
// (chrome, pipes, weapons) is said by name.
#define PBR_METAL_PAINTED	{ 0.36f, 0.42f, 1.0f }
#define PBR_METAL_BARE		{ 0.28f, 0.88f, 1.0f }
#define PBR_METAL_RUSTY		{ 0.72f, 0.22f, 1.0f }
#define PBR_GLASS			{ 0.10f, 0.00f, 1.3f }
#define PBR_TILE			{ 0.24f, 0.00f, 1.3f }
#define PBR_WOOD			{ 0.66f, 0.00f, 0.9f }
#define PBR_WOOD_FINISHED	{ 0.38f, 0.00f, 1.1f }
// (masonry: matte - with 0.8 and the full reflectance of 4 % brick and plaster looked like glazed clay)
#define PBR_MASONRY			{ 0.86f, 0.00f, 0.78f }
#define PBR_ASPHALT			{ 0.80f, 0.00f, 0.9f }
#define PBR_GROUND			{ 0.90f, 0.00f, 0.45f }
#define PBR_MUD				{ 0.62f, 0.00f, 1.1f }
#define PBR_PLASTIC			{ 0.48f, 0.00f, 1.0f }
#define PBR_RUBBER			{ 0.85f, 0.00f, 0.8f }
#define PBR_PAPER			{ 0.92f, 0.00f, 0.8f }
#define PBR_CLOTH			{ 0.96f, 0.00f, 0.4f }
#define PBR_FLESH			{ 0.58f, 0.00f, 0.8f }
#define PBR_WET				{ 0.15f, 0.00f, 1.0f }
#define PBR_LEAVES			{ 0.80f, 0.00f, 0.3f }

// $surfaceprop: the first key the name starts with or holds (see the flag)
static const pbrKeyword_t s_SurfaceProps[] =
{
	{ "combine_glass",		PBR_GLASS },
	{ "glass",				PBR_GLASS },
	{ "ice",				{ 0.18f, 0.0f, 1.0f } },
	{ "ceiling_tile",		PBR_MASONRY },
	{ "tile",				PBR_TILE },
	{ "porcelain",			{ 0.25f, 0.0f, 1.3f } },
	{ "pottery",			{ 0.40f, 0.0f, 1.1f } },
	{ "combine_metal",		{ 0.34f, 0.60f, 1.0f } },
	{ "slipperymetal",		{ 0.26f, 0.85f, 1.0f } },
	{ "solidmetal",			{ 0.36f, 0.68f, 1.0f } },
	{ "metalvehicle",		{ 0.34f, 0.50f, 1.0f } },
	{ "metalgrate",			PBR_METAL_BARE },
	{ "metalvent",			{ 0.36f, 0.65f, 1.0f } },
	{ "chainlink",			PBR_METAL_BARE },
	{ "chain",				PBR_METAL_BARE },
	{ "crowbar",			PBR_METAL_BARE },
	{ "weapon",				{ 0.34f, 0.55f, 1.0f } },
	{ "popcan",				{ 0.35f, 0.80f, 1.0f } },
	{ "metal",				PBR_METAL_PAINTED },
	{ "canister",			PBR_METAL_PAINTED },
	{ "paintcan",			PBR_METAL_PAINTED },
	{ "grenade",			PBR_METAL_PAINTED },
	{ "gunship",			{ 0.48f, 0.35f, 1.0f } },
	{ "strider",			{ 0.50f, 0.30f, 1.0f } },
	{ "roller",				PBR_METAL_PAINTED },
	{ "computer",			{ 0.45f, 0.15f, 1.0f } },
	{ "wood_furniture",		PBR_WOOD_FINISHED },
	{ "wood",				PBR_WOOD },
	{ "asphalt",			PBR_ASPHALT },
	{ "concrete",			PBR_MASONRY },
	{ "brick",				PBR_MASONRY },
	{ "plaster",			PBR_MASONRY },
	{ "boulder",			PBR_MASONRY },
	{ "baserock",			PBR_MASONRY },
	{ "rock",				PBR_MASONRY },
	{ "gravel",				PBR_GROUND },
	{ "mud",				PBR_MUD },
	{ "slime",				{ 0.30f, 0.0f, 1.0f } },
	{ "snow",				{ 0.70f, 0.0f, 1.0f } },
	{ "dirt",				PBR_GROUND },
	{ "grass",				PBR_GROUND },
	{ "sand",				PBR_GROUND },
	{ "foliage",			PBR_LEAVES },
	{ "plastic",			PBR_PLASTIC },
	{ "rubber",				PBR_RUBBER },
	{ "tire",				PBR_RUBBER },
	{ "cardboard",			PBR_PAPER },
	{ "paper",				PBR_PAPER },
	{ "carpet",				PBR_CLOTH },
	{ "watermelon",			{ 0.40f, 0.0f, 1.0f } },
	{ "flesh",				PBR_FLESH },
	{ "antlion",			{ 0.45f, 0.0f, 1.0f } },
	{ "puddle",				PBR_WET },
	{ "water",				PBR_WET },
	{ "wade",				PBR_WET },
};

// the folder and the name of the material (without "maps/<map>/" of the cubemap patches)
static const pbrKeyword_t s_Names[] =
{
	// (blued steel and polymer: with fixed Linear FP16 SSR + brighter room IBL, true gunmetal reads crisply in shade!)
	{ "models/weapons",		{ 0.34f, 0.55f, 1.0f } },
	// (leaves: thin cards with rough normals - a sharp reflection would sparkle)
	{ "foliage",			PBR_LEAVES },
	{ "detail/",			PBR_LEAVES },
	{ "leaf",				PBR_LEAVES },
	{ "leaves",				PBR_LEAVES },
	{ "bush",				PBR_LEAVES },
	{ "shrub",				PBR_LEAVES },
	{ "ivy",				PBR_LEAVES },
	{ "fern",				PBR_LEAVES },
	{ "weed",				PBR_LEAVES },
	{ "glass",				PBR_GLASS },
	{ "window",				PBR_GLASS },
	{ "chrome",				{ 0.18f, 1.00f, 1.0f } },
	{ "mirror",				{ 0.10f, 1.00f, 1.0f } },
	{ "rust",				PBR_METAL_RUSTY },
	{ "corrugated",			PBR_METAL_PAINTED },
	{ "metal",				PBR_METAL_PAINTED },
	{ "steel",				PBR_METAL_BARE },
	{ "copper",				PBR_METAL_BARE },
	{ "brass",				PBR_METAL_BARE },
	{ "alumin",				PBR_METAL_BARE },
	{ "pipe",				PBR_METAL_PAINTED },
	{ "girder",				PBR_METAL_PAINTED },
	{ "combine",			{ 0.34f, 0.58f, 1.0f } },
	{ "marble",				{ 0.25f, 0.0f, 1.3f } },
	{ "ceramic",			PBR_TILE },
	{ "lino",				{ 0.40f, 0.0f, 1.2f } },
	{ "tile",				PBR_TILE },
	{ "plywood",			PBR_WOOD },
	{ "wood",				PBR_WOOD },
	{ "plank",				PBR_WOOD },
	{ "crate",				PBR_WOOD },
	{ "asphalt",			PBR_ASPHALT },
	{ "road",				PBR_ASPHALT },
	{ "pavement",			PBR_ASPHALT },
	{ "cobble",				PBR_MASONRY },
	{ "concrete",			PBR_MASONRY },
	{ "cement",				PBR_MASONRY },
	{ "plaster",			PBR_MASONRY },
	{ "stucco",				PBR_MASONRY },
	{ "brick",				PBR_MASONRY },
	{ "stone",				PBR_MASONRY },
	{ "cliff",				PBR_MASONRY },
	{ "rock",				PBR_MASONRY },
	{ "gravel",				PBR_GROUND },
	{ "mud",				PBR_MUD },
	{ "snow",				{ 0.70f, 0.0f, 1.0f } },
	{ "sand",				PBR_GROUND },
	{ "dirt",				PBR_GROUND },
	{ "grass",				PBR_GROUND },
	{ "ground",				PBR_GROUND },
	{ "carpet",				PBR_CLOTH },
	{ "cloth",				PBR_CLOTH },
	{ "fabric",				PBR_CLOTH },
	{ "curtain",			PBR_CLOTH },
	{ "mattress",			PBR_CLOTH },
	{ "plastic",			PBR_PLASTIC },
	{ "vinyl",				PBR_PLASTIC },
	{ "rubber",				PBR_RUBBER },
	{ "tire",				PBR_RUBBER },
	{ "cardboard",			PBR_PAPER },
	{ "paper",				PBR_PAPER },
	{ "humans/",			PBR_FLESH },
	{ "characters/",		PBR_FLESH },
	{ "zombie",				PBR_FLESH },
	{ "headcrab",			{ 0.45f, 0.0f, 1.0f } },
	{ "antlion",			{ 0.45f, 0.0f, 1.0f } },
};

// HL2RPM: the characters - one surface of PBR_FLESH (0.58) for the face and the clothes and a
// metal of "combine" for the soldiers made every person look like a plastic figure. Their
// materials are a face (skin), hair and a sheet of clothes; by the name, in their own folders.
#define PBR_SKIN			{ 0.48f, 0.00f, 0.78f }
#define PBR_HAIR			{ 0.64f, 0.00f, 0.72f }
#define PBR_CLOTHES			{ 0.88f, 0.00f, 0.52f }
static const char *const s_pszCharacterFolders[] =
{
	"models/humans/", "models/citizens", "models/rebels", "models/alyx", "models/police", "models/metrocop",
	"models/combine_soldier", "models/combine_super_soldier", "models/combine_guard", "models/conceptbine",
	"models/kleiner", "models/eli", "models/mossman", "models/breen", "models/magnusson", "models/monk", "models/gman",
	"models/odessa", "models/barney", "models/vortigaunt", "models/zombie", "models/headcrab", "models/stalker",
	"models/charple", "models/lostcoast/fisherman", "models/player", "models/characters/", "models/hunter",
	"models/antlion", "models/dog", "models/advisor", "models/synth", "models/soldier_stripped",
	"models/weapons/c_arms", "models/weapons/v_hand",
};
static const pbrKeyword_t s_Characters[] =
{
	// (lenses: Kleiner's glasses)
	{ "glass",			PBR_GLASS },
	{ "eyeball",		{ 0.05f, 0.0f, 1.0f } },
	{ "teeth",			{ 0.24f, 0.0f, 1.0f } },
	{ "mouth",			{ 0.38f, 0.0f, 0.9f } },
	{ "tongue",			{ 0.38f, 0.0f, 0.9f } },
	// (wet, slimy - before "head")
	{ "headcrab",		{ 0.45f, 0.0f, 0.9f } },
	{ "blackcrab",		{ 0.40f, 0.0f, 0.9f } },
	{ "allinonebacup",	{ 0.45f, 0.0f, 0.9f } },
	{ "faceandhair",	PBR_SKIN },
	{ "hair",			PBR_HAIR },
	{ "face",			PBR_SKIN },
	{ "cylmap",			PBR_SKIN },
	{ "head",			PBR_SKIN },
	{ "skin",			PBR_SKIN },
	{ "eli_tex",		PBR_SKIN },
	{ "hand",			PBR_SKIN },
	{ "labcoat",		PBR_CLOTHES },
	// Phase 7: Matte ceramic-composite tactical armor for Combine Elite / Conceptbine & Soldiers (zero plastic chrome!)
	{ "conceptbine",	{ 0.56f, 0.14f, 0.88f } },
	{ "combine_elite",	{ 0.54f, 0.14f, 0.90f } },
	{ "combinesoldier",	{ 0.64f, 0.08f, 0.85f } },
	{ "metrocop",		{ 0.68f, 0.05f, 0.80f } },
	{ "manhack",		PBR_METAL_PAINTED },
	{ "briefcase",		{ 0.45f, 0.0f, 1.0f } },
	{ "clipboard",		PBR_PAPER },
	{ "zombie",			{ 0.70f, 0.0f, 0.7f } },
	{ "stalker",		{ 0.60f, 0.0f, 0.7f } },
	{ "charple",		{ 0.85f, 0.0f, 0.5f } },
	{ "vortigaunt",		{ 0.62f, 0.0f, 0.7f } },
	{ "vort",			{ 0.62f, 0.0f, 0.7f } },
	{ "antlion",		{ 0.45f, 0.0f, 1.0f } },
	{ "hunter",			{ 0.50f, 0.05f, 0.9f } },
	{ "dog",			{ 0.50f, 0.35f, 1.0f } },
	// the rest - the "sheets" of the clothes (shirts, coats, overalls)
	{ "",				PBR_CLOTHES },
};

static bool IsCharacterMaterial( const char *pszName )
{
	if ( !pszName )
		return false;
	for ( const char *pszFolder : s_pszCharacterFolders )
	{
		if ( !V_strnicmp( pszName, pszFolder, V_strlen( pszFolder ) ) )
			return true;
	}
	return false;
}

static bool FindKeyword( const pbrKeyword_t *pTable, int nCount, const char *pszText, pbrSurface_t &out )
{
	if ( !pszText || !pszText[0] )
		return false;
	for ( int i = 0; i < nCount; i++ )
	{
		if ( V_stristr( pszText, pTable[i].pszKey ) )
		{
			out = pTable[i].surface;
			return true;
		}
	}
	return false;
}

// "maps/<map>/concrete/..." -> "concrete/..."
static const char *StripMapPrefix( const char *pszName )
{
	if ( pszName && !V_strnicmp( pszName, "maps/", 5 ) )
	{
		const char *pszSlash = strchr( pszName + 5, '/' );
		if ( pszSlash )
			return pszSlash + 1;
	}
	return pszName;
}

static const char *StringParm( IMaterialVar **params, int i )
{
	if ( i < 0 || !params[i]->IsDefined() )
		return NULL;
	const char *psz = params[i]->GetStringValue();
	return ( psz && psz[0] ) ? psz : NULL;
}

static bool BoolParm( IMaterialVar **params, int i )
{
	return i >= 0 && params[i]->IsDefined() && params[i]->GetIntValue() != 0;
}

static pbrSurface_t Classify( const char *pszSurfaceProp, const char *pszName, bool bModel )
{
	// Phase 7: Matte realistic defaults (0.76 models / 0.84 brushes) kill 2004 glossy-plastic look on unannotated props!
	pbrSurface_t s = { bModel ? 0.76f : 0.84f, 0.0f, 0.85f };
	// the hands of the view models: gloves and sleeves, whatever the folder (models/weapons) says
	if ( pszName && ( V_stristr( pszName, "glove" ) || V_stristr( pszName, "sleeve" ) ) )
	{
		const pbrSurface_t glove = { 0.74f, 0.0f, 0.55f };
		return glove;
	}
	if ( pszName && ( V_stristr( pszName, "v_hand" ) || V_stristr( pszName, "c_arms" ) ) )
	{
		const pbrSurface_t skinHand = PBR_SKIN;
		return skinHand;
	}
	// a character: by the name of the material file alone (its folder - "headcrab_classic",
	// "combine_soldier" - says whose it is, not what)
	if ( IsCharacterMaterial( pszName ) )
	{
		const char *pszFile = V_strrchr( pszName, '/' );
		FindKeyword( s_Characters, ARRAYSIZE( s_Characters ), pszFile ? pszFile + 1 : pszName, s );
		return s;
	}
	if ( pszSurfaceProp && !V_strnicmp( pszSurfaceProp, "default", 7 ) )
		pszSurfaceProp = NULL;
	if ( !FindKeyword( s_SurfaceProps, ARRAYSIZE( s_SurfaceProps ), pszSurfaceProp, s ) )
		FindKeyword( s_Names, ARRAYSIZE( s_Names ), StripMapPrefix( pszName ), s );
	return s;
}

//-----------------------------------------------------------------------------
// The relief of the brush materials
//-----------------------------------------------------------------------------
// (a value that is no number - "r_deferred_pom scale" typed for r_deferred_pom_scale - read as 0 and
// turned the relief off for good: it was saved so. Such a value means "on".)
static void OnPOMChanged( IConVar *pVar, const char *pszOldValue, float flOldValue );
static ConVar r_deferred_pom( "r_deferred_pom", "1", FCVAR_ARCHIVE,
	"Parallax occlusion mapping: brick, stone and tile materials get a relief (the stones of a pavement overlap the gaps, the mortar sinks between the bricks); 0 = off. The depth: r_deferred_pom_scale",
	OnPOMChanged );
static void OnPOMChanged( IConVar *pVar, const char *pszOldValue, float flOldValue )
{
	const char *pszValue = r_deferred_pom.GetString();
	if ( pszValue[0] && !V_isdigit( pszValue[0] ) && pszValue[0] != '-' && pszValue[0] != '.' )
	{
		Msg( "r_deferred_pom is 0 or 1 (\"%s\" taken for 1); the depth of the relief is r_deferred_pom_scale\n", pszValue );
		r_deferred_pom.SetValue( 1 );
	}
}
static ConVar r_deferred_pom_scale( "r_deferred_pom_scale", "1.0", FCVAR_ARCHIVE,
	"Parallax occlusion mapping: scale of the depth of all reliefs", true, 0.0f, true, 4.0f );
static ConVar r_deferred_pom_distance( "r_deferred_pom_distance", "700", 0,
	"Parallax occlusion mapping: the distance at which the relief is gone (it fades over the far half)", true, 64.0f, true, 8192.0f );
static ConVar r_deferred_pom_occlusion( "r_deferred_pom_occlusion", "0.35", 0,
	"Parallax occlusion mapping: how much darker the bottom of a relief is (the mortar, the gaps between the stones)", true, 0.0f, true, 1.0f );

struct pbrRelief_t
{
	const char *pszKey;
	float flDepth;
};

// the depth of the relief in repeats of the texture (a wall texture repeats every ~128 units)
static const pbrRelief_t s_Reliefs[] =
{
	{ "cobble",		0.034f },
	{ "pavement",	0.026f },
	{ "rubble",		0.034f },
	{ "gravel",		0.030f },
	{ "rock",		0.032f },
	{ "cliff",		0.034f },
	{ "stone",		0.028f },
	{ "brick",		0.022f },
	{ "roof",		0.022f },
	{ "shingle",	0.022f },
	{ "plank",		0.016f },
	{ "wood",		0.012f },
	{ "crate",		0.012f },
	{ "tile",		0.012f },
	{ "concrete",	0.012f },
	{ "cement",		0.012f },
	{ "asphalt",	0.012f },
	{ "road",		0.012f },
	{ "plaster",	0.008f },
	{ "stucco",		0.010f },
	{ "dirt",		0.022f },
	{ "mud",		0.022f },
	{ "ground",		0.020f },
	{ "grass",		0.018f },
	{ "sand",		0.012f },
	{ "snow",		0.012f },
	{ "corrugated",	0.020f },
	{ "grate",		0.016f },
	{ "metal",		0.008f },
	{ "glass",		0.0f },
	{ "window",		0.0f },
	{ "water",		0.0f },
};

float PBR_GetReliefDepth( const char *pszMaterialName )
{
	const char *pszName = StripMapPrefix( pszMaterialName );
	if ( pszName )
	{
		for ( int i = 0; i < ARRAYSIZE( s_Reliefs ); i++ )
		{
			if ( V_stristr( pszName, s_Reliefs[i].pszKey ) )
				return s_Reliefs[i].flDepth;
		}
	}
	return 0.014f;
}

void PBR_GetReliefConstants( float flMaterialDepth, bool bReflectionView, float *pOut4 )
{
	pOut4[0] = pOut4[1] = pOut4[2] = pOut4[3] = 0.0f;
	// (the 3D skybox: its geometry is a 16th of its size - a repeat of a texture spans half a
	// house; a reflection view has no G-buffer pass of its own to shift the normals alike)
	if ( !r_deferred_pom.GetBool() || bReflectionView || flMaterialDepth <= 0.0f || GetDeferredExt()->GetZScale() > 1.5f )
		return;
	const float flEnd = r_deferred_pom_distance.GetFloat();
	const float flStart = flEnd * 0.5f;
	// (0.4 of what the table says. The table is depth as a game would exaggerate it; a stock
	// texture is 128 units a repeat, and 0.02 of that is mortar sunk 7 cm deep: at any angle the
	// bricks closed over it and their sides were stretched into fur. This is 2 - 3 cm; the march
	// takes more steps at a glancing angle, and the bottom of the relief is shaded.)
	pOut4[0] = flMaterialDepth * 0.4f * r_deferred_pom_scale.GetFloat();
	pOut4[1] = 1.0f / ( flEnd - flStart );
	pOut4[2] = flEnd / ( flEnd - flStart );
	pOut4[3] = r_deferred_pom_occlusion.GetFloat();
}

float PBR_GetReliefOcclusion()
{
	return r_deferred_pom_occlusion.GetFloat();
}

void PBR_GetTextureTransformRows( IMaterialVar **params, int iVar, float *pOut8 )
{
	static const float s_flIdentity[8] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
	V_memcpy( pOut8, s_flIdentity, sizeof( s_flIdentity ) );
	if ( iVar < 0 || !params[ iVar ]->IsDefined() || params[ iVar ]->GetType() != MATERIAL_VAR_TYPE_MATRIX )
		return;
	const VMatrix &mat = params[ iVar ]->GetMatrixValue();
	for ( int i = 0; i < 4; i++ )
	{
		pOut8[i] = mat[0][i];
		pOut8[4 + i] = mat[1][i];
	}
}

//-----------------------------------------------------------------------------
// Trees in the wind
//-----------------------------------------------------------------------------
static ConVar r_deferred_treesway( "r_deferred_treesway", "1", FCVAR_ARCHIVE,
	"Trees, bushes and grass move in the wind of the weather" );
static ConVar r_deferred_treesway_strength( "r_deferred_treesway_strength", "1.0", FCVAR_ARCHIVE,
	"Wind sway: how far the trees lean", true, 0.0f, true, 8.0f );
static ConVar r_deferred_treesway_speed( "r_deferred_treesway_speed", "1.0", 0,
	"Wind sway: how fast the trees swing", true, 0.0f, true, 8.0f );
static ConVar r_deferred_treesway_calm( "r_deferred_treesway_calm", "0.16", 0,
	"Wind sway: the part left on a day without wind", true, 0.0f, true, 2.0f );
static ConVar r_deferred_treesway_leaves( "r_deferred_treesway_leaves", "0.55", 0,
	"Wind sway: the shiver of the leaves (units)", true, 0.0f, true, 8.0f );
static ConVar r_deferred_treesway_branches( "r_deferred_treesway_branches", "6", 0,
	"Wind sway: how far the branches swing (units at 100 units out from the trunk in a strong wind); the trunk itself only leans a little", true, 0.0f, true, 64.0f );
static ConVar r_deferred_treesway_trunk( "r_deferred_treesway_trunk", "0.4", 0,
	"Wind sway: how far a trunk leans (units at 100 units of height in a strong wind)", true, 0.0f, true, 16.0f );

bool PBR_TreeSwayEnabled()
{
	return r_deferred_treesway.GetBool();
}

void PBR_SetTreeSwayConstants( IShaderDynamicAPI *pShaderAPI, int iMode, float *pFrameWind )
{
	// the wind of the weather: the slant of the rain (0 .. 0.5 of a unit sideways per unit down)
	const weatherData_t &w = GetDeferredExt()->GetWeatherData();
	float flWind[4] = { 0.12f, 0.05f, 0.0f, 0.0f };
	if ( w.bEnabled )
	{
		flWind[0] = w.vecWind.z * 2.0f;
		flWind[1] = w.vecWind.w * 2.0f;
	}
	if ( !r_deferred_treesway.GetBool() )
		flWind[0] = flWind[1] = 0.0f;
	// Use the same simulation time as rain and the weather field. Wall time
	// would move the silhouette on pause or while writing a demo frame.
	flWind[2] = w.bEnabled ? w.vecRainParams.w : pShaderAPI->CurrentTime();
	flWind[3] = ( iMode >= 2 && r_deferred_treesway.GetBool() ) ? r_deferred_treesway_leaves.GetFloat() : 0.0f;
	// (the trunk hardly moves - it only leans in a strong wind; what moves are the branches, the
	// more the farther out from the trunk: a material of leaves and branches, $treesway 2)
	const float flStrength = r_deferred_treesway_strength.GetFloat();
	const float flParams[4] = { r_deferred_treesway_trunk.GetFloat() * flStrength,
		r_deferred_treesway.GetBool() ? r_deferred_treesway_calm.GetFloat() : 0.0f,
		r_deferred_treesway_speed.GetFloat(), ( iMode >= 2 ) ? r_deferred_treesway_branches.GetFloat() * flStrength : 0.0f };
	pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_8, flWind );
	if ( pFrameWind )
		V_memcpy( pFrameWind, flWind, sizeof( flWind ) );
	pShaderAPI->SetVertexShaderConstant( VERTEX_SHADER_SHADER_SPECIFIC_CONST_9, flParams );
}

//-----------------------------------------------------------------------------
// Thin things the light shines through
//-----------------------------------------------------------------------------
static ConVar r_deferred_transmission( "r_deferred_transmission", "1.0", FCVAR_ARCHIVE,
	"Leaves, grass and cloth let the light through: they glow seen against the sun (0 = off)", true, 0.0f, true, 4.0f );
static ConVar r_deferred_transmission_power( "r_deferred_transmission_power", "3.0", 0,
	"Light through leaves: how narrow the glow about the direction of the sun", true, 0.5f, true, 32.0f );
static ConVar r_deferred_transmission_tint( "r_deferred_transmission_tint", "0.65", 0,
	"Light through leaves: how much of the leaf's own color the light takes on the way through", true, 0.0f, true, 1.0f );

// (the leaves are flagged in the sun's caster depth - shadowpass_ps30 - so the light comes through
// the leaves of a crown only, never through a wall or a roof shading a bush)
static ConVar r_deferred_foliage_light( "r_deferred_foliage_light", "0.7", FCVAR_ARCHIVE,
	"The sun through the leaves: the most of it that reaches a leaf in the shade of other leaves of its crown (0 = leaves shade like walls)", true, 0.0f, true, 1.0f );
static ConVar r_deferred_foliage_light_depth( "r_deferred_foliage_light_depth", "100", 0,
	"The sun through the leaves: the depth in a crown (units) over which the light halves", true, 1.0f, true, 1000.0f );

static ConVar r_deferred_transmission_glow( "r_deferred_transmission_glow", "2.0", 0,
	"Light through leaves: how bright a leaf the sun reaches glows seen against the sun (x r_deferred_transmission)", true, 0.0f, true, 8.0f );
static ConVar r_deferred_transmission_composite( "r_deferred_transmission_composite", "0.3", 0,
	"Light through leaves: the old boost of the composite (multiplies all of a leaf's light toward the sun) - its color only now", true, 0.0f, true, 1.0f );

void PBR_GetFoliageLightConstants( float *pOut4 )
{
	pOut4[0] = 1.0f / r_deferred_foliage_light_depth.GetFloat();
	pOut4[1] = r_deferred_transmission.GetFloat() > 0.0f ? r_deferred_foliage_light.GetFloat() : 0.0f;
	pOut4[2] = r_deferred_transmission.GetFloat() * r_deferred_transmission_glow.GetFloat();
	pOut4[3] = r_deferred_transmission_power.GetFloat();
}

void PBR_GetTransmissionConstants( float flMaterial, float *pTransmit4, float *pSunDir4 )
{
	pTransmit4[0] = pTransmit4[1] = pTransmit4[2] = pTransmit4[3] = 0.0f;
	pSunDir4[0] = pSunDir4[1] = pSunDir4[3] = 0.0f;
	pSunDir4[2] = 1.0f;
	pTransmit4[1] = r_deferred_transmission_power.GetFloat();
	const lightData_Global_t &light = GetDeferredExt()->GetLightData_Global();
	if ( flMaterial <= 0.0f || !light.bEnabled )
		return;
	// (the glow itself is the sun pass's now - lightingpass_global_ps30 adds the light through a leaf
	// to the light buffer; this boost only deepens its color toward the leaf's own)
	pTransmit4[0] = flMaterial * r_deferred_transmission.GetFloat() * 1.6f * r_deferred_transmission_composite.GetFloat();
	pTransmit4[2] = r_deferred_transmission_tint.GetFloat();
	pSunDir4[0] = light.vecLight.x;
	pSunDir4[1] = light.vecLight.y;
	pSunDir4[2] = light.vecLight.z;
}

void InitParmsPBR( const pbrParms_t &info, IMaterialVar **params, const char *pszMaterialName )
{
	const char *pszSurfaceProp = StringParm( params, info.iSurfaceProp );
	pbrSurface_t s = Classify( pszSurfaceProp, pszMaterialName, info.bModel );
	const bool bCharacter = IsCharacterMaterial( pszMaterialName );
	// (matte by nature - masonry, ground, cloth, paper: what its author said about reflections below
	// is about a few masked parts or a wet look, not about the whole surface)
	const bool bMatte = s.flRoughness >= 0.75f;

	// what the author said about its reflections: a cubemap and how strong (masked or not)
	const bool bBump = info.iBumpmap >= 0 && params[ info.iBumpmap ]->IsDefined();
	// ($normalmapalphaenvmapmask is a material flag: the parameter of that name stays empty)
	const bool bNormalAlphaMask = BoolParm( params, info.iNormalAlphaEnvmapMask )
		|| ( params[ FLAGS ]->GetIntValue() & MATERIAL_VAR_NORMALMAPALPHAENVMAPMASK ) != 0;
	bool bGlossMask = bBump && bNormalAlphaMask;
	if ( info.iEnvmap >= 0 && params[ info.iEnvmap ]->IsDefined() && !bCharacter )
	{
		float flTint[3] = { 1.0f, 1.0f, 1.0f };
		if ( info.iEnvmapTint >= 0 && params[ info.iEnvmapTint ]->IsDefined() )
			params[ info.iEnvmapTint ]->GetVecValue( flTint, 3 );
		const float flStrength = clamp( ( flTint[0] * 0.3f + flTint[1] * 0.59f + flTint[2] * 0.11f ) * 1.5f, 0.0f, 1.0f );
		// (the stock brick, concrete and plaster with a cubemap - a masked sheen, the wet look of a
		// rainy map - got a gloss of 0.45 all over and shone like glazed clay; their $envmap pass
		// still shows the masked parts)
		const float flGloss = bMatte ? 0.15f : 1.0f;
		// (a cubemap is mostly masked to a few parts - the glaze of a tile, the paint of a door - and
		// without a gloss mask the whole surface gets the gloss: not below 0.38 then, 0.3 for a metal;
		// a stock "full" envmap made doors, cardboard boxes, fridges and the APC roughness 0.2 with
		// 10 % reflectance - wet plastic. A non-metal mirrors 4-6 % from the front, not more.)
		const float flFloor = bGlossMask ? 0.2f : ( s.flMetalness > 0.3f ? 0.3f : 0.38f );
		s.flRoughness = MIN( s.flRoughness, Lerp( flGloss, s.flRoughness, MAX( 0.65f - 0.45f * flStrength, flFloor ) ) );
		s.flSpecular = MAX( s.flSpecular, Lerp( flGloss, s.flSpecular, MIN( 1.0f + 1.5f * flStrength, 1.4f ) ) );
	}

	// $phong of the models: the exponent is a roughness, the boost a specular level, the mask
	// the alpha of the bump map (unless it is the base texture's)
	if ( BoolParm( params, info.iPhong ) )
	{
		float flExp = ( info.iPhongExponent >= 0 && params[ info.iPhongExponent ]->IsDefined() ) ? params[ info.iPhongExponent ]->GetFloatValue() : 0.0f;
		if ( flExp <= 0.0f )
			flExp = 20.0f;
		// (Blinn-Phong n -> GGX: alpha^2 = 2 / ( n + 2 ), roughness = sqrt( alpha )); skin and the
		// clothes of characters never below 0.48 - their phong was a sheen tuned by a Fresnel warp
		s.flRoughness = MIN( s.flRoughness, clamp( powf( 2.0f / ( flExp + 2.0f ), 0.25f ), bCharacter ? 0.48f : 0.28f, 0.82f ) );
		const float flBoost = ( info.iPhongBoost >= 0 && params[ info.iPhongBoost ]->IsDefined() ) ? params[ info.iPhongBoost ]->GetFloatValue() : 1.0f;
		s.flSpecular = MAX( s.flSpecular, clamp( 0.75f + 0.18f * flBoost, 0.75f, bCharacter ? 0.95f : 1.30f ) );
		// Phase 7: Honor $phongalbedotint on metallic props/weapons (tinted specular = conductor!)
		if ( !bCharacter && BoolParm( params, info.iPhongAlbedoTint ) )
			s.flMetalness = MAX( s.flMetalness, 0.68f );
		if ( bBump && !BoolParm( params, info.iBaseAlphaPhongMask ) )
			bGlossMask = true;
	}

	// what the material says itself
	if ( info.iRoughness >= 0 && params[ info.iRoughness ]->IsDefined() && params[ info.iRoughness ]->GetFloatValue() >= 0.0f )
		s.flRoughness = params[ info.iRoughness ]->GetFloatValue();
	if ( info.iMetalness >= 0 && params[ info.iMetalness ]->IsDefined() && params[ info.iMetalness ]->GetFloatValue() >= 0.0f )
		s.flMetalness = params[ info.iMetalness ]->GetFloatValue();
	if ( info.iSpecular >= 0 && params[ info.iSpecular ]->IsDefined() && params[ info.iSpecular ]->GetFloatValue() >= 0.0f )
		s.flSpecular = params[ info.iSpecular ]->GetFloatValue();
	if ( info.iGlossMask >= 0 && params[ info.iGlossMask ]->IsDefined() )
		bGlossMask = bBump && params[ info.iGlossMask ]->GetIntValue() != 0;

	s.flRoughness = clamp( s.flRoughness, 0.0f, 1.0f );
	s.flMetalness = clamp( s.flMetalness, 0.0f, 1.0f );
	s.flSpecular = clamp( s.flSpecular, 0.0f, 4.0f );

	if ( info.iRoughness >= 0 )
		params[ info.iRoughness ]->SetFloatValue( s.flRoughness );
	if ( info.iMetalness >= 0 )
		params[ info.iMetalness ]->SetFloatValue( s.flMetalness );
	if ( info.iSpecular >= 0 )
		params[ info.iSpecular ]->SetFloatValue( s.flSpecular );
	if ( info.iGlossMask >= 0 )
		params[ info.iGlossMask ]->SetIntValue( bGlossMask ? 1 : 0 );

	// the gloss of the G-buffer (a material that sets it itself - $phong_exp - keeps it)
	if ( info.iGloss >= 0 && !params[ info.iGloss ]->IsDefined() )
		params[ info.iGloss ]->SetFloatValue( 1.0f - s.flRoughness );

	// the second texture of a blend: by its own name
	float flRoughness2 = s.flRoughness;
	if ( info.iGloss2 >= 0 )
	{
		if ( info.iRoughness2 >= 0 && params[ info.iRoughness2 ]->IsDefined() && params[ info.iRoughness2 ]->GetFloatValue() >= 0.0f )
			flRoughness2 = clamp( params[ info.iRoughness2 ]->GetFloatValue(), 0.0f, 1.0f );
		else
		{
			pbrSurface_t s2 = s;
			if ( FindKeyword( s_Names, ARRAYSIZE( s_Names ), StringParm( params, info.iBaseTexture2 ), s2 ) )
				flRoughness2 = s2.flRoughness;
		}
		if ( !params[ info.iGloss2 ]->IsDefined() )
			params[ info.iGloss2 ]->SetFloatValue( 1.0f - flRoughness2 );
	}

	// HL2RPM (Phase 2): auto-classify ShadingModel ID for 4-RT Full Deferred G-Buffer
	// (0=Default, 1=Foliage, 2=Skin, 3=Cloth, 4=Eye, 5=GlassFacade) unless explicitly authored.
	if ( info.iShadingModel >= 0 )
	{
		int iModel = -1;
		if ( params[ info.iShadingModel ]->IsDefined() )
			iModel = params[ info.iShadingModel ]->GetIntValue();

		if ( iModel < 0 || iModel > 7 )
		{
			iModel = 0; // SHADINGMODEL_DEFAULT
			const float flTransmit = ( info.iTransmission >= 0 && params[ info.iTransmission ]->IsDefined() )
				? params[ info.iTransmission ]->GetFloatValue() : 0.0f;
			const bool bGlassFacade = info.iGlassMask >= 0 && BoolParm( params, info.iGlassMask );
			const char *pszClean = StripMapPrefix( pszMaterialName );

			if ( bGlassFacade )
			{
				iModel = 5; // SHADINGMODEL_GLASS_FACADE
			}
			else if ( flTransmit > 0.05f ||
				( pszSurfaceProp && V_stristr( pszSurfaceProp, "foliage" ) ) ||
				( pszClean && ( V_stristr( pszClean, "foliage" ) || V_stristr( pszClean, "detail/" ) ||
					V_stristr( pszClean, "leaf" ) || V_stristr( pszClean, "leaves" ) ||
					V_stristr( pszClean, "bush" ) || V_stristr( pszClean, "shrub" ) ||
					V_stristr( pszClean, "ivy" ) || V_stristr( pszClean, "fern" ) || V_stristr( pszClean, "weed" ) ) ) )
			{
				iModel = 1; // SHADINGMODEL_FOLIAGE
			}
			else if ( bCharacter && pszMaterialName )
			{
				const char *pszFile = V_strrchr( pszMaterialName, '/' );
				const char *pszLeaf = pszFile ? pszFile + 1 : pszMaterialName;
				// Phase 7 fix: alyx_faceandhair contains "hair" -> check faceandhair explicitly BEFORE excluding hair!
				const bool bFaceAndHair = V_stristr( pszLeaf, "faceandhair" ) != NULL;
				const bool bBareHand = ( V_stristr( pszLeaf, "hand" ) || V_stristr( pszMaterialName, "c_arms" ) )
					&& !V_stristr( pszLeaf, "glove" ) && !V_stristr( pszLeaf, "sleeve" );
				if ( bFaceAndHair || bBareHand ||
					( ( V_stristr( pszLeaf, "face" ) || V_stristr( pszLeaf, "cylmap" ) ||
					V_stristr( pszLeaf, "head" ) || V_stristr( pszLeaf, "skin" ) ||
					V_stristr( pszLeaf, "eli_tex" ) ) &&
					!V_stristr( pszLeaf, "headcrab" ) && !V_stristr( pszLeaf, "hair" ) &&
					!V_stristr( pszLeaf, "glass" ) && !V_stristr( pszLeaf, "eyeball" ) ) )
				{
					iModel = 2; // SHADINGMODEL_SKIN
				}
				else if ( s.flRoughness >= 0.82f && s.flMetalness < 0.05f )
				{
					iModel = 3; // SHADINGMODEL_CLOTH
				}
			}
			else if ( s.flRoughness >= 0.88f && s.flMetalness < 0.05f &&
				( ( pszSurfaceProp && V_stristr( pszSurfaceProp, "carpet" ) ) ||
				  ( pszClean && ( V_stristr( pszClean, "cloth" ) || V_stristr( pszClean, "fabric" ) ||
					V_stristr( pszClean, "curtain" ) || V_stristr( pszClean, "carpet" ) || V_stristr( pszClean, "mattress" ) ) ) ) )
			{
				iModel = 3; // SHADINGMODEL_CLOTH
			}
			params[ info.iShadingModel ]->SetIntValue( iModel );
		}
	}

	if ( PBR_ShouldReport( pszMaterialName ) )
	{
		Msg( "[pbr] %s (%s%s): roughness %.2f%s, metalness %.2f, specular %.2f%s\n", pszMaterialName,
			pszSurfaceProp ? pszSurfaceProp : "no surfaceprop", info.bModel ? ", model" : "",
			s.flRoughness, ( info.iGloss2 >= 0 && flRoughness2 != s.flRoughness ) ? CFmtStr( " / %.2f", flRoughness2 ).Access() : "",
			s.flMetalness, s.flSpecular, bGlossMask ? ", gloss mask in the bump map's alpha" : "" );
	}
}
