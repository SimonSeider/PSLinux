/* remove files (not directories: see rmdir) */
#include "cmd.h"

int main(int argc, const char **argv)
{
	int i, ret = 0;

	if (!cmd_init())
		return 1;
	if (argc < 2) {
		K->puts("usage: rm FILE...\n");
		return 1;
	}
	for (i = 1; i < argc; i++) {
		int type = 0;

		if (K->stat(argv[i], 0, &type) < 0 || type == KAPI_T_DIR ||
		    K->unlink(argv[i]) < 0) {
			K->kprintf("rm: cannot remove '%s'\n", argv[i]);
			ret = 1;
		}
	}
	return ret;
}
