#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 The Chupathingy contributors
# SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
# SPDX-License-Identifier: GPL-3.0-or-later
"""tag_diff.py: the same map read from its two sources, every shared tag
compared field by field, per tag group.

  Halo 2: the Xbox's (cache version 8)  vs MCC's (version 13)
  Halo 3: the 360's  (version 11, big)  vs MCC's (version 13)

  python3 tools/tag_diff.py --title h2 --plugins ASSEMBLY/src/Assembly/Plugins \\
      --xbox XBOX_MAPS --mcc MCC_MAPS lockout midship [-o diff.md] [--json out.json]
  python3 tools/tag_diff.py --title h3 --plugins ... --xbox X360_MAPS --mcc MCC_MAPS guardian

Every tag both maps have (same group, same name) lands in one bucket:

  same          the same layout and the same values
  layout only   the same values; the fields moved, grew, swapped byte order,
                or only unnamed bytes differ (padding, runtime words)
  value changed a named field's value differs (a number, a flag, a string
                id's text, a tag reference's target, a block's count, data)
  mcc only / xbox only  the tag is in one map alone

and each group says whether its fields are gameplay (Xbox wins, also for
MCC maps) or presentation (each map keeps its own) - the GAMEPLAY and
PRESENTATION sets below; MIXED groups are split per field by name.

The layouts come from the public Assembly plugins (XboxChaos/Assembly,
GPL-3.0: Plugins/Halo2Xbox and Halo2 for the Xbox, Halo2MCC and Halo2 for
MCC, Halo3 for the 360, Halo3MCC and Halo3 for MCC), read at run time as a
reference for field names, offsets and types only, as tools/h3_x360_tables.py
reads them; nothing of Assembly is in this file. The file formats are our
readers' (port/linux/game/halo2/h2_cache.c, port/linux/game/halo2/h3_cache.c and
h3_x360.c). Maps are read in place, never written.

--updates (Halo 2): the Xbox's last title update's values instead, one row
each of port/linux/game/halo2/h2_xbox_tags.c's table, read from the Xbox
disc's map, the table, and MCC's map side by side (and checked against the
update's default.xbe at the table's offsets, with --xbe):

  python3 tools/tag_diff.py --title h2 --updates --xbox XBOX_MAPS --mcc MCC_MAPS \\
      [--xbe UPDATE/default.xbe] lockout beavercreek [-o updates.md]

Not compared: the Xbox's structure BSPs and lightmaps (sbsp, ltmp: loaded one
at a time into their own room, not in the tag data), the 360's sLdT / MCC's
Lbsp (the lightmap BSPs, a block on one side and tags on the other), and
resource pages (textures.dat, the 360's and MCC's zone pages): tags only.
"""
import argparse
import collections
import difflib
import json
import math
import mmap
import os
import re
import struct
import sys
import xml.etree.ElementTree as ET
import zlib

# ---------- plugin layouts

# field classes
C_NUM, C_RAW, C_REF, C_BLOCK, C_DATA, C_SID, C_SKIP, C_DATUM = range(8)

# type: (size, class, struct format per element or None)
SIMPLE = {
    'int8': (1, C_NUM, 'b'), 'uint8': (1, C_NUM, 'B'), 'flags8': (1, C_NUM, 'B'), 'enum8': (1, C_NUM, 'b'),
    'int16': (2, C_NUM, 'h'), 'uint16': (2, C_NUM, 'H'), 'flags16': (2, C_NUM, 'H'), 'enum16': (2, C_NUM, 'h'),
    'int32': (4, C_NUM, 'i'), 'uint32': (4, C_NUM, 'I'), 'flags32': (4, C_NUM, 'I'), 'enum32': (4, C_NUM, 'i'),
    'float32': (4, C_NUM, 'f'), 'degree': (4, C_NUM, 'f'), 'color32': (4, C_NUM, 'I'),
    'undefined': (4, C_RAW, None), 'stringid': (4, C_SID, None), 'datum': (4, C_DATUM, None),
    'int64': (8, C_NUM, 'q'), 'uint64': (8, C_SKIP, None),
    'point2': (8, C_NUM, 'ff'), 'vector2': (8, C_NUM, 'ff'), 'degree2': (8, C_NUM, 'ff'),
    'rangef': (8, C_NUM, 'ff'), 'ranged': (8, C_NUM, 'ff'),
    'point3': (12, C_NUM, 'fff'), 'vector3': (12, C_NUM, 'fff'), 'degree3': (12, C_NUM, 'fff'),
    'plane2': (12, C_NUM, 'fff'),
    'plane3': (16, C_NUM, 'ffff'), 'vector4': (16, C_NUM, 'ffff'), 'quaternion': (16, C_NUM, 'ffff'),
    'rect16': (8, C_NUM, 'hhhh'), 'range16': (4, C_NUM, 'hh'), 'point16': (4, C_NUM, 'hh'), 'quat16': (8, C_NUM, 'hhhh'),
    'shader': (4, C_SKIP, None),
}
SKIP_ELEMENTS = {'comment', 'revisions', 'revision', 'option', 'bit', 'uniclist'}

# the generations' reference, block and data field shapes:
# (reference size, its group's offset, its datum's), (block size, count, pointer), (data size, its size's offset, pointer's)
GEN = {
    'h2': {'ref': (8, 0, 4), 'block': (8, 0, 4), 'data': (8, 0, 4)},
    'h3': {'ref': (16, 0, 0xC), 'block': (12, 0, 4), 'data': (20, 0, 0xC)},
}


class Field:
    __slots__ = ('name', 'type', 'offset', 'size', 'cls', 'fmt', 'element_size', 'children', 'key')

    def __init__(self, name, type_, offset, size, cls, fmt=None, element_size=0, children=None):
        self.name, self.type, self.offset, self.size, self.cls, self.fmt = name, type_, offset, size, cls, fmt
        self.element_size, self.children = element_size, children or []
        self.key = (re.sub(r'[^a-z0-9]', '', name.lower()), {C_BLOCK: 'B', C_REF: 'R', C_DATA: 'D'}.get(cls, 'S'))


