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


// The camera and the actor's root stay fixed during the first four shots.
// Drive one cycle in the same time on both sides of an A/B comparison.
::aaPose <- function( sequence, lane = 0, repeat = false ) {
 local origin = probeRoot + Vector(0,0,-52) + probeAxis * (42.0 * lane)
 local actor = SpawnEntityFromTable("prop_dynamic_override", {
  model="models/humans/group01/male_04.mdl", origin=origin, angles="0 -15 0",
  solid=0, targetname="mdn_temporal_target", disableshadows=1, DefaultAnim=sequence
 })
 if (actor == null) { printl("Pose probe failed"); return; }
 local index = actor.LookupSequence(sequence)
 if (index < 0) { printl("Pose sequence missing"); return; }
 actor.SetSequence(index)
 actor.SetPlaybackRate(0.0)
 local start = Time()
 actor.SetContextThink("aa_pose", function(entity) {
  actor.SetPlaybackRate(0.0)
  local fraction = (Time() - start - 0.15) / 1.65
  if (repeat && fraction > 1.0) fraction -= floor(fraction)
  actor.SetCycle(fraction < 0.0 ? 0.0 : (fraction > 0.998 ? 0.998 : fraction))
  return 0.014
 },0.0)
 printl("Pose probe " + sequence + " index " + index)
}
::aaRaise <- function() { aaPose("cheer1") }
::aaPunch <- function() { aaPose("arrestpunch") }
::aaCrew <- function() {
 for (local j = -2; j <= 2; ++j) aaPose("cheer1", j, true)
}