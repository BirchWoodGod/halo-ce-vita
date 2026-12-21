/*
VITA_ALIGNMENT_TEST.C

(configure.py --vita-alignment-check) A read through a misaligned pointer,
made on purpose as the process starts: the check (host/vita_alignment_check.c)
must report it, or a log with no other report says nothing.
*/

long alignment_check_self_test(void);

long alignment_check_self_test(void)
{
	static union { unsigned char bytes[12]; long whole[3]; } data = { { 1, 2, 3, 4, 5, 6, 7, 8 } };
	const long *volatile pointer = (const long *)&data.bytes[1];

	return *pointer;
}
