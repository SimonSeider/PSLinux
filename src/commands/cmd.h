/*
 * shared boilerplate for the PSLinux shell commands.
 */
#ifndef PSLINUX_CMD_H
#define PSLINUX_CMD_H

#include <kapi.h>

static struct kapi *K;

__attribute__((unused))
static int cmd_init(void)
{
	K = kapi_get();
	return K && K->magic == KAPI_MAGIC && K->version >= 3;
}

/* ------------------------------ pager ----------------------------- */
/* print with a --More-- pause every screenful; the pause is skipped
 * while the shell captures output for `cmd > file` */

static int page_lines;

__attribute__((unused))
static void page_reset(void)
{
	page_lines = 0;
}

__attribute__((unused))
static void page_putc(char c)
{
	char s[2] = { c, 0 };

	K->puts(s);
	if (c != '\n' || K->redirected())
		return;
	{
		int cols, rows;

		K->text_size(&cols, &rows);
		if (++page_lines >= rows - 2) {
			uint8_t old = K->getattr();

			K->setattr(KAPI_ATTR(KAPI_C_BLACK, KAPI_C_LGRAY));
			K->puts("--More--");
			K->setattr(old);
			K->frame();
			K->getch();
			K->puts("\r        \r");
			page_lines = 0;
		}
	}
}

__attribute__((unused))
static void page_write(const char *s)
{
	while (*s)
		page_putc(*s++);
}

#endif
