/*
 * a small ramfs with /proc and /dev shaped like linux if you
 * squint
 *
 * file data lives in a static bump arena no sdk malloc because execd
 * programs happily re InitHeap the shared allocator so the kernel
 * keeps anything it wants to survive exec in its own static memory
 */
#include <stdio.h>
#include <string.h>
#include "pslinux.h"

struct inode vfs[VFS_NINODES];

/* working directory kernel owned so shell and execd programs share
 * it every relative path through the kapi resolves against it */
int kernel_cwd;

#define ARENA_SIZE (448 * 1024)
static char arena[ARENA_SIZE];
static int  arena_used;

int vfs_used_bytes(void)
{
	return arena_used;
}

int vfs_capacity(void)
{
	return ARENA_SIZE;
}

static char *arena_alloc(int n)
{
	char *p;

	n = (n + 3) & ~3;
	if (arena_used + n > ARENA_SIZE)
		return 0;
	p = arena + arena_used;
	arena_used += n;
	return p;
}

/* inode helpers */

static int inode_alloc(const char *name, int type, int parent)
{
	int i;

	for (i = 1; i < VFS_NINODES; i++) {
		if (vfs[i].type == I_FREE) {
			memset(&vfs[i], 0, sizeof(vfs[i]));
			strncpy(vfs[i].name, name, VFS_NAMELEN - 1);
			vfs[i].type = type;
			vfs[i].parent = parent;
			vfs[i].child = vfs[i].sibling = -1;
			if (parent >= 0) {
				vfs[i].sibling = vfs[parent].child;
				vfs[parent].child = i;
			}
			return i;
		}
	}
	return -1;
}

static int dir_find(int dir, const char *name, int len)
{
	int c;

	for (c = vfs[dir].child; c >= 0; c = vfs[c].sibling) {
		if ((int)strlen(vfs[c].name) == len &&
		    !strncmp(vfs[c].name, name, len))
			return c;
	}
	return -1;
}

/* resolve a path or with parent_out set resolve up to the last
 * component and hand that back via last so create can use it */
static int resolve(const char *path, int cwd, int *parent_out,
		   const char **last)
{
	int cur = (*path == '/') ? 0 : cwd;

	while (*path == '/')
		path++;

	while (*path) {
		const char *seg = path;
		int len;

		while (*path && *path != '/')
			path++;
		len = path - seg;
		while (*path == '/')
			path++;

		if (len == 1 && seg[0] == '.')
			continue;
		if (len == 2 && seg[0] == '.' && seg[1] == '.') {
			if (vfs[cur].parent >= 0)
				cur = vfs[cur].parent;
			continue;
		}

		if (parent_out && !*path) {     /* thats the last component */
			*parent_out = cur;
			*last = seg;
			return dir_find(cur, seg, len);
		}
		if (vfs[cur].type != I_DIR)
			return -1;
		cur = dir_find(cur, seg, len);
		if (cur < 0)
			return -1;
	}
	if (parent_out) {
		*parent_out = -1;
		*last = 0;
	}
	return cur;
}

int vfs_resolve(const char *path, int cwd)
{
	return resolve(path, cwd, 0, 0);
}

int vfs_create(const char *path, int cwd, int type)
{
	int parent, ino;
	const char *last;
	char name[VFS_NAMELEN];
	int len;

	ino = resolve(path, cwd, &parent, &last);
	if (ino >= 0)
		return vfs[ino].type == type ? ino : -1;
	if (parent < 0 || !last || vfs[parent].type != I_DIR)
		return -1;

	len = strlen(last);
	if (len >= VFS_NAMELEN)
		len = VFS_NAMELEN - 1;
	memcpy(name, last, len);
	name[len] = 0;
	return inode_alloc(name, type, parent);
}

int vfs_mkdir(const char *path, int cwd)
{
	if (resolve(path, cwd, 0, 0) >= 0)
		return -1;
	return vfs_create(path, cwd, I_DIR);
}

int vfs_unlink(int ino)
{
	int p, c;

	if (ino <= 0 || vfs[ino].type == I_FREE)
		return -1;
	if (vfs[ino].type == I_DIR && vfs[ino].child >= 0)
		return -1;                      /* dir still has stuff in it */

	p = vfs[ino].parent;
	if (vfs[p].child == ino) {
		vfs[p].child = vfs[ino].sibling;
	} else {
		for (c = vfs[p].child; c >= 0; c = vfs[c].sibling) {
			if (vfs[c].sibling == ino) {
				vfs[c].sibling = vfs[ino].sibling;
				break;
			}
		}
	}
	vfs[ino].type = I_FREE;
	return 0;
}

/* read and write */

int cd_read_bytes(uint32_t lba, int size, char *buf, int max);

