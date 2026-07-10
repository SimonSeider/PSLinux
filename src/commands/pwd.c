/* print the (kernel-owned, shared with the shell) working dir */
#include "cmd.h"

int main(int argc, const char **argv)
{
	char path[128];

	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	if (K->getcwd(path, sizeof(path)) < 0)
		return 1;
	K->kprintf("%s\n", path);
	return 0;
}
