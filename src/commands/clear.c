/*clear the screen */
#include "cmd.h"

int main(int argc, const char **argv)
{
	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	K->clear();
	return 0;
}