int vfs_read(int ino, char *buf, int max)
{
	struct inode *n;

	if (ino < 0 || ino >= VFS_NINODES)
		return -1;
	n = &vfs[ino];

	switch (n->type) {
	case I_FILE:
	case I_BIN: {
		int len = n->size < max ? n->size : max;

		if (len > 0)
			memcpy(buf, n->data, len);
		return len < 0 ? 0 : len;
	}
	case I_PROC:
		return n->gen ? n->gen(buf, max) : 0;
	case I_DEV:
		if (!strcmp(n->name, "zero")) {
			memset(buf, 0, max);
			return max;
		}
		return 0;                       /* null console and the rest */
	case I_CD:
		return cd_read_bytes(n->lba, n->size, buf, max);
	default:
		return -1;
	}
}

int vfs_write(int ino, const char *buf, int len)
{
	struct inode *n;

	if (ino < 0 || ino >= VFS_NINODES)
		return -1;
	n = &vfs[ino];

	if (n->type == I_DEV)
		return len;                     /* /dev/null eats it and says thanks */
	if (n->type != I_FILE && n->type != I_BIN)
		return -1;

	if (len > n->cap) {
		int cap = 256;

		while (cap < len)
			cap *= 2;
		n->data = arena_alloc(cap);     /* old chunk just leaks its fine */
		if (!n->data) {
			n->cap = n->size = 0;
			return -1;
		}
		n->cap = cap;
	}
	memcpy(n->data, buf, len);
	n->size = len;
	return len;
}

/* give an inode an exact size data buffer with no pow2 rounding used
 * by bin_install so command binaries dont waste arena space */
char *vfs_reserve(int ino, int size)
{
	struct inode *n;

	if (ino < 0 || ino >= VFS_NINODES || size < 0)
		return 0;
	n = &vfs[ino];
	if (n->type != I_FILE && n->type != I_BIN)
		return 0;
	n->data = arena_alloc(size);
	if (!n->data) {
		n->cap = n->size = 0;
		return 0;
	}
	n->cap = size;
	n->size = 0;
	return n->data;
}

int vfs_append(int ino, const char *buf, int len)
{
	struct inode *n = &vfs[ino];

	if (n->type == I_DEV)
		return len;
	if (n->type != I_FILE && n->type != I_BIN)
		return -1;

	if (n->size + len > n->cap) {
		int cap = 256;
		char *nd;

		while (cap < n->size + len)
			cap *= 2;
		nd = arena_alloc(cap);
		if (!nd)
			return -1;
		if (n->size > 0)
			memcpy(nd, n->data, n->size);
		n->data = nd;
		n->cap = cap;
	}
	memcpy(n->data + n->size, buf, len);
	n->size += len;
	return len;
}

void vfs_abspath(int ino, char *out, int max)
{
	char tmp[128];
	int len = 0;

	if (ino == 0) {
		strncpy(out, "/", max);
		return;
	}
	tmp[0] = 0;
	while (ino > 0) {
		char seg[VFS_NAMELEN + 1];

		snprintf(seg, sizeof(seg), "/%s", vfs[ino].name);
		memmove(tmp + strlen(seg), tmp, len + 1);
		memcpy(tmp, seg, strlen(seg));
		len += strlen(seg);
		ino = vfs[ino].parent;
	}
	strncpy(out, tmp, max - 1);
	out[max - 1] = 0;
}

/* the /proc generators */

static int gen_version(char *buf, int max)
{
	struct utsname u;

	k_uname(&u);
	return snprintf(buf, max,
		"%s version %s (root@%s) (gcc version %s) %s\n",
		u.sysname, u.release, u.nodename, __VERSION__, u.version);
}

static int gen_cpuinfo(char *buf, int max)
{
	uint32_t bogo = boot_lpj * vblank_hz / 5000;    /* times 100 */

	return snprintf(buf, max,
		"system type\t\t: Sony PlayStation\n"
		"processor\t\t: 0\n"
		"cpu model\t\t: MIPS R3000A\n"
		"prid\t\t\t: %08x\n"
		"BogoMIPS\t\t: %u.%02u\n"
		"cop2 GTE\t\t: yes\n"
		"FPU\t\t\t: no\n"
		"tlb_entries\t\t: 0\n"
		"hardware watchpoint\t: no\n",
		boot_prid, bogo / 100, bogo % 100);
}

static int gen_meminfo(char *buf, int max)
{
	extern uint8_t _end[];
	int total = ram_size / 1024;
	int kernel_k = ((uint32_t)_end - 0x80010000u) / 1024;
	int used = vfs_used_bytes() / 1024;

	return snprintf(buf, max,
		"MemTotal:      %4d kB\n"
		"MemFree:       %4d kB\n"
		"KernelCode:    %4d kB\n"
		"RamfsUsed:     %4d kB\n"
		"VramTotal:     1024 kB\n"
		"VramUsed:      %4d kB\n"
		"ScratchPad:       1 kB\n",
		total, total - 64 - kernel_k - used, kernel_k, used,
		gfx_vram_used() / 1024);
}

