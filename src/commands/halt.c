/* stop the system; never returns to the shell */
#include "cmd.h"

int main(int argc, const char **argv)
{
	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	K->printk("System halted.\n");
	K->cursor(0);
	for (;;)
		K->frame();
}
