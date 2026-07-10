/*
 * printk dmesg jiffies the task table the linux numbered
 * syscall layer and the kapi table handed to execd programs
 */
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <psxgpu.h>
#include "pslinux.h"
#include "kapi.h"

volatile uint32_t jiffies;

/* probed at boot by main.c */
uint32_t ram_size;
uint32_t boot_prid;
uint32_t boot_lpj;
uint32_t vblank_hz = 60;         /* a guess until the video mode is probed */

/*
 * load average done the way linux does it sample the runnable task
 * count every 5 seconds and fold it into three exponentially decaying
 * averages over 1 5 and 15 min in 11 bit fixed point
 */
uint32_t avenrun[3];
uint32_t idle_jiffies;
static uint32_t load_ticks;

static void calc_load(void)
{
	static const uint16_t exp[3] = { 1884, 2014, 2037 };
	uint32_t active = (uint32_t)nr_running() << 11;
	int i;

	for (i = 0; i < 3; i++)
		avenrun[i] = (avenrun[i] * exp[i] +
			      active * (2048 - exp[i])) >> 11;
}

static void vblank_cb(void)
{
	jiffies++;
	if (!nr_running())
		idle_jiffies++;
	if (++load_ticks >= 5 * vblank_hz) {
		load_ticks = 0;
		calc_load();
	}
}

void kernel_time_init(void)
{
	VSyncCallback(vblank_cb);
}

/* epoch seconds to a full date string no rtc on this machine so the
 * epoch is whenever you hit the power button but the calendar math
 * is real and rolls over just fine */
void k_ctime(uint32_t secs, char *out, int max)
{
	static const char *const wd[7] = { "Thu", "Fri", "Sat", "Sun",
					   "Mon", "Tue", "Wed" };
	static const char *const mo[12] = { "Jan", "Feb", "Mar", "Apr",
					    "May", "Jun", "Jul", "Aug",
					    "Sep", "Oct", "Nov", "Dec" };
	static const uint8_t mdays[12] = { 31, 28, 31, 30, 31, 30,
					   31, 31, 30, 31, 30, 31 };
	uint32_t days = secs / 86400, rem = secs % 86400;
	uint32_t year = 1970;
	int m, leap, dim;

	for (;;) {
		leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
		if (days < (uint32_t)(365 + leap))
			break;
		days -= 365 + leap;
		year++;
	}
	for (m = 0; m < 11; m++) {
		dim = mdays[m] + (m == 1 && leap);
		if (days < (uint32_t)dim)
			break;
		days -= dim;
	}
	snprintf(out, max, "%s %s %2u %02u:%02u:%02u UTC %u",
		 wd[(secs / 86400) % 7], mo[m], days + 1,
		 rem / 3600, (rem / 60) % 60, rem % 60, year);
}

/* printk */

#define LOG_SIZE 8192
static char log_buf[LOG_SIZE];
static int  log_len;

static void log_append(const char *s)
{
	int n = strlen(s);

	if (n > LOG_SIZE / 2)
		return;
	if (log_len + n >= LOG_SIZE) {
		/* toss the oldest half nobody was reading it anyway */
		memmove(log_buf, log_buf + LOG_SIZE / 2, log_len - LOG_SIZE / 2);
		log_len -= LOG_SIZE / 2;
	}
	memcpy(log_buf + log_len, s, n);
	log_len += n;
	log_buf[log_len] = 0;
}

const char *dmesg_buf(void)
{
	return log_buf;
}

void printk(const char *fmt, ...)
{
	char msg[256], line[288];
	uint32_t j = jiffies;
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(msg, sizeof(msg), fmt, ap);
	va_end(ap);

	snprintf(line, sizeof(line), "[%5u.%06u] %s", j / vblank_hz,
		 (j % vblank_hz) * (1000000 / vblank_hz), msg);
	log_append(line);
	con_write(line);
	gfx_frame();
}

/* like printk but log only so exec chatter doesnt leak into a commands
 * output while the shell is busy capturing it */
void klog(const char *fmt, ...)
{
	char msg[256], line[288];
	uint32_t j = jiffies;
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(msg, sizeof(msg), fmt, ap);
	va_end(ap);

	snprintf(line, sizeof(line), "[%5u.%06u] %s", j / vblank_hz,
		 (j % vblank_hz) * (1000000 / vblank_hz), msg);
	log_append(line);
}

void panic(const char *msg)
{
	con_setattr(ATTR(C_WHITE, C_RED));
	con_printf("\nKernel panic - not syncing: %s\n", msg);
	con_setattr(ATTR_NORM);
	con_cursor(0);
	for (;;)
		gfx_frame();
}

/* tasks */

struct task tasks[TASK_MAX];
int current_pid;
static int next_pid = 1;

int task_spawn(const char *name, int kernel)
{
	int i;

	for (i = 0; i < TASK_MAX; i++) {
		if (!tasks[i].pid) {
			tasks[i].pid = next_pid++;
			strncpy(tasks[i].name, name, 15);
			tasks[i].name[15] = 0;
			tasks[i].state = kernel ? 'S' : 'R';
			tasks[i].kernel = kernel;
			return tasks[i].pid;
		}
	}
	return -1;
}

void task_exit(int pid)
{
	int i;

	for (i = 0; i < TASK_MAX; i++)
		if (tasks[i].pid == pid)
			tasks[i].pid = 0;
}

void task_state(int pid, char state)
{
	int i;

	for (i = 0; i < TASK_MAX; i++)
		if (tasks[i].pid == pid)
			tasks[i].state = state;
}

int nr_running(void)
{
	int i, n = 0;

	for (i = 0; i < TASK_MAX; i++)
		if (tasks[i].pid && tasks[i].state == 'R' && !tasks[i].kernel)
			n++;
	return n;
}

int task_last_pid(void)
{
	return next_pid - 1;
}

/*
 * a tiny kernel owned environment it lives here and not in the shell
 * so execd programs can poke at it through the kapi which is the only
 * reason cd and export get to pretend to be ordinary external
 * programs on a machine with exactly one address space
 */
#define ENV_MAX      8
#define ENV_NAMELEN  16
#define ENV_VALLEN   128

static struct {
	char name[ENV_NAMELEN];
	char val[ENV_VALLEN];
} env_tab[ENV_MAX];

const char *k_getenv(const char *name)
{
	int i;

	for (i = 0; i < ENV_MAX; i++)
		if (env_tab[i].name[0] && !strcmp(env_tab[i].name, name))
			return env_tab[i].val;
	return 0;
}

int k_setenv(const char *name, const char *value)
{
	int i, slot = -1;

	if (!name || !*name || !value ||
	    strlen(name) >= ENV_NAMELEN || strlen(value) >= ENV_VALLEN)
		return -1;
	for (i = 0; i < ENV_MAX; i++) {
		if (env_tab[i].name[0] && !strcmp(env_tab[i].name, name)) {
			slot = i;
			break;
		}
		if (slot < 0 && !env_tab[i].name[0])
			slot = i;
	}
	if (slot < 0)
		return -1;
	strcpy(env_tab[slot].name, name);
	strcpy(env_tab[slot].val, value);
	return 0;
}

int k_envn(int idx, char *name, int nmax, char *val, int vmax)
{
	int i;

	for (i = 0; i < ENV_MAX; i++) {
		if (!env_tab[i].name[0])
			continue;
		if (idx-- > 0)
			continue;
		if (name && nmax > 0) {
			strncpy(name, env_tab[i].name, nmax - 1);
			name[nmax - 1] = 0;
		}
		if (val && vmax > 0) {
			strncpy(val, env_tab[i].val, vmax - 1);
			val[vmax - 1] = 0;
		}
		return 0;
	}
	return -1;
}

/* working directory */

int k_chdir(const char *path)
{
	int ino = vfs_resolve(path, kernel_cwd);

	if (ino < 0 || vfs[ino].type != I_DIR)
		return -1;
	kernel_cwd = ino;
	return 0;
}

int k_getcwd(char *buf, int max)
{
	if (!buf || max < 2)
		return -1;
	vfs_abspath(kernel_cwd, buf, max);
	return 0;
}

/* uname */

void k_uname(struct utsname *u)
{
	strcpy(u->sysname, "Linux");
	strcpy(u->nodename, "psx");
	strcpy(u->release, "4.4.302-r3000");
	strcpy(u->version, "#1 PSn00bSDK " __DATE__);
	strcpy(u->machine, "mips");
}

/*
 * a thin linux o32 numbered syscall layer everything in the shell and
 * the kapi funnels through here like libc into a real kernel
 */
long sys_call(int nr, long a, long b, long c)
{
	switch (nr) {
	case __NR_write:
		if (a == 1 || a == 2) {         /* stdout and stderr both land on tty0 */
			const char *p = (const char *)b;
			long i;

			for (i = 0; i < c; i++)
				con_putc(p[i]);
			return c;
		}
		return vfs_write((int)a - 3, (const char *)b, (int)c);
	case __NR_read:
		if (a == 0) {                   /* stdin comes from the vkbd */
			return kbd_readline((char *)b, (int)c, 1);
		}
		return vfs_read((int)a - 3, (char *)b, (int)c);
	case __NR_open: {
		int ino = vfs_resolve((const char *)a, kernel_cwd);

		if (ino < 0 && (b & 0100))      /* O_CREAT */
			ino = vfs_create((const char *)a, kernel_cwd, I_FILE);
		return ino < 0 ? -2 : ino + 3;  /* thats -ENOENT for you */
	}
	case __NR_close:
		return 0;
	case __NR_unlink: {
		int ino = vfs_resolve((const char *)a, kernel_cwd);

		return ino < 0 ? -2 : vfs_unlink(ino);
	}
	case __NR_mkdir:
		return vfs_mkdir((const char *)a, kernel_cwd) < 0 ? -1 : 0;
	case __NR_time:
		return jiffies / vblank_hz;
	case __NR_sync:
		return 0;
	case __NR_uname:
		k_uname((struct utsname *)a);
		return 0;
	case __NR_reboot:
		printk("Restarting system.\n");
		((void (*)(void))0xbfc00000)();
		return 0;
	case __NR_exit:
		return 0;
	default:
		return -38;                     /* -ENOSYS as tradition demands */
	}
}

/* the kapi table */

static void kapi_puts(const char *s)
{
	sys_call(__NR_write, 1, (long)s, strlen(s));
}

