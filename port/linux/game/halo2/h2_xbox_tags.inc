/*
H2_XBOX_TAGS.INC

The Xbox-to-MCC tag tables (h2_xbox_tags.c). Each span: { MCC offset, Xbox
offset, bytes }. Found by comparing the same tags of the owner's retail Xbox
maps (build 02.09.27.09809) and MCC maps (work/h2-xbox/tools/spans.py and
hexcmp.py); where MCC's havok shapes carry a 32-byte header (a 64-bit
pointer and its padding) the Xbox's carry 16, and where MCC pads a vector to
16 bytes the Xbox's may not.
*/

/* ---------- phmo: the physics model */

/* a rigid body (MCC 0xA0, the Xbox's 0x90): to the shape's type and index
alike; the mass at 0x3C (MCC 0x40, then 12 bytes of padding); the centre
of mass and the inertia rows from 0x40 (MCC 0x50) */
static struct h2x_span const h2x_phmo_rigid_body_spans[] =
{
	{ 0x00, 0x00, 0x3C },
	{ 0x40, 0x3C, 0x04 },
	{ 0x50, 0x40, 0x50 },
};
static struct h2x_struct const h2x_phmo_rigid_body = H2X_STRUCT_SPANS(0xA0, 0x90, h2x_phmo_rigid_body_spans);

/* a sphere (MCC 0xA0, the Xbox's 0x80): name, material and the rest to
0x20; its havok header 12 bytes and the radius after it (MCC 0x38, after
24); a second header of 16 bytes (MCC 32), then the rotation's three rows
and the translation - its centre (MCC 0x60, 0x90) */
static struct h2x_span const h2x_phmo_sphere_spans[] =
{
	{ 0x00, 0x00, 0x20 },
	{ 0x38, 0x2C, 0x04 },
	{ 0x60, 0x40, 0x40 },
};
static struct h2x_struct const h2x_phmo_sphere = H2X_STRUCT_SPANS(0xA0, 0x80, h2x_phmo_sphere_spans);

/* a box (MCC 0xB0, the Xbox's 0x90): name, material and the rest to 0x20;
two havok headers of 16 bytes where MCC's are 32 - the half extents after
the first (MCC 0x40), the rotation and translation after the second (MCC
0x70, 0xA0) */
static struct h2x_span const h2x_phmo_box_spans[] =
{
	{ 0x00, 0x00, 0x20 },
	{ 0x40, 0x30, 0x10 },
	{ 0x70, 0x50, 0x40 },
};
static struct h2x_struct const h2x_phmo_box = H2X_STRUCT_SPANS(0xB0, 0x90, h2x_phmo_box_spans);

/* a polyhedron (MCC 0x120, the Xbox's 0x100): its havok header 16 bytes
(MCC 32); the box around it (MCC 0x40); its four-vectors' count (MCC 0x68)
and the three rows inside it (MCC 0x70); its vertices' count (MCC 0x100)
and its planes' (MCC 0x110) */
static struct h2x_span const h2x_phmo_polyhedron_spans[] =
{
	{ 0x000, 0x00, 0x20 },
	{ 0x040, 0x30, 0x20 },
	{ 0x068, 0x54, 0x08 },
	{ 0x070, 0x60, 0x90 },
	{ 0x100, 0xF0, 0x04 },
	{ 0x110, 0xF8, 0x08 },
};
static struct h2x_struct const h2x_phmo_polyhedron = H2X_STRUCT_SPANS(0x120, 0x100, h2x_phmo_polyhedron_spans);

/* a pill (MCC 0x60, the Xbox's 0x50): to 0x20 alike; its havok header 12
bytes and the radius after it (MCC 0x38, after 24); its bottom and top,
four floats each, from 0x30 (MCC 0x40) */
static struct h2x_span const h2x_phmo_pill_spans[] =
{
	{ 0x00, 0x00, 0x20 },
	{ 0x38, 0x2C, 0x04 },
	{ 0x40, 0x30, 0x20 },
};
static struct h2x_struct const h2x_phmo_pill = H2X_STRUCT_SPANS(0x60, 0x50, h2x_phmo_pill_spans);

