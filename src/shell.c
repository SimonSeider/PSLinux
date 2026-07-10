/*
 * shell.c aka /bin/sh every command is a program in the vfs the shell
 * commands are ps exes built against the kapi and installed from the
 * boot discs BIN dir into ramfs /bin at boot ps exes on a mounted or
 * swapped in cd show up under /mnt/cdrom the dispatcher finds both
 * the same way a PATH search over the dirs listed in the PATH env var
 * seeded from /etc/profile or an explicit path only two commands live
 * in the kernel image itself sh which is already running and exec
 * because a running program loading another one over its own memory
 * tends to go poorly
 */
#include <stdio.h>
#include <string.h>
#include "pslinux.h"

#define MAXARGS 8
#define LINELEN 128
#define HISTLEN 8

static char hist[HISTLEN][LINELEN];
static int hist_count;

/* readline */

static int sh_readline(char *buf, int max)
{
	int len = 0, hi = hist_count;

	for (;;) {
		int k = kbd_getch();

		if (k == KEY_ENTER) {
			buf[len] = 0;
			con_putc('\n');
			return len;
		}
		if (k == KEY_BS) {
			if (len > 0) {
				len--;
				con_putc('\b');
			}
			continue;
		}
		if (k == KEY_UP || k == KEY_DOWN) {
			if (!hist_count)
				continue;
			if (k == KEY_UP && hi > 0)
				hi--;
			else if (k == KEY_DOWN && hi < hist_count)
				hi++;
			while (len > 0) {
				con_putc('\b');
				len--;
			}
			if (hi < hist_count) {
				strcpy(buf, hist[hi % HISTLEN]);
				len = strlen(buf);
				con_write(buf);
			}
			continue;
		}
		if (k >= 32 && k < 127 && len < max - 1) {
			buf[len++] = (char)k;
			con_putc(k);
		}
	}
}

/* helpers */

static int ieq(const char *a, const char *b)
{
	while (*a && *b) {
		char ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a;
		char cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;

		if (ca != cb)
			return 0;
		a++;
		b++;
	}
	return !*a && !*b;
}

/* parse a profile style file hash comments get skipped and key value
 * lines go into the kernel environment PATH is the one the shell
 * actually cares about */
static int profile_load(const char *file)
{
	static char buf[2048];
	int ino = vfs_resolve(file, kernel_cwd);
	int n, i = 0;

	if (ino < 0)
		return -1;
	n = vfs_read(ino, buf, sizeof(buf) - 1);
	if (n < 0)
		return -1;
	buf[n] = 0;

	while (i < n) {
		char *line = buf + i, *eq;

		while (i < n && buf[i] != '\n')
			i++;
		buf[i++] = 0;
		while (*line == ' ' || *line == '\t')
			line++;
		if (!*line || *line == '#')
			continue;
		eq = strchr(line, '=');
		if (eq) {
			*eq = 0;
			k_setenv(line, eq + 1);
		}
	}
	return 0;
}

/* find a name in one directory exact match first then case
 * insensitive then case insensitive with .exe stuck on the end so
 * typing hello runs HELLO.EXE like its 1995 */
static int dir_lookup(int dir, const char *name)
{
	char withext[VFS_NAMELEN + 4];
	int ino;

	if (dir < 0 || vfs[dir].type != I_DIR)
		return -1;
	for (ino = vfs[dir].child; ino >= 0; ino = vfs[ino].sibling)
		if (!strcmp(vfs[ino].name, name))
			return ino;
	for (ino = vfs[dir].child; ino >= 0; ino = vfs[ino].sibling)
		if (ieq(vfs[ino].name, name))
			return ino;
	snprintf(withext, sizeof(withext), "%s.exe", name);
	for (ino = vfs[dir].child; ino >= 0; ino = vfs[ino].sibling)
		if (ieq(vfs[ino].name, withext))
			return ino;
	return -1;
}

static int path_lookup(const char *name)
{
	const char *path = k_getenv("PATH");
	int ino;

	if (strchr(name, '/'))
		return vfs_resolve(name, kernel_cwd);
	if (!path)
		path = "/bin";
	while (*path) {
		char dir[32];
		int len = 0;

		while (path[len] && path[len] != ':')
			len++;
		if (len > 0 && len < (int)sizeof(dir)) {
			memcpy(dir, path, len);
			dir[len] = 0;
			ino = dir_lookup(vfs_resolve(dir, 0), name);
			if (ino >= 0)
				return ino;
		}
		path += len;
		while (*path == ':')
			path++;
	}
	return -1;
}

