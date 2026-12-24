#!/usr/bin/env python3
"""Halo 2 multiplayer weapons' damage values, read from the map files.

    h2_damage_table.py MCC_MAP [XBOX_MAP] [--markdown] [--all]

Reads every weapon (weap) of a Halo 2 map, its barrels, projectiles and
damage effects (jpt!), the multiplayer Spartan's and Elite's vitality and
the globals' damage table, with the offsets the Halo 2 mode's readers use
(port/linux/game/halo2/h2_weapons.c, h2_damage.c), and prints them. Given a
second map of the other kind (an MCC map, version 13, and an Xbox one,
version 8, either order) it prints the values side by side and marks every
difference. The maps are opened read-only; nothing is written.

The shots-to-kill columns are worked from the values with Halo 2's damage
rules as this port has them (h2_damage.c: DMG-1 the table, DMG-2 a shield's
overflow raw, DMG-3 the head): a body-only count and, for weapons whose
effect can cause headshots, a count that finishes with a headshot once the
shield is down. They are what the files say, not a measurement.
"""

import argparse
import os
import struct
import sys
import zlib

H2_BASE = 0x80061000
MCC_HEADER = 0x380
MCC_CHUNK = 0x40000


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def s16(b, o):
    return struct.unpack_from("<h", b, o)[0]


def f32(b, o):
    return struct.unpack_from("<f", b, o)[0]


class Tag:
    def __init__(self, cache, index, group, handle, address, size):
        self.cache, self.index, self.group, self.handle, self.address, self.size = cache, index, group, handle, address, size


