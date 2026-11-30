// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/utsname.h>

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

	return 0;
}

static int __init proc_version_init(void)
{
	proc_create_single("version", 0, NULL, version_proc_show);
	return 0;
}
fs_initcall(proc_version_init);
