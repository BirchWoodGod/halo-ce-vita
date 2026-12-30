"""Halo 2 faces in the cutscenes (#3862): Cortana's eyes and teeth drawn over
her face.

- The pose math was right: a face node under a scaled hologram is placed by
  place_compose (port/linux/game/halo2/h2_cinematics.c) at its rest offset
  times its parent's scale. Compiled from the source with stand-ins and run
  here, so a change to it that puts the scale in twice or leaves it out
  fails.
- The draw was not: Cortana's hologram (Halo 2's transparent\\cortana
  template) is see-through, and each of her parts was sorted by its own
  centre with no depth written, so her eyeballs and teeth were drawn over
  her eyelids and lips. Her made biped now carries the engine's own
  "transparency self occludes" flag (h2_biped.c, biped_write), which draws an
  object's transparent parts into the depth buffer first and sorts them at
  the object's one place.

    python3 -m pytest tools/test_h2_cortana_faces.py
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"
CINEMATICS = (HALO2 / "h2_cinematics.c").read_text(encoding="utf-8")
BIPED = (HALO2 / "h2_biped.c").read_text(encoding="utf-8")
RENDER_OBJECTS = (ROOT / "source" / "render" / "render_objects.c").read_text(encoding="utf-8")


def function(source, signature):
    match = re.search(r"^" + re.escape(signature) + r"\([^;{]*?\)\s*\n\{", source, re.M | re.S)
    assert match, signature
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def struct(source, name):
    match = re.search(r"^struct " + name + r"\n\{.*?\n\};\n", source, re.M | re.S)
    assert match, name
    return match.group(0)


PROGRAM = r"""
#include <math.h>
#include <stdio.h>
typedef float real;
typedef struct { real x, y, z; } real_point3d;
typedef struct { real i, j, k; } real_vector3d;
""" + struct(CINEMATICS, "place") + function(CINEMATICS, "static void place_compose") + r"""
static void axes(struct place *p)
{
	p->forward.i = 1, p->forward.j = 0, p->forward.k = 0;
	p->left.i = 0, p->left.j = 1, p->left.k = 0;
	p->up.i = 0, p->up.j = 0, p->up.k = 1;
}

static int near(real a, real b)
{
	return fabsf(a - b) < 1.0e-5f;
}

int main(void)
{
	struct place root, head, eye, head_world, eye_world;
	int failures = 0;

	/* (Cortana's hologram in 01b: the root at a quarter of her size, her
	head turned a quarter about up, her left eye 0.0369 forward, 0.0251
	left, 0.0102 up of it, the model's rest) */
	axes(&root), axes(&head), axes(&eye);
	root.position.x = 10, root.position.y = 20, root.position.z = 1;
	root.scale = 0.246f;
	head.position.x = 0, head.position.y = 0, head.position.z = 0.55f;
	head.forward.i = 0, head.forward.j = 1;
	head.left.i = -1, head.left.j = 0;
	head.scale = 1;
	eye.position.x = 0.0369f, eye.position.y = 0.0251f, eye.position.z = 0.0102f;
	eye.scale = 1;
	place_compose(&root, &head, &head_world);
	place_compose(&head_world, &eye, &eye_world);
	/* (the head 0.55 x 0.246 above the root; its scale the root's) */
	if (!near(head_world.position.z, 1 + 0.55f * 0.246f) || !near(head_world.scale, 0.246f))
		printf("FAIL head %f scale %f\n", head_world.position.z, head_world.scale), failures++;
	/* (the eye at its rest offset times the head's scale, in the head's
	axes: forward is world y, left world -x) */
	if (!near(eye_world.position.x, head_world.position.x - 0.0251f * 0.246f) ||
		!near(eye_world.position.y, head_world.position.y + 0.0369f * 0.246f) ||
		!near(eye_world.position.z, head_world.position.z + 0.0102f * 0.246f) || !near(eye_world.scale, 0.246f))
	{
		printf("FAIL eye %f %f %f scale %f\n", eye_world.position.x, eye_world.position.y, eye_world.position.z,
			eye_world.scale);
		failures++;
	}
	/* (a node's own scale key scales its children, not itself: the eye
	under a head scaled again by a half) */
	head.scale = 0.5f;
	place_compose(&root, &head, &head_world);
	place_compose(&head_world, &eye, &eye_world);
	if (!near(eye_world.position.y - head_world.position.y, 0.0369f * 0.246f * 0.5f) ||
		!near(head_world.position.z, 1 + 0.55f * 0.246f) || !near(eye_world.scale, 0.246f * 0.5f))
	{
		printf("FAIL scaled head: eye %f head %f\n", eye_world.position.y - head_world.position.y, head_world.position.z);
		failures++;
	}
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


@pytest.mark.skipif(not shutil.which("cc"), reason="no C compiler")
def test_a_face_node_under_a_scaled_hologram_sits_at_its_scaled_rest(tmp_path):
    source = tmp_path / "compose.c"
    binary = tmp_path / "compose"
    source.write_text(PROGRAM)
    subprocess.run(["cc", "-std=c99", "-Wall", "-o", str(binary), str(source), "-lm"], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_cortanas_made_biped_draws_self_occluding():
    # (the cortana template's shaders marked, and the made biped flagged)
    assert re.search(r"s->alpha_blended = TRUE;\s*s->cortana = TRUE;", BIPED)
    occludes = function(BIPED, "H2_ALIGN static boolean biped_self_occludes")
    assert "model->shaders[i].cortana" in occludes
    write = function(BIPED, "H2_ALIGN static boolean biped_write")
    assert "biped_self_occludes(model)" in write
    assert "FLAG(_object_transparency_self_occludes_bit)" in write
    # (the engine's draw of the flag: the modifier effect, the object's one
    # centroid for every part - the depth pass is its effect type 2)
    flag = RENDER_OBJECTS.index("_object_transparency_self_occludes_bit")
    assert "_render_model_effect_type_modifier" in RENDER_OBJECTS[flag:flag + 400]

