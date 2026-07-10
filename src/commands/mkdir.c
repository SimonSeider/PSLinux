/* create a directory */
#include "cmd.h"

int main(int argc, const char **argv)
{
	if (!cmd_init())
		return 1;
	if (argc < 2 || K->mkdir(argv[1]) < 0) {
		K->puts("mkdir: cannot create directory\n");
		return 1;
	}
	return 0;
}
