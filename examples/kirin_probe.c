// SPDX-License-Identifier: GPL-2.0-only
/*
 * Harness for the loop-invariant example: probe the kirin PCIe driver once,
 * in an unknown device tree, and check the property where probe returns.
 */
#include "../kernel/pcie-kirin.c"
#include "../env/of_model.c"

int main(void)
{
	struct device_node own_node; /* the device's node, borrowed */
	struct platform_device pdev = { .dev = { .of_node = &own_node } };

	of_model_init();
	int ret = kirin_pcie_probe(&pdev);
	of_model_check_probe_exit(ret);
	return 0;
}
