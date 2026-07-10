/*
 * pslinux a linux like os for the sony playstation because why not
 *
 * the r3000a has no tlb or mmu so this is a from scratch nommu
 * single address space kernel doing its best linux impression
 * printk and dmesg a linux style syscall layer a ramfs vfs with
 * /bin /dev /etc /proc and a login plus shell userland every shell
 * command is its own ps exe built against the kapi and installed
 * from the boot discs BIN dir into ramfs /bin at boot only sh and
 * exec live in the kernel image
 *
 * input is a dpad driven virtual keyboard since sony forgot to
 * ship a keyboard with this thing
 */
#ifndef PSLINUX_H
#define PSLINUX_H

#include <stdint.h>

/* gfx and text console 80x30 cells of 8x8 in the gpus 640x240 mode
 * which ends up looking like the classic vga 80 column setup */
#define CON_COLS      80
#define CON_ROWS      30
#define CON_TEXT_ROWS 24   /* tty gets these rows the vkbd squats on the rest */

enum {
	C_BLACK, C_BLUE, C_GREEN, C_CYAN, C_RED, C_MAGENTA, C_BROWN, C_LGRAY,
	C_DGRAY, C_LBLUE, C_LGREEN, C_LCYAN, C_LRED, C_LMAGENTA, C_YELLOW, C_WHITE
};
#define ATTR(fg, bg) ((uint8_t)((fg) | ((bg) << 4)))
#define ATTR_NORM    ATTR(C_LGRAY, C_BLACK)

void gfx_init(void);
void gfx_frame(void);            /* render one frame and wait for vsync */
int  gfx_vram_used(void);        /* how much vram the console is hogging */
extern uint32_t gfx_frames;      /* frame counter for blink and friends */

/* direct framebuffer mode console rendering steps aside and the gpu
 * belongs to the caller until gfx_fb_close vram is 1024x512 15bpp
 * and the visible area is 640x240 at the display origin */
#define FB_DISP_W  640
#define FB_DISP_H  240
#define FB_VRAM_W  1024
#define FB_VRAM_H  512
void gfx_fb_open(void);
void gfx_fb_close(void);
void gfx_fb_fill(int x, int y, int w, int h,
		 uint8_t r, uint8_t g, uint8_t b);
void gfx_fb_line(int x0, int y0, int x1, int y1,
		 uint8_t r, uint8_t g, uint8_t b);
void gfx_fb_pixel(int x, int y, uint16_t color);
void gfx_fb_blit(int x, int y, int w, int h, const uint16_t *pix);
void gfx_fb_read(int x, int y, int w, int h, uint16_t *pix);
void gfx_fb_display(int x, int y);   /* move the display origin around vram */
void gfx_fb_vsync(void);

void con_clear(void);
void con_redirect(char *buf, int max);  /* steal con_putc output into buf */
int  con_redirect_end(void);            /* stop stealing and return the length */
int  con_redirected(void);
void con_setattr(uint8_t attr);
uint8_t con_getattr(void);
void con_putc(int c);
void con_write(const char *s);
void con_printf(const char *fmt, ...);
void con_cell(int row, int col, uint8_t ch, uint8_t attr);
void con_setxy(int row, int col);
void con_getxy(int *row, int *col);
void con_cursor(int on);

/* the virtual keyboard */
#define KEY_NONE   0
#define KEY_BS     8
#define KEY_TAB    9
#define KEY_ENTER  '\n'
#define KEY_ESC    27
#define KEY_UP     0x101
#define KEY_DOWN   0x102
#define KEY_LEFT   0x103
#define KEY_RIGHT  0x104

void kbd_init(void);
void kbd_draw(void);             /* paint the panel into console cells */
int  kbd_poll(void);             /* one frame of input KEY_NONE if nothing */
int  kbd_getch(void);            /* blocks and keeps pumping gfx_frame */
int  kbd_readline(char *buf, int max, int echo); /* echo 0 none 1 chars 2 stars */

/* kernel side log time tasks syscalls */
#define HZ 60                    /* nominal the real rate is vblank_hz */
extern volatile uint32_t jiffies;

/* probed at boot in main.c and consumed by /proc free and uptime */
extern uint32_t ram_size;        /* bytes of ram actually found */
extern uint32_t boot_prid;       /* cp0 prid register value */
extern uint32_t boot_lpj;        /* calibrated loops per jiffy */
extern uint32_t vblank_hz;       /* measured tick rate 50 pal 60 ntsc */

