/* print the hostname from /etc/hostname, or uname */
#include "cmd.h"

int main(int argc, const char **argv)
{
	char buf[64];
	int n;

	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	n = K->read_file("/etc/hostname", buf, sizeof(buf) - 1);
	if (n > 0) {
		buf[n] = 0;
		K->puts(buf);
		if (buf[n - 1] != '\n')
			K->puts("\n");
	} else {
		struct kapi_utsname u;

		K->syscall(KAPI_NR_UNAME, (long)&u, 0, 0);
		K->kprintf("%s\n", u.nodename);
	}
	return 0;
}
