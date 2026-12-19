#!/usr/bin/env python3
"""h3_x360_tables.py: writes port/linux/game/ark/h3_x360_tags.inc, the tables that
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
      port/linux/game/ark/h3_x360_tags.inc

and the file comes out byte for byte the same.

The two layouts are lined up field by field, by name (difflib), per struct:
the root and each tag block. What MCC has and the 360 does not is left zero
(MCC's 64-bit runtime pointers, its added blocks); what the 360 has and MCC
does not is dropped.

  python3 tools/h3_x360_tables.py ASSEMBLY/src/Assembly/Plugins port/linux/game/ark/h3_x360_tags.inc [--report]
"""
import difflib
import os
import re
import sys
import xml.etree.ElementTree as ET

# swap kinds (h3_x360.c's enum, same order)
K_COPY, K_SWAP2, K_SWAP4, K_REF, K_DATA, K_BLOCK, K_DATUM, K_SWAP8 = range(8)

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
    __slots__ = ('name', 'type', 'offset', 'size', 'kind', 'element_size', 'children')

    def __init__(self, name, type_, offset, size, kind, element_size=0, children=None):
        self.name, self.type, self.offset, self.size, self.kind = name, type_, offset, size, kind
        self.element_size, self.children = element_size, children or []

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
            out.append(Field(name, t, off, size, kind))
        else:
            raise SystemExit('unknown plugin field type %s' % e.tag)
    out.sort(key=lambda f: f.offset)
    return out


def load(path):
    root = ET.parse(path).getroot()
    return int(root.get('baseSize'), 0), parse_fields(root)


class Tables:
    def __init__(self):
        self.structs = []   # (mcc_size, x360_size, first, count)
        self.fields = []    # (mcc, x360, kind, size, child)
        self.report = []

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
            rows.append((mf.offset, xf.offset, xf.kind, size, child))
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
    x_dir = os.path.join(plugins, 'Halo3')
    m_dir = os.path.join(plugins, 'Halo3MCC')
    t = Tables()
    groups = []
    for fn in sorted(os.listdir(x_dir)):
        if not fn.endswith('.xml'):
            continue
        x_size, x_fields = load(os.path.join(x_dir, fn))
        mp = os.path.join(m_dir, fn)
        m_size, m_fields = load(mp) if os.path.exists(mp) else (x_size, x_fields)
        root = ET.parse(os.path.join(x_dir, fn)).getroot()
        group = fn[:-4]
        if group == '_fx_':
            group = '<fx>'
        groups.append((group, t.pair(x_fields, x_size, m_fields, m_size, group)))
    # the 360's lightmap BSPs are sLdT's block elements; MCC's are Lbsp tags
    x_size, x_fields = load(os.path.join(x_dir, 'sLdT.xml'))
    lb = next(f for f in x_fields if f.kind == K_BLOCK and 'lightmap' in f.name.lower())
    m_size, m_fields = load(os.path.join(m_dir, 'Lbsp.xml'))
    groups.append(('Lbsp', t.pair(lb.children, lb.element_size, m_fields, m_size, 'Lbsp<-sLdT/' + lb.name)))
    lbsp_block = lb.offset
    # the script value types' sizes (the repository's src/Blamite/Formats/Halo3/H3_Scripting.xml):
    # an expression's 4-byte value holds one of them, big-endian on the 360
    formats = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(plugins))), 'Blamite', 'Formats', 'Halo3',
                           'H3_Scripting.xml')
    script_sizes = {}
    if os.path.exists(formats):
        text = open(formats, encoding='utf-8-sig').read()
        text = text[text.index('<valueTypes'):text.index('</valueTypes>')]
        for op, size in re.findall(r'<type opcode="(0x[0-9A-Fa-f]+)" name="[^"]+" size="(\d+)"', text):
            script_sizes[int(op, 16)] = int(size)

    with open(out, 'w') as f:
        f.write('/* h3_x360_tags.inc: written by tools/h3_x360_tables.py from the\n'
                'public Assembly plugins (XboxChaos/Assembly %s: Plugins/Halo3, the 360\n'
                'retail layout, and Plugins/Halo3MCC, MCC\'s), offsets and sizes only. Do not edit. */\n\n'
                % os.environ.get('ASSEMBLY_COMMIT', ''))
        f.write('#define H3X_SLDT_LIGHTMAP_BSPS 0x%X\n#define H3X_SLDT_LIGHTMAP_BSP_SIZE 0x%X\n\n' % (lbsp_block, lb.element_size))
        n = max(script_sizes) + 1 if script_sizes else 1
        f.write('/* the script value types\' sizes (H3_Scripting.xml) */\nstatic unsigned char const h3x_script_type_sizes[%d] =\n{\n\t%s\n};\n\n'
                % (n, ', '.join(str(script_sizes.get(i, 4)) for i in range(n))))
        f.write('static struct h3x_field const h3x_fields[] =\n{\n')
        for r in t.fields:
            f.write('\t{0x%X, 0x%X, %d, 0x%X, %d},\n' % r)
        f.write('};\n\nstatic struct h3x_struct const h3x_structs[] =\n{\n')
        for s in t.structs:
            f.write('\t{0x%X, 0x%X, %d, %d},\n' % s)
        f.write('};\n\nstatic struct h3x_group const h3x_groups[] =\n{\n')
        for g, i in groups:
            tag = g.ljust(4).encode('latin1')
            f.write("\t{0x%02X%02X%02X%02XUL, %d}, /* %s */\n" % (tag[0], tag[1], tag[2], tag[3], i, g))
        f.write('};\n')
    if '--report' in sys.argv:
        print('\n'.join(t.report))
    print('%d groups, %d structs, %d rows' % (len(groups), len(t.structs), len(t.fields)), file=sys.stderr)


if __name__ == '__main__':
    main()
