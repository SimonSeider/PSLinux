/* list processes from the kernel task table */
#include "cmd.h"

int main(int argc, const char **argv)
{
	struct kapi_taskinfo t;
	int i;

	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	K->puts("  PID TTY      STAT CMD\n");
	for (i = 0; K->taskn(i, &t) == 0; i++)
		K->kprintf("%5d tty0     %c    %s%s%s\n", t.pid, t.state,
			   t.kernel ? "[" : "", t.name, t.kernel ? "]" : "");
	return 0;
}
