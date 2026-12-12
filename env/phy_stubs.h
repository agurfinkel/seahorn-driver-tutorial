/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * env/phy_stubs.h: environment for the PHY core excerpts (step 5). NOT
 * kernel code.
 *
 * [E3] None of these services takes a device-tree reference; results are
 * nondeterministic. Device and module references (get_device,
 * try_module_get) are other counters and are not checked.
 *
 * [E6] The registered PHY providers are unknown. The model keeps no
 * provider list: walking it (list_for_each_entry() in
 * of_phy_provider_lookup()) yields any number of providers, each with an
 * arbitrary device node and an arbitrary node of children. A provider's
 * of_xlate() callback returns a phy or an error and takes no node
 * reference, like of_phy_simple_xlate().
 */
#ifndef PHY_STUBS_H
#define PHY_STUBS_H

#include "kernel_stubs.h"

#define ERR_PTR(err) ((void *)(long)(err))
#define IS_ENABLED(option) (option)
#define CONFIG_GENERIC_PHY 1
#define dev_name(dev) ((void)(dev), "dev")

/* ---- Lists: only what the excerpts use ---- */
struct list_head {
	struct list_head *next, *prev;
};
#define LIST_HEAD(name) struct list_head name = { &(name), &(name) }
static inline void INIT_LIST_HEAD(struct list_head *list)
{
	list->next = list;
	list->prev = list;
}
static inline void list_add_tail(struct list_head *new,
				 struct list_head *head)
{
	struct list_head *prev = head->prev;
	head->prev = new;
	new->next = head;
	new->prev = prev;
	prev->next = new;
}

/* ---- Locks and modules: one thread, every module loaded or not ---- */
struct mutex {
	int unused;
};
#define DEFINE_MUTEX(name) struct mutex name
#define mutex_lock(m) ((void)(m))
#define mutex_unlock(m) ((void)(m))
struct ida {
	int unused;
};
#define DEFINE_IDA(name) struct ida name
struct module;
static inline bool try_module_get(struct module *module)
{
	(void)module;
	return nd_bool();
}
#define module_put(module) ((void)(module))
#define get_device(dev) ((void)(dev))

/* ---- Devres: an allocation may fail ---- */
typedef void (*dr_release_t)(struct device *dev, void *res);
static inline void *devres_alloc(dr_release_t release, size_t size, int gfp)
{
	(void)release;
	(void)gfp;
	if (nd_bool())
		return NULL;
	return calloc(1, size);
}
#define devres_add(dev, res) ((void)(dev), (void)(res))
#define devres_free(res) ((void)(res))
struct device_link;
#define DL_FLAG_STATELESS 1
static inline struct device_link *device_link_add(struct device *consumer,
						  struct device *supplier,
						  int flags)
{
	(void)consumer;
	(void)supplier;
	(void)flags;
	return (struct device_link *)nd_ptr();
}

/* ---- PHYs (include/linux/phy/phy.h, v6.6, reduced) ---- */
struct class;
struct dentry;
struct phy_ops {
	struct module *owner;
};
struct phy {
	struct device dev;
	const struct phy_ops *ops;
};
struct phy_provider {
	struct device *dev;
	struct device_node *children;
	struct module *owner;
	struct list_head list;
	struct phy *(*of_xlate)(struct device *dev,
				struct of_phandle_args *args);
};
/* Drops the device and module references of a phy; no node references. */
#define phy_put(dev, phy) ((void)(dev), (void)(phy))

/* [E6] A provider's translation: a phy or an error. */
static const struct phy_ops env_phy_ops;
static struct phy env_phy = { .ops = &env_phy_ops };
static struct phy *env_phy_xlate(struct device *dev,
				 struct of_phandle_args *args)
{
	(void)dev;
	(void)args;
	if (nd_bool())
		return ERR_PTR(nd_bool() ? -ENODEV : -EPROBE_DEFER);
	return &env_phy;
}

/* [E6] The next registered provider, or NULL at the end of the list. */
static struct device env_provider_dev;
static struct phy_provider env_provider;
static struct phy_provider *env_next_provider(void)
{
	if (nd_bool()) {
		of_trace("[env] no more phy providers\n");
		return NULL;
	}
	of_trace("[env] next phy provider (its node, then the parent of its children)\n");
	env_provider_dev.of_node = nd_node();
	env_provider.dev = &env_provider_dev;
	env_provider.children = nd_node();
	env_provider.owner = NULL;
	env_provider.of_xlate = env_phy_xlate;
	return &env_provider;
}
/* [E6] Replaces the kernel's list walk; only of_phy_provider_lookup() uses
 * it, on phy_provider_list. */
#define list_for_each_entry(pos, head, member) \
	for ((void)(head), pos = env_next_provider(); pos != NULL; \
	     pos = env_next_provider())

#endif
