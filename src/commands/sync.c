/* flush caches (ramfs: instantly) */
#include "cmd.h"

int main(int argc, const char **argv)
{
	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	K->syscall(KAPI_NR_SYNC, 0, 0, 0);
	return 0;
}
