/* print the date (no RTC on a PS1: the epoch is power-on) */
#include "cmd.h"

int main(int argc, const char **argv)
{
	char when[40];
	long secs;

	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	secs = K->syscall(KAPI_NR_TIME, 0, 0, 0);
	K->ctime((uint32_t)secs, when, sizeof(when));
	K->kprintf("%s\n", when);
	return 0;
}
