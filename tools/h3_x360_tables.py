#!/usr/bin/env python3
"""h3_x360_tables.py: writes port/linux/game/halo2/h3_x360_tags.inc, the tables that
rebuild an Xbox 360 Halo 3 tag (big-endian, the retail disc's layout, build
11855) in MCC's layout (little-endian), the one h3_level.c and the other h3_*
makers read.

Source: the public Assembly plugins (XboxChaos/Assembly, GPL-3.0), read as a
reference for the field offsets and types only: src/Assembly/Plugins/Halo3
(the 360 retail layout) and src/Assembly/Plugins/Halo3MCC (MCC's; a group with
no MCC plugin has the 360 layout there too, as Assembly's own fallback says).
Nothing of Assembly's code is used; the .inc holds offsets, sizes and kinds.
The script value types' sizes come from the same repository's
src/Blamite/Formats/Halo3/H3_Scripting.xml (its valueTypes: opcode and size).

The table checked in is fd14ef3's; to make it again:

  git clone https://github.com/XboxChaos/Assembly && git -C Assembly checkout fd14ef3
  ASSEMBLY_COMMIT=fd14ef3 python3 tools/h3_x360_tables.py Assembly/src/Assembly/Plugins \
      port/linux/game/halo2/h3_x360_tags.inc

and the file comes out byte for byte the same.

The two layouts are lined up field by field, by name (difflib), per struct:
the root and each tag block. What MCC has and the 360 does not is left zero
(MCC's 64-bit runtime pointers, its added blocks); what the 360 has and MCC
does not is dropped.

A flags field whose bits lie at other places in MCC's layout gets a bit map
(FLAG_FIELDS below), and an enum MCC numbers otherwise a list of values
(ENUM_FIELDS), both Halo 3 only: --maps prints each mapped field and its moved bits or values.

  python3 tools/h3_x360_tables.py ASSEMBLY/src/Assembly/Plugins port/linux/game/halo2/h3_x360_tags.inc [--report] [--maps]

Halo 3: ODST's 360 maps (build 13895) the same way, from Plugins/ODST and
Plugins/ODSTMCC, into their own table (h3xo_ names, read when the map's
build is ODST's: h3_x360.c):

  ASSEMBLY_COMMIT=fd14ef3 python3 tools/h3_x360_tables.py Assembly/src/Assembly/Plugins \
      port/linux/game/halo2/h3_x360_odst_tags.inc --odst
"""
import difflib
import os
import re
import sys
import xml.etree.ElementTree as ET

# swap kinds (h3_x360.c's enum, same order)
K_COPY, K_SWAP2, K_SWAP4, K_REF, K_DATA, K_BLOCK, K_DATUM, K_SWAP8, K_FLAGS, K_ENUM = range(10)

# A flags field's bits are not all at the same places in the two layouts: MCC
# took bits out and put bits in. The fields below are given a map, the 360's
# bit to MCC's of the same name in the two plugins; a 360 bit with no MCC bit
# of its name is dropped. They are the fields where the files themselves show
# the move (the same tag in a map's 360 and MCC copies, tools/tag_diff.py): an
# object's flags, a unit's, an item's and a weapon's, and a scenario
# placement's. The plugins' names alone are not enough: they also differ
# where the files' bits do not (a style's behaviors, a HUD widget's flash
# states), and those fields are copied as before.
FLAG_FIELDS = re.compile(r'^((bipd|bloc|crea|ctrl|efsc|eqip|gint|mach|proj|scen|ssce|term|vehi|weap)/Flags'
                         r'|scnr/[^/]+/Placement Flags)$')

# One field the plugins do not say (there is no MCC plugin for the group),
# taken from the files in the same way: an effect's flags, whose 360 bits 8
# and up are two higher in MCC's (seen for 8..12, 14 and 15; no 360 file sets
# a bit above 15).
FLAG_OVERRIDES = {
    'effe/Flags': dict([(i, i) for i in range(8)] + [(i, i + 2) for i in range(8, 16)]),
}

# An enum MCC numbers otherwise: the damage reporting type, the cause a kill
# is put down to (a weapon's melee and its barrels', a projectile's, a
# model's collision and response damage). The two plugins give both sides the
# same list, so the map is taken from the files (the same tag in a map's 360
# and MCC copies, tools/tag_diff.py): 0..43 are the same, and the 360's 46 and
# up are two less in MCC's, which dropped two entries (seen for 46..53, 55, 56
# and 60: the Warthog's 46 is 44, the Chopper's 52 is 50). No file has the
# 360's 44 or 45; they are left as they are.
ENUM_FIELDS = (
    (re.compile(r'Reporting Type$'), list(range(46)) + [i - 2 for i in range(46, 63)]),
)

