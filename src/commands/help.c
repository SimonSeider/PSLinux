/* list the commands in /bin (and /usr/bin) with a short
 * description for the ones we know about */
#include <stdio.h>
#include <string.h>
#include "cmd.h"

static const struct {
	const char *name;
	const char *help;
} descs[] = {
	{ "cat",     "print files (cat F, cat F > OUT)" },
	{ "cd",      "change directory" },
	{ "clear",   "clear the screen" },
	{ "cp",      "copy a file" },
	{ "date",    "print the date (no RTC, sorry)" },
	{ "dmesg",   "print the kernel ring buffer" },
	{ "echo",    "print args (echo hi > file)" },
	{ "eject",   "swap discs, then remount" },
	{ "exec",    "run a program from PATH" },
	{ "export",  "show env / set NAME=VALUE" },
	{ "free",    "memory usage" },
	{ "halt",    "halt the system" },
	{ "help",    "this list" },
	{ "hostname","print hostname" },
	{ "ls",      "list directory (-l for long)" },
	{ "mkdir",   "create directory" },
	{ "mount",   "show mounts / mount the CD" },
	{ "nano",    "text editor" },
	{ "ps",      "list processes" },
	{ "pwd",     "print working directory" },
	{ "reboot",  "reboot the machine" },
	{ "rm",      "remove files" },
	{ "rmdir",   "remove empty directory" },
	{ "sh",      "the shell (already running)" },
	{ "source",  "reload config (source /etc/profile)" },
	{ "sync",    "flush caches (instantly)" },
	{ "touch",   "create empty file" },
	{ "uname",   "system info (-a for all)" },
	{ "uptime",  "time since boot" },
	{ "vi",      "text editor (same as nano)" },
	{ "which",   "locate a command in PATH" },
	{ "whoami",  "print user" },
};
#define NDESCS ((int)(sizeof(descs) / sizeof(descs[0])))

static const char *desc(const char *name)
{
	int i;

	for (i = 0; i < NDESCS; i++)
		if (!strcmp(descs[i].name, name))
			return descs[i].help;
	return "";
}

static void list_dir(const char *dir)
{
	char name[32], line[64];
	int i, type;

	for (i = 0; K->readdir(dir, i, name, sizeof(name),
			       &type, 0) == 0; i++) {
		if (type != KAPI_T_BIN && type != KAPI_T_CD)
			continue;
		snprintf(line, sizeof(line), "%-9s %s\n", name, desc(name));
		page_write(line);
	}
}

int main(int argc, const char **argv)
{
	(void)argc; (void)argv;
	if (!cmd_init())
		return 1;
	page_reset();
	list_dir("/bin");
	list_dir("/usr/bin");
	page_write("Commands are programs found via PATH (see\n"
		   "/etc/profile); a mounted disc's PROG.EXE runs as `prog`.\n");
	return 0;
}
