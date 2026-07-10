/*
 * vkbd.c the virtual keyboard the ps1 has no keyboard so you get to
 * pick keys off an onscreen grid with the dpad living the dream
 *
 *   dpad      move selection        x        press selected key
 *   square    space                 circle   backspace
 *   triangle  sticky shift          start    enter
 *   select    escape                l1 r1    cursor left right
 *   l2 r2     cursor up down
 */
#include <string.h>
#include <psxapi.h>
#include <psxpad.h>
#include "pslinux.h"

#define KBD_ROW0 (CON_TEXT_ROWS)       /* the hint bar row */
#define NROWS 5

static const char *keys_norm[4] = {
	"1234567890-=",
	"qwertyuiop[]",
	"asdfghjkl;'`",
	"zxcvbnm,./\\",
};
static const char *keys_shift[4] = {
	"!@#$%^&*()_+",
	"QWERTYUIOP{}",
	"ASDFGHJKL:\"~",
	"ZXCVBNM<>?|",
};

/* bottom row is the special keys */
static const struct {
	const char *label;
	int col, width, key;
} spec[5] = {
	{ "esc",   2,  5,  KEY_ESC   },
	{ "tab",   10, 5,  KEY_TAB   },
	{ "space", 18, 19, ' '       },
	{ "enter", 40, 7,  KEY_ENTER },
	{ "bksp",  50, 6,  KEY_BS    },
};

static int sel_row, sel_col;
static int shift;

static uint8_t pad_buff[2][34];
static uint16_t btn;                    /* current state 1 means pressed */
static uint8_t hold[16];                /* per bit hold counters */

#define REPEAT_DELAY 15
#define REPEAT_RATE  3

void kbd_init(void)
{
	InitPAD(pad_buff[0], 34, pad_buff[1], 34);
	StartPAD();
	ChangeClearPAD(0);
	sel_row = 1;
	sel_col = 0;
	shift = 0;
}

uint16_t kbd_buttons(void)
{
	const PADTYPE *pad = (const PADTYPE *)pad_buff[0];

	if (pad->stat != 0)
		return 0;
	return (uint16_t)~pad->btn;
}

/* padtypeid of the pad on port 0 or -1 if nobody plugged one in */
int kbd_pad_type(void)
{
	const PADTYPE *pad = (const PADTYPE *)pad_buff[0];

	if (pad->stat != 0)
		return -1;
	return pad->type;
}

/* fires on the initial press then autorepeats while held */
static int pressed(int bit)
{
	if (!(btn & (1 << bit)))
		return 0;
	if (hold[bit] == 1)
		return 1;
	if (hold[bit] >= REPEAT_DELAY &&
	    (hold[bit] - REPEAT_DELAY) % REPEAT_RATE == 0)
		return 1;
	return 0;
}

/* edge only no repeat */
static int edge(int bit)
{
	return (btn & (1 << bit)) && hold[bit] == 1;
}

static int bitof(uint16_t mask)
{
	int i;

	for (i = 0; i < 16; i++)
		if (mask & (1 << i))
			return i;
	return 0;
}

static int row_len(int row)
{
	if (row < 4)
		return strlen(keys_norm[row]);
	return 5;
}

