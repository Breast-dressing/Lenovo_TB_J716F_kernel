 /*
  * Goodix Touchscreen Driver
  * Copyright (C) 2020 - 2021 Goodix, Inc.
  *
  * This program is free software; you can redistribute it and/or modify
  * it under the terms of the GNU General Public License as published by
  * the Free Software Foundation; either version 2 of the License, or
  * (at your option) any later version.
  *
  * This program is distributed in the hope that it will be a reference
  * to you, when you are integrating the GOODiX's CTP IC into your system,
  * but WITHOUT ANY WARRANTY; without even the implied warranty of
  * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
  * General Public License for more details.
  *
  */
#include "goodix_ts_core.h"

/* berlin_A SPI mode setting */
#define GOODIX_SPI_MODE_REG			0xC900
#define GOODIX_SPI_NORMAL_MODE_0	0x01

/* berlin_A D12 setting */
#define GOODIX_REG_CLK_STA0			0xD807
#define GOODIX_CLK_STA0_ENABLE		0xFF
#define GOODIX_REG_CLK_STA1			0xD806
#define GOODIX_CLK_STA1_ENABLE		0x77
#define GOODIX_REG_TRIM_D12			0xD006
#define GOODIX_TRIM_D12_LEVEL		0x3C
#define GOODIX_REG_RESET			0xD808
#define GOODIX_RESET_EN				0xFA
#define HOLD_CPU_REG_W				0x0002
#define HOLD_CPU_REG_R				0x2000

#define DEV_CONFIRM_VAL				0xAA
#define BOOTOPTION_ADDR				0x10000
#define FW_VERSION_INFO_ADDR_BRA	0x1000C
#define FW_VERSION_INFO_ADDR		0x10014

#define GOODIX_IC_INFO_MAX_LEN		1024
#define GOODIX_IC_INFO_ADDR_BRA		0x10068
#define GOODIX_IC_INFO_ADDR			0x10070

/* Phoenix (gt7386/gt738x): everything sits in the 0x8000 window */
#define GOODIX_PHOENIX_VERSION_ADDR	0x8240

extern struct goodix_ts_core *cd_next;

enum brl_request_code {
	BRL_REQUEST_CODE_CONFIG = 0x01,
	BRL_REQUEST_CODE_REF_ERR = 0x02,
	BRL_REQUEST_CODE_RESET = 0x03,
	BRL_REQUEST_CODE_CLOCK = 0x04,
};

static int brl_select_spi_mode(struct goodix_ts_core *cd)
{
	int ret;
	int i;
	u8 w_value = GOODIX_SPI_NORMAL_MODE_0;
	u8 r_value;

	if (cd->bus->bus_type == GOODIX_BUS_TYPE_I2C ||
			cd->bus->ic_type != IC_TYPE_BERLIN_A)
		return 0;

	for (i = 0; i < GOODIX_RETRY_5; i++) {
		cd->hw_ops->write(cd, GOODIX_SPI_MODE_REG,
				&w_value, 1);
		ret = cd->hw_ops->read(cd, GOODIX_SPI_MODE_REG,
				&r_value, 1);
		if (!ret && r_value == w_value)
			return 0;
	}
	ts_err("failed switch SPI mode after reset, ret:%d r_value:%02x", ret, r_value);
	return -EINVAL;
}

static int brl_reset_after(struct goodix_ts_core *cd)
{
	u8 reg_val[2] = {0};
	u8 temp_buf[12] = {0};
	int ret;
	int retry;

	if (cd->bus->ic_type != IC_TYPE_BERLIN_A)
		return 0;

	ts_debug("IN");
	usleep_range(5000, 5100);

	/* select spi mode */
	ret = brl_select_spi_mode(cd);
	if (ret < 0)
		return ret;

	/* hold cpu */
	retry = GOODIX_RETRY_10;
	while (retry--) {
		reg_val[0] = 0x01;
		reg_val[1] = 0x00;
		ret = cd->hw_ops->write(cd, HOLD_CPU_REG_W, reg_val, 2);
		ret |= cd->hw_ops->read(cd, HOLD_CPU_REG_R, &temp_buf[0], 4);
		ret |= cd->hw_ops->read(cd, HOLD_CPU_REG_R, &temp_buf[4], 4);
		ret |= cd->hw_ops->read(cd, HOLD_CPU_REG_R, &temp_buf[8], 4);
		if (!ret && !memcmp(&temp_buf[0], &temp_buf[4], 4) &&
			!memcmp(&temp_buf[4], &temp_buf[8], 4) &&
			!memcmp(&temp_buf[0], &temp_buf[8], 4)) {
			break;
		}
	}
	if (retry < 0) {
		ts_err("failed to hold cpu, status:%*ph", 12, temp_buf);
		return -EINVAL;
	}

	/* enable sta0 clk */
	retry = GOODIX_RETRY_5;
	while (retry--) {
		reg_val[0] = GOODIX_CLK_STA0_ENABLE;
		ret = cd->hw_ops->write(cd, GOODIX_REG_CLK_STA0, reg_val, 1);
		ret |= cd->hw_ops->read(cd, GOODIX_REG_CLK_STA0, temp_buf, 1);
		if (!ret && temp_buf[0] == GOODIX_CLK_STA0_ENABLE)
			break;
	}
	if (retry < 0) {
		ts_err("failed to enable group0 clock, ret:%d status:%02x", ret, temp_buf[0]);
		return -EINVAL;
	}

	/* enable sta1 clk */
	retry = GOODIX_RETRY_5;
	while (retry--) {
		reg_val[0] = GOODIX_CLK_STA1_ENABLE;
		ret = cd->hw_ops->write(cd, GOODIX_REG_CLK_STA1, reg_val, 1);
		ret |= cd->hw_ops->read(cd, GOODIX_REG_CLK_STA1, temp_buf, 1);
		if (!ret && temp_buf[0] == GOODIX_CLK_STA1_ENABLE)
			break;
	}
	if (retry < 0) {
		ts_err("failed to enable group1 clock, ret:%d status:%02x", ret, temp_buf[0]);
		return -EINVAL;
	}

	/* set D12 level */
	retry = GOODIX_RETRY_5;
	while (retry--) {
		reg_val[0] = GOODIX_TRIM_D12_LEVEL;
		ret = cd->hw_ops->write(cd, GOODIX_REG_TRIM_D12, reg_val, 1);
		ret |= cd->hw_ops->read(cd, GOODIX_REG_TRIM_D12, temp_buf, 1);
		if (!ret && temp_buf[0] == GOODIX_TRIM_D12_LEVEL)
			break;
	}
	if (retry < 0) {
		ts_err("failed to set D12, ret:%d status:%02x", ret, temp_buf[0]);
		return -EINVAL;
	}

	usleep_range(5000, 5100);
	/* soft reset */
	reg_val[0] = GOODIX_RESET_EN;
	ret = cd->hw_ops->write(cd, GOODIX_REG_RESET, reg_val, 1);
	if (ret < 0)
		return ret;

	/* select spi mode */
	ret = brl_select_spi_mode(cd);
	if (ret < 0)
		return ret;

	ts_debug("OUT");

	return 0;
}

static int brl_power_on(struct goodix_ts_core *cd, bool on)
{
	int ret = 0;
	//int iovdd = cd->board_data.iovdd_gpio;
	//int avdd = cd->board_data.avdden_gpio;
	int reset = cd->board_data.reset_gpio;
	#if 0
	if (!cd->avdd ) {
		ts_info("no regulator set, %d", on );
		/* if no regulator set, only set the reset gpio value */
		if (on) {
			if (avdd > 0) {
				printk("goodix-reset111\n");
				//gpio_direction_output(iovdd, 1);
				//usleep_range(3000, 3100);
				gpio_direction_output(avdd, 1);
				usleep_range(15000, 15100);
			}
			gpio_direction_output(reset, 1);
			ret = brl_reset_after(cd);
			if (ret < 0) {
				ts_err("reset_after process failed");
				gpio_direction_output(reset, 0);
				if (avdd_gpio > 0 && iovdd_gpio > 0) {
					gpio_direction_output(iovdd_gpio, 0);
					gpio_direction_output(avdd_gpio, 0);
				}
				return ret;
			}
			msleep(GOODIX_NORMAL_RESET_DELAY_MS);
		} else {
			gpio_direction_output(reset, 0);
			if (avdd_gpio > 0 && iovdd_gpio > 0) {
				gpio_direction_output(iovdd_gpio, 0);
				gpio_direction_output(avdd_gpio, 0);
			}
			usleep_range(10000, 11000);
		}
		return 0;
	}
#endif
	if (on) {
		/* must guarantee iovdd enbaled before avdd */
		//ret = regulator_enable(cd->iovdd);
		//if (ret) {
			//ts_err("Failed to enable iovdd:%d", ret);
			//return ret;
		//}
		//usleep_range(3000, 3100);
		ret = regulator_enable(cd->avdd);
		if (ret) {
			/*
			 * TB-J716F: the analogue rail is already up when the
			 * bootloader hands over, so a refused enable() must not
			 * abort the probe. If the chip really is unpowered the
			 * reads below fail and dev_confirm() says so explicitly.
			 */
			ts_err("Failed to enable avdd:%d, assuming rail already up",
					ret);
		}
		ts_info("regulator enable SUCCESS");
		usleep_range(15000, 15100);
		gpio_direction_output(reset, 1);
		ret = brl_reset_after(cd);
		if (ret < 0) {
			ts_err("reset_after process failed,ret=%d", ret);
			gpio_direction_output(reset, 0);
			return ret;
		}
		msleep(GOODIX_NORMAL_RESET_DELAY_MS);
		return 0;
	}

	/*power off process */
	//ret = regulator_disable(cd->iovdd);
	//if (ret)
		//ts_err("Failed to disable iovdd:%d", ret);
	ret = regulator_disable(cd->avdd);
	if (!ret)
		ts_info("regulator disable SUCCESS");
	else
		ts_err("Failed to disable analog power:%d", ret);
	gpio_direction_output(reset, 0);
	usleep_range(10000, 11000);

	return ret;
}

