# The Other Rail

A fitter is wearing a borrowed work number. Find Ilka under the tram
shelter at West Station or speak to Pali behind the Market barrier.
The siblings can each start the job. If you turn Ilka down, the regular
checkpoint conversation remains available and the tram pays nothing.

## Route checks

Use a different slot before committing to each outcome. Stand in sight
of the checkpoint camera and look for a flash, then break line of sight
before trying the opposite rail.

* Walk the rail away from the station first. A photograph on this side
  gives a hint. The photograph on the station rail costs one point with
  Civil Protection and sends Pali across. Entering the area, attracting
  the lens or disabling it before the shutter fires does not count.
* Ask the officer for permission with Rail crews at +3 or Speech at 30.
  At +2 and 29 both requests must be absent, regardless of general
  reputation. The camera comes back on as soon as Pali clears the island.
* Destroy the camera before accepting or during the job. Civil
  Protection drops by three. Revisit the square from the chemist and
  verify the lens stays out. No second penalty.
* Identify Pali to the officer. Withdraw at the confirmation prompt,
  then try again. A living officer must receive him in person before the
  eight tokens are paid. Check Civil Protection +2, Rail crews −2 and
  Residents −2. Leave and return to check the arrest holds. If the officer
  dies before handover Pali escapes, the crew remembers and no bounty
  is paid. Killing Pali fails the job.

## Car 412

Watch Pali clear the island, walk along the pavement and enter through
the steps at the headlamp end. Save while he is still crossing. Reload
and wait in the street until he reaches the controls. The cab choices
require the fitter there in person.

Check each reward separately. All three give Rail crews +1. Take six
tokens, let him keep the money for Residents +2, or ask to learn the
brake. For the lesson, use the small wheel beside the driver's handle
from inside the vestibule. Talking alone awards no skill. The wheel
turns 23 degrees and the pawl drops. Check Repair +3 once, even with
repeated Use. Pali waits until the front stairs are clear, then goes
to the headlamp. Go back through the chemist. Check the angle, the
absence of a second prompt and the unchanged skill.

The story conditions are in `other_rail.py`. Run `python -m unittest
test_story test_car412` from this directory. The tests cover logic and
geometry. The flash, navigation, physical interaction, voice timing,
lighting and transitions also need an in-game pass.

## Updating an existing slot

Start with a slot from before the Market residents were placed. Restore
it right on the square, without taking a door first. Check for one Ilka,
one Pali and one officer, with the previous inhabitants still present.
All three opt into `shared_vitals`. This gives each individual a stable
name and a persistent record of death. A save taken on a new spawn point
should leave it empty until the player clears it and looks away.

Damage one resident, kill another, then save and restore twice. Cross
through either chemist entrance and return. Check the exact health,
equipment, quest state, and that the dead person has stayed dead. Test
an arrest separately. The officer taking Pali away is a deliberate
absence even though Pali is alive. Old map snapshots keep their own
item and door states. A new actor never triggers a replay of the layer.
