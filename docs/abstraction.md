# Step 4: a false alarm, and a refinement

The environment is part of every verdict. If it allows behaviour the kernel
never shows, SeaHorn can report violations that cannot happen, and if it
leaves out behaviour the kernel does show, a proof can miss a real bug. This
step shows the first case on the fixed mediatek driver, and then lists what
every proof in this tutorial assumes.

## A reference that changes hands

The fixed loop from [step 3](proof.md) hands each recognised child to
`drm_of_component_match_add()`. In `drivers/gpu/drm/drm_of.c` (v6.6, lines
89 to 97) that function takes a new reference and stores the node in a
*component match*:

```c
void drm_of_component_match_add(struct device *master,
				struct component_match **matchptr,
				int (*compare)(struct device *, void *),
				struct device_node *node)
{
	of_node_get(node);
	component_match_add_release(master, matchptr, component_release_of,
				    compare, node);
}
```

Suppose the environment simply counts this reference against the driver,
as every other `of_node_get()`. That is the coarse environment, selected
with `-DOF_COARSE_OWNERSHIP`:

```console
$ make coarse
coarse           sat     (expected sat  )    0.8 s  ok
$ make coarse-cex
[env] watching one arbitrary node: refs=0
[env] tree lookup returns the watched node
[env] get watched node: refs=1
[env] the watched node is available
[env] of_find_device_by_node returns a device
[env] get watched node: refs=2
[env] tree lookup returns NULL
[env] put watched node: refs=1
[env] probe returned -1: refs=1
[sea] __VERIFIER_error was executed
```

Read it as before. The only child is the watched node; its device exists,
so the match takes a second reference (`refs=2`). The iterator finds no more
children and drops its own reference (`refs=1`). Then
`component_add()` fails (the environment lets it return any error, here -1)
and probe returns. One reference is left, the one inside the match.

## Is it a leak?

The counterexample is a correct run of the code, so the question is whether
the kernel drops that reference after probe fails. It does:

- `__component_match_add()` allocates the match as a *devres* resource of
  the device (`devres_alloc(devm_component_match_release, ...)` and
  `devres_add()`, `drivers/base/component.c` lines 394 to 401).
- When probe fails, `really_probe()` jumps to `probe_failed` and calls
  `device_unbind_cleanup()`, which calls `devres_release_all()`
  (`drivers/base/dd.c` lines 716 to 724 and 549).
- Releasing the match calls `component_release_of()` for each entry
  (lines 344 to 357), which is `of_node_put()` (lines 309 to 312).

So the alarm is false. The driver is right; the environment was too coarse:
it merged two owners, the driver and the device's devres list, into one
counter.

## The refinement

The refinement splits the counter, three lines in `env/of_model.c`. When a
reference moves into the match, the environment also counts it as owned by
devres:

```c
	of_node_get(node);
#ifndef OF_COARSE_OWNERSHIP
	if (node != NULL && node == of_watched)
		of_devres_refs++; /* [E5] owned by devres from now on */
#endif
```

and at a failed exit it releases what devres owns before it checks:

```c
	if (ret != 0) {
		/* [E5] After a failed probe, the driver core releases the
		 * device's devres resources, and with them the references
		 * they own. */
		of_refs -= of_devres_refs;
		...
		sassert(of_refs == 0);
	}
```

This is the environment steps 2 and 3 used all along, and with it the fixed
driver is proved (`make fix`). It is also why `devres_refs` appeared in the
invariant of step 3: `refs - devres_refs` is the number of references the
driver itself holds.

The refinement is an assumption, E5: *after a failed probe, the driver core
releases the device's devres resources.* We discharged it by reading the
driver core, not by verifying it. If it were wrong, the refined environment
would hide real leaks, so it belongs in the list below.

## What the proofs rest on

Every `unsat` in this tutorial holds under these assumptions. Each is a place
where a real bug could hide, and each says how it was checked.