def parse_fields(node, gen):
    out = []
    for e in node:
        t = e.tag.lower()
        if t in SKIP_ELEMENTS:
            continue
        off = e.get('offset')
        if off is None:
            continue
        off = int(off, 0)
        name = e.get('name', '')
        if t == 'tagblock':
            out.append(Field(name, t, off, GEN[gen]['block'][0], C_BLOCK, element_size=int(e.get('elementSize'), 0),
                             children=parse_fields(e, gen)))
        elif t in ('ascii', 'hexstring', 'utf16', 'raw'):
            out.append(Field(name, t, off, int(e.get('size', e.get('length', '0')), 0), C_RAW,
                             fmt='utf16' if t == 'utf16' else None))
        elif t == 'colorf':
            n = 4 if e.get('alpha') == 'true' else 3
            out.append(Field(name, t, off, 4 * n, C_NUM, 'f' * n))
        elif t == 'tagref':
            if e.get('withgroup', e.get('withGroup')) == 'false':
                out.append(Field(name, t, off, 4, C_REF, fmt='datum'))
            else:
                out.append(Field(name, t, off, GEN[gen]['ref'][0], C_REF))
        elif t == 'dataref':
            out.append(Field(name, t, off, GEN[gen]['data'][0], C_DATA))
        elif t in SIMPLE:
            size, cls, fmt = SIMPLE[t]
            out.append(Field(name, t, off, size, cls, fmt))
        else:
            raise SystemExit('tag_diff: unknown plugin field type %s' % e.tag)
    out.sort(key=lambda f: f.offset)
    return out


class Plugins:
    """a title's two sources' layouts: each group's root struct from the
    first folder that has its plugin"""

    def __init__(self, root, title):
        self.gen = title
        if title == 'h2':
            self.dirs = {'xbox': ['Halo2Xbox', 'Halo2'], 'mcc': ['Halo2MCC', 'Halo2']}
        else:
            self.dirs = {'xbox': ['Halo3'], 'mcc': ['Halo3MCC', 'Halo3']}
        self.root = root
        self.cache = {}

    @staticmethod
    def file_names(group):
        g = group.rstrip(' ')
        names = [group, g, group.replace(' ', '_'), g.replace('<', '_').replace('>', '_').replace('*', '_')]
        return [n.replace('<', '_').replace('>', '_').replace('*', '_') + '.xml' for n in names]

    def get(self, side, group):
        k = (side, group)
        if k not in self.cache:
            found = None
            for d in self.dirs[side]:
                for fn in self.file_names(group):
                    p = os.path.join(self.root, d, fn)
                    if os.path.exists(p):
                        root = ET.parse(p).getroot()
                        found = (d, int(root.get('baseSize'), 0), parse_fields(root, self.gen))
                        break
                if found:
                    break
            self.cache[k] = found
        return self.cache[k]


def pair_fields(xf, mf):
    """the fields of two layouts of one struct paired by name (difflib, as
    tools/h3_x360_tables.py does): (pairs, xbox-only fields, mcc-only fields)"""
    xk = [f.key for f in xf]
    mk = [f.key for f in mf]
    pairs = []
    for op, a0, a1, b0, b1 in difflib.SequenceMatcher(None, xk, mk, autojunk=False).get_opcodes():
        if op == 'equal':
            pairs += list(zip(xf[a0:a1], mf[b0:b1]))
        elif op == 'replace':
            for a, b in zip(xf[a0:a1], mf[b0:b1]):
                if a.cls == b.cls and (a.size == b.size or a.cls in (C_BLOCK, C_REF, C_DATA)):
                    pairs.append((a, b))
    xs = {id(a) for a, _ in pairs}
    ms = {id(b) for _, b in pairs}
    left_x = [f for f in xf if id(f) not in xs]
    left_m = [f for f in mf if id(f) not in ms]
    for a in list(left_x):
        same_x = [f for f in left_x if f.key == a.key]
        same_m = [f for f in left_m if f.key == a.key and f.cls == a.cls]
        if len(same_x) == 1 and len(same_m) == 1:
            pairs.append((a, same_m[0]))
            left_m.remove(same_m[0])
            left_x.remove(a)
    pairs = [(a, b) for a, b in pairs if a.cls == b.cls]
    xs = {id(a) for a, _ in pairs}
    ms = {id(b) for _, b in pairs}
    pairs.sort(key=lambda p: p[0].offset)
    return pairs, [f for f in xf if id(f) not in xs], [f for f in mf if id(f) not in ms]


# ---------- map files

def le32(b, o=0):
    return struct.unpack_from('<I', b, o)[0]


def be32(b, o=0):
    return struct.unpack_from('>I', b, o)[0]


class Source:
    """one map: its tags by (group, name), and reads at its addresses"""
    endian = '<'
    kind = ''

    def tag_name(self, index):
        return self.names[index] if 0 <= index < len(self.names) else ''

    def tag_of_datum(self, datum):
        i = datum & 0xFFFF
        if datum == 0xFFFFFFFF or i >= len(self.groups):
            return None
        return (self.groups[i], self.tag_name(i))


def fourcc(v):
    return struct.pack('>I', v).decode('latin1')


class H2Xbox(Source):
    """a retail Xbox Halo 2 map (version 8): h2_cache.c's reading"""
    kind = 'xbox'
    BASE = 0x80061000

    def __init__(self, folder, name):
        self.path = os.path.join(folder, name + '.map')
        f = open(self.path, 'rb')
        self.m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        h = self.m[:0x800]
        if h[:4] != b'daeh' or le32(h, 4) != 8:
            raise SystemExit('tag_diff: %s is not a Halo 2 Xbox map' % self.path)
        self.index_offset, self.index_size, self.tag_data_size, resident = struct.unpack_from('<4I', h, 0x10)
        self.tag_data_address = self.BASE + resident - self.tag_data_size
        self.sid_count, self.sid_size, self.sid_offsets, self.sid_data = struct.unpack_from('<4I', h, 0x164)
        ncount, ndata, nbytes, noffsets = struct.unpack_from('<4I', h, 0x2C0)
        names = self.m[ndata:ndata + nbytes]
        self.names = []
        for i in range(ncount):
            o = le32(self.m, noffsets + 4 * i)
            self.names.append(names[o:names.index(b'\0', o)].decode('latin1') if o < nbytes else '')
        ix = self.m[self.index_offset:self.index_offset + 0x20]
        tags = le32(ix, 8) - self.BASE
        count = le32(ix, 0x18)
        self.groups, self.tags, self.listed = [], {}, set()
        for i in range(count):
            g, handle, address, size = struct.unpack_from('<4I', self.m, self.index_offset + tags + 16 * i)
            self.groups.append(fourcc(g))
            self.listed.add((fourcc(g), self.tag_name(i)))
            if address:
                self.tags[(fourcc(g), self.tag_name(i))] = (self, address)

    def read(self, address, n):
        if self.tag_data_address <= address and address + n <= self.tag_data_address + self.tag_data_size:
            o = self.index_offset + self.index_size + address - self.tag_data_address
            return self.m[o:o + n]
        if self.BASE <= address and address + n <= self.BASE + self.index_size:
            o = self.index_offset + address - self.BASE
            return self.m[o:o + n]
        return None

    def pointer(self, raw):
        return raw

    def string(self, sid):
        i = sid & 0xFFFFFF
        if not sid or sid == 0xFFFFFFFF or i >= self.sid_count:
            return ''
        at = le32(self.m, self.sid_offsets + 4 * i)
        o = self.sid_data + at
        e = self.m.find(b'\0', o, self.sid_data + self.sid_size)
        return self.m[o:e if e >= 0 else o].decode('latin1')


