# Step 5: a leak in a core helper

Steps 2 and 3 checked a driver's own loop. [Step 4](abstraction.md#e3-in-practice-a-callee-that-is-not-reference-neutral)
ended with a warning: the kirin proof assumes that the PHY core takes no
node reference (E3), and in v6.6 one path does keep one. This step verifies the PHY
core itself, reached through a real caller in the USB core. Three things
are new:

- **The leak is in a shared helper**, three calls below the loop that
  reaches it. The property is a contract of the helper, not of a probe.
- **The leaking path depends on the node that was looked up**: it runs only
  when that node is compatible with `"usb-nop-xceiv"`. The environment has
  to leave that open, as E1 leaves the shape of the tree open.
- **Fixing the reported leak is not enough.** With the first fix, SeaHorn
  finds a second leak in a different function. Only both fixes give a
  proof, and its invariant spans three nested loops in two source files.

## The code

A USB host controller driver registers with `usb_add_hcd()`. Unless the
driver sets `skip_phy_initialization`, that collects the controller's PHYs
with `usb_phy_roothub_alloc()` from
`drivers/usb/core/phy.c` (v6.6 lines 22 to 75). It asks for the PHYs one by
one, by index, for as many entries as the device tree's `phys` list has:

```c
static int usb_phy_roothub_add_phy(struct device *dev, int index,
				   struct list_head *list)
{
	struct usb_phy_roothub *roothub_entry;
	struct phy *phy;

	phy = devm_of_phy_get_by_index(dev, dev->of_node, index);
	if (IS_ERR(phy)) {
		if (PTR_ERR(phy) == -ENODEV)
			return 0;
		else
			return PTR_ERR(phy);
	}
	...
}

struct usb_phy_roothub *usb_phy_roothub_alloc(struct device *dev)
{
	...
	num_phys = of_count_phandle_with_args(dev->of_node, "phys",
					      "#phy-cells");
	...
	for (i = 0; i < num_phys; i++) {
		err = usb_phy_roothub_add_phy(dev, i, &phy_roothub->list);
		if (err)
			return ERR_PTR(err);
	}

	return phy_roothub;
}
```

`-ENODEV` means "no PHY here" and is not an error: the loop goes on to the
next index. `devm_of_phy_get_by_index()` in `drivers/phy/phy-core.c` calls
`_of_phy_get()` (v6.6 lines 567 to 606):

```c
static struct phy *_of_phy_get(struct device_node *np, int index)
{
	int ret;
	struct phy_provider *phy_provider;
	struct phy *phy = NULL;
	struct of_phandle_args args;

	ret = of_parse_phandle_with_args(np, "phys", "#phy-cells",
		index, &args);
	if (ret)
		return ERR_PTR(-ENODEV);

	/* This phy type handled by the usb-phy subsystem for now */
	if (of_device_is_compatible(args.np, "usb-nop-xceiv"))
		return ERR_PTR(-ENODEV);    /* v6.6 line 581 */

	mutex_lock(&phy_provider_mutex);
	phy_provider = of_phy_provider_lookup(args.np);
	if (IS_ERR(phy_provider) || !try_module_get(phy_provider->owner)) {
		phy = ERR_PTR(-EPROBE_DEFER);
		goto out_unlock;
	}
	...
	phy = phy_provider->of_xlate(phy_provider->dev, &args);

out_put_module:
	module_put(phy_provider->owner);

out_unlock:
	mutex_unlock(&phy_provider_mutex);
	of_node_put(args.np);

	return phy;
}
```

A successful `of_parse_phandle_with_args()` returns a node reference in
`args.np`, and the caller must drop it. Every path ends in
`of_node_put(args.np)`, except the `return` at line 581. Do you see a
second problem? It is in `of_phy_provider_lookup()` (v6.6 lines 133 to 148),
which finds the registered provider of a node:

```c
static struct phy_provider *of_phy_provider_lookup(struct device_node *node)
{
	struct phy_provider *phy_provider;
	struct device_node *child;

	list_for_each_entry(phy_provider, &phy_provider_list, list) {
		if (phy_provider->dev->of_node == node)
			return phy_provider;

		for_each_child_of_node(phy_provider->children, child)
			if (child == node)
				return phy_provider;
	}

	return ERR_PTR(-EPROBE_DEFER);
}
```

`kernel/phy-core.c` has these functions and `devm_of_phy_get_by_index()`
verbatim; `kernel/usb-core-phy.c` has the two USB functions.

## The property

`usb_phy_roothub_alloc()` keeps PHYs, not nodes: a `struct phy` holds
device and module references, which are other counters (E3). So the helper
must give back every node reference it takes, whether it succeeds or not.
The harness, `examples/phy_roothub.c`, calls it once for a controller with
an unknown device tree and checks this on return:

```c
	of_model_init();
	usb_phy_roothub_alloc(&dev);
	of_model_check_balanced();
```

where `of_model_check_balanced()` is `sassert(of_refs == 0)` without the
condition `ret != 0` of the probe check. This is stronger than the probe
property of the earlier steps: a leak on a successful path also counts.

The figure shows the call chain from the harness down to the lookup, and
where the model takes and drops references on the way. Both leaks, found
below, are returns deep in the chain; the reference they keep is still
held when `usb_phy_roothub_alloc()` returns to `main()`, where
`of_model_check_balanced()` asserts `of_refs == 0`.

<figure markdown="span">
[![Call chain: the harness calls usb_phy_roothub_alloc, which loops over the phys entries and calls usb_phy_roothub_add_phy, devm_of_phy_get_by_index, _of_phy_get and of_phy_provider_lookup; the env/ model gives of_parse_phandle_with_args (+1 on args.np), the provider list (E6) and of_get_next_child (+1 next, -1 previous); _of_phy_get drops args.np at out_unlock; leak 1 and leak 2 are marked in _of_phy_get and of_phy_provider_lookup; the harness checks of_refs == 0 after the call](img/phy-chain.svg)](img/phy-chain.svg)
<figcaption>Step 5: the call chain through the USB and PHY cores, the environment it calls, and the property checked when the helper returns.</figcaption>
</figure>

## The environment

Three additions to `env/`, each a claim to check like E1 to E5:

- **E2:** `of_parse_phandle_with_args()` returns 0 and a new reference to a
  non-`NULL` node in `args.np`, or an error and no reference
  (`drivers/of/base.c`). The node is any node (E1).
- **E3:** `of_device_is_compatible()` answers yes or no for any node, and
  `of_count_phandle_with_args()` returns any number; neither takes a
  reference.
- **E6: the registered PHY providers are unknown.** The model keeps no
  provider list. `env/phy_stubs.h` replaces the list walk in
  `of_phy_provider_lookup()` by a loop that yields any number of providers,
  each with an arbitrary node and an arbitrary parent of child nodes. A
  provider's `of_xlate()` returns a PHY or an error and takes no node
  reference, as `of_phy_simple_xlate()` does.

E6 is to providers what E1 is to the tree: it covers every set of
registered PHY drivers, and some impossible ones.

## SeaHorn finds it

```console
$ make phy-bug
phy-bug          sat     (expected sat  )    0.7 s  ok
$ make phy-cex
[env] watching one arbitrary node: refs=0
[env] tree lookup returns the watched node
[env] get watched node: refs=1
[env] the watched node is compatible with "usb-nop-xceiv"
[env] helper returned: refs=1
[sea] __VERIFIER_error was executed
```

`make phy-bug` runs `sea pf --inline phy_roothub.c`. Read the trace as in
step 2. The first entry of `phys` points at the watched node, and
`of_parse_phandle_with_args()` takes a reference on it. The node is a
`usb-nop-xceiv`, so `_of_phy_get()` returns `-ENODEV` and keeps the
reference. `usb_phy_roothub_add_phy()` takes `-ENODEV` for "no PHY" and
returns 0; the device tree has one entry, so the loop ends and
`usb_phy_roothub_alloc()` succeeds. One reference is left.

Nothing fails on this run. A check at failed probes, as in steps 2 to 4,
would not see it: the caller treats the leaking error as a normal answer.

In the flow of `_of_phy_get()`, every path that takes the reference ends at
`out_unlock`, except the `usb-nop-xceiv` return:

<figure markdown="span">
[![Flow of _of_phy_get: of_parse_phandle_with_args takes +1 on args.np or fails and returns with no reference; if of_device_is_compatible answers yes for usb-nop-xceiv, return ERR_PTR(-ENODEV) keeps args.np (leak 1, red, dashed), and -DTUTORIAL_FIX adds of_node_put(args.np) first; otherwise of_phy_provider_lookup and the rest lead to out_unlock, which drops args.np; all returns go back to of_model_check_balanced](img/phy-get.svg)](img/phy-get.svg)
<figcaption>Leak 1: the early return in <code>_of_phy_get()</code> skips <code>out_unlock</code>, and the fix of <code>-DTUTORIAL_FIX</code> on that path.</figcaption>
</figure>

Device trees in v6.6 do point `phys` at such nodes; the i.MX8MM USB
controllers in `arch/arm64/boot/dts/freescale/imx8mm.dtsi` are an example.
Whether a given board reaches this code depends on its host driver (some
set `skip_phy_initialization`), but any consumer that reaches `_of_phy_get()` with such an entry leaks
one reference per call. A fix was posted to the kernel
mailing lists in late 2024 as "phy: core: Fix an OF node refcount leakage in
\_of\_phy\_get()" (Zijun Hu, patch 4 of the series "phy: core: Fix bugs for
several APIs and simplify an API").

