"""The cards, the active issue arm, the lost place and the meal exchange."""
from pathlib import Path
import tempfile
import unittest

import story
from dlgedit import logic
from issue_shift import BACK, BEAT, BLOCK, KLARA, MOUTH, OTMAR, PIROSKA, RAIL, QUEUE as LINE
from terez_bays import BENCHES, QUEUES, SPRING, coping, seat_positions, station_setts
from viaduct_cast import CROWN, HALF_SPAN, HEEL, QUEUE, soffit


class Underpass(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as temp:
            cls.project = story.make_project(Path(temp))
        cls.events = {e.id:e for e in cls.project.events}
        cls.actors = {a.targetname:a for a in cls.project.npcs}

    def setUp(self):
        self.state = logic.SimState()
        self.state.map = story.SQUARE
        self.state.hour = 8.4

    def run_event(self, name, *, accept=False):
        e = self.events[name]
        s = self.state
        if e.once and name in s.events or e.map and e.map != s.map:
            return False
        if e.on == "confirm_use" and not accept:
            return False
        if not logic.eval_conds(e.conditions,s):
            return False
        s.events.add(name)
        logic.run_actions(e.actions,s,self.project)
        return True

    def present(self, who, time):
        self.state.npc_zones = {(who,MOUTH),(who,"sq_front_row")}
        self.state.post_seconds[who] = time

    def behind(self, who):
        self.state.npc_zones = {(who,BACK)}
        self.state.post_seconds[who] = .5

    def test_resident_action_is_separate_from_the_consent_text(self):
        from dlgedit.exporter import Exporter
        from dlgedit.model import Event
        kv = Exporter(self.project).events_kv()
        for name, label in (("ir_hole","Inspect card"), ("ir_help","Offer blue stub"), ("ir_fold","Check stamp")):
            e = Event.from_dict(self.events[name].to_dict())
            self.assertEqual(e.npc_action, story.en(label))
            self.assertEqual(kv.block(name).get("target"),KLARA)
            self.assertEqual(kv.block(name).get("npc_action"),label)
            self.assertEqual(kv.block(name).has("prompt"), name == "ir_help")
        self.assertIn("costs your meal", kv.block("ir_help").get("prompt"))
        self.assertFalse(kv.block("ir_day").has("npc_action"))
        self.assertFalse(Event.from_dict({"id":"old"}).npc_action)

    def test_actor_action_eligibility_before_and_after_payment(self):
        s = self.state
        def actions():
            return [e.id for e in self.events.values()
                    if e.npc_action and e.target == KLARA and e.map == s.map
                    and (not e.once or e.id not in s.events) and logic.eval_conds(e.conditions,s)]
        self.assertEqual(actions(),[])
        s.flags.add("ir_card")
        self.assertEqual(actions(),["ir_hole"])
        s.items[story.STUB] = 1
        self.assertEqual(actions(),["ir_help"])
        self.assertFalse(self.run_event("ir_help"))
        self.assertEqual(actions(),["ir_help"])
        self.assertTrue(self.run_event("ir_help",accept=True))
        self.assertEqual(actions(),[])
        s.flags.add("ir_accept")
        self.assertEqual(actions(),["ir_fold"])
        self.assertTrue(self.run_event("ir_fold"))
        self.assertEqual(actions(),[])

    def test_invalid_resident_actions_fail_authoring_checks(self):
        from copy import copy
        from dlgedit.model import Event
        from dlgedit.validate import validate_logic
        p = copy(self.project)
        for target, title, conditions in ((OTMAR,"a"*23,[]), (story.ZORA,"Offer",[]),
                                          (KLARA,"Offer",[story.action("chance",value=50)]),
                                          ("*","Offer",[]), (KLARA,"Offer\nagain",[])):
            with self.subTest(target=target, title=title, conditions=conditions):
                e = Event("bad_cue")
                e.on, e.target, e.npc_action, e.conditions = "use", target, story.en(title), conditions
                e.actions = [story.flag("dummy")]
                p.events = [*self.project.events,e]
                self.assertTrue(any(x.severity == "error" and e.id in x.message for x in validate_logic(p)))

    def test_queue_is_local_and_releases_one_customer(self):
        s = self.state
        self.assertFalse(self.run_event("ir_open_day"))
        s.zone = RAIL
        self.assertTrue(self.run_event("ir_open_day"))
        self.present(PIROSKA,6.)
        self.assertFalse(self.run_event("ir_lodger_pack"))
        self.present(OTMAR,.1)
        self.assertFalse(self.run_event("ir_coat_pack"))
        self.present(OTMAR,.8)
        self.assertTrue(self.run_event("ir_coat_pack"))
        self.assertFalse(self.run_event("ir_coat_pack"))
        self.assertFalse(self.run_event("ir_coat_leave"))
        self.present(OTMAR,3.2)
        self.assertTrue(self.run_event("ir_coat_step"))
        self.assertFalse(self.run_event("ir_coat_leave"))
        self.present(PIROSKA,1.4)
        self.assertFalse(self.run_event("ir_lodger_pack"))
        self.behind(OTMAR)
        self.assertTrue(self.run_event("ir_coat_leave"))
        self.assertFalse(self.run_event("ir_lodger_pack"))
        self.present(PIROSKA,1.4)
        self.assertTrue(self.run_event("ir_lodger_pack"))

    def test_shift_call_is_local_daytime_and_has_a_customer(self):
        from architecture import District
        from terez_bays import CALL, HORN, issue
        s = self.state
        s.zone = RAIL
        s.hour = 23.
        self.assertFalse(self.run_event("ir_open_day"))
        s.hour = 9.
        s.flags.add("ir_calls")
        self.assertFalse(self.run_event("ir_open_day"))
        s.flags.clear()
        s.dead.update([OTMAR,PIROSKA,KLARA])
        self.assertFalse(self.run_event("ir_open_day"))
        s.dead.remove(KLARA)
        self.assertTrue(self.run_event("ir_open_day"))
        self.assertTrue("ir_calls" in s.flags)
        self.assertFalse(self.run_event("ir_open_day"))
        self.assertIn(story.fire(CALL,"PlaySound"),self.events["ir_open_day"].actions)
        m = District()
        issue(m,-42)
        src, = [e for e in m.entities if '"targetname" "'+CALL+'"' in e]
        self.assertIn('"classname" "ambient_generic"',src)
        self.assertIn('"spawnflags" "48"',src)
        self.assertIn('"origin" "%g %g %g"' % (HORN[0]-10,HORN[1],HORN[2]), src)

    def test_no_waiting_spot_can_trigger_the_arm(self):
        mouth = next(r for r in self.project.maps[story.SQUARE].refs if r.name == MOUTH)
        self.assertEqual(tuple(mouth.pos[:2]),LINE[0][:2])
        for position in LINE[1:]:
            # Even a citizen stopping one guard tolerance short is outside.
            self.assertGreater(abs(position[0]-mouth.pos[0]),mouth.size[0]/2+24)
        for a,b in zip(LINE,LINE[1:]):
            self.assertGreater(a[0]-b[0],32)

    def test_dead_porter_cannot_collect_or_block_the_next_customer(self):
        self.state.flags.add("ir_calls")
        self.present(OTMAR,3.)
        self.state.dead.add(OTMAR)
        self.assertTrue(self.run_event("ir_coat_lost"))
        self.assertFalse(self.run_event("ir_coat_pack"))
        self.present(PIROSKA,1.2)
        self.assertTrue(self.run_event("ir_lodger_pack"))
        for who in (KLARA,OTMAR,PIROSKA,BEAT):
            actor = self.actors[who]
            self.assertFalse(actor.actor.essential)
            self.assertTrue(actor.actor.shared_vitals)
            # The press operator can be approached about the laundry card.
            self.assertEqual(actor.has_dialog(),who == PIROSKA)
            self.assertEqual(actor.actor.crime_role,"guard" if who == BEAT else "civilian")

    def test_one_stamped_stub_buys_one_meal(self):
        s = self.state
        s.items[story.STUB] = 1
        self.present(PIROSKA,.4)
        self.assertTrue(self.run_event("ir_in_use"))
        self.assertFalse(self.run_event("ir_day",accept=True))
        s.npc_zones.clear()
        self.assertFalse(self.run_event("ir_day"))
        self.assertTrue(self.run_event("ir_day",accept=True))
        self.assertFalse(self.run_event("ir_day",accept=True))
        self.assertEqual(s.items.get(story.STUB,0),0)
        self.assertEqual(s.items[BLOCK],1)
        s.flags.add("ir_card")
        self.assertFalse(self.run_event("ir_help",accept=True))

    def test_extra_hours_require_both_a_report_and_current_standing(self):
        s = self.state
        s.items[story.STUB] = 1
        s.hour = 18.
        self.assertFalse(self.run_event("ir_day",accept=True))
        self.assertTrue(self.run_event("ir_closed"))
        s.faction_rep[story.CONTROL] = 4
        self.assertFalse(self.run_event("ir_priority",accept=True))
        s.flags.add("tr_benefit")
        s.faction_rep[story.CONTROL] = -1
        s.hour = 4.8
        self.assertFalse(self.run_event("ir_priority",accept=True))
        s.faction_rep[story.CONTROL] = 1
        self.assertFalse(self.run_event("ir_closed"))
        self.assertTrue(self.run_event("ir_priority",accept=True))
        self.assertFalse(self.run_event("ir_priority",accept=True))

    def test_another_way_to_learn_the_filing_trick(self):
        s = self.state
        s.stats["int"] = 3
        s.items.update({story.STUB:1,story.BOOK:1})
        s.flags.update(("ir_calls","ir_coat","ir_lodger"))
        self.assertFalse(self.run_event("ir_help",accept=True))
        self.present(KLARA,2.)
        self.assertTrue(self.run_event("ir_refused"))
        self.assertFalse(self.run_event("ir_help",accept=True))
        self.behind(KLARA)
        self.assertTrue(self.run_event("ir_card_leave"))
        s.npc_zones.clear()
        self.assertFalse(self.run_event("ir_help"))
        self.assertTrue(self.run_event("ir_help",accept=True))
        self.assertEqual(s.vars["trust."+KLARA],14)
        self.assertFalse(self.run_event("ir_day",accept=True))
        self.assertFalse(self.run_event("ir_stamp"))
        self.present(KLARA,3.)
        s.hour = 19.
        self.assertFalse(self.run_event("ir_stamp"))
        s.hour = 6.
        self.assertTrue(self.run_event("ir_stamp"))
        s.hour = 18.01
        self.assertFalse(self.run_event("ir_fold"))
        self.assertTrue(self.run_event("ir_permitted"))
        self.assertFalse(self.run_event("ir_success"))
        self.behind(KLARA)
        self.assertTrue(self.run_event("ir_success"))
        self.assertFalse(self.run_event("ir_success"))
        self.assertEqual(s.faction_rep[story.RESIDENTS],1)
        self.assertFalse(self.run_event("sq_split",accept=True))
        self.assertTrue(self.run_event("ir_fold"))
        self.assertTrue(self.run_event("sq_split",accept=True))
        self.assertFalse(self.run_event("sq_split",accept=True))
        self.assertEqual(s.items[story.RECEIPT],1)
        self.assertNotIn("sq_crease",s.flags)
        self.assertNotIn("hm_edge",s.flags)

    def test_shift_end_reserves_the_tray_for_the_last_person(self):
        s = self.state
        s.flags.update(("ir_calls","tr_benefit"))
        s.items[story.STUB] = 1
        s.faction_rep[story.CONTROL] = 3
        s.hour = 17.9999
        self.present(OTMAR,.4)
        self.assertTrue(self.run_event("ir_coat_pack"))
        s.hour = 18.
        self.present(OTMAR,2.8)
        self.assertTrue(self.run_event("ir_in_use"))
        self.assertFalse(self.run_event("ir_priority",accept=True))
        self.assertEqual(s.items[story.STUB],1)
        self.assertTrue(self.run_event("ir_coat_step"))
        self.behind(OTMAR)
        self.assertTrue(self.run_event("ir_coat_leave"))
        self.assertTrue(self.run_event("ir_priority",accept=True))

    def test_no_replacement_card_from_a_dead_person(self):
        s = self.state
        s.flags.add("ir_card")
        s.items[story.STUB] = 1
        s.dead.add(KLARA)
        self.assertFalse(self.run_event("ir_help",accept=True))
        self.assertEqual(s.items[story.STUB],1)
        s.flags.update(("ir_shared","ir_packed","ir_accept"))
        self.assertFalse(self.run_event("ir_success"))
        self.assertFalse(self.run_event("ir_fold"))

    def test_walking_hull_clears_the_bin_at_the_plane_trees(self):
        from terez_bays import TREE_WALK, LITTER_BIN
        bx,by = LITTER_BIN
        self.assertGreater(TREE_WALK[0][1],by)
        self.assertLess(TREE_WALK[-1][1],by)
        for (x,y),(xx,yy) in zip(TREE_WALK,TREE_WALK[1:]):
            self.assertGreater(y,yy)
            # 16 HU on the actor, 17.1 HU on the bin, 8 HU for steering.
            self.assertLess(max(x,xx)+16+17.1+8,bx)

    def test_sit_pose_and_standing_hull_clear_both_benches(self):
        poses = list(seat_positions())
        self.assertEqual(len(poses),4)
        self.assertEqual({r.name for r in self.project.maps[story.SQUARE].refs
                          if r.type=="marker" and r.add_to_saves},
                         {"sq_rank_"+name for name,_,_ in poses} |
                         {"sq_rank_news","sq_rank_step"})
        for x,y,yaw in BENCHES:
            seats = [(a-x,b-y) if yaw==0 else (y-b,a-x)
                     for _,(a,b),heading in poses if heading==yaw]
            self.assertEqual(len(seats),2)
            self.assertGreater(abs(seats[1][1]-seats[0][1]),32)
            for front,across in seats:
                self.assertGreater(front-16,11.56)
                self.assertLess(abs(front-24)+5,10.4)
                self.assertLess(abs(across)+16,48.93)

    def test_cab_furniture_matches_seat_hull_and_actor_paths(self):
        from rank_garden import ORIGIN, SEATS, rim
        from architecture import District
        from foundry import path
        from terez_bays import iron
        from forecourt import STEP, WALK
        markers = [r for r in self.project.maps[story.SQUARE].refs
                   if r.name in {"sq_rank_news","sq_rank_step"}]
        self.assertEqual(len(markers),2)
        cx,cy = ORIGIN
        self.assertGreater(SEATS[1][0]-SEATS[0][0],32)
        for marker,(x,y) in zip(markers,SEATS):
            self.assertEqual(tuple(marker.pos[:2]),(x,y))
            self.assertEqual(marker.angles[1],-90)
            self.assertEqual(marker.seat_h,16.)
            # The standing hull is clear of the lip. The animated hips
            # sit 24 units behind the feet, inside the middle plank.
            self.assertLess(y+16,cy-61.22)
            self.assertTrue(cy-58. <= y+24 <= cy-46.)
            self.assertTrue(cx-31+16 < x < cx+59-16)
        for n in (7,9,12,22):
            for x,y,r,u,v in rim(n):
                xx,yy=cx+x+(r+.65)*u,cy+y+(r+.65)*v
                # Guards at either kerb connect the two bisecting
                # walkways. Preserve their 16-unit hull and room to steer.
                self.assertTrue(-508+32<xx<-222-32)
                self.assertTrue(-82+32<yy<112)
        for offset in (0,-1152-STEP):
            m = District()
            iron(m,WALK,offset,distant=bool(offset))
            obj, = [e for e in m.entities if path("cab_garden") in e]
            self.assertIn(f'"origin" "{cx} {cy+offset} {WALK}"',obj)
            self.assertIn(f'"solid" "{0 if offset else 6}"',obj)

    def test_terminus_and_overpass_share_one_paving_grid(self):
        from architecture import District, axes
        from forecourt import STEP, seen_from_hall
        for offset in (-2208,-1328):
            m = District()
            seen_from_hall(m,STEP+offset)
            tile = station_setts(offset)
            self.assertEqual((-offset/tile.v+tile.sy)%512,0)
            material,u,v = axes(tile,(0,0,1),())
            # Side strips next to the landing used to have another scale.
            floors = [part for solid in m.solids for part in solid.split("side")
                      if '"material" "'+material+'"' in part]
            self.assertGreaterEqual(len(floors),4)
            for part in floors:
                self.assertIn('"uaxis" "'+u+'"',part)
                self.assertIn('"vaxis" "'+v+'"',part)

    def test_signal_reads_the_local_shift_on_entry_and_at_both_edges(self):
        from issue_display import POLL, SHIFT
        for cell in (story.SQUARE, story.STATION):
            self.state.map = cell
            for hour in (5.99, 6., 17.99, 18., 23.99, 0., 6.):
                self.state.hour = hour
                with self.subTest(map=cell, hour=hour):
                    active = [self.events[k] for mode in ("public","priority")
                              if self.run_event(k := f"ir_{cell}_{mode}_clock")]
                    e, = active
                    self.assertEqual(e.on,"when_loaded")
                    self.assertFalse(e.once)
                    value = "0" if 6. <= hour < 18. else "1"
                    self.assertEqual(e.actions, [story.fire(SHIFT,"SetValue",value),
                                                 story.fire(POLL,"Trigger",delay=.05)])
        self.assertFalse(self.state.items)
        self.assertNotIn("ir_calls",self.state.flags)
        # Rebinding UI on load may never consume an item, advance a
        # customer's turn or replay a pulse saved in mid-transaction.
        self.assertEqual({k for k,e in self.events.items()
                          if k.startswith("ir_") and e.on == "when_loaded"},
                         {f"ir_{cell}_{mode}_clock" for cell in (story.SQUARE,story.STATION)
                          for mode in ("public","priority")})

    def test_reader_only_signals_a_transaction_at_the_mechanism(self):
        from issue_display import RETURN
        from terez_bays import RELEASE
        for key in ("ir_closed","ir_refused"):
            actions = self.events[key].actions
            self.assertIn(story.fire(RETURN,"Trigger"),actions)
            self.assertNotIn(story.fire(RELEASE,"Trigger"),actions)
        for key in ("ir_stamp","ir_day","ir_priority"):
            self.assertIn(story.fire(RELEASE,"Trigger"),self.events[key].actions)
        for key in ("ir_empty","ir_no_card","ir_in_use","ir_help","ir_permitted"):
            actions = self.events[key].actions
            self.assertNotIn(story.fire(RETURN,"Trigger"),actions)
            self.assertNotIn(story.fire(RELEASE,"Trigger"),actions)

    def test_arrivals_and_street_see_one_register_in_the_same_place(self):
        from architecture import District, out
        from forecourt import STEP
        from foundry import path
        from issue_display import CENTRE, POLL, RESET, RETURN, SIGNAL, SHIFT, install, pulse, skin
        x, y, z = CENTRE
        for dy in (0, -1152-STEP):
            m = District()
            install(m,dy,distant=bool(dy))
            face, = [e for e in m.entities if path("issue_screen") in e]
            self.assertIn(f'"origin" "{x} {y+dy} {z}"',face)
            self.assertIn('"targetname" "'+SIGNAL+'"',face)
            self.assertIn('"solid" "0"',face)
            self.assertIn('"classname" "prop_dynamic_override"',face)
            for name in (SHIFT, POLL, RESET, RETURN):
                self.assertEqual(sum('"targetname" "'+name+'"' in e for e in m.entities),
                                 int(name in (SHIFT, POLL) or dy == 0))
        for code in ("packet","reject"):
            self.assertEqual(pulse(code),[out("OnTrigger",POLL,"Disable"),
                                          out("OnTrigger",RESET,"CancelPending"),
                                          out("OnTrigger",SIGNAL,"Skin",skin(code)),
                                          out("OnTrigger",RESET,"Trigger",delay=.04)])

    def test_ration_skins_match_the_studio_order_and_pack_only_with_the_face(self):
        from foundry import PREFIX, files
        from issue_display import PANELS, skin
        from issue_raster import PROMPT, texturegroup
        self.assertEqual(PROMPT,{"packet":"TAKE PACK", "reject":"TAKE CARD"})
        models = set(files(["issue_screen"]))
        bracket = set(files(["issue_cradle"]))
        self.assertEqual(PANELS, ("public","priority","packet","reject"))
        for code in PANELS:
            base = PREFIX+"signal_"+code
            row = texturegroup().splitlines()[2+int(skin(code))]
            self.assertEqual(row.strip(),'{ "'+Path(base).name+'" }')
            for suffix in (".vmt",".vtf"):
                entry = "materials/"+base+suffix
                self.assertIn(entry,models)
                self.assertNotIn(entry,bracket)

    def test_dispenser_is_a_labelled_control_not_a_readable_document(self):
        from architecture import District
        from terez_bays import SLOT, issue
        m = District()
        issue(m,-42)
        panel, = [entity for entity in m.entities if '"targetname" "'+SLOT+'"' in entity]
        self.assertIn('"classname" "func_button"',panel)
        self.assertIn('"ResponseContext" "rpm_control:Ration dispenser,',panel)
        self.assertNotIn("rpm_document:",panel)

    def test_transient_outputs_do_not_survive_a_rebuilt_dispenser(self):
        import re
        from architecture import District, MOMENTARY
        from issue_display import POLL, RESET, RETURN, SHIFT, SIGNAL, install
        from terez_bays import HAND, SLIDE, RELEASE, SLOT, issue
        m = District()
        issue(m,-42)
        install(m)
        entities = [dict(re.findall(r'"([^"]+)" "([^"]*)"',e)) for e in m.entities]
        controls = {e["targetname"] for e in entities
                    if MOMENTARY in e.get("ResponseContext","").split(",")}
        self.assertEqual(controls,{HAND, SLIDE, RELEASE, SLOT, SIGNAL, POLL, RESET, RETURN, SHIFT})
        # The irreversible debit, gift and delivery live in RPG state.
        self.assertFalse(any(e.get("classname") == "logic_auto" and
                             MOMENTARY in e.get("ResponseContext","") for e in entities))

    def test_crown_and_bay_dimensions(self):
        self.assertEqual(2*HALF_SPAN,SPRING[1]-SPRING[0])
        self.assertEqual(soffit(0),HEEL)
        self.assertEqual(soffit(HALF_SPAN),CROWN)
        self.assertGreater(HEEL+42,96)
        self.assertGreater(QUEUES[1][1]-QUEUES[0][1],2*32)
        self.assertGreater(390-(QUEUES[0][0]+QUEUE/2),2*32)
        self.assertEqual(len(coping((0,0),0)),8)