class H2Mcc(Source):
    """MCC's Halo 2 map (version 13): zlib chunks, inflated whole; a tag the
    map lists without data is shared.map's (h2_cache.c's mcc_load)"""
    kind = 'mcc'

    def __init__(self, folder, name, shared=True):
        self.path = os.path.join(folder, name + '.map')
        with open(self.path, 'rb') as f:
            raw = f.read()
        if raw[:4] != b'daeh' or le32(raw, 4) != 13:
            raise SystemExit('tag_diff: %s is not an MCC Halo 2 map' % self.path)
        total = le32(raw, 8)
        table, count = le32(raw, 0x310), le32(raw, 0x314)
        out = bytearray(raw[:0x380])
        for i in range(count):
            csize, offset = struct.unpack_from('<iI', raw, table + 8 * i)
            if csize < 0:
                out += raw[offset:offset - csize]
            else:
                out += zlib.decompressobj(-15).decompress(raw[offset + 2:offset + csize])
        if len(out) != total:
            raise SystemExit('tag_diff: %s inflated to %d bytes, not %d' % (self.path, len(out), total))
        self.m = bytes(out)
        h = self.m
        self.index_offset = le32(h, 0x10)
        mask = le32(h, 0x2D0)
        self.tag_data_address = mask - self.index_offset
        ncount, ndata, nbytes, noffsets = struct.unpack_from('<4I', h, 0x20)
        self.sid_count, self.sid_data, self.sid_size, self.sid_offsets = struct.unpack_from('<4I', h, 0x30)
        names = h[ndata:ndata + nbytes]
        self.names = []
        for i in range(ncount):
            o = le32(h, noffsets + 4 * i)
            self.names.append(names[o:names.index(b'\0', o)].decode('latin1') if o < nbytes else '')
        tags = le32(h, self.index_offset + 8)
        count = le32(h, self.index_offset + 0x18)
        self.shared = H2Mcc(folder, 'shared', False) if shared and name != 'shared' else None
        self.groups, self.tags = [], {}
        for i in range(count):
            g, handle, address, size = struct.unpack_from('<4I', h, self.index_offset + tags + 16 * i)
            key = (fourcc(g), self.tag_name(i))
            self.groups.append(fourcc(g))
            if address:
                self.tags[key] = (self, address)
            elif self.shared and key in self.shared.tags:
                self.tags[key] = self.shared.tags[key]

    def read(self, address, n):
        o = address - self.tag_data_address
        if address < self.tag_data_address or o + n > len(self.m):
            return None
        return self.m[o:o + n]

    def pointer(self, raw):
        return raw

    def string(self, sid):
        i = sid & 0xFFFFFF
        if not sid or sid == 0xFFFFFFFF or i >= self.sid_count:
            return ''
        at = le32(self.m, self.sid_offsets + 4 * i)
        o = self.sid_data + at
        e = self.m.find(b'\0', o, self.sid_data + self.sid_size)
        return self.m[o:e if e >= 0 else o].decode('latin1')


class H3X360(Source):
    """the 360's retail Halo 3 map (version 11, big-endian): h3_cache.c's
    open_x360 and h3_x360.c's index reading"""
    kind = 'xbox'
    endian = '>'
    # the string table's sets (h3x_string_index: build 11855)
    SETS = (0xC11, 0x4B7, 0xA7D, 0xB0F, 0xBAF, 0xB63, 0xBBF, 0xBF0, 0xC04)

    def __init__(self, folder, name):
        self.path = os.path.join(folder, name + '.map')
        f = open(self.path, 'rb')
        self.m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        h = self.m[:0x3000]
        if be32(h) != 0x68656164 or be32(h, 4) != 11:
            raise SystemExit('tag_diff: %s is not a 360 Halo 3 map' % self.path)
        masks = [be32(h, 0x46C + 4 * i) for i in range(4)]
        debug = masks[0]
        self.section_offset = (be32(h, 0x47C + 16) + masks[2]) & 0xFFFFFFFF
        self.section_size = be32(h, 0x480 + 16)
        self.base = be32(h, 0x2E8)
        index = be32(h, 0x10) - self.base
        ncount, ndata, nbytes, noffsets = (be32(h, 0x2B4), (be32(h, 0x2B8) + debug) & 0xFFFFFFFF, be32(h, 0x2BC),
                                           (be32(h, 0x2C0) + debug) & 0xFFFFFFFF)
        names = self.m[ndata:ndata + nbytes]
        self.names = []
        for i in range(ncount):
            o = struct.unpack_from('>i', self.m, noffsets + 4 * i)[0]
            self.names.append(names[o:names.index(b'\0', o)].decode('latin1') if 0 <= o < nbytes else '')
        self.sid_count, self.sid_size = be32(h, 0x158), be32(h, 0x15C)
        self.sid_offsets = (be32(h, 0x160) + debug) & 0xFFFFFFFF
        self.sid_data = (be32(h, 0x164) + debug) & 0xFFFFFFFF
        s = self.section_offset
        group_count, groups_at, tag_count, tags_at = struct.unpack_from('>4I', self.m, s + index)
        group_tags = [fourcc(be32(self.m, s + groups_at - self.base + 16 * i)) for i in range(group_count)]
        self.groups, self.tags = [], {}
        for i in range(tag_count):
            g, salt, address = struct.unpack_from('>HHI', self.m, s + tags_at - self.base + 8 * i)
            grp = group_tags[g] if g < group_count else ''
            self.groups.append(grp)
            if g < group_count and address:
                self.tags[(grp, self.tag_name(i))] = (self, address)

    def read(self, address, n):
        o = address - self.base
        if address < self.base or o + n > self.section_size:
            return None
        o += self.section_offset
        return self.m[o:o + n]

    def pointer(self, raw):
        return raw

    def string(self, sid):
        if not sid or sid == 0xFFFFFFFF:
            return ''
        st, i = (sid >> 16) & 0xFF, sid & 0xFFFF
        if st == 0:
            index = i if i < 0x4B7 else i - 0x4B7 + self.SETS[0]
        elif st < len(self.SETS):
            index = i + self.SETS[st]
        else:
            return ''
        if index >= self.sid_count:
            return ''
        at = struct.unpack_from('>i', self.m, self.sid_offsets + 4 * index)[0]
        if at < 0 or at >= self.sid_size:
            return ''
        o = self.sid_data + at
        return self.m[o:self.m.find(b'\0', o)].decode('latin1')


