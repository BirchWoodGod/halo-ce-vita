"""SELECT PROFILE's cards in the Chupathingy menus (port/linux/game/
menu_profile_cards.h, drawn by menu_profiles.c): five cards between the
title's band and the prompts, never overlapping, the pointer finding the
card under it, the list scrolled to the card chosen, the Spartan's head and
shoulders cut from its art, and the panel's Spartan, labels and values
inside the panel whatever the values take."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"
# (the menus' title band ends above this, and the prompts' bar starts below it)
TOP, BOTTOM = 86, 394


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("menu_profile_cards") / "menu_profile_cards_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-I", str(GAME),
		str(ROOT / "tools/tests/menu_profile_cards_test.c"), "-o", str(built)], check=True)
	return built


def run(program, *args):
	return subprocess.run([str(program), *map(str, args)], capture_output=True, text=True, check=True).stdout


def boxes(output):
	return [(line.split()[0], tuple(float(v) for v in line.split()[1:])) for line in output.splitlines()]


def test_five_cards_evenly_spread_without_overlap(program):
	rows = boxes(run(program, "rows"))
	cards = [box for name, box in rows if name == "row"]
	panel = dict(rows)["panel"]
	assert len(cards) == 5
	assert cards[0][1] == TOP and cards[-1][3] == BOTTOM
	for upper, lower in zip(cards, cards[1:]):
		assert upper[3] < lower[1]
		assert lower[1] - upper[1] == cards[1][1] - cards[0][1]
	assert all(card[2] < panel[0] for card in cards)
	assert panel[1] == TOP and panel[3] == BOTTOM


def test_pointer_finds_the_card_under_it(program):
	cards = [box for name, box in boxes(run(program, "rows")) if name == "row"]
	for index, card in enumerate(cards):
		middle = ((card[0] + card[2]) / 2, (card[1] + card[3]) / 2)
		assert run(program, "at", *middle, 5).strip() == str(index)
	# (between two cards, past the last one shown, or in the panel: none)
	assert run(program, "at", 100, (cards[0][3] + cards[1][1]) / 2, 5).strip() == "-1"
	assert run(program, "at", 100, (cards[3][1] + cards[3][3]) / 2, 3).strip() == "-1"
	assert run(program, "at", 500, (cards[0][1] + cards[0][3]) / 2, 5).strip() == "-1"


@pytest.mark.parametrize("first, chosen, items, expected", [
	(0, 0, 3, 0),
	(0, 4, 7, 0),
	(0, 5, 7, 1),
	(0, 6, 7, 2),
	(2, 1, 7, 1),
	# (a profile deleted from the last page: the list moved up)
	(3, 4, 6, 1),
])
def test_list_scrolled_to_the_card_chosen(program, first, chosen, items, expected):
	assert int(run(program, "first", first, chosen, items)) == expected


def test_portrait_is_the_head_and_shoulders(program):
	shown = dict(boxes(run(program, "portrait", 0)))
	card, picture, source, text = shown["card"], shown["picture"], shown["source"], shown["text"]
	assert source == (0, 0, 143, 82)
	assert card[0] < picture[0] and picture[2] <= text[0] and text[2] < card[2]
	assert card[1] < picture[1] and picture[3] < card[3]
	# (Create New Profile's outline: the same share, lower, around its question mark)
	assert dict(boxes(run(program, "portrait", 1)))["source"] == (0, 44, 143, 126)


@pytest.mark.parametrize("lines", [
	(1, 1, 1, 0), (1, 1, 1, 1), (1, 0, 1, 1), (1, 1, 2, 1), (2, 2, 2, 1), (0, 0, 0, 0),
])
def test_panel_fits_its_data(program, lines):
	shown = boxes(run(program, "panel", *lines))
	panel = dict(boxes(run(program, "rows")))["panel"]
	places = [box for _, box in shown]
	for box in places:
		assert panel[0] < box[0] <= box[2] < panel[2]
		assert panel[1] < box[1] <= box[3] < panel[3]
	ordered = sorted(places, key=lambda box: box[1])
	for upper, lower in zip(ordered, ordered[1:]):
		assert upper[3] <= lower[1]
	picture = dict(shown)["picture"]
	assert picture[3] - picture[1] <= 132
	# (a level's name on two lines and the rest on one still leaves most of the Spartan)
	if sum(lines[:3]) <= 4:
		assert picture[3] - picture[1] >= 100
	assert sum(name == "label" for name, _ in shown) == sum(1 for value in lines[:3] if value)


def test_panel_spartan_keeps_its_art_shape(program):
	picture = dict(boxes(run(program, "panel", 1, 1, 1, 0)))["picture"]
	width, height = picture[2] - picture[0], picture[3] - picture[1]
	assert height == 132
	assert abs(width / height - 143 / 294) < 0.01


@pytest.mark.parametrize("text, expected", [
	("DEFAULT", "Default"),
	("BUMPER JUMPER", "Bumper Jumper"),
	("SWAP A, L TRIGGER", "Swap A, L Trigger"),
	("SWAP B, R STICK", "Swap B, R Stick"),
	("CUSTOM", "Custom"),
])
def test_layout_names_as_the_card_words_them(program, text, expected):
	assert run(program, "title", text).strip() == expected
