# Next of Kin

The black case on the trolley, the block representative by Platform Four
and the woman beside the arriving train form a single incident. The
player can discover them in any order. The list belongs to the
representative. Civil Protection keeps a second copy behind the grille.
The offer of a seat on the works train is local City 27 fiction.

## Check the encounter in play

1. On a morning arrival, inspect the clipboard before speaking to either
   person. Walk around the trolley. Only the paper should accept Use.
   Check the shelves on the far side of the barred window from up close.
2. Tell Eszter what the order says, then let her pass. She has to reach
   the blue baggage doors before the task completes. Ask her there about
   the newspaper kiosk. Take the main exit, give Lev the message and ask
   again. He gives one ration. Save during his answer and reload.
3. From a fresh arrival, ask Eszter her name and tell Havas. Watch him
   check the document, approach the officer, then wait for the PA.
   Walk between him and the desk. No summons can go out until he reaches
   it and the officer is present. A train place requires Eszter to arrive
   at the booth too. On the square, confess to Lev. He hides his stock
   but can still take messages. The arrest of Mira is a separate topic.
4. Repeat the report and run back around the end of the rail trench.
   Warn Eszter before the call. She should reach shelter without granting
   the ordinary rescue reward or the train place. Repeat slowly, waiting
   with the reply list open. The warning should expire on the call.
5. Leave a save before the report. Try paying six tokens, pointing out the
   discrepancy after reading the order, threatening the representative
   or taking the carbon while he is counting workers. His presence at
   the roll matters even during the scheduled shift. Check whether he
   will still deal after a threat.
6. On separate saves, kill the representative or the officer in transit.
   Try to warn Eszter again. After a summons, the death of the informer
   can no longer stop the officer. If Eszter dies before resolution,
   check the failed task, each witness and the absence of a second
   Eszter on return. Killing a character cannot reset the quest.

## Upgrade and restore

Load a pre-incident station save with an existing choice about Mira.
Check one Eszter and one Havas with `rpm_world_dump`. The migration uses
the existing resident ledger and does not replay the placement layer.
If the player occupies a new spawn point, move away and look elsewhere.
Save again, cross to the kiosk and come back. Check people by name, the
single physical case, the slip, any wounds, deaths, tokens and the
actual contents of the kiosk. Loading during speech should keep its
applied effects and leave the old conversation closed.

For fast checks run `python -m unittest test_kin` here. The simulator
advances the arrival conditions explicitly. It cannot detect a blocked
path, a missing Use trace or a conversation that has already closed.
