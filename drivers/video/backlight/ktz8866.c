// SPDX-License-Identifier: GPL-2.0-only
/*
 * Backlight driver for the Kinetic KTZ8866
 *
 * Copyright (C) 2022, 2023 Jianhua Lu <lujianhua000@gmail.com>
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/fs.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/kernfs.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>
#include <linux/slab.h>
#include <linux/uidgid.h>

#include "ktz8866-pipa.h"

#define DEFAULT_BRIGHTNESS 1500
#define MAX_BRIGHTNESS 2047
#define REG_MAX 0x15

/* reg */
#define DEVICE_ID 0x01
#define BL_CFG1 0x02
#define BL_CFG2 0x03
#define BL_BRT_LSB 0x04
#define BL_BRT_MSB 0x05
#define BL_EN 0x08
#define LCD_BIAS_CFG1 0x09
#define LCD_BIAS_CFG2 0x0A
#define LCD_BIAS_CFG3 0x0B
#define LCD_BOOST_CFG 0x0C
#define OUTP_CFG 0x0D
#define OUTN_CFG 0x0E
#define FLAG 0x0F
#define BL_OPTION1 0x10
#define BL_OPTION2 0x11
#define PWM2DIG_LSBs 0x12
#define PWM2DIG_MSBs 0x13
#define BL_DIMMING 0x14
#define PWM_RAMP_TIME 0x15

/* definition */
#define BL_EN_BIT BIT(6)
#define LCD_BIAS_EN 0x9F
#define PWM_HYST 0x5

struct ktz8866 {
	struct i2c_client *client;
	struct regmap *regmap;
	struct regulator *vddpos;
	struct regulator *vddneg;
	struct device *pipa_parent;
	bool bias_on;
	bool led_on;
	bool pipa;
	struct gpio_desc *enable_gpio;
};

static void ktz8866_init(struct ktz8866 *ktz);

static void ktz8866_pipa_parent_release(struct device *dev)
{
	of_node_put(dev->of_node);
	kfree(dev);
}

/*
 * Vendor sepolicy labels /sys/devices/platform/soc/ae00000.qcom,mdss_mdp/
 * backlight(/.*)? as vendor_sysfs_graphics so untouched composer-service
 * can control brightness without Permission denied.
 */
static struct device *ktz8866_create_pipa_parent(struct device *i2c_dev)
{
	struct device *soc, *parent;
	int ret;

	soc = bus_find_device_by_name(&platform_bus_type, NULL, "soc");
	if (!soc)
		return NULL;

	parent = kzalloc(sizeof(*parent), GFP_KERNEL);
	if (!parent) {
		put_device(soc);
		return NULL;
	}

	parent->parent = soc;
	parent->release = ktz8866_pipa_parent_release;
	parent->of_node = of_node_get(i2c_dev->of_node);
	dev_set_name(parent, "ae00000.qcom,mdss_mdp");
	ret = device_register(parent);
	put_device(soc);
	if (ret) {
		put_device(parent);
		return NULL;
	}

	return parent;
}

static void ktz8866_set_sysfs_owner(struct backlight_device *bl)
{
	static const char *const rw_names[] = { "brightness", "bl_power" };
	struct iattr iattr = {
		.ia_valid = ATTR_UID | ATTR_GID | ATTR_MODE,
		.ia_uid = KUIDT_INIT(1000),
		.ia_gid = KGIDT_INIT(1000),
		.ia_mode = S_IFREG | 0664,
	};
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(rw_names); i++) {
		struct kernfs_node *kn;

		kn = kernfs_find_and_get(bl->dev.kobj.sd, rw_names[i]);
		if (kn) {
			kernfs_setattr(kn, &iattr);
			kernfs_put(kn);
		}
	}
}

static const struct regmap_config ktz8866_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = REG_MAX,
};

static int ktz8866_write(struct ktz8866 *ktz, unsigned int reg,
			 unsigned int val)
{
	return regmap_write(ktz->regmap, reg, val);
}

static int ktz8866_update_bits(struct ktz8866 *ktz, unsigned int reg,
			       unsigned int mask, unsigned int val)
{
	return regmap_update_bits(ktz->regmap, reg, mask, val);
}