/* load average tracked from the vblank tick like linux avenrun */
extern uint32_t avenrun[3];      /* fixed point 11 fractional bits */
extern uint32_t idle_jiffies;    /* ticks where nothing wanted to run */
#define LOAD_INT(x)  ((x) >> 11)
#define LOAD_FRAC(x) ((((x) & ((1u << 11) - 1)) * 100) >> 11)

void kernel_time_init(void);
void printk(const char *fmt, ...);       /* timestamped goes to log and tty */
void klog(const char *fmt, ...);         /* timestamped log only */
void panic(const char *msg);
const char *dmesg_buf(void);
void k_ctime(uint32_t secs, char *out, int max); /* epoch seconds to a date string */

#define TASK_MAX 16
struct task {
	int  pid;
	char name[16];
	char state;                  /* R or S */
	int  kernel;
};
extern struct task tasks[TASK_MAX];
extern int current_pid;          /* task the boot thread is pretending to be */
int  task_spawn(const char *name, int kernel);
void task_exit(int pid);
void task_state(int pid, char state);    /* R running S sleeping */
int  nr_running(void);
int  task_last_pid(void);

/* linux mips o32 syscall numbers straight out of linux 4.4 */
#define __NR_exit    4001
#define __NR_read    4003
#define __NR_write   4004
#define __NR_open    4005
#define __NR_close   4006
#define __NR_unlink  4010
#define __NR_time    4013
#define __NR_mkdir   4039
#define __NR_rmdir   4040
#define __NR_sync    4036
#define __NR_reboot  4088
#define __NR_uname   4122

long sys_call(int nr, long a, long b, long c);

struct utsname {
	char sysname[16], nodename[16], release[24], version[40], machine[16];
};
void k_uname(struct utsname *u);

/* kernel owned environment PATH and friends shared by shell and programs */
const char *k_getenv(const char *name);
int  k_setenv(const char *name, const char *value);     /* 0 or -1 */
int  k_envn(int idx, char *name, int nmax, char *val, int vmax);

/* vfs ramfs plus /proc plus /dev */
#define VFS_NINODES 160
#define VFS_NAMELEN 20

enum { I_FREE = 0, I_DIR, I_FILE, I_PROC, I_DEV, I_BIN, I_CD };

struct inode {
	char     name[VFS_NAMELEN];
	uint8_t  type;
	int      parent, child, sibling;  /* inode indices -1 means none */
	char    *data;
	int      size, cap;
	uint32_t lba;                     /* cd sector for I_CD files */
	int    (*gen)(char *buf, int max);/* /proc content generator */
	void   (*exec)(int argc, char **argv); /* I_BIN entry point */
};
extern struct inode vfs[VFS_NINODES];

void vfs_init(void);
int  vfs_resolve(const char *path, int cwd);          /* ino or -1 */
int  vfs_create(const char *path, int cwd, int type); /* ino or -1 */
int  vfs_mkdir(const char *path, int cwd);
int  vfs_unlink(int ino);                             /* 0 or -1 */
int  vfs_read(int ino, char *buf, int max);           /* bytes read */
int  vfs_write(int ino, const char *buf, int len);    /* replaces contents */
int  vfs_append(int ino, const char *buf, int len);
void vfs_abspath(int ino, char *out, int max);
int  vfs_used_bytes(void);
int  vfs_capacity(void);
char *vfs_reserve(int ino, int size);   /* exact size data alloc */

/* kernel owned cwd inode shared by shell and programs every relative
 * path going through the kapi resolves against it */
extern int kernel_cwd;
int  k_chdir(const char *path);                          /* 0 or -1 */
int  k_getcwd(char *buf, int max);                       /* 0 or -1 */

/* exec side cdrom mount disc swap ps exe loading */
void cd_init(void);                /* boot time drive and fs init */
int  cd_mount(void);               /* rescan the disc into /mnt/cdrom */
int  cd_eject(void);               /* the whole swap disc dance then remount */
int  bin_install(void);            /* boot disc BIN dir into ramfs /bin */
int  exec_run(int ino, int argc, const char **argv); /* run a ps exe */
void kapi_publish(void);           /* write the api ptr to the magic slot */

uint16_t kbd_buttons(void);        /* raw pad state 1 means pressed */
int      kbd_pad_type(void);       /* padtypeid on port 0 or -1 if nothing there */

/* userland */
void shell_run(void);                        /* /bin/sh never returns */

#endif