| | Assumption | If it is wrong | Checked by |
|---|---|---|---|
| E1 | Tree lookups return `NULL` or any node. | It includes impossible trees, so it can cause false alarms but cannot hide a leak. | its form: it allows every real tree |
| E2 | `of_node_get`, `of_node_put` and the iterators follow the contracts in `drivers/of/base.c`. | A wrong contract can hide leaks or invent them. | reading the v6.6 source and its comments |
| E3 | Every other call takes no node reference. | A call that does take one (as `drm_of_component_match_add` does) would go uncounted. | reading each called function; one exception is modelled, and one is false in v6.6 (below) |
| E4 | The driver starts with no references on the watched node, and one arbitrary node stands for all. | Borrowed references (`dev->of_node`) would be miscounted if the driver dropped them. | the over-put check `sassert(of_refs > 0)` |
| E5 | A failed probe releases the device's devres resources. | Leaks through devres-owned references would be hidden. | reading `drivers/base/dd.c` and `component.c` |
| E6 | (step 5) Any number of PHY providers, with any nodes; `of_xlate()` takes no node reference. | A provider callback that takes one would go uncounted. | its form, as E1; reading `of_phy_simple_xlate()` |

Three more facts bound what an `unsat` means:

- **Partial correctness.** The property is checked at every `return` that
  is reached. A run that never returns (an infinite tree, which E1 allows)
  is not a violation.
- **The harness.** Each harness runs probe once, from a fresh device. The
  rest of the driver (remove, the component callbacks) is not checked.
- **Reachability.** A proof is worthless if the failing exits cannot be
  reached at all. `make reach` replaces the property with the claim that
  probe never fails after taking a reference on the watched node; SeaHorn
  refutes the claim (`sat`) for both drivers, so the proofs talk about runs
  that exist.

## E3 in practice: a callee that is not reference-neutral

E3 is the assumption most likely to be wrong, because it is a claim about
code we did not look at. The kirin example has a case. `kernel/pcie-kirin.c`
replaces `kirin_pcie_power_on()` by a stub that takes no node references.
For an external PHY, the real function calls `devm_of_phy_get()`, which
reaches `_of_phy_get()` in `drivers/phy/phy-core.c` (v6.6 lines 567 to
606):

```c
	ret = of_parse_phandle_with_args(np, "phys", "#phy-cells",
		index, &args);
	if (ret)
		return ERR_PTR(-ENODEV);

	/* This phy type handled by the usb-phy subsystem for now */
	if (of_device_is_compatible(args.np, "usb-nop-xceiv"))
		return ERR_PTR(-ENODEV);
```

A successful `of_parse_phandle_with_args()` returns a reference in
`args.np`, and the second `return` keeps it; every other path ends in
`of_node_put(args.np)`. So in v6.6, a kirin device tree whose `phys`
property points at a `usb-nop-xceiv` node makes probe fail with a leaked
reference, and the `unsat` of step 3 does not cover it. The leak is in the
PHY core, not in the driver, and such a tree is unlikely on a real board,
but it shows why each E3 claim has to be checked, by reading or by
verifying the callee as well. [Step 5](phy.md) verifies the callee.

## Counterexamples and E1

E1 shows up in counterexamples too. In the trace of the planted leak in
step 3 (`sea exe-cex -DOF_TRACE -DTUTORIAL_MUTANT ... kirin_probe.c`), the
watched node is at once a child and a grandchild of the device node, which
no real tree allows. The leak itself does not depend on that: it happens on
any board with four slots. Before you report a `sat`, check that its run is
one the kernel can produce.

## Exercises

1. In the coarse environment, which other runs fail? Change the
   `component_add()` stub to always succeed and run `make coarse` again.
2. `drivers/pinctrl/pinctrl-single.c` (v6.6, lines 1338 to 1367) calls
   `of_parse_phandle_with_args()` in a loop, from `pcs_probe()`. The
   environment has the contract of that function since step 5 (a
   reference in `out_args->np` only when it returns 0). Write a harness
   for `pcs_add_gpio_func()`, and decide whether its error path leaks.
3. Write the contract of `of_parse_phandle_with_args()` too coarsely, so
   that a failed lookup may still return a reference. What does SeaHorn say
   about a correct loop that ends when the lookup fails?
4. Before reading step 5: replace the stub of `kirin_pcie_power_on()` by
   a call to a model of `_of_phy_get()` that keeps its code and uses the
   contract of exercise 2. SeaHorn should report the leak described above.

Next: [a leak in a core helper](phy.md).