## The fix, and a second leak

`-DTUTORIAL_FIX` drops the reference before returning:

```c
#ifndef TUTORIAL_FIX
	if (of_device_is_compatible(args.np, "usb-nop-xceiv"))
		return ERR_PTR(-ENODEV);
#else /* DEVIATION: the fix of step 5, not in v6.6 */
	if (of_device_is_compatible(args.np, "usb-nop-xceiv")) {
		of_node_put(args.np);
		return ERR_PTR(-ENODEV);
	}
#endif
```

and SeaHorn still says `sat`:

```console
$ make phy-fix1
phy-fix1         sat     (expected sat  )    2.1 s  ok
$ make phy-fix1-cex
[env] watching one arbitrary node: refs=0
[env] tree lookup returns the watched node
[env] get watched node: refs=1
[env] the watched node is not compatible with "usb-nop-xceiv"
[env] next phy provider (its node, then the parent of its children)
[env] tree lookup returns another node
[env] tree lookup returns another node
[env] tree lookup returns the watched node
[env] get watched node: refs=2
[env] the watched node is not available
[env] put watched node: refs=1
[env] helper returned: refs=1
[sea] __VERIFIER_error was executed
```

This time the node is an ordinary PHY. `of_phy_provider_lookup()` looks at
the first provider: its own node is another node, and the parent of its
child nodes is another node too. The first child is the watched node, and
the iterator takes a second reference on it (`refs=2`). It is the node we
are looking for, so the lookup returns from inside
`for_each_child_of_node()` and keeps that reference: the leak of step 2,
in another place. `_of_phy_get()` then finds the node unavailable, drops
its own reference (`refs=1`) and returns; one is left.

In the flow of the lookup, the iterator's +1 on `child` is dropped on every
path that goes on to the next child, but not on the `return` inside the
loop. The figure also shows the two invariants of [the proof](#the-proof)
at the heads of the two loops.

<figure markdown="span">
[![Flow of of_phy_provider_lookup: a provider loop modelled by E6 and, for each provider, a for_each_child_of_node loop whose of_get_next_child takes +1 on the next child and drops the previous one; if the provider node matches it returns with no new reference; if child == node it returns from inside the child loop and keeps child (leak 2, red, dashed), and -DTUTORIAL_FIX2 adds of_node_put(child) first; back in _of_phy_get, out_unlock drops args.np before of_model_check_balanced checks of_refs == 0](img/phy-lookup.svg)](img/phy-lookup.svg)
<figcaption>Leak 2: the return inside <code>for_each_child_of_node()</code> keeps <code>child</code>; with both fixes, the loop invariants give 0 references at the check.</figcaption>
</figure>

This leak is on the success path: it happens on every lookup of a PHY
whose node is a child of its provider's node (by default the provider's
`children` is its own node). PHY drivers with several ports often describe
each port as such a child. It was fixed upstream by patch 5 of the same series, "phy: core: Fix an OF
node refcount leakage in of\_phy\_provider\_lookup()" (commit `a2d633cb1421`); in a
kernel clone,

```console
$ git log --oneline v6.6.. -- drivers/phy/phy-core.c
```

lists the candidates. `-DTUTORIAL_FIX2` adds the missing put:

```c
		for_each_child_of_node(phy_provider->children, child)
			if (child == node) {
				of_node_put(child);
				return phy_provider;
			}
```

The lesson: a counterexample shows one bug, not all of them. Only a proof
says that none is left.

## The proof

```console
$ make phy-fix
phy-fix          unsat   (expected unsat)    4.6 s  ok
```

With both fixes, for every device tree (E1), every set of providers (E6),
every number of `phys` entries and every watched node (E4), the helper gives
back every node reference it takes, and never drops one it does not hold.

There are three nested loops: over the `phys` entries in
`usb_phy_roothub_alloc()`, over the providers in
`of_phy_provider_lookup()`, and over each provider's children. `make
phy-invars` prints the invariant (`sea pf --inline --show-invars`, with
the names tidied as in step 3). The names this time:

| Name | Meaning |
|---|---|
| `devres_alloc.exit.i.i` | the head of the loop over `phys` entries (its body starts with `devres_alloc()`) |
| `.lr.ph54` | the head of the loop over providers |
| `.lr.ph52` | the head of the loop over a provider's children |
| `select(sm24, _4)` | `args.np`, read from the local `args` of `_of_phy_get()` |
| `_30` | `node`, the parameter of `of_phy_provider_lookup()`: the same pointer |
| `.02.i.i2451` | `child`, the loop variable of `for_each_child_of_node()` |
| `loop.bound`, `loop.bound1`, ... | the constant 0 of the over-put checks (step 3) |

The outer loop is the short one:

```console
$ make phy-invars
...
main@devres_alloc.exit.i.i:
	((loop.bound3 - refs)<=0)
	((loop.bound2 - refs)<=0)
	(refs<=0)
	(refs>=0)
	((loop.bound1 - refs)<=1)
	((loop.bound - refs)<=0)
