# Notes for instructors

## Timings

All times include compilation and come from one shared machine (load about
12). Expect a factor of two either way elsewhere.

| Step | Command | Verdict | Runs |
|---|---|---|---|
| warm-up | `make warmup` | `sat`, `unsat` | 0.4 s each |
| bug | `make bug` | `sat` | 0.9 s |
| fix | `make fix` | `unsat` | 1.7 s, 1.7 s, 1.4 s |
| nested loops | `make nested` | `unsat` | 7.0 s, 7.3 s, 6.6 s (Spacer: 6.4 s, 6.7 s, 5.9 s) |
| planted leak | `make deep` | `sat` (pf), `unsat`/`sat` (BMC 1/2) | 8.5 s, 0.9 s, 11.2 s |
| coarse | `make coarse` | `sat` | 0.8 s |
| PHY core, v6.6 | `make phy-bug` | `sat` | 0.7 s |
| PHY core, first fix | `make phy-fix1` | `sat` | 2.1 s |
| PHY core, both fixes | `make phy-fix` | `unsat` | 4.2 s, 5.5 s, 4.6 s |
| everything | `make check` | as expected | 80 s |

BMC grows quickly with the bound:

| Program | Bound 1 | 2 | 3 | 5 | 10 |
|---|---|---|---|---|---|
| fixed mediatek probe (one loop) | 0.6 s | | 1.5 s | 9.5 s | 93 s |
| kirin probe (three nested loops) | 0.9 s | 36 s | 270 s | | |
| fixed PHY core via USB core (three nested loops) | 0.9 s | 67 s | 276 s | | |

## Why `--inline`

Every command in the tutorial passes `--inline`, which inlines every
function into `main` before the Horn encoding. Without it, SeaHorn keeps
functions that are called more than once (the environment's iterator, for
example) and gives each its own predicate, a *function summary*. That is
interesting in itself, but the summaries Spacer finds for the environment
functions are long and hard to read, and the solving is slower:

| Program | with `--inline` | without |
|---|---|---|
| kirin probe, GPIO loop replaced by a stub | 5.2 s, 5.7 s, 5.2 s | 22.0 s, 30.4 s, 22.3 s |
| kirin probe, verbatim | 6.6 s to 7.3 s | not finished after 446 s (stopped) |

The stub row is an intermediate version of `kernel/pcie-kirin.c` that
replaced `kirin_pcie_get_gpio_enable()` by "returns 0 or an error"; we kept
the verbatim function once `--inline` made it cheap. The 446 s run also used
an earlier environment whose functions were not `static`.

## Warnings

These warnings appear in the logs and are harmless for this tutorial:

- `Warning: not lowering an initializer for a global struct: ..._ops`: the
  excerpts declare constant callback tables that nothing reads.
- `WARNING: zero-initializing DSA node due to calloc()`: the environment's
  `devm_kzalloc()` uses `calloc()`, and SeaHorn's pointer analysis notes that
  the memory starts zeroed.
- `Warning: DsaInfo requires ... alloca [32 x i8] ... to have a name`: the
  local buffer `char name[32]` in the kirin code.
- Step 5: `not lowering an initializer for a global struct` for
  `env_provider`, `env_provider_dev` and `env_phy_ops` (the environment's
  provider and PHY objects, which it fills before use);
  `DsaInfo requires ... inttoptr i32 -19 ... to have a name` (the error
  pointer `ERR_PTR(-ENODEV)`); and `initializing DSA node due to
  memset()`.

## Choices behind the environment

**Ghost counter instead of a refcount field.** A model with a `refcount`
field in each node would need an invariant over all nodes, that is, a
quantified invariant over memory. SeaHorn's CHC encoding represents memory
as arrays, and Spacer does not find such invariants reliably. The
watched-node counter keeps the invariant linear and scalar, and the
argument "one arbitrary node stands for all" is easy to state in class.

**No tree in memory.** Building a tree of unknown size would need a loop
in the harness and invariants about linked structures. E1 replaces the tree
by nondeterministic lookups; the price is that it allows impossible trees.

**Separate devres counter (E5).** Without it the mediatek fix gets a false
alarm, which step 4 turns into the abstraction lesson.

**`-m32` and integers.** `sea pf` compiles for a 32-bit target by default
and encodes integers as mathematical integers. The ghost counter cannot
overflow in this encoding. `--bv-chc` switches to bit-vectors; we did not
use it.

## Variations to try in class

- Remove the `of_node_put(child)` or `of_node_put(parent)` at `put_node` in
  `kernel/pcie-kirin.c`, or replace a `goto put_node` with `return ret`, and
  predict whether BMC at bound 1 finds it.
- Put a second `of_node_put(node)` in the fixed mediatek loop: the over-put
  check fires.
- Compare the invariant of the fixed mediatek loop with and without E5
  (with `-DOF_COARSE_OWNERSHIP` there is no invariant to print: the answer
  is `sat`).

## Known gaps

- The leak in step 2 is in Linux v6.6. [Step 2](bug.md#is-this-a-real-bug)
  names the upstream fix as a stable-kernel posting gives it; check it in
  a kernel clone before you quote the hash.
- Both leaks of step 5 are addressed by one patch series from late 2024
  ("phy: core: Fix bugs for several APIs and simplify an API", Zijun Hu,
  patches 4 and 5). The tutorial gives the upstream commit only for the
  `of_phy_provider_lookup()` fix (`a2d633cb1421`); look up the commit of the
  `_of_phy_get()` fix in a kernel clone before you quote one.
- Step 5 changes the property: it checks the helper on every return, not
  only on failure, because the `usb-nop-xceiv` leak happens on a run that
  succeeds. Exercise 1 of step 5 shows what the probe property misses.
- The invariants are printed over LLVM value names (`.02.i.i22`), which
  change with the compiler and the code. The tables on the [proof
  page](proof.md) map them for the versions shown.
- `sea exe-cex` replays the run SeaHorn found, which is not always the most
  readable one. For the planted kirin leak it uses a tree in which one node
  is both a child and a grandchild (E1).
- Only `probe` is checked, once, from a fresh device. Remove paths and
  repeated deferred probes are out of scope.