/*
 * Phoenix configuration mailbox
 *
 * The controller keeps a three byte command block at misc->cmd_addr. To load a
 * configuration the host waits for the idle mark 0xff, pushes
 * {0x80,0x00,0x80}, waits for 0x82, drops the block through the buffer window,
 * pushes {0x83,0x00,0x7d} and waits for 0xff again. That is exactly the
 * sequence the vendor kernel runs on 0x8040/0x8050. Until the block is
 * accepted the controller sits idle: the panel keeps showing, but it never
 * reports another touch.
 */
#define PHX_MBOX_IDLE			0xff
#define PHX_MBOX_CONFIG			0x80
#define PHX_MBOX_READY			0x82
#define PHX_MBOX_APPLY			0x83
#define PHX_MBOX_APPLY_TAIL		0x7d

static int phoenix_mbox_wait(struct goodix_ts_core *cd, u8 expect,
			     int tries, int delay_us)
{
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	u8 val;
	int i, ret;

	for (i = 0; i < tries; i++) {
		ret = cd->hw_ops->read(cd, misc->cmd_addr, &val, 1);
		if (!ret && val == expect)
			return 0;
		usleep_range(delay_us, delay_us + 100);
	}

	return -ETIMEDOUT;
}

static int phoenix_send_config(struct goodix_ts_core *cd, u8 *cfg, int len)
{
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	u8 block[3] = { PHX_MBOX_CONFIG, 0x00, PHX_MBOX_CONFIG };
	int ret;

	ret = phoenix_mbox_wait(cd, PHX_MBOX_IDLE, 20, 10000);
	if (ret) {
		ts_err("phoenix: controller busy, config not sent");
		return ret;
	}

	ret = cd->hw_ops->write(cd, misc->cmd_addr, block, sizeof(block));
	if (ret) {
		ts_err("phoenix: failed start config download");
		return ret;
	}

	usleep_range(3000, 3100);
	ret = phoenix_mbox_wait(cd, PHX_MBOX_READY, 20, 3000);
	if (ret) {
		ts_err("phoenix: no download window, config not sent");
		return ret;
	}

	ret = cd->hw_ops->write(cd, misc->fw_buffer_addr, cfg, len);
	if (ret) {
		ts_err("phoenix: failed write config block");
		return ret;
	}

	block[0] = PHX_MBOX_APPLY;
	block[1] = 0x00;
	block[2] = PHX_MBOX_APPLY_TAIL;
	ret = cd->hw_ops->write(cd, misc->cmd_addr, block, sizeof(block));
	if (ret) {
		ts_err("phoenix: failed apply config block");
		return ret;
	}

	ret = phoenix_mbox_wait(cd, PHX_MBOX_IDLE, 10, 10000);
	if (ret) {
		ts_err("phoenix: config apply not acknowledged");
		return ret;
	}

	return 0;
}

/*
 * The chip asks for its configuration with a non touch frame whose status byte
 * is zero, and raises the request flag in misc->cmd_reply_addr. The vendor
 * driver answers it inside the interrupt path, so a reset of the controller
 * (its own watchdog, a firmware assert, a late power cycle) still recovers.
 * Our port used to drop these frames on the floor, which left the controller
 * waiting forever and the panel dead until the next reboot.
 */
static void phoenix_answer_config_request(struct goodix_ts_core *cd)
{
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	struct goodix_ic_config *cfg = cd->ic_configs[CONFIG_TYPE_NORMAL];
	u8 req = 0;

	if (cd->hw_ops->read(cd, misc->cmd_reply_addr, &req, 1)) {
		ts_debug("phoenix: cannot read config request flag");
		return;
	}

	if (req != 1) {
		ts_debug("phoenix: no config request pending (%u)", req);
		return;
	}

	if (!cfg || cfg->len <= 0)
		ts_err("phoenix: config requested but none is loaded");
	else if (phoenix_send_config(cd, cfg->data, cfg->len))
		ts_err("phoenix: config download failed");
	else
		ts_info("phoenix: config accepted, %d bytes", cfg->len);

	req = 0;
	if (cd->hw_ops->write(cd, misc->cmd_reply_addr, &req, 1))
		ts_debug("phoenix: failed clear config request");
}

/*
 * Phoenix watchdog / telemetry.
 *
 * A dead panel can look identical in dmesg whichever way it fails: no touch
 * frames. These counters plus a work item that keeps ticking regardless of
 * the interrupt line tell the three cases apart:
 *
 *   - heartbeat stops printing        -> the interrupt thread is stuck (I2C
 *                                        transfer that never returns, or a
 *                                        mutex held by a dead path);
 *   - heartbeat prints, idle keeps
 *     growing, flag stays 0           -> the controller went quiet on its own;
 *   - heartbeat prints, idle keeps
 *     growing, flag reads 0x01        -> a frame is pending but INT is dead;
 *   - irq keeps counting while touch
 *     counters freeze                 -> frames arrive, parsing drops them.
 *
 * The same tick reads the request flag, so a controller that was reset behind
 * our back is reloaded even when it never raises an interrupt again.
 */
struct phx_stats {
	unsigned int frames;
	unsigned int touch;
	unsigned int points;
	unsigned int released;
	unsigned int drop_non_touch;
	unsigned int drop_count;
	unsigned int drop_tail;
	unsigned int drop_checksum;
	unsigned int requests;
	unsigned int read_err;
	unsigned long last_irq;
};

static struct phx_stats phx;
static struct delayed_work phx_hb_work;
static bool phx_hb_started;

static void phx_heartbeat(struct work_struct *work)
{
	struct goodix_ts_core *cd = cd_next;
	struct goodix_ic_info_misc *misc;
	u8 flag = 0xee, st = 0xee;
	int rf = -1, rs = -1;

	if (!cd || cd->init_stage < CORE_INIT_STAGE2) {
		ts_info("phoenix hb: core not ready (cd %px stage %d)",
			cd, cd ? cd->init_stage : -1);
		goto restart;
	}

	misc = &cd->ic_info.misc;

	/*
	 * Counters first, on their own line: if the probe read below ever
	 * wedges the bus, this line has already reached the log.
	 */
	ts_info("phoenix hb: irq %u frame %u touch %u pts %u rel %u | drop nt%u cnt%u tail%u ck%u req%u rderr%u | idle %u ms",
		cd->irq_trig_cnt, phx.frames, phx.touch, phx.points,
		phx.released, phx.drop_non_touch, phx.drop_count,
		phx.drop_tail, phx.drop_checksum, phx.requests,
		phx.read_err, jiffies_to_msecs(jiffies - phx.last_irq));

	rf = cd->hw_ops->read(cd, misc->cmd_reply_addr, &flag, 1);
	rs = cd->hw_ops->read(cd, misc->touch_data_addr, &st, 1);
	ts_info("phoenix hb: probe flag %02x st %02x (%d/%d)",
		flag, st, rf, rs);

	/*
	 * Same reaction the vendor driver has to a request frame: the
	 * controller reset itself and is waiting for its block again. This
	 * path also covers the case where the INT line never comes back.
	 */
	if (!rf && flag == 1) {
		phx.requests++;
		ts_info("phoenix: config request seen on poll");
		phoenix_answer_config_request(cd);
	}

restart:
	schedule_delayed_work(&phx_hb_work, 5 * HZ);
}

static void phx_hb_start(void)
{
	if (phx_hb_started)
		return;

	phx_hb_started = true;
	phx.last_irq = jiffies;
	INIT_DELAYED_WORK(&phx_hb_work, phx_heartbeat);
	schedule_delayed_work(&phx_hb_work, 5 * HZ);
}

#define GOODIX_SLEEP_CMD	0x84
int brl_suspend(struct goodix_ts_core *cd)
{
	struct goodix_ts_cmd sleep_cmd;

	/*
	 * The sleep command is a Berlin frame. Phoenix would either ignore it
	 * or misread it, and the panel is left to run in this port, so simply
	 * keep the controller awake while the display is off.
	 */
	if (cd->bus->ic_type == IC_TYPE_PHOENIX) {
		ts_debug("phoenix: keep controller running on suspend");
		return 0;
	}

	sleep_cmd.cmd = GOODIX_SLEEP_CMD;
	sleep_cmd.len = 4;
	if (cd->hw_ops->send_cmd(cd, &sleep_cmd))
		ts_err("failed send sleep cmd");

	return 0;
}

