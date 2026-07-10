/* time since boot and load averages */
#include "cmd.h"

int main(int argc, const char **argv)
{
	struct kapi_sysinfo si;
	uint32_t s;

	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	K->sysinfo(&si);
	s = si.uptime_ticks / si.hz;
	K->kprintf(" %02u:%02u:%02u up %u min, 1 user, "
		   "load average: %u.%02u, %u.%02u, %u.%02u\n",
		   (s / 3600) % 24, (s / 60) % 60, s % 60, s / 60,
		   KAPI_LOAD_INT(si.loadavg[0]), KAPI_LOAD_FRAC(si.loadavg[0]),
		   KAPI_LOAD_INT(si.loadavg[1]), KAPI_LOAD_FRAC(si.loadavg[1]),
		   KAPI_LOAD_INT(si.loadavg[2]), KAPI_LOAD_FRAC(si.loadavg[2]));
	/*Time in here doesnt really matter, maybe in the far future ill be able to sync time with a time server once this shat has internet (somehow)*/
	return 0;
}
