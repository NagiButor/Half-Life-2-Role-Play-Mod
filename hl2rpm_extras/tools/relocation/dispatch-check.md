# West 3 and the crew roll

Live checks on the x64 client and server, December 28, 2026. Campaign
source is in this folder. Tests used new local BSPs with draft lighting
and a 1440 x 810 window, Deferred with TAAU. Final lighting, performance
at native resolution and old-save compatibility are separate checks.

## What ran

* The working stairs and the inspection trench both reached Records.
  The yellow release operated the gate from inside. Taking the envelope
  without a conversation started No Such Number.
* The red box requested confirmation. Moving away, looking away or
  reloading during the prompt did not authorize a return. Filing paid
  nine tokens once. After leaving and returning, Rosa was at the queue.
* On another run, delivering to Rosa in the laundry completed the job
  without a cash payment. The upstairs room opened. The player took
  the contents of locker 617 and slept twelve hours.
* For a compromised address book, Lev offered directions but refused
  the letter. The journal remained active. In a fresh run Lev accepted
  it, the quest state became 2 (completed), and ds_kiosk and sq_cot
  were set. The kiosk bed itself needs a separate use check.
* The scheduled ride reached the shed at 06:12 the next morning.
  A wounded driver's 17 of 40 HP survived the trip and reload. After
  the ride the driver was absent from the square and Bela used line 29.
  On missing the deadline while still on the square, the driver and
  foreman used lines 13 and 30 respectively.
* A separate test killed the driver by server input on the square
  before leaving. Bela gave directions by foot (31). After crossing two
  real doorways the bay was empty. The player walked from x=148 to
  x=-159 along y=606 across the location of the absent collision hull.
* The old idle schedule turned the driver sideways during the first
  reply. Four samples during the same conversation after the fix
  stayed at yaw 12.83 degrees towards the player. The samples after the
  dialog closed showed the authored 327 degree direction again.

Some tests placed the player near the next interaction by console.
They exercise the dialog, transfer, collision and save systems, without
measuring unaided wayfinding or full playthrough time. The individual
walking sections included the trench, stairs, quay and laundry.
