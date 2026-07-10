/* print files through the pager (`cat F > OUT` copies: the
 * shell captures the output) */
#include "cmd.h"

static char buf[8192];

int main(int argc, const char **argv)
{
	int i, ret = 0;

	if (!cmd_init())
		return 1;
	if (argc < 2) {
		K->puts("usage: cat FILE...\n");
		return 1;
	}
	page_reset();
	for (i = 1; i < argc; i++) {
		int type = 0, n;

		if (K->stat(argv[i], 0, &type) < 0 || type == KAPI_T_DIR) {
			K->kprintf("cat: %s: No such file\n", argv[i]);
			ret = 1;
			continue;
		}
		n = K->read_file(argv[i], buf, sizeof(buf) - 1);
		if (n < 0) {
			K->kprintf("cat: %s: read error\n", argv[i]);
			ret = 1;
			continue;
		}
		buf[n] = 0;
		page_write(buf);
		if (n && buf[n - 1] != '\n')
			page_putc('\n');
	}
	return ret;
}