/* a list (MCC 0x68, the Xbox's 0x38): its havok header 16 bytes (MCC
32); its count (MCC 0x20) and its children's type and index, 8 bytes each
(MCC 16 apart from 0x28) */
static struct h2x_span const h2x_phmo_list_spans[] =
{
	{ 0x20, 0x10, 0x08 },
	{ 0x28, 0x18, 0x08 },
	{ 0x38, 0x20, 0x08 },
	{ 0x48, 0x28, 0x08 },
	{ 0x58, 0x30, 0x08 },
};
static struct h2x_struct const h2x_phmo_list = H2X_STRUCT_SPANS(0x68, 0x38, h2x_phmo_list_spans);

/* a list shape (MCC 0x10, the Xbox's 0x08): a child of a list of more than
four - its type and index, then padding */
static struct h2x_span const h2x_phmo_list_shape_spans[] =
{
	{ 0x00, 0x00, 0x04 },
};
static struct h2x_struct const h2x_phmo_list_shape = H2X_STRUCT_SPANS(0x10, 0x08, h2x_phmo_list_shape_spans);

/* a bounding volume tree over a shape (MCC 0x28, the Xbox's 0x14): its
havok header 12 bytes (MCC 24), then the shape it is over - type and index
(MCC 0x18). Midship's platform's, over its list of eight */
static struct h2x_span const h2x_phmo_mopp_spans[] =
{
	{ 0x18, 0x0C, 0x04 },
};
static struct h2x_struct const h2x_phmo_mopp = H2X_STRUCT_SPANS(0x28, 0x14, h2x_phmo_mopp_spans);

static struct h2x_span const h2x_phmo_spans[] =
{
	{ 0x000, 0x000, 0x110 },
};
static struct h2x_block const h2x_phmo_blocks[] =
{
	{ 0x38, 0x38, &h2x_phmo_rigid_body },
	{ 0x48, 0x48, &h2x_phmo_sphere },
	{ 0x58, 0x58, &h2x_phmo_pill },
	{ 0x60, 0x60, &h2x_phmo_box },
	{ 0x70, 0x70, &h2x_phmo_polyhedron },
	{ 0x90, 0x90, &h2x_phmo_list },
	{ 0x98, 0x98, &h2x_phmo_list_shape },
	{ 0xA0, 0xA0, &h2x_phmo_mopp },
};
static struct h2x_struct const h2x_phmo = H2X_STRUCT(0x110, 0x110, h2x_phmo_spans, h2x_phmo_blocks);

/* ---------- lsnd: the looping sound */

/* (MCC 0x34, the Xbox's 0x2C): MCC's begins with an 8-byte tag reference
the Xbox's has not; the rest - flags, the times, the continuous damage
effect, the tracks (MCC 0x24) and the detail sounds (MCC 0x2C) - the same,
8 bytes on. The tracks' and details' elements are alike */
static struct h2x_span const h2x_lsnd_spans[] =
{
	{ 0x08, 0x00, 0x2C },
};
static struct h2x_struct const h2x_lsnd = H2X_STRUCT_SPANS(0x34, 0x2C, h2x_lsnd_spans);

/* ---------- char: the character */

/* (MCC 0x104, the Xbox's 0xEC): alike to 0xEC - its flags, its parent and
unit and variants' references, and every block from 0x2C to 0xE4 at the
same offsets, their elements alike (work/h2-xbox/tools/layout.py over 03a's
characters: generic, generic_turret, marine, elite, grunt) -; MCC's root
goes on 0x18 bytes the Xbox's has not, a block at 0xFC among them (MCC
only): left empty */
static struct h2x_span const h2x_char_spans[] =
{
	{ 0x00, 0x00, 0xEC },
};
static struct h2x_struct const h2x_char = H2X_STRUCT_SPANS(0x104, 0xEC, h2x_char_spans);

/* ---------- the groups */

static struct h2x_group const h2x_groups[] =
{
	{ 'phmo', &h2x_phmo },
	{ 'lsnd', &h2x_lsnd },
	{ 'char', &h2x_char },
};