class Cache:
    """One Halo 2 cache file: MCC (version 13, chunked deflate) or Xbox (version 8)."""

    def __init__(self, path, shared=True):
        self.path = path
        with open(path, "rb") as f:
            raw = f.read()
        if raw[:4] != b"daeh":
            raise ValueError("%s: not a Halo 2 map" % path)
        self.version = u32(raw, 4)
        self.shared = None
        if self.version == 13:
            self.kind = "mcc"
            total = u32(raw, 8)
            table, count = u32(raw, 0x310), u32(raw, 0x314)
            out = bytearray(raw[:MCC_HEADER])
            for i in range(count):
                csize, offset = u32(raw, table + 8 * i), u32(raw, table + 8 * i + 4)
                if csize & 0x80000000:
                    n = (-csize) & 0xFFFFFFFF
                    out += raw[offset:offset + n]
                else:
                    out += zlib.decompressobj(-15).decompress(raw[offset + 2:offset + csize])
            if len(out) != total:
                raise ValueError("%s: decompressed %d bytes, the header says %d" % (path, len(out), total))
            self.data = bytes(out)
            d = self.data
            self.index_offset = u32(d, 0x10)
            mask = u32(d, 0x2D0)
            self.data_address = (mask - self.index_offset) & 0xFFFFFFFF
            self.data_base = 0
            self.data_size = len(d)
            name_count, name_data, name_offsets = u32(d, 0x20), u32(d, 0x24), u32(d, 0x2C)
            self.names_blob = d[name_data:name_data + u32(d, 0x28)]
            self.name_offsets = [u32(d, name_offsets + 4 * i) for i in range(name_count)]
            tags = u32(d, self.index_offset + 8)
            self.tag_count = u32(d, self.index_offset + 0x18)
            self.entries_at = self.index_offset + tags
            self.strings = (u32(d, 0x30), u32(d, 0x34), u32(d, 0x38), u32(d, 0x3C))
            if shared and os.path.basename(path) != "shared.map":
                sp = os.path.join(os.path.dirname(path), "shared.map")
                if os.path.exists(sp):
                    self.shared = Cache(sp, shared=False)
        elif self.version == 8:
            self.kind = "xbox"
            d = self.data = raw
            index_offset, index_size = u32(d, 0x10), u32(d, 0x14)
            tag_data_size, resident = u32(d, 0x18), u32(d, 0x1C)
            self.index_offset = index_offset
            self.data_address = H2_BASE + resident - tag_data_size
            self.data_base = index_offset + index_size
            self.data_size = tag_data_size
            self.index_size = index_size
            name_count, name_data, name_offsets = u32(d, 0x2C0), u32(d, 0x2C4), u32(d, 0x2CC)
            self.names_blob = d[name_data:name_data + u32(d, 0x2C8)]
            self.name_offsets = [u32(d, name_offsets + 4 * i) for i in range(name_count)]
            tags = u32(d, index_offset + 8)
            self.tag_count = u32(d, index_offset + 0x18)
            self.entries_at = index_offset + (tags - H2_BASE)
            self.strings = (u32(d, 0x164), u32(d, 0x170), u32(d, 0x168), u32(d, 0x16C))
        else:
            raise ValueError("%s: version %d is neither MCC's (13) nor the Xbox's (8)" % (path, self.version))
        self.build = self.data[0x120:0x140].split(b"\0")[0].decode("latin-1") if self.kind == "xbox" else ""

    # (addresses)
    def offset(self, address, size=4):
        a = (address - self.data_address) & 0xFFFFFFFF
        if a + size <= self.data_size:
            return self.data_base + a
        if self.kind == "xbox" and address >= H2_BASE and address - H2_BASE + size <= self.index_size:
            return self.index_offset + (address - H2_BASE)
        return None

    def at(self, address, size=4):
        o = self.offset(address, size)
        if o is not None:
            return self, o
        if self.shared:
            return self.shared.at(address, size)
        return None, None

    def r32(self, address):
        c, o = self.at(address)
        return u32(c.data, o) if c else 0

    def rf(self, address):
        c, o = self.at(address)
        return f32(c.data, o) if c else 0.0

    def r16(self, address):
        c, o = self.at(address, 2)
        return s16(c.data, o) if c else 0

    def block(self, address):
        """(count, elements address)"""
        n = self.r32(address)
        return (n, self.r32(address + 4)) if 0 < n < 0x100000 else (0, 0)

    # (tags)
    def tag(self, index):
        if index < 0 or index >= self.tag_count:
            return None
        e = self.entries_at + 16 * index
        group, handle, address, size = struct.unpack_from("<4sIII", self.data, e)
        t = Tag(self, index, group[::-1].decode("latin-1"), handle, address, size)
        if self.kind == "mcc" and not address and self.shared:
            s = self.shared.tag(index)
            if s and s.handle == handle and s.address:
                t.address, t.size = s.address, s.size
        return t

    def name(self, index):
        if index < 0 or index >= len(self.name_offsets):
            return ""
        o = self.name_offsets[index]
        return self.names_blob[o:self.names_blob.index(b"\0", o)].decode("latin-1")

    def reference(self, address):
        """a tag reference's tag index (its handle at +4), None"""
        handle = self.r32(address + 4)
        if handle == 0xFFFFFFFF:
            return None
        t = self.tag(handle & 0xFFFF)
        return t.index if t and t.handle == handle else None

    def string(self, sid):
        if not sid or sid == 0xFFFFFFFF:
            return ""
        count, data, size, offsets = self.strings
        i = sid & 0xFFFFFF
        if i >= count:
            return "?%x" % sid
        at = u32(self.data, offsets + 4 * i)
        end = self.data.index(b"\0", data + at)
        return self.data[data + at:end].decode("latin-1")

    def tags_of(self, group):
        for i in range(self.tag_count):
            t = self.tag(i)
            if t and t.group == group:
                yield t

    def find(self, group, name):
        for t in self.tags_of(group):
            if self.name(t.index) == name:
                return t
        return None


# ---------- the readers (offsets: h2_weapons.c, h2_damage.c)

JPT_FLAGS = {1: "headshot", 6: "only shields", 9: "skips shields"}


def damage_effect(c, index):
    if index is None:
        return None
    t = c.tag(index)
    if not t or not t.address:
        return None
    a = t.address
    flags = c.r32(a + 0x14)
    return {
        "tag": c.name(index),
        "radius": (c.rf(a + 0x0), c.rf(a + 0x4)),
        "category": c.r16(a + 0x12),
        "flags": flags,
        "aoe core": c.rf(a + 0x18),
        "lower": c.rf(a + 0x1C),
        "upper": (c.rf(a + 0x20), c.rf(a + 0x24)),
        "acceleration": c.rf(a + 0x40),
        "general": c.string(c.r32(a + 0x50)),
        "specific": c.string(c.r32(a + 0x54)),
        "groups": (c.r32(a + 0x50), c.r32(a + 0x54)),
        "headshot": bool(flags & 2),
    }