class H3Mcc(Source):
    """MCC's Halo 3 map (version 13): h3_cache.c's h3_cache_open"""
    kind = 'mcc'

    def __init__(self, folder, name):
        self.path = os.path.join(folder, name + '.map')
        f = open(self.path, 'rb')
        self.m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        h = self.m[:0x4000]
        if h[:4] != b'daeh' or le32(h, 4) != 13:
            raise SystemExit('tag_diff: %s is not an MCC Halo 3 map' % self.path)
        masks = [le32(h, 0x4CC + 4 * i) for i in range(4)]
        debug = masks[0]
        self.section_offset = (le32(h, 0x4DC + 16) + masks[2]) & 0xFFFFFFFF
        self.section_size = le32(h, 0x4E0 + 16)
        self.base = struct.unpack_from('<Q', h, 0x2E0)[0]
        index = struct.unpack_from('<Q', h, 0x2E8)[0] - self.base
        ncount, ndata, nbytes, noffsets = (le32(h, 0x20), (le32(h, 0x24) + debug) & 0xFFFFFFFF, le32(h, 0x28),
                                           (le32(h, 0x2C) + debug) & 0xFFFFFFFF)
        names = self.m[ndata:ndata + nbytes]
        self.names = []
        for i in range(ncount):
            o = struct.unpack_from('<i', self.m, noffsets + 4 * i)[0]
            self.names.append(names[o:names.index(b'\0', o)].decode('latin1') if 0 <= o < nbytes else '')
        self.sid_count, self.sid_size = le32(h, 0x30), le32(h, 0x38)
        self.sid_data = (le32(h, 0x34) + debug) & 0xFFFFFFFF
        self.sid_offsets = (le32(h, 0x3C) + debug) & 0xFFFFFFFF
        set_count = le32(h, 0x40)
        sets_at = (le32(h, 0x44) + debug) & 0xFFFFFFFF
        self.sets = [le32(self.m, sets_at + 4 * i) for i in range(set_count)]
        s = self.section_offset
        ix = self.m[s + index:s + index + 0x20]
        group_count = le32(ix, 0)
        groups_va = struct.unpack_from('<Q', ix, 8)[0]
        tag_count = le32(ix, 0x10)
        tags_va = struct.unpack_from('<Q', ix, 0x18)[0]
        group_tags = [fourcc(le32(self.m, s + groups_va - self.base + 16 * i)) for i in range(group_count)]
        self.groups, self.tags = [], {}
        for i in range(tag_count):
            g, salt, p = struct.unpack_from('<hHI', self.m, s + tags_va - self.base + 8 * i)
            grp = group_tags[g] if 0 <= g < group_count else ''
            self.groups.append(grp)
            if 0 <= g < group_count and p:
                self.tags[(grp, self.tag_name(i))] = (self, self.pointer(p))

    def read(self, address, n):
        if address is None:
            return None
        o = address
        if o < 0 or o + n > self.section_size:
            return None
        o += self.section_offset
        return self.m[o:o + n]

    def pointer(self, raw):
        va = raw << 2
        if not raw or va < self.base or va - self.base >= self.section_size:
            return None
        return va - self.base

    def string(self, sid):
        if not sid or sid == 0xFFFFFFFF:
            return ''
        raw, st = sid & 0x7FFFF, (sid >> 19) & 0xFF
        if st >= len(self.sets):
            return ''
        first = sum(self.sets[:st])
        if st == 0:
            index = raw if raw < self.sets[0] else raw - self.sets[0] + sum(self.sets)
        else:
            index = raw + first
        if index >= self.sid_count:
            return ''
        at = struct.unpack_from('<i', self.m, self.sid_offsets + 4 * index)[0]
        if at < 0 or at >= self.sid_size:
            return ''
        o = self.sid_data + at
        return self.m[o:self.m.find(b'\0', o)].decode('latin1')


# ---------- gameplay or presentation

