"""A shared issue window under Terez. The meal stub cannot feed two people.

No off-screen voice or cut to a conversation. One porter and a resident
show valid cards. The last card comes back through the slot. The player
can intervene, go to the canteen, or exchange their own stub here.
"""
from dlgedit.worlddata import Package, PathPoint
from bench_scene import rest, work
from story import (CONTROL, PORTERS, RESIDENTS, SQUARE, STATION, STUB, action, actor,
                   carrying, duty, en, event, fire, flag, give, is_set, journal,
                   place, reputation, rpgdata, take, trust)
from terez_bays import CALL, RELEASE, SLOT, seat_positions
from issue_display import POLL, RETURN, SHIFT

OTMAR = "c27_otmar"
PIROSKA = "c27_piroska"
KLARA = "c27_klara"
BEAT = "c27_viaduct"
BLOCK = "c27_field_packet"
QUEUE = ((373,278,-41), (305,274,-41), (233,267,-41), (161,266,-41))
MOUTH = "sq_by_arm"
BACK = "sq_behind_rail"
EXIT = (365,379,-41)
RAIL = "sq_rail_line"
HOURS = action("time", **{"from":6., "to":18.})
AFTER = action("time", **{"from":18., "to":6.})


def living(who):
    return action("alive", target=who)


def free(who):
    return is_set("attacked."+who, False)


def watch(p):
    """The unit checks the steps and the loading bay. No long-range alarm."""
    points = []
    for x,y,pause,yaw in ((160,431,4, -36), (365,456,8, -95),
                          (559,524,6, -101), (336,550,2, 52),
                          (-156,558,6, 56), (-229,459,5, -62)):
        point = PathPoint((x,y,-41))
        point.wait,point.yaw = pause,yaw
        points.append(point)
    place(p,SQUARE,78,"path",points[0].pos,name="sq_ration_beat",points=points)
    patrol = Package("patrol")
    patrol.uid,patrol.name = "ir_patrol","Inspect the queue and the mail dock"
    patrol.start,patrol.duration = 6.,12.
    patrol.path = "sq_ration_beat"
    actor(p,BEAT,"Civil Protection",CONTROL,"police",
          [(SQUARE,77, (160,431,-38), -36, [])],
          [patrol,duty("ir_dock","Watch the closed window",at=(309,410,-41),yaw=-58)],
          [],"",police=True)


