/*
SHADOWRUN_FUNCTIONS.H

The Shadowrun prototype's script functions, a table of their own after
Halo's (port/common/modes/shadowrun/game/shadowrun_functions.c; Shadowrun mode only): how
many (none outside the mode), one by its index, a name's index (NONE).
stubbs_functions.c's lookups answer with these in Shadowrun mode.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef SHADOWRUN_FUNCTIONS_H
#define SHADOWRUN_FUNCTIONS_H

struct hs_function_definition;

long shadowrun_function_count(void);
struct hs_function_definition *shadowrun_function_get(long index);
long shadowrun_function_find(char const *name);

#endif
