# SeaHorn by example: reference counts in Linux drivers

A short, self-contained tutorial that shows the [SeaHorn](https://github.com/seahorn/seahorn)
verifier on a real-life property: when a Linux driver's `probe` fails, it must
have dropped every reference it took on a device-tree node. SeaHorn finds a
leak in a real v6.6 driver, proves the fix for every device tree, and prints
the loop invariant behind the proof. Bounded model checking, for contrast,
only covers short runs.

Everything a specialised driver checker would automate is done by hand here,
in a small environment you can read in ten minutes.

## Running it

You need clang-18 and a SeaHorn build for LLVM 18 (its `sea` driver). No
kernel build is needed.

```bash
make check                      # every step, compared with the expected verdicts
make check SEA=/path/to/sea     # if sea is not on PATH
make bug                        # one step; see `Makefile` for the list
```

`make check` takes about 80 seconds on a current machine. The tutorial text is
in `docs/` (an MkDocs site: `mkdocs serve`, or read the Markdown directly).

## Layout

| Path | What it is |
|---|---|
| `kernel/` | excerpts of two Linux v6.6 drivers, verbatim except where marked `DEVIATION` |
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
- the iterator macros in `env/of_model.h` from `include/linux/of.h`

The rest (`env/`, `examples/`, `scripts/`, `docs/`) was written for this
tutorial. `scripts/check-excerpts.py LINUX_TREE` checks that the excerpts
match a v6.6 tree line by line.
