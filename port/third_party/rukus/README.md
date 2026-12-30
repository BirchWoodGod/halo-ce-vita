# Rukus

Chupathingy's physics module, MIT (see `LICENSE`): Jolt Physics by Jorrit
Rouwe and contributors (release v5.5.0) with Rukus's C interface on it
(`include/rukus.h`, `src/rukus.cpp`). Its own repository holds Jolt's
history and Rukus's commits on top; this folder is a copy of the files the
game builds, at the commit `RUKUS_VERSION` names.

- `Jolt/`: Jolt Physics v5.5.0's `Jolt` folder, unchanged.
- `include/rukus.h`, `src/rukus.cpp`: the C interface. The game calls only
  this (`port/common/modes/ragdolls/game/physics_jolt.cpp` for the ragdolls,
  `port/linux/game/halo2/h2_physics_jolt.cpp` for Halo 2 mode's props and
  hulls); nothing in the game calls Jolt itself.
- `LICENSE`: MIT, with Rukus's and Jolt's copyright lines.

The desktop builds compile the units `Jolt/Jolt.cmake` lists, with its
defaults (no debug renderer, profiler, object streams or asserts), less
`Core/JobSystemThreadPool.cpp` and `Physics/StateRecorderImpl.cpp`, which
nothing uses (worlds step on the game's thread), and `src/rukus.cpp`
(`tools/linux_build.py`, `jolt_sources`). The consoles and the dedicated
server leave it out; `configure.py --without-ragdolls` leaves it out of the
desktop builds too.

To update: copy `Jolt/`, `include/`, `src/` and `LICENSE` from a Rukus
commit (`git archive <commit> Jolt include src LICENSE`), and put that
commit in `RUKUS_VERSION`. Change Rukus in its own repository, not here.
