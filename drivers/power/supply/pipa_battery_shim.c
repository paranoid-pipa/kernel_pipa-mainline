// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal Phase 1 battery power_supply shim for Xiaomi Pad 6 (pipa).
 *
 * Exposes /sys/class/power_supply/battery with safe static defaults plus
 * charging_enabled and battery_charging_enabled sysfs controls so untouched
 * vendor.lineage.health-service.default registers IChargingControl/default
 * instead of spinning and triggering a system_server Watchdog kill during
 * bring-up. Replace with real PM8150B FG / BQ27z561 support in Phase 2.
 */

#include <linux/atomic.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernfs.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/sysfs.h>
#include <linux/uidgid.h>

#include "../../base/base.h"

static atomic_t pipa_charging_enabled = ATOMIC_INIT(1);
static struct device *pipa_bat_chain[4];
static struct platform_device *pipa_bat_pdev;
static struct power_supply *pipa_bat_psy;
static struct class *pipa_qcom_bat_class;

static void pipa_bat_dev_release(struct device *dev)
{
	kfree(dev);
}

static struct device *pipa_bat_create_parent(void)
{
	static const char *const names[4] = {
		"c440000.qcom,spmi",
		"spmi-0",
		"spmi0-02",
		"c440000.qcom,spmi:qcom,pm8150b@2:qcom,qpnp-smb5",
	};
	struct device *parent;
	int i;

	parent = bus_find_device_by_name(&platform_bus_type, NULL, "soc");
	if (!parent)
		return NULL;

	for (i = 0; i < ARRAY_SIZE(names); i++) {
		struct device *dev = kzalloc(sizeof(*dev), GFP_KERNEL);
		int ret;

		if (!dev)
			goto err_unwind;

		dev->parent = parent;
		dev->release = pipa_bat_dev_release;
		dev_set_name(dev, "%s", names[i]);
		ret = device_register(dev);
		if (ret) {
			put_device(dev);
			goto err_unwind;
		}
		if (i == 0)
			put_device(parent);
		pipa_bat_chain[i] = dev;
		parent = dev;
	}

	return parent;

err_unwind:
	if (i == 0)
		put_device(parent);
	while (--i >= 0) {
		device_unregister(pipa_bat_chain[i]);
		pipa_bat_chain[i] = NULL;
	}
	return NULL;
}

static void pipa_bat_destroy_parent(void)
{
	int i;

	for (i = ARRAY_SIZE(pipa_bat_chain) - 1; i >= 0; i--) {
		if (pipa_bat_chain[i]) {
			device_unregister(pipa_bat_chain[i]);
			pipa_bat_chain[i] = NULL;
		}
	}
}

static ssize_t input_suspend_show(const struct class *class,
				  const struct class_attribute *attr,
				  char *buf)
{
	return sysfs_emit(buf, "%d\n", atomic_read(&pipa_charging_enabled) ? 0 : 1);
}

static ssize_t input_suspend_store(const struct class *class,
				   const struct class_attribute *attr,
				   const char *buf, size_t count)
{
	bool suspend;
	int ret;

	ret = kstrtobool(buf, &suspend);
	if (ret)
		return ret;

	atomic_set(&pipa_charging_enabled, suspend ? 0 : 1);
	if (pipa_bat_psy)
		power_supply_changed(pipa_bat_psy);
	return count;
}
static CLASS_ATTR_RW(input_suspend);

static ssize_t charging_enabled_show(struct device *dev,
				     struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", atomic_read(&pipa_charging_enabled));
}

static ssize_t charging_enabled_store(struct device *dev,
				      struct device_attribute *attr,
				      const char *buf, size_t count)
{
	bool enable;
	int ret;

	ret = kstrtobool(buf, &enable);
	if (ret)
		return ret;

	atomic_set(&pipa_charging_enabled, enable ? 1 : 0);
	if (pipa_bat_psy)
		power_supply_changed(pipa_bat_psy);
	return count;
}

static struct device_attribute dev_attr_charging_enabled =
	__ATTR(charging_enabled, 0664,
	       charging_enabled_show, charging_enabled_store);
static struct device_attribute dev_attr_battery_charging_enabled =
	__ATTR(battery_charging_enabled, 0664,
	       charging_enabled_show, charging_enabled_store);

static struct attribute *pipa_battery_attrs[] = {
	&dev_attr_charging_enabled.attr,
	&dev_attr_battery_charging_enabled.attr,
	NULL,
};
ATTRIBUTE_GROUPS(pipa_battery);

static const enum power_supply_property pipa_battery_props[] = {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_TECHNOLOGY,
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_CURRENT_NOW,
	POWER_SUPPLY_PROP_TEMP,
	POWER_SUPPLY_PROP_CHARGE_FULL,
	POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN,
};

