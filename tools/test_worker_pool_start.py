"""The worker threads of port/linux/game/halo2/mt_pool.c are started by the
first call of halo_mt_workers, and more than one thread may make that call.
Before, a call that came while the workers were being started got the count
so far (none, or some), and two first calls at once could each start a set.

Now the start is under a lock: every caller gets the whole count, and the
workers are made once.

mt_pool.c is compiled as it is, with a pthread_create that is slow and
counted, and asked from several threads at once."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
POOL = ROOT / "port/linux/game/halo2/mt_pool.c"

HARNESS = r"""
#include <pthread.h>
/* (mt_pool.c takes uintptr_t from the build's forced header, h2_port.h) */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
static int made;
static int slow_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*main)(void *), void *argument)
{
	__atomic_add_fetch(&made, 1, __ATOMIC_ACQ_REL);
	usleep(100 * 1000);
	return pthread_create(thread, attributes, main, argument);
}
#define pthread_create slow_create
#include "@POOL@"
#undef pthread_create
void platform_log(const char *format, ...) { (void)format; }
/* (the Vita's own, weak in mt_pool.c) */
unsigned long long vita_host_time_us(void) { return 0; }
void vita_host_pin_current_thread(int core) { (void)core; }
/* (the tick thread's) */
void halo_tick_wake_game_for_futures(void) {}
static int answers[8];
static void *asker(void *argument)
{
	long index = (long)argument;

	/* (the first at once, the others while the workers are being made) */
	usleep((useconds_t)(index * 20 * 1000));
	answers[index] = halo_mt_workers();
	return NULL;
}
int main(void)
{
	pthread_t threads[8];
	long index;

	for (index = 0; index < 8; index++)
		pthread_create(&threads[index], NULL, asker, (void *)index);
	for (index = 0; index < 8; index++)
		pthread_join(threads[index], NULL);
	for (index = 0; index < 8; index++)
	{
		if (answers[index] != 2)
		{
			printf("caller %ld was told %d workers\n", index, answers[index]);
			return 1;
		}
	}
	if (made != 2 || halo_mt_workers() != 2)
	{
		printf("%d workers made\n", made);
		return 1;
	}
	printf("ok\n");
	return 0;
}
"""


def test_every_caller_gets_the_whole_count_and_the_workers_are_made_once(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "pool.c"
    source.write_text(HARNESS.replace("@POOL@", str(POOL)))
    binary = tmp_path / "pool"
    subprocess.run([cc, "-std=gnu99", "-w", "-I", str(POOL.parent), "-o", str(binary), str(source), "-lpthread"], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=60,
                            env={"PATH": "/usr/bin:/bin"})
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout
