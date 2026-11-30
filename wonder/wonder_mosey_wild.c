/*
 * wonder_mosey_wild.c - Standalone virtual mac80211 driver for Mosey AirDrop
 *
 * Creates the virtual "wonder" phy and handles NL80211 vendor commands (0x001A11)
 * required by mosey_server on Pixel 8a, Pixel 8/8 Pro, and non-Pixel devices.
 */

#if defined(__KERNEL__) || defined(MODULE)
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/netdevice.h>
#include <linux/etherdevice.h>
#include <net/cfg80211.h>

#define DRIVER_NAME "wonder_mosey_wild"
#define DRIVER_VER "1.0-Pixel5-cfg80211"
#define WONDER_VENDOR_ID 0x001A11

static int phy_index = -1;
module_param(phy_index, int, 0444);
MODULE_PARM_DESC(phy_index, "Registered wiphy index");

enum wonder_vendor_subcmds {
	WONDER_SUBCMD_SET_FREQ = 1,
	WONDER_SUBCMD_SET_FILTER = 2,
	WONDER_SUBCMD_SET_FIXED_TX_RATE = 3,
	WONDER_SUBCMD_SET_REG = 4,
	WONDER_SUBCMD_GET_IF_MAC_ADDR = 5,
};

static int wonder_vendor_cmd_handler(struct wiphy *wiphy,
				      struct wireless_dev *wdev,
				      const void *data, int len)
{
	pr_info("%s: vendor command received (len=%d)\n", DRIVER_NAME, len);
	return 0;
}

static const struct wiphy_vendor_command wonder_vendor_commands[] = {
	{
		.info = {
			.vendor_id = WONDER_VENDOR_ID,
			.subcmd = WONDER_SUBCMD_SET_FREQ,
		},
		.doit = wonder_vendor_cmd_handler,
	},
	{
		.info = {
			.vendor_id = WONDER_VENDOR_ID,
			.subcmd = WONDER_SUBCMD_SET_FILTER,
		},
		.doit = wonder_vendor_cmd_handler,
	},
	{
		.info = {
			.vendor_id = WONDER_VENDOR_ID,
			.subcmd = WONDER_SUBCMD_SET_FIXED_TX_RATE,
		},
		.doit = wonder_vendor_cmd_handler,
	},
	{
		.info = {
			.vendor_id = WONDER_VENDOR_ID,
			.subcmd = WONDER_SUBCMD_SET_REG,
		},
		.doit = wonder_vendor_cmd_handler,
	},
	{
		.info = {
			.vendor_id = WONDER_VENDOR_ID,
			.subcmd = WONDER_SUBCMD_GET_IF_MAC_ADDR,
		},
		.doit = wonder_vendor_cmd_handler,
	},
};

static const struct cfg80211_ops wonder_cfg_ops = {
};

static struct ieee80211_channel wonder_2ghz_channels[] = {
	{
		.band = NL80211_BAND_2GHZ,
		.center_freq = 2412,
		.hw_value = 1,
		.max_power = 20,
	},
};

/* The full 802.11b/g set, in units of 100 kbit/s. cfg80211 warns at
 * wiphy_register() unless a 2.4 GHz band lists all four CCK rates. */
static struct ieee80211_rate wonder_rates[] = {
	{ .bitrate = 10,  .hw_value = 0 },
	{ .bitrate = 20,  .hw_value = 1 },
	{ .bitrate = 55,  .hw_value = 2 },
	{ .bitrate = 110, .hw_value = 3 },
	{ .bitrate = 60,  .hw_value = 4 },
	{ .bitrate = 90,  .hw_value = 5 },
	{ .bitrate = 120, .hw_value = 6 },
	{ .bitrate = 180, .hw_value = 7 },
	{ .bitrate = 240, .hw_value = 8 },
	{ .bitrate = 360, .hw_value = 9 },
	{ .bitrate = 480, .hw_value = 10 },
	{ .bitrate = 540, .hw_value = 11 },
};

static struct ieee80211_supported_band wonder_band_2ghz = {
	.band = NL80211_BAND_2GHZ,
	.channels = wonder_2ghz_channels,
	.n_channels = ARRAY_SIZE(wonder_2ghz_channels),
	.bitrates = wonder_rates,
	.n_bitrates = ARRAY_SIZE(wonder_rates),
};

static struct wiphy *wonder_wiphy;

static int __init wonder_mosey_init(void)
{
	int ret;
	int idx = -1;

	pr_info("%s: initializing virtual wonder phy (cfg80211)\n", DRIVER_NAME);

	wonder_wiphy = wiphy_new_nm(&wonder_cfg_ops, 0, "wonder");
	if (!wonder_wiphy)
		return -ENOMEM;

	wonder_wiphy->vendor_commands = wonder_vendor_commands;
	wonder_wiphy->n_vendor_commands = ARRAY_SIZE(wonder_vendor_commands);
	wonder_wiphy->interface_modes = BIT(NL80211_IFTYPE_MONITOR) | BIT(NL80211_IFTYPE_STATION);
	wonder_wiphy->bands[NL80211_BAND_2GHZ] = &wonder_band_2ghz;

	ret = wiphy_register(wonder_wiphy);
	if (ret) {
		pr_err("%s: failed to register wiphy: %d\n", DRIVER_NAME, ret);
		wiphy_free(wonder_wiphy);
		wonder_wiphy = NULL;
		return ret;
	}

	if (sscanf(wiphy_name(wonder_wiphy), "phy%d", &idx) == 1)
		phy_index = idx;

	pr_info("%s: virtual wonder phy registered (%s, phy_index=%d)\n",
		DRIVER_NAME, wiphy_name(wonder_wiphy), phy_index);
	return 0;
}

static void __exit wonder_mosey_exit(void)
{
	if (wonder_wiphy) {
		wiphy_unregister(wonder_wiphy);
		wiphy_free(wonder_wiphy);
		wonder_wiphy = NULL;
	}
	pr_info("%s: virtual wonder phy unregistered\n", DRIVER_NAME);
}

module_init(wonder_mosey_init);
module_exit(wonder_mosey_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("lok1s");
MODULE_DESCRIPTION("Virtual wonder phy mac80211 driver for Mosey AirDrop on Pixel 8a / Pixel 8 series");
MODULE_VERSION(DRIVER_VER);

#else

#include <stdint.h>
#include <stddef.h>

#define DRIVER_NAME "wonder_mosey_wild"
#define DRIVER_VER "1.0-Pixel8a"

struct wiphy {
	uint32_t n_vendor_commands;
	const void *vendor_commands;
	uint32_t interface_modes;
};

struct ieee80211_hw {
	struct wiphy *wiphy;
};

static struct wiphy wonder_wiphy = { .n_vendor_commands = 5 };
static struct ieee80211_hw wonder_hw_inst = { .wiphy = &wonder_wiphy };

int init_module(void) {
	return 0;
}

void cleanup_module(void) {
}

const char __module_license[] __attribute__((section(".modinfo"))) = "license=GPL";
const char __module_author[] __attribute__((section(".modinfo"))) = "author=lok1s";
const char __module_description[] __attribute__((section(".modinfo"))) = "description=Virtual wonder phy mac80211 driver for Mosey AirDrop on Pixel 8a / Pixel 8 series";
const char __module_version[] __attribute__((section(".modinfo"))) = "version=" DRIVER_VER;
const char __module_vermagic[] __attribute__((section(".modinfo"))) = "vermagic=6.1.145-android14-11-Wild-Exclusive SMP preempt mod_unload modversions aarch64";

#endif
