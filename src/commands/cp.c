/* copy a file */
#include "cmd.h"

static char buf[8192];

int main(int argc, const char **argv)
{
	int n;

	if (!cmd_init())
		return 1;
	if (argc < 3) {
		K->puts("usage: cp SRC DST\n");
		return 1;
	}
	n = K->read_file(argv[1], buf, sizeof(buf));
	if (n < 0) {
		K->kprintf("cp: %s: No such file\n", argv[1]);
		return 1;
	}
	if (K->write_file(argv[2], buf, n) < 0) {
		K->puts("cp: write failed\n");
		return 1;
	}
	return 0;
}