# groups whose values are gameplay: Xbox's (360's) win, MCC maps too (Halo 2:
# decided; Halo 3: proposed)
GAMEPLAY = {
    'weap', 'proj', 'vehi', 'bipd', 'jpt!', 'matg', 'mulg', 'phys', 'phmo', 'coll', 'char', 'eqip', 'garb',
    'itmc', 'vehc', 'pphy', 'styl', 'wezr', 'cddf', 'jmrq', 'trak', 'crea', 'unit', 'item', 'devi', 'obje',
}
# groups whose values are presentation: each map keeps its own
PRESENTATION = {
    'bitm', 'shad', 'mode', 'ltmp', 'snd!', 'sncl', 'snde', 'lsnd', 'ugh!', 'spk!', 'snmx', 'sfx+', 'nhdt', 'hudg',
    'unic', 'wgit', 'wigl', 'skin', 'fpch', 'MGS2', 'egor', 'colo', 'lens', 'ligh', 'deca', 'DECR', 'dc*s', 'prt3',
    'PRTM', 'pmov', 'weat', 'fog ', 'sky ', 'spas', 'stem', 'vrtx', 'pixl', 'rm  ', 'rmsh', 'rmtr', 'rmw ', 'rmhg',
    'rmd ', 'rmcs', 'rmct', 'rmfl', 'rmop', 'rmt2', 'rmdf', 'rmbk', 'mdl3', 'glps', 'glvs', 'vtsh', 'rasg', 'beam',
    'cntl', 'ltvl', 'decs', 'bsdt', 'sLdT', 'Lbsp', 'chgd', 'chdt', 'wacd', 'cfxs', 'efsc', 'sddt', 'perf',
    'foot', 'adlg', 'udlg', 'cine', 'cisc', 'sily', 'goof', 'gint', 'grup', 'mffn', 'scn3', 'txt3', 'wclr',
    'wfon', 'wgan', 'wpos', 'wrot', 'wscl', 'wspr', 'wtuv', 'uise', 'skya', 'nclt', 'draw', 'drdf', 'bmp3',
    'lst3', 'lswd', 'clwd', 'ant!', 'wind', 'flck', 'shit', 'crte', 'dctr', 'bkey', 'chmt', 'cmpu', 'rsod',
    '<fx>', 'effe', 'effg', 'sefc', 'cont', 'ssce', 'lifi', 'bloc', 'mach', 'ctrl', 'scen', 'term', 'zone', 'play',
    'jmad', 'hlsl', 'chad', 'tdtl', 'clu*', 'cin*', 'dgr*', 'dec*', 'gldf', 'mcsr', 'sslt', 'wgtz', 'trg*',
}
# groups both: split by field name (a gameplay word in the field's path)
MIXED = {'scnr', 'hlmt', 'sbsp', 'effe', 'mach', 'ctrl', 'scen', 'bloc', 'crea', 'jmad', 'sily', 'goof'}
GAMEPLAY_WORDS = re.compile(
    r'damage|health|shield|vitality|speed|velocity|acceleration|mass|density|friction|gravity|physics|phantom|'
    r'collision|spawn|respawn|starting|weapon|grenade|ammo|rounds|projectile|timer|time|delay|duration|rate|'
    r'range|radius|force|impulse|camo|overshield|vehicle|seat|melee|aim|autoaim|magnetism|accuracy|error|'
    r'spread|recoil|heat|charge|trigger|barrel|zoom|game|netgame|flag|teleport|kill|bounce|elasticity', re.I)


# fields the cache builder writes for its own file, not authored values: file
# offsets, cache addresses, indices into tables each map builds again (the
# sound gestalt's), runtime words and havok's runtime shape words. A change
# in one is a layout change (the layer recomputes them), not a value change
DERIVED = re.compile(
    r'offset|cache|runtime|pointer|address|capacity|loaded|^lod\d size$|^number of strings$|^string data size$|'
    r'^tag index$|resource|^shape (type|index) \d$|^\[ugh!\]|^pixels? |pixels size|interop|checksum|'
    # (a weapon barrel's rates: made from its times by the cache builder, a
    # zero time "instant" - 1000 on the 360, 30 on MCC; the times are compared)
    r'(acceleration|deceleration|recovery) rate$', re.I)


def derived(path):
    last = re.sub(r'\.(count|size|data)$', '', path.rsplit('/', 1)[-1])
    return bool(DERIVED.search(last))


# a field of any group that is presentation by its name (a sound, an effect,
# a shader, a model, the HUD...): MCC keeps its own, also in a gameplay group
PRESENTATION_WORDS = re.compile(
    r'sound|effect|shader|bitmap|hud|model|animation|color|colour|light|contrail|decal|particle|camera|'
    r'predicted|render|^lod|/lod|fade|reduce to|disappear|icon|text|string|dialog|music|screen', re.I)


def domain(group, path):
    if PRESENTATION_WORDS.search(path) and not re.search(r'damage|collision', path, re.I):
        return 'presentation'
    if group in MIXED:
        return 'gameplay' if GAMEPLAY_WORDS.search(path) else 'presentation'
    if group in GAMEPLAY:
        return 'gameplay'
    if group in PRESENTATION:
        return 'presentation'
    return 'unsorted'


# ---------- the comparison

MAX_ELEMENTS = 4096


def floats_equal(a, b):
    if a == b:
        return True
    if isinstance(a, float) and isinstance(b, float):
        if math.isnan(a) and math.isnan(b):
            return True
        return abs(a - b) <= 1e-5 * max(1.0, abs(a), abs(b))
    return False


def short(v):
    if isinstance(v, float):
        return '%.6g' % v
    if isinstance(v, tuple):
        return '(' + ', '.join(short(x) for x in v) + ')'
    if isinstance(v, (bytes, bytearray)):
        return v[:12].hex() + ('..' if len(v) > 12 else '')
    return str(v)


