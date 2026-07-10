/*
 * gpu setup and the vga style text console renderer
 *
 * the whole screen is an 80x30 grid of 8x8 cells each cell holds a
 * char and a vga attribute byte fg low bg high every frame we rebuild
 * a primitive list background TILE_8s for non black cells then
 * SPRT_8s indexing a 4bpp font atlas which is a real linux console
 * font drdos8x8 no less
 */
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <psxgpu.h>
#include "pslinux.h"
#include "font8x8.h"

#define SCREEN_W 640
#define SCREEN_H 240
#define FONT_VRAM_X 768
#define FONT_VRAM_Y 0
#define CLUT_VRAM_X 768
#define CLUT_VRAM_Y 144
#define OTLEN 3

typedef struct {
	DISPENV  disp;
	DRAWENV  draw;
	uint32_t ot[OTLEN];
	/* worst case 80x30 cells each one a TILE_8 at 12 bytes plus a SPRT_8 at 16 */
	uint8_t  pri[72 * 1024];
} Framebuffer;

static Framebuffer fb[2];
static int db;

/* bytes of vram the console actually occupies two 640x240 15bpp
 * display buffers the 128x128 4bpp font atlas and one 16 color clut */
int gfx_vram_used(void)
{
	return SCREEN_W * SCREEN_H * 2 * 2 + 32 * 128 * 2 + 16 * 2;
}
static uint8_t *nextpri;
uint32_t gfx_frames;

/* text grid */
static uint8_t g_ch[CON_ROWS][CON_COLS];
static uint8_t g_at[CON_ROWS][CON_COLS];
static int crow, ccol;
static uint8_t cattr = ATTR_NORM;
static int cursor_visible = 1;
static int fb_active;            /* somebody took the gpu for fb mode */

/* vga palette tile colors are direct */
static const uint8_t vga[16][3] = {
	{0,0,0}, {0,0,170}, {0,170,0}, {0,170,170},
	{170,0,0}, {170,0,170}, {170,85,0}, {170,170,170},
	{85,85,85}, {85,85,255}, {85,255,85}, {85,255,255},
	{255,85,85}, {255,85,255}, {255,255,85}, {255,255,255},
};
/* but sprt colors modulate a white texel as tex times c over 128 so halve them */
#define MOD(x) ((uint8_t)((x) >> 1))

static void upload_font(void)
{
	/* 256 glyphs packed into a 128x128 4bpp atlas 16x16 glyphs index 1 is white */
	static uint16_t atlas[128 * 32]; /* 32 halfwords per row */
	RECT r;
	int g, y, x;

	for (g = 0; g < 256; g++) {
		int bx = (g & 15) * 2;        /* halfword x of the glyph */
		int by = (g >> 4) * 8;
		for (y = 0; y < 8; y++) {
			uint8_t bits = font8x8[g][y];
			uint16_t w0 = 0, w1 = 0;
			for (x = 0; x < 4; x++)
				if (bits & (0x80 >> x))
					w0 |= 1 << (x * 4);
			for (x = 0; x < 4; x++)
				if (bits & (0x08 >> x))
					w1 |= 1 << (x * 4);
			atlas[(by + y) * 32 + bx]     = w0;
			atlas[(by + y) * 32 + bx + 1] = w1;
		}
	}
	setRECT(&r, FONT_VRAM_X, FONT_VRAM_Y, 32, 128);
	LoadImage(&r, (uint32_t *)atlas);

	{
		static uint16_t clut[16];
		clut[0] = 0x0000;      /* transparent */
		clut[1] = 0x7fff;      /* white gets tinted per prim */
		setRECT(&r, CLUT_VRAM_X, CLUT_VRAM_Y, 16, 1);
		LoadImage(&r, (uint32_t *)clut);
	}
	DrawSync(0);
}

/* retake the gpu without touching console contents used after some
 * program that thought it owned the hardware finally returns */
void gfx_reinit(void)
{
	int i;

	fb_active = 0;          /* in case a program died mid fb mode classy */
	ResetGraph(0);
	for (i = 0; i < 2; i++) {
		SetDefDispEnv(&fb[i].disp, 0, i ? 0 : SCREEN_H, SCREEN_W, SCREEN_H);
		SetDefDrawEnv(&fb[i].draw, 0, i ? SCREEN_H : 0, SCREEN_W, SCREEN_H);
		fb[i].draw.isbg = 1;
		setRGB0(&fb[i].draw, 0, 0, 0);
	}
	db = 0;
	upload_font();
	gfx_frame();
	SetDispMask(1);
}

