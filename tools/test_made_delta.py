"""A made level's files sent again as only what changed (port/linux/game/halo2/made_delta.c).

made_delta.c is compiled into a small harness as a 64-bit and (where the compiler and a 32-bit zlib allow) a 32-bit
program - the PC's and the Vita's builds of the same unit -, which must cut the same chunks and write the same index,
and each apply the other's patches. A send to a folder standing in for the card (patches and the target index) is put
in place by made_delta_settle; a damaged patch, a send cut short and a patch for another base leave the card's files as
they were; a patch that keeps every byte's place is put in where the file lies, behind a journal that a cut-off run
puts back first."""
import random
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"

HARNESS = r"""
/* deltatool: the engine's made_delta.c on the host, for measurements and tests.
   deltatool chunks FILE                    : chunk count, size, hash
   deltatool index DIR                      : DIR/delta.idx for DIR's files (not delta.*, not *.dpatch/*.dnew)
   deltatool diff OLDDIR NEWDIR             : per file, the bytes a patch would carry (no files written)
   deltatool send OLDDIR NEWDIR CARD        : a send from NEWDIR to CARD (a folder standing in for the Vita's, holding
                                              OLDDIR's files and index): patches / new files + delta.idx.next written
                                              into CARD, as Setup would; prints bytes sent
   deltatool settle CARD                    : made_delta_settle on CARD (the Vita's side)
   deltatool apply BASE PATCH OUT           : one patch applied */
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "made_delta.h"

void platform_log(const char *format, ...)
{
	va_list list;

	va_start(list, format);
	vfprintf(stderr, format, list);
	va_end(list);
	fputc('\\n', stderr);
}

static double now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec * 1e-9;
}

static int skipped(char const *name)
{
	size_t n = strlen(name);

	return name[0] == '.' || !strncmp(name, "delta.idx", 9) || (n > 7 && !strcmp(name + n - 7, ".dpatch")) ||
		(n > 5 && !strcmp(name + n - 5, ".dnew"));
}

/* DIR's regular files, sorted, NULL-ended */
static char **names_of(char const *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char **names = calloc(1024, sizeof(char *)), path[1200];
	int n = 0, i, j;
	struct stat st;

	while (d && (e = readdir(d)) && n < 1023)
	{
		snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		if (skipped(e->d_name) || stat(path, &st) || !S_ISREG(st.st_mode))
			continue;
		names[n++] = strdup(e->d_name);
	}
	if (d)
		closedir(d);
	for (i = 0; i < n; i++)
		for (j = i + 1; j < n; j++)
			if (strcmp(names[i], names[j]) > 0)
			{
				char *t = names[i];

				names[i] = names[j], names[j] = t;
			}
	return names;
}

static void folder_of(char *out, size_t size, char const *dir)
{
	snprintf(out, size, "%s/", dir);
}

int main(int argc, char **argv)
{
	char folder[1200], path[1200], other[1200], why[MADE_DELTA_WHY];

	if (argc == 3 && !strcmp(argv[1], "chunks"))
	{
		struct made_delta_file f;
		double t = now();

		if (!made_delta_file_chunks(argv[2], "x", &f))
			return 1;
		printf("%s: %llu bytes, %ld chunks, hash %016llx, %.2f s\\n", argv[2], f.size, f.chunk_count, f.hash, now() - t);
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "index"))
	{
		struct made_delta_index index;
		char **names = names_of(argv[2]);
		long k, chunks = 0;

		folder_of(folder, sizeof(folder), argv[2]);
		if (!made_delta_index_folder(folder, (char const *const *)names, &index))
			return 1;
		for (k = 0; k < index.file_count; k++)
			chunks += index.files[k].chunk_count;
		snprintf(path, sizeof(path), "%sdelta.idx", folder);
		{
			struct stat st;

			stat(path, &st);
			printf("%s: %ld files, %ld chunks, index %ld bytes\\n", argv[2], index.file_count, chunks, (long)st.st_size);
		}
		return 0;
	}
	if (argc == 4 && !strcmp(argv[1], "diff"))
	{
		char **names = names_of(argv[3]);
		unsigned long long all = 0, sent = 0;
		int n;

		for (n = 0; names[n]; n++)
		{
			struct made_delta_file a, b;
			unsigned long long literal;
			int had;

			snprintf(path, sizeof(path), "%s/%s", argv[2], names[n]);
			snprintf(other, sizeof(other), "%s/%s", argv[3], names[n]);
			had = made_delta_file_chunks(path, names[n], &a);
			if (!made_delta_file_chunks(other, names[n], &b))
				return 1;
			literal = had ? made_delta_literal_bytes(&a, &b) : b.size;
			if (had && a.hash == b.hash && a.size == b.size)
				literal = 0;
			printf("%-28s %12llu bytes %6ld chunks: %s %12llu bytes new (%ld changed chunks of %ld)\\n", names[n], b.size, b.chunk_count,
				!had ? "missing" : literal ? "changed" : "same   ", literal, literal ? -1L : 0L, b.chunk_count);
			all += b.size;
			sent += literal;
			if (had)
				made_delta_file_free(&a);
			made_delta_file_free(&b);
		}
		printf("total %llu bytes; new %llu bytes\\n", all, sent);
		return 0;
	}
	if (argc == 5 && !strcmp(argv[1], "send"))
	{
		/* (Setup's send, the card a folder: its index read, a patch or a whole file for each changed file, the target index last) */
		struct made_delta_index card, target;
		char **names = names_of(argv[3]);
		unsigned long long sent = 0, whole = 0;
		long k;
		double t = now();

		snprintf(path, sizeof(path), "%s/delta.idx", argv[4]);
		if (!made_delta_index_read(path, &card))
			memset(&card, 0, sizeof(card));
		folder_of(folder, sizeof(folder), argv[3]);
		snprintf(path, sizeof(path), "%sdelta.idx", folder);
		if (!made_delta_index_read(path, &target))
		{
			fprintf(stderr, "no index in %s (deltatool index first)\\n", argv[3]);
			return 1;
		}
		(void)names;
		for (k = 0; k < target.file_count; k++)
		{
			struct made_delta_file const *to = &target.files[k], *from = made_delta_index_find(&card, to->name);
			unsigned long long literal = 0, patch_size = 0;

			whole += to->size;
			snprintf(other, sizeof(other), "%s%s", folder, to->name);
			if (from && from->size == to->size && from->hash == to->hash)
			{
				printf("%-28s same\\n", to->name);
				continue;
			}
			{
				FILE *out;

				snprintf(path, sizeof(path), "%s/%s.dpatch", argv[4], to->name);
				out = fopen(path, "wb");
				if (!out || !made_delta_patch_write(out, from, other, to, &literal, &patch_size))
					return 1;
				fclose(out);
				printf("%-28s patch %llu bytes (%llu new of %llu)%s\\n", to->name, patch_size, literal, to->size, from ? "" : " (none there)");
				sent += patch_size;
			}
		}
		{
			unsigned long size;
			unsigned char *bytes = made_delta_index_bytes(&target, &size);
			FILE *out;

			snprintf(path, sizeof(path), "%s/delta.idx.next", argv[4]);
			out = fopen(path, "wb");
			fwrite(bytes, 1, size, out);
			fclose(out);
			sent += size;
			printf("%-28s %lu bytes\\n", "delta.idx.next", size);
		}
		printf("sent %llu bytes of %llu (%.1f%%), index read %s; %.2f s\\n", sent, whole, 100.0 * sent / (whole ? whole : 1),
			card.file_count ? "yes" : "none (whole send)", now() - t);
		return 0;
	}
	if (argc == 3 && !strcmp(argv[1], "settle"))
	{
		double t = now();
		int ok;

		folder_of(folder, sizeof(folder), argv[2]);
		ok = made_delta_settle(folder, why, sizeof(why));
		printf("settle %s: %s%s (%.2f s)\\n", argv[2], ok ? "ok" : "FAILED: ", ok ? "" : why, now() - t);
		return ok ? 0 : 1;
	}
	if (argc == 5 && !strcmp(argv[1], "apply"))
	{
		int ok = made_delta_apply(argv[2], argv[3], argv[4], NULL, why, sizeof(why));

		printf("apply: %s%s\\n", ok ? "ok" : "FAILED: ", ok ? "" : why);
		return ok ? 0 : 1;
	}
	fprintf(stderr, "usage: see the head of deltatool.c\\n");
	return 2;
}

"""


