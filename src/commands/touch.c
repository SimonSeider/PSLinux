/* create an empty file; existing files are left alone
 * (write_file would truncate them) */
#include "cmd.h"

int main(int argc, const char **argv)
{
	if (!cmd_init())
		return 1;
	if (argc < 2) {
		K->puts("usage: touch FILE\n");
		return 1;
	}
	if (K->stat(argv[1], 0, 0) == 0)
		return 0;                       /* already exists */
	if (K->write_file(argv[1], "", 0) < 0) {
		K->puts("touch: cannot create file\n");
		return 1;
	}
	return 0;
}
