// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * phy-core.c  --  Generic Phy framework.
 *
 * Copyright (C) 2013 Texas Instruments Incorporated - http://www.ti.com
 *
 * Author: Kishon Vijay Abraham I <kishon@ti.com>
 */
/*
 * Excerpt from Linux v6.6, drivers/phy/phy-core.c, for the SeaHorn
 * tutorial. Each block below is verbatim from the line range given in its
 * "v6.6 lines" comment, except where marked DEVIATION. The kernel
 * #includes are replaced by the tutorial's environment.
 *
 * Build with -DTUTORIAL_FIX for the usb-nop-xceiv fix and with
 * -DTUTORIAL_FIX2 for the provider-lookup fix (step 5).
 */
#include "../env/kernel_stubs.h" /* DEVIATION: replaces the #includes */
#include "../env/phy_stubs.h"    /* DEVIATION: replaces linux/phy/phy.h */

/* v6.6 lines 25-35 */
static DEFINE_MUTEX(phy_provider_mutex);
static LIST_HEAD(phy_provider_list);
static LIST_HEAD(phys);
static DEFINE_IDA(phy_ida);

static void devm_phy_release(struct device *dev, void *res)
{
	struct phy *phy = *(struct phy **)res;

	phy_put(dev, phy);
}

/* v6.6 lines 133-148 */
static struct phy_provider *of_phy_provider_lookup(struct device_node *node)
{
	struct phy_provider *phy_provider;
	struct device_node *child;

	list_for_each_entry(phy_provider, &phy_provider_list, list) {
		if (phy_provider->dev->of_node == node)
			return phy_provider;

#ifndef TUTORIAL_FIX2
		for_each_child_of_node(phy_provider->children, child)
			if (child == node)
				return phy_provider;
#else /* DEVIATION: the second fix of step 5, not in v6.6 */
		for_each_child_of_node(phy_provider->children, child)
			if (child == node) {
				of_node_put(child);
				return phy_provider;
			}
#endif
	}

	return ERR_PTR(-EPROBE_DEFER);
}

/* v6.6 lines 567-606 */
static struct phy *_of_phy_get(struct device_node *np, int index)
{
	int ret;
	struct phy_provider *phy_provider;
	struct phy *phy = NULL;
	struct of_phandle_args args;

	ret = of_parse_phandle_with_args(np, "phys", "#phy-cells",
		index, &args);
	if (ret)
		return ERR_PTR(-ENODEV);

	/* This phy type handled by the usb-phy subsystem for now */
#ifndef TUTORIAL_FIX
	if (of_device_is_compatible(args.np, "usb-nop-xceiv"))
		return ERR_PTR(-ENODEV);
#else /* DEVIATION: the fix of step 5, not in v6.6 */
	if (of_device_is_compatible(args.np, "usb-nop-xceiv")) {
		of_node_put(args.np);
		return ERR_PTR(-ENODEV);
	}
#endif

	mutex_lock(&phy_provider_mutex);
	phy_provider = of_phy_provider_lookup(args.np);
	if (IS_ERR(phy_provider) || !try_module_get(phy_provider->owner)) {
		phy = ERR_PTR(-EPROBE_DEFER);
		goto out_unlock;
	}

	if (!of_device_is_available(args.np)) {
		dev_warn(phy_provider->dev, "Requested PHY is disabled\n");
		phy = ERR_PTR(-ENODEV);
		goto out_put_module;
	}

	phy = phy_provider->of_xlate(phy_provider->dev, &args);

out_put_module:
	module_put(phy_provider->owner);

out_unlock:
	mutex_unlock(&phy_provider_mutex);
	of_node_put(args.np);

	return phy;
}

/* v6.6 lines 905-937 */
struct phy *devm_of_phy_get_by_index(struct device *dev, struct device_node *np,
				     int index)
{
	struct phy **ptr, *phy;
	struct device_link *link;

	ptr = devres_alloc(devm_phy_release, sizeof(*ptr), GFP_KERNEL);
	if (!ptr)
		return ERR_PTR(-ENOMEM);

	phy = _of_phy_get(np, index);
	if (IS_ERR(phy)) {
		devres_free(ptr);
		return phy;
	}

	if (!try_module_get(phy->ops->owner)) {
		devres_free(ptr);
		return ERR_PTR(-EPROBE_DEFER);
	}

	get_device(&phy->dev);

	*ptr = phy;
	devres_add(dev, ptr);

	link = device_link_add(dev, &phy->dev, DL_FLAG_STATELESS);
	if (!link)
		dev_dbg(dev, "failed to create device link to %s\n",
			dev_name(phy->dev.parent));

	return phy;
}