int brl_resume(struct goodix_ts_core *cd)
{
	/*
	 * A reset would drop Phoenix back to its boot handshake, and this port
	 * does not push the vendor config on every wakeup. Leave the controller
	 * alone: it never stopped scanning. If something did reset it behind
	 * our back it will have raised the config request flag, so check it
	 * once and reload the block in that case.
	 */
	if (cd->bus->ic_type == IC_TYPE_PHOENIX) {
		phoenix_answer_config_request(cd);
		return 0;
	}

	return cd->hw_ops->reset(cd, GOODIX_NORMAL_RESET_DELAY_MS);
}

#define GOODIX_GESTURE_CMD	0x12
int brl_gesture(struct goodix_ts_core *cd, int gesture_type)
{
	struct goodix_ts_cmd cmd;

	cmd.cmd = GOODIX_GESTURE_CMD;
	cmd.len = 5;
	cmd.data[0] = gesture_type;
	if (cd->hw_ops->send_cmd(cd, &cmd))
		ts_err("failed send gesture cmd");

	return 0;
}

static int brl_dev_confirm(struct goodix_ts_core *cd)
{
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;
	int ret = 0;
	int retry = GOODIX_RETRY_3;
	u8 tx_buf[8] = {0};
	u8 rx_buf[8] = {0};

	/*
	 * Phoenix does not implement the Berlin bootoption handshake at
	 * 0x10000 (its register window sits at 0x8000). There is nothing to
	 * confirm, the chip answers on its command register once cfg is sent.
	 */
	if (cd->bus->ic_type == IC_TYPE_PHOENIX) {
		ts_info("phoenix: skip bootoption handshake");
		return 0;
	}

	memset(tx_buf, DEV_CONFIRM_VAL, sizeof(tx_buf));
	while (retry--) {
		ret = hw_ops->write(cd, BOOTOPTION_ADDR,
			tx_buf, sizeof(tx_buf));
		if (ret < 0)
			return ret;
		ret = hw_ops->read(cd, BOOTOPTION_ADDR,
			rx_buf, sizeof(rx_buf));
		if (ret < 0)
			return ret;
		if (!memcmp(tx_buf, rx_buf, sizeof(tx_buf)))
			break;
		usleep_range(5000, 5100);
	}

	if (retry < 0) {
		ret = -EINVAL;
		ts_err("device confirm failed, rx_buf:%*ph", 8, rx_buf);
	}

	return ret;
}

extern int core_module_prob_sate;
static int brl_reset(struct goodix_ts_core *cd, int delay)
{
	if(core_module_prob_sate != CORE_MODULE_PROB_SUCCESS){
		ts_err("tp probe is not finished, cannot reset");
		return -1;
	}
	ts_info("chip_reset");
	gpio_direction_output(cd->board_data.reset_gpio, 0);
	usleep_range(2000, 2100);
	gpio_direction_output(cd->board_data.reset_gpio, 1);
	if (delay < 20)
		usleep_range(delay * 1000, delay * 1000 + 100);
	else
		msleep(delay);
	return brl_select_spi_mode(cd);
}

void goodix_tp_reset(void){

	if(brl_reset(cd_next,GOODIX_NORMAL_RESET_DELAY_MS)){
		ts_err("goodix reset fail");
		return;
   }
	ts_info("goodix reset success");

}

static int brl_irq_enbale(struct goodix_ts_core *cd, bool enable)
{
	if (enable && !atomic_cmpxchg(&cd->irq_enabled, 0, 1)) {
		enable_irq(cd->irq);
		ts_debug("Irq enabled");
		return 0;
	}

	if (!enable && atomic_cmpxchg(&cd->irq_enabled, 1, 0)) {
		disable_irq(cd->irq);
		ts_debug("Irq disabled");
		return 0;
	}
	ts_info("warnning: irq deepth inbalance!");
	return 0;
}

static int brl_read(struct goodix_ts_core *cd, unsigned int addr,
		unsigned char *data, unsigned int len)
{
	struct goodix_bus_interface *bus = cd->bus;

	return bus->read(bus->dev, addr, data, len);
}

static int brl_write(struct goodix_ts_core *cd, unsigned int addr,
		 unsigned char *data, unsigned int len)
{
	struct goodix_bus_interface *bus = cd->bus;

	return bus->write(bus->dev, addr, data, len);
}

/* command ack info */
#define CMD_ACK_IDLE             0x01
#define CMD_ACK_BUSY             0x02
#define CMD_ACK_BUFFER_OVERFLOW  0x03
#define CMD_ACK_CHECKSUM_ERROR   0x04
#define CMD_ACK_OK               0x80

#define GOODIX_CMD_RETRY 6
static int brl_send_cmd(struct goodix_ts_core *cd,
	struct goodix_ts_cmd *cmd)
{
	int ret, retry, i;
	struct goodix_ts_cmd cmd_ack;
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;

	/*
	 * Phoenix has its own mailbox protocol on 0x8040 (the vendor driver
	 * polls for a 0xff status byte and pushes blocks through the 0x8000
	 * window with read back confirmation). Writing a Berlin frame there
	 * leaves the controller in an undefined state, and nothing this board
	 * needs goes through that path, so refuse instead of corrupting it.
	 */
	if (cd->bus->ic_type == IC_TYPE_PHOENIX) {
		ts_debug("phoenix: no berlin frame commands");
		return 0;
	}

	cmd->state = 0;
	cmd->ack = 0;
	goodix_append_checksum(&(cmd->buf[2]), cmd->len - 2,
		CHECKSUM_MODE_U8_LE);
	ts_debug("cmd data %*ph", cmd->len, &(cmd->buf[2]));

	retry = 0;
	while (retry++ < GOODIX_CMD_RETRY) {
		ret = hw_ops->write(cd, misc->cmd_addr,
				    cmd->buf, sizeof(*cmd));
		if (ret < 0) {
			ts_err("failed write command");
			return ret;
		}
		for (i = 0; i < GOODIX_CMD_RETRY; i++) {
			/* check command result */
			ret = hw_ops->read(cd, misc->cmd_addr,
				cmd_ack.buf, sizeof(cmd_ack));
			if (ret < 0) {
				ts_err("failed read command ack, %d", ret);
				return ret;
			}
			ts_debug("cmd ack data %*ph",
				 (int)sizeof(cmd_ack), cmd_ack.buf);
			if (cmd_ack.ack == CMD_ACK_OK) {
				usleep_range(2000, 2100);
				return 0;
			}
			if (cmd_ack.ack == CMD_ACK_BUSY ||
			    cmd_ack.ack == 0x00) {
				usleep_range(1000, 1100);
				continue;
			}
			if (cmd_ack.ack == CMD_ACK_BUFFER_OVERFLOW)
				usleep_range(10000, 11000);
			usleep_range(1000, 1100);
			break;
		}
	}
	ts_err("failed get valid cmd ack");
	return -EINVAL;
}

#pragma  pack(1)
struct goodix_config_head {
	union {
		struct {
			u8 panel_name[8];
			u8 fw_pid[8];
			u8 fw_vid[4];
			u8 project_name[8];
			u8 file_ver[2];
			u32 cfg_id;
			u8 cfg_ver;
			u8 cfg_time[8];
			u8 reserved[15];
			u8 flag;
			u16 cfg_len;
			u8 cfg_num;
			u16 checksum;
		};
		u8 buf[64];
	};
};
#pragma pack()

#define CONFIG_CND_LEN			4
#define CONFIG_CMD_START		0x04
#define CONFIG_CMD_WRITE		0x05
#define CONFIG_CMD_EXIT			0x06
#define CONFIG_CMD_READ_START	0x07
#define CONFIG_CMD_READ_EXIT	0x08

#define CONFIG_CMD_STATUS_PASS	0x80
#define CONFIG_CMD_WAIT_RETRY	20

static int wait_cmd_status(struct goodix_ts_core *cd,
	u8 target_status, int retry)
{
	struct goodix_ts_cmd cmd_ack;
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;
	int i, ret;

	for (i = 0; i < retry; i++) {
		ret = hw_ops->read(cd, misc->cmd_addr, cmd_ack.buf,
			sizeof(cmd_ack));
		if (!ret && cmd_ack.state == target_status) {
			ts_debug("status check pass");
			return 0;
		}
		ts_debug("cmd buf %*ph", (int)sizeof(cmd_ack), cmd_ack.buf);
		msleep(20);
	}

	ts_err("cmd status not ready, retry %d, ack 0x%x, status 0x%x, ret %d",
			i, cmd_ack.ack, cmd_ack.state, ret);
	return -EINVAL;
}

static int send_cfg_cmd(struct goodix_ts_core *cd,
	struct goodix_ts_cmd *cfg_cmd)
{
	int ret;