def projectile(c, index):
    if index is None:
        return None
    t = c.tag(index)
    if not t or not t.address:
        return None
    a = t.address
    return {
        "tag": c.name(index),
        "flags": c.r32(a + 0xBC),
        "timer": (c.rf(a + 0xD4), c.rf(a + 0xD8)),
        "maximum range": c.rf(a + 0xE0),
        "air damage range": (c.rf(a + 0x168), c.rf(a + 0x16C)),
        "velocity": (c.rf(a + 0x17C), c.rf(a + 0x180)),
        "impact": damage_effect(c, c.reference(a + 0x148)),
        "detonation": damage_effect(c, c.reference(a + 0x100)),
        "attached": damage_effect(c, c.reference(a + 0x108)),
        "super": damage_effect(c, c.reference(a + 0x118)),
    }


def weapon(c, t):
    a = t.address
    w = {"tag": c.name(t.index)}
    n, mag = c.block(a + 0x2C0)
    w["magazine"] = (c.r16(mag + 0xA), c.r16(mag + 0xC)) if n else (0, 0)
    n, trig = c.block(a + 0x2C8)
    w["triggers"] = n
    primary = c.r16(trig + 8) if n else 0
    n, barrels = c.block(a + 0x2D0)
    w["barrels"] = []
    for k in range(n):
        b = barrels + 0xEC * k
        w["barrels"].append({
            "rate": (c.rf(b + 4), c.rf(b + 8)),
            "shots per fire": c.r16(b + 0x1C),
            "fire recovery": c.rf(b + 0x20),
            "rounds per shot": c.r16(b + 0x2A),
            "projectiles per shot": c.r16(b + 0x6A),
            "error": (c.rf(b + 0x74), c.rf(b + 0x78)),
            "projectile": projectile(c, c.reference(b + 0x8C)),
        })
    w["primary barrel"] = primary if 0 <= primary < n else 0
    melee = c.reference(a + 0x1BC)
    if melee is None:
        melee = c.reference(a + 0x190)
    w["melee"] = damage_effect(c, melee)
    w["lunge"] = damage_effect(c, c.reference(a + 0x1EC))
    w["melee pyramid"] = tuple(c.rf(a + 0x1B0 + 4 * i) for i in range(3))
    w["autoaim"] = (c.rf(a + 0x208), c.rf(a + 0x20C))
    w["magnetism"] = (c.rf(a + 0x210), c.rf(a + 0x214))
    return w


def vitality(c, bipd):
    """a biped's (its hlmt's damage info) body and shield vitality and global materials"""
    t = c.find("bipd", bipd)
    if not t:
        return None
    model = c.reference(t.address + 0x34)
    if model is None:
        return None
    m = c.tag(model)
    n, info = c.block(m.address + 0x60)
    if not n:
        return None
    return {"body": c.rf(info + 0x28), "shield": c.rf(info + 0x8C),
            "body material": c.r32(info + 4), "shield material": c.r32(info + 0x90)}


def globals_tables(c):
    g = c.find("matg", "globals\\globals")
    if not g:
        return None, None
    n, mats = c.block(g.address + 0x150)
    materials = {}
    for i in range(n):
        at = mats + 0xB4 * i
        materials[c.r32(at)] = (c.r32(at + 0x10), c.r32(at + 0x14))
    n, table = c.block(g.address + 0xD0)
    groups = {}
    if n:
        gn, ge = c.block(table)
        for j in range(gn):
            at = ge + 0xC * j
            mn, mods = c.block(at + 4)
            groups[c.r32(at)] = {c.r32(mods + 8 * m): c.rf(mods + 8 * m + 4) for m in range(mn)}
    return materials, groups


def multiplier(materials, groups, effect, material):
    """DMG-1: the effect's two groups' modifiers on the material's two armors, multiplied"""
    if not effect or material not in materials:
        return 1.0
    armor = materials[material]
    result = 1.0
    for g in effect["groups"]:
        mods = groups.get(g)
        if mods is None:
            continue
        for a in armor:
            if a in mods:
                result *= mods[a]
    return result


def shots(per_hit_shield, per_hit_body, raw, shield, body, headshot):
    """hits to kill (a hit doing raw points, per_hit_shield of them to the shield, per_hit_body to the body;
    a shield's overflow reaches the body as raw x body multiplier - DMG-2); headshot: once the shield is down,
    the next hit kills, and so does a hit that breaks the shield with points left over (the battle rifle's
    "3 bursts and a headshot": the 12th round takes the shield's last 4 and goes on into the head)"""
    if raw <= 0 or (per_hit_body <= 0 and per_hit_shield <= 0):
        return None
    s, b, n = shield, body, 0
    while n < 200:
        n += 1
        if s <= 0 and headshot:
            return n
        if s > 0:
            dealt = raw * per_hit_shield
            if dealt >= s:
                left = raw * (1 - s / dealt)
                s = 0
                if headshot and left > 0:
                    return n
                b -= left * per_hit_body
            else:
                s -= dealt
        else:
            b -= raw * per_hit_body
        if b <= 0:
            return n
    return None


