"""A crash report is written by a signal handler that runs on an alternate
signal stack (port/linux/src/posix_crash.c), so it still has room after a
stack overflow. A signal stack belongs to the thread that set it, and only
the first thread had one: a worker thread that ran out of stack had nowhere
to run the handler, and the game ended with no report.

Each of the game's threads now sets one of its own as it starts
(crash_thread_stack, through thread_stop.h's hook), freed when the thread
ends.

crash_thread_stack and crash_thread_stack_free are taken from the source.
A thread here runs out of stack with and without one: with it the handler
runs on that thread's own signal stack; without it the thread has none, and
the system either ends the program or runs the handler on whatever lies
below the thread's stack."""
import re
import shutil
import signal
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CRASH = (ROOT / "port/linux/src/posix_crash.c").read_text(encoding="utf-8")
STOP = (ROOT / "port/linux/src/thread_stop.c").read_text(encoding="utf-8")
KERNEL = (ROOT / "port/linux/src/xbox_kernel.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
enum { ALTERNATE_STACK_SIZE = 64 * 1024 };
static pthread_key_t thread_stack_key;
static int thread_stack_key_made;
@FUNCTIONS@
/* the signal stack of the thread that runs out of stack, as the system has it */
static char *stack_low, *stack_high;
static void handler(int number)
{
	static const char own[] = "handled on the thread's signal stack\n";
	static const char other[] = "handled elsewhere\n";
	char here;

	(void)number;
	if (stack_low && &here >= stack_low && &here < stack_high)
		(void)!write(1, own, sizeof(own) - 1);
	else
		(void)!write(1, other, sizeof(other) - 1);
	_exit(0);
}
static int with_stack;
/* (never returns: each call keeps a page of its own) */
static int deeper(int depth)
{
	volatile char page[4096];

	memset((char *)page, depth, sizeof(page));
	return deeper(depth + 1) + page[depth & 4095];
}
static void *thread(void *unused)
{
	(void)unused;
	stack_t current;

	if (with_stack)
		crash_thread_stack();
	memset(&current, 0, sizeof(current));
	sigaltstack(NULL, &current);
	if (!(current.ss_flags & SS_DISABLE))
	{
		stack_low = current.ss_sp;
		stack_high = stack_low + current.ss_size;
	}
	deeper(0);
	return NULL;
}
/* a thread that sets its stack and ends: the stack is freed with it */
static void *short_thread(void *unused)
{
	(void)unused;
	crash_thread_stack();
	crash_thread_stack();
	return pthread_getspecific(thread_stack_key);
}
int main(int argc, char **argv)
{
	struct sigaction action;
	pthread_t id;
	void *had = NULL;
	int index;

	with_stack = argc > 1 && !strcmp(argv[1], "with");
	memset(&action, 0, sizeof(action));
	action.sa_handler = handler;
	action.sa_flags = SA_ONSTACK;
	sigaction(SIGSEGV, &action, NULL);
	sigaction(SIGBUS, &action, NULL);
	/* (before the key is made, as before the handler is installed: nothing) */
	crash_thread_stack();
	if (pthread_key_create(&thread_stack_key, crash_thread_stack_free))
		return 2;
	thread_stack_key_made = 1;
	for (index = 0; index < 200; index++)
	{
		pthread_create(&id, NULL, short_thread, NULL);
		pthread_join(id, &had);
		if (!had)
			return 3;
	}
	pthread_create(&id, NULL, thread, NULL);
	pthread_join(id, NULL);
	return 4;
}
"""


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    if sys.platform not in ("linux", "darwin"):
        pytest.skip("Linux and macOS only: the handler this is for is theirs")
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("crash_thread_stack")
    source = directory / "stack.c"
    source.write_text(HARNESS.replace("@FUNCTIONS@", function(CRASH, "crash_thread_stack_free") +
                                      function(CRASH, "crash_thread_stack")))
    out = directory / "stack"
    subprocess.run([compiler, "-std=gnu99", "-O0", "-w", "-o", str(out), str(source), "-lpthread"],
                   check=True, capture_output=True, text=True)
    return out


def test_a_thread_with_its_own_stack_runs_the_handler(binary):
    result = subprocess.run([str(binary), "with"], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0 and result.stdout == "handled on the thread's signal stack\n", \
        (result.returncode, result.stdout)


def test_without_one_the_handler_has_no_stack_of_its_own(binary):
    result = subprocess.run([str(binary), "without"], capture_output=True, text=True, timeout=60)
    ended = result.returncode in (-signal.SIGSEGV, -signal.SIGBUS) and result.stdout == ""
    elsewhere = result.returncode == 0 and result.stdout == "handled elsewhere\n"
    assert ended or elsewhere, (result.returncode, result.stdout)


def test_every_thread_of_the_game_sets_one():
    install = function(CRASH, "posix_crash_install")
    assert "pthread_key_create(&thread_stack_key, crash_thread_stack_free)" in install
    assert "thread_stop_set_started(crash_thread_stack);" in install
    # (thread_stop_create's threads, and the game's own)
    main = function(STOP, "thread_stop_main")
    assert main.index("thread_stop_started();") < main.index("start.main(start.argument);")
    game = function(KERNEL, "thread_main")
    assert game.index("thread_stop_started();") < game.index("thread->start(thread->parameter)")
