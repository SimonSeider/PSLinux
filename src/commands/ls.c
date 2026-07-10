/* list a directory (-l for long form) */
#include <stdio.h>
#include <string.h>
#include "cmd.h"

/* mode bits derived from what each inode can actually do */
static const char *perm_str(int t)
{
	switch (t) {
	case KAPI_T_DIR:  return "drwxr-xr-x";
	case KAPI_T_DEV:  return "crw-rw-rw-";
	case KAPI_T_PROC: return "-r--r--r--";
	case KAPI_T_BIN:
	case KAPI_T_CD:   return "-rwxr-xr-x";
	default:          return "-rw-r--r--";
	}
}

static uint8_t ls_color(int t)
{
	switch (t) {
	case KAPI_T_DIR:  return KAPI_ATTR(KAPI_C_LBLUE, KAPI_C_BLACK);
	case KAPI_T_BIN:
	case KAPI_T_CD:   return KAPI_ATTR(KAPI_C_LGREEN, KAPI_C_BLACK);
	case KAPI_T_DEV:  return KAPI_ATTR(KAPI_C_YELLOW, KAPI_C_BLACK);
	case KAPI_T_PROC: return KAPI_ATTR(KAPI_C_LCYAN, KAPI_C_BLACK);
	default:          return KAPI_ATTR_NORM;
	}
}

int main(int argc, const char **argv)
{
	const char *dir = ".";
	char name[32];
	int lflag = 0, i, col = 0, cols, rows, type, size;

	if (!cmd_init())
		return 1;
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-l"))
			lflag = 1;
		else
			dir = argv[i];
	}
	if (K->stat(dir, 0, &type) < 0 || type != KAPI_T_DIR) {
		K->puts("ls: cannot access: No such directory\n");
		return 1;
	}
	K->text_size(&cols, &rows);
	page_reset();
	for (i = 0; K->readdir(dir, i, name, sizeof(name),
			       &type, &size) == 0; i++) {
		if (lflag) {
			char line[64];

			snprintf(line, sizeof(line),
				 "%s 1 root root %7d %s\n", perm_str(type),
				 type == KAPI_T_DIR ? 0 : size, name);
			page_write(line);
		} else {
			int w = strlen(name) + 1;

			if (col + w > cols) {
				K->puts("\n");
				col = 0;
			}
			K->setattr(ls_color(type));
			K->puts(name);
			K->setattr(KAPI_ATTR_NORM);
			K->puts(" ");
			col += w;
		}
	}
	if (!lflag && col)
		K->puts("\n");
	return 0;
}