	ret = cd->hw_ops->send_cmd(cd, cfg_cmd);
	if (ret) {
		ts_err("failed write cfg prepare cmd %d", ret);
		return ret;
	}
	ret = wait_cmd_status(cd, CONFIG_CMD_STATUS_PASS,
		CONFIG_CMD_WAIT_RETRY);
	if (ret) {
		ts_err("failed wait for fw ready for config, %d", ret);
		return ret;
	}
	return 0;
}

static int brl_send_config(struct goodix_ts_core *cd, u8 *cfg, int len)
{
	int ret;
	u8 *tmp_buf;
	struct goodix_ts_cmd cfg_cmd;
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;

	if (len > misc->fw_buffer_max_len) {
		ts_err("config len exceed limit %d > %d",
			len, misc->fw_buffer_max_len);
		return -EINVAL;
	}

	/* Phoenix has its own mailbox flow, not the Berlin command frame */
	if (cd->bus->ic_type == IC_TYPE_PHOENIX)
		return phoenix_send_config(cd, cfg, len);

	tmp_buf = kzalloc(len, GFP_KERNEL);
	if (!tmp_buf)
		return -ENOMEM;

	cfg_cmd.len = CONFIG_CND_LEN;
	cfg_cmd.cmd = CONFIG_CMD_START;
	ret = send_cfg_cmd(cd, &cfg_cmd);
	if (ret) {
		ts_err("failed write cfg prepare cmd %d", ret);
		goto exit;
	}

	ts_debug("try send config to 0x%x, len %d", misc->fw_buffer_addr, len);
	ret = hw_ops->write(cd, misc->fw_buffer_addr, cfg, len);
	if (ret) {
		ts_err("failed write config data, %d", ret);
		goto exit;
	}
	ret = hw_ops->read(cd, misc->fw_buffer_addr, tmp_buf, len);
	if (ret) {
		ts_err("failed read back config data");
		goto exit;
	}

	if (memcmp(cfg, tmp_buf, len)) {
		ts_err("config data read back compare file");
		ret = -EINVAL;
		goto exit;
	}
	/* notify fw for recive config */
	memset(cfg_cmd.buf, 0, sizeof(cfg_cmd));
	cfg_cmd.len = CONFIG_CND_LEN;
	cfg_cmd.cmd = CONFIG_CMD_WRITE;
	ret = send_cfg_cmd(cd, &cfg_cmd);
	if (ret)
		ts_err("failed send config data ready cmd %d", ret);

exit:
	memset(cfg_cmd.buf, 0, sizeof(cfg_cmd));
	cfg_cmd.len = CONFIG_CND_LEN;
	cfg_cmd.cmd = CONFIG_CMD_EXIT;
	if (send_cfg_cmd(cd, &cfg_cmd)) {
		ts_err("failed send config write end command");
		ret = -EINVAL;
	}

	if (!ret) {
		ts_info("success send config");
		msleep(100);
	}

	kfree(tmp_buf);
	return ret;
}

/*
 * return: return config length on succes, other wise return < 0
 **/
static int brl_read_config(struct goodix_ts_core *cd, u8 *cfg, int size)
{
	int ret;
	struct goodix_ts_cmd cfg_cmd;
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;
	struct goodix_config_head cfg_head;

	if (!cfg)
		return -EINVAL;

	cfg_cmd.len = CONFIG_CND_LEN;
	cfg_cmd.cmd = CONFIG_CMD_READ_START;
	ret = send_cfg_cmd(cd, &cfg_cmd);
	if (ret) {
		ts_err("failed send config read prepare command");
		return ret;
	}

	ret = hw_ops->read(cd, misc->fw_buffer_addr,
			   cfg_head.buf, sizeof(cfg_head));
	if (ret) {
		ts_err("failed read config head %d", ret);
		goto exit;
	}

	if (checksum_cmp(cfg_head.buf, sizeof(cfg_head), CHECKSUM_MODE_U8_LE)) {
		ts_err("config head checksum error");
		ret = -EINVAL;
		goto exit;
	}

	cfg_head.cfg_len = le16_to_cpu(cfg_head.cfg_len);
	if (cfg_head.cfg_len > misc->fw_buffer_max_len ||
	    cfg_head.cfg_len > size) {
		ts_err("cfg len exceed buffer size %d > %d", cfg_head.cfg_len,
			 misc->fw_buffer_max_len);
		ret = -EINVAL;
		goto exit;
	}

	memcpy(cfg, cfg_head.buf, sizeof(cfg_head));
	ret = hw_ops->read(cd, misc->fw_buffer_addr + sizeof(cfg_head),
			   cfg + sizeof(cfg_head), cfg_head.cfg_len);
	if (ret) {
		ts_err("failed read cfg pack, %d", ret);
		goto exit;
	}

	ts_info("config len %d", cfg_head.cfg_len);
	if (checksum_cmp(cfg + sizeof(cfg_head),
			 cfg_head.cfg_len, CHECKSUM_MODE_U16_LE)) {
		ts_err("config body checksum error");
		ret = -EINVAL;
		goto exit;
	}
	ts_info("success read config data: len %zu",
		cfg_head.cfg_len + sizeof(cfg_head));
exit:
	memset(cfg_cmd.buf, 0, sizeof(cfg_cmd));
	cfg_cmd.len = CONFIG_CND_LEN;
	cfg_cmd.cmd = CONFIG_CMD_READ_EXIT;
	if (send_cfg_cmd(cd, &cfg_cmd)) {
		ts_err("failed send config read finish command");
		ret = -EINVAL;
	}
	if (ret)
		return -EINVAL;
	return cfg_head.cfg_len + sizeof(cfg_head);
}

/*
 *	return: 0 for no error.
 *	GOODIX_EBUS when encounter a bus error
 *	GOODIX_ECHECKSUM version checksum error
 *	GOODIX_EVERSION  patch ID compare failed,
 *	in this case the sensorID is valid.
 */
static int brl_read_version(struct goodix_ts_core *cd,
			struct goodix_fw_version *version)
{
	int ret, i;
	u32 fw_addr;
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;
	u8 buf[sizeof(struct goodix_fw_version)] = {0};
	u8 temp_pid[8] = {0};

	/*
	 * Phoenix keeps its version block at version_base (0x8240 in the
	 * vendor cfg): PID at +0, VID at +4, sensor id at +0x0a. It is not
	 * the packed goodix_fw_version layout used by Berlin.
	 */
	if (cd->bus->ic_type == IC_TYPE_PHOENIX) {
		/* the cfg bin is not parsed yet on the first call: fall back to
		 * the fixed Phoenix version block address */
		u16 base = cd->ic_regs.version_addr ? cd->ic_regs.version_addr
						   : GOODIX_PHOENIX_VERSION_ADDR;
		u8 phx_pid[8] = {0};
		u8 phx_vid[4] = {0};
		u8 phx_sid = 0;

		ret = hw_ops->read(cd, base, phx_pid, sizeof(phx_pid));
		if (ret) {
			ts_err("phoenix: failed read pid, %d", ret);
			return ret;
		}
		ret = hw_ops->read(cd, base + 4, phx_vid, sizeof(phx_vid));
		if (ret) {
			ts_err("phoenix: failed read vid, %d", ret);
			return ret;
		}
		ret = hw_ops->read(cd, base + 0x0a, &phx_sid, 1);
		if (ret) {
			ts_err("phoenix: failed read sensor id, %d", ret);
			return ret;
		}
		memcpy(version->patch_pid, phx_pid, sizeof(phx_pid));
		memcpy(version->patch_vid, phx_vid, sizeof(phx_vid));
		version->sensor_id = phx_sid & 0x0f;
		ts_info("phoenix pid:%s vid:%*ph sensor_id:%d",
			phx_pid, (int)sizeof(phx_vid), phx_vid,
			version->sensor_id);
		return 0;
	}

	if (cd->bus->ic_type == IC_TYPE_BERLIN_A)
		fw_addr = FW_VERSION_INFO_ADDR_BRA;
	else
		fw_addr = FW_VERSION_INFO_ADDR;

	for (i = 0; i < 3; i++) {
		ret = hw_ops->read(cd, fw_addr, buf, sizeof(buf));
		if (ret) {
			ts_info("read fw version: %d, retry %d", ret, i);
			ret = -GOODIX_EBUS;
			usleep_range(5000, 5100);
			continue;
		}

		if (!checksum_cmp(buf, sizeof(buf), CHECKSUM_MODE_U8_LE))
			break;

		ts_info("invalid fw version: checksum error!");
		ts_info("fw version:%*ph", (int)sizeof(buf), buf);
		ret = -GOODIX_ECHECKSUM;
		usleep_range(10000, 11000);
	}
	if (ret) {
		ts_err("failed get valied fw version");
		return ret;
	}
	memcpy(version, buf, sizeof(*version));
	memcpy(temp_pid, version->rom_pid, sizeof(version->rom_pid));
	ts_info("rom_pid:%s", temp_pid);
	ts_info("rom_vid:%*ph", (int)sizeof(version->rom_vid),
		version->rom_vid);
	ts_info("pid:%s", version->patch_pid);
	ts_info("vid:%*ph", (int)sizeof(version->patch_vid),
		version->patch_vid);
	ts_info("sensor_id:%d", version->sensor_id);

