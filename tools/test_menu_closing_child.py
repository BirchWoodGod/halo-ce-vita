"""A menu's child widget whose 'widget deleted' handler replaces its whole
screen, closed first, deleted that screen from inside its own deletion. The
screen's deletion skipped the child (its recursion lock) but left it linked
to the screen and its next sibling, and the child's own deletion then
unlinked itself from widgets already freed (source/interface/ui_widget.c:
ui_widget_delete_children_recursive). The child is now let go of there, and
finishes its deletion detached.

ui_widget_delete_children_recursive is taken from the game's source and run
against a small ui_widget_delete of stand-ins that records every widget it
frees and fails on any link into a freed one."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
WIDGET = (ROOT / "source" / "interface" / "ui_widget.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define match_assert(file, line, x) do { if (!(x)) { printf("assert %d\n", line); exit(1); } } while (0)
struct widget_instance
{
	int id;
	boolean delete_recursion_lock;
	boolean freed;
	int handler_runs;
	struct widget_instance *previous, *next, *parent, *child, *focused_child;
};
static void ui_widget_delete(struct widget_instance *widget);
@FUNCTION@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static struct widget_instance *screen, *replacement, *children[3];
static int live;

static struct widget_instance *widget_new(int id)
{
	struct widget_instance *widget = calloc(1, sizeof(*widget));
	widget->id = id;
	live++;
	return widget;
}

/* the middle child's handler: a screen opened in place of its own */
static void replace_screen(void)
{
	replacement = widget_new(100);
	ui_widget_delete(screen);
	screen = replacement;
}

/* as the game's, of what matters here: locked, its handler, its children,
then unlinked from its siblings and parent and freed (here, marked: a freed
widget's memory stays for the checks) */
static void ui_widget_delete(struct widget_instance *widget)
{
	CHECK(!widget->freed);
	if (widget->delete_recursion_lock)
		return;
	widget->delete_recursion_lock = TRUE;
	if (widget == children[1])
	{
		widget->handler_runs++;
		replace_screen();
	}
	ui_widget_delete_children_recursive(widget);
	CHECK(!widget->previous || !widget->previous->freed);
	CHECK(!widget->next || !widget->next->freed);
	CHECK(!widget->parent || !widget->parent->freed);
	if (widget->previous)
		widget->previous->next = widget->next;
	if (widget->next)
		widget->next->previous = widget->previous;
	if (widget->parent && widget->parent->child == widget)
		widget->parent->child = widget->next;
	widget->freed = TRUE;
	live--;
}

int main(void)
{
	int index;

	screen = widget_new(0);
	for (index = 0; index < 3; index++)
	{
		children[index] = widget_new(index + 1);
		children[index]->parent = screen;
		if (index)
		{
			children[index]->previous = children[index - 1];
			children[index - 1]->next = children[index];
		}
	}
	screen->child = children[0];
	screen->focused_child = children[1];
	/* the focused middle child is closed first */
	ui_widget_delete(children[1]);
	CHECK(screen == replacement && !screen->freed);
	CHECK(children[0]->freed && children[1]->freed && children[2]->freed);
	CHECK(children[1]->handler_runs == 1);
	/* the replacement alone is left */
	CHECK(live == 1);
	/* a screen closed as usual: every child deleted */
	{
		struct widget_instance *other = widget_new(200), *first = widget_new(201), *second = widget_new(202);

		first->parent = second->parent = other;
		first->next = second;
		second->previous = first;
		other->child = first;
		ui_widget_delete(other);
		CHECK(first->freed && second->freed && other->freed);
		CHECK(live == 1);
	}
	printf("ok\n");
	return 0;
}
"""


def test_a_closing_child_that_replaces_its_screen(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "closing_child.c"
    source.write_text(HARNESS.replace("@FUNCTION@", function(WIDGET, "ui_widget_delete_children_recursive")))
    binary = tmp_path / "closing_child"
    subprocess.run([cc, "-std=c99", "-Wall", "-o", str(binary), str(source)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout
