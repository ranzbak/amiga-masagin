# make -f tools/bench/bench.mk bench [PART=n]: the bench of docs/bench.md; count: what the demo's pictures are made of and what that costs
AP68080 ?= ../AP68080
PLAN    ?= $(HOME)/.cache/masagin/plan
CORE    ?= 0547e19
PART    ?= 511
B = build/bench
HOST = $(B)/pictures
SHAPES = nice -n 19 python3 -I tools/bench/shapes.py

bench: build/sim.path $(B)/blob $(B)/shots
	tools/bench/bench.sh $(PART)
count: $(B)/count.csv $(B)/half.csv $(B)/skips.csv
	python3 -I tools/bench/budget.py

# The core's own bench, from a copy: 8 MB of memory instead of 1 (AW), all of it from the program's file. Its registers show in each 64 KB: here only in the first
build/sim.path:
	rm -rf build/core; mkdir -p build/core
	git -C $(AP68080) archive $(CORE) | tar -x -C build/core
	sed -i -e 's/mem_port_model #(.AW(20)/mem_port_model #(.AW(23)/' -e 's/^\(wire \[15:0\] wa  *= \)ev_addr\[15:0\];/\1ev_addr[23:16] == 0 ? ev_addr[15:0] : 16'"'"'h0;/' \
	  -e 's/1 << 19/1 << 22/; s/1 << 18/1 << 21/' -e 's/if (berr_arm \&\& !xfer_code \&\& xfer_addr\[15:0\] == /if (berr_arm \&\& !xfer_code \&\& xfer_addr[23:0] == /' build/core/tb/tb_ap68080.sv
	test `grep -c 'AW(23)\|ev_addr\[23:16\] == 0\|xfer_addr\[23:0\] ==\|1 << 2[12]' build/core/tb/tb_ap68080.sv` = 6
	cd build/core && DEFS="+define+PIPES=2 +define+FUSE=1" VJ=2 nice -n 19 tb/build_sim.sh > ../sim.new
	mv build/sim.new $@

$(HOST) $(HOST)_half: tools/bench/main.c tools/bench/host.c tools/bench/loops.c src/copy.h
	mkdir -p $(B)
	gcc -O2 -fwrapv -DHOST $(HALF) -Wall -Wextra -Wno-parentheses -Wno-sign-compare -Isrc tools/bench/main.c -lm -o $@
$(HOST)_half: HALF = -DHALF
# From the demo: an ordinary picture (scene 7), a slow one of mysticdub, turbulences; four more to test budget.py with. shots: the first three,
# each after the one 0.15 s before it
$(B)/blob: $(HOST) tools/bench/shapes.py
	$(SHAPES) 192.75 62.25 282.25 133.25 340.25 370.25 430.25 | $(HOST) blob $@
$(B)/shots: $(HOST) tools/bench/shapes.py
	$(SHAPES) 192.6 192.75 62.1 62.25 282.1 282.25 | $(HOST) shots $@
# the 946 times of the plan
$(B)/count.csv: $(HOST) tools/bench/shapes.py
	$(SHAPES) 0.25:473:0.5 | nice -n 19 $(HOST) count > $@
# and at 320x180, for AGA
$(B)/half.csv: $(HOST)_half tools/bench/shapes.py
	$(SHAPES) 0.25:473:0.5 | nice -n 19 $(HOST)_half count > $@
$(B)/skips.csv: $(HOST) tools/bench/shapes.py
	$(SHAPES) `python3 -c 'for i in range(946): print(max(i / 2 + .1, .01), i / 2 + .25)'` | nice -n 19 $(HOST) skips > $@
.DELETE_ON_ERROR:
.PHONY: bench count