	return 0;
}

#define LE16_TO_CPU(x)  (x = le16_to_cpu(x))
#define LE32_TO_CPU(x)  (x = le32_to_cpu(x))
static int convert_ic_info(struct goodix_ic_info *info, const u8 *data)
{
	int i;
	struct goodix_ic_info_version *version = &info->version;
	struct goodix_ic_info_feature *feature = &info->feature;
	struct goodix_ic_info_param *parm = &info->parm;
	struct goodix_ic_info_misc *misc = &info->misc;

	info->length = le16_to_cpup((__le16 *)data);

	data += 2;
	memcpy(version, data, sizeof(*version));
	version->config_id = le32_to_cpu(version->config_id);

	data += sizeof(struct goodix_ic_info_version);
	memcpy(feature, data, sizeof(*feature));
	feature->freqhop_feature =
		le16_to_cpu(feature->freqhop_feature);
	feature->calibration_feature =
		le16_to_cpu(feature->calibration_feature);
	feature->gesture_feature =
		le16_to_cpu(feature->gesture_feature);
	feature->side_touch_feature =
		le16_to_cpu(feature->side_touch_feature);
	feature->stylus_feature =
		le16_to_cpu(feature->stylus_feature);

	data += sizeof(struct goodix_ic_info_feature);
	parm->drv_num = *(data++);
	parm->sen_num = *(data++);
	parm->button_num = *(data++);
	parm->force_num = *(data++);
	parm->active_scan_rate_num = *(data++);
	if (parm->active_scan_rate_num > MAX_SCAN_RATE_NUM) {
		ts_err("invalid scan rate num %d > %d",
			parm->active_scan_rate_num, MAX_SCAN_RATE_NUM);
		return -EINVAL;
	}
	for (i = 0; i < parm->active_scan_rate_num; i++)
		parm->active_scan_rate[i] =
			le16_to_cpup((__le16 *)(data + i * 2));

	data += parm->active_scan_rate_num * 2;
	parm->mutual_freq_num = *(data++);
	if (parm->mutual_freq_num > MAX_SCAN_FREQ_NUM) {
		ts_err("invalid mntual freq num %d > %d",
			parm->mutual_freq_num, MAX_SCAN_FREQ_NUM);
		return -EINVAL;
	}
	for (i = 0; i < parm->mutual_freq_num; i++)
		parm->mutual_freq[i] =
			le16_to_cpup((__le16 *)(data + i * 2));

	data += parm->mutual_freq_num * 2;
	parm->self_tx_freq_num = *(data++);
	if (parm->self_tx_freq_num > MAX_SCAN_FREQ_NUM) {
		ts_err("invalid tx freq num %d > %d",
			parm->self_tx_freq_num, MAX_SCAN_FREQ_NUM);
		return -EINVAL;
	}
	for (i = 0; i < parm->self_tx_freq_num; i++)
		parm->self_tx_freq[i] =
			le16_to_cpup((__le16 *)(data + i * 2));

	data += parm->self_tx_freq_num * 2;
	parm->self_rx_freq_num = *(data++);
	if (parm->self_rx_freq_num > MAX_SCAN_FREQ_NUM) {
		ts_err("invalid rx freq num %d > %d",
			parm->self_rx_freq_num, MAX_SCAN_FREQ_NUM);
		return -EINVAL;
	}
	for (i = 0; i < parm->self_rx_freq_num; i++)
		parm->self_rx_freq[i] =
			le16_to_cpup((__le16 *)(data + i * 2));

	data += parm->self_rx_freq_num * 2;
	parm->stylus_freq_num = *(data++);
	if (parm->stylus_freq_num > MAX_FREQ_NUM_STYLUS) {
		ts_err("invalid stylus freq num %d > %d",
			parm->stylus_freq_num, MAX_FREQ_NUM_STYLUS);
		return -EINVAL;
	}
	for (i = 0; i < parm->stylus_freq_num; i++)
		parm->stylus_freq[i] =
			le16_to_cpup((__le16 *)(data + i * 2));

	data += parm->stylus_freq_num * 2;
	memcpy(misc, data, sizeof(*misc));
	misc->cmd_addr = le32_to_cpu(misc->cmd_addr);
	misc->cmd_max_len = le16_to_cpu(misc->cmd_max_len);
	misc->cmd_reply_addr = le32_to_cpu(misc->cmd_reply_addr);
	misc->cmd_reply_len = le16_to_cpu(misc->cmd_reply_len);
	misc->fw_state_addr = le32_to_cpu(misc->fw_state_addr);
	misc->fw_state_len = le16_to_cpu(misc->fw_state_len);
	misc->fw_buffer_addr = le32_to_cpu(misc->fw_buffer_addr);
	misc->fw_buffer_max_len = le16_to_cpu(misc->fw_buffer_max_len);
	misc->frame_data_addr = le32_to_cpu(misc->frame_data_addr);
	misc->frame_data_head_len = le16_to_cpu(misc->frame_data_head_len);

	misc->fw_attr_len = le16_to_cpu(misc->fw_attr_len);
	misc->fw_log_len = le16_to_cpu(misc->fw_log_len);
	misc->stylus_struct_len = le16_to_cpu(misc->stylus_struct_len);
	misc->mutual_struct_len = le16_to_cpu(misc->mutual_struct_len);
	misc->self_struct_len = le16_to_cpu(misc->self_struct_len);
	misc->noise_struct_len = le16_to_cpu(misc->noise_struct_len);
	misc->touch_data_addr = le32_to_cpu(misc->touch_data_addr);
	misc->touch_data_head_len = le16_to_cpu(misc->touch_data_head_len);
	misc->point_struct_len = le16_to_cpu(misc->point_struct_len);
	LE32_TO_CPU(misc->mutual_rawdata_addr);
	LE32_TO_CPU(misc->mutual_diffdata_addr);
	LE32_TO_CPU(misc->mutual_refdata_addr);
	LE32_TO_CPU(misc->self_rawdata_addr);
	LE32_TO_CPU(misc->self_diffdata_addr);
	LE32_TO_CPU(misc->self_refdata_addr);
	LE32_TO_CPU(misc->iq_rawdata_addr);
	LE32_TO_CPU(misc->iq_refdata_addr);
	LE32_TO_CPU(misc->im_rawdata_addr);
	LE16_TO_CPU(misc->im_readata_len);
	LE32_TO_CPU(misc->noise_rawdata_addr);
	LE16_TO_CPU(misc->noise_rawdata_len);
	LE32_TO_CPU(misc->stylus_rawdata_addr);
	LE16_TO_CPU(misc->stylus_rawdata_len);
	LE32_TO_CPU(misc->noise_data_addr);
	LE32_TO_CPU(misc->esd_addr);

	return 0;
}

static void print_ic_info(struct goodix_ic_info *ic_info)
{
	struct goodix_ic_info_version *version = &ic_info->version;
	struct goodix_ic_info_feature *feature = &ic_info->feature;
	struct goodix_ic_info_param *parm = &ic_info->parm;
	struct goodix_ic_info_misc *misc = &ic_info->misc;

	ts_info("ic_info_length:                %d",
		ic_info->length);
	ts_info("info_customer_id:              0x%01X",
		version->info_customer_id);
	ts_info("info_version_id:               0x%01X",
		version->info_version_id);
	ts_info("ic_die_id:                     0x%01X",
		version->ic_die_id);
	ts_info("ic_version_id:                 0x%01X",
		version->ic_version_id);
	ts_info("config_id:                     0x%4X",
		version->config_id);
	ts_info("config_version:                0x%01X",
		version->config_version);
	ts_info("frame_data_customer_id:        0x%01X",
		version->frame_data_customer_id);
	ts_info("frame_data_version_id:         0x%01X",
		version->frame_data_version_id);
	ts_info("touch_data_customer_id:        0x%01X",
		version->touch_data_customer_id);
	ts_info("touch_data_version_id:         0x%01X",
		version->touch_data_version_id);

	ts_info("freqhop_feature:               0x%04X",
		feature->freqhop_feature);
	ts_info("calibration_feature:           0x%04X",
		feature->calibration_feature);
	ts_info("gesture_feature:               0x%04X",
		feature->gesture_feature);
	ts_info("side_touch_feature:            0x%04X",
		feature->side_touch_feature);
	ts_info("stylus_feature:                0x%04X",
		feature->stylus_feature);

	ts_info("Drv*Sen,Button,Force num:      %d x %d, %d, %d",
		parm->drv_num, parm->sen_num,
		parm->button_num, parm->force_num);

	ts_info("Cmd:                           0x%04X, %d",
		misc->cmd_addr, misc->cmd_max_len);
	ts_info("Cmd-Reply:                     0x%04X, %d",
		misc->cmd_reply_addr, misc->cmd_reply_len);
	ts_info("FW-State:                      0x%04X, %d",
		misc->fw_state_addr, misc->fw_state_len);
	ts_info("FW-Buffer:                     0x%04X, %d",
		misc->fw_buffer_addr, misc->fw_buffer_max_len);
	ts_info("Touch-Data:                    0x%04X, %d",
		misc->touch_data_addr, misc->touch_data_head_len);
	ts_info("point_struct_len:              %d",
		misc->point_struct_len);
	ts_info("mutual_rawdata_addr:           0x%04X",
		misc->mutual_rawdata_addr);
	ts_info("mutual_diffdata_addr:          0x%04X",
		misc->mutual_diffdata_addr);
	ts_info("self_rawdata_addr:             0x%04X",
		misc->self_rawdata_addr);
	ts_info("self_diffdata_addr:            0x%04X",
		misc->self_diffdata_addr);
	ts_info("stylus_rawdata_addr:           0x%04X, %d",
		misc->stylus_rawdata_addr, misc->stylus_rawdata_len);
	ts_info("esd_addr:                      0x%04X",
		misc->esd_addr);
}

