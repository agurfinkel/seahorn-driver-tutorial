# SPDX-License-Identifier: GPL-2.0-only
# One target per tutorial step; `make check` runs them all and compares
# each verdict with the expected one (the repository's regression test).
#
# Point SEA at your SeaHorn driver if `sea` is not on PATH:
#   make check SEA=/path/to/seahorn/build/run/bin/sea

SEA ?= sea
export SEA
STEP := scripts/step.sh
PF := pf --inline
BMC := bpf --bmc=mono --inline

.PHONY: all check warmup warmup-cex bug cex fix invars bmc nested nested-invars deep \
	nested-bmc coarse coarse-cex phy-bug phy-cex phy-fix1 phy-fix1-cex phy-fix \
	phy-invars phy-bmc reach clean

all: check

# Step 1: a made-up probe without loops.
warmup:
	@$(STEP) warmup-bug sat $(PF) warmup.c
	@$(STEP) warmup-fix unsat $(PF) -DTUTORIAL_FIX warmup.c

# Step 1: replay the failing run of the warm-up, with the model's prints.
warmup-cex:
	@mkdir -p build
	@cd examples && $(SEA) exe-cex --inline -DOF_TRACE -o ../build/warmup-cex --harness ../build/warmup-cex.ll \
		warmup.c >../build/warmup-cex.log 2>&1
	@./build/warmup-cex; test $$? -ne 0

# Step 2: the v6.6 mediatek driver leaks a child node.
bug:
	@$(STEP) bug sat $(PF) mtk_probe.c

# Step 2: an executable counterexample that prints the watched node's story.
cex:
	@mkdir -p build
	@cd examples && $(SEA) exe-cex --inline -DOF_TRACE -o ../build/bug-cex --harness ../build/bug-cex.ll \
		mtk_probe.c >../build/cex.log 2>&1
	@./build/bug-cex; test $$? -ne 0

# Step 3: the fixed driver is proved for every device tree.
fix:
	@$(STEP) fix unsat $(PF) -DTUTORIAL_FIX mtk_probe.c

invars:
	@mkdir -p build
	@cd examples && $(SEA) $(PF) --show-invars -DTUTORIAL_FIX mtk_probe.c \
		2>/dev/null | sed -f ../scripts/tidy-invars.sed

# Step 3: bounded model checking only looks at short runs.
bmc:
	@$(STEP) bmc-bug-1 sat $(BMC) --bound=1 mtk_probe.c
	@$(STEP) bmc-fix-1 unsat $(BMC) --bound=1 -DTUTORIAL_FIX mtk_probe.c
	@$(STEP) bmc-fix-3 unsat $(BMC) --bound=3 -DTUTORIAL_FIX mtk_probe.c

# Step 3: three nested loops (kirin PCIe): the invariant SeaHorn needs.
nested:
	@$(STEP) nested unsat $(PF) kirin_probe.c

nested-invars:
	@mkdir -p build
	@cd examples && $(SEA) $(PF) --show-invars kirin_probe.c \
		2>/dev/null | sed -f ../scripts/tidy-invars.sed

nested-bmc:
	@$(STEP) nested-bmc-1 unsat $(BMC) --bound=1 kirin_probe.c
	@$(STEP) nested-bmc-2 unsat $(BMC) --bound=2 kirin_probe.c

# Step 3: a planted leak that needs four slots; BMC at bound 1 misses it.
deep:
	@$(STEP) deep-pf sat $(PF) -DTUTORIAL_MUTANT kirin_probe.c
	@$(STEP) deep-bmc-1 unsat $(BMC) --bound=1 -DTUTORIAL_MUTANT kirin_probe.c
	@$(STEP) deep-bmc-2 sat $(BMC) --bound=2 -DTUTORIAL_MUTANT kirin_probe.c

# Step 4: without assumption E5 the fixed driver gets a false alarm.
coarse:
	@$(STEP) coarse sat $(PF) -DOF_COARSE_OWNERSHIP -DTUTORIAL_FIX mtk_probe.c

coarse-cex:
	@mkdir -p build
	@cd examples && $(SEA) exe-cex --inline -DOF_TRACE -DOF_COARSE_OWNERSHIP \
		-DTUTORIAL_FIX -o ../build/coarse-cex --harness ../build/coarse-cex.ll mtk_probe.c \
		>../build/coarse-cex.log 2>&1
	@./build/coarse-cex; test $$? -ne 0

# Step 5: the PHY core leaks a node, reached through the USB core.
PHY_FIX := -DTUTORIAL_FIX -DTUTORIAL_FIX2

phy-bug:
	@$(STEP) phy-bug sat $(PF) phy_roothub.c

phy-cex:
	@mkdir -p build
	@cd examples && $(SEA) exe-cex --inline -DOF_TRACE -o ../build/phy-cex --harness ../build/phy-cex.ll \
		phy_roothub.c >../build/phy-cex.log 2>&1
	@./build/phy-cex; test $$? -ne 0

# Step 5: the first fix alone; SeaHorn finds a second leak.
phy-fix1:
	@$(STEP) phy-fix1 sat $(PF) -DTUTORIAL_FIX phy_roothub.c

phy-fix1-cex:
	@mkdir -p build
	@cd examples && $(SEA) exe-cex --inline -DOF_TRACE -DTUTORIAL_FIX -o ../build/phy-fix1-cex \
		--harness ../build/phy-fix1-cex.ll phy_roothub.c >../build/phy-fix1-cex.log 2>&1
	@./build/phy-fix1-cex; test $$? -ne 0

# Step 5: both fixes, proved for every device tree and every provider list.
phy-fix:
	@$(STEP) phy-fix unsat $(PF) $(PHY_FIX) phy_roothub.c

phy-invars:
	@mkdir -p build
	@cd examples && $(SEA) $(PF) --show-invars $(PHY_FIX) phy_roothub.c \
		2>/dev/null | sed -f ../scripts/tidy-invars.sed

phy-bmc:
	@$(STEP) phy-bmc-bug-1 sat $(BMC) --bound=1 phy_roothub.c
	@$(STEP) phy-bmc-fix-1 unsat $(BMC) --bound=1 $(PHY_FIX) phy_roothub.c

# Controls: the failing exits the proofs talk about are reachable.
reach:
	@$(STEP) reach-fix sat $(PF) -DOF_REACH -DTUTORIAL_FIX mtk_probe.c
	@$(STEP) reach-nested sat $(PF) -DOF_REACH kirin_probe.c
	@$(STEP) reach-phy sat $(PF) -DOF_REACH $(PHY_FIX) phy_roothub.c

check: warmup warmup-cex bug cex fix bmc nested nested-bmc deep coarse coarse-cex \
	phy-bug phy-cex phy-fix1 phy-fix1-cex phy-fix phy-bmc reach
	@echo "check: all verdicts as expected"

clean:
	rm -rf build site
