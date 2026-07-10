/*
 * kapi.h the pslinux kernel api the contract between the resident
 * kernel and user programs loaded off a swapped in program disc
 *
 * write your program on a pc as a normal psn00bsdk executable but
 * link it at 0x80100000 see sdk/template the kernel loads the ps exe
 * from the disc jumps to its entry point and gets control back when
 * main returns before jumping the kernel publishes a pointer to its
 * api table at a fixed scratch address call kapi_get to fetch it
 *
 * memory map while a program runs
 *   0x80010000 to 0x800FFFFF  kernel text data heap hands off
 *   0x80100000 to 0x801FBFEF  your program text data heap stack
 *   0x801FC000 to 0x801FFFF0  kernel stack suspended waiting for you
 *
 * programs may use the full psn00bsdk gpu spu pads whatever the
 * kernel reinits the hardware it needs after your program exits a
 * pure console program only needs this header print with kprintf
 * read the virtual keyboard with getch or readline and push a frame
 * to the screen with frame
 *
 * version 2 adds fields appended so v1 programs keep working
 *  full framebuffer control fb_open suspends the text console and
 *  hands you the whole 1024x512 15bpp vram fill rects draw lines
 *  plot pixels upload or read back raw pixels anywhere in vram and
 *  move the 640x240 display origin double buffer by drawing at y 240
 *  then fb_display 0 240 fb_close brings the console back intact
 *  console control cursor position and attribute queries cursor on
 *  off and readline with echo modes
 *  vfs control stat and readdir to walk directories
 *  dmesg for reading the kernel log
 *
 * version 3 makes the kapi rich enough that every shell command is
 * an ordinary program built against this header fields appended again
 *  a current working directory getcwd and chdir it is kernel state
 *  shared with the shell and all relative paths passed to the file
 *  functions above now resolve against it they used to resolve from
 *  the root absolute paths behave as before
 *  a kernel environment getenv setenv envn PATH lives here
 *  rmdir text_size for console text geometry sysinfo taskn to walk
 *  the process table ctime for epoch seconds to a date string
 *  cd_mount and cd_eject for disc swapping note eject waits for
 *  buttons on your stack so only call it from a console mode program
 *  redirected is nonzero while the shell is capturing your output
 *  skip your interactive pauses when it says so
 */
#ifndef PSLINUX_KAPI_H
#define PSLINUX_KAPI_H

#include <stdint.h>

#define KAPI_MAGIC   0x50534c58u  /* spells PSLX */
#define KAPI_VERSION 3

/* the kernel drops KAPI_MAGIC then the table pointer here before exec */
#define KAPI_SLOT ((volatile uint32_t *)0x8000dff8)

/* special keys handed back by getch and pollch */
#define KAPI_KEY_NONE   0
#define KAPI_KEY_BS     8
#define KAPI_KEY_TAB    9
#define KAPI_KEY_ENTER  '\n'
#define KAPI_KEY_ESC    27
#define KAPI_KEY_UP     0x101
#define KAPI_KEY_DOWN   0x102
#define KAPI_KEY_LEFT   0x103
#define KAPI_KEY_RIGHT  0x104

/* framebuffer geometry for the fb functions */
#define KAPI_FB_DISP_W  640       /* visible display area */
#define KAPI_FB_DISP_H  240
#define KAPI_FB_VRAM_W  1024      /* total drawable vram 15bpp */
#define KAPI_FB_VRAM_H  512

/* pack r g b each 0 to 255 into a raw 15 bit vram pixel */
#define KAPI_RGB15(r, g, b) ((uint16_t)((((r) >> 3) & 31) | \
	((((g) >> 3) & 31) << 5) | ((((b) >> 3) & 31) << 10)))

/* inode types coming back from stat and readdir */
#define KAPI_T_DIR   1
#define KAPI_T_FILE  2
#define KAPI_T_PROC  3
#define KAPI_T_DEV   4
#define KAPI_T_BIN   5
#define KAPI_T_CD    6

/* vga text colors for setattr the attribute byte is fg low bg high */
#define KAPI_C_BLACK    0
#define KAPI_C_BLUE     1
#define KAPI_C_GREEN    2
#define KAPI_C_CYAN     3
#define KAPI_C_RED      4
#define KAPI_C_MAGENTA  5
#define KAPI_C_BROWN    6
#define KAPI_C_LGRAY    7
#define KAPI_C_DGRAY    8
#define KAPI_C_LBLUE    9
#define KAPI_C_LGREEN   10
#define KAPI_C_LCYAN    11
#define KAPI_C_LRED     12
#define KAPI_C_LMAGENTA 13
#define KAPI_C_YELLOW   14
#define KAPI_C_WHITE    15
#define KAPI_ATTR(fg, bg) ((uint8_t)((fg) | ((bg) << 4)))
#define KAPI_ATTR_NORM    KAPI_ATTR(KAPI_C_LGRAY, KAPI_C_BLACK)

/* linux mips o32 numbers you can feed to syscall */
#define KAPI_NR_EXIT    4001
#define KAPI_NR_READ    4003
#define KAPI_NR_WRITE   4004
#define KAPI_NR_OPEN    4005
#define KAPI_NR_CLOSE   4006
#define KAPI_NR_UNLINK  4010
#define KAPI_NR_TIME    4013
#define KAPI_NR_SYNC    4036
#define KAPI_NR_MKDIR   4039
#define KAPI_NR_REBOOT  4088
#define KAPI_NR_UNAME   4122

