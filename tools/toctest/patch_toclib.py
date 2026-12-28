#!/usr/bin/env python3
"""patch_toclib.py IN OUT [emulator]: toccata.library 12.0 whose T_RawPlayback(), which AHI uses, writes to the card by longs and words. The original sends
   a byte at a time, 10 % of the processor at 44.1 kHz 16 bit stereo on the OpenAARS; this takes 5 (plan M15). The library is MacroSystem's: do not give
   the result away. The core takes the low byte of a word first, as a sample needs it; WinUAE and FS-UAE take the high one first, and there the
   patched library is noise. emulator: the same loop of longs with the bytes of each word turned round before, for a test there and only there.
   The library's own player of files, $3316, is as it was"""
import hashlib, sys
AT, END = 0x3766, 0x377c                        # a6 the FIFO, a5 the samples, d0 words - 1, an odd number: a block has 32 to 512 bytes; Z: not to be swapped
OLD = bytes.fromhex('670c 121d 1c9d 1c81 51c8fff8 6008 1c9d 1c9d 51c8fffa')
NEW = bytes.fromhex('670a'                      # beq.s 2f
                    'e248'                      # lsr.w #1,d0
                    '2c9d'                      # 1: move.l (a5)+,(a6)  the FIFO takes the high word first, and of a word the low byte
                    '51c8fffc'                  # dbf d0,1b
                    '600a'                      # bra.s END
                    '321d'                      # 2: move.w (a5)+,d1
                    'e159'                      # rol.w #8,d1
                    '3c81'                      # move.w d1,(a6)
                    '51c8fff8')                 # dbf d0,2b
b = open(sys.argv[1], 'rb').read()
if len(OLD) != END - AT or len(NEW) != END - AT: sys.exit('the patch has the wrong size')
if hashlib.md5(b).hexdigest() != '5998fc9e6d2662cadc0d34d824d4b097' or b[AT:END] != OLD: sys.exit('not the toccata.library 12.0 that this is for')
if sys.argv[3:] == ['emulator']:                # lsr.w #1,d0; 1: move.l (a5)+,d1; rol.w #8,d1; swap d1; rol.w #8,d1; swap d1; move.l d1,(a6); dbf d0,1b; nop; nop
    NEW = bytes.fromhex('e248 221d e159 4841 e159 4841 2c81 51c8fff2 4e71 4e71')
open(sys.argv[2], 'wb').write(b[:AT] + NEW + b[END:])