def build(work, bits):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    binary = work / f"delta{bits}"
    result = subprocess.run([compiler, f"-m{bits}", "-std=gnu11", "-O1", "-Wall", "-Wno-unused-function", "-Wno-format-truncation",
                             "-Wno-comment", "-I", str(HALO2), "-o", str(binary), str(work / "harness.c"), str(HALO2 / "made_delta.c"),
                             "-lz"], capture_output=True, text=True)
    return binary if result.returncode == 0 else None


def run(binary, *arguments, check=True):
    return subprocess.run([str(binary), *map(str, arguments)], capture_output=True, text=True, check=check)


def harnesses(work):
    (work / "harness.c").write_text(HARNESS)
    built = {bits: build(work, bits) for bits in (64, 32)}
    assert built[64], "the 64-bit harness does not compile"
    return built


def level_files(seed, size=3 << 20):
    """two versions of a made level's files: the second with bytes changed, put in, taken out and added at the end"""
    rng = random.Random(seed)
    words = [rng.randbytes(rng.randrange(16, 400)) for _ in range(300)]
    base = bytearray()
    while len(base) < size:
        base += rng.choice(words) if rng.random() < 0.7 else rng.randbytes(rng.randrange(64, 4096))
        if rng.random() < 0.05:
            base += bytes(rng.randrange(1000, 40000))   # (runs of zeros, as a bind's)
    target = bytearray(base)
    target[size // 3: size // 3 + 24] = rng.randbytes(24)                   # a few bytes (a fog's)
    target[size // 2: size // 2] = rng.randbytes(70000)                     # bytes put in (a bigger BSP)
    del target[2 * size // 3: 2 * size // 3 + 50000]                        # bytes taken out
    target += rng.randbytes(9000)
    small = rng.randbytes(1500)
    return {"level.h3level": (bytes(base), bytes(target)), "manifest.txt": (small, small[:700] + b"x" + small[701:]),
            "level.h3bind": (bytes(200000), bytes(100000) + b"\1" + bytes(99999))}


def folder(path, files, which):
    path.mkdir(parents=True)
    for name, versions in files.items():
        (path / name).write_bytes(versions[which])
    return path


def test_same_chunks_both_builds(tmp_path):
    built = harnesses(tmp_path)
    files = level_files(1)
    a = folder(tmp_path / "a", files, 0)
    out = run(built[64], "index", a).stdout
    assert "3 files" in out
    if built[32]:
        b = folder(tmp_path / "b", files, 0)
        run(built[32], "index", b)
        assert (a / "delta.idx").read_bytes() == (b / "delta.idx").read_bytes()


def test_send_and_settle(tmp_path):
    built = harnesses(tmp_path)
    files = level_files(2)
    card = folder(tmp_path / "card", files, 0)
    new = folder(tmp_path / "new", files, 1)
    run(built[64], "index", card)
    run(built[64], "index", new)
    out = run(built[64], "send", card, new, card).stdout
    sent = int(out.split("sent ")[1].split()[0])
    assert sent < 400000, out                   # (of 3 MB: the changed chunks, deflated)
    settler = built[32] or built[64]
    assert run(settler, "settle", card).returncode == 0
    for name, versions in files.items():
        assert (card / name).read_bytes() == versions[1], name
    assert (card / "delta.idx").read_bytes() == (new / "delta.idx").read_bytes()
    assert not [p.name for p in card.iterdir() if p.suffix in (".dpatch", ".dnew") or p.name.endswith(".next")]


def test_refusals_leave_the_card(tmp_path):
    built = harnesses(tmp_path)
    files = level_files(3)
    new = folder(tmp_path / "new", files, 1)
    run(built[64], "index", new)
    # (a damaged patch: that file left as it was, the others put in place, the index saying so)
    card = folder(tmp_path / "card", files, 0)
    run(built[64], "index", card)
    run(built[64], "send", card, new, card)
    patch = card / "level.h3level.dpatch"
    data = bytearray(patch.read_bytes())
    data[len(data) // 2] ^= 0x40
    patch.write_bytes(data)
    assert run(built[64], "settle", card, check=False).returncode == 1
    assert (card / "level.h3level").read_bytes() == files["level.h3level"][0]
    assert (card / "manifest.txt").read_bytes() == files["manifest.txt"][1]
    assert not (card / "level.h3level.dnew").exists() and not patch.exists()
    again = run(built[64], "send", card, new, card).stdout   # (the next send: against what the card has)
    assert "level.h3level" in again and "manifest.txt                 same" in again
    assert run(built[64], "settle", card).returncode == 0
    assert (card / "level.h3level").read_bytes() == files["level.h3level"][1]
    # (a send cut short - its index not there yet: nothing put in place)
    card2 = folder(tmp_path / "card2", files, 0)
    run(built[64], "index", card2)
    run(built[64], "send", card2, new, card2)
    (card2 / "delta.idx.next").rename(card2 / "held")
    assert run(built[64], "settle", card2).returncode == 0
    assert (card2 / "level.h3level").read_bytes() == files["level.h3level"][0]
    # (a patch for another base: refused, the file kept)
    card3 = folder(tmp_path / "card3", files, 0)
    run(built[64], "index", card3)
    run(built[64], "send", card3, new, card3)
    (card3 / "level.h3level").write_bytes(files["level.h3level"][0][:-10])
    assert run(built[64], "settle", card3, check=False).returncode == 1
    assert (card3 / "level.h3level").read_bytes() == files["level.h3level"][0][:-10]


def test_in_place_and_cut_off(tmp_path):
    built = harnesses(tmp_path)
    rng = random.Random(4)
    base = bytearray(rng.randbytes(2 << 20))
    target = bytearray(base)
    target[700000:700024] = rng.randbytes(24)                   # (bytes changed where they lie: a fog's)
    target[1500000:1500010] = rng.randbytes(10)
    files = {"level.h3level": (bytes(base), bytes(target)), "manifest.txt": (b"a" * 900, b"b" * 900)}
    new = folder(tmp_path / "new", files, 1)
    run(built[64], "index", new)
    card = folder(tmp_path / "card", files, 0)
    run(built[64], "index", card)
    run(built[64], "send", card, new, card)
    out = run(built[64], "settle", card)
    assert "2 of them patched where they lie" in out.stderr, out.stderr
    assert (card / "level.h3level").read_bytes() == files["level.h3level"][1]
    # (cut off after the chunks are written: the next settle puts the file back from its journal and patches it again)
    card2 = folder(tmp_path / "card2", files, 0)
    run(built[64], "index", card2)
    run(built[64], "send", card2, new, card2)
    cut = subprocess.run([str(built[64]), "settle", str(card2)], capture_output=True, text=True, env={"MADE_DELTA_TEST_CUT": "1"})
    assert cut.returncode == 3
    assert (card2 / "level.h3level.dundo").exists() and (card2 / "level.h3level.dpatch").exists()
    assert (card2 / "level.h3level").read_bytes() != files["level.h3level"][0]
    assert run(built[64], "settle", card2).returncode == 0
    assert (card2 / "level.h3level").read_bytes() == files["level.h3level"][1]
    assert not (card2 / "level.h3level.dundo").exists()


if __name__ == "__main__":
    # (a fresh folder of the caller's for the harnesses and files; nothing is removed)
    work = Path(sys.argv[1])
    for test in (test_same_chunks_both_builds, test_send_and_settle, test_refusals_leave_the_card, test_in_place_and_cut_off):
        place = work / test.__name__
        place.mkdir(parents=True)
        test(place)
        print(test.__name__, "passed")
