import sys,struct
d=open(sys.argv[1],'rb').read()
phoff,=struct.unpack('>I',d[28:32]); phes,phn=struct.unpack('>HH',d[42:46])
out=bytearray()
for i in range(phn):
    t,off,va,pa,fs,ms,fl,al=struct.unpack('>8I',d[phoff+i*phes:phoff+i*phes+32])
    if t==1 and fs:
        if len(out)<va+fs: out.extend(bytes(va+fs-len(out)))
        out[va:va+fs]=d[off:off+fs]
assert len(out)<=0x40000, len(out)
open(sys.argv[2],'wb').write(out)