class Comparer:
    def __init__(self, title, plugins, xbox, mcc):
        self.gen = GEN[title]
        self.title = title
        self.plugins = plugins
        self.xbox, self.mcc = xbox, mcc
        self.struct_cache = {}

    def struct_pairs(self, key, xf, xsize, mf, msize):
        """the paired fields of a struct, and whether its layout differs"""
        if key not in self.struct_cache:
            pairs, x_only, m_only = pair_fields(xf, mf)
            moved = xsize != msize or any(a.offset != b.offset or a.size != b.size for a, b in pairs)
            self.struct_cache[key] = (pairs, x_only, m_only, moved)
        return self.struct_cache[key]

    @staticmethod
    def num(src, b, fmt):
        return struct.unpack(src.endian + fmt, b) if len(fmt) > 1 else struct.unpack(src.endian + fmt, b)[0]

    def ref_target(self, src, b, f):
        e = src.endian
        if f.fmt == 'datum':
            d = struct.unpack(e + 'I', b[:4])[0]
        else:
            d = struct.unpack_from(e + 'I', b, self.gen['ref'][2])[0]
        t = src.tag_of_datum(d)
        return t if t else None

    def walk(self, xs, xa, ms, ma, xf, xsize, mf, msize, path, key, out, depth):
        if depth > 24:
            return
        xb = xs.read(xa, xsize) if xa is not None else None
        mb = ms.read(ma, msize) if ma is not None else None
        if xb is None or mb is None or len(xb) < xsize or len(mb) < msize:
            out['unread'] += 1
            return
        pairs, x_only, m_only, moved = self.struct_pairs(key, xf, xsize, mf, msize)
        if moved or x_only or m_only:
            out['moved'] = True
            for f in x_only:
                out['x_only_fields'].add(path + f.name)
            for f in m_only:
                out['m_only_fields'].add(path + f.name)
        if xs.endian != ms.endian:
            out['moved'] = True
        if xs.endian != ms.endian and xsize == msize == 8 and path.rstrip('/').rstrip(']').rstrip('0123456789').endswith(
                'BSP3D Nodes['):
            # a collision 3D node: one 64-bit word (h3_x360.c h3x_collision_node)
            if struct.unpack('>Q', xb[:8]) != struct.unpack('<Q', mb[:8]):
                out['changes'].append((path + 'node', xb[:8], mb[:8]))
            return
        words_done = set()
        for a, b in pairs:
            if a.cls == C_SKIP:
                continue
            if xs.endian != ms.endian and a.size == 1 and re.match(r'value 0\d', a.name, re.I):
                # a script expression's value: one 4-byte word the plugins name byte by byte
                # (h3_x360.c expressions_fix): compared whole
                base_x = a.offset & ~3
                if base_x in words_done:
                    continue
                words_done.add(base_x)
                base_m = b.offset & ~3
                wx, wm = xb[base_x:base_x + 4], mb[base_m:base_m + 4]
                if wx != wm and not self.swapped(wx, wm):
                    out['changes'].append((path + 'Value', wx, wm))
                continue
            va_b = xb[a.offset:a.offset + a.size]
            vb_b = mb[b.offset:b.offset + b.size]
            if len(va_b) < a.size or len(vb_b) < b.size:
                continue
            p = path + a.name
            if a.cls == C_NUM:
                va, vb = self.num(xs, va_b, a.fmt), self.num(ms, vb_b, b.fmt)
                if isinstance(va, tuple):
                    same = len(va) == len(vb) and all(floats_equal(x, y) for x, y in zip(va, vb))
                else:
                    same = floats_equal(va, vb)
                if not same:
                    out['changes'].append((p, va, vb))
                    if a.size == 4 and self.shifted(xs, va_b, ms, mb, b.offset):
                        # (the Xbox's value a word or two off in MCC's struct: maybe
                        # the plugins' layouts disagree here; said, still counted)
                        out['shifted'].add(p)
            elif a.cls in (C_RAW, C_DATUM):
                if a.size != b.size:
                    continue
                if va_b != vb_b and not (xs.endian != ms.endian and self.swapped(va_b, vb_b)):
                    if a.type == 'undefined' or a.cls == C_DATUM or not a.name or a.name.lower().startswith('unknown'):
                        out['unnamed'] += 1
                    else:
                        out['changes'].append((p, va_b, vb_b))
            elif a.cls == C_SID:
                va, vb = xs.string(self.u32(xs, va_b)), ms.string(self.u32(ms, vb_b))
                if va != vb:
                    out['changes'].append((p, va, vb))
            elif a.cls == C_REF:
                ta, tb = self.ref_target(xs, va_b, a), self.ref_target(ms, vb_b, b)
                if ta != tb:
                    out['changes'].append((p, ta and ta[0] + ':' + ta[1], tb and tb[0] + ':' + tb[1]))
            elif a.cls == C_DATA:
                sa = struct.unpack_from(xs.endian + 'I', va_b, self.gen['data'][1])[0]
                sb = struct.unpack_from(ms.endian + 'I', vb_b, self.gen['data'][1])[0]
                if not sa or not sb or sa > 0x1000000 or sb > 0x1000000:
                    if sa != sb:
                        out['changes'].append((p + '.size', sa, sb))
                    continue
                pa = xs.pointer(struct.unpack_from(xs.endian + 'I', va_b, self.gen['data'][2])[0])
                pb = ms.pointer(struct.unpack_from(ms.endian + 'I', vb_b, self.gen['data'][2])[0])
                da, db = xs.read(pa, sa) if pa is not None else None, ms.read(pb, sb) if pb is not None else None
                if da is None or db is None:
                    out['unread'] += 1
                    continue
                n = min(sa, sb)
                rest = da[n:] + db[n:]
                head_same = da[:n] == db[:n] or (xs.endian != ms.endian and self.swapped(da[:n], db[:n]))
                if head_same and not rest.strip(b'\0'):
                    if sa != sb:
                        out['padded'] += 1
                elif sa != sb:
                    out['changes'].append((p + '.size', sa, sb))
                else:
                    out['changes'].append((p + '.data', da, db))
            elif a.cls == C_BLOCK:
                ca = struct.unpack_from(xs.endian + 'i', va_b, 0)[0]
                cb = struct.unpack_from(ms.endian + 'i', vb_b, 0)[0]
                if ca != cb:
                    out['changes'].append((p + '.count', ca, cb))
                n = min(ca, cb, MAX_ELEMENTS)
                if n <= 0:
                    continue
                if min(ca, cb) > MAX_ELEMENTS:
                    out['truncated'] += 1
                pa = xs.pointer(struct.unpack_from(xs.endian + 'I', va_b, self.gen['block'][2])[0])
                pb = ms.pointer(struct.unpack_from(ms.endian + 'I', vb_b, self.gen['block'][2])[0])
                if pa is None or pb is None:
                    out['unread'] += 1
                    continue
                ckey = key + '/' + a.name
                for i in range(n):
                    self.walk(xs, pa + a.element_size * i, ms, pb + b.element_size * i, a.children, a.element_size,
                              b.children, b.element_size, p + '[%d]/' % i, ckey, out, depth + 1)

    @staticmethod
    def shifted(xs, xw, ms, mb, at):
        w = xw if xs.endian == ms.endian else xw[::-1]
        if w == b'\0\0\0\0':
            return False
        return any(0 <= at + d and at + d + 4 <= len(mb) and mb[at + d:at + d + 4] == w for d in (-8, -4, 4, 8))

    @staticmethod
    def u32(src, b):
        return struct.unpack(src.endian + 'I', b[:4])[0]

    @staticmethod
    def swapped(a, b):
        """big-endian a and little-endian b the same: word by word, each
        4-byte word equal, byte-swapped or its two halves swapped (the
        function data's header bytes, then its floats), the tail equal"""
        if len(a) != len(b):
            return False
        n = len(a) - len(a) % 4
        for k in range(0, n, 4):
            x, y = a[k:k + 4], b[k:k + 4]
            if x != y and x[::-1] != y and x[1::-1] + x[3:1:-1] != y:
                return False
        return a[n:] == b[n:]

    def compare_tag(self, group, name):
        xl = self.plugins.get('xbox', group)
        ml = self.plugins.get('mcc', group)
        if not xl or not ml:
            return None
        xs, xa = self.xbox.tags[(group, name)]
        ms, ma = self.mcc.tags[(group, name)]
        out = {'changes': [], 'moved': False, 'unnamed': 0, 'padded': 0, 'shifted': set(), 'unread': 0, 'truncated': 0,
               'x_only_fields': set(), 'm_only_fields': set(), 'layouts': (xl[0], ml[0])}
        self.walk(xs, xa, ms, ma, xl[2], xl[1], ml[2], ml[1], '', group, out, 0)
        return out


