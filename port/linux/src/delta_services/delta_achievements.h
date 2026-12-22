/*
DELTA_ACHIEVEMENTS.H

Service 14, achievements: a title's achievements (Halo 3's 49) earned
as per-title badges on the profile. Planned after New Year; nothing is
written until then.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_ACHIEVEMENTS_H
#define DELTA_ACHIEVEMENTS_H

/* an achievement earned (its number in the title's own list): NOT_YET */
int delta_achievements_award(int title, unsigned long long player, int achievement);

#endif
