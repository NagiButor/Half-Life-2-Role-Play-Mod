// Test fixture. meridian.py copies this into the isolated game only.
::MeridianWire <- function(speed)
{
    local player = Entities.FindByClassname(null, "player")
    local start = player.EyePosition() + Vector(-151, -speed * 0.84, -27)
    local fence = SpawnEntityFromTable("prop_dynamic_override", {
        model = "models/props_wasteland/interior_fence002b.mdl",
        origin = start,
        solid = 0,
        targetname = "mdn_wire",
        disableshadows = 1
    })
    if (fence == null)
        throw "Failed to spawn the moving fence"
    local began = Time()
    fence.SetContextThink("mdn_slide", function(entity) {
        fence.SetAbsOrigin(start + Vector(0, speed * (Time() - began), 0))
        return 0.014
    }, 0.01)
}
