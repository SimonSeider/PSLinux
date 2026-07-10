/* show the environment, or set NAME=VALUE in it. The
 * environment is kernel state shared with the shell, so changes made
 * here are visible to it (that is what makes an external export work). */
#include <string.h>
#include "cmd.h"

int main(int argc, const char **argv)
{
	if (!cmd_init())
		return 1;
	if (argc > 1) {
		char name[16];
		const char *eq = strchr(argv[1], '=');
		int len;

		if (!eq || eq == argv[1]) {
			K->puts("usage: export NAME=VALUE\n");
			return 1;
		}
		len = eq - argv[1];
		if (len >= (int)sizeof(name)) {
			K->puts("export: name too long\n");
			return 1;
		}
		memcpy(name, argv[1], len);
		name[len] = 0;
		if (K->setenv(name, eq + 1) < 0) {
			K->puts("export: failed (table full?)\n");
			return 1;
		}
		return 0;
	}
	{
		char name[16], val[128];
		int i;

		for (i = 0; K->envn(i, name, sizeof(name),
				    val, sizeof(val)) == 0; i++)
			K->kprintf("%s=%s\n", name, val);
	}
	return 0;
}
