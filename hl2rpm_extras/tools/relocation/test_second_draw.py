"""Exercise the water account at the cart, the public tap and Stair C."""
import unittest

import cast
import nine
import landing
from dlgedit import logic
from second_draw import (BRIDGE, DOOR, EMPTY, HATCH, JOB, LAJOS, METER, SEAL, TAIL, WATER)
from story import BUNK, CONTROL, LANDING, NINE, OSKAR, RESIDENTS
from test_standpipe import records
from test_story import CampaignCase


class Addresses(CampaignCase):
    def setUp(self):
        super().setUp()
        self.s.map = NINE
        self.s.items.pop(WATER,None)

    def use(self,target="n9_cart"):
        return [k for k,e in self.events.items()
                if e.target==target and e.on=="use" and self.fire(k)]

    def offered(self,who,node,destination):
        return any(o.next==destination for o in self.replies(who,node))

    def post(self,who,key):
        self.s.npc_zones.add((who,"ld_at_"+key))
        self.s.post_seconds[who]=.27

    def where(self,who,hour=15):
        def on(pkg):
            return (hour-pkg.start)%24<pkg.duration and logic.eval_conds(pkg.conditions,self.s,who)
        return tuple(next(v for v in self.npcs[who].actor.packages if on(v)).point)

    def ask(self):
        self.choose(LAJOS,0,10)
        self.assertFalse(self.fire("ld_begin"))
        self.choose(LAJOS,10,14)
        self.assertTrue(self.fire("ld_begin"))
        self.assertEqual(self.s.quests[JOB],["active",0])

    def draw(self,method):
        self.assertEqual(self.use(),[method])
        self.assertEqual(self.s.items[WATER],1)
        self.assertEqual(self.use(),["ld_empty"])
        self.assertEqual(self.s.items[WATER],1)
        self.assertTrue(logic.eval_conds(self.npcs[METER].node(16).greeting,self.s,METER)
                        or "ld_filed" in self.s.flags)

    def test_municipal_account_before_meeting_the_carrier(self):
        self.assertEqual(self.where(METER),HATCH)
        self.assertEqual(self.where(LAJOS),TAIL)
        self.assertEqual(self.use(),["ld_guard"])
        self.s.stats["int"]=6
        self.assertFalse(self.offered(METER,0,11))
        self.assertEqual(self.use("n9_seal"),["ld_number"])
        self.s.stats["int"]=5
        self.assertFalse(self.offered(METER,0,11))
        self.s.stats["int"]=6
        self.choose(METER,0,11)
        self.assertFalse(self.offered(METER,0,11))
        self.draw("ld_clear")
        self.choose(LAJOS,0,12)
        self.assertTrue(self.fire("ld_begin"))
        self.assertEqual(self.s.items[WATER],0)
        self.assertEqual(self.s.items[EMPTY],1)
        self.assertEqual(self.where(LAJOS),DOOR)
        self.assertIn("ld_done",self.s.flags)
        self.assertNotIn("ld_filed",self.s.flags)
        self.assertFalse(self.offered(METER,16,20))
        self.assertFalse(self.offered(OSKAR,0,26))
        self.assertFalse(self.fire("ld_upstairs"))
        self.post(LAJOS,"stair")
        self.assertTrue(self.fire("ld_upstairs"))
        self.assertFalse(self.fire("ld_upstairs"))
        self.s.map=LANDING
        self.s.items[BUNK]=1
        self.assertFalse(self.offered(OSKAR,0,26))
        self.s.items[BUNK]=0
        self.choose(OSKAR,0,26)
        self.assertFalse(self.offered(OSKAR,0,26))
        self.assertIn("ls_key",self.s.flags)
        self.assertTrue(self.fire("ls_dorm_key"))
        self.assertTrue(self.fire("ls_dorm_back"))
        self.assertNotIn("pw_house",self.s.flags)

    def test_hearing_the_address_is_not_acceptance(self):
        self.choose(LAJOS,0,10)
        self.choose(LAJOS,10,-1)
        self.assertNotIn("ld_asked",self.s.flags)
        self.assertFalse(self.fire("ld_begin"))
        self.assertNotIn(JOB,self.s.quests)
        self.assertTrue(self.offered(METER,0,20))
        self.assertTrue(self.offered(LAJOS,0,10))
        self.choose(METER,0,20)
        self.choose(METER,20,-1)
        self.assertFalse(self.fire("ld_begin"))
        self.assertNotIn("ld_filed",self.s.flags)
        self.assertEqual(self.where(METER),HATCH)

    def test_complicity_closes_the_jar_and_moves_the_check_only_after_confirmation(self):
        self.assertFalse(self.offered(METER,0,20))
        self.ask()
        self.choose(METER,0,20)
        self.choose(METER,20,-1)
        self.assertNotIn("ld_done",self.s.flags)
        cash=self.s.items.get("rpm_credits",0)
        self.choose(METER,0,20)
        self.choose(METER,20,21)
        self.assertFalse(self.offered(METER,20,21))
        self.assertEqual(self.s.items["rpm_credits"],cash+4)
        self.assertEqual(self.where(METER,2.5),BRIDGE)
        self.assertLess(self.s.faction_rep[RESIDENTS],0)
        self.assertGreater(self.s.faction_rep[CONTROL],0)
        self.draw("ld_clear")
        self.assertFalse(self.offered(LAJOS,0,12))
        self.assertLess(self.s.vars["trust."+LAJOS],0)
        self.assertGreater(self.s.vars["trust."+LAJOS],-25)
        self.assertNotIn("trust."+OSKAR,self.s.vars)
        self.assertFalse(self.fire("ld_cordon"))
        self.post(METER,"bridge")
        self.assertTrue(self.fire("ld_cordon"))
        self.assertLess(self.s.vars["trust."+OSKAR],0)
        self.assertFalse(self.fire("ld_cordon"))
        self.assertTrue(self.offered(OSKAR,0,27))
        self.s.dead.add(METER)
        self.assertFalse(self.offered(OSKAR,0,27))
        self.assertFalse(self.fire("ld_upstairs"))

    def test_night_check_is_not_a_time_only_stealth_bypass(self):
        self.s.skills["sneak"]=40
        self.assertEqual(self.where(METER,2.08),SEAL)
        self.assertEqual(self.where(METER,3),HATCH)
        self.s.hour=2.08
        self.assertEqual(self.use(),["ld_guard"])
        self.post(METER,"seal")
        self.s.post_seconds[METER]=.01
        self.assertEqual(self.use(),["ld_guard"])
        self.s.post_seconds[METER]=.27
        self.s.skills["sneak"]=29
        self.assertEqual(self.use(),["ld_hear"])
        self.s.skills["sneak"]=30
        self.draw("ld_quiet")
        self.assertNotIn("ld_permit",self.s.flags)
        self.s.dead.add(METER)
        self.assertEqual(self.use(),["ld_empty"])

    def test_an_unwatched_cart_is_finite_even_with_a_dead_porter(self):
        self.s.dead.update([METER,OSKAR])
        self.ask()
        self.draw("ld_unwatched")
        self.assertFalse(self.offered(LAJOS,10,12))
        self.choose(LAJOS,10,23)
        self.assertFalse(self.fire("ld_begin"))
        self.post(LAJOS,"stair")
        self.assertTrue(self.fire("ld_upstairs"))
        self.assertNotIn("trust."+OSKAR,self.s.vars)
        self.assertNotIn("ls_key",self.s.flags)

    def test_visiting_the_house_is_not_the_death_of_a_resident(self):
        self.ask()
        self.s.map=LANDING
        self.assertFalse(self.fire("ld_loss"))
        self.assertTrue(self.offered(OSKAR,0,11))
        self.s.map=NINE
        self.s.items[WATER]=1
        self.assertTrue(self.offered(LAJOS,15,12))
        self.assertFalse(self.offered(LAJOS,15,23))
        self.assertEqual(self.s.quests[JOB],["active",0])
        self.s.dead.add(OSKAR)
        self.assertFalse(self.offered(LAJOS,15,12))
        self.assertTrue(self.offered(LAJOS,15,23))

    def test_killed_before_the_request_and_while_active(self):
        self.s.dead.add(LAJOS)
        self.assertFalse(self.fire("ld_begin"))
        self.assertFalse(self.fire("ld_loss"))
        self.assertFalse(self.offered(METER,0,20))
        self.assertNotIn(JOB,self.s.quests)
        self.s.dead.clear()
        self.ask()
        self.s.dead.add(LAJOS)
        self.assertTrue(self.fire("ld_loss"))
        self.assertEqual(self.s.quests[JOB][0],"failed")
        self.assertFalse(self.offered(METER,0,20))
        self.assertFalse(self.fire("ld_begin"))
        self.assertEqual(self.use("n9_tap"),["n9_off"])
        self.assertEqual(self.use(),["ld_guard"])

    def test_spilling_the_jar_en_route_does_not_create_a_witness_upstairs(self):
        self.ask()
        self.s.items[WATER]=1
        self.choose(LAJOS,10,12)
        self.s.dead.add(LAJOS)
        self.post(LAJOS,"stair")
        self.assertTrue(self.fire("ld_spilt"))
        self.assertFalse(self.fire("ld_loss"))
        self.assertFalse(self.fire("ld_upstairs"))
        self.assertFalse(self.offered(OSKAR,0,26))
        self.assertEqual(self.s.items[EMPTY],1)
        self.assertEqual(self.s.items[WATER],0)

    def test_wet_riser_is_a_solution_without_depleting_the_cart(self):
        self.ask()
        self.s.flags.update(("pw_set","pw_house","pw_tie"))
        self.choose(LAJOS,15,13)
        self.assertIn("ld_done",self.s.flags)
        self.assertNotIn("ld_drawn",self.s.flags)
        self.assertEqual(self.where(LAJOS),DOOR)
        self.post(LAJOS,"stair")
        self.assertTrue(self.fire("ld_upstairs"))
        self.s.map=LANDING
        self.assertFalse(self.offered(OSKAR,0,26))
        self.assertTrue(self.offered(OSKAR,0,13))
        self.s.map=NINE
        self.assertFalse(self.fire("ld_sill"))

    def test_yard_still_accepts_an_outside_bottle_but_wont_refill(self):
        self.s.flags.update(("pw_set","pw_yard"))
        self.s.items[WATER]=1
        self.assertFalse(self.offered(LAJOS,0,13))
        self.choose(LAJOS,0,12)
        self.assertTrue(self.fire("ld_begin"))
        self.assertEqual(self.use("n9_tap"),["n9_cut"])
        self.assertEqual(self.s.items[EMPTY],1)
        self.assertEqual(self.s.items[WATER],0)
        self.assertEqual(self.p.item(WATER).return_item,EMPTY)

    def test_one_bottle_lies_at_the_post_then_one_empty_per_fill(self):
        self.s.items[EMPTY]=2
        self.s.flags.update(("pw_set","pw_house","pw_riser"))
        for _ in range(2):
            self.assertTrue(self.fire("n9_flow"))
        self.assertEqual(self.use("n9_tap"),["n9_flow","n9_bottle"])
        self.assertEqual(self.s.items[EMPTY],2)
        for n in (1,2):
            self.assertEqual(self.use("n9_tap"),["n9_refill","n9_flow"])
            self.assertEqual(self.s.items[EMPTY],2-n)
            self.assertEqual(self.s.items[WATER],1+n)
        self.assertEqual(self.use("n9_tap"),["n9_flow"])
        self.assertEqual(self.s.items[WATER],3)

    def test_cash_favour_and_persuasion_do_not_stack(self):
        self.s.items["rpm_credits"]=3
        self.s.skills["speech"]=34
        self.s.faction_rep[CONTROL]=2
        self.assertFalse(self.offered(METER,0,12))
        self.assertFalse(self.offered(METER,0,13))
        self.s.skills["speech"]=35
        self.s.faction_rep[CONTROL]=3
        self.assertTrue(self.offered(METER,0,12))
        self.assertTrue(self.offered(METER,0,13))
        self.choose(METER,10,14)
        self.assertEqual(self.s.items["rpm_credits"],0)
        self.assertFalse(self.offered(METER,0,12))
        self.assertFalse(self.offered(METER,0,13))
        self.s.dead.add(METER)
        self.draw("ld_clear")

    def test_setdown_requires_arrival_and_a_crossing_not_just_handover(self):
        self.assertTrue(self.fire("ld_lift"))
        self.s.items[WATER]=1
        self.choose(LAJOS,0,12)
        self.assertFalse(self.fire("ld_sill"))
        self.s.map=LANDING
        self.assertFalse(self.fire("ld_still"))
        self.s.map=NINE
        self.assertTrue(self.fire("ld_lift"))
        self.post(LAJOS,"stair")
        self.assertTrue(self.fire("ld_upstairs"))
        self.assertTrue(self.fire("ld_sill"))
        self.assertEqual((self.events["ld_sill"].on,self.events["ld_sill"].target),
                         ("map_leave",LANDING))
        self.assertIn("ld_setdown",self.s.flags)
        for _ in range(2):
            self.s.map=LANDING
            self.assertTrue(self.fire("ld_still"))
            self.assertFalse(self.fire("ld_line"))
            self.s.map=NINE
            self.assertFalse(self.fire("ld_lift"))
            self.assertTrue(self.fire("ld_left"))
            self.assertFalse(self.fire("ld_sill"))

    def test_cordon_brings_washing_in_only_after_posting(self):
        self.ask()
        self.choose(METER,0,20)
        self.choose(METER,20,21)
        self.s.map=LANDING
        self.assertFalse(self.fire("ld_line"))
        self.s.map=NINE
        self.post(METER,"bridge")
        self.assertTrue(self.fire("ld_cordon"))
        self.s.map=LANDING
        self.assertTrue(self.fire("ld_line"))
        self.assertFalse(self.fire("ld_still"))
        rooms=list(records(landing.landing_c()))
        for name,count,hidden in (("ls_line",1,False),("ls_return",1,True),
                                  ("ls_dry",5,False),("ls_indoors",1,True),
                                  ("ls_dutyjar",1,True)):
            pieces=[p for p in rooms if p.get("targetname")==name]
            self.assertEqual(len(pieces),count,name)
            for piece in pieces:
                self.assertEqual(piece["classname"],"prop_dynamic_override")
                self.assertEqual(piece["solid"],"0")
                self.assertEqual(piece.get("StartDisabled","0"),str(int(hidden)))

    def test_guard_mix_and_usable_surfaces(self):
        guards = [n for n in self.p.npcs if n.actor.classname=="npc_metropolice"]
        self.assertEqual({cast.CAST[n.targetname] for n in guards if list(cast.voiced_lines(n))},
                         set(cast.MASKED))
        self.assertEqual({n.targetname for n in guards if not list(cast.voiced_lines(n))},
                         {"c27_viaduct"})
        m=nine.canal_nine()
        tagged={r["targetname"]:r for r in records(m) if "targetname" in r}
        for target in ("n9_cart","n9_seal"):
            self.assertEqual(tagged[target]["classname"],"func_button")
        self.assertEqual(tagged["n9_jar"]["StartDisabled"],"1")
        self.assertEqual(tagged["n9_jar"]["solid"],"0")
        self.assertIn("anim_attachment_RH",
                      next(raw for raw in m.entities if '"targetname" "n9_grip"' in raw))
        jet=tagged["n9_tail"]
        self.assertEqual(jet["StartDisabled"],"1")
        self.assertEqual(jet["solid"],"0")
        self.assertEqual(tagged["n9_pour"]["classname"],"logic_relay")
        self.assertNotIn("n9_pour",next(raw for raw in m.entities if '"targetname" "n9_cart"' in raw))
        self.assertNotEqual(jet["origin"],tagged["n9_stream"]["origin"])


if __name__=="__main__":
    unittest.main()
