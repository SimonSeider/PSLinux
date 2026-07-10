#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <psxgpu.h>
#include <psxpad.h>
#include "pslinux.h"

extern uint8_t _end[];

/* keep kernel heap allocs below program memory at 0x80100000 */
void kernel_heap_init(void)
{
	uint32_t base = ((uint32_t)_end + 7) & ~7u;

	InitHeap((void *)base, 0x80100000u - base);
}

static void delay(int frames)
{
	while (frames--)
		gfx_frame();
}

/* hardware probing */

static uint32_t cpu_prid(void)
{
	uint32_t v;

	__asm__ volatile("mfc0 %0, $15\n\tnop" : "=r"(v));
	return v;
}

/*
 * figure out how much ram we got on a 2mb console the bios mirrors
 * ram four times across the first 8mb so a write at plus 2mb lands
 * right back on the original word on an 8mb devkit it hits actual
 * separate memory probe with a kernel owned word through its uncached
 * kseg1 alias so we dont step on anything the bios cares about
 */
static uint32_t probe_ram(void)
{
	static volatile uint32_t token;
	uint32_t phys = (uint32_t)&token & 0x1fffffffu;
	volatile uint32_t *word =
		(volatile uint32_t *)(0xa0000000u + phys);
	volatile uint32_t *mirror =
		(volatile uint32_t *)(0xa0000000u + phys + 0x200000u);
	uint32_t saved = *mirror;

	*word = 0x50534c58;                       /* spells PSLX */
	*mirror = ~0x50534c58u;
	if (*word != 0x50534c58)
		return 0x200000;                  /* mirrored so 2mb it is */
	*mirror = saved;                          /* distinct memory so 8mb unit */
	return 0x800000;
}

/* two instructions per spin same as the classic mips __delay */
static void __delay(uint32_t loops)
{
	__asm__ volatile(
		".set noreorder\n"
		"1:\tbnez %0, 1b\n"
		"\taddiu %0, -1\n"
		".set reorder\n"
		: "+r"(loops));
}

static uint32_t next_jiffy(void)
{
	uint32_t t = jiffies;

	while (t == jiffies)
		;
	return jiffies;
}

/*
 * measure loops per jiffy against the vblank interrupt the same way
 * linux calibrate_delay does keep doubling until a jiffy gets blown
 * past then binary search the top bits
 */
static uint32_t calibrate_delay(void)
{
	uint32_t lpj = 1 << 12;
	uint32_t t, bit;
	int precision = 8;

	for (;;) {
		t = next_jiffy();
		__delay(lpj);
		if (jiffies != t)
			break;
		lpj <<= 1;
	}

	lpj >>= 1;
	bit = lpj;
	while (precision-- && (bit >>= 1)) {
		lpj |= bit;
		t = next_jiffy();
		__delay(lpj);
		if (jiffies != t)
			lpj &= ~bit;
	}
	return lpj;
}

/* the version string lives at the top of the bios rom */
static void bios_version(char *out, int max)
{
	const char *rom = (const char *)0xbfc7ff32;
	int i;

	for (i = 0; i < max - 1; i++) {
		if (rom[i] < 0x20 || rom[i] > 0x7e)
			break;
		out[i] = rom[i];
	}
	out[i] = 0;
	if (!i)
		strncpy(out, "unrecognized ROM", max);
}

static const char *pad_name(int type)
{
	switch (type) {
	case PAD_ID_MOUSE:        return "Sony PS1 Mouse";
	case PAD_ID_NEGCON:       return "Namco neGcon";
	case PAD_ID_DIGITAL:      return "Sony PlayStation Controller";
	case PAD_ID_ANALOG_STICK: return "Sony Analog Joystick";
	case PAD_ID_GUNCON:       return "Namco GunCon";
	case PAD_ID_ANALOG:       return "Sony DualShock (analog mode)";
	default:                  return "unknown controller";
	}
}

static void input_probe(void)
{
	int type = kbd_pad_type();
	int tries = 15;

	/* the bios pad driver needs a few vblanks after StartPAD to wake up */
	while (type < 0 && tries--) {
		gfx_frame();
		type = kbd_pad_type();
	}
	if (type < 0)
		printk("input: no controller on port 0\n");
	else
		printk("input: %s (id %x) as /devices/psx/input0\n",
		       pad_name(type), type);
	printk("input: virtual keyboard on input0 (D-pad + X)\n");
}