```

that is, `refs = 0` before each `phys` entry. This invariant is a
*summary* of the whole call `devm_of_phy_get_by_index()`, with both loops
inside it: every call, whatever it returns, gives back what it took.
Initiation and safety are immediate; consecution is the hard part, and it
needs the invariants of the two inner loops. At the provider loop:

```text
main@.lr.ph54:
	(!(select(sm24, _4)=0))
	(refs>=0)
	(refs<=1)
	((!(refs<=0))||(!(select(sm24, _4)=W)))
	(((W - select(sm24, _4))>=0)||(refs<=0))
	(((W - select(sm24, _4))<=0)||(refs<=0))
	...
```

`args.np` is not `NULL`, and a reference is held exactly when `args.np` is
the watched node:

```text
refs  =  (args.np == W ? 1 : 0)
```

At the children loop, a few of the lemmas:

```text
main@.lr.ph52:
	(!(.02.i.i2451=0))
	(!(.02.i.i2451=_30))
	((!(select(sm24, _4)=W))||(!(refs<=0)))
	((!(.02.i.i2451=W))||(!(refs<=0)))
	(refs<=2)
	[||
  refs<=0
  (W - select(sm24, _4))<=0
  (W - .02.i.i2451)>=0
]
	...
```

Read them as: `child` is not `NULL`, and it is not the node being looked
up (when it is, the loop has already returned); if `args.np` or `child` is
the watched node, a reference is held; and the case splits relate `refs`
to which of the two is `W`. Together:

```text
refs  =  (args.np == W ? 1 : 0) + (child == W ? 1 : 0)
```

*The only references held are the one `_of_phy_get()` took on `args.np`
and the one the iterator took on the current child.* With it, both returns
of the fixed lookup are safe: the `return` inside the loop puts `child`,
and `_of_phy_get()` puts `args.np` on every path. The full output is about
100 lines; the exact lemmas differ from run to run.

## Bounded model checking

The leaks need one `phys` entry, one provider and one child, so BMC finds
both at bound 1. The proof is another matter: bound N allows N entries,
each with up to N providers of up to N children.

| Command (in `examples/`) | Verdict | Time |
|---|---|---|
| `sea bpf --bmc=mono --inline --bound=1 phy_roothub.c` | `sat` | 1.0 s |
| `sea bpf --bmc=mono --inline --bound=1 -DTUTORIAL_FIX phy_roothub.c` | `sat` | 0.8 s |
| `sea bpf --bmc=mono --inline --bound=1 -DTUTORIAL_FIX -DTUTORIAL_FIX2 phy_roothub.c` | `unsat` up to 1 of each | 0.9 s |
| `sea bpf --bmc=mono --inline --bound=2 -DTUTORIAL_FIX -DTUTORIAL_FIX2 phy_roothub.c` | `unsat` up to 2 of each | 67 s |
| `sea bpf --bmc=mono --inline --bound=3 -DTUTORIAL_FIX -DTUTORIAL_FIX2 phy_roothub.c` | `unsat` up to 3 of each | 276 s |
| `sea pf --inline -DTUTORIAL_FIX -DTUTORIAL_FIX2 phy_roothub.c` | `unsat` for every tree | 4.2 s to 5.5 s |

`make phy-bmc` runs the first and the third row. Bound 3 already takes
four minutes, sixty times as long as the proof, and no bound covers every
device tree.

## What the proof rests on

E1 to E4 as before, and E6. E5 plays no part: nothing here hands a node to
devres. `make reach` includes `reach-phy`, which claims that the fixed
helper never takes a reference on the watched node; SeaHorn refutes it, so
the proof talks about runs that exist.

The harness calls the helper once. It does not check the success path
beyond the count: a PHY that is found is assumed to carry no node
reference (E6), which is the claim to check next in each provider's
`of_xlate()`.

## Exercises

1. Make the `-ENODEV` branch of `usb_phy_roothub_add_phy()` return the
   error instead of 0, and check the v6.6 code with the probe property of
   steps 2 to 4 (`of_model_check_probe_exit()`). Does it find the
   `usb-nop-xceiv` leak now? At which BMC bound?
2. Put the PHY core into the kirin example: replace the stub of
   `kirin_pcie_power_on()` by a call to
   `devm_of_phy_get_by_index(dev, dev->of_node, 0)` from
   `kernel/phy-core.c` (for node references it does what the kernel's
   `devm_of_phy_get(dev, dev->of_node, NULL)` does), and run `make nested`
   with and without the fixes.
3. Change E6 so that `of_xlate()` takes a node reference that the returned
   PHY owns. Which property should the harness check then?