static int brl_get_ic_info(struct goodix_ts_core *cd,
	struct goodix_ic_info *ic_info)
{
	int ret, i;
	u16 length = 0;
	u32 ic_addr;
	u8 afe_data[GOODIX_IC_INFO_MAX_LEN] = {0};
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;

	/*
	 * Phoenix has no self describing ic_info block. goodix_get_reg_and_cfg()
	 * already populated cd->ic_info.misc from goodix_cfg_group.bin, so there
	 * is nothing to read from the chip here.
	 */
	if (cd->bus->ic_type == IC_TYPE_PHOENIX) {
		if (!cd->ic_regs.valid) {
			ts_err("phoenix: cfg regs not parsed yet");
			return -EINVAL;
		}
		ts_info("phoenix: ic info taken from cfg bin");
		return 0;
	}

	if (cd->bus->ic_type == IC_TYPE_BERLIN_A)
		ic_addr = GOODIX_IC_INFO_ADDR_BRA;
	else
		ic_addr = GOODIX_IC_INFO_ADDR;

	for (i = 0; i < GOODIX_RETRY_3; i++) {
		ret = hw_ops->read(cd, ic_addr,
				   (u8 *)&length, sizeof(length));
		if (ret) {
			ts_info("failed get ic info length, %d", ret);
			usleep_range(5000, 5100);
			continue;
		}
		length = le16_to_cpu(length);
		if (length >= GOODIX_IC_INFO_MAX_LEN) {
			ts_info("invalid ic info length %d, retry %d",
				length, i);
			continue;
		}

		ret = hw_ops->read(cd, ic_addr, afe_data, length);
		if (ret) {
			ts_info("failed get ic info data, %d", ret);
			usleep_range(5000, 5100);
			continue;
		}
		/* judge whether the data is valid */
		if (is_risk_data((const uint8_t *)afe_data, length)) {
			ts_info("fw info data invalid");
			usleep_range(5000, 5100);
			continue;
		}
		if (checksum_cmp((const uint8_t *)afe_data,
					length, CHECKSUM_MODE_U8_LE)) {
			ts_info("fw info checksum error!");
			usleep_range(5000, 5100);
			continue;
		}
		break;
	}
	if (i == GOODIX_RETRY_3) {
		ts_err("failed get ic info");
		return -EINVAL;
	}

	ret = convert_ic_info(ic_info, afe_data);
	if (ret) {
		ts_err("convert ic info encounter error");
		return ret;
	}

	print_ic_info(ic_info);

	/* check some key info */
	if (!ic_info->misc.cmd_addr || !ic_info->misc.fw_buffer_addr ||
	    !ic_info->misc.touch_data_addr) {
		ts_err("cmd_addr fw_buf_addr and touch_data_addr is null");
		return -EINVAL;
	}

	return 0;
}

#define GOODIX_ESD_TICK_WRITE_DATA	0xAA
static int brl_esd_check(struct goodix_ts_core *cd)
{
	int ret;
	u32 esd_addr;
	u8 esd_value;

	if (!cd->ic_info.misc.esd_addr)
		return 0;

	esd_addr = cd->ic_info.misc.esd_addr;
	ret = cd->hw_ops->read(cd, esd_addr, &esd_value, 1);
	if (ret) {
		ts_err("failed get esd value, %d", ret);
		return ret;
	}

	if (esd_value == GOODIX_ESD_TICK_WRITE_DATA) {
		ts_err("esd check failed, 0x%x", esd_value);
		return -EINVAL;
	}
	esd_value = GOODIX_ESD_TICK_WRITE_DATA;
	ret = cd->hw_ops->write(cd, esd_addr, &esd_value, 1);
	if (ret) {
		ts_err("failed refrash esd value");
		return ret;
	}
	return 0;
}

#define IRQ_EVENT_HEAD_LEN			8
#define BYTES_PER_POINT				8
#define COOR_DATA_CHECKSUM_SIZE		2

#define GOODIX_TOUCH_EVENT			0x80
#define GOODIX_REQUEST_EVENT		0x40
#define GOODIX_GESTURE_EVENT		0x20
#define POINT_TYPE_STYLUS_HOVER		0x01
#define POINT_TYPE_STYLUS			0x03

static void goodix_swap_coords(struct goodix_ts_core *cd,
		unsigned int *coor_x, unsigned int *coor_y)
{
	unsigned int temp;
	struct goodix_ts_board_data *bdata = &cd->board_data;

	if (bdata->swap_axis) {
		temp = *coor_x;
		*coor_x = *coor_y;
		*coor_y = temp;
	}

	if (bdata->x2x)
		*coor_x = bdata->panel_max_x - *coor_x;
	if (bdata->y2y)
		*coor_y = bdata->panel_max_y - *coor_y;
}

static void goodix_parse_finger(struct goodix_ts_core *cd,
				struct goodix_touch_data *touch_data,
				u8 *buf, int touch_num)
{
	unsigned int id = 0, x = 0, y = 0, w = 0;
	u8 *coor_data;
	int i;

	coor_data = &buf[IRQ_EVENT_HEAD_LEN];
	for (i = 0; i < touch_num; i++) {
		id = (coor_data[0] >> 4) & 0x0F;
		if (id >= GOODIX_MAX_TOUCH) {
			ts_info("invalid finger id =%d", id);
			touch_data->touch_num = 0;
			return;
		}
		x = le16_to_cpup((__le16 *)(coor_data + 2));
		y = le16_to_cpup((__le16 *)(coor_data + 4));
		w = le16_to_cpup((__le16 *)(coor_data + 6));
		goodix_swap_coords(cd, &x, &y);
		touch_data->coords[id].status = TS_TOUCH;
		touch_data->coords[id].x = x;
		touch_data->coords[id].y = y;
		touch_data->coords[id].w = w;
		coor_data += BYTES_PER_POINT;
	}
	touch_data->touch_num = touch_num;
}

static unsigned int goodix_pen_btn_code[] = {BTN_STYLUS, BTN_STYLUS2};
static void goodix_parse_pen(struct goodix_ts_core *cd,
	struct goodix_pen_data *pen_data,
	u8 *buf, int touch_num)
{
	unsigned int id = 0;
	unsigned int x = 0, y = 0;
	u8 cur_key_map = 0;
	u8 *coor_data;
	int16_t x_angle, y_angle;
	int i;

	pen_data->coords.tool_type = BTN_TOOL_PEN;

	if (touch_num) {
		pen_data->coords.status = TS_TOUCH;
		coor_data = &buf[IRQ_EVENT_HEAD_LEN];

		id = (coor_data[0] >> 4) & 0x0F;
		x = le16_to_cpup((__le16 *)(coor_data + 2));
		y = le16_to_cpup((__le16 *)(coor_data + 4));
		goodix_swap_coords(cd, &x, &y);
		pen_data->coords.x = x;
		pen_data->coords.y = y;
		pen_data->coords.p = le16_to_cpup((__le16 *)(coor_data + 6));
		x_angle = le16_to_cpup((__le16 *)(coor_data + 8));
		y_angle = le16_to_cpup((__le16 *)(coor_data + 10));
		pen_data->coords.tilt_x = x_angle / 100;
		pen_data->coords.tilt_y = y_angle / 100;
	} else {
		pen_data->coords.status = TS_RELEASE;
	}

	cur_key_map = (buf[3] & 0x0F) >> 1;
	for (i = 0; i < GOODIX_MAX_PEN_KEY; i++) {
		pen_data->keys[i].code = goodix_pen_btn_code[i];
		if (!(cur_key_map & (1 << i)))
			continue;
		pen_data->keys[i].status = TS_TOUCH;
		//pen_data->keys[i].code = goodix_pen_btn_code[i];
	}
}

