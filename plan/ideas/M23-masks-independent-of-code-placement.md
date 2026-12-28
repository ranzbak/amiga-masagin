# M23 Masked pictures cost the same wherever the code lies

## Goal
The same picture with a mask took 13.9 to 20.6 M clocks in the simulation, depending on where the linker put `read_mask()`: a branch in it is mispredicted in some places and not in others (simulated, branch `layer`, 8164b7e).
Always the good case would be worth up to a third in the scenes with masks.

## Acceptance
Three builds with the code moved by 16, 32 and 48 bytes stay within 5 % of the best, simulated.
