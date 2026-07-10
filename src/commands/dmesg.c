/* print the kernel ring buffer */
#include "cmd.h"

int main(int argc, const char **argv)
{
	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	page_reset();
	page_write(K->dmesg());
	return 0;
}