void gfx_init(void)
{
	con_clear();
	gfx_reinit();
}

static void draw_grid(Framebuffer *f)
{
	uint16_t tpage = getTPage(0, 0, FONT_VRAM_X, FONT_VRAM_Y);
	uint16_t clut  = getClut(CLUT_VRAM_X, CLUT_VRAM_Y);
	int row, col;
	int blink = (gfx_frames >> 4) & 1;

	ClearOTagR(f->ot, OTLEN);
	nextpri = f->pri;

	{
		DR_TPAGE *tp = (DR_TPAGE *)nextpri;
		setDrawTPage(tp, 0, 1, tpage);
		addPrim(&f->ot[1], tp);
		nextpri += sizeof(DR_TPAGE);
	}

	for (row = 0; row < CON_ROWS; row++) {
		for (col = 0; col < CON_COLS; col++) {
			uint8_t ch = g_ch[row][col];
			uint8_t at = g_at[row][col];

			/* blinking block cursor just invert the cell */
			if (cursor_visible && blink && row == crow && col == ccol)
				at = (uint8_t)((at >> 4) | (at << 4));

			if (at >> 4) {
				TILE_8 *t = (TILE_8 *)nextpri;
				setTile8(t);
				setXY0(t, col * 8, row * 8);
				setRGB0(t, vga[at >> 4][0], vga[at >> 4][1],
					vga[at >> 4][2]);
				addPrim(&f->ot[2], t);
				nextpri += sizeof(TILE_8);
			}
			if (ch && ch != ' ' && (at & 15) != (at >> 4)) {
				SPRT_8 *s = (SPRT_8 *)nextpri;
				setSprt8(s);
				setXY0(s, col * 8, row * 8);
				setUV0(s, (ch & 15) * 8, (ch >> 4) * 8);
				s->clut = clut;
				setRGB0(s, MOD(vga[at & 15][0]),
					MOD(vga[at & 15][1]), MOD(vga[at & 15][2]));
				addPrim(&f->ot[0], s);
				nextpri += sizeof(SPRT_8);
			}
		}
	}
}

void gfx_frame(void)
{
	Framebuffer *f = &fb[db];

	if (fb_active) {
		/* a program owns the gpu keep time flowing and dont touch anything */
		VSync(0);
		gfx_frames++;
		return;
	}

	kbd_draw();
	draw_grid(f);
	DrawSync(0);
	VSync(0);
	PutDispEnv(&f->disp);
	PutDrawEnv(&f->draw);
	DrawOTag(&f->ot[OTLEN - 1]);
	db ^= 1;
	gfx_frames++;
}

/*
 * direct framebuffer mode gfx_fb_open hands the whole 1024x512 vram
 * to the caller the text console stops rendering but its contents
 * stay parked in g_ch and g_at and reappear on gfx_fb_close the
 * display shows 640x240 from the display origin and the draw env
 * covers all of vram so the helpers below can draw anywhere even the
 * back page for double buffering via gfx_fb_display
 */

static DISPENV fb_disp;

void gfx_fb_open(void)
{
	static DRAWENV fb_draw;

	if (fb_active)
		return;
	DrawSync(0);
	fb_active = 1;

	SetDefDispEnv(&fb_disp, 0, 0, FB_DISP_W, FB_DISP_H);
	SetDefDrawEnv(&fb_draw, 0, 0, FB_VRAM_W, FB_VRAM_H);
	fb_draw.isbg = 0;
	PutDispEnv(&fb_disp);
	PutDrawEnv(&fb_draw);
	SetDispMask(1);
}

void gfx_fb_close(void)
{
	if (!fb_active)
		return;
	DrawSync(0);
	fb_active = 0;
	upload_font();          /* in case the program scribbled over the atlas */
	gfx_frame();            /* puts console envs back and redraws the grid */
	SetDispMask(1);
}

void gfx_fb_display(int x, int y)
{
	SetDefDispEnv(&fb_disp, x, y, FB_DISP_W, FB_DISP_H);
	PutDispEnv(&fb_disp);
}

void gfx_fb_vsync(void)
{
	DrawSync(0);
	VSync(0);
}