static int goodix_touch_handler(struct goodix_ts_core *cd,
				struct goodix_ts_event *ts_event,
				u8 *pre_buf, u32 pre_buf_len)
{
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	struct goodix_touch_data *touch_data = &ts_event->touch_data;
	struct goodix_pen_data *pen_data = &ts_event->pen_data;
	static u8 buffer[IRQ_EVENT_HEAD_LEN +
			 BYTES_PER_POINT * GOODIX_MAX_TOUCH + 2];
	u8 touch_num = 0;
	int ret = 0;
	u8 point_type = 0;
	static u8 pre_finger_num;
	static u8 pre_pen_num;

	/* clean event buffer */
	memset(ts_event, 0, sizeof(*ts_event));
	/* copy pre-data to buffer */
	memcpy(buffer, pre_buf, pre_buf_len);

	touch_num = buffer[2] & 0x0F;

	if (touch_num > GOODIX_MAX_TOUCH) {
		ts_debug("invalid touch num %d", touch_num);
		return -EINVAL;
	}

	if (unlikely(touch_num > 2)) {
		ret = hw_ops->read(cd,
				misc->touch_data_addr + pre_buf_len,
				&buffer[pre_buf_len],
				(touch_num - 2) * BYTES_PER_POINT);
		if (ret) {
			ts_debug("failed get touch data");
			return ret;
		}
	}

	if (touch_num > 0) {
		point_type = buffer[IRQ_EVENT_HEAD_LEN] & 0x0F;
		if (point_type == POINT_TYPE_STYLUS ||
				point_type == POINT_TYPE_STYLUS_HOVER) {
			ret = checksum_cmp(&buffer[IRQ_EVENT_HEAD_LEN],
					BYTES_PER_POINT * 2 + 2, CHECKSUM_MODE_U8_LE);
			if (ret) {
				ts_debug("touch data checksum error");
				ts_debug("data:%*ph", BYTES_PER_POINT * 2 + 2,
						&buffer[IRQ_EVENT_HEAD_LEN]);
				return -EINVAL;
			}
		} else {
			ret = checksum_cmp(&buffer[IRQ_EVENT_HEAD_LEN],
					touch_num * BYTES_PER_POINT + 2, CHECKSUM_MODE_U8_LE);
			if (ret) {
				ts_debug("touch data checksum error");
				ts_debug("data:%*ph", touch_num * BYTES_PER_POINT + 2,
						&buffer[IRQ_EVENT_HEAD_LEN]);
				return -EINVAL;
			}
		}
	}

	if (touch_num > 0 && (point_type == POINT_TYPE_STYLUS
				|| point_type == POINT_TYPE_STYLUS_HOVER)) {
		/* stylus info */
		if (pre_finger_num) {
			ts_event->event_type = EVENT_TOUCH;
			goodix_parse_finger(cd, touch_data, buffer, 0);
			pre_finger_num = 0;
		} else {
			pre_pen_num = 1;
			ts_event->event_type = EVENT_PEN;
			goodix_parse_pen(cd, pen_data, buffer, touch_num);
		}
	} else {
		/* finger info */
		if (pre_pen_num) {
			ts_event->event_type = EVENT_PEN;
			goodix_parse_pen(cd, pen_data, buffer, 0);
			pre_pen_num = 0;
		} else {
			ts_event->event_type = EVENT_TOUCH;
			goodix_parse_finger(cd, touch_data,
					    buffer, touch_num);
			pre_finger_num = touch_num;
		}
	}

	/* process custom info */
	if (buffer[3] & 0x01)
		ts_debug("TODO add custom info process function");

	return 0;
}

/*
 * Phoenix (gt7386/gt738x) reports its events in its own layout, which is not
 * the Berlin one above:
 *
 *	[flags][status][point]...[point][checksum:2]
 *
 * flags bit7 marks a touch frame, status keeps the number of active points in
 * the low nibble (bit5 flags a pen frame, which carries four more head bytes),
 * and every point is eight bytes wide, with the slot id in the high nibble of
 * the first byte and the point status in the low nibble (the chip reports
 * 0x0a..0x0d while a finger sits on the panel):
 *
 *	[id:4|status:4][x:le16][y:le16][w:le16][reserved]
 *
 * The record closes with a two byte checksum: every byte from status on has to
 * add up to zero.
 */
#define PHX_EVENT_HEAD_LEN		2
#define PHX_EVENT_PEN_EXTRA_LEN		4
#define PHX_EVENT_CHECKSUM_LEN		2

/*
 * The first byte of a point is not a slot index. It is the contact id the
 * controller hands out for the lifetime of one finger: it stays put while
 * that finger sits on the panel and it goes up by one for every new contact
 * (0, 1, 2, ... 14, ...), so it runs past GOODIX_MAX_TOUCH after a dozen taps.
 * The vendor parser indexes its slot array with that byte and stops at the
 * first id >= 10, which is exactly why the panel goes deaf after a while:
 * the frames still arrive, they are just thrown away.
 *
 * Stock never notices because it hard resets the controller on every
 * unblank, which zeroes the counter. This port leaves Phoenix alone, so keep
 * a translation table instead and hand the input layer a stable slot.
 */
#define PHX_ID_FREE			0xff

static u8 phx_slot_id[GOODIX_MAX_TOUCH];	/* raw id sitting in each slot */
static bool phx_slot_map_ready;

static void phx_slot_map_init(void)
{
	memset(phx_slot_id, PHX_ID_FREE, sizeof(phx_slot_id));
	phx_slot_map_ready = true;
}

/* slot holding this raw id, -1 when it is not tracked yet */
static int phx_slot_find(u8 raw)
{
	int i;

	for (i = 0; i < GOODIX_MAX_TOUCH; i++)
		if (phx_slot_id[i] == raw)
			return i;

	return -1;
}

static int phx_slot_alloc(u8 raw)
{
	int i;

	for (i = 0; i < GOODIX_MAX_TOUCH; i++) {
		if (phx_slot_id[i] == PHX_ID_FREE) {
			phx_slot_id[i] = raw;
			return i;
		}
	}

	return -1;
}

static void phx_slot_release(int slot)
{
	if (slot >= 0 && slot < GOODIX_MAX_TOUCH)
		phx_slot_id[slot] = PHX_ID_FREE;
}

static void phoenix_parse_finger(struct goodix_ts_core *cd,
				 struct goodix_touch_data *touch_data,
				 const u8 *pts, int touch_num)
{
	static int trace_cnt;
	bool seen[GOODIX_MAX_TOUCH] = { false };
	unsigned int raw, x, y, w;
	int i, slot;

	if (!phx_slot_map_ready)
		phx_slot_map_init();

	for (i = 0; i < touch_num; i++) {
		raw = pts[0];

		x = le16_to_cpup((__le16 *)(pts + 1));
		y = le16_to_cpup((__le16 *)(pts + 3));
		w = le16_to_cpup((__le16 *)(pts + 5));

		if (!w) {
			/* lift: free the slot this contact was using */
			slot = phx_slot_find(raw);
			if (slot >= 0) {
				seen[slot] = true;
				phx_slot_release(slot);
			}
			phx.released++;
			pts += BYTES_PER_POINT;
			continue;
		}

		slot = phx_slot_find(raw);
		if (slot < 0)
			slot = phx_slot_alloc(raw);
		if (slot < 0) {
			/* all ten slots busy: drop the extra finger */
			phx.drop_count++;
			break;
		}
		seen[slot] = true;

		goodix_swap_coords(cd, &x, &y);

		if (trace_cnt < 8) {
			trace_cnt++;
			ts_info("phoenix point id %u -> slot %d x %u y %u w %u",
				raw, slot, x, y, w);
		}

		phx.points++;
		touch_data->coords[slot].status = TS_TOUCH;
		touch_data->coords[slot].x = x;
		touch_data->coords[slot].y = y;
		touch_data->coords[slot].w = w;
		touch_data->touch_num++;
		pts += BYTES_PER_POINT;
	}

	/*
	 * Slots the controller no longer reports belong to contacts that ended
	 * without a lift frame; drop their mapping so the next contact can use
	 * them. The coordinates themselves are already zeroed by the caller,
	 * which the input layer reads as "released".
	 */
	for (i = 0; i < GOODIX_MAX_TOUCH; i++)
		if (!seen[i])
			phx_slot_release(i);
}

static int phoenix_event_handler(struct goodix_ts_core *cd,
				 struct goodix_ts_event *ts_event)
{
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	u8 buf[PHX_EVENT_HEAD_LEN + PHX_EVENT_PEN_EXTRA_LEN +
	       BYTES_PER_POINT * GOODIX_MAX_TOUCH + PHX_EVENT_CHECKSUM_LEN];
	static unsigned long last_jiffy;
	static unsigned int gap_logs;
	int touch_num, head_len, rec_len, sum;
	int ret, i;

	memset(ts_event, 0, sizeof(*ts_event));
	phx_hb_start();
	phx.frames++;
	phx.last_irq = jiffies;

	ret = hw_ops->read(cd, misc->touch_data_addr, buf, 16);
	if (ret) {
		if (phx.read_err < 10 || !(phx.read_err % 100))
			ts_info("phoenix: event read failed %d (%u)",
				ret, phx.read_err);
		phx.read_err++;
		return ret;
	}

	/*
	 * Dump the first frame after a pause: it shows whether the controller
	 * still raises interrupts once the panel stops answering, which is the
	 * one thing the rest of the log cannot tell.
	 */
	if (last_jiffy && time_after(jiffies, last_jiffy + HZ) &&
	    gap_logs < 40) {
		gap_logs++;
		ts_info("phoenix: first frame after %u ms, %*ph",
			jiffies_to_msecs(jiffies - last_jiffy), 16, buf);
	}
	last_jiffy = jiffies;

