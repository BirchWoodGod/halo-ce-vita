# The Vita build's profile

`port/vita/pgo/vita.profdata` tells clang which code the game runs most: it
inlines the busy calls, lays out the branches and leaves the rest small. Every
build uses it when it is there (`--pgo off` leaves it out). It holds counts and
function names only.

A function whose code changed since the recording is compiled without its
counts, as if there were no profile; nothing else goes wrong. Record again
after large changes to the renderer or the simulation.

## Recording

1. Get compiler-rt's profile runtime of the same LLVM release as the `clang`
   that builds the game: `compiler-rt/lib/profile` and
   `compiler-rt/include/profile` of its source.
2. Build the recorder:

       python3 chupathingyce/configure.py --console-port port/vita --release \
           --vita-pgo-record <compiler-rt>/lib/profile --vita-test-runs
       ninja vita

3. Run it once for each scene, on a Vita or in Vita3K, with `env.txt` holding
   `HALO_FIXED_STEP=1` (a tick a frame, so a run is the same each time) and
   `HALO_PROFILE_FRAMES=1400`. At that frame it writes `profile.profraw` to the
   data folder (`halo.log`: "profile: written"). Move it away before the next
   run.
4. Merge them:

       llvm-profdata merge -sparse -o port/vita/pgo/vita.profdata *.profraw