SIMPLE = {
    # name: (size, kind)
    'int8': (1, K_COPY), 'uint8': (1, K_COPY), 'flags8': (1, K_COPY), 'enum8': (1, K_COPY),
    'int16': (2, K_SWAP2), 'uint16': (2, K_SWAP2), 'flags16': (2, K_SWAP2), 'enum16': (2, K_SWAP2),
    'int32': (4, K_SWAP4), 'uint32': (4, K_SWAP4), 'flags32': (4, K_SWAP4), 'enum32': (4, K_SWAP4),
    'float32': (4, K_SWAP4), 'stringid': (4, K_SWAP4), 'undefined': (4, K_SWAP4),
    'degree': (4, K_SWAP4), 'datum': (4, K_SWAP4), 'color32': (4, K_SWAP4),
    'int64': (8, None), 'uint64': (8, None),
    'point2': (8, K_SWAP4), 'vector2': (8, K_SWAP4), 'degree2': (8, K_SWAP4),
    'rangef': (8, K_SWAP4), 'ranged': (8, K_SWAP4),
    'point3': (12, K_SWAP4), 'vector3': (12, K_SWAP4), 'degree3': (12, K_SWAP4), 'plane2': (12, K_SWAP4),
    'plane3': (16, K_SWAP4), 'vector4': (16, K_SWAP4), 'quaternion': (16, K_SWAP4),
    'rect16': (8, K_SWAP2), 'range16': (4, K_SWAP2), 'point16': (4, K_SWAP2), 'quat16': (8, K_SWAP2),
    'shader': (4, None),
    'tagref': (16, K_REF), 'dataref': (20, K_DATA), 'tagblock': (12, K_BLOCK),
}
SKIP = {'comment', 'revisions', 'revision', 'option', 'bit', 'unicList'.lower()}


class Field:
    __slots__ = ('name', 'type', 'offset', 'size', 'kind', 'element_size', 'children', 'bits')

    def __init__(self, name, type_, offset, size, kind, element_size=0, children=None, bits=None):
        self.name, self.type, self.offset, self.size, self.kind = name, type_, offset, size, kind
        self.element_size, self.children = element_size, children or []
        self.bits = bits

    def key(self):
        n = re.sub(r'[^a-z0-9]', '', self.name.lower())
        cls = {K_BLOCK: 'B', K_REF: 'R', K_DATA: 'D'}.get(self.kind, 'S')
        return (n, cls)


def parse_fields(node):
    out = []
    for e in node:
        t = e.tag.lower()
        if t in SKIP:
            continue
        name = e.get('name', '')
        off = e.get('offset')
        if off is None:
            continue
        off = int(off, 0)
        if t == 'tagblock':
            out.append(Field(name, t, off, 12, K_BLOCK, int(e.get('elementSize'), 0), parse_fields(e)))
        elif t in ('ascii', 'hexstring', 'utf16', 'raw'):
            out.append(Field(name, t, off, int(e.get('size', e.get('length', '0')), 0), K_COPY))
        elif t == 'colorf':
            out.append(Field(name, t, off, 16 if e.get('alpha') == 'true' else 12, K_SWAP4))
        elif t == 'tagref':
            if e.get('withGroup') == 'false':
                out.append(Field(name, t, off, 4, K_DATUM))
            else:
                out.append(Field(name, t, off, 16, K_REF))
        elif t in SIMPLE:
            size, kind = SIMPLE[t]
            bits = None
            if t.startswith('flags'):
                bits = {int(b.get('index'), 0): b.get('name', '') for b in e if b.tag.lower() == 'bit'}
            out.append(Field(name, t, off, size, kind, bits=bits))
        else:
            raise SystemExit('unknown plugin field type %s' % e.tag)
    out.sort(key=lambda f: f.offset)
    return out


def bit_key(name):
    """a bit's name as the two plugins' are compared ('' for a bit neither names: Bit 7, Unknown)"""
    n = re.sub(r'[^a-z0-9]', '', name.lower())
    return '' if re.fullmatch(r'(bit|unknown|unused)?\d*', n) else n


