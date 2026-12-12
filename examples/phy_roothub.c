// SPDX-License-Identifier: GPL-2.0-only
/*
 * Harness for step 5: the USB core collects the PHYs of a host controller
 * by index, through the PHY core. Call usb_phy_roothub_alloc() once, in an
 * unknown device tree, and check that it holds no node reference when it
 * returns, whatever it returns: the roothub keeps phys, not nodes.
 */
#include "../kernel/usb-core-phy.c"
#include "../env/of_model.c"

int main(void)
{
	struct device_node own_node; /* the controller's node, borrowed */
	struct device dev = { .of_node = &own_node };

	of_model_init();
	usb_phy_roothub_alloc(&dev);
	of_model_check_balanced();
	return 0;
}
