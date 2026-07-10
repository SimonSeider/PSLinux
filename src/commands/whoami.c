/* there is only root */
#include "cmd.h"

int main(int argc, const char **argv)
{
	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	K->puts("root\n");
	/*This doesnt really work since i havnt impl a propper user with pass*/
	/*Maybe ill do this when i have mroe time or bordem :P*/
	return 0;
}
