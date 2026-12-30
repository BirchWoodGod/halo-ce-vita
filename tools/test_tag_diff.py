# SPDX-FileCopyrightText: 2026 The Chupathingy contributors
# SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
# SPDX-License-Identifier: GPL-3.0-or-later
"""tools/tag_diff.py's comparison rules, on made-up layouts and bytes (no map files): fields paired by name,
a big-endian value and its little-endian copy the same, derived fields kept out of the value changes, and
the gameplay / presentation split."""
import struct
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tag_diff  # noqa: E402

XBOX = """<plugin baseSize="0x18">
  <float32 name="Damage" offset="0x0" />
  <int16 name="Count" offset="0x4" />
  <tagblock name="Barrels" offset="0x8" elementSize="0x4"><float32 name="Error Angle" offset="0x0" /></tagblock>
  <stringid name="Label" offset="0x10" />
</plugin>"""

MCC = """<plugin baseSize="0x20">
  <float32 name="Damage" offset="0x0" />
  <uint64 name="Runtime Pointer" offset="0x4" />
  <int16 name="Count" offset="0xC" />
  <tagblock name="Barrels" offset="0x10" elementSize="0x4"><float32 name="Error Angle" offset="0x0" /></tagblock>
  <stringid name="Label" offset="0x18" />
</plugin>"""


def fields(text):
    return tag_diff.parse_fields(ET.fromstring(text), 'h2')


def test_fields_pair_by_name_across_layouts():
    pairs, x_only, m_only = tag_diff.pair_fields(fields(XBOX), fields(MCC))
    names = [(a.name, a.offset, b.offset) for a, b in pairs]
    assert ('Damage', 0, 0) in names
    assert ('Count', 4, 0xC) in names
    assert ('Barrels', 8, 0x10) in names
    assert ('Label', 0x10, 0x18) in names
    assert not x_only
    assert [f.name for f in m_only] == ['Runtime Pointer']


def test_byte_order_alone_is_no_change():
    words = struct.pack('>4f', 1.0, 0.5, -2.0, 1000.0)
    assert tag_diff.Comparer.swapped(words, struct.pack('<4f', 1.0, 0.5, -2.0, 1000.0))
    # a function's data: its first word bytes as they are, then floats
    header = bytes([8, 0x34, 0, 0])
    assert tag_diff.Comparer.swapped(header + struct.pack('>f', 1.0), header + struct.pack('<f', 1.0))
    assert not tag_diff.Comparer.swapped(struct.pack('>f', 1.0), struct.pack('<f', 1.5))


def test_derived_fields_are_layout():
    for path in ('Bitmaps[]/LOD1 Offset', 'Barrels[]/Acceleration Rate', 'String Data Cache Offset',
                 'Bitmaps[]/Pixels Offset', 'Phantom Shapes[]/Shape Index 0'):
        assert tag_diff.derived(path), path
    for path in ('Barrels[]/Error Angle', 'Arming Time', 'Damage Lower Bound', 'Barrels[]/Acceleration Time'):
        assert not tag_diff.derived(path), path


def test_gameplay_and_presentation():
    assert tag_diff.domain('weap', 'Barrels[]/Error Angle') == 'gameplay'
    assert tag_diff.domain('jpt!', 'Damage Lower Bound') == 'gameplay'
    assert tag_diff.domain('weap', 'Zoom-In Sound') == 'presentation'
    assert tag_diff.domain('snd!', 'Flags') == 'presentation'
    assert tag_diff.domain('hlmt', 'Disappear Distance') == 'presentation'
    assert tag_diff.domain('scnr', 'Weapons[]/Placement Flags') == 'gameplay'


def test_title_update_table_reads_whole():
    """h2_xbox_tags.c's table of the title update's values, as --updates reads it: every row parsed (38 tag
    values and Beaver Creek's two teleporter exits), each one a change, its offsets in reach."""
    rows = tag_diff.update_rows()
    assert len(rows) == 40
    assert {row[0] for row in rows} == {'weap', 'jpt!', 'proj', 'vehi', 'scnr'}
    for group, tag, block, size, element, offset, disc, update, xbe in rows:
        assert tag.startswith(('objects\\', 'scenarios\\')) and '\\\\' not in tag
        assert disc != update
        assert offset < 0x1000 and (not block or size)
        assert 0 < xbe < 0x500000
    magnum = [row for row in rows if row[1].endswith('magnum_bullet')]
    assert [(row[5], row[6], row[7]) for row in magnum] == [(0x1C, 8.0, 5.5), (0x20, 8.0, 5.5), (0x24, 8.0, 5.5)]


class FakeSource:
    """a map's tags at made-up addresses: bytes from address 0x1000"""

    def __init__(self, tags, data):
        self.tags = {key: (self, address) for key, address in tags.items()}
        self.data = data

    def read(self, address, n):
        at = address - 0x1000
        return self.data[at:at + n] if 0 <= at and at + n <= len(self.data) else None

    def pointer(self, raw):
        return raw


def test_title_update_value_reads_a_block_element():
    """a row in a block reads its element's word; a tag the map lacks or an element past the count is None"""
    data = bytearray(0x100)
    struct.pack_into('<II', data, 0x10, 2, 0x1040)  # (the block: 2 elements at 0x1040, 0x20 each)
    struct.pack_into('<f', data, 0x40 + 0x20 + 4, 19.25)
    source = FakeSource({('scnr', 'a'): 0x1000}, bytes(data))
    assert tag_diff.update_value(source, ('scnr', 'a', 0x10, 0x20, 1, 4)) == 19.25
    assert tag_diff.update_value(source, ('scnr', 'a', 0x10, 0x20, 2, 4)) is None
    assert tag_diff.update_value(source, ('scnr', 'b', 0x10, 0x20, 1, 4)) is None