static int ktz8866_bias_enable(struct ktz8866 *ktz)
{
	int ret;

	if (ktz->bias_on)
		return 0;

	ret = regulator_enable(ktz->vddpos);
	if (ret)
		return ret;
	ret = regulator_enable(ktz->vddneg);
	if (ret) {
		regulator_disable(ktz->vddpos);
		return ret;
	}
	ktz->bias_on = true;
	return 0;
}

static void ktz8866_bias_disable(struct ktz8866 *ktz)
{
	if (!ktz->bias_on)
		return;

	regulator_disable(ktz->vddneg);
	regulator_disable(ktz->vddpos);
	ktz->bias_on = false;
}

static int ktz8866_backlight_update_status(struct backlight_device *backlight_dev)
{
	struct ktz8866 *ktz = bl_get_data(backlight_dev);
	unsigned int brightness = backlight_get_brightness(backlight_dev);
	bool blank = backlight_is_blank(backlight_dev);

	/* Map Xiaomi pipa 0..4095 HBM logical brightness to 11-bit chip code. */
	if (ktz->pipa) {
		unsigned int index;

		brightness = min(brightness, 4095U);
		if (brightness <= 2047)
			index = brightness * 1700 / 2047;
		else
			index = (brightness - 2048) * (2047 - 1700) / 2047 + 1700;
		brightness = pipa_bl_level_remap[index];
	}

	if (brightness > 0 && !ktz->bias_on) {
		int ret = ktz8866_bias_enable(ktz);

		if (ret)
			return ret;
		ktz8866_init(ktz);
	}

	if (!ktz->led_on && brightness > 0) {
		ktz8866_update_bits(ktz, BL_EN, BL_EN_BIT, BL_EN_BIT);
		ktz->led_on = true;
	} else if (brightness == 0 && ktz->led_on) {
		ktz8866_update_bits(ktz, BL_EN, BL_EN_BIT, 0);
		ktz->led_on = false;
		usleep_range(10000, 10010);
	}

	/* Set brightness */
	ktz8866_write(ktz, BL_BRT_LSB, brightness & 0x7);
	ktz8866_write(ktz, BL_BRT_MSB, (brightness >> 3) & 0xFF);

	/* Release bias refcounts on panel blank so nt36532_unprepare cuts ±5.5V. */
	if (brightness == 0 && blank)
		ktz8866_bias_disable(ktz);

	return 0;
}

static const struct backlight_ops ktz8866_backlight_ops = {
	.options = BL_CORE_SUSPENDRESUME,
	.update_status = ktz8866_backlight_update_status,
};

static void ktz8866_init(struct ktz8866 *ktz)
{
	unsigned int val = 0;

	if (!of_property_read_u32(ktz->client->dev.of_node, "current-num-sinks", &val))
		ktz8866_write(ktz, BL_EN, BIT(val) - 1);
	else
		/* Enable all 6 current sinks if the number of current sinks isn't specified. */
		ktz8866_write(ktz, BL_EN, BIT(6) - 1);

	if (!of_property_read_u32(ktz->client->dev.of_node, "kinetic,current-ramp-delay-ms", &val)) {
		if (val <= 128)
			ktz8866_write(ktz, BL_CFG2, BIT(7) | (ilog2(val) << 3) | PWM_HYST);
		else
			ktz8866_write(ktz, BL_CFG2, BIT(7) | ((5 + val / 64) << 3) | PWM_HYST);
	}

	if (!of_property_read_u32(ktz->client->dev.of_node, "kinetic,led-enable-ramp-delay-ms", &val)) {
		if (val == 0)
			ktz8866_write(ktz, BL_DIMMING, 0);
		else {
			unsigned int ramp_off_time = ilog2(val) + 1;
			unsigned int ramp_on_time = ramp_off_time << 4;
			ktz8866_write(ktz, BL_DIMMING, ramp_on_time | ramp_off_time);
		}
	}

	if (of_property_read_bool(ktz->client->dev.of_node, "kinetic,enable-lcd-bias"))
		ktz8866_write(ktz, LCD_BIAS_CFG1, LCD_BIAS_EN);
}

