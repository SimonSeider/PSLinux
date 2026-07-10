/* system information (-a for all) */
#include "cmd.h"

static int streq(const char *a, const char *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}

int main(int argc, const char **argv)
{
	struct kapi_utsname u;

	if (!cmd_init())
		return 1;
	K->syscall(KAPI_NR_UNAME, (long)&u, 0, 0);
	if (argc > 1 && streq(argv[1], "-a"))
		K->kprintf("%s %s %s %s %s GNU/Linux\n", u.sysname,
			   u.nodename, u.release, u.version, u.machine);
	else
		K->kprintf("%s\n", u.sysname);
	return 0;
}
