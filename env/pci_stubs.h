/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * env/pci_stubs.h: environment for the kirin PCIe excerpt. NOT kernel code.
 * [E3] None of these services takes a device-tree reference; results are
 * nondeterministic.
 */
#ifndef PCI_STUBS_H
#define PCI_STUBS_H

#include "kernel_stubs.h"

struct dw_pcie_ops;
struct dw_pcie_host_ops;
struct dw_pcie_ops { int unused; };
struct dw_pcie_host_ops { int unused; };
struct dw_pcie_rp {
	const struct dw_pcie_host_ops *ops;
};
struct dw_pcie {
	struct device *dev;
	const struct dw_pcie_ops *ops;
	struct dw_pcie_rp pp;
};
static inline int dw_pcie_host_init(struct dw_pcie_rp *pp)
{
	(void)pp;
	return nd_errno();
}

struct regmap;
struct regmap_config {
	const char *name;
	int reg_bits;
	int val_bits;
	int reg_stride;
};
/* May return an error pointer. */
static inline void __iomem *
devm_platform_ioremap_resource_byname(struct platform_device *pdev,
				      const char *name)
{
	(void)pdev;
	(void)name;
	return nd_ptr();
}
static inline struct regmap *
devm_regmap_init_mmio(struct device *dev, void __iomem *regs,
		      const struct regmap_config *config)
{
	(void)dev;
	(void)regs;
	(void)config;
	return (struct regmap *)nd_ptr();
}

/* GPIOs: a count, a number, or a negative error. */
static inline int gpiod_count(struct device *dev, const char *con_id)
{
	(void)dev;
	(void)con_id;
	return nd_int();
}
static inline int of_get_named_gpio(const struct device_node *np,
				    const char *list_name, int index)
{
	(void)np;
	(void)list_name;
	(void)index;
	return nd_int();
}
static inline bool gpio_is_valid(int number)
{
	return number >= 0;
}

/* Returns devfn or a negative error. */
static inline int of_pci_get_devfn(struct device_node *np)
{
	(void)np;
	return nd_int();
}
#define PCI_SLOT(devfn) (((devfn) >> 3) & 0x1f)

static inline const void *of_device_get_match_data(const struct device *dev)
{
	(void)dev;
	return nd_ptr();
}
/* An allocation may fail. */
static inline const char *devm_kstrdup_const(struct device *dev,
					     const char *s, int gfp)
{
	(void)dev;
	(void)gfp;
	return nd_bool() ? NULL : s;
}
/* Formatting a name is irrelevant to references. */
#define sprintf(buf, ...) ((buf)[0] = '\0')

#endif
