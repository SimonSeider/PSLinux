/*
 * cdrom mounting the disc swap dance and the ps exe loader
 *
 * the kernel boots off its own disc and lives entirely in ram below
 * 0x80100000 so the disc in the drive only matters while reading
 * eject lets the user swap in a program disc mount rescans the
 * iso9660 root dir into /mnt/cdrom and exec_run streams a ps exe
 * into program memory and jumps at it hoping for the best
 */
#include <stdio.h>
#include <string.h>
#include <psxapi.h>
#include <psxcd.h>
#include "pslinux.h"

#define PROG_BASE  0x80100000u
#define PROG_LIMIT 0x801fc000u   /* the kernel stack lives above here */
#define PROG_SP    0x801fbff0u

long exec_call(uint32_t pc, uint32_t gp, uint32_t sp,
	       int argc, const char **argv);
void gfx_reinit(void);
void kernel_heap_init(void);

static int cd_ok;

void cd_init(void)
{
	printk("cdrom: initializing drive\n");
	cd_ok = CdInit();
	if (!cd_ok)
		printk("cdrom: no disc or drive init failed\n");
}

/* read up to max bytes of a file starting at cd sector lba */
int cd_read_bytes(uint32_t lba, int size, char *buf, int max)
{
	static char sec[2048];
	int want = size < max ? size : max;
	int done = 0;

	if (!cd_ok)
		return -1;

	while (done < want) {
		CdlLOC loc;
		int chunk = want - done;

		if (chunk > 2048)
			chunk = 2048;
		CdIntToPos(lba + done / 2048, &loc);
		if (!CdControl(CdlSetloc, &loc, 0))
			return -1;
		if (!CdRead(1, (uint32_t *)sec, CdlModeSpeed))
			return -1;
		if (CdReadSync(0, 0) < 0)
			return -1;
		memcpy(buf + done, sec, chunk);
		done += chunk;
	}
	return done;
}

static void unmount_all(void)
{
	int dir = vfs_resolve("/mnt/cdrom", 0);

	while (dir >= 0 && vfs[dir].child >= 0)
		vfs_unlink(vfs[dir].child);
}

int cd_mount(void)
{
	char label[16];
	CdlDIR *dir;
	CdlFILE file;
	int count = 0;

	if (!cd_ok) {
		cd_ok = CdInit();
		if (!cd_ok) {
			con_write("mount: no medium found on /dev/cdrom\n");
			return -1;
		}
	}

	unmount_all();

	if (CdGetVolumeLabel(label) < 0)
		strcpy(label, "NO_LABEL");
	printk("iso9660: mounting volume '%s' on /mnt/cdrom\n", label);

	dir = CdOpenDir("\\");
	if (!dir) {
		con_write("mount: cannot read directory\n");
		return -1;
	}
	while (CdReadDir(dir, &file)) {
		char path[48], *semi;
		int ino;

		if (file.name[0] == '.' || !file.name[0])
			continue;
		semi = strchr(file.name, ';');
		if (semi)
			*semi = 0;                  /* strip the iso version suffix */
		if (!file.name[0])
			continue;
		if (!strcmp(file.name, "BIN"))      /* commands already installed
						       into /bin at boot */
			continue;

		snprintf(path, sizeof(path), "/mnt/cdrom/%s", file.name);
		ino = vfs_create(path, 0, I_CD);
		if (ino >= 0) {
			vfs[ino].lba = CdPosToInt(&file.pos);
			vfs[ino].size = file.size;
			count++;
		}
	}
	CdCloseDir(dir);

	printk("iso9660: %d entries\n", count);
	return count;
}

/*
 * boot time command install every shell command is a ps exe in the
 * boot discs BIN dir built against the kapi copy each one into ramfs
 * under /bin so commands run from ram which is instant and they stay
 * around after the user swaps in a program disc
 */
int bin_install(void)
{
	CdlDIR *dir;
	CdlFILE f;
	int count = 0, bytes = 0, nano_ino = -1;

	if (!cd_ok)
		return -1;
	dir = CdOpenDir("\\BIN");
	if (!dir) {
		printk("bin: no BIN/ on the boot disc, /bin will be empty\n");
		return -1;
	}
	while (CdReadDir(dir, &f)) {
		char path[48], *p;
		char *dst;
		int ino;

		if (f.name[0] == '.' || !f.name[0])
			continue;
		p = strchr(f.name, ';');
		if (p)
			*p = 0;                     /* strip the iso version suffix */
		for (p = f.name; *p; p++)           /* LS.EXE becomes ls.exe */
			if (*p >= 'A' && *p <= 'Z')
				*p += 32;
		p = strstr(f.name, ".exe");
		if (p)
			*p = 0;                     /* and ls.exe becomes just ls */
		if (!f.name[0])
			continue;

		snprintf(path, sizeof(path), "/bin/%s", f.name);
		ino = vfs_create(path, 0, I_BIN);
		if (ino < 0)
			continue;
		dst = vfs_reserve(ino, (int)f.size);
		if (!dst || cd_read_bytes(CdPosToInt(&f.pos), (int)f.size,
					  dst, (int)f.size) != (int)f.size) {
			printk("bin: %s: install failed\n", path);
			vfs_unlink(ino);
			continue;
		}
		vfs[ino].size = (int)f.size;
		if (!strcmp(f.name, "nano"))
			nano_ino = ino;
		count++;
		bytes += (int)f.size;
	}
	CdCloseDir(dir);

	/* vi is secretly just nano a second dirent sharing the same bytes
	 * cap stays 0 so a future write reallocates instead of clobbering
	 * nano dont tell the vi people */
	if (nano_ino >= 0) {
		int vi = vfs_create("/bin/vi", 0, I_BIN);

		if (vi >= 0) {
			vfs[vi].data = vfs[nano_ino].data;
			vfs[vi].size = vfs[nano_ino].size;
			vfs[vi].cap = 0;
			count++;
		}
	}

	printk("bin: installed %d commands into /bin (%d kB)\n",
	       count, bytes / 1024);
	return count;
}