static int gen_uptime(char *buf, int max)
{
	uint32_t j = jiffies, i = idle_jiffies;

	return snprintf(buf, max, "%u.%02u %u.%02u\n",
			j / vblank_hz, (j % vblank_hz) * 100 / vblank_hz,
			i / vblank_hz, (i % vblank_hz) * 100 / vblank_hz);
}

static int gen_loadavg(char *buf, int max)
{
	int i, ntasks = 0;

	for (i = 0; i < TASK_MAX; i++)
		if (tasks[i].pid)
			ntasks++;
	return snprintf(buf, max, "%u.%02u %u.%02u %u.%02u %d/%d %d\n",
			LOAD_INT(avenrun[0]), LOAD_FRAC(avenrun[0]),
			LOAD_INT(avenrun[1]), LOAD_FRAC(avenrun[1]),
			LOAD_INT(avenrun[2]), LOAD_FRAC(avenrun[2]),
			nr_running(), ntasks, task_last_pid());
}

static int gen_mounts(char *buf, int max)
{
	int n = snprintf(buf, max,
		"ramfs / ramfs rw 0 0\n"
		"proc /proc proc rw 0 0\n");

	if (vfs_resolve("/mnt/cdrom", 0) >= 0 &&
	    vfs[vfs_resolve("/mnt/cdrom", 0)].child >= 0)
		n += snprintf(buf + n, max - n,
			      "/dev/cdrom /mnt/cdrom iso9660 ro 0 0\n");
	return n;
}

static int gen_filesystems(char *buf, int max)
{
	return snprintf(buf, max,
		"nodev\tramfs\nnodev\tproc\n\tiso9660\n");
}

/* init */

static void mkfile(const char *path, const char *content)
{
	int ino = vfs_create(path, 0, I_FILE);

	if (ino >= 0)
		vfs_write(ino, content, strlen(content));
}

static void mkproc(const char *name, int (*gen)(char *, int))
{
	char path[32];
	int ino;

	snprintf(path, sizeof(path), "/proc/%s", name);
	ino = vfs_create(path, 0, I_PROC);
	if (ino >= 0)
		vfs[ino].gen = gen;
}

void vfs_init(void)
{
	static const char *dirs[] = {
		"/bin", "/dev", "/etc", "/mnt", "/mnt/cdrom", "/proc",
		"/root", "/tmp", "/usr", "/usr/bin", "/usr/src",
	};
	unsigned i;

	memset(vfs, 0, sizeof(vfs));
	/* inode 0 is the root */
	vfs[0].type = I_DIR;
	strcpy(vfs[0].name, "/");
	vfs[0].parent = -1;
	vfs[0].child = vfs[0].sibling = -1;

	for (i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++)
		vfs_mkdir(dirs[i], 0);

	vfs_create("/dev/null", 0, I_DEV);
	vfs_create("/dev/zero", 0, I_DEV);
	vfs_create("/dev/console", 0, I_DEV);
	vfs_create("/dev/tty0", 0, I_DEV);
	vfs_create("/dev/cdrom", 0, I_DEV);

	mkproc("version", gen_version);
	mkproc("cpuinfo", gen_cpuinfo);
	mkproc("meminfo", gen_meminfo);
	mkproc("uptime", gen_uptime);
	mkproc("loadavg", gen_loadavg);
	mkproc("mounts", gen_mounts);
	mkproc("filesystems", gen_filesystems);

	mkfile("/etc/hostname", "psx\n");
	mkfile("/etc/profile",
	       "# /etc/profile - sourced by /bin/sh at login.\n"
	       "# PATH lists the directories searched for commands;\n"
	       "# edit with nano, then run 'source /etc/profile'.\n"
	       "PATH=/bin:/usr/bin:/mnt/cdrom\n");
	mkfile("/etc/passwd", "root:x:0:0:root:/root:/bin/sh\n");
	mkfile("/etc/os-release",
	       "NAME=\"PSLinux\"\n"
	       "PRETTY_NAME=\"PSLinux 1.0 (playstation)\"\n"
	       "ID=pslinux\nVERSION_ID=1.0\n");
	mkfile("/etc/motd",
	       "\n"
	       "Welcome to PSLinux 1.0 (Sony PlayStation, R3000A)\n"
	       "\n"
	       " * Write programs on your PC with the PSLinux SDK,\n"
	       "   burn them to a disc, 'eject', then run them by name.\n"
	       " * Commands are found via PATH - see /etc/profile.\n"
	       " * Type 'help' for the command list.\n"
	       "\n");
	{
		char readme[80];

		snprintf(readme, sizeof(readme),
			 "This machine has %u MB of RAM and no MMU.\n"
			 "Be gentle with it.\n", ram_size >> 20);
		mkfile("/root/README", readme);
	}
}
