# Step 3: proving the fix

## The fix

The fix drops the reference before leaving the loop. In
`kernel/mtk_disp_ovl_adaptor.c` it is the `#else` branch, selected with
`-DTUTORIAL_FIX`:

```c
		comp_pdev = of_find_device_by_node(node);
#ifndef TUTORIAL_FIX
		if (!comp_pdev)
			return -EPROBE_DEFER;
#else /* DEVIATION: the fix of step 3, not in v6.6 */
		if (!comp_pdev) {
			of_node_put(node);
			return -EPROBE_DEFER;
		}
#endif
```

```console
$ sea pf --inline -DTUTORIAL_FIX mtk_probe.c
...
unsat
```

`unsat` means that no run violates either assertion: for every device tree
(E1), every watched node (E4), every failing lookup and every number of
children, probe never leaves a reference behind and never drops one it does
not hold.

## Why a proof needs an invariant

The loop runs once per child, and E1 allows any number of children. A
verifier cannot try every number; it has to find a statement about the
program state at the loop head that

1. holds when the loop is entered (*initiation*),
2. still holds after one more iteration, whenever it held before
   (*consecution*), and
3. together with the code after the loop, implies the assertions
   (*safety*).

Such a statement is an *inductive invariant*. SeaHorn encodes the program as
constrained Horn clauses, with one unknown predicate per loop head, and asks
Z3's Spacer engine for an interpretation of those predicates. The
interpretation it finds is the invariant, and `--show-invars` prints it:

```console
$ sea pf --inline --show-invars -DTUTORIAL_FIX mtk_probe.c
...
unsat
Function: main
main@entry: true
main@.lr.ph:
	((select(main@%shadow.mem.14.1, main@%of_refs)+(-1*select(main@%shadow.mem.18.0, main@%of_devres_refs)))<=1)
	(!(main@%.02.i.i22=0))
	...
```

The ghost counters are global variables, so they live in memory and SeaHorn
prints them as reads `select(memory, address)`. `make invars` runs the same
command and prints the names instead (`scripts/tidy-invars.sed`); this is the
invariant at the head of the loop:

```console
$ make invars
unsat
Function: main
main@entry: true
main@.lr.ph:
	((refs - devres_refs)<=1)
	(!(.02.i.i22=0))
	((!(.02.i.i22=W))||(!((loop.bound1 - refs)>=0)))
	((!(.02.i.i22=W))||(!(refs<=0)))
	((refs - devres_refs)>=0)
	(((refs - devres_refs)<=0)||((W - .02.i.i22)<=0))
	(((refs - devres_refs)<=0)||((W - .02.i.i22)>=0))
	((!(.02.i.i22=W))||(!((refs - devres_refs)<=0)))
	((loop.bound1 - refs)<=0)
	(refs>=0)
...
```

The names come from the compiled program:

| Name | Meaning |
|---|---|
| `.lr.ph` | the head of the `for_each_child_of_node` loop body |
| `.02.i.i22` | `node`, the loop variable (an LLVM φ-node) |
| `W` | `of_watched`, the watched node |
| `refs`, `devres_refs` | the ghost counters `of_refs` and `of_devres_refs` |
| `loop.bound1` | the constant 0 of the check `of_refs > 0` |

`loop.bound1` needs a word. Before solving, SeaHorn replaces each constant in
a loop's exit test with a fresh variable that it assumes equal to the
constant (`SymbolizeConstantLoopBounds`; `sea pf --log=sym-bound` shows
the replacements). The meaning does not change; the solver just does not see
the number. Here the exit test is the over-put check, so read `loop.bound1`
as 0.

Each line is one conjunct (Spacer calls them lemmas). Together they say:

- `node` is not `NULL` inside the loop;
- `0 <= refs - devres_refs <= 1`: the driver itself holds at most one
  reference on the watched node;
- if it holds one, `node` is the watched node (the two lemmas
  `W - node <= 0` and `W - node >= 0`);
- if `node` is the watched node, the driver holds one, and `refs > 0`.

In one formula:

```text
refs - devres_refs  =  (node == W ? 1 : 0)
```

*The only reference the driver holds is the one the iterator took on the
current child.* This is exactly the argument a reviewer would make, and now
it is checked:

- **Initiation.** On entry, the iterator has just taken a reference on the
  first child, and nothing else is held.
- **Consecution.** A `continue` or the end of the body leads to
  `of_get_next_child()`, which takes the next child and drops the current
  one; a match moves a second reference into the match, counted in both
  `refs` and `devres_refs`.
- **Safety.** At the fixed `return -EPROBE_DEFER`, `of_node_put(node)`
  brings the count to 0. After the loop `node` is `NULL`, so the count is 0
  there too. The over-put check holds because a put on `W` happens only
  when `node == W`, and then `refs > 0`.