# ---------- the report

MP_WEAPONS = ("battle_rifle", "smg", "magnum", "plasma_pistol", "plasma_rifle", "needler", "shotgun", "sniper_rifle",
              "beam_rifle", "covenant_carbine", "rocket_launcher", "brute_shot", "energy_blade", "flak_cannon",
              "brute_plasma_rifle", "sentinel_beam", "frag_grenade", "plasma_grenade")


def rows(c, all_weapons=False):
    """name -> {field: value}: every weapon's values flattened"""
    out = {}
    materials, groups = globals_tables(c)
    spartan = vitality(c, "objects\\characters\\masterchief\\masterchief_mp")
    elite = vitality(c, "objects\\characters\\elite\\elite_mp")
    for who, v in (("spartan_mp", spartan), ("elite_mp", elite)):
        if v:
            out["(" + who + ")"] = {"body": v["body"], "shield": v["shield"],
                                    "body material": c.string(v["body material"]),
                                    "shield material": c.string(v["shield material"])}

    def effect_fields(prefix, e, r):
        if not e:
            return
        r[prefix + "tag"] = e["tag"].split("\\")[-1]
        r[prefix + "damage"] = "%g / %g-%g" % (e["lower"], e["upper"][0], e["upper"][1])
        r[prefix + "radius"] = "%g-%g" % e["radius"]
        r[prefix + "accel"] = round(e["acceleration"], 4)
        r[prefix + "flags"] = "%x" % e["flags"]
        r[prefix + "groups"] = "%s/%s" % (e["general"], e["specific"])
        if spartan:
            r[prefix + "x shield"] = round(multiplier(materials, groups, e, spartan["shield material"]), 4)
            r[prefix + "x body"] = round(multiplier(materials, groups, e, spartan["body material"]), 4)

    seen = set()
    for t in c.tags_of("weap"):
        name = c.name(t.index)
        short = name.split("\\")[-1]
        if not all_weapons and short not in MP_WEAPONS:
            continue
        if short in seen:
            short = name
        seen.add(short)
        if not t.address:
            continue
        w = weapon(c, t)
        r = {"magazine": "%d/%d" % w["magazine"]}
        for k, b in enumerate(w["barrels"]):
            p = "b%d " % k
            r[p + "rate"] = "%g-%g" % b["rate"]
            r[p + "shots per fire"] = b["shots per fire"]
            r[p + "fire recovery"] = round(b["fire recovery"], 4)
            r[p + "projectiles"] = b["projectiles per shot"]
            r[p + "error"] = "%.4f-%.4f" % b["error"]
            pr = b["projectile"]
            if pr:
                r[p + "proj"] = pr["tag"].split("\\")[-1]
                r[p + "velocity"] = "%g-%g" % pr["velocity"]
                r[p + "air damage range"] = "%g-%g" % pr["air damage range"]
                r[p + "maximum range"] = pr["maximum range"]
                for part in ("impact", "detonation", "attached", "super"):
                    effect_fields(p + part + " ", pr[part], r)
        effect_fields("melee ", w["melee"], r)
        effect_fields("lunge ", w["lunge"], r)
        r["melee pyramid"] = "%.3f %.3f %.3f" % w["melee pyramid"]
        r["autoaim"] = "%.4f rad %.2f wu" % w["autoaim"]
        r["magnetism"] = "%.4f rad %.2f wu" % w["magnetism"]
        out[short] = r
        # (the files' shots to kill on the multiplayer Spartan)
        if spartan and w["barrels"]:
            b = w["barrels"][w["primary barrel"]]
            pr = b["projectile"]
            e = pr and (pr["impact"] or pr["detonation"])
            if e:
                raw = e["upper"][1] * max(1, b["projectiles per shot"])
                ms = multiplier(materials, groups, e, spartan["shield material"])
                mb = multiplier(materials, groups, e, spartan["body material"])
                r["hits to kill (body)"] = shots(ms, mb, raw, spartan["shield"], spartan["body"], False)
                if e["headshot"]:
                    r["hits to kill (head finish)"] = shots(ms, mb, raw, spartan["shield"], spartan["body"], True)
        if spartan and w["melee"]:
            e = w["melee"]
            ms = multiplier(materials, groups, e, spartan["shield material"])
            mb = multiplier(materials, groups, e, spartan["body material"])
            for label, raw in (("melee hits (lower)", e["lower"]), ("melee hits (upper)", e["upper"][1])):
                r[label] = shots(ms, mb, raw, spartan["shield"], spartan["body"], False)
        if spartan and w["lunge"]:
            e = w["lunge"]
            ms = multiplier(materials, groups, e, spartan["shield material"])
            mb = multiplier(materials, groups, e, spartan["body material"])
            r["lunge hits (upper)"] = shots(ms, mb, e["upper"][1], spartan["shield"], spartan["body"], False)
    # (grenades: their projectiles)
    for t in c.tags_of("proj"):
        name = c.name(t.index)
        short = name.split("\\")[-1]
        if short not in ("frag_grenade", "plasma_grenade") or not t.address:
            continue
        pr = projectile(c, t.index)
        r = {"timer": "%g-%g" % pr["timer"], "velocity": "%g-%g" % pr["velocity"]}
        for part in ("impact", "detonation", "attached", "super"):
            effect_fields(part + " ", pr[part], r)
        if spartan:
            for part in ("detonation", "attached"):
                e = pr[part]
                if e:
                    ms = multiplier(materials, groups, e, spartan["shield material"])
                    mb = multiplier(materials, groups, e, spartan["body material"])
                    r[part + " kills at 0 wu"] = shots(ms, mb, e["upper"][1], spartan["shield"], spartan["body"], False) == 1
        out["(grenade) " + short] = r
    return out