int cd_eject(void)
{
	con_write("Swap discs now: open the lid (or use your emulator's\n"
		  "Change Disc menu), insert a program disc, close the\n"
		  "lid, then press X.  Press SELECT to abort.\n");
	unmount_all();
	cd_ok = 0;

	/* wait for every button to be released then wait for x */
	while (kbd_buttons())
		gfx_frame();
	for (;;) {
		uint16_t b = kbd_buttons();

		if (b & 0x4000)             /* thats PAD_CROSS */
			break;
		if (b & 0x0001) {           /* thats PAD_SELECT */
			con_write("eject: aborted\n");
			return -1;
		}
		gfx_frame();
	}
	while (kbd_buttons())
		gfx_frame();

	return cd_mount();
}

struct psexe_header {
	char     magic[8];              /* the literal bytes PS-X EXE */
	uint32_t pad[2];
	uint32_t pc0, gp0;
	uint32_t t_addr, t_size;
	uint32_t d_addr, d_size;
	uint32_t b_addr, b_size;
	uint32_t s_addr, s_size;
};

int exec_run(int ino, int argc, const char **argv)
{
	static char sec[2048];
	struct psexe_header *h;
	int from_cd, pid, prev;
	long ret;

	if (ino < 0) {
		con_write("exec: not an executable\n");
		return -1;
	}
	from_cd = vfs[ino].type == I_CD;

	if (from_cd) {
		h = (struct psexe_header *)sec;
		if (cd_read_bytes(vfs[ino].lba, 2048, sec, 2048) != 2048) {
			con_write("exec: read error\n");
			return -1;
		}
	} else if ((vfs[ino].type == I_BIN || vfs[ino].type == I_FILE) &&
		   vfs[ino].data && vfs[ino].size > 2048) {
		/* a complete ps exe image living in ramfs either a /bin
		 * command installed at boot or some file somebody copied */
		h = (struct psexe_header *)vfs[ino].data;
	} else {
		con_write("exec: not an executable\n");
		return -1;
	}

	if (memcmp(h->magic, "PS-X EXE", 8)) {
		con_write("exec: not a PS-X EXE\n");
		return -1;
	}
	if (h->t_addr < PROG_BASE ||
	    h->t_addr + h->t_size > PROG_LIMIT ||
	    (!from_cd && h->t_size > (uint32_t)vfs[ino].size - 2048)) {
		con_printf("exec: load range %08x-%08x outside program\n"
			   "memory (%08x-%08x); relink with\n"
			   "-Ttext=0x80100000\n",
			   h->t_addr, h->t_addr + h->t_size,
			   PROG_BASE, PROG_LIMIT);
		return -1;
	}

	klog("exec: loading %s at %08x (%u bytes), entry %08x\n",
	     vfs[ino].name, h->t_addr, h->t_size, h->pc0);

	if (from_cd) {
		/* stream the text section right into program memory */
		CdlLOC loc;
		uint32_t nsect = (h->t_size + 2047) / 2048;

		CdIntToPos(vfs[ino].lba + 1, &loc);
		if (!CdControl(CdlSetloc, &loc, 0) ||
		    !CdRead(nsect, (uint32_t *)h->t_addr, CdlModeSpeed) ||
		    CdReadSync(0, 0) < 0) {
			con_write("exec: read error\n");
			return -1;
		}
	} else {
		/* ramfs lives in the kernel arena below PROG_BASE so a plain copy does it */
		memcpy((void *)h->t_addr, vfs[ino].data + 2048, h->t_size);
	}

	FlushCache();
	kapi_publish();

	/* the shell genuinely is waiting on its child while this runs */
	pid = task_spawn(vfs[ino].name, 0);
	prev = current_pid;
	current_pid = pid;
	task_state(prev, 'S');

	ret = exec_call(h->pc0, h->gp0, PROG_SP, argc, argv);

	task_exit(pid);
	current_pid = prev;
	task_state(prev, 'R');

	/* the program probably reinited the gpu the heap and the callbacks
	 * because of course it did take it all back */
	kernel_heap_init();
	gfx_reinit();
	kbd_init();
	kernel_time_init();
	cd_ok = 0;                      /* force a redetect on next access */
	CdInit();
	cd_ok = 1;

	klog("exec: %s exited with status %d\n", vfs[ino].name, (int)ret);
	return (int)ret;
}
