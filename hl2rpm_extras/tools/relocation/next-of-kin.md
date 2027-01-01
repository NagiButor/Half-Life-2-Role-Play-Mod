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

## A seat by the clock

At 07.16, turn back along the platform after leaving the coach. The
former cloakroom attendant watches the train. Her son sits on the other
side of the bench, facing the man who handles claims. Their conversation
starts within earshot when both are sitting and the people they discuss
are still in view of their respective seats. The player may sit beside
them. The press of Use on a speaker still opens a regular conversation.

1. Walk past the scales during the exchange, leave after the first line
   and save outside earshot. Return after loading. The next speaker
   should pick up the thread. Neither the locked seat of an approaching
   NPC nor an empty bench is enough. During a conversation with the
   player, the next line waits. If a speaker is killed, it never starts.
2. Hear the final line first. Check that Havas is now identified. Neither
   W-081 document should be marked as read. Warn the passenger without
   introducing yourself or visiting the cart. A report or a crossed-out
   claim takes precedence. Talking about the tip cannot overturn a
   detention at Control.
3. Visit the porter while she is on her way and again after she makes
   it to baggage. Only the second visit can earn the blue meal stub.
   Save with his reply on screen. Reload, ask again, then try to redeem
   it in the dining room. Expect one stub, one meal and one trust change.
4. At 08.00 watch him stand up, pass the scales and walk to the baggage
   cart. Keep a different save at 10.20. Sit in his place before the
   tea break. He should wait until the seat is free. The second bench
   and the wooden seat beside the cart have their own interactions.

## Upgrade and restore

Load a pre-incident station save with an existing choice about Mira.
Check for one each of Eszter, Havas, Irma and Otto with `rpm_world_dump`.
The migration uses
the existing resident ledger and does not replay the placement layer.
If the player occupies a new spawn point, move away and look elsewhere.
Save again, cross to the kiosk and come back. Check people by name, the
single physical case, the slip, any wounds, deaths, tokens and the
actual contents of the kiosk. Loading during speech should keep its
applied effects and leave the old conversation closed.

For fast checks run `python -m unittest test_kin test_bench_scene` here.
The simulator
advances the arrival conditions explicitly. It cannot detect a blocked
path, a missing Use trace or a conversation that has already closed.