def flag_map(xf, mf, path):
    """the 360 field's bits' places in MCC's field: a tuple of 32 (-1: dropped), or None where no bit moves"""
    if path in FLAG_OVERRIDES:
        m = FLAG_OVERRIDES[path]
        return tuple(m.get(i, -1) for i in range(32))
    if not FLAG_FIELDS.match(path) or not xf.bits or not mf.bits:
        return None
    width = xf.size * 8
    places = {}
    for j, name in mf.bits.items():
        if bit_key(name):
            places.setdefault(bit_key(name), j)
    to = {}
    for i, name in xf.bits.items():
        k = bit_key(name)
        if k and k in places and i < width and places[k] < width:
            to[i] = places[k]
    if all(i == j for i, j in to.items()):
        return None
    return tuple(to.get(i, -1) for i in range(32))


def enum_map(xf, mf):
    """the 360 enum's values in MCC's numbering: a tuple, or None for an enum numbered alike"""
    if xf.type.startswith('enum') and mf.type == xf.type:
        for pattern, values in ENUM_FIELDS:
            if pattern.search(xf.name):
                return tuple(values)
    return None


def load(path):
    root = ET.parse(path).getroot()
    return int(root.get('baseSize'), 0), parse_fields(root)


class Tables:
    def __init__(self):
        self.structs = []   # (mcc_size, x360_size, first, count)
        self.fields = []    # (mcc, x360, kind, size, child)
        self.report = []
        self.flag_maps = []     # tuples of 32: the 360 bit's place in MCC's field, -1 dropped
        self.enum_maps = []     # tuples: the 360 value's MCC value
        self.mapped = []        # (path, map) for the report
        self.flags = True       # bit maps (Halo 3's tables; ODST's are copied as before)

    def pair(self, x_fields, x_size, m_fields, m_size, path):
        """the struct's table: its index"""
        index = len(self.structs)
        self.structs.append(None)
        if path.endswith('BSP3D Nodes') and x_size == 8 and m_size == 8:
            # a collision 3D node: one 64-bit value (plane, back, front child)
            first = len(self.fields)
            self.fields.append((0, 0, K_SWAP8, 8, -1))
            self.structs[index] = (8, 8, first, 1)
            self.report.append('%-60s 64-bit node' % path[:60])
            return index
        rows = []
        xk = [f.key() for f in x_fields]
        mk = [f.key() for f in m_fields]
        pairs = []
        sm = difflib.SequenceMatcher(None, xk, mk, autojunk=False)
        for op, a0, a1, b0, b1 in sm.get_opcodes():
            if op == 'equal':
                pairs += list(zip(x_fields[a0:a1], m_fields[b0:b1]))
            elif op == 'replace':
                # renamed fields: paired in order where their kind and size agree
                for xf, mf in zip(x_fields[a0:a1], m_fields[b0:b1]):
                    if xf.kind == mf.kind and xf.size == mf.size:
                        pairs.append((xf, mf))
        # fields reordered between the two (a word the plugins split into its
        # bytes, in each platform's byte order): paired by name where the name
        # is the struct's only one of its kind on each side
        xs = {id(x) for x, _ in pairs}
        ms = {id(m) for _, m in pairs}
        left_x = [f for f in x_fields if id(f) not in xs]
        left_m = [f for f in m_fields if id(f) not in ms]
        for xf in left_x:
            same_x = [f for f in left_x if f.key() == xf.key()]
            same_m = [f for f in left_m if f.key() == xf.key() and f.size == xf.size and f.kind == xf.kind]
            if len(same_x) == 1 and len(same_m) == 1:
                pairs.append((xf, same_m[0]))
        pairs.sort(key=lambda p: p[0].offset)
        covered = 0
        last = None
        for xf, mf in pairs:
            if xf.kind is None or mf.kind is None:
                continue  # runtime pointers: MCC's left zero
            if xf.kind != mf.kind or (xf.kind not in (K_BLOCK,) and xf.size != mf.size):
                continue
            child = -1
            size = xf.size
            if xf.kind == K_BLOCK:
                child = self.pair(xf.children, xf.element_size, mf.children, mf.element_size, path + '/' + xf.name)
            # (the bytes between this field and the last paired one: the same
            # gap in both - fields no plugin names - copied as words)
            if last is not None:
                lx, lm = last
                gx, gm = xf.offset - lx, mf.offset - lm
                if gx == gm and gx > 0:
                    if gx % 4 == 0 and lx % 4 == 0 and lm % 4 == 0:
                        rows.append((lm, lx, K_SWAP4, gx, -1))
                    covered += gx
            kind = xf.kind
            if self.flags and kind in (K_COPY, K_SWAP2, K_SWAP4) and size in (1, 2, 4) and xf.type == mf.type:
                fm = flag_map(xf, mf, path + '/' + xf.name) if xf.type.startswith('flags') else None
                em = enum_map(xf, mf)
                if fm is not None:
                    if fm not in self.flag_maps:
                        self.flag_maps.append(fm)
                    kind, child = K_FLAGS, self.flag_maps.index(fm)
                    self.mapped.append((path + '/' + xf.name, fm))
                elif em is not None:
                    if em not in self.enum_maps:
                        self.enum_maps.append(em)
                    kind, child = K_ENUM, self.enum_maps.index(em)
                    self.mapped.append((path + '/' + xf.name, em))
            rows.append((mf.offset, xf.offset, kind, size, child))
            covered += xf.size
            last = (xf.offset + xf.size, mf.offset + mf.size)
        self.report.append('%-60s x360 0x%X mcc 0x%X: %d/%d fields paired, %d/%d bytes' % (
            path[:60], x_size, m_size, len(pairs), len(x_fields), covered, x_size))
        # merge runs: the same kind, contiguous in both
        merged = []
        for r in sorted(rows, key=lambda r: r[1]):
            if merged:
                p = merged[-1]
                if p[2] == r[2] and r[2] in (K_COPY, K_SWAP2, K_SWAP4) and p[0] + p[3] == r[0] and p[1] + p[3] == r[1]:
                    merged[-1] = (p[0], p[1], p[2], p[3] + r[3], -1)
                    continue
            merged.append(r)
        first = len(self.fields)
        self.fields += merged
        self.structs[index] = (m_size, x_size, first, len(merged))
        return index