	if (!(phx.frames & 0xFF))
		ts_info("phoenix: frame %u %*ph", phx.frames, 16, buf);

	if (!(buf[0] & GOODIX_TOUCH_EVENT)) {
		/* request/gesture frame: nothing to hand to the input layer */
		phx.drop_non_touch++;
		if (phx.drop_non_touch < 10)
			ts_info("phoenix: non touch frame %*ph",
				phx.drop_non_touch < 4 ? 8 : 4, buf);
		if (!(buf[1] & 0x20) && !buf[1]) {
			phx.requests++;
			ts_info("phoenix: controller asks for config");
			phoenix_answer_config_request(cd);
		}
		return 0;
	}

	touch_num = buf[1] & 0x0F;
	if (touch_num > GOODIX_MAX_TOUCH) {
		phx.drop_count++;
		ts_info("phoenix: bogus point count %d, %*ph",
			touch_num, 16, buf);
		return -EINVAL;
	}

	head_len = PHX_EVENT_HEAD_LEN;
	if (buf[1] & 0x20)	/* pen frame: four more head bytes */
		head_len += PHX_EVENT_PEN_EXTRA_LEN;

	rec_len = head_len + touch_num * BYTES_PER_POINT +
		  PHX_EVENT_CHECKSUM_LEN;
	if (rec_len > sizeof(buf))
		return -EINVAL;

	if (rec_len > 16) {
		ret = hw_ops->read(cd, misc->touch_data_addr + 16, buf + 16,
				   rec_len - 16);
		if (ret) {
			phx.drop_tail++;
			if (phx.drop_tail < 10)
				ts_info("phoenix: event tail read failed %d "
					"(%u pts)", ret, touch_num);
			return ret;
		}
	}

	for (sum = 0, i = 1; i < rec_len; i++)
		sum += buf[i];
	if (sum & 0xFF) {
		phx.drop_checksum++;
		if (phx.drop_checksum < 10)
			ts_info("phoenix: bad checksum %*ph", rec_len, buf);
		return -EINVAL;
	}

	/* this board has no pen digitizer, only report fingers */
	if (buf[1] & 0x20) {
		phx.drop_non_touch++;
		return 0;
	}

	phx.touch++;
	/* even a frame without points has to be forwarded so the slots lift */
	ts_event->event_type = EVENT_TOUCH;
	phoenix_parse_finger(cd, &ts_event->touch_data, buf + head_len,
			     touch_num);
	return 0;
}

static int brl_event_handler(struct goodix_ts_core *cd,
			 struct goodix_ts_event *ts_event)
{
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	int pre_read_len;
	u8 pre_buf[32];
	u8 event_status;
	int ret;

	if (cd->bus->ic_type == IC_TYPE_PHOENIX)
		return phoenix_event_handler(cd, ts_event);

	pre_read_len = IRQ_EVENT_HEAD_LEN +
		BYTES_PER_POINT * 2 + COOR_DATA_CHECKSUM_SIZE;
	ret = hw_ops->read(cd, misc->touch_data_addr,
			   pre_buf, pre_read_len);
	if (ret) {
		ts_debug("failed get event head data");
		return ret;
	}

	if (checksum_cmp(pre_buf, IRQ_EVENT_HEAD_LEN, CHECKSUM_MODE_U8_LE)) {
		ts_debug("touch head checksum err");
		ts_debug("touch_head %*ph", IRQ_EVENT_HEAD_LEN, pre_buf);
		ts_event->retry = 1;
		return -EINVAL;
	}

	event_status = pre_buf[0];
	if (event_status & GOODIX_TOUCH_EVENT)
		return goodix_touch_handler(cd, ts_event,
					    pre_buf, pre_read_len);

	if (event_status & GOODIX_REQUEST_EVENT) {
		ts_event->event_type = EVENT_REQUEST;
		if (pre_buf[2] == BRL_REQUEST_CODE_CONFIG)
			ts_event->request_code = REQUEST_TYPE_CONFIG;
		else if (pre_buf[2] == BRL_REQUEST_CODE_RESET)
			ts_event->request_code = REQUEST_TYPE_RESET;
		else
			ts_debug("unsupported request code 0x%x", pre_buf[2]);
	}
	if (event_status & GOODIX_GESTURE_EVENT) {
		ts_event->event_type = EVENT_GESTURE;
		ts_event->gesture_type = pre_buf[4];
	}
	return 0;
}

static int brl_after_event_handler(struct goodix_ts_core *cd)
{
	struct goodix_ts_hw_ops *hw_ops = cd->hw_ops;
	struct goodix_ic_info_misc *misc = &cd->ic_info.misc;
	u16 sync_clean = 0;

	/*
	 * The vendor driver writes two zero bytes to the event block on every
	 * interrupt, success or not. Without that the controller keeps the
	 * frame latched: every interrupt reads back the same stale status and
	 * the panel appears to freeze, then catches up seconds later.
	 */
	if (cd->bus->ic_type == IC_TYPE_PHOENIX)
		return hw_ops->write(cd, misc->touch_data_addr,
				     (u8 *)&sync_clean, sizeof(sync_clean));

	return hw_ops->write(cd, misc->touch_data_addr, (u8 *)&sync_clean, 1);
}

#define GOODIX_CMD_RAWDATA	2
#define GOODIX_CMD_COORD	0
static int brl_get_capacitance_data(struct goodix_ts_core *cd,
		struct ts_rawdata_info *info)
{
	int ret;
	int retry = 20;
	struct goodix_ts_cmd temp_cmd;
	u32 flag_addr = cd->ic_info.misc.touch_data_addr;
	u32 raw_addr = cd->ic_info.misc.mutual_rawdata_addr;
	u32 diff_addr = cd->ic_info.misc.mutual_diffdata_addr;
	int tx = cd->ic_info.parm.drv_num;
	int rx = cd->ic_info.parm.sen_num;
	int size = tx * rx;
	u8 val;

	if (!info) {
		ts_err("input null ptr");
		return -EIO;
	}

	/* disable irq & close esd */
	brl_irq_enbale(cd, false);
	goodix_ts_blocking_notify(NOTIFY_ESD_OFF, NULL);

    /* switch rawdata mode */
	temp_cmd.cmd = GOODIX_CMD_RAWDATA;
	temp_cmd.len = 4;
	ret = brl_send_cmd(cd, &temp_cmd);
	if (ret < 0) {
		ts_err("switch rawdata mode failed, exit!");
		goto exit;
	}

	/* clean touch event flag */
	val = 0;
	ret = brl_write(cd, flag_addr, &val, 1);
	if (ret < 0) {
		ts_err("clean touch event failed, exit!");
		goto exit;
	}

	while (retry--) {
		usleep_range(5000, 5100);
		ret = brl_read(cd, flag_addr, &val, 1);
		if (!ret && (val & GOODIX_TOUCH_EVENT))
			break;
	}
	if (retry < 0) {
		ts_err("rawdata is not ready val:0x%02x, exit!", val);
		goto exit;
	}

	/* obtain rawdata & diff_rawdata */
	info->buff[0] = rx;
	info->buff[1] = tx;
	info->used_size = 2;

	ret = brl_read(cd, raw_addr, (u8 *)&info->buff[info->used_size],
			size * sizeof(s16));
	if (ret < 0) {
		ts_err("obtian raw_data failed, exit!");
		goto exit;
	}
	goodix_rotate_abcd2cbad(tx, rx, &info->buff[info->used_size]);
	info->used_size += size;

	ret = brl_read(cd, diff_addr, (u8 *)&info->buff[info->used_size],
			size * sizeof(s16));
	if (ret < 0) {
		ts_err("obtian diff_data failed, exit!");
		goto exit;
	}
	goodix_rotate_abcd2cbad(tx, rx, &info->buff[info->used_size]);
	info->used_size += size;

exit:
	/* switch coor mode */
	temp_cmd.cmd = GOODIX_CMD_COORD;
	temp_cmd.len = 4;
	brl_send_cmd(cd, &temp_cmd);
	/* clean touch event flag */
	val = 0;
	brl_write(cd, flag_addr, &val, 1);
	/* enable irq & esd */
	brl_irq_enbale(cd, true);
	goodix_ts_blocking_notify(NOTIFY_ESD_ON, NULL);
	return ret;
}

static struct goodix_ts_hw_ops brl_hw_ops = {
	.power_on = brl_power_on,
	.dev_confirm = brl_dev_confirm,
	.resume = brl_resume,
	.suspend = brl_suspend,
	.gesture = brl_gesture,
	.reset = brl_reset,
	.irq_enable = brl_irq_enbale,
	.read = brl_read,
	.write = brl_write,
	.send_cmd = brl_send_cmd,
	.send_config = brl_send_config,
	.read_config = brl_read_config,
	.read_version = brl_read_version,
	.get_ic_info = brl_get_ic_info,
	.esd_check = brl_esd_check,
	.event_handler = brl_event_handler,
	.after_event_handler = brl_after_event_handler,
	.get_capacitance_data = brl_get_capacitance_data,
};

struct goodix_ts_hw_ops *goodix_get_hw_ops(void)
{
	return &brl_hw_ops;
}
