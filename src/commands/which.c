/* locate a command in PATH, matching the way the shell does:
 * exact name, case-insensitive, then case-insensitive plus ".exe" */
#include <stdio.h>
#include <string.h>
#include "cmd.h"

static int ieq(const char *a, const char *b)
{
	while (*a && *b) {
		char ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a;
		char cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;

		if (ca != cb)
			return 0;
		a++;
		b++;
	}
	return !*a && !*b;
}

/* three passes so an exact match beats a case-insensitive one */
static int dir_lookup(const char *dir, const char *name, char *out, int max)
{
	char entry[32], withext[40];
	int pass, i, type;

	snprintf(withext, sizeof(withext), "%s.exe", name);
	for (pass = 0; pass < 3; pass++) {
		for (i = 0; K->readdir(dir, i, entry, sizeof(entry),
				       &type, 0) == 0; i++) {
			if (type != KAPI_T_BIN && type != KAPI_T_CD)
				continue;
			if (pass == 0 && strcmp(entry, name))
				continue;
			if (pass == 1 && !ieq(entry, name))
				continue;
			if (pass == 2 && !ieq(entry, withext))
				continue;
			snprintf(out, max, "%s/%s", dir, entry);
			return 0;
		}
	}
	return -1;
}

int main(int argc, const char **argv)
{
	const char *path;
	int i, ret = 0;

	if (!cmd_init())
		return 1;
	if (argc < 2) {
		K->puts("usage: which NAME...\n");
		return 1;
	}
	path = K->getenv("PATH");
	if (!path)
		path = "/bin";
	for (i = 1; i < argc; i++) {
		const char *p = path;
		char found[64];
		int hit = 0;

		while (*p && !hit) {
			char dir[32];
			int len = 0;

			while (p[len] && p[len] != ':')
				len++;
			if (len > 0 && len < (int)sizeof(dir)) {
				memcpy(dir, p, len);
				dir[len] = 0;
				if (dir_lookup(dir, argv[i], found,
					       sizeof(found)) == 0)
					hit = 1;
			}
			p += len;
			while (*p == ':')
				p++;
		}
		if (hit) {
			K->kprintf("%s\n", found);
		} else {
			K->kprintf("which: no %s in PATH\n", argv[i]);
			ret = 1;
		}
	}
	return ret;
}
