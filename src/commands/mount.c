/* show mounts, or mount the CD (any argument) */
#include "cmd.h"

int main(int argc, const char **argv)
{
	static char buf[512];
	int n;

	(void)argv;
	if (!cmd_init())
		return 1;
	if (argc > 1)
		return K->cd_mount() < 0 ? 1 : 0;
	n = K->read_file("/proc/mounts", buf, sizeof(buf) - 1);
	if (n < 0)
		return 1;
	buf[n] = 0;
	page_reset();
	page_write(buf);
	return 0;
}
