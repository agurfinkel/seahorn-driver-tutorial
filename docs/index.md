# Reference counts in Linux drivers

A Linux driver starts in its `probe` function. Probe reads the device tree,
the description of the board that the kernel received at boot, to find the
device's sub-nodes, clocks and pins. Each device-tree node is
reference-counted: `of_node_get()` takes a reference, `of_node_put()` drops
it, and the iterators that walk the tree take and drop references for you.

Probe can fail halfway: a resource is not there yet, an allocation fails, a
property is malformed. Every error path must then drop the references taken
so far. The rule is easy to state and easy to break: an early `return` inside
`for_each_child_of_node()` keeps the reference on the current child. Such
leaks are a steady source of small kernel patches.

This tutorial uses that rule to show what the SeaHorn verifier does, and in
particular how its solver for constrained Horn clauses (CHC) *finds loop
invariants* on its own. You will:

1. state the rule as an assertion and write a small environment by hand;
2. let SeaHorn find a leak in a real v6.6 driver, with a counterexample you
   can run;
3. prove the fixed driver for every device tree, read the invariant SeaHorn
   found, and see why bounded model checking cannot give the same answer;
4. watch a too-coarse environment produce a false alarm, and refine it;
5. verify a core helper through its caller: a leak that only some device
   nodes trigger, a second leak behind the first, and a proof whose outer
   invariant summarises a whole call.

The audience is students who know C and some logic. No kernel build is
needed: the driver code is copied from Linux v6.6, and a few hundred lines of
hand-written C stand in for the rest of the kernel.

## The property

> When `probe` returns an error, the driver holds no reference on any
> device-tree node that it did not hold before the call.

We check one more thing on the way: the driver never drops a reference that
it does not hold (an over-put, which can free a node still in use).

## What the steps show

| Step | Code under test | Command | Verdict | Time |
|---|---|---|---|---|
| 1 | a made-up probe without loops | `make warmup` | `sat`, then `unsat` | 0.4 s |
| 2 | mediatek `ovl_adaptor` probe, v6.6 | `make bug` | `sat`: a leak | 0.9 s |
| 3 | the same probe, fixed | `make fix` | `unsat`: proved | 1.5 s |
| 3 | kirin PCIe probe, three nested loops | `make nested` | `unsat`: proved | 7 s |
| 3 | both, with bounded model checking | `make bmc`, `make nested-bmc`, `make deep` | bounded answers only | 0.6 s to minutes |
| 4 | the fixed mediatek probe, coarse environment | `make coarse` | `sat`: a false alarm | 0.8 s |
| 5 | PHY core (`_of_phy_get`) through the USB core, v6.6 | `make phy-bug` | `sat`: a leak | 0.7 s |
| 5 | the same, first fix only | `make phy-fix1` | `sat`: a second leak | 2.1 s |
| 5 | the same, both fixes | `make phy-fix` | `unsat`: proved | 4.6 s |

SeaHorn reports `sat` when the assertion can fail (a bug, or a false alarm)
and `unsat` when it cannot fail on any run. Times are single runs on the
machine that produced the transcripts, including compilation; see
[Notes for instructors](instructors.md) for repeated runs.

## Setup

You need clang-18 and SeaHorn built for LLVM 18. Its driver script is
called `sea`. From the repository root:

```console
$ make check SEA=/path/to/seahorn/build/run/bin/sea
warmup-bug       sat     (expected sat  )    0.4 s  ok
warmup-fix       unsat   (expected unsat)    0.4 s  ok
bug              sat     (expected sat  )    0.9 s  ok
...
check: all verdicts as expected
```

Each line is one SeaHorn run; its full output is in `build/NAME.log`. The
commands on these pages run in `examples/`, with `sea` on your `PATH`.

The repository has three kinds of code, kept apart:

| Directory | Contents |
|---|---|
| `kernel/` | kernel code copied from Linux v6.6 (two drivers, the PHY core, a USB core helper), verbatim except where a comment says `DEVIATION` |
| `env/` | the hand-written environment: the device-tree model and kernel stubs |
| `examples/` | the harnesses: a `main` that runs `probe` (or, in step 5, a helper) once and checks the property |

## The environment

SeaHorn verifies a whole program, so something has to stand in for the
kernel around the driver. We write that environment by hand, in
`env/of_model.c` and `env/kernel_stubs.h`. Each choice in it is an
assumption under which a proof holds, tagged E1 to E6 in the source. The
first four are below; E5 comes up in [step 4](abstraction.md) and E6 in
[step 5](phy.md).

**E1. The device tree is unknown.** The model never builds a tree. A node is
just an address, and each call that walks the tree returns either `NULL` or an
arbitrary node. SeaHorn treats a function without a body, such as
`nd_ptr()`, as returning an arbitrary value, so one run of the verifier
covers every tree: any number of children, any names, any lookup that fails.
It also covers some trees that cannot exist, such as a node that is its own
child.