static void boot_log(void)
{
	struct utsname u;
	char bios[40];
	uint32_t bcd = *(volatile uint32_t *)0xbfc00100;   /* bios date */
	uint32_t heap_base = ((uint32_t)_end + 7) & ~7u;
	uint32_t kernel_k = ((uint32_t)_end - 0x80010000u) / 1024;
	int pal = GetVideoMode() == MODE_PAL;
	uint32_t ram, bogo;

	/* probe results go in kernel globals so /proc and the shell
	 * report the same numbers the boot log shows */
	boot_prid = cpu_prid();
	ram = ram_size = probe_ram();
	vblank_hz = pal ? 50 : 60;

	k_uname(&u);
	bios_version(bios, sizeof(bios));

	printk("%s version %s (root@%s) (gcc version %s) %s\n",
	       u.sysname, u.release, u.nodename, __VERSION__, u.version);
	printk("CPU0 revision is: %08x (MIPS R3000A)\n", boot_prid);
	printk("Machine: Sony PlayStation\n");
	printk("BIOS: %s (kernel date %04x-%02x-%02x)\n",
	       bios, bcd >> 16, (bcd >> 8) & 0xff, bcd & 0xff);
	printk("Determined physical RAM map:\n");
	printk(" memory: %08x @ 00000000 (usable)\n", ram);
	printk("Zone ranges:\n");
	printk("  Normal [mem 0x00000000-0x%08x]\n", ram - 1);
	printk("Memory: %uK/%uK available (%uK kernel, 64K BIOS reserved)\n",
	       ram / 1024 - 64 - kernel_k, ram / 1024, kernel_k);
	printk("Kernel heap: %uK at 0x%08x\n",
	       (0x80100000u - heap_base) / 1024, heap_base);
	printk("NR_IRQS: 11\n");
	printk("Console: colour PSX GPU %ux%u (%s), font drdos8x8\n",
	       CON_COLS, CON_TEXT_ROWS, pal ? "PAL" : "NTSC");
	printk("clocksource: vblank: %u Hz, period %u us\n",
	       vblank_hz, 1000000 / vblank_hz);

	boot_lpj = calibrate_delay();
	bogo = boot_lpj * vblank_hz / 5000;         /* bogomips x100 bogus as ever */
	printk("Calibrating delay loop... %u.%02u BogoMIPS (lpj=%u)\n",
	       bogo / 100, bogo % 100, boot_lpj);

	printk("pid_max: default: %d\n", TASK_MAX);
	input_probe();
}

static void login(void)
{
	static char user[32], pass[32];

	for (;;) {
		char buf[8192];
		int n;

		con_write("\npsx login: ");
		kbd_readline(user, sizeof(user), 1);
		con_write("Password: ");
		kbd_readline(pass, sizeof(pass), 2);

		if (!strcmp(user, "root")) {
			char when[40];

			k_ctime(jiffies / vblank_hz, when, sizeof(when));
			con_printf("\nLast login: %s on tty0\n", when);
			n = vfs_read(vfs_resolve("/etc/motd", 0), buf,
				     sizeof(buf) - 1);
			if (n > 0) {
				buf[n] = 0;
				con_write(buf);
			}
			return;
		}
		delay(45);                  /* make the brute forcer wait a bit */
		con_write("Login incorrect\n");
	}
}

int main(void)
{
	kernel_heap_init();
	gfx_init();
	kernel_time_init();
	kbd_init();

	boot_log();

	vfs_init();
	printk("VFS: Mounted root (ramfs filesystem) on device 0:0.\n");

	/* pid 1 is the boot thread itself no made up kernel threads here */
	current_pid = task_spawn("init", 0);

	cd_init();
	cd_mount();                         /* our own boot disc if any */
	bin_install();                      /* disc BIN commands into ramfs /bin */

	kapi_publish();
	printk("kapi: syscall table published at 0x8000dff8\n");
	printk("Run /sbin/init as init process\n");

	login();
	shell_run();                        /* never coming back from this one */
	return 0;
}
