// Test fixture. meridian.py copies this into the isolated game only.
::MeridianWire <- function(speed, repeatSlide = false)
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
    local crossed = false
    fence.SetContextThink("mdn_slide", function(entity) {
        local travel = Time() - began
        if (repeatSlide)
        {
            // Triangle wave over a full forward/back cycle. Reuse the
            // same entity to keep streaming/spawn out of timed frames.
            if (!crossed && travel >= 0.84)
            {
                crossed = true
                printl("[wire-perf] crossed " + speed)
            }
            local phase = travel - 3.36 * floor(travel / 3.36)
            travel = phase > 1.68 ? 3.36 - phase : phase
        }
        fence.SetAbsOrigin(start + Vector(0, speed * travel, 0))
        return 0.014
    }, 0.01)
}
