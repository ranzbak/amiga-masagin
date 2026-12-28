# make -f tools/bench/bench.mk build/sim.path: the simulated core that bench.sh runs on, from a copy of the core's own bench. 15 minutes
AP68080 ?= ../AP68080
CORE    ?= 0547e19
# 16 MB of memory instead of 1 (AW), all of it from the program's file. Its registers show in each 64 KB, and the device's in the last of the
# memory: here only in the first, for masagin.dat lies there
build/sim.path: build/core/tb/masagin
	cd build/core && DEFS="+define+PIPES=2 +define+FUSE=1" VJ=2 nice -n 19 tb/build_sim.sh > ../sim.new
	mv build/sim.new $@
build/core/tb/masagin:
	mkdir -p build/core
	git -C $(AP68080) archive $(CORE) | tar -x -C build/core
	sed -i -e 's/mem_port_model #(.AW(20)/mem_port_model #(.AW(24)/' -e 's/^\(wire \[15:0\] wa  *= \)ev_addr\[15:0\];/\1ev_addr[23:16] == 0 ? ev_addr[15:0] : 16'"'"'h0;/' \
	  -e 's/1 << 19/1 << 23/; s/1 << 18/1 << 22/' -e 's/if (berr_arm \&\& !xfer_code \&\& xfer_addr\[15:0\] == /if (berr_arm \&\& !xfer_code \&\& xfer_addr[23:0] == /' build/core/tb/tb_ap68080.sv
	sed -i 's/(xfer_addr\[23:0\] >> AW == .0 || (xfer_addr\[25:24\] != 2.d0 \&\& \&xfer_addr\[23:AW\]))/(xfer_addr[23:0] >> AW == '"'"'0)/' build/core/tb/mem_port_model.sv
	test `cat build/core/tb/tb_ap68080.sv build/core/tb/mem_port_model.sv | grep -c 'AW(24)\|ev_addr\[23:16\] == 0\|xfer_addr\[23:0\] ==\|1 << 2[23]\|>> AW == .0)))'` = 7
	touch $@
.DELETE_ON_ERROR:
