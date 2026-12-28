// Source fixed-step visual fixture, used only in the isolated test mod.
::probeRoot <- Entities.FindByClassname(null, "player").EyePosition() + Vector(-115.91,31.06,6)
::probeAxis <- Vector(0.258819,0.965926,0)
::StartMaskTest <- function( modelPath, speed ) {
 local probe = SpawnEntityFromTable("prop_dynamic_override", {
  model=modelPath, origin=probeRoot, solid=0, targetname="mdn_temporal_target", disableshadows=1
 })
 if (probe == null) { printl("Mask probe failed");return; }
 local started=Time();
 probe.SetContextThink("aa_motion",function(entity) {
   local t=Time()-started
   local s = sin(t*speed)
   probe.SetAbsOrigin(probeRoot+probeAxis*(68.0*s))
   return 0.014
 },0.01)
 printl("Moving probe active")
}
::aaDrum <- function() { StartMaskTest("models/props_c17/oildrum001.mdl",1.2) }
::aaWire <- function() { StartMaskTest("models/props_wasteland/interior_fence002b.mdl",0.66) }
::aaPerson <- function() { StartMaskTest("models/humans/group01/male_04.mdl",1.2) }
