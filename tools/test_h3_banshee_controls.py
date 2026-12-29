"""Halo 3's Banshee flown as the game's fighter control has it (#3841).

- its strafe: the fighter block's second speed (0x24..0x30: left and right
  limits, then the rates away from and back toward rest), not the forward
  limit with the strafe's two limits read as its rates
  (port/linux/game/halo2/h3_vehicles.c);
- its tricks' wait and lengths and its dive scale from the block on a Halo 3
  level (2.2 s, 1.8 s, 0), Halo 2's constants kept on a Halo 2 level
  (h2_vehicle_physics.c);
- no turn cap of its own, and the governor's trick chosen as the force
  model chooses it, 2.2 s apart (h3_spec_vehicles.c);
- HALO_H3_FIGHTER_TAG=0 undoes all of it.

These read the source."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port/linux/game/halo2"
VEHICLES = (HALO2 / "h3_vehicles.c").read_text(encoding="latin-1")
PHYSICS = (HALO2 / "h2_vehicle_physics.c").read_text(encoding="latin-1")
SPEC = (HALO2 / "h3_spec_vehicles.c").read_text(encoding="latin-1")


def fighter_branch():
    start = VEHICLES.index("else if (types[q].offset == H3V_VEHI_FIGHTER)")
    return VEHICLES[start:VEHICLES.index("else if (types[q].offset == H3V_VEHI_TANK)", start)]


def test_the_strafe_is_the_blocks_second_speed():
    branch = fighter_branch()
    assert "p->slide[q] = fabsf(h3_cache_readf(cache, at + 0x24 + 4 * q));" in branch
    # (the old reading kept only behind the switch)
    old = branch.index("p->slide[0] = p->slide[1] = p->speed[0];")
    assert branch.rfind('getenv("HALO_H3_FIGHTER_TAG")', 0, old) > branch.index("at + 0x24 + 4 * q")


def test_halo2_keeps_its_fighter_constants():
    assert "#define H2VP_TRICK_WAIT 1.5f" in PHYSICS
    assert "#define H2VP_DIVE_CLIMB 0.4f" in PHYSICS
    assert re.search(r"static boolean h2vp_h3_fighter\(void\)\n\{.*?return h2vp\.halo3 && on;", PHYSICS, re.S)
    for use in ("h2vp_h3_fighter() ? H2VP_H3_TRICK_WAIT : H2VP_TRICK_WAIT",
                "h2vp_h3_fighter() ? H2VP_H3_DIVE_CLIMB : H2VP_DIVE_CLIMB",
                "if (h2vp_h3_fighter() && s->trick)"):
        assert use in PHYSICS, use
    assert "#define H2VP_H3_TRICK_WAIT 2.2f" in PHYSICS
    assert "#define H2VP_H3_TRICK_SECONDS 1.8f" in PHYSICS
    assert "#define H2VP_H3_DIVE_CLIMB 0.0f" in PHYSICS


def test_the_banshee_has_no_turn_cap_of_its_own():
    row = re.search(r'\{ "banshee", SV_BANSHEE, [^\n]*\n\t\t([^\n]*)', SPEC).group(1)
    assert row.split(",")[3].strip() == "0.0f", row
    assert "rule->kind == SV_BANSHEE && !sv_fighter_tag() ? 127.0f : rule->yaw_cap_degrees" in SPEC
    assert "if (apply && sv_yaw_cap(rule) > 0.0f &&" in SPEC


def test_the_governors_trick_is_the_force_models():
    start = SPEC.index("static boolean sv_banshee_trick(")
    body = SPEC[start:SPEC.index("\n}\n", start)]
    for text in ("fabs(i) > 0.75f || fabs(j) > 0.7f", "direction >= 2.5132742f && direction <= 3.7699113f",
                 "direction >= 0.08726646f && direction <= 6.195919f", "SV_TRICK_GAP_SECONDS * TICKS_PER_SECOND"):
        assert text in body, text
    assert "#define SV_TRICK_GAP_SECONDS 2.2f" in SPEC


def test_halo3s_own_fighter_flies_the_banshee():
    """(h2_vehicle_physics.c h3vp_fighter) on a Halo 3 level a Banshee - the alien fighter block, not the
    Hornet's VTOL block - flies by the port of Halo 3's fighter, the governor stepping aside;
    HALO_H3_FIGHTER=0 as before"""
    branch = fighter_branch()
    assert "p->has_h3_fighter = 1;" in branch
    vtol = VEHICLES[VEHICLES.index("else if (types[q].offset == H3V_VEHI_VTOL)"):]
    assert "has_h3_fighter" not in vtol[:vtol.index("\n\t\t}\n")]
    assert "d->type == H2VP_VEHICLE_TYPE_FIGHTER && d->has_h3_fighter && h3vp_fighter_on()" in PHYSICS
    assert 'on = !(getenv("HALO_H3_FIGHTER") && !atoi(getenv("HALO_H3_FIGHTER")));' in PHYSICS
    assert "if (h2vp.halo3 && vp1 == VP1_NONE && !h3_fighter)" in PHYSICS
    assert "h3vp_fighter(s, vehicle, &step, vehicle_index, brake_control, power, physics->gravity_scale);" in PHYSICS
    # (the spin set on the body, as havok_vehicle_physics_update sets it)
    assert "vehicle->object.angular_velocity = s->h3_spin;" in PHYSICS
    # (the governor's walls kept, the rest skipped)
    govern = SPEC[SPEC.index("void h3_spec_vehicle_govern(long vehicle_index, boolean grounded)\n{"):]
    assert govern.index("sw_walls(vehicle_index") < govern.index("if (h3vp_fighter_flying(vehicle_index, NULL))")
    # (the source credited)
    assert "Aaron Summers' (summers-aaron) Halo 3 decomp, commit f0728e3" in PHYSICS


def test_the_fighters_rules_are_halo_3s():
    start = PHYSICS.index("static void h3vp_fighter(")
    body = PHYSICS[start:PHYSICS.index("\n}\n", start)]
    for text in ("f[H3VP_CRUISING_THROTTLE]", "0.5890486f", "6.086836f", "0.19634955f", "* -0.7f",
                 "f[H3VP_TURN_RATE] / 3.1415927f", "f[H3VP_GUN_PITCH]", "s->h3_lift *= 1.0f - PIN(velocity.k, 0.0f, 1.0f) * 0.2f"):
        assert text in body, text
    asked = PHYSICS[PHYSICS.index("static unsigned char h3vp_trick_asked("):]
    for text in ("fabs(throttle) > 0.75f || fabs(steering) > 0.7f", "angle >= 2.5132742f && angle <= 3.7699113f",
                 "angle >= 0.08726646f && angle <= 6.195919f"):
        assert text in asked, text


# ---- the bomb on its own button (#4444) ----
#
# Both originals fire a weapon trigger from the press its tag's input names
# (Halo 2: Kirk's halo2-decompiled, weapons.cpp, the trigger's input @4;
# Halo 3: Aaron Summers' decomp, commit f0728e3, weapons.cpp weapon_update,
# trigger_down[input]). The Banshee's bomb trigger has input 2, the B button;
# the left trigger is the boost. This engine's secondary trigger was the left
# trigger's, so a boost fired the bomb.

H2VEHICLES = (HALO2 / "h2_vehicles.c").read_text(encoding="latin-1")
BOOST = (HALO2 / "h2_vehicle_boost.c").read_text(encoding="latin-1")
WEAPONS3 = (HALO2 / "h3_weapons.c").read_text(encoding="latin-1")
UNITS = (ROOT / "source/units/units.c").read_text(encoding="latin-1")


def function_body(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


def test_the_trigger_input_is_read_from_the_weapon_tag():
    # Halo 3: s_weapon_trigger_definition's input at +4
    assert re.search(r"H3W_TRIGGER_INPUT = 0x4,", WEAPONS3)
    assert "triggers + H3W_TRIGGER_INPUT" in VEHICLES
    assert "v->gun2_input = secondary_input;" in VEHICLES
    # Halo 2: the weap triggers at 0x2C8, 0x40 each, the input at +4
    body = function_body(H2VEHICLES, "H2_ALIGN static void h2v_gun2_input_read(")
    for text in ("0x2C8", "0x40", "+ 4"):
        assert text in body, text


def test_only_a_melee_input_puts_the_trigger_on_melee():
    line = "v->physics.secondary_on_melee = v->gun2_rate > 0.0f && v->gun2_input == 2 ? 1 | (v->gun2_no_boost_fire ? 2 : 0) : 0;"
    assert line in VEHICLES
    assert line in H2VEHICLES


def test_a_gun_that_cannot_fire_while_boosting_holds_its_bomb():
    # weap flag 19 (Halo 2's Banshee gun has it, Halo 3's not): Kirk's
    # weapons.cpp and Aaron's weapon_barrel_can_fire check it against the boost
    assert "v->gun2_no_boost_fire = (h2_cache_read32(cache, gun_address + 0x12C) & (1UL << 19)) != 0;" in H2VEHICLES
    assert "v->gun2_no_boost_fire = (h3_cache_read32(cache, t.address + H3W_WEAP_FLAGS) & (1UL << 19)) != 0;" in VEHICLES
    body = function_body(BOOST, "void h2_vehicle_gunner_triggers(")
    assert "secondary_on_melee & 2) &&\n\t\th2_vehicle_boost_value(vehicle_index) > 0.0f" in body


def test_the_vehicle_takes_its_secondary_trigger_from_the_gunners_melee():
    body = function_body(BOOST, "void h2_vehicle_gunner_triggers(")
    assert "gunner->unit.player_index == NONE || !h2_vehicle_secondary_on_melee(vehicle_index)" in body
    assert "TEST_FLAG(gunner->unit.control_flags, _unit_control_use_equipment_bit)" in body
    assert "SET_FLAG(vehicle->unit.control_flags, _unit_control_weapon_secondary_trigger_bit, now)" in body
    # (only Halo 2 and Halo 3 levels: a Halo 1 level's vehicles untouched)
    on = function_body(BOOST, "boolean h2_vehicle_secondary_on_melee(long vehicle_index)")
    assert "h2vb.halo3" in on and '"h2\\\\", 3' in on


def test_units_calls_it_after_the_gunner_mask():
    mask = UNITS.index("UNIT_CONTROL_GUNNER_MASK")
    call = UNITS.index("h2_vehicle_gunner_triggers(unit_index, unit, gunner_unit);")
    assert mask < call < mask + 2000
    assert UNITS.rfind("HALO2({", 0, call) > mask


def test_the_halo3_bomb_carries_halo3s_damage_and_hurts_its_owner():
    # Halo 3's banshee_bomb_explosion: 140 out to 0.75..1.5, its "does not
    # hurt owner" bit clear (damage.cpp area_effect_damage_consider_object
    # skips the owner only with that bit), so the flags are copied as read.
    assert "v->gun2_h3_flags = dj.flags;" in VEHICLES
    body = function_body(VEHICLES, "H2_ALIGN static boolean h3v_bomb_damage_write(")
    assert "j.flags = v->gun2_h3_flags;" in body
    assert "h3w_jpt_write(r, root, &j);" in body
    # (written on the bomb's own copy of the kit rocket's explosion, not the
    # rocket launcher's own damage tag)
    assert "h2w_tag_copy(r, from, sizeof(struct damage_effect_definition), 'jpt!')" in H2VEHICLES
    assert "h3v_bomb_damage_write(r, damage_root, v);" in H2VEHICLES