/* fixed layout structs filled by the v3 calls */
struct kapi_sysinfo {
	uint32_t ram_total;      /* bytes of ram detected */
	uint32_t ram_kernel;     /* kernel text data bss below the heap */
	uint32_t ramfs_used;     /* ramfs arena bytes used */
	uint32_t ramfs_total;    /* ramfs arena capacity */
	uint32_t vram_total;     /* 1 mb */
	uint32_t vram_used;      /* bytes the console occupies */
	uint32_t uptime_ticks;   /* jiffies */
	uint32_t idle_ticks;
	uint32_t hz;             /* tick rate 50 pal 60 ntsc */
	uint32_t loadavg[3];     /* 11 bit fixed point like linux */
	uint32_t nr_running;
	uint32_t nr_tasks;
	uint32_t last_pid;
};
#define KAPI_LOAD_INT(x)  ((x) >> 11)
#define KAPI_LOAD_FRAC(x) ((((x) & ((1u << 11) - 1)) * 100) >> 11)

struct kapi_taskinfo {
	int  pid;
	char state;              /* R running S sleeping */
	char kernel;             /* nonzero means kernel task ps brackets it */
	char name[16];
};

/* layout identical to the kernels utsname for the uname syscall */
struct kapi_utsname {
	char sysname[16], nodename[16], release[24], version[40], machine[16];
};

struct kapi {
	uint32_t magic;
	uint32_t version;

	/* text console 80x24 cells vga attributes fg low bg high */
	void (*puts)(const char *s);
	void (*kprintf)(const char *fmt, ...);
	void (*clear)(void);
	void (*setattr)(uint8_t attr);
	void (*setxy)(int row, int col);
	void (*cell)(int row, int col, uint8_t ch, uint8_t attr);

	/* input via the virtual keyboard */
	int (*getch)(void);              /* blocking keeps rendering while it waits */
	int (*pollch)(void);             /* one frame KAPI_KEY_NONE if nothing */
	int (*readline)(char *buf, int max);
	uint16_t (*buttons)(void);       /* raw pad bits 1 means pressed */

	/* video */
	void (*frame)(void);             /* draw console plus vkbd wait for vsync */

	/* ramfs files which persist right up until you cut the power */
	int (*read_file)(const char *path, void *buf, int max);
	int (*write_file)(const char *path, const void *buf, int len);
	int (*append_file)(const char *path, const void *buf, int len);
	int (*unlink)(const char *path);
	int (*mkdir)(const char *path);

	/* misc */
	uint32_t (*ticks)(void);         /* jiffies at hz 60 */
	long (*syscall)(int nr, long a, long b, long c); /* linux mips numbers */
	void (*printk)(const char *fmt, ...);            /* log to dmesg */

	/* version 2 fields below */

	/* framebuffer full vram control between fb_open and fb_close
	 * coordinates are vram coordinates 0 to 1023 and 0 to 511 r g b
	 * are 0 to 255 raw pixels are 15bpp see KAPI_RGB15 while fb mode
	 * is on getch and readline still work but nothing gets drawn for
	 * them poll buttons for game style input */
	void (*fb_open)(void);           /* console off gpu is all yours */
	void (*fb_close)(void);          /* console comes back untouched */
	void (*fb_fill)(int x, int y, int w, int h,
			uint8_t r, uint8_t g, uint8_t b);
	void (*fb_line)(int x0, int y0, int x1, int y1,
			uint8_t r, uint8_t g, uint8_t b);
	void (*fb_pixel)(int x, int y, uint16_t color);
	void (*fb_blit)(int x, int y, int w, int h, const uint16_t *pix);
	void (*fb_read)(int x, int y, int w, int h, uint16_t *pix);
	void (*fb_display)(int x, int y);/* move the 640x240 display origin */
	void (*fb_vsync)(void);          /* finish drawing wait for vblank */
	void (*fb_size)(int *w, int *h); /* display area 640x240 */

	/* console control */
	void (*getxy)(int *row, int *col);
	uint8_t (*getattr)(void);
	void (*cursor)(int on);          /* blinking block cursor on or off */
	int (*readline_echo)(char *buf, int max, int echo); /* 0 none 1 chars 2 stars */

	/* vfs control */
	int (*stat)(const char *path, int *size, int *type);  /* 0 or -1 */
	int (*readdir)(const char *path, int index, char *name, int max,
		       int *type, int *size);  /* 0 per entry -1 at the end */

	/* misc */
	const char *(*dmesg)(void);      /* the kernel ring buffer */

	/* version 3 fields below */

	/* working directory kernel state shared with the shell */
	int (*getcwd)(char *buf, int max);               /* 0 or -1 */
	int (*chdir)(const char *path);                  /* 0 or -1 */

	/* environment kernel state PATH lives here */
	const char *(*getenv)(const char *name);         /* NULL if unset */
	int (*setenv)(const char *name, const char *value); /* 0 or -1 */
	int (*envn)(int index, char *name, int nmax,
		    char *value, int vmax);              /* 0 then -1 at the end */

	/* vfs */
	int (*rmdir)(const char *path);                  /* empty dirs only */

	/* console */
	void (*text_size)(int *cols, int *rows);         /* 80 by 24 */
	int (*redirected)(void);   /* output is being captured somewhere */

	/* system information */
	void (*sysinfo)(struct kapi_sysinfo *si);
	int (*taskn)(int index, struct kapi_taskinfo *ti); /* 0 then -1 at the end */
	void (*ctime)(uint32_t secs, char *out, int max);  /* date string */

	/* cdrom */
	int (*cd_mount)(void);     /* rescan the disc into /mnt/cdrom */
	int (*cd_eject)(void);     /* the swap disc dance then remount */
};

static inline struct kapi *kapi_get(void)
{
	if (KAPI_SLOT[0] != KAPI_MAGIC)
		return (struct kapi *)0;
	return (struct kapi *)KAPI_SLOT[1];
}

#endif
