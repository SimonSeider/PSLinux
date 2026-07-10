/* print arguments (`echo hi > file` works: the shell captures
 * console output for any command) */
#include "cmd.h"

int main(int argc, const char **argv)
{
	int i;

	if (!cmd_init())
		return 1;
	for (i = 1; i < argc; i++)
		K->kprintf("%s%s", argv[i], i < argc - 1 ? " " : "");
	K->puts("\n");
	return 0;
}