static void run_ino(int ino, int argc, char **argv)
{
	if (vfs[ino].type == I_BIN && vfs[ino].exec) {
		vfs[ino].exec(argc, argv);      /* kernel builtin so sh or exec */
		return;
	}
	if (vfs[ino].type == I_CD || vfs[ino].type == I_BIN ||
	    vfs[ino].type == I_FILE) {
		exec_run(ino, argc, (const char **)argv);
		return;
	}
	con_printf("sh: %s: Permission denied\n", argv[0]);
}

/* kernel builtins the only two commands that cant be external programs */

static void cmd_sh(int argc, char **argv)
{
	(void)argc; (void)argv;
	con_write("sh: already running on tty0\n");
}

static void cmd_exec(int argc, char **argv)
{
	int ino;

	if (argc < 2) {
		con_write("usage: exec PROG [ARGS]  (searched in PATH)\n");
		return;
	}
	ino = path_lookup(argv[1]);
	if (ino < 0) {
		con_printf("exec: %s: not found (try mount/eject)\n",
			   argv[1]);
		return;
	}
	run_ino(ino, argc - 1, argv + 1);
}

static void register_bins(void)
{
	static const struct {
		const char *path;
		void (*fn)(int, char **);
	} builtins[] = {
		{ "/bin/sh",   cmd_sh },
		{ "/bin/exec", cmd_exec },
	};
	unsigned i;

	for (i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++) {
		int ino = vfs_create(builtins[i].path, 0, I_BIN);

		if (ino >= 0) {
			char txt[80];
			int n = snprintf(txt, sizeof(txt),
					 "#!kernel-builtin\n"
					 "# entry 0x%08x in kernel text\n",
					 (unsigned)builtins[i].fn);

			vfs_write(ino, txt, n);
			vfs[ino].exec = builtins[i].fn;
		}
	}
}

/* the dispatcher */

static void dispatch(char *line)
{
	char *argv[MAXARGS + 1];
	int argc = 0, gt = -1, append = 0, i, ino;
	char *p = line;

	while (*p && argc < MAXARGS) {
		while (*p == ' ')
			*p++ = 0;
		if (!*p)
			break;
		argv[argc++] = p;
		while (*p && *p != ' ')
			p++;
	}
	if (!argc)
		return;
	argv[argc] = 0;

	/* redirection support capture the commands console output */
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], ">") || !strcmp(argv[i], ">>")) {
			gt = i;
			append = argv[i][1] == '>';
			break;
		}
	}
	if (gt > 0 && gt + 1 >= argc) {
		con_write("sh: bad redirection\n");
		return;
	}
	if (gt > 0) {
		argv[gt] = 0;
		argc = gt;
	}

	/* everything is a program resolve through PATH or an explicit path */
	ino = path_lookup(argv[0]);
	if (ino < 0) {
		con_printf("sh: %s: command not found\n", argv[0]);
		return;
	}
	if (gt > 0) {
		static char buf[8192];
		int n, dst;

		con_redirect(buf, sizeof(buf));
		run_ino(ino, argc, argv);
		n = con_redirect_end();

		dst = vfs_resolve(argv[gt + 1], kernel_cwd);
		if (dst < 0)
			dst = vfs_create(argv[gt + 1], kernel_cwd, I_FILE);
		if (dst < 0 || (append ? vfs_append(dst, buf, n)
				       : vfs_write(dst, buf, n)) < 0)
			con_write("sh: write failed: "
				  "No space left on device?\n");
		return;
	}
	run_ino(ino, argc, argv);
}

/* main loop */

void shell_run(void)
{
	static char line[LINELEN];
	char path[64];

	register_bins();
	k_setenv("PATH", "/bin:/mnt/cdrom");    /* fallback in case the profile is gone */
	profile_load("/etc/profile");

	/* init hands the console to the shell and waits like a real init
	 * waiting on its child the shell is the active task from here */
	task_state(current_pid, 'S');
	current_pid = task_spawn("sh", 0);

	for (;;) {
		vfs_abspath(kernel_cwd, path, sizeof(path));
		con_setattr(ATTR(C_LGREEN, C_BLACK));
		con_write("root@psx");
		con_setattr(ATTR_NORM);
		con_putc(':');
		con_setattr(ATTR(C_LBLUE, C_BLACK));
		con_write(!strcmp(path, "/root") ? "~" : path);
		con_setattr(ATTR_NORM);
		con_write("# ");

		if (sh_readline(line, sizeof(line)) > 0) {
			if (hist_count == 0 ||
			    strcmp(hist[(hist_count - 1) % HISTLEN], line)) {
				strcpy(hist[hist_count % HISTLEN], line);
				hist_count++;
			}
			dispatch(line);
		}
	}
}
