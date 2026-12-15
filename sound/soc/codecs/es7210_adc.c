// SPDX-License-Identifier: GPL-2.0-only
/* ES7210 ADC, TB-J716F
 * Copyright (C) 2014 Everest Semiconductor Co., Ltd
 * Original author: yangxiaohua(yangxiaohua@everest-semi.com)
 * Power, capture and restore sequences from J716F 4.19.157-perf+.
 */
/* Keep the ASoC type definitions visible to genksyms for vendor PM users. */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/delay.h>
#include <linux/pm.h>
#include <linux/i2c.h>
#include <linux/slab.h>
#include <linux/stddef.h>
#include <sound/core.h>
#include <sound/pcm.h>
#include <sound/pcm_params.h>
#include <sound/tlv.h>
#include <sound/soc.h>
#include <sound/initval.h>
#include <linux/gpio.h>
#include <linux/of_gpio.h>
#include <linux/mutex.h>
#include <linux/types.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#if IS_REACHABLE(CONFIG_SND_SOC_AS33970)
extern int as33970_probe_status(void);
#endif

/* The vendor machine driver has no device argument for capture control. */
static DEFINE_MUTEX(es7210_lock);
static struct i2c_client *adc;

struct es7210_reg {
	u8 reg, val, delay_ms;
};

static const struct es7210_reg init_seq[] = {
	{0x00, 0xff, 50}, {0x00, 0x32}, {0x0d, 0x09},
	{0x09, 0x30}, {0x0a, 0x30}, {0x23, 0x2a}, {0x22, 0x0a},
	{0x21, 0x2a}, {0x20, 0x0a}, {0x08, 0x14}, {0x11, 0x60},
	{0x12, 0x01}, {0x40, 0xc3}, {0x41, 0x70}, {0x42, 0x70},
	{0x1b, 0xb9}, {0x1c, 0xb9}, {0x1d, 0xb9}, {0x1e, 0xb9},
	{0x43, 0x10}, {0x44, 0x10}, {0x45, 0x10}, {0x46, 0x10},
	{0x47, 0x08}, {0x48, 0x08}, {0x49, 0x08}, {0x4a, 0x08},
	{0x07, 0x20}, {0x02, 0x01}, {0x08, 0x16}, {0x06, 0x00},
	{0x4b, 0x0f}, {0x4c, 0x0f}, {0x00, 0x71}, {0x00, 0x41},
};

static const struct es7210_reg mute_seq[] = {
	{0x14, 3}, {0x15, 3}, {0x06, 0},
};
static const struct es7210_reg on_seq[] = {
	{0x01, 0x20}, {0x40, 0x42}, {0x0b, 0x02, 10},
	{0x4b, 0}, {0x4c, 0}, {0x14, 0}, {0x15, 0},
};
static const struct es7210_reg off_seq[] = {
	{0x4b, 0xff}, {0x4c, 0xff}, {0x0b, 0xd0},
	{0x40, 0x80}, {0x01, 0x7f}, {0x06, 7},
};

static int es7210_write(struct i2c_client *client,
			const struct es7210_reg *seq, size_t count)
{
	int ret;

	if (!client)
		return -ENODEV;
	while (count--) {
		u8 data[] = {seq->reg, seq->val};

		ret = i2c_master_send(client, data, 2);
		if (ret != 2)
			return ret < 0 ? ret : -EIO;
		if (seq->delay_ms)
			msleep(seq->delay_ms);
		seq++;
	}
	return 0;
}

int es7210_adc_ctl(int enable)
{
	int ret;

	mutex_lock(&es7210_lock);
	ret = es7210_write(adc, mute_seq, ARRAY_SIZE(mute_seq));
	if (!ret && enable)
		ret = es7210_write(adc, on_seq, ARRAY_SIZE(on_seq));
	else if (!ret)
		ret = es7210_write(adc, off_seq, ARRAY_SIZE(off_seq));
	mutex_unlock(&es7210_lock);
	return ret;
}
EXPORT_SYMBOL(es7210_adc_ctl);

int es7210_suspend(struct device *dev)
{
	return es7210_adc_ctl(0);
}
EXPORT_SYMBOL(es7210_suspend);

int es7210_resume(struct device *dev)
{
	int ret;

	mutex_lock(&es7210_lock);
	ret = es7210_write(adc, init_seq, ARRAY_SIZE(init_seq));
	mutex_unlock(&es7210_lock);
	return ret;
}
EXPORT_SYMBOL(es7210_resume);

static void es7210_disable(void *supply)
{
	regulator_disable(supply);
}

static int es7210_power(struct device *dev, const char *id, int uv)
{
	struct regulator *supply;
	int ret;

	supply = devm_regulator_get(dev, id);
	if (IS_ERR(supply))
		return PTR_ERR(supply);
	if (uv) {
		ret = regulator_set_voltage(supply, uv, uv);
		if (ret)
			return ret;
	}
	ret = regulator_enable(supply);
	if (ret)
		return ret;
	return devm_add_action_or_reset(dev, es7210_disable, supply);
}

static int es7210_i2c_probe(struct i2c_client *client,
			    const struct i2c_device_id *id)
{
	struct device *dev = &client->dev;
	int ret;

#if IS_REACHABLE(CONFIG_SND_SOC_AS33970)
	if (!as33970_probe_status())
		return -EPROBE_DEFER;
#endif
	if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C))
		return -EOPNOTSUPP;
	if (of_find_property(dev->of_node, "vd-supply", NULL)) {
		ret = es7210_power(dev, "vd", 3300000);
		if (ret)
			return ret;
	}
	if (of_find_property(dev->of_node, "vp-supply", NULL)) {
		ret = es7210_power(dev, "vp", 0);
		if (ret)
			return ret;
	}
	mutex_lock(&es7210_lock);
	ret = adc ? -EBUSY : es7210_write(client, init_seq, ARRAY_SIZE(init_seq));
	if (!ret)
		adc = client;
	mutex_unlock(&es7210_lock);
	return ret;
}

static int es7210_i2c_remove(struct i2c_client *client)
{
	mutex_lock(&es7210_lock);
	if (adc == client)
		adc = NULL;
	mutex_unlock(&es7210_lock);
	return 0;
}

static const struct i2c_device_id es7210_id[] = {
	{ "es7210", 0 }, {}
};
MODULE_DEVICE_TABLE(i2c, es7210_id);
static const struct of_device_id es7210_of_match[] = {
	{ .compatible = "es7210" }, {}
};
MODULE_DEVICE_TABLE(of, es7210_of_match);
static const struct dev_pm_ops es7210_pm_ops = {
	.suspend = es7210_suspend,
	.resume = es7210_resume,
};
static struct i2c_driver es7210_i2c_driver = {
	.driver = {
		.name = "es7210",
		.of_match_table = es7210_of_match,
		.pm = &es7210_pm_ops,
	},
	.id_table = es7210_id,
	.probe = es7210_i2c_probe,
	.remove = es7210_i2c_remove,
};
module_i2c_driver(es7210_i2c_driver);
MODULE_LICENSE("GPL v2");
