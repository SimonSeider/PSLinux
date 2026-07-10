/* swap discs, then remount. Safe to run even though eject is
 * itself a program from /bin: commands run from RAM, not the disc. */
#include "cmd.h"

int main(int argc, const char **argv)
{
	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	return K->cd_eject() < 0 ? 1 : 0;
}
