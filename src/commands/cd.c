/* change the working directory. The cwd is kernel state shared
 * with the shell (single address space), which is what lets cd be an
 * ordinary external program here. */
#include "cmd.h"

int main(int argc, const char **argv)
{
	const char *path = argc > 1 ? argv[1] : "/root";

	if (!cmd_init())
		return 1;
	if (K->chdir(path) < 0) {
		K->kprintf("cd: %s: No such directory\n", path);
		return 1;
	}
	return 0;
}