def issue_shift(p):
    # The window serves a single queue. The west side of the island
    # belongs to the old rank. Seated markers can also be used by the player.
    # sit_chair retracts the pelvis 24 HU behind the standing origin.
    # A 28 HU offset gives the 16 HU player hull room past the 11.56
    # HU lip and lands the hips four units forward of the seat centre.
    seats = {}
    for i,(key, origin, yaw) in enumerate(seat_positions()):
        seats[key] = place(p,SQUARE,70+i,"marker",(*origin,-41.875),yaw,
                           name="sq_rank_"+key,kind="sit",anim="rpm_sit_chair",
                           seat_h=16.,add_to_saves=True)
    from rank_garden import SEATS
    for i,at in enumerate(SEATS):
        key = ("news","step")[i]
        seats[key] = place(p,SQUARE,83+i,"marker",(*at,-41.875),-90,
                           name="sq_rank_"+key,kind="sit",anim="rpm_sit_chair",
                           seat_h=16.,add_to_saves=True)
    watch(p)
    # Each map has a view of the same monitor. The time edge can
    # occur during travel or while a save is being restored. Reapply
    # the schedule on entry without replaying a sale or a refusal.
    for cell in (STATION, SQUARE):
        for label, clock, value in (("public",HOURS,"0"), ("priority",AFTER,"1")):
            event(p, f"ir_{cell}_{label}_clock", "when_loaded",
                  fire(SHIFT, "SetValue", value), fire(POLL,"Trigger",delay=.05),
                  where=cell, needs=[clock], once=False)
    place(p,SQUARE,79,"zone",(373,278,-48),name=MOUTH,size=[64,79,110],
          display_name=en("Issue window"))
    place(p,SQUARE,80,"zone",(60,316,-48),name=RAIL,size=[1042,776,175],
          display_name=en("West Station Square"))
    place(p,SQUARE,81,"zone",(298,268,-48),name="sq_front_row",size=[238,106,123],
          display_name=en("Issue window"))
    place(p,SQUARE,82,"zone",(*EXIT[:2],-48),name=BACK,size=[83,76,113],
          display_name=en("West Station Square"))
    people = ((OTMAR,"Otmar Nagy",PORTERS,"group02/male_04","ir_coat"),
              (PIROSKA,"Piroska Lakatos",RESIDENTS,"group01/female_07","ir_lodger"),
              (KLARA,"Klara Nemeth",RESIDENTS,"group01/female_01","ir_card"))
    by = action("zone",name=RAIL)
    # The same one-shot event releases the line and sounds the horn.
    # No second call on a saved visit or when no living customer remains.
    waiting_here = [{**living(row[0]),"or":i+1<len(people)} for i,row in enumerate(people)]
    event(p,"ir_open_day","when",flag("ir_calls"),fire(CALL,"PlaySound"),
          where=SQUARE,needs=[by,HOURS,is_set("ir_calls",False),*waiting_here])
    post = [is_set("ir_calls"),HOURS]

    def at(who, seconds):
        return action("npc_zone",name=MOUTH,target=who,at_post=seconds)

    def empty(who):
        return action("npc_zone",name="sq_front_row",target=who,**{"not":True})

    def ahead(i):
        return [is_set(person[4]) for person in people[:i]]

    # The public can start a new exchange only during opening hours.
    # A packet already on the tray must be picked up even if the clock
    # passes 18.00 before the last frame of the gesture.
    def until_collected(stamp):
        return [{**HOURS,"or":True},is_set(stamp)]

    for i,(who,name,faction,skin,done) in enumerate(people):
        kind = done+"_turn"
        active = until_collected(done+"_served") if who != KLARA else [HOURS]
        hand = duty(kind, "Present the card", at=QUEUE[0], yaw=0,
                    needs=[is_set("ir_calls"),*active,*ahead(i),is_set(done,False)])
        hand.arrival_gesture = "give" if who == KLARA else "takepackage"
        # Leave the single-file section up the north side of the rail.
        # The next card must wait until the previous visitor is clear.
        leaving = done+"_released"
        def egress(key, started, finished):
            return duty(key, "Clear the window", at=EXIT, yaw=43 if i==0 else 167,
                        needs=[is_set(started),is_set(finished,False)])
        clear = action("npc_zone",name=BACK,target=who,at_post=.2)
        turns = [egress(done+"_away",leaving,done),hand]
        if who == PIROSKA:
            # A packet already on the tray belongs to this handover.
            # Never take it back or replay it after a late report.
            cancel = duty("bc_cancel","Present the withdrawn card",at=QUEUE[0],yaw=0,
                          needs=[*post,*ahead(i),is_set("bc_filed"),
                                 is_set(done+"_served",False),is_set(done,False)])
            cancel.arrival_gesture="give"
            turns.insert(1,cancel)
        # Nobody waits inside the sensor. A long wait at the previous
        # post must never count towards the time facing the mechanism.
        turns.append(duty(done+"_light", "Wait for the light", at=QUEUE[i+1], yaw=0,
                          needs=[HOURS,is_set("ir_calls",False),is_set(done,False)]))
        # Order packages from the most advanced to the original slot.
        for count in range(i-1,-1,-1):
            turns.append(duty(kind+str(count), "Move up to the next place",
                              at=QUEUE[i-count],yaw=0,
                              needs=[*post,*ahead(count),is_set(done,False)]))
        if i < 2:
            ready = [*post,*ahead(i),living(who),is_set(done,False)]
            if who == PIROSKA:
                event(p,"bc_refuse","when",fire(RETURN,"Trigger"),flag("bc_refused"),flag(leaving),
                      where=SQUARE,needs=[*ready,is_set("bc_filed"),is_set(done+"_served",False),at(who,1.42)])
                ready.append(is_set("bc_filed",False))
            event(p,done+"_pack","when",fire(RELEASE,"Trigger"),flag(done+"_served"),
                  where=SQUARE,needs=[*ready,at(who,.38)])
            event(p,done+"_step","when",flag(leaving),where=SQUARE,
                  needs=[living(who),is_set(done,False),is_set(done+"_served"),at(who,2.64)])
        else:
            # The returned card has one corner clipped away. Klara
            # carries it to the bench visible from the back of the line.
            event(p,"ir_refused","when",fire(RETURN,"Trigger"),flag(leaving),
                  where=SQUARE,needs=[*post,*ahead(i),living(who),at(who,1.42)])
        event(p,done+"_leave","when",flag(done),where=SQUARE,
              needs=[is_set(leaving),is_set(done,False),living(who),clear])
        # A missing person leaves a space. No recovery spawn and no
        # delayed award to a dead actor, even after a save or map return.
        event(p,done+"_lost","kill",flag(done),target=who)

        if i == 0:
            duties = [work("ir_load","Wait for the missing cart",(657,482,-41),-127,6.,10.),
                      work("ir_step","Check the departure board",(211,-433,-41),-52,16.,4.),
                      duty("ir_cover","Get out of the wind",at=(584,265,-41),yaw=110)]
        elif i == 1:
            duties = [work("ir_notice","Check the notices near the post",(-574,316,-41),-148,6.,5.),
                      work("ir_stand","Wait behind the customer rail",(-281,-151,-41),-131,11.,2.),
                      rest(seats["news"],"ir_delivery","Watch for a delivery at the letter drop",13.,4.),
                      rest(seats["shelter"],"ir_sit","Wait for the evening shift",17.,13.)]
        else:
            second = duty("ir_retry","Try the replacement stub",at=QUEUE[0],yaw=0,
                          needs=[is_set("ir_shared"),is_set("ir_accept",False),
                                 *until_collected("ir_packed")])
            second.arrival_gesture = "takepackage"
            turns[:0] = [egress("ir_pickup_exit","ir_permit","ir_accept"),second]
            duties = [rest(seats["plane"],"ir_tree","Inspect the clipped corner",6.,12.),
                      duty("ir_shelter","Wait beside the evening post",at=(-507,321,-41),yaw=-163)]
        actor(p,who,name,faction,"humans/"+skin,
              [(SQUARE,74+i,(*QUEUE[i+1][:2],-38),0,[])],turns+duties,[],"")

    # A saved visit may predate the shift. Introduce each new resident
    # only once and keep wounds and deaths across district boundaries.
    for who in (OTMAR, PIROSKA, KLARA, BEAT):
        p.npc(who).actor.shared_vitals = True

    # Only a real transfer costs the player the canteen choice. Once
    # surrendered, the slip belongs to Klara through closing time.
    needs = [is_set("ir_card"),living(KLARA),free(KLARA),is_set("ir_shared",False)]
    event(p,"ir_hole","use",journal("The punch went through two cards. She keeps trying to fit the corners together."),
          where=SQUARE,target=KLARA,needs=[*needs,carrying(STUB,False)],once=False,
          npc_action="Inspect card")
    event(p,"ir_help","confirm_use",take(STUB),flag("ir_shared"),trust(KLARA,14),
          journal("She puts your blue stub over the cut corner."),
          target=KLARA,where=SQUARE,needs=[*needs,carrying(STUB)],
          npc_action="Offer blue stub",
          prompt="Give Klara your blue stub? It costs your meal at Canal Nine.")
    waiting = [is_set("ir_shared"),is_set("ir_accept",False),living(KLARA)]
    event(p,"ir_stamp","when",fire(RELEASE,"Trigger"),flag("ir_packed"),
          where=SQUARE,needs=[*waiting,HOURS,at(KLARA,.38)])
    event(p,"ir_permitted","when",flag("ir_permit"),
          where=SQUARE,needs=[*waiting,is_set("ir_packed"),at(KLARA,2.64)])
    event(p,"ir_success","when",flag("ir_accept"),reputation(RESIDENTS,1),
          where=SQUARE,needs=[is_set("ir_permit"),living(KLARA),
                              action("npc_zone",name=BACK,target=KLARA,at_post=.2)])
    event(p,"ir_fold","use",flag("ir_edge"),
          journal("Klara folds the ticket over a brass edge. The stamp comes off clean. The name stays with her."),
          target=KLARA,where=SQUARE,needs=[living(KLARA),free(KLARA),is_set("ir_accept")],
          npc_action="Check stamp")

    p.items.append(rpgdata.ItemDef(id=BLOCK,base="generic",category="food",
                   name=en("Sealed ration"),desc=en("West Station. Dry and nearly tasteless. Restores 12 health."),
                   weight=.28,value=3,model="models/weapons/w_package.mdl",stackable=True,heal=12))
    # A supplementary slip issued for cooperation can be collected
    # after the last shift. The benefit and standing are both required.
    eligible = [is_set("tr_benefit"),action("rep",faction=CONTROL,op=">=",value=1)]
    open_slot = [empty(who) for who,_,_,_,_ in people]
    at_slot = dict(where=SQUARE,target=SLOT,once=False)
    event(p,"ir_in_use","use",journal("One card at a time."),
          needs=[{**action("npc_zone",target=person[0],name="sq_front_row"),
                  "or":i+1<len(people)} for i,person in enumerate(people)],**at_slot)
    event(p,"ir_closed","use",fire(RETURN,"Trigger"),
          journal("06.00 — 18.00. After hours, supplementary issue only."),
          needs=[AFTER,*open_slot,{**is_set("tr_benefit",False),"or":True},
                 action("rep",faction=CONTROL,op="<",value=1)],**at_slot)
    event(p,"ir_empty","use",journal("One sealed packet per blue meal stub."),
          needs=[carrying(STUB,False),HOURS,*open_slot],**at_slot)
    event(p,"ir_no_card","use",journal("Supplementary window. Insert a blue meal stub."),
          needs=[carrying(STUB,False),AFTER,*eligible,*open_slot],**at_slot)
    for name,checks,question in (
        ("day",[HOURS,*open_slot],"Exchange a blue meal stub for a sealed ration instead of a hot meal?"),
        ("priority",[AFTER,*eligible,*open_slot],"Use the after-hours window? Your blue meal stub will be kept.")):
        event(p,"ir_"+name,"confirm_use",take(STUB),give(BLOCK),fire(RELEASE,"Trigger"),
              flag("ir_collected"),needs=[carrying(STUB),*checks],prompt=question,**at_slot)
