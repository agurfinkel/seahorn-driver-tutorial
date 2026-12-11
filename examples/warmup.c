// SPDX-License-Identifier: GPL-2.0-only
/*
 * Step 1, the warm-up: a made-up probe, written in kernel style for this
 * tutorial (not kernel code). It looks up a child node, and leaks it on one
 * error path unless built with -DTUTORIAL_FIX.
 */
#include "../env/kernel_stubs.h"

static int toy_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *ports;

	ports = of_get_child_by_name(dev->of_node, "ports");
	if (!ports)
		return -ENODEV;

	if (!of_device_is_available(ports)) {
#ifdef TUTORIAL_FIX
		of_node_put(ports);
#endif
		return -ENODEV;
	}

	/* ... use ports ... */
	of_node_put(ports);
	return 0;
}

#include "../env/of_model.c"

int main(void)
{
	struct device_node own_node; /* the device's node, borrowed */
	struct platform_device pdev = { .dev = { .of_node = &own_node } };

	of_model_init();
	int ret = toy_probe(&pdev);
	of_model_check_probe_exit(ret);
	return 0;
}
