/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * env/kernel_stubs.h: the hand-written environment (part 2 of 2).
 *
 * Just enough of the kernel's types and services for the excerpts in
 * kernel/ to compile with clang and run under SeaHorn. NOT kernel code.
 *
 * [E3] Every service here that is not part of the device-tree reference
 * API takes no node references. Its results are nondeterministic within
 * the documented range (an allocation may fail, a lookup may fail, a
 * register read returns anything). Device references (get_device /
 * put_device) are a different counter and are not checked.
 */
#ifndef KERNEL_STUBS_H
#define KERNEL_STUBS_H

#include "of_model.h"
#include <stdlib.h>
#include <string.h>

/* ---- errno values used by the excerpts (include/uapi/asm-generic) ---- */
#define ENOENT 2
#define EIO 5
#define ENOMEM 12
#define ENODEV 19
#define EINVAL 22
#define EPROBE_DEFER 517

/* ---- Basic helpers ---- */
/* 0 or a negative error code */
static inline int nd_errno(void)
{
	int e = nd_int();
	assume(e <= 0);
	return e;
}
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define GFP_KERNEL 0
#define __iomem
#define u32 uint32_t
#define IS_ERR(p) ((unsigned long)(void *)(p) >= (unsigned long)-4095)
#define PTR_ERR(p) ((long)(p))

/* Logging is a no-op: it only formats node names. */
#define dev_err(dev, ...) ((void)(dev))
#define dev_warn(dev, ...) ((void)(dev))
#define dev_dbg(dev, ...) ((void)(dev))

/* ---- Devices ---- */
struct device {
	struct device *parent;
	struct device_node *of_node;
	void *platform_data;
	void *driver_data;
};
struct platform_device {
	struct device dev;
};
static inline void *dev_get_drvdata(const struct device *dev)
{
	return dev->driver_data;
}
static inline void platform_set_drvdata(struct platform_device *pdev,
					void *data)
{
	pdev->dev.driver_data = data;
}

/* An allocation may fail. */
static inline void *devm_kzalloc(struct device *dev, size_t size, int gfp)
{
	(void)dev;
	(void)gfp;
	if (nd_bool())
		return NULL;
	return calloc(1, size);
}

/* ---- Matching a node against a driver's table ---- */
struct of_device_id {
	const char *compatible; /* the kernel's is a char[128] */
	const void *data;
};
/* Returns NULL or one entry of the table (the table ends with {}). */
static const struct of_device_id *of_match_node(const struct of_device_id *matches,
					 const struct device_node *node);
static int of_alias_get_id(struct device_node *np, const char *stem);
/* Returns NULL or a platform device. The device reference it takes is not
 * modelled ([E3]). */
static struct platform_device *of_find_device_by_node(struct device_node *np);

/* ---- Components and runtime PM (for the mediatek excerpt) ---- */
struct component_match;
struct component_master_ops;
struct component_ops;
/* drivers/gpu/drm/drm_of.c: takes a node reference that the match owns;
 * the match is a devres resource of `master` ([E5]). */
static void drm_of_component_match_add(struct device *master,
				struct component_match **matchptr,
				int (*compare)(struct device *, void *),
				struct device_node *node);
static int component_master_add_with_match(struct device *parent,
				    const struct component_master_ops *ops,
				    struct component_match *match);
static int component_add(struct device *dev, const struct component_ops *ops);
#define pm_runtime_enable(dev) ((void)(dev))
#define pm_runtime_disable(dev) ((void)(dev))

#endif
