# SeaHorn by example: reference counts in Linux drivers

A short, self-contained tutorial that shows the [SeaHorn](https://github.com/seahorn/seahorn)
verifier on a real-life property: when a Linux driver's `probe` fails, it must
have dropped every reference it took on a device-tree node. SeaHorn finds a
leak in a real v6.6 driver, proves the fix for every device tree, and prints
the loop invariant behind the proof. Bounded model checking, for contrast,
only covers short runs. A last step verifies a helper of the PHY core
through its caller in the USB core, and finds two leaks there.

The tutorial is online at
<https://agurfinkel.github.io/seahorn-driver-tutorial/>.

Everything a specialised driver checker would automate is done by hand here,
in a small environment you can read in ten minutes.

## How to run it

You need clang-18 and a SeaHorn build for LLVM 18 (its `sea` driver). No
kernel build is needed. From the repository root:

```bash
make check                      # every step, compared with the expected verdicts
make check SEA=/path/to/sea     # if sea is not on PATH
```

Each line of `make check` is one SeaHorn run, with its verdict (`sat`: the
assertion can fail; `unsat`: proved) and the expected one; the full output
of a run is in `build/NAME.log`. One step at a time:

| Step | Targets |
|---|---|
| 1, warm-up | `make warmup` |
| 2, a leak in a driver | `make bug`, `make cex` (runs the counterexample) |
| 3, the proof | `make fix`, `make invars`, `make bmc`, `make nested`, `make nested-invars`, `make nested-bmc`, `make deep` |
| 4, a false alarm | `make coarse`, `make coarse-cex` |
| 5, the PHY core | `make phy-bug`, `make phy-cex`, `make phy-fix1`, `make phy-fix1-cex`, `make phy-fix`, `make phy-invars`, `make phy-bmc` |
| controls | `make reach` |

`make clean` removes `build/` and `site/`. `make check` takes about
80 seconds on a current machine.

To read the tutorial offline: `pip install -r docs/requirements.txt`, then
`mkdocs serve` (or `mkdocs build --strict` into `site/`), or read the
Markdown in `docs/` directly.

## Layout

| Path | What it is |
|---|---|
| `kernel/` | excerpts of Linux v6.6 (two drivers, the PHY core, a USB core helper), verbatim except where marked `DEVIATION` |
| `env/` | the hand-written environment: device-tree model, ghost counter, kernel stubs |
| `examples/` | one harness per example: a `main` that runs `probe` and checks the property |
| `scripts/` | the step runner used by the `Makefile`, an invariant pretty-printer, and an excerpt checker |
| `docs/` | the tutorial |

## License and provenance

The repository is licensed under GPL-2.0-only (`LICENSE`).

These files derive from the Linux kernel v6.6 and keep the kernel's SPDX
headers and copyright notices:

- `kernel/mtk_disp_ovl_adaptor.c` from `drivers/gpu/drm/mediatek/mtk_disp_ovl_adaptor.c`
- `kernel/pcie-kirin.c` from `drivers/pci/controller/dwc/pcie-kirin.c`
- `kernel/phy-core.c` from `drivers/phy/phy-core.c`
- `kernel/usb-core-phy.c` from `drivers/usb/core/phy.c`
- the iterator macros and `struct of_phandle_args` in `env/of_model.h` from
  `include/linux/of.h`
- the PHY types in `env/phy_stubs.h`, reduced, from `include/linux/phy/phy.h`

The rest (`env/`, `examples/`, `scripts/`, `docs/`) was written for this
tutorial. `scripts/check-excerpts.py LINUX_TREE` checks that the excerpts
match a v6.6 tree line by line.
