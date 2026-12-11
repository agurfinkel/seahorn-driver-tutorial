// SPDX-License-Identifier: GPL-2.0-only
/*
 * Harness for steps 2 and 3: probe the mediatek ovl_adaptor driver once,
 * in an unknown device tree, and check the property where probe returns.
 */
#include "../kernel/mtk_disp_ovl_adaptor.c"
#include "../env/of_model.c"

int main(void)
{
	/* The device hierarchy the driver reads in ovl_adaptor_comp_init():
	 * dev->parent->parent->of_node->parent. Its nodes are borrowed. */
	struct device_node mmsys_node = { .parent = nd_ptr() };
	struct device mmsys = { .of_node = &mmsys_node };
	struct device drm = { .parent = &mmsys };
	struct platform_device pdev = { .dev = { .parent = &drm } };

	of_model_init();
	int ret = mtk_disp_ovl_adaptor_probe(&pdev);
	of_model_check_probe_exit(ret);
	return 0;
}
