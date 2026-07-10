/* load a profile-format file ('#' comments, KEY=VALUE lines)
 * into the kernel environment; defaults to /etc/profile */
#include <string.h>
#include "cmd.h"

static char buf[2048];

int main(int argc, const char **argv)
{
	const char *file = argc > 1 ? argv[1] : "/etc/profile";
	int n, i = 0;

	if (!cmd_init())
		return 1;
	n = K->read_file(file, buf, sizeof(buf) - 1);
	if (n < 0) {
		K->kprintf("source: %s: No such file\n", file);
		return 1;
	}
	buf[n] = 0;

	while (i < n) {
		char *line = buf + i, *eq;

		while (i < n && buf[i] != '\n')
			i++;
		buf[i++] = 0;
		while (*line == ' ' || *line == '\t')
			line++;
		if (!*line || *line == '#')
			continue;
		eq = strchr(line, '=');
		if (eq && eq != line) {
			*eq = 0;
			K->setenv(line, eq + 1);
		}
	}
	return 0;
}