static int pipa_battery_get_property(struct power_supply *psy,
				     enum power_supply_property psp,
				     union power_supply_propval *val)
{
	switch (psp) {
	case POWER_SUPPLY_PROP_STATUS:
		val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		break;
	case POWER_SUPPLY_PROP_HEALTH:
		val->intval = POWER_SUPPLY_HEALTH_GOOD;
		break;
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = 1;
		break;
	case POWER_SUPPLY_PROP_TECHNOLOGY:
		val->intval = POWER_SUPPLY_TECHNOLOGY_LIPO;
		break;
	case POWER_SUPPLY_PROP_CAPACITY:
		val->intval = 80;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		val->intval = 4000000;
		break;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		val->intval = 0;
		break;
	case POWER_SUPPLY_PROP_TEMP:
		val->intval = 250;
		break;
	case POWER_SUPPLY_PROP_CHARGE_FULL:
	case POWER_SUPPLY_PROP_CHARGE_FULL_DESIGN:
		val->intval = 8840000;
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

static const struct power_supply_desc pipa_battery_desc = {
	.name = "battery",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = pipa_battery_props,
	.num_properties = ARRAY_SIZE(pipa_battery_props),
	.get_property = pipa_battery_get_property,
};

static int __init pipa_battery_shim_init(void)
{
	struct power_supply_config cfg = {
		.attr_grp = pipa_battery_groups,
	};

	struct device *parent;

	if (!of_machine_is_compatible("xiaomi,pipa"))
		return 0;

	/*
	 * Place battery under the exact stock PM8150B SMB5 sysfs path so
	 * untouched vendor genfscon labels it vendor_sysfs_battery_supply
	 * for android.hardware.health-service.qti.
	 */
	parent = pipa_bat_create_parent();
	if (!parent) {
		pipa_bat_pdev = platform_device_register_simple("pipa-battery-shim", -1,
								NULL, 0);
		if (IS_ERR(pipa_bat_pdev))
			return PTR_ERR(pipa_bat_pdev);
		parent = &pipa_bat_pdev->dev;
	}

	pipa_bat_psy = power_supply_register(parent, &pipa_battery_desc, &cfg);
	if (IS_ERR(pipa_bat_psy)) {
		int ret = PTR_ERR(pipa_bat_psy);

		pipa_bat_psy = NULL;
		if (pipa_bat_pdev) {
			platform_device_unregister(pipa_bat_pdev);
			pipa_bat_pdev = NULL;
		} else {
			pipa_bat_destroy_parent();
		}
		pr_err("pipa-battery-shim: register failed: %d\n", ret);
		return ret;
	}

	{
		static const char *const rw_names[] = {
			"charging_enabled",
			"battery_charging_enabled",
		};
		struct iattr iattr = {
			.ia_valid = ATTR_UID | ATTR_GID | ATTR_MODE,
			.ia_uid = KUIDT_INIT(1000),
			.ia_gid = KGIDT_INIT(1000),
			.ia_mode = S_IFREG | 0664,
		};
		unsigned int i;

		for (i = 0; i < ARRAY_SIZE(rw_names); i++) {
			struct kernfs_node *kn;

			kn = kernfs_find_and_get(pipa_bat_psy->dev.kobj.sd,
						 rw_names[i]);
			if (kn) {
				kernfs_setattr(kn, &iattr);
				kernfs_put(kn);
			}
		}
	}

	pipa_qcom_bat_class = class_create("qcom-battery");
	if (IS_ERR(pipa_qcom_bat_class)) {
		pr_warn("pipa-battery-shim: qcom-battery class failed: %ld\n",
			PTR_ERR(pipa_qcom_bat_class));
		pipa_qcom_bat_class = NULL;
	} else {
		int rc = class_create_file(pipa_qcom_bat_class,
					   &class_attr_input_suspend);
		if (rc) {
			pr_warn("pipa-battery-shim: input_suspend create failed: %d\n", rc);
			class_destroy(pipa_qcom_bat_class);
			pipa_qcom_bat_class = NULL;
		} else {
			struct subsys_private *sp = class_to_subsys(pipa_qcom_bat_class);
			struct iattr iattr = {
				.ia_valid = ATTR_UID | ATTR_GID | ATTR_MODE,
				.ia_uid = KUIDT_INIT(1000),
				.ia_gid = KGIDT_INIT(1000),
				.ia_mode = S_IFREG | 0664,
			};

			if (sp) {
				struct kernfs_node *kn =
					kernfs_find_and_get(sp->subsys.kobj.sd,
							    "input_suspend");
				if (kn) {
					kernfs_setattr(kn, &iattr);
					kernfs_put(kn);
				}
				subsys_put(sp);
			}
			pr_info("pipa-battery-shim: registered /sys/class/qcom-battery/input_suspend\n");
		}
	}

	pr_info("pipa-battery-shim: registered /sys/class/power_supply/battery\n");
	return 0;
}
late_initcall(pipa_battery_shim_init);

static void __exit pipa_battery_shim_exit(void)
{
	if (pipa_qcom_bat_class) {
		class_remove_file(pipa_qcom_bat_class, &class_attr_input_suspend);
		class_destroy(pipa_qcom_bat_class);
	}
	if (pipa_bat_psy)
		power_supply_unregister(pipa_bat_psy);
	if (pipa_bat_pdev)
		platform_device_unregister(pipa_bat_pdev);
	pipa_bat_destroy_parent();
}
module_exit(pipa_battery_shim_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Minimal Phase 1 battery power_supply shim for Xiaomi Pad 6");
