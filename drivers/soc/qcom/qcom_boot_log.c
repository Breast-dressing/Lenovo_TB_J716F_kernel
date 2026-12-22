// SPDX-License-Identifier: GPL-2.0-only
/*
 * Qualcomm bootloader log support.
 *
 * Exposes the reserved bootloader log region described by the
 * "debug,bootlog" node through /proc/bootlog.  The 4.19 J716F vendor
 * kernel uses this region for the ABL log; keep it out of ramoops and
 * read it back from the running kernel.
 */

#include <linux/device.h>
#include <linux/fs.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_reserved_mem.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

struct qcom_boot_log {
	void __iomem *base;
	size_t size;
	u32 second_log_offset;
	struct proc_dir_entry *proc;
};

static ssize_t qcom_boot_log_read(struct file *file, char __user *buf,
				  size_t count, loff_t *ppos)
{
	struct qcom_boot_log *bl = pde_data(file_inode(file));
	size_t left;

	if (*ppos >= bl->size)
		return 0;

	left = bl->size - *ppos;
	if (count > left)
		count = left;

	if (copy_to_user(buf, (void *)((char __iomem *)bl->base + *ppos), count))
		return -EFAULT;

	*ppos += count;
	return count;
}

static const struct proc_ops qcom_boot_log_proc_ops = {
	.proc_read = qcom_boot_log_read,
	.proc_lseek = default_llseek,
};

static int qcom_boot_log_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *rmem_np;
	struct reserved_mem *rmem;
	struct qcom_boot_log *bl;

	rmem_np = of_parse_phandle(dev->of_node, "linux,contiguous-region", 0);
	if (!rmem_np)
		return dev_err_probe(dev, -ENODEV,
				     "missing linux,contiguous-region\n");

	rmem = of_reserved_mem_lookup(rmem_np);
	of_node_put(rmem_np);
	if (!rmem)
		return dev_err_probe(dev, -ENODEV, "reserved memory not found\n");

	bl = devm_kzalloc(dev, sizeof(*bl), GFP_KERNEL);
	if (!bl)
		return -ENOMEM;

	bl->size = rmem->size;
	bl->base = memremap(rmem->base, rmem->size, MEMREMAP_WB);
	if (!bl->base)
		return dev_err_probe(dev, -ENOMEM, "failed to map boot log\n");

	of_property_read_u32(dev->of_node, "second_log_offset",
			     &bl->second_log_offset);

	bl->proc = proc_create_data("bootlog", 0444, NULL,
				    &qcom_boot_log_proc_ops, bl);
	if (!bl->proc) {
		memunmap(bl->base);
		return dev_err_probe(dev, -ENOMEM,
				     "failed to create /proc/bootlog\n");
	}

	platform_set_drvdata(pdev, bl);
	dev_info(dev, "boot log at %pa size %zu, second offset 0x%x\n",
		 &rmem->base, (size_t)rmem->size, bl->second_log_offset);
	return 0;
}

static void qcom_boot_log_remove(struct platform_device *pdev)
{
	struct qcom_boot_log *bl = platform_get_drvdata(pdev);

	proc_remove(bl->proc);
	memunmap(bl->base);
}

static const struct of_device_id qcom_boot_log_of_match[] = {
	{ .compatible = "debug,bootlog" },
	{ }
};
MODULE_DEVICE_TABLE(of, qcom_boot_log_of_match);

static struct platform_driver qcom_boot_log_driver = {
	.probe = qcom_boot_log_probe,
	.remove = qcom_boot_log_remove,
	.driver = {
		.name = "qcom_boot_log",
		.of_match_table = qcom_boot_log_of_match,
	},
};
module_platform_driver(qcom_boot_log_driver);

MODULE_DESCRIPTION("Qualcomm bootloader log support");
MODULE_LICENSE("GPL v2");