def print_materials(c):
    """the globals' materials block (0x150, 0xB4 each: name 0, parent 4, old type 0xC, armors 0x10/0x14) and its
    damage table (0xD0: groups of 0xC - name, modifiers of 8 - armor, multiplier)"""
    g = c.find("matg", "globals\\globals")
    print("# %s (%s)" % (os.path.basename(c.path), c.kind))
    n, mats = c.block(g.address + 0x150)
    for i in range(n):
        at = mats + 0xB4 * i
        print("material %-44s parent %-32s old type %2d  armor %s / %s" % (
            c.string(c.r32(at)), c.string(c.r32(at + 4)) or "-", c.r16(at + 0xC),
            c.string(c.r32(at + 0x10)) or "-", c.string(c.r32(at + 0x14)) or "-"))
    _, groups = globals_tables(c)
    for gid, mods in groups.items():
        print("group %-20s %s" % (c.string(gid) or "-", " ".join("%s=%g" % (c.string(a), v) for a, v in mods.items())))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("maps", nargs="+", help="one map, or an MCC map and an Xbox map to compare")
    parser.add_argument("--all", action="store_true", help="every weapon, not the multiplayer ones only")
    parser.add_argument("--markdown", action="store_true", help="a Markdown table")
    parser.add_argument("--differences", action="store_true", help="(two maps) the differing rows only")
    parser.add_argument("--materials", action="store_true",
                        help="the globals' materials (name, parent, old type, armors) and damage table, per map")
    args = parser.parse_args()
    caches = [Cache(p) for p in args.maps[:2]]
    if args.materials:
        for c in caches:
            print_materials(c)
        return
    tables = [rows(c, args.all) for c in caches]
    heads = ["%s %s%s" % (os.path.basename(c.path), c.kind, (" " + c.build) if c.build else "") for c in caches]
    lines = []
    if args.markdown:
        lines.append("| weapon | field | " + " | ".join(heads) + (" | |" if len(caches) > 1 else " |"))
        lines.append("|---|---|" + "---|" * len(caches) + ("---|" if len(caches) > 1 else ""))
    else:
        lines.append("\t".join(["weapon", "field"] + heads))
    differences = 0
    for name in sorted(set().union(*[t.keys() for t in tables])):
        fields = []
        for t in tables:
            for f in t.get(name, {}):
                if f not in fields:
                    fields.append(f)
        for f in fields:
            values = [str(t.get(name, {}).get(f, "-")) for t in tables]
            differ = len(values) > 1 and len(set(values)) > 1
            differences += differ
            if args.differences and not differ:
                continue
            if args.markdown:
                lines.append("| %s | %s | %s |%s" % (name, f, " | ".join(values), (" **differs** |" if differ else " |") if len(values) > 1 else ""))
            else:
                lines.append("\t".join([name, f] + values + (["DIFFERS"] if differ else [])))
    print("\n".join(lines))
    if len(caches) > 1:
        print("\n%d differences" % differences, file=sys.stderr)


if __name__ == "__main__":
    main()
