/* remove an empty directory */
#include "cmd.h"

int main(int argc, const char **argv)
{
	if (!cmd_init())
		return 1;
	if (argc < 2 || K->rmdir(argv[1]) < 0) {
		K->puts("rmdir: failed (not found or not empty?)\n");
		return 1;
	}
	return 0;
}