int kbd_poll(void)
{
	int i;

	btn = kbd_buttons();
	for (i = 0; i < 16; i++) {
		if (btn & (1 << i)) {
			if (hold[i] < 255)
				hold[i]++;
		} else {
			hold[i] = 0;
		}
	}

	/* moving the selection around */
	if (pressed(bitof(PAD_UP))) {
		int old = sel_row;

		sel_row = (sel_row + NROWS - 1) % NROWS;
		if (old == 4)
			sel_col = sel_col * 12 / 5;
		else if (sel_row == 4)
			sel_col = sel_col * 5 / 12;
	}
	if (pressed(bitof(PAD_DOWN))) {
		int old = sel_row;

		sel_row = (sel_row + 1) % NROWS;
		if (old == 4)
			sel_col = sel_col * 12 / 5;
		else if (sel_row == 4)
			sel_col = sel_col * 5 / 12;
	}
	if (pressed(bitof(PAD_LEFT)))
		sel_col = (sel_col + row_len(sel_row) - 1) % row_len(sel_row);
	if (pressed(bitof(PAD_RIGHT)))
		sel_col = (sel_col + 1) % row_len(sel_row);
	if (sel_col >= row_len(sel_row))
		sel_col = row_len(sel_row) - 1;

	/* the shortcut buttons */
	if (edge(bitof(PAD_TRIANGLE))) {
		shift ^= 1;
		return KEY_NONE;
	}
	if (pressed(bitof(PAD_CIRCLE)))
		return KEY_BS;
	if (pressed(bitof(PAD_SQUARE)))
		return ' ';
	if (edge(bitof(PAD_START)))
		return KEY_ENTER;
	if (edge(bitof(PAD_SELECT)))
		return KEY_ESC;
	if (pressed(bitof(PAD_L1)))
		return KEY_LEFT;
	if (pressed(bitof(PAD_R1)))
		return KEY_RIGHT;
	if (pressed(bitof(PAD_L2)))
		return KEY_UP;
	if (pressed(bitof(PAD_R2)))
		return KEY_DOWN;

	/* and finally the selected key itself */
	if (pressed(bitof(PAD_CROSS))) {
		if (sel_row < 4) {
			int c = (shift ? keys_shift : keys_norm)
				[sel_row][sel_col];

			shift = 0;
			return c;
		}
		return spec[sel_col].key;
	}
	return KEY_NONE;
}

int kbd_getch(void)
{
	int k;

	/* blocked on input so the current task really is sleeping */
	task_state(current_pid, 'S');
	while ((k = kbd_poll()) == KEY_NONE)
		gfx_frame();
	task_state(current_pid, 'R');
	return k;
}

int kbd_readline(char *buf, int max, int echo)
{
	int len = 0;

	for (;;) {
		int k = kbd_getch();

		if (k == KEY_ENTER) {
			buf[len] = 0;
			if (echo)
				con_putc('\n');
			gfx_frame();
			return len;
		}
		if (k == KEY_BS) {
			if (len > 0) {
				len--;
				if (echo)
					con_putc('\b');
			}
			continue;
		}
		if (k >= 32 && k < 127 && len < max - 1) {
			buf[len++] = (char)k;
			if (echo == 2)
				con_putc('*');
			else if (echo)
				con_putc(k);
		}
	}
}

/* drawing */

static void draw_text(int row, int col, const char *s, uint8_t at)
{
	while (*s)
		con_cell(row, col++, (uint8_t)*s++, at);
}

void kbd_draw(void)
{
	const uint8_t at_bar  = ATTR(C_WHITE, C_BLUE);
	const uint8_t at_key  = ATTR(C_LGRAY, C_BLACK);
	const uint8_t at_sel  = ATTR(C_BLACK, C_LGREEN);
	const uint8_t at_spec = ATTR(C_LCYAN, C_BLACK);
	int r, c;

	/* paint the hint bar */
	for (c = 0; c < CON_COLS; c++)
		con_cell(KBD_ROW0, c, ' ', at_bar);
	draw_text(KBD_ROW0, 2, "x:press  o:bksp  \xfe:space  \x1e:shift  "
		  "start:enter  select:esc  L1/R1 L2/R2:cursor", at_bar);
	if (shift)
		draw_text(KBD_ROW0, 76, "[SH]", ATTR(C_YELLOW, C_BLUE));

	/* wipe the key area */
	for (r = KBD_ROW0 + 1; r < CON_ROWS; r++)
		for (c = 0; c < CON_COLS; c++)
			con_cell(r, c, ' ', at_key);

	/* the character rows */
	for (r = 0; r < 4; r++) {
		const char *set = shift ? keys_shift[r] : keys_norm[r];
		int n = strlen(set);

		for (c = 0; c < n; c++) {
			uint8_t at = (sel_row == r && sel_col == c)
				? at_sel : at_key;
			int base = 2 + c * 6, i;

			for (i = 0; i < 5; i++)
				con_cell(KBD_ROW0 + 1 + r, base + i,
					 i == 2 ? set[c] : ' ', at);
		}
	}

	/* the special key row */
	for (c = 0; c < 5; c++) {
		uint8_t at = (sel_row == 4 && sel_col == c) ? at_sel : at_spec;
		int i;

		for (i = 0; i < spec[c].width; i++) {
			int ch = (i >= 1 && i - 1 < (int)strlen(spec[c].label))
				? spec[c].label[i - 1] : ' ';

			con_cell(KBD_ROW0 + 5, spec[c].col + i, ch, at);
		}
	}
}
