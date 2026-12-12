# Step 2: a leak in a real driver

The MediaTek display driver has a helper device, the *overlay adaptor*,
that collects its sibling hardware blocks (DMA engines, mergers, an HDR
unit) as components. Its probe walks the children of a parent node, keeps
the ones it recognises, and asks for the platform device of each. If that
device does not exist yet, probe returns `-EPROBE_DEFER` and the kernel
retries later.

## The code

This is `ovl_adaptor_comp_init()` from
`drivers/gpu/drm/mediatek/mtk_disp_ovl_adaptor.c` in Linux v6.6 (lines
407 to 454), as it appears in `kernel/mtk_disp_ovl_adaptor.c`:

```c
	for_each_child_of_node(parent, node) {
		const struct of_device_id *of_id;
		enum mtk_ovl_adaptor_comp_type type;
		int id;

		of_id = of_match_node(mtk_ovl_adaptor_comp_dt_ids, node);
		if (!of_id)
			continue;

		if (!of_device_is_available(node)) {
			dev_dbg(dev, "Skipping disabled component %pOF\n",
				node);
			continue;
		}

		type = (enum mtk_ovl_adaptor_comp_type)(uintptr_t)of_id->data;
		id = ovl_adaptor_comp_get_id(dev, node, type);
		if (id < 0) {
			dev_warn(dev, "Skipping unknown component %pOF\n",
				 node);
			continue;
		}

		comp_pdev = of_find_device_by_node(node);
		if (!comp_pdev)
			return -EPROBE_DEFER;    /* v6.6 line 440 */

		priv->ovl_adaptor_comp[id] = &comp_pdev->dev;

		drm_of_component_match_add(dev, match, compare_of, node);
		dev_dbg(dev, "Adding component match for %pOF\n", node);
	}
```

The `continue` statements are fine: the iterator drops the reference on
`node` when it moves to the next child. The `return` at line 440 is not.
`for_each_child_of_node` holds a reference on the current child, and
returning from inside the loop keeps it.

Do you see it? It is easy to miss in review, because the loop macro hides
where the reference is taken. A deferred probe is also an ordinary event,
so this path runs on real boards whenever the component's driver has not
probed yet.

The excerpt also keeps the helpers probe calls, `ovl_adaptor_comp_get_id()`
and the match table, and probe itself, all verbatim. The harness,
`examples/mtk_probe.c`, builds the three `struct device` objects that the
code reads (`dev->parent->parent->of_node->parent`), picks the watched node,
runs `mtk_disp_ovl_adaptor_probe()` and checks the property.

The flow below follows one run through this code. The iterator's reference
is the +1 that the model of `of_get_next_child()` counts on the watched
node; every path back to the loop head drops it again, and only the
`return` at line 440 leaves the loop with it. That path reaches the
property check with one reference left, so the assertion
`of_refs == 0` can fail.

<figure markdown="span">
[![Flow from the harness into mtk_disp_ovl_adaptor_probe, ovl_adaptor_comp_init and its for_each_child_of_node loop; of_get_next_child in the model takes +1 on the next child and drops the previous one; continue paths return to the loop head; when of_find_device_by_node returns NULL, return -EPROBE_DEFER leaves the loop with node still held (the leaking path, red, dashed) and reaches of_model_check_probe_exit with of_refs - of_devres_refs == 1, so sea pf says sat](img/mtk-leak.svg)](img/mtk-leak.svg)
<figcaption>Step 2: where the reference is taken (+1), where it is dropped (&minus;1), and the leaking return that keeps it until the property check.</figcaption>
</figure>

## SeaHorn finds it

```console
$ sea pf --inline mtk_probe.c
...
Warning: not lowering an initializer for a global struct:  mtk_disp_ovl_adaptor_master_ops
Warning: not lowering an initializer for a global struct:  mtk_disp_ovl_adaptor_comp_ops
...
sat
```

The two warnings concern constant structs that the excerpt declares but
never reads; the [instructor notes](instructors.md#warnings) list every
warning you will see.

## Reading the counterexample

`sat` alone is not very convincing. SeaHorn can turn the failing run into a
program you can execute: `sea exe-cex` solves the same problem, records the
value of every nondeterministic call along the failing run, and links a
replay of those values with the driver. We compile with `-DOF_TRACE`, which
makes the environment print each step that concerns the watched node:

```console
$ make cex
[env] watching one arbitrary node: refs=0
[env] tree lookup returns the watched node
[env] get watched node: refs=1
[env] the watched node is available
[env] of_find_device_by_node returns NULL
[env] probe returned -517: refs=1
[sea] __VERIFIER_error was executed
```

Behind `make cex` is

```console
$ sea exe-cex --inline -DOF_TRACE -o ../build/bug-cex --harness ../build/bug-cex.ll mtk_probe.c
$ ../build/bug-cex
```

The run is short. The first child is the
watched node, and the iterator takes a reference on it. The node matches the
table and is available, so the code asks for its device. There is none yet,
and probe returns -517, which is `-EPROBE_DEFER`. One reference is left.

`build/bug-cex` is an ordinary executable: add prints to the driver or the
environment, or run it in a debugger. The values SeaHorn chose are in the
replay harness `build/bug-cex.ll`, as LLVM IR: one constant array per
nondeterministic function, in call order.

```console
$ grep 'private constant' ../build/bug-cex.ll
@0 = private constant [1 x i32] zeroinitializer
@2 = private constant [3 x i1] [i1 false, i1 true, i1 true]
@4 = private constant [2 x i64] [i64 12, i64 0]
@6 = private constant [4 x ptr] [ptr null, ptr inttoptr (i64 2 to ptr), ptr inttoptr (i64 2 to ptr), ptr null]
```

The functions they belong to are defined just below each array. `nd_ptr()`
(`@6`) returns, in order: `NULL` for the parent of the display node in the
harness, the address 2 as the watched node, the same address as the first
child, and `NULL` from `of_find_device_by_node()`. `nd_bool()` (`@2`) says
that the allocation succeeds, that the child matches the first table entry,
and that it is available. `nd_int()` (`@0`) gives alias 0, so the child is
`OVL_ADAPTOR_MDP_RDMA0`. The array `@4` holds two loop bounds that SeaHorn
made symbolic ([step 3](proof.md#why-a-proof-needs-an-invariant) explains
these).

## Is this a real bug?

The code above is the v6.6 text, and the environment gives the kernel's
contracts to the calls involved (`for_each_child_of_node` and
`of_find_device_by_node`; [E2 and E3](index.md#the-environment)). So the
counterexample corresponds to a run on any board where one recognised
component is probed before its device exists.

A leaked reference to a node of the boot-time device tree does not free
memory late; the node is never freed anyway. It matters for nodes that can go
away (device-tree overlays), and it breaks the counting that other code
relies on.

The leak was fixed upstream in 2024 by "drm/mediatek: ovl_adaptor: add
missing of_node_put()" (Javier Carrasco); a posting for the stable kernels
gives its upstream commit as `5beb6fba25db`. In a kernel clone,

```console
$ git log --oneline v6.6.. -- drivers/gpu/drm/mediatek/mtk_disp_ovl_adaptor.c
```

shows it among the later changes to this file.

Next: [the fix, and its proof](proof.md).
