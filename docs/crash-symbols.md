# Reading a crash report

A crash report names each call by its module and the offset in it, like
`chupathingy.exe+0x56f51`. To turn that into a function and a source line,
you need the symbols of the exact build that crashed.

## Where the symbols are

From 0.9.3, every release has the symbols of its desktop builds and servers,
one zip per build. 0.9.3 has them next to the downloads. From 0.9.3a they
are on the release's debug pre-release, `v<version>-debug`, with the debug
builds:

| Build | Zip | Symbols inside |
| --- | --- | --- |
| Windows 64-bit | `chupathingyce-windows64-release-symbols.zip` | `chupathingy.pdb`, `chupathingy.exe`, `chupathingy.map`, `SDL3.pdb` |
| Windows 32-bit | `chupathingyce-windows-release-symbols.zip` | the same |
| macOS | `chupathingyce-macos-release-symbols.zip` | `chupathingy.dSYM` (Apple silicon and Intel) |
| Linux 64-bit | `chupathingyce-linux64-release-symbols.zip` | `chupathingy` with its debug information |
| Linux 32-bit | `chupathingyce-linux-release-symbols.zip` | the same |
| Server, Windows x64 | `chupathingyce-server-windows-x64-release-symbols.zip` | `chupathingyce-server.pdb`, `.exe`, `.map` |
| Server, Linux x64, x86, ARM64 | `chupathingyce-server-linux-<arch>-release-symbols.zip` | `chupathingyce-server` with its debug information |

Players never need these, and the game never downloads them. Each zip has
`build-ids.txt`, the ID of each program in it. The release checks those IDs
against the programs in the downloads before it adds the zips, so the
symbols always match the release.

Nightlies, test builds, Android, FreeBSD and releases before 0.9.3 keep
their symbols in the maintainers' private set only.

## Reading the calls

You need Python 3 and `llvm-symbolizer`, which comes with LLVM.
`tools/crash_symbols.sh` fetches the right zip once and names the calls:

```
tools/crash_symbols.sh 0.9.3 windows64-release chupathingy.exe+0x56f51 +0x9da92
tools/crash_symbols.sh 0.9.3 linux64-release report.txt
tools/crash_symbols.sh 0.9.3 macos-release --arch arm64 +0x1a2b3c
```

Pass the calls or the report's file. That can be the site's JSON or the
report file's `frame` lines. The answer gives each call's function, file
and line, with inlined functions under it:

```
#0  chupathingy.exe+0x56f51
        bgfx::gl::RendererContextGL::submit(...)  ...\bgfx\src\renderer_gl.cpp:10532:0
#1  ntdll.dll+0x4f2a0
        ?
```

Calls in other modules (Windows, the GPU driver) show `?`. The first call
is where it crashed. The others are return addresses, so the script reads
one byte before each, and the line is the call itself, not the line after
it. If none of the offsets you pass are return addresses, add `--exact`.

If the report has a `build_id`, the script checks it against the symbols.
A warning that it is "another build's" means the version or the build is
wrong. Check the report's `version`, `platform` and `architecture`.

On a Mac, a universal build has one symbol set for each chip. Use
`--arch arm64` for Apple silicon and `--arch x86_64` for Intel. The
report's `architecture` says which one crashed.

## By hand

Unzip the build's symbols and point `tools/symbolize_crash.py` at them:

```
python3 tools/symbolize_crash.py --symbols chupathingy.pdb +0x56f51
python3 tools/symbolize_crash.py --symbols chupathingy +0x1f5edc0
python3 tools/symbolize_crash.py --symbols chupathingy.dSYM --arch arm64 +0x1a2b3c
```

Keep the PDB next to the `.exe` from the same zip. To check the IDs
yourself:

- Windows: `llvm-pdbutil dump --summary chupathingy.pdb` gives the GUID and
  age. `llvm-readobj --coff-debug-directory chupathingy.exe` must give the
  same `PDBGUID` and `PDBAge`.
- Linux: `llvm-readobj --notes chupathingy` gives the GNU build ID.
- macOS: `dwarfdump --uuid chupathingy.dSYM` and `dwarfdump --uuid` on
  `ChupathingyCE.app/Contents/MacOS/chupathingy` give the same UUIDs.