static int ktz8866_probe(struct i2c_client *client)
{
	struct backlight_device *backlight_dev;
	struct backlight_properties props;
	struct ktz8866 *ktz;
	int ret = 0;

	ktz = devm_kzalloc(&client->dev, sizeof(*ktz), GFP_KERNEL);
	if (!ktz)
		return -ENOMEM;

	ktz->client = client;
	ktz->pipa = of_machine_is_compatible("xiaomi,pipa");
	ktz->regmap = devm_regmap_init_i2c(client, &ktz8866_regmap_config);
	if (IS_ERR(ktz->regmap))
		return dev_err_probe(&client->dev, PTR_ERR(ktz->regmap), "failed to init regmap\n");

	ktz->vddpos = devm_regulator_get(&client->dev, "vddpos");
	if (IS_ERR(ktz->vddpos))
		return dev_err_probe(&client->dev, PTR_ERR(ktz->vddpos),
				     "get regulator vddpos failed\n");
	ktz->vddneg = devm_regulator_get(&client->dev, "vddneg");
	if (IS_ERR(ktz->vddneg))
		return dev_err_probe(&client->dev, PTR_ERR(ktz->vddneg),
				     "get regulator vddneg failed\n");

	ret = ktz8866_bias_enable(ktz);
	if (ret)
		return dev_err_probe(&client->dev, ret,
				     "failed to enable bias regulators\n");

	ktz->enable_gpio = devm_gpiod_get_optional(&client->dev, "enable", GPIOD_OUT_HIGH);
	if (IS_ERR(ktz->enable_gpio)) {
		ktz8866_bias_disable(ktz);
		return PTR_ERR(ktz->enable_gpio);
	}

	if (ktz->pipa)
		ktz->pipa_parent = ktz8866_create_pipa_parent(&client->dev);

	memset(&props, 0, sizeof(props));
	props.type = BACKLIGHT_RAW;
	props.max_brightness = ktz->pipa ? 4095 : MAX_BRIGHTNESS;
	props.brightness = ktz->pipa ? 307 : DEFAULT_BRIGHTNESS;
	props.scale = BACKLIGHT_SCALE_LINEAR;

	backlight_dev = backlight_device_register(
			ktz->pipa ? "panel0-backlight" : "ktz8866-backlight",
			ktz->pipa_parent ? ktz->pipa_parent : &client->dev,
			ktz, &ktz8866_backlight_ops, &props);
	if (IS_ERR(backlight_dev)) {
		if (ktz->pipa_parent)
			device_unregister(ktz->pipa_parent);
		ktz8866_bias_disable(ktz);
		return dev_err_probe(&client->dev, PTR_ERR(backlight_dev),
				"failed to register backlight device\n");
	}

	if (ktz->pipa)
		ktz8866_set_sysfs_owner(backlight_dev);

	ktz8866_init(ktz);

	i2c_set_clientdata(client, backlight_dev);
	backlight_update_status(backlight_dev);

	return 0;
}

static void ktz8866_remove(struct i2c_client *client)
{
	struct backlight_device *backlight_dev = i2c_get_clientdata(client);
	struct ktz8866 *ktz = bl_get_data(backlight_dev);

	backlight_dev->props.brightness = 0;
	backlight_update_status(backlight_dev);
	backlight_device_unregister(backlight_dev);
	ktz8866_bias_disable(ktz);
	if (ktz->pipa_parent)
		device_unregister(ktz->pipa_parent);
}

static const struct i2c_device_id ktz8866_ids[] = {
	{ "ktz8866" },
	{}
};
MODULE_DEVICE_TABLE(i2c, ktz8866_ids);

static const struct of_device_id ktz8866_match_table[] = {
	{
		.compatible = "kinetic,ktz8866",
	},
	{},
};
MODULE_DEVICE_TABLE(of, ktz8866_match_table);

static struct i2c_driver ktz8866_driver = {
	.driver = {
		.name = "ktz8866",
		.of_match_table = ktz8866_match_table,
	},
	.probe = ktz8866_probe,
	.remove = ktz8866_remove,
	.id_table = ktz8866_ids,
};

module_i2c_driver(ktz8866_driver);

MODULE_DESCRIPTION("Kinetic KTZ8866 Backlight Driver");
MODULE_AUTHOR("Jianhua Lu <lujianhua000@gmail.com>");
MODULE_LICENSE("GPL");
