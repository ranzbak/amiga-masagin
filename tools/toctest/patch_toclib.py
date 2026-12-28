#!/usr/bin/env python3
"""patch_toclib.py IN OUT: toccata.library 12.0 that writes a block of 512 bytes to the card as 128 longs. The original sends it a byte at a time,
   10 % of the processor at 44.1 kHz 16 bit stereo on the OpenAARS; this takes 5 (plan M15). The library is MacroSystem's: do not give the result away"""
import hashlib, sys
AT, END = 0x331c, 0x3344
OLD = bytes.fromhex('707f 2c69002a 4a2d0036 2a6d006c 670c 221e 03cd0000 51c8fff8 600c 1a9e 1a9e 1a9e 1a9e 51c8fff6')
NEW = bytes.fromhex('707f'          # moveq #127,d0
                    '2c69002a'      # movea.l 42(a1),a6     the samples, low byte first
                    '2a6d006c'      # movea.l 108(a5),a5    the FIFO: takes the high word first, and of a word the low byte
                    '221e'          # 1: move.l (a6)+,d1
                    'e159'          # rol.w #8,d1
                    '4841'          # swap d1
                    'e159'          # rol.w #8,d1
                    '4841'          # swap d1
                    '2a81'          # move.l d1,(a5)
                    '51c8fff2'      # dbf d0,1b
                    '600c') + bytes.fromhex('4e71') * 6     # bra.s END
b = open(sys.argv[1], 'rb').read()
if len(OLD) != END - AT or len(NEW) != END - AT: sys.exit('the patch has the wrong size')
if hashlib.md5(b).hexdigest() != '5998fc9e6d2662cadc0d34d824d4b097' or b[AT:END] != OLD: sys.exit('not the toccata.library 12.0 that this is for')
open(sys.argv[2], 'wb').write(b[:AT] + NEW + b[END:])
