/* memory usage (RAM and VRAM) */
#include "cmd.h"

int main(int argc, const char **argv)
{
	struct kapi_sysinfo si;
	int total, used, vtotal, vused;

	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	K->sysinfo(&si);
	total = si.ram_total / 1024;
	used = 64                               /* BIOS-reserved low 64K */
	     + si.ram_kernel / 1024
	     + si.ramfs_used / 1024;
	vtotal = si.vram_total / 1024;
	vused = si.vram_used / 1024;
	K->puts("        total     used     free\n");
	K->kprintf("Mem:  %5d kB %5d kB %5d kB\n", total, used, total - used);
	K->kprintf("Vram: %5d kB %5d kB %5d kB\n", vtotal, vused,
		   vtotal - vused);
	return 0;
}