void gfx_fb_fill(int x, int y, int w, int h,
		 uint8_t r, uint8_t g, uint8_t b)
{
	TILE t;

	setTile(&t);
	setXY0(&t, x, y);
	setWH(&t, w, h);
	setRGB0(&t, r, g, b);
	DrawPrim(&t);
}

void gfx_fb_line(int x0, int y0, int x1, int y1,
		 uint8_t r, uint8_t g, uint8_t b)
{
	LINE_F2 l;

	setLineF2(&l);
	setXY2(&l, x0, y0, x1, y1);
	setRGB0(&l, r, g, b);
	DrawPrim(&l);
}

void gfx_fb_pixel(int x, int y, uint16_t color)
{
	/* LoadImage writes the raw 15 bit value mask bit and all unlike
	 * a gpu primitive which goes through color conversion */
	static uint32_t px;
	RECT r;

	px = color;
	setRECT(&r, x, y, 1, 1);
	LoadImage(&r, &px);
	DrawSync(0);
}

void gfx_fb_blit(int x, int y, int w, int h, const uint16_t *pix)
{
	RECT r;

	setRECT(&r, x, y, w, h);
	LoadImage(&r, (uint32_t *)pix);
	DrawSync(0);
}

void gfx_fb_read(int x, int y, int w, int h, uint16_t *pix)
{
	RECT r;

	setRECT(&r, x, y, w, h);
	StoreImage(&r, (uint32_t *)pix);
	DrawSync(0);
}

/* console logic */

void con_clear(void)
{
	memset(g_ch, ' ', sizeof(g_ch));
	memset(g_at, cattr, sizeof(g_at));
	crow = ccol = 0;
}

void con_setattr(uint8_t attr) { cattr = attr; }
uint8_t con_getattr(void)      { return cattr; }
void con_setxy(int row, int col) { crow = row; ccol = col; }
void con_getxy(int *row, int *col) { *row = crow; *col = ccol; }
void con_cursor(int on) { cursor_visible = on; }

void con_cell(int row, int col, uint8_t ch, uint8_t attr)
{
	if (row >= 0 && row < CON_ROWS && col >= 0 && col < CON_COLS) {
		g_ch[row][col] = ch;
		g_at[row][col] = attr;
	}
}

static void scroll_up(void)
{
	memmove(g_ch[0], g_ch[1], (CON_TEXT_ROWS - 1) * CON_COLS);
	memmove(g_at[0], g_at[1], (CON_TEXT_ROWS - 1) * CON_COLS);
	memset(g_ch[CON_TEXT_ROWS - 1], ' ', CON_COLS);
	memset(g_at[CON_TEXT_ROWS - 1], cattr, CON_COLS);
}

/* output redirection the shell taps the character stream at its one
 * funnel point so any commands output can be captured cell addressed
 * output from full screen apps is not captured tough luck */
static char *redir_buf;
static int   redir_len, redir_max;

void con_redirect(char *buf, int max)
{
	redir_buf = buf;
	redir_len = 0;
	redir_max = max;
}

int con_redirect_end(void)
{
	int n = redir_len;

	redir_buf = 0;
	return n;
}

int con_redirected(void)
{
	return redir_buf != 0;
}

void con_putc(int c)
{
	if (redir_buf) {
		if (redir_len < redir_max)
			redir_buf[redir_len++] = (char)c;
		return;
	}
	switch (c) {
	case '\n':
		ccol = 0;
		crow++;
		break;
	case '\r':
		ccol = 0;
		break;
	case '\b':
		if (ccol > 0)
			ccol--;
		else if (crow > 0) {
			crow--;
			ccol = CON_COLS - 1;
		}
		g_ch[crow][ccol] = ' ';
		g_at[crow][ccol] = cattr;
		break;
	case '\t':
		do
			con_putc(' ');
		while (ccol & 7);
		break;
	default:
		g_ch[crow][ccol] = (uint8_t)c;
		g_at[crow][ccol] = cattr;
		if (++ccol >= CON_COLS) {
			ccol = 0;
			crow++;
		}
	}
	if (crow >= CON_TEXT_ROWS) {
		crow = CON_TEXT_ROWS - 1;
		scroll_up();
	}
}

void con_write(const char *s)
{
	while (*s)
		con_putc(*s++);
}

void con_printf(const char *fmt, ...)
{
	char buf[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	con_write(buf);
}