The same flow as in [step 2](bug.md#the-code), with the fix: the
`return -EPROBE_DEFER` now passes through `of_node_put(node)`, and the
invariant sits at the loop head, where every path back into the loop
arrives. Each return reaches the property check with
`of_refs - of_devres_refs == 0`.

<figure markdown="span">
[![The step 2 flow built with -DTUTORIAL_FIX: on the comp_pdev == NULL path, of_node_put(node) drops the iterator reference (-1) before return -EPROBE_DEFER; the loop head carries the invariant of_refs - of_devres_refs == (node == W ? 1 : 0); every return reaches of_model_check_probe_exit with of_refs - of_devres_refs == 0, so sea pf says unsat](img/mtk-fix.svg)](img/mtk-fix.svg)
<figcaption>Step 3: the fixed return and the loop-head invariant that SeaHorn found; together they give 0 references at every return.</figcaption>
</figure>

The invariant also mentions the other loops: `_13` and `_24` are inside
`of_match_node()` and `ovl_adaptor_comp_get_id()`, which SeaHorn inlined
into the main loop. The full output is in `make invars`.

Not every true statement is inductive. `refs - devres_refs <= 1` alone is
true at the loop head, but it does not survive an iteration by itself: you
need to know that the one reference is on `node`, which the iterator is
about to drop. Spacer finds the strengthening.

## Bounded model checking

A bounded model checker unrolls each loop a fixed number of times and checks
the resulting loop-free program with one SMT query. SeaHorn does this with
`sea bpf`. With `--bmc=mono` it builds one formula for the unrolled program;
with `--bound=N` it unrolls each loop N times and *cuts* the remaining back
edges, so runs that need more iterations are simply not considered. SeaHorn
does not add an unwinding check, so `unsat` from `bpf` means "no violation
in runs with at most N iterations of each loop", nothing more.

```console
$ make bmc
bmc-bug-1        sat     (expected sat  )    0.6 s  ok
bmc-fix-1        unsat   (expected unsat)    0.6 s  ok
bmc-fix-3        unsat   (expected unsat)    1.5 s  ok
```

The leak needs one child, so BMC finds it at bound 1. For the fix, BMC can
only say that boards with few children are fine, and the cost grows quickly
with the bound:

| Command (in `examples/`) | Verdict | Time |
|---|---|---|
| `sea bpf --bmc=mono --inline --bound=1 -DTUTORIAL_FIX mtk_probe.c` | `unsat` up to 1 child | 0.6 s |
| `sea bpf --bmc=mono --inline --bound=3 -DTUTORIAL_FIX mtk_probe.c` | `unsat` up to 3 children | 1.5 s |
| `sea bpf --bmc=mono --inline --bound=5 -DTUTORIAL_FIX mtk_probe.c` | `unsat` up to 5 children | 9.5 s |
| `sea bpf --bmc=mono --inline --bound=10 -DTUTORIAL_FIX mtk_probe.c` | `unsat` up to 10 children | 93 s |
| `sea pf --inline -DTUTORIAL_FIX mtk_probe.c` | `unsat` for every tree | 1.5 s |

No bound proves the property: there is always a board with one more child.
The invariant does, in less time than BMC needs for five children.

## Three nested loops

The kirin PCIe host driver (`drivers/pci/controller/dwc/pcie-kirin.c`)
reads its slots from a tree three levels deep. Probe calls
`kirin_pcie_get_resource()`, which loops over the children of the device
node and calls `kirin_pcie_parse_port()` for each; that function loops over
the grandchildren and their children (v6.6 lines 400 to 449):

```c
	for_each_available_child_of_node(node, parent) {
		for_each_available_child_of_node(parent, child) {
			i = pcie->num_slots;

			pcie->gpio_id_reset[i] = of_get_named_gpio(child,
							"reset-gpios", 0);
			if (pcie->gpio_id_reset[i] < 0)
				continue;

			pcie->num_slots++;
			if (pcie->num_slots > MAX_PCI_SLOTS) {
				dev_err(dev, "Too many PCI slots!\n");
				ret = -EINVAL;
				goto put_node;
			}

			ret = of_pci_get_devfn(child);
			if (ret < 0) {
				dev_err(dev, "failed to parse devfn: %d\n", ret);
				goto put_node;
			}
			...
		}
	}

	return 0;

put_node:
	of_node_put(child);
	of_node_put(parent);
	return ret;
```

and the caller (v6.6 lines 482 to 493) drops the outermost child when this
fails:

```c
	/* Parse OF children */
	for_each_available_child_of_node(node, child) {
		ret = kirin_pcie_parse_port(kirin_pcie, pdev, child);
		if (ret)
			goto put_node;
	}

	return 0;

put_node:
	of_node_put(child);
	return ret;
```

This code is correct in v6.6. `kernel/pcie-kirin.c` has the probe, these two
functions and `kirin_pcie_get_gpio_enable()` verbatim; the PHY power-up and
the host bridge setup are stubs that take no node references (E3).

```console
$ make nested
nested           unsat   (expected unsat)    7.0 s  ok
```

Three runs took 7.0 s, 7.3 s and 6.6 s, of which 5.9 s to 6.7 s were spent
in Spacer (`--horn-stats`, line `BRUNCH_STAT Horn`).
At the head of the innermost loop three node references can be live at
once, one per loop, and any of the three nodes can be the watched node (E1
does not forbid a node from being its own grandchild). The invariant has to
say

```text
refs  =  (outer == W) + (parent == W) + (child == W)
```

Linear arithmetic has no `?:`, so Spacer writes this as case splits.
`make nested-invars` prints the whole invariant, about 280 lines; the outer
loop is the easy part:

```console
$ make nested-invars
...
main@.lr.ph33:
	((!(.01.i.i32=W))||(!((loop.bound4 - refs)>=0)))
	(refs>=0)
	((refs<=0)||((.01.i.i32 - W)<=0))
	((refs<=0)||((.01.i.i32 - W)>=0))
	(refs<=1)
	...
	((!(.01.i.i32=W))||(!(refs<=0)))
```

which is `refs = (outer == W ? 1 : 0)` again, with `.01.i.i32` the outer
loop variable `child` of `kirin_pcie_get_resource()` and `loop.bound4` the
constant 0. A few lemmas of the innermost loop (`main@.lr.ph26`;
`.03.i.i28` is `parent` and `.02.i.i25` is `child` of
`kirin_pcie_parse_port()`):

```text
main@.lr.ph26:
	(refs<=3)
	[||
  refs<=0
  (W - .02.i.i25)>=0
  (.03.i.i28 - W)>=0
  (W - .01.i.i32)>=0
]
	...
	((!(refs<=0))||(!(.03.i.i28=W)))
	...
	((!(refs<=0))||(!(.02.i.i25=W)))
	...
	((refs<=2)||((.03.i.i28 - .01.i.i32)>=0))
	((refs<=2)||((.03.i.i28 - .01.i.i32)<=0))
	...
	((!(refs<=0))||(!(.01.i.i32=W)))
	...
	((refs<=2)||((.03.i.i28 - .02.i.i25)>=0))
	...
	((refs<=2)||((.03.i.i28 - .02.i.i25)<=0))
	...
```

Read them as: at most three references are held; the bracketed lemma (one
of several such case splits) says which way the variables lie relative to `W`
when a reference is held; if `parent`, `child` or the outer `child` is `W`,
a reference is held; and three references are held only if all three
variables are the same node. Together the case splits spell out the formula
above, as far as the proof needs it. The exact lemmas differ from run to
run.

`main@.lr.ph` in the same output is the GPIO loop of
`kirin_pcie_get_gpio_enable()`, which runs before any node reference is
taken: its invariant is `refs = 0`.

## BMC on nested loops

With three nested loops, unrolling multiplies: bound N allows N³ runs of
the innermost body.

| Command (in `examples/`) | Verdict | Time |
|---|---|---|
| `sea bpf --bmc=mono --inline --bound=1 kirin_probe.c` | `unsat` up to 1 child per level | 0.9 s |
| `sea bpf --bmc=mono --inline --bound=2 kirin_probe.c` | `unsat` up to 2 children per level | 36 s |
| `sea bpf --bmc=mono --inline --bound=3 kirin_probe.c` | `unsat` up to 3 children per level | 270 s |
| `sea pf --inline kirin_probe.c` | `unsat` for every tree | 7 s |

## A bug that BMC misses

Bounded answers can hide real bugs. `-DTUTORIAL_MUTANT` plants a leak of the
kind step 2 found: the "Too many PCI slots" branch returns directly instead
of jumping to `put_node`, so `parent` and `child` stay referenced. The
branch runs only for the fourth slot, so the run needs at least four
iterations of the innermost body.

```console
$ make deep
deep-pf          sat     (expected sat  )    8.5 s  ok
deep-bmc-1       unsat   (expected unsat)    0.9 s  ok
deep-bmc-2       sat     (expected sat  )   11.2 s  ok
```

At bound 1, BMC sees at most one slot and answers `unsat`: the leak is
missed. At bound 2 the three loops allow up to eight slots and BMC finds it.
`sea pf` needs no bound.

Next: [the environment, and a false alarm](abstraction.md).