SKIPPED_GROUPS = {'h2': {'sbsp', 'ltmp'}, 'h3': {'sLdT', 'Lbsp'}}


def run_map(title, plugins, xbox_dir, mcc_dir, name):
    if title == 'h2':
        xbox, mcc = H2Xbox(xbox_dir, name), H2Mcc(mcc_dir, name)
    else:
        xbox, mcc = H3X360(xbox_dir, name), H3Mcc(mcc_dir, name)
    c = Comparer(title, plugins, xbox, mcc)
    groups = collections.defaultdict(lambda: {
        'same': 0, 'layout': 0, 'value': 0, 'value_gameplay': 0, 'mcc_only': 0, 'xbox_only': 0, 'no_layout': 0, 'skipped': 0,
        'fields': collections.Counter(), 'examples': {}, 'x_only_fields': set(), 'm_only_fields': set(),
        'unnamed': 0, 'unread': 0, 'layouts': None, 'derived': collections.Counter(),
        'mcc_only_names': [], 'xbox_only_names': [], 'shifted': set(), 'domains': collections.Counter(), 'tags_changed': []})
    keys = set(xbox.tags) | set(mcc.tags)
    for group, tname in sorted(keys):
        g = groups[group]
        if (group, tname) not in xbox.tags and (group, tname) in getattr(xbox, 'listed', ()):
            g['skipped'] += 1
            continue
        if (group, tname) not in mcc.tags:
            g['xbox_only'] += 1
            g['xbox_only_names'].append(tname)
            continue
        if (group, tname) not in xbox.tags:
            g['mcc_only'] += 1
            g['mcc_only_names'].append(tname)
            continue
        if group in SKIPPED_GROUPS[title]:
            g['skipped'] += 1
            continue
        r = c.compare_tag(group, tname)
        if r is None:
            g['no_layout'] += 1
            continue
        g['layouts'] = r['layouts']
        g['shifted'] |= {re.sub(r'\[\d+\]', '[]', f) for f in r['shifted']}
        g['unnamed'] += r['unnamed']
        g['unread'] += r['unread']
        g['x_only_fields'] |= {re.sub(r'\[\d+\]', '[]', f) for f in r['x_only_fields']}
        g['m_only_fields'] |= {re.sub(r'\[\d+\]', '[]', f) for f in r['m_only_fields']}
        real = [ch for ch in r['changes'] if not derived(ch[0])]
        had_derived = len(real) != len(r['changes'])
        for p, va, vb in r['changes']:
            if derived(p):
                g['derived'][re.sub(r'\[\d+\]', '[]', p)] += 1
        r['changes'] = real
        if r['changes']:
            g['value'] += 1
            g['tags_changed'].append(tname)
            if any(domain(group, re.sub(r'\[\d+\]', '[]', ch[0])) != 'presentation' for ch in r['changes']):
                g['value_gameplay'] += 1
            seen = set()
            for p, va, vb in r['changes']:
                fp = re.sub(r'\[\d+\]', '[]', p)
                if fp in seen:
                    continue
                seen.add(fp)
                g['fields'][fp] += 1
                g['domains'][domain(group, fp)] += 1
                g['examples'].setdefault(fp, (tname, short(va), short(vb)))
        elif r['moved'] or r['unnamed'] or had_derived or r['padded']:
            g['layout'] += 1
        else:
            g['same'] += 1
    return groups


def merge(all_maps):
    total = collections.defaultdict(lambda: collections.Counter())
    for name, groups in all_maps.items():
        for grp, g in groups.items():
            for k in ('same', 'layout', 'value', 'value_gameplay', 'mcc_only', 'xbox_only', 'no_layout', 'skipped'):
                total[grp][k] += g[k]
    return total


def write_report(title, all_maps, out):
    lines = []
    w = lines.append
    side = 'Xbox' if title == 'h2' else '360'
    w('## %s: %s vs MCC (%s)\n' % ('Halo 2' if title == 'h2' else 'Halo 3', side, ', '.join(all_maps)))
    total = merge(all_maps)
    w('| group | same | layout only | value changed | of them gameplay | MCC only | %s only | not compared | domain |' % side)
    w('|---|---:|---:|---:|---:|---:|---:|---:|---|')
    for grp in sorted(total):
        t = total[grp]
        nc = t['no_layout'] + t['skipped']
        d = 'mixed' if grp in MIXED else domain(grp, '')
        w('| `%s` | %d | %d | %d | %d | %d | %d | %d | %s |' % (grp, t['same'], t['layout'], t['value'], t['value_gameplay'],
                                                             t['mcc_only'], t['xbox_only'], nc, d))
    sums = collections.Counter()
    for t in total.values():
        sums.update(t)
    w('| **all** | %d | %d | %d | %d | %d | %d | %d | |\n' % (sums['same'], sums['layout'], sums['value'], sums['value_gameplay'],
                                                             sums['mcc_only'], sums['xbox_only'],
                                                             sums['no_layout'] + sums['skipped']))
    for name, groups in all_maps.items():
        w('### %s: value changes by field\n' % name)
        w('| group | field | tags | domain | winner | example tag | %s | MCC |' % side)
        w('|---|---|---:|---|---|---|---|---|')
        for grp in sorted(groups):
            g = groups[grp]
            for fp, n in g['fields'].most_common(25):
                tname, va, vb = g['examples'][fp]
                d = domain(grp, fp)
                win = {'gameplay': side, 'presentation': 'MCC keeps its own'}.get(d, side + ' (default)')
                w('| `%s` | %s | %d | %s | %s | %s | %s | %s |' % (
                    grp, fp.replace('|', '/'), n, d, win, tname.split('\\')[-1], va.replace('|', '/')[:40],
                    vb.replace('|', '/')[:40]))
            if len(g['fields']) > 25:
                w('| `%s` | (%d more fields) | | | | | | |' % (grp, len(g['fields']) - 25))
        w('')
    with open(out, 'w') if out else sys.stdout as f:
        f.write('\n'.join(lines) + '\n')