static void kapi_kprintf(const char *fmt, ...)
{
	char buf[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	con_write(buf);
}

static void kapi_printk(const char *fmt, ...)
{
	char buf[256];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	printk("%s", buf);
}

static int kapi_readline(char *buf, int max)
{
	return kbd_readline(buf, max, 1);
}

/* every kapi path resolves against the shared working directory */
static int kapi_read_file(const char *path, void *buf, int max)
{
	int ino = vfs_resolve(path, kernel_cwd);

	return ino < 0 ? -1 : vfs_read(ino, buf, max);
}

static int kapi_write_file(const char *path, const void *buf, int len)
{
	int ino = vfs_resolve(path, kernel_cwd);

	if (ino < 0)
		ino = vfs_create(path, kernel_cwd, I_FILE);
	return ino < 0 ? -1 : vfs_write(ino, buf, len);
}

static int kapi_append_file(const char *path, const void *buf, int len)
{
	int ino = vfs_resolve(path, kernel_cwd);

	if (ino < 0)
		ino = vfs_create(path, kernel_cwd, I_FILE);
	return ino < 0 ? -1 : vfs_append(ino, buf, len);
}

static int kapi_unlink(const char *path)
{
	int ino = vfs_resolve(path, kernel_cwd);

	return ino < 0 ? -1 : vfs_unlink(ino);
}

static int kapi_mkdir(const char *path)
{
	return vfs_mkdir(path, kernel_cwd);
}

static int kapi_rmdir(const char *path)
{
	int ino = vfs_resolve(path, kernel_cwd);

	if (ino <= 0 || vfs[ino].type != I_DIR)
		return -1;
	return vfs_unlink(ino);         /* says no to non empty dirs */
}

static uint32_t kapi_ticks(void)
{
	return jiffies;
}

static void kapi_fb_size(int *w, int *h)
{
	if (w)
		*w = FB_DISP_W;
	if (h)
		*h = FB_DISP_H;
}

/* KAPI_T_* values happen to equal the I_* inode types so just pass
 * them straight through and call it architecture */
static int kapi_stat(const char *path, int *size, int *type)
{
	int ino = vfs_resolve(path, kernel_cwd);

	if (ino < 0)
		return -1;
	if (size)
		*size = vfs[ino].size;
	if (type)
		*type = vfs[ino].type;
	return 0;
}

static int kapi_readdir(const char *path, int index, char *name, int max,
			int *type, int *size)
{
	int dir = vfs_resolve(path, kernel_cwd);
	int c;

	if (dir < 0 || vfs[dir].type != I_DIR || max < 1)
		return -1;
	for (c = vfs[dir].child; c >= 0 && index > 0; c = vfs[c].sibling)
		index--;
	if (c < 0)
		return -1;
	strncpy(name, vfs[c].name, max - 1);
	name[max - 1] = 0;
	if (type)
		*type = vfs[c].type;
	if (size)
		*size = vfs[c].size;
	return 0;
}

static void kapi_text_size(int *cols, int *rows)
{
	if (cols)
		*cols = CON_COLS;
	if (rows)
		*rows = CON_TEXT_ROWS;
}

static void kapi_sysinfo(struct kapi_sysinfo *si)
{
	extern uint8_t _end[];
	int i, ntasks = 0;

	if (!si)
		return;
	for (i = 0; i < TASK_MAX; i++)
		if (tasks[i].pid)
			ntasks++;
	si->ram_total    = ram_size;
	si->ram_kernel   = (uint32_t)_end - 0x80010000u;
	si->ramfs_used   = vfs_used_bytes();
	si->ramfs_total  = vfs_capacity();
	si->vram_total   = 1024 * 1024;
	si->vram_used    = gfx_vram_used();
	si->uptime_ticks = jiffies;
	si->idle_ticks   = idle_jiffies;
	si->hz           = vblank_hz;
	si->loadavg[0]   = avenrun[0];
	si->loadavg[1]   = avenrun[1];
	si->loadavg[2]   = avenrun[2];
	si->nr_running   = nr_running();
	si->nr_tasks     = ntasks;
	si->last_pid     = task_last_pid();
}

static int kapi_taskn(int index, struct kapi_taskinfo *ti)
{
	int i;

	for (i = 0; i < TASK_MAX; i++) {
		if (!tasks[i].pid)
			continue;
		if (index-- > 0)
			continue;
		if (ti) {
			ti->pid = tasks[i].pid;
			ti->state = tasks[i].state;
			ti->kernel = (char)tasks[i].kernel;
			strncpy(ti->name, tasks[i].name, sizeof(ti->name) - 1);
			ti->name[sizeof(ti->name) - 1] = 0;
		}
		return 0;
	}
	return -1;
}

static const struct kapi kapi_table = {
	.magic       = KAPI_MAGIC,
	.version     = KAPI_VERSION,
	.puts        = kapi_puts,
	.kprintf     = kapi_kprintf,
	.clear       = con_clear,
	.setattr     = con_setattr,
	.setxy       = con_setxy,
	.cell        = con_cell,
	.getch       = kbd_getch,
	.pollch      = kbd_poll,
	.readline    = kapi_readline,
	.buttons     = kbd_buttons,
	.frame       = gfx_frame,
	.read_file   = kapi_read_file,
	.write_file  = kapi_write_file,
	.append_file = kapi_append_file,
	.unlink      = kapi_unlink,
	.mkdir       = kapi_mkdir,
	.ticks       = kapi_ticks,
	.syscall     = sys_call,
	.printk      = kapi_printk,

	/* v2 */
	.fb_open       = gfx_fb_open,
	.fb_close      = gfx_fb_close,
	.fb_fill       = gfx_fb_fill,
	.fb_line       = gfx_fb_line,
	.fb_pixel      = gfx_fb_pixel,
	.fb_blit       = gfx_fb_blit,
	.fb_read       = gfx_fb_read,
	.fb_display    = gfx_fb_display,
	.fb_vsync      = gfx_fb_vsync,
	.fb_size       = kapi_fb_size,
	.getxy         = con_getxy,
	.getattr       = con_getattr,
	.cursor        = con_cursor,
	.readline_echo = kbd_readline,
	.stat          = kapi_stat,
	.readdir       = kapi_readdir,
	.dmesg         = dmesg_buf,

	/* v3 */
	.getcwd     = k_getcwd,
	.chdir      = k_chdir,
	.getenv     = k_getenv,
	.setenv     = k_setenv,
	.envn       = k_envn,
	.rmdir      = kapi_rmdir,
	.text_size  = kapi_text_size,
	.redirected = con_redirected,
	.sysinfo    = kapi_sysinfo,
	.taskn      = kapi_taskn,
	.ctime      = k_ctime,
	.cd_mount   = cd_mount,
	.cd_eject   = cd_eject,
};

void kapi_publish(void)
{
	KAPI_SLOT[0] = KAPI_MAGIC;
	KAPI_SLOT[1] = (uint32_t)&kapi_table;
}
