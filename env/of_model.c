// SPDX-License-Identifier: GPL-2.0-only
/*
 * env/of_model.c: bodies of the environment declared in of_model.h and
 * kernel_stubs.h. NOT kernel code. The reference contracts it implements
 * are the ones documented in drivers/of/base.c (Linux v6.6).
 *
 * Compile-time switches:
 *   OF_COARSE_OWNERSHIP  drop assumption [E5]: a reference handed to a
 *                        devres-managed object still counts against the
 *                        driver after a failed probe (step 4).
 *   OF_REACH             a vacuity control: instead of the property, claim
 *                        that probe never fails after taking a reference on
 *                        the watched node. Expected to be violated (sat):
 *                        the proofs are about runs that exist.
 *   OF_TRACE             print each get and put of the watched node; for
 *                        running an executable counterexample (make cex).
 */
#include "kernel_stubs.h"

static struct device_node *of_watched; /* [E4] the arbitrary watched node */
static int of_refs;        /* references the driver holds on it */
static int of_devres_refs; /* ... of which devres resources own (E5) */
static int of_gets;        /* references ever taken on it (OF_REACH) */

/* [E1] Any node, or NULL. */
static struct device_node *nd_node(void)
{
	struct device_node *n = (struct device_node *)nd_ptr();
	of_trace("[env] tree lookup returns %s\n",
		 n == NULL ? "NULL" : n == of_watched ? "the watched node"
						      : "another node");
	return n;
}

static void of_model_init(void)
{
	of_watched = (struct device_node *)nd_ptr();
	assume(of_watched != NULL);
	of_refs = 0;
	of_devres_refs = 0;
	of_gets = 0;
	of_trace("[env] watching one arbitrary node: refs=0\n");
}

static void of_model_check_probe_exit(int ret)
{
	if (ret != 0) {
		/* [E5] After a failed probe, the driver core releases the
		 * device's devres resources, and with them the references
		 * they own. */
		of_refs -= of_devres_refs;
		of_trace("[env] probe returned %d: refs=%d\n", ret, of_refs);
#ifndef OF_REACH
		/* THE PROPERTY: no reference on the watched node is left. */
		sassert(of_refs == 0);
#else
		sassert(of_gets == 0);
#endif
	}
}

/* For a helper that keeps no node (step 5): the check holds on every
 * return, success or failure. */
static void of_model_check_balanced(void)
{
	of_trace("[env] helper returned: refs=%d\n", of_refs);
#ifndef OF_REACH
	sassert(of_refs == 0);
#else
	sassert(of_gets == 0);
#endif
}

/* ---- [E2] Reference contracts ---- */

static struct device_node *of_node_get(struct device_node *node)
{
	if (node != NULL && node == of_watched) {
		of_refs++;
		of_gets++;
		of_trace("[env] get watched node: refs=%d\n", of_refs);
	}
	return node;
}

static void of_node_put(struct device_node *node)
{
	if (node != NULL && node == of_watched) {
		/* A second check: never drop a reference you do not hold. */
		sassert(of_refs > 0);
		of_refs--;
		of_trace("[env] put watched node: refs=%d\n", of_refs);
	}
}

/* Like the kernel: take a reference on next, then drop the one on prev. */
static struct device_node *of_get_next_child(const struct device_node *node,
					     struct device_node *prev)
{
	struct device_node *next = of_node_get(nd_node());
	(void)node;
	of_node_put(prev);
	return next;
}

static struct device_node *
of_get_next_available_child(const struct device_node *node,
			    struct device_node *prev)
{
	return of_get_next_child(node, prev);
}

static struct device_node *of_get_child_by_name(const struct device_node *node,
						const char *name)
{
	(void)node;
	(void)name;
	return of_node_get(nd_node());
}

/* The contract in drivers/of/base.c: on success the caller owns a
 * reference to out_args->np; on error out_args is not filled. */
static int of_parse_phandle_with_args(const struct device_node *np,
				      const char *list_name,
				      const char *cells_name, int index,
				      struct of_phandle_args *out_args)
{
	struct device_node *n;
	(void)np;
	(void)list_name;
	(void)cells_name;
	(void)index;
	if (nd_bool())
		return -ENOENT;
	n = nd_node();
	assume(n != NULL);
	out_args->np = of_node_get(n);
	out_args->args_count = 0;
	return 0;
}

/* ---- [E3] Queries that take no references ---- */

static bool of_device_is_available(const struct device_node *device)
{
	bool yes = nd_bool();
	of_trace("[env] %s node is %savailable\n",
		 device == of_watched ? "the watched" : "another",
		 yes ? "" : "not ");
	return yes;
}

static int of_device_is_compatible(const struct device_node *device,
				   const char *compat)
{
	bool yes = nd_bool();
	(void)compat;
	of_trace("[env] %s node is %scompatible with \"%s\"\n",
		 device == of_watched ? "the watched" : "another",
		 yes ? "" : "not ", compat);
	return yes;
}

static int of_count_phandle_with_args(const struct device_node *np,
				      const char *list_name,
				      const char *cells_name)
{
	(void)np;
	(void)list_name;
	(void)cells_name;
	return nd_int();
}

static const struct of_device_id *
of_match_node(const struct of_device_id *matches,
	      const struct device_node *node)
{
	(void)node;
	for (; matches->compatible != NULL; matches++)
		if (nd_bool())
			return matches;
	return NULL;
}

static int of_alias_get_id(struct device_node *np, const char *stem)
{
	(void)np;
	(void)stem;
	return nd_int();
}

static struct platform_device *of_find_device_by_node(struct device_node *np)
{
	struct platform_device *pdev = (struct platform_device *)nd_ptr();
	(void)np;
	of_trace("[env] of_find_device_by_node returns %s\n",
		 pdev == NULL ? "NULL" : "a device");
	return pdev;
}

/* ---- Components (drivers/base/component.c, drivers/gpu/drm/drm_of.c) -- */

static void drm_of_component_match_add(struct device *master,
				       struct component_match **matchptr,
				       int (*compare)(struct device *, void *),
				       struct device_node *node)
{
	static int the_match;
	(void)master;
	(void)compare;
	/* The kernel takes a reference and stores it in the match, a devres
	 * resource of master; component_release_of() drops it. */
	of_node_get(node);
#ifndef OF_COARSE_OWNERSHIP
	if (node != NULL && node == of_watched)
		of_devres_refs++; /* [E5] owned by devres from now on */
#endif
	*matchptr = (struct component_match *)&the_match;
}

static int component_master_add_with_match(struct device *parent,
					   const struct component_master_ops *ops,
					   struct component_match *match)
{
	(void)parent;
	(void)ops;
	(void)match;
	return nd_errno();
}

static int component_add(struct device *dev, const struct component_ops *ops)
{
	(void)dev;
	(void)ops;
	return nd_errno();
}