def to_json(all_maps):
    res = {}
    for name, groups in all_maps.items():
        res[name] = {}
        for grp, g in groups.items():
            res[name][grp] = {k: g[k] for k in ('same', 'layout', 'value', 'mcc_only', 'xbox_only', 'no_layout',
                                                'skipped', 'unnamed', 'unread')}
            res[name][grp]['layouts'] = g['layouts']
            res[name][grp]['fields'] = dict(g['fields'])
            res[name][grp]['examples'] = {k: list(v) for k, v in g['examples'].items()}
            res[name][grp]['xbox_only_fields'] = sorted(g['x_only_fields'])
            res[name][grp]['mcc_only_fields'] = sorted(g['m_only_fields'])
            res[name][grp]['tags_changed'] = g['tags_changed']
            res[name][grp]['mcc_only_tags'] = g['mcc_only_names']
            res[name][grp]['xbox_only_tags'] = g['xbox_only_names']
            res[name][grp]['derived'] = dict(g['derived'])
            res[name][grp]['shifted_fields'] = sorted(g['shifted'])
    return res


UPDATE_TABLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'port', 'linux', 'game', 'halo2',
                            'h2_xbox_tags.c')
UPDATE_ROW = re.compile(r"\{ '(.{4})', \"([^\"]+)\", (0x[0-9A-F]+|0), (0x[0-9A-F]+|0), (\d+), (0x[0-9A-F]+), "
                        r"(-?[0-9.e+-]+)f, (-?[0-9.e+-]+)f, (0x[0-9A-F]+) \}")


def update_rows(path=UPDATE_TABLE):
    """h2_xbox_tags.c's h2x_values: (group, tag, block, element size,
    element, offset, disc value, update value, default.xbe offset)"""
    text = open(path).read()
    text = text[text.index('h2x_values[] ='):]
    text = text[:text.index('};')]
    rows = []
    for m in UPDATE_ROW.finditer(text):
        g, tag, block, size, element, offset, disc, update, xbe = m.groups()
        rows.append((g, tag.replace('\\\\', '\\'), int(block, 0), int(size, 0), int(element), int(offset, 0),
                     float(disc), float(update), int(xbe, 0)))
    return rows


def update_value(source, row):
    """the float a map has at a row's field; None where it has no such tag"""
    g, tag, block, size, element, offset = row[:6]
    found = source.tags.get((g, tag))
    if not found:
        return None
    src, address = found
    if block:
        raw = src.read(address + block, 8)
        if not raw:
            return None
        count, elements = struct.unpack('<II', raw)
        if element >= count:
            return None
        address = src.pointer(elements) + element * size
    raw = src.read(address + offset, 4)
    return struct.unpack('<f', raw)[0] if raw else None


def same_value(a, b):
    return a is not None and b is not None and abs(a - b) <= 0.0001 * max(1.0, abs(b))


def run_updates(xbox_folder, mcc_folder, names, xbe, output):
    rows = update_rows()
    maps = [(H2Xbox(xbox_folder, n), H2Mcc(mcc_folder, n)) for n in names]
    blob = open(xbe, 'rb').read() if xbe else None
    out = ['# Halo 2: the Xbox disc, its last title update, MCC', '',
           'Maps: %s. One row per value the update sets (h2_xbox_tags.c).' % ', '.join(names), '',
           '| tag | field | disc | update | MCC | MCC is |' + (' default.xbe |' if blob else ''),
           '| --- | --- | ---: | ---: | ---: | --- |' + (' --- |' if blob else '')]
    tally = collections.Counter()
    for row in rows:
        g, tag, block, size, element, offset, disc, update, at = row
        on_disc = on_mcc = None
        for x, m in maps:
            on_disc = on_disc if on_disc is not None else update_value(x, row)
            on_mcc = on_mcc if on_mcc is not None else update_value(m, row)
        verdict = 'the update' if same_value(on_mcc, update) else 'the disc' if same_value(on_mcc, disc) else \
            'not read' if on_mcc is None else 'its own'
        tally[verdict] += 1
        if on_disc is not None and not same_value(on_disc, disc):
            verdict += '; the disc map has %g' % on_disc
        field = ('block 0x%X[%d] +0x%X' % (block, element, offset)) if block else '+0x%X' % offset
        line = '| %s %s | %s | %g | %g | %s | %s |' % (g, tag, field, disc, update,
                                                      '-' if on_mcc is None else '%g' % on_mcc, verdict)
        if blob:
            word = struct.unpack_from('<f', blob, at)[0] if at + 4 <= len(blob) else None
            # (a point the update moves is found by the disc's value: Beaver Creek's)
            line += ' 0x%X %s |' % (at, 'ok' if same_value(word, update) else
                                    'ok, the point it moves' if same_value(word, disc) else 'differs')
        out.append(line)
    out += ['', ', '.join('%d %s' % (n, k) for k, n in sorted(tally.items())), '']
    text = '\n'.join(out)
    if output:
        with open(output, 'w') as f:
            f.write(text)
    else:
        print(text)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--title', choices=('h2', 'h3'), required=True)
    ap.add_argument('--plugins', help='Assembly src/Assembly/Plugins')
    ap.add_argument('--updates', action='store_true', help="Halo 2: the title update's values, disc vs update vs MCC")
    ap.add_argument('--xbe', help="--updates: the title update's default.xbe, its values checked")
    ap.add_argument('--xbox', required=True, help='the Xbox (Halo 2) or 360 (Halo 3) maps folder')
    ap.add_argument('--mcc', required=True, help="MCC's maps folder")
    ap.add_argument('-o', '--output')
    ap.add_argument('--json')
    ap.add_argument('maps', nargs='+')
    a = ap.parse_args()
    if a.updates:
        if a.title != 'h2':
            ap.error('--updates is Halo 2\'s')
        run_updates(a.xbox, a.mcc, a.maps, a.xbe, a.output)
        return
    if not a.plugins:
        ap.error('--plugins is needed')
    plugins = Plugins(a.plugins, a.title)
    all_maps = collections.OrderedDict()
    for name in a.maps:
        print('tag_diff: %s %s' % (a.title, name), file=sys.stderr)
        all_maps[name] = run_map(a.title, plugins, a.xbox, a.mcc, name)
    write_report(a.title, all_maps, a.output)
    if a.json:
        with open(a.json, 'w') as f:
            json.dump(to_json(all_maps), f, indent=1, default=list)


if __name__ == '__main__':
    main()