**E2. The reference contracts of `drivers/of/base.c`.** `of_node_get(n)`
takes a reference on `n`; `of_node_put(n)` drops one and ignores `NULL`;
`of_get_next_child(parent, prev)` takes a reference on the next child, drops
the one on `prev`, and returns `NULL` after the last child. The iterator
macros are copied verbatim from `include/linux/of.h`:

```c
#define for_each_child_of_node(parent, child) \
	for (child = of_get_next_child(parent, NULL); child != NULL; \
	     child = of_get_next_child(parent, child))
```

**E3. Everything else takes no node references.** Allocation may fail,
a GPIO lookup returns any number, a device lookup may return `NULL`. Device
references (`get_device`/`put_device`) are a different counter that we do
not check.

**E4. One watched node.** Counting references on *every* node would need an
array indexed by nodes, and an invariant quantified over all of them. We use
a standard trick instead. Before probe runs, the harness picks one arbitrary
node, the *watched node*, and a ghost counter counts the references the
driver holds on it:

```c
static struct device_node *of_node_get(struct device_node *node)
{
	if (node != NULL && node == of_watched) {
		of_refs++;
		...
	}
	return node;
}

static void of_node_put(struct device_node *node)
{
	if (node != NULL && node == of_watched) {
		/* A second check: never drop a reference you do not hold. */
		sassert(of_refs > 0);
		of_refs--;
		...
	}
}
```

The watched node is arbitrary, so a proof for it is a proof for every node.
The driver starts with no references of its own; a node it borrows, such as
`dev->of_node`, belongs to its caller.

The property itself is one assertion where probe returns:

```c
static void of_model_check_probe_exit(int ret)
{
	if (ret != 0) {
		...
		/* THE PROPERTY: no reference on the watched node is left. */
		sassert(of_refs == 0);
	}
}
```

`sassert` and `assume` come from `seahorn/seahorn.h`. A harness calls
`of_model_init()` (which picks the watched node), runs probe, and calls
`of_model_check_probe_exit()`.

The picture below shows how the pieces fit. Every example has the same
shape: the harness calls kernel code once, the kernel code calls the
device-tree API, and the model behind that API moves the ghost counter
`of_refs` up and down. The property is the assertion that the counter is
back at 0 when the call returns; SeaHorn checks it on every run that the
environment allows. (Click a figure to open it at full size.)

<figure markdown="span">
[![Three lanes: the harness in examples/ calls probe in kernel/, which calls of_node_get and of_node_put in the env/ model; the model adds or subtracts 1 on the ghost counter of_refs for the watched node W, and the harness asserts of_refs == 0 when probe fails; below, sea pf proves the program for every run, sea bpf only up to N loop iterations](img/overview.svg)](img/overview.svg)
<figcaption>How an example is put together: the harness, the code under test, the hand-written environment with its ghost counter, and the property the harness checks.</figcaption>
</figure>

## Step 1: a warm-up without loops

`examples/warmup.c` is a made-up probe in kernel style. It looks up a child,
and on one error path forgets to drop it:

```c
	ports = of_get_child_by_name(dev->of_node, "ports");
	if (!ports)
		return -ENODEV;

	if (!of_device_is_available(ports)) {
#ifdef TUTORIAL_FIX
		of_node_put(ports);
#endif
		return -ENODEV;
	}
```

`sea pf` compiles the file with clang, simplifies it, turns it into Horn
clauses and solves them with Spacer, the CHC engine of Z3. It prints the
commands it runs, then the verdict:

```console
$ sea pf --inline warmup.c
/usr/bin/clang-18 -c -emit-llvm -D__SEAHORN__ ... -o /tmp/sea-vf4ingtk/warmup.bc warmup.c
...
.../seahorn --keep-shadows=true --sea-dsa=ci --horn-solve ... /tmp/sea-vf4ingtk/warmup.pp.ms.o.bc
sat
$ sea pf --inline -DTUTORIAL_FIX warmup.c
...
unsat
```

`sat` means that some run reaches a failing `sassert`: here, `ports` is the
watched node and is unavailable. With the `of_node_put()` in place, no run
can fail. `--inline` inlines every function into `main`; the
[instructor notes](instructors.md#why-inline) explain why we always use it.

To see the failing run, ask for an executable counterexample. `sea exe-cex`
solves the same problem and builds a program that replays the run; with
`-DOF_TRACE` the environment model prints each step that concerns the
watched node:

```console
$ sea exe-cex --inline -DOF_TRACE -o warmup-cex warmup.c
$ ./warmup-cex
[env] watching one arbitrary node: refs=0
[env] tree lookup returns the watched node
[env] get watched node: refs=1
[env] the watched node is not available
[env] probe returned -19: refs=1
[sea] __VERIFIER_error was executed
```

Read it against the code: `of_get_child_by_name()` returns the watched node
and takes a reference on it; `of_device_is_available()` says no; probe
returns -19, which is `-ENODEV`, and the reference is still held. `make
warmup-cex` runs the same two commands. [Step 2](bug.md#reading-the-counterexample)
looks at these replays in more detail.

Next: [a real leak](bug.md).