def plugin_name(group):
    return group.replace('*', '_').replace('<', '_').replace('>', '_')


def main():
    plugins, out = sys.argv[1], sys.argv[2]
    odst = '--odst' in sys.argv
    # (ODST's: Plugins/ODST, the 360 retail layout of build 13895, and
    # Plugins/ODSTMCC, MCC's; the tables' names start h3xo_ so both games'
    # tables live in one unit)
    x_name, m_name, formats_game, scripting = (('ODST', 'ODSTMCC', 'ODST', 'ODST_Scripting.xml') if odst else
                                               ('Halo3', 'Halo3MCC', 'Halo3', 'H3_Scripting.xml'))
    p, P = ('h3xo_', 'H3XO_') if odst else ('h3x_', 'H3X_')
    x_dir = os.path.join(plugins, x_name)
    m_dir = os.path.join(plugins, m_name)
    t = Tables()
    t.flags = not odst
    groups = []
    for fn in sorted(os.listdir(x_dir)):
        if not fn.endswith('.xml'):
            continue
        x_size, x_fields = load(os.path.join(x_dir, fn))
        mp = os.path.join(m_dir, fn)
        m_size, m_fields = load(mp) if os.path.exists(mp) else (x_size, x_fields)
        group = fn[:-4]
        if group == '_fx_':
            group = '<fx>'
        groups.append((group, t.pair(x_fields, x_size, m_fields, m_size, group)))
    lbsp_block = lb = None
    if not odst:
        # the 360's lightmap BSPs are sLdT's block elements; MCC's are Lbsp tags
        # (ODST's 360 maps have Lbsp tags of their own, as MCC's)
        x_size, x_fields = load(os.path.join(x_dir, 'sLdT.xml'))
        lb = next(f for f in x_fields if f.kind == K_BLOCK and 'lightmap' in f.name.lower())
        m_size, m_fields = load(os.path.join(m_dir, 'Lbsp.xml'))
        groups.append(('Lbsp', t.pair(lb.children, lb.element_size, m_fields, m_size, 'Lbsp<-sLdT/' + lb.name)))
        lbsp_block = lb.offset
    # the script value types' sizes (the repository's src/Blamite/Formats/<game>/<game>_Scripting.xml):
    # an expression's 4-byte value holds one of them, big-endian on the 360
    formats = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(plugins))), 'Blamite', 'Formats', formats_game,
                           scripting)
    script_sizes = {}
    object_types = []
    if os.path.exists(formats):
        text = open(formats, encoding='utf-8-sig').read()
        text = text[text.index('<valueTypes'):text.index('</valueTypes>')]
        for op, name, size in re.findall(r'<type opcode="(0x[0-9A-Fa-f]+)" name="([^"]+)" size="(\d+)"', text):
            script_sizes[int(op, 16)] = int(size)
            if name in ('object', 'effect_scenery'):
                object_types.append(int(op, 16))
    # (MCC's scenario: its script expressions block)
    expressions = None
    if odst:
        _, m_scnr = load(os.path.join(m_dir, 'scnr.xml'))
        expressions = next(f.offset for f in m_scnr if f.kind == K_BLOCK and f.name == 'Script Expressions')

    with open(out, 'w') as f:
        if odst:
            f.write('/* h3_x360_odst_tags.inc: written by tools/h3_x360_tables.py --odst from the\n'
                    'public Assembly plugins (XboxChaos/Assembly %s: Plugins/ODST, the 360\n'
                    'retail layout, and Plugins/ODSTMCC, MCC\'s), offsets and sizes only. Do not edit. */\n\n'
                    % os.environ.get('ASSEMBLY_COMMIT', ''))
            f.write('#define H3XO_SCNR_EXPRESSIONS 0x%X\n' % expressions)
            f.write('#define H3XO_SCRIPT_OBJECT_FIRST 0x%X\n#define H3XO_SCRIPT_OBJECT_LAST 0x%X\n\n' % (min(object_types), max(object_types)))
        else:
            f.write('/* h3_x360_tags.inc: written by tools/h3_x360_tables.py from the\n'
                    'public Assembly plugins (XboxChaos/Assembly %s: Plugins/Halo3, the 360\n'
                    'retail layout, and Plugins/Halo3MCC, MCC\'s), offsets, sizes and bit places only. Do not edit. */\n\n'
                    % os.environ.get('ASSEMBLY_COMMIT', ''))
            f.write('#define H3X_SLDT_LIGHTMAP_BSPS 0x%X\n#define H3X_SLDT_LIGHTMAP_BSP_SIZE 0x%X\n\n' % (lbsp_block, lb.element_size))
        n = max(script_sizes) + 1 if script_sizes else 1
        f.write('/* the script value types\' sizes (%s) */\nstatic unsigned char const %sscript_type_sizes[%d] =\n{\n\t%s\n};\n\n'
                % (scripting, p, n, ', '.join(str(script_sizes.get(i, 4)) for i in range(n))))
        if not odst:
            f.write('/* a flags field\'s bits: the 360 bit\'s place in MCC\'s field (-1: MCC has no such bit) */\n'
                    'static signed char const h3x_flag_maps[%d][32] =\n{\n' % max(len(t.flag_maps), 1))
            for m in t.flag_maps or [tuple(range(32))]:
                f.write('\t{%s},\n' % ', '.join(str(b) for b in m))
            f.write('};\n\n/* an enum\'s values: MCC\'s for the 360\'s (a value past its list\'s end is kept) */\n'
                    'static unsigned char const h3x_enum_values[] =\n{\n')
            firsts = []
            n_values = 0
            for m in t.enum_maps or [(0,)]:
                firsts.append((n_values, len(m)))
                n_values += len(m)
                f.write('\t%s,\n' % ', '.join(str(v) for v in m))
            f.write('};\n\nstatic struct h3x_enum const h3x_enums[] =\n{\n')
            for first, count in firsts:
                f.write('\t{%d, %d},\n' % (first, count))
            f.write('};\n\n')
        f.write('static struct h3x_field const %sfields[] =\n{\n' % p)
        for r in t.fields:
            f.write('\t{0x%X, 0x%X, %d, 0x%X, %d},\n' % r)
        f.write('};\n\nstatic struct h3x_struct const %sstructs[] =\n{\n' % p)
        for s in t.structs:
            f.write('\t{0x%X, 0x%X, %d, %d},\n' % s)
        f.write('};\n\nstatic struct h3x_group const %sgroups[] =\n{\n' % p)
        for g, i in groups:
            tag = g.ljust(4).encode('latin1')
            f.write("\t{0x%02X%02X%02X%02XUL, %d}, /* %s */\n" % (tag[0], tag[1], tag[2], tag[3], i, g))
        f.write('};\n')
    if '--report' in sys.argv:
        print('\n'.join(t.report))
    if '--maps' in sys.argv:
        # the mapped fields: PATH, then 360 bit>MCC bit (x: dropped) for each bit that is not kept in place
        for path, m in t.mapped:
            print('%s: %s' % (path, ' '.join('%d>%s' % (i, 'x' if j < 0 else j) for i, j in enumerate(m) if i != j)))
        # (an enum's line has the same form: 360 value>MCC value)
    print('%d groups, %d structs, %d rows' % (len(groups), len(t.structs), len(t.fields)), file=sys.stderr)


if __name__ == '__main__':
    main()
