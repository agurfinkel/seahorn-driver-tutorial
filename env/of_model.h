/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * env/of_model.h: the hand-written device-tree environment.
 *
 * NOT kernel code. It declares the small piece of the device-tree API that
 * the excerpts in kernel/ call, and the ghost state the verifier checks.
 * The bodies are in env/of_model.c. Each example is one translation unit:
 * examples/X.c includes a kernel excerpt and then env/of_model.c.
 *
 * Every modelling assumption is tagged [E1]..[E6]; the docs list them.
 */
#ifndef OF_MODEL_H
#define OF_MODEL_H

#include <seahorn/seahorn.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef OF_TRACE
#include <stdio.h> /* before any stub macro, e.g. sprintf */
#define of_trace(...) printf(__VA_ARGS__)
#else
#define of_trace(...) ((void)0)
#endif

/* ---- Nondeterministic values: SeaHorn treats undefined functions as
 * returning an arbitrary value on every call. */
extern int nd_int(void);
extern bool nd_bool(void);
extern void *nd_ptr(void);

/* ---- Nodes ---------------------------------------------------------------
 * [E1] The device tree is unknown. The model never builds it: a node is an
 * opaque address, and a call that walks the tree returns NULL or an
 * arbitrary non-NULL node. This covers trees of every shape and size, and
 * also some impossible ones (a node that is its own child). The excerpts
 * only compare node pointers and pass them back to the API.
 */
struct device_node {
	const char *name;
	struct device_node *parent; /* read by one excerpt, never followed */
};
/* Any node, or NULL; takes no reference. */
static struct device_node *nd_node(void);

/* ---- Reference-counting API (contracts of drivers/of/base.c, v6.6) ---- */
static struct device_node *of_node_get(struct device_node *node);
static void of_node_put(struct device_node *node);
/* Returns a new reference to the next child, or NULL; drops prev. */
static struct device_node *of_get_next_child(const struct device_node *node,
					     struct device_node *prev);
static struct device_node *
of_get_next_available_child(const struct device_node *node,
			    struct device_node *prev);
/* Returns a new reference to the named child, or NULL. */
static struct device_node *of_get_child_by_name(const struct device_node *node,
						const char *name);

/* Phandle lists (include/linux/of.h, v6.6). */
#define MAX_PHANDLE_ARGS 16
struct of_phandle_args {
	struct device_node *np;
	int args_count;
	uint32_t args[MAX_PHANDLE_ARGS];
};
/* Returns 0 and a new reference to a non-NULL node in out_args->np, or a
 * negative error and no reference. */
static int of_parse_phandle_with_args(const struct device_node *np,
				      const char *list_name,
				      const char *cells_name, int index,
				      struct of_phandle_args *out_args);

/* Iterators: verbatim from include/linux/of.h (v6.6). */
#define for_each_child_of_node(parent, child) \
	for (child = of_get_next_child(parent, NULL); child != NULL; \
	     child = of_get_next_child(parent, child))
#define for_each_available_child_of_node(parent, child) \
	for (child = of_get_next_available_child(parent, NULL); child != NULL; \
	     child = of_get_next_available_child(parent, child))

/* ---- Queries that take no references ([E3]) ---- */
static bool of_device_is_available(const struct device_node *device);
static int of_device_is_compatible(const struct device_node *device,
				   const char *compat);
/* The number of entries in a phandle list, or a negative error. */
static int of_count_phandle_with_args(const struct device_node *np,
				      const char *list_name,
				      const char *cells_name);

/* ---- The ghost state and the property ------------------------------------
 * [E4] of_model_init() picks an arbitrary non-NULL node, the watched node.
 * A ghost counter counts the references the driver holds on it: +1 per
 * get, -1 per put. Because the watched node is arbitrary, a proof for it is
 * a proof for every node. The driver starts with no references of its own;
 * a node it borrows (dev->of_node) is owned by its caller.
 */
static void of_model_init(void);
/* Call where probe returns: if ret != 0, no reference may be left. */
static void of_model_check_probe_exit(int ret);
/* Call where a helper that keeps no node returns (step 5): whatever it
 * returns, it must hold no reference. */
static void of_model_check_balanced(void);

#endif
