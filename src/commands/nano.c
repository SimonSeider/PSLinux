/*
 * nano - a nano-flavored full screen text editor (also installed as
 * vi).
 *
 * Type with the virtual keyboard; move the text cursor with the
 * shoulder buttons (L1/R1 = left/right, L2/R2 = up/down). ESC (SELECT
 * button or the esc key) opens the save/quit menu.
 */
#include <stdio.h>
#include <string.h>
#include "cmd.h"

#define TEXT_MAX 8192
#define VIEW_TOP 1
#define MAX_COLS 80

static char text[TEXT_MAX];
static int  len, cur, top_line, modified;
static char fname[64];
static int  cols, rows;                 /* console text geometry */
#define VIEW_ROWS (rows - VIEW_TOP)

/* ------------------------- text geometry ------------------------- */

static int line_start(int pos)
{
	while (pos > 0 && text[pos - 1] != '\n')
		pos--;
	return pos;
}

static int line_end(int pos)
{
	while (pos < len && text[pos] != '\n')
		pos++;
	return pos;
}

static int cur_line(void)
{
	int i, line = 0;

	for (i = 0; i < cur; i++)
		if (text[i] == '\n')
			line++;
	return line;
}

/* ---------------------------- painting --------------------------- */

static void paint(void)
{
	int line = 0, pos = 0, row, col;
	int cl = cur_line();
	uint8_t bar = KAPI_ATTR(KAPI_C_BLACK, KAPI_C_LGRAY);

	if (cl < top_line)
		top_line = cl;
	if (cl >= top_line + VIEW_ROWS)
		top_line = cl - VIEW_ROWS + 1;

	/* title bar */
	for (col = 0; col < cols; col++)
		K->cell(0, col, ' ', bar);
	{
		char title[MAX_COLS + 1];

		snprintf(title, sizeof(title), " PSLinux nano  %s%s",
			 fname[0] ? fname : "(new file)",
			 modified ? " [Mod]" : "");
		for (col = 0; title[col] && col < cols; col++)
			K->cell(0, col, title[col], bar);
	}

	/* skip to first visible line */
	while (line < top_line && pos < len) {
		if (text[pos] == '\n')
			line++;
		pos++;
	}

	for (row = 0; row < VIEW_ROWS; row++) {
		col = 0;
		while (pos < len && text[pos] != '\n') {
			if (col < cols)
				K->cell(VIEW_TOP + row, col,
					(uint8_t)text[pos], KAPI_ATTR_NORM);
			if (pos == cur)
				K->setxy(VIEW_TOP + row, col);
			col++;
			pos++;
		}
		if (pos == cur)
			K->setxy(VIEW_TOP + row, col < cols ? col : cols - 1);
		for (; col < cols; col++)
			K->cell(VIEW_TOP + row, col, ' ', KAPI_ATTR_NORM);
		if (pos >= len)
			pos = len + 1;          /* past-end sentinel */
		else
			pos++;                  /* skip newline */
		if (pos > len) {
			for (row++; row < VIEW_ROWS; row++) {
				K->cell(VIEW_TOP + row, 0, '~',
					KAPI_ATTR(KAPI_C_DGRAY, KAPI_C_BLACK));
				for (col = 1; col < cols; col++)
					K->cell(VIEW_TOP + row, col, ' ',
						KAPI_ATTR_NORM);
			}
			break;
		}
	}
}

static void statusline(const char *msg)
{
	int col;
	uint8_t bar = KAPI_ATTR(KAPI_C_WHITE, KAPI_C_RED);

	for (col = 0; col < cols; col++)
		K->cell(rows - 1, col,
			col < (int)strlen(msg) ? msg[col] : ' ', bar);
	K->frame();
}

/* ----------------------------- editing --------------------------- */

static void insert(int c)
{
	if (len >= TEXT_MAX - 1)
		return;
	memmove(text + cur + 1, text + cur, len - cur);
	text[cur++] = (char)c;
	len++;
	modified = 1;
}

static void del_back(void)
{
	if (cur == 0)
		return;
	memmove(text + cur - 1, text + cur, len - cur);
	cur--;
	len--;
	modified = 1;
}

static void move_vert(int dir)
{
	int ls = line_start(cur);
	int col = cur - ls;

	if (dir < 0) {
		if (ls == 0)
			return;
		ls = line_start(ls - 1);
	} else {
		int le = line_end(cur);

		if (le >= len)
			return;
		ls = le + 1;
	}
	{
		int le = line_end(ls);

		cur = ls + col;
		if (cur > le)
			cur = le;
	}
}

static int save(void)
{
	if (K->write_file(fname, text, len) < 0)
		return -1;
	modified = 0;
	return 0;
}

/* remember an absolute name so save works even after the shell's cwd
 * has moved on by the next invocation */
static void set_fname(const char *path)
{
	if (path[0] == '/') {
		strncpy(fname, path, sizeof(fname) - 1);
		fname[sizeof(fname) - 1] = 0;
	} else {
		char dir[48];

		if (K->getcwd(dir, sizeof(dir)) < 0)
			strcpy(dir, "/");
		snprintf(fname, sizeof(fname), "%s%s%s", dir,
			 !strcmp(dir, "/") ? "" : "/", path);
	}
}

/* ------------------------------ main ------------------------------ */

int main(int argc, const char **argv)
{
	int quit = 0;

	if (!cmd_init())
		return 1;
	K->text_size(&cols, &rows);
	if (cols > MAX_COLS)
		cols = MAX_COLS;

	len = cur = top_line = modified = 0;
	fname[0] = 0;

	if (argc > 1) {
		const char *path = argv[1];
		int type = 0;

		if (K->stat(path, 0, &type) == 0) {
			if (type == KAPI_T_DIR) {
				K->kprintf("nano: %s: is a directory\n", path);
				return 1;
			}
			len = K->read_file(path, text, TEXT_MAX - 1);
			if (len < 0)
				len = 0;
		}
		set_fname(path);
	}

	K->cursor(1);
	while (!quit) {
		int k;

		paint();
		K->frame();
		k = K->getch();

		switch (k) {
		case KAPI_KEY_LEFT:
			if (cur > 0)
				cur--;
			break;
		case KAPI_KEY_RIGHT:
			if (cur < len)
				cur++;
			break;
		case KAPI_KEY_UP:
			move_vert(-1);
			break;
		case KAPI_KEY_DOWN:
			move_vert(1);
			break;
		case KAPI_KEY_BS:
			del_back();
			break;
		case KAPI_KEY_ENTER:
			insert('\n');
			break;
		case KAPI_KEY_TAB:
			insert(' ');
			insert(' ');
			break;
		case KAPI_KEY_ESC:
			if (!fname[0] && len > 0) {
				char nb[40];

				statusline("File name? (type, then ret)");
				K->setxy(rows - 1, 30);
				if (K->readline_echo(nb, sizeof(nb), 0) > 0)
					snprintf(fname, sizeof(fname),
						 "/root/%s", nb);
			}
			statusline("s:save+exit  w:save  q:quit  c:cancel");
			switch (K->getch()) {
			case 's':
				if (save() < 0)
					statusline("write failed! any key");
				else
					quit = 1;
				break;
			case 'w':
				if (save() < 0) {
					statusline("write failed! any key");
					K->getch();
				}
				break;
			case 'q':
				quit = 1;
				break;
			}
			break;
		default:
			if (k >= 32 && k < 127)
				insert(k);
		}
	}

	K->clear();
	return 0;
}
