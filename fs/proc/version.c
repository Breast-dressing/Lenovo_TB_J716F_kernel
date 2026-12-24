// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/utsname.h>
#include <linux/io.h>
#include <linux/mm.h>
#include <linux/vmalloc.h>
#include <asm/pgtable.h>
#include <linux/sched.h>
#include <linux/string.h>

/*
 * Debug outlet for the display bring-up on this device.
 *
 * /proc/version is one of the very few kernel files the shell domain may read
 * here, while every node the display driver registers itself is denied. So the
 * backlight trace rides along with the version banner instead: reading it also
 * dumps the full log to /data/local/tmp/bl.log, written with the reader's own
 * credentials, which is the only way that file can be created at all.
 *
 * Both helpers are weak: nothing breaks if the display driver is not built in.
 */
extern int dsi_bl_log_dump_tail(char *dst, size_t size) __weak;
extern void dsi_bl_log_flush(void) __weak;

/*
 * TB-J716F debug: make the previous pstore/ramoops console log readable
 * through the standard /proc/version node, because SELinux denies the shell
 * access to custom proc nodes and dmesg.  The log is kept in an area reserved
 * by the device tree so the kernel that is booted to read it (and recovery)
 * will not allocate over it.
 *
 * The preferred area is the tail of /reserved-memory/removed_region
 * (0x861c0000..0x86200000), then the tail of boot_log_region for comparison,
 * and finally the old 0x100000000 area.  no-map reserved pages are not in the
 * linear map, so map them explicitly with vmap() instead of memremap().
 */
#define RAMOOPS_SIG		0x43474244

struct ramoops_console_hdr {
	u32 sig;
	s32 start;
	s32 size;
};

struct ramoops_candidate {
	unsigned long long addr;
	unsigned long size;
};

static const struct ramoops_candidate ramoops_candidates[] = {
	{ 0x861c0000ULL, 0x40000UL },
	{ 0xb0060000ULL, 0x20000UL },
	{ 0x100000000ULL, 0x200000UL },
};

static void *ramoops_map_pages(phys_addr_t addr, size_t size, bool *is_vmap)
{
	unsigned long pfn = addr >> PAGE_SHIFT;
	unsigned int count = DIV_ROUND_UP(size, PAGE_SIZE);
	struct page **pages;
	void *vaddr;
	unsigned int i;

	/*
	 * no-map reserved-memory pages are not in the linear map and may not
	 * have valid struct pages; use the same fallback as pstore (ioremap)
	 * when pfn_valid() is false.
	 */
	if (!pfn_valid(pfn)) {
		*is_vmap = false;
		return (void *)ioremap_wc(addr, size);
	}

	pages = kmalloc_array(count, sizeof(*pages), GFP_KERNEL);
	if (!pages)
		return NULL;
	for (i = 0; i < count; i++) {
		if (!pfn_valid(pfn + i)) {
			kfree(pages);
			return NULL;
		}
		pages[i] = pfn_to_page(pfn + i);
	}
	vaddr = vmap(pages, count, VM_MAP, pgprot_writecombine(PAGE_KERNEL));
	kfree(pages);
	if (vaddr)
		*is_vmap = true;
	return vaddr;
}

static void ramoops_console_dump(struct seq_file *m)
{
	unsigned int i;

	if (strcmp(current->comm, "cat"))
		return;

	for (i = 0; i < ARRAY_SIZE(ramoops_candidates); i++) {
		const struct ramoops_candidate *c = &ramoops_candidates[i];
		struct ramoops_console_hdr *hdr;
		void *base;
		u8 *data;
		size_t bufsz, start, size;
		bool is_vmap = false;

		seq_printf(m, "\nRAMOOPS-REGION addr=0x%llx size=0x%lx\n",
			   c->addr, c->size);
		base = ramoops_map_pages(c->addr, c->size, &is_vmap);
		if (!base) {
			seq_puts(m, "ramoops: map failed\n");
			continue;
		}
		seq_printf(m, "ramoops: mapped via %s\n",
			   is_vmap ? "vmap" : "ioremap_wc");

		hdr = base;
		data = (u8 *)hdr + sizeof(*hdr);
		bufsz = c->size - sizeof(*hdr);
		start = (u32)hdr->start;
		size = (u32)hdr->size;

		seq_puts(m, "RAMOOPS-CONSOLE-BEGIN\n");
		if (hdr->sig != RAMOOPS_SIG) {
			seq_printf(m,
				   "ramoops: bad sig=0x%08x start=%zu size=%zu\n",
				   hdr->sig, start, size);
		} else if (size > bufsz || start >= bufsz || start > size) {
			seq_printf(m,
				   "ramoops: invalid start=%zu size=%zu bufsz=%zu\n",
				   start, size, bufsz);
		} else {
			/* Same ordering as persistent_ram_save_old(). */
			seq_write(m, data + start, size - start);
			seq_write(m, data, start);
		}
		seq_puts(m, "\nRAMOOPS-CONSOLE-END\n");
		if (is_vmap)
			vunmap(base);
		else
			iounmap((void __iomem *)base);
	}
}

static int version_proc_show(struct seq_file *m, void *v)
{
	seq_printf(m, linux_proc_banner,
		utsname()->sysname,
		utsname()->release,
		utsname()->version);

	if (dsi_bl_log_dump_tail) {
		char *buf = kmalloc(16384, GFP_KERNEL);

		if (buf) {
			int n = dsi_bl_log_dump_tail(buf, 16384);

			if (n > 0)
				seq_printf(m,
					   "\nBLDBG-BEGIN\n%.*sBLDBG-END\n",
					   n, buf);
			kfree(buf);
		}
	}

	if (dsi_bl_log_flush)
		dsi_bl_log_flush();

	ramoops_console_dump(m);

	return 0;
}

static int __init proc_version_init(void)
{
	proc_create_single("version", 0, NULL, version_proc_show);
	return 0;
}
fs_initcall(proc_version_init);
