import struct,sys
# minimal LP (super.img) splitter; reads only, writes raw partitions
sup,out=sys.argv[1],sys.argv[2]
f=open(sup,'rb')
f.seek(4096); g=f.read(52)
magic,ssz=struct.unpack('<II',g[:8]); assert magic==0x616c4467
maxsz,slots,lbs=struct.unpack('<III',g[40:52])
print('geometry',maxsz,slots,lbs)
f.seek(4096*3); h=f.read(256)
assert struct.unpack('<I',h[:4])[0]==0x414c5030
major,minor,hsz=struct.unpack('<HHI',h[4:12]); tsz=struct.unpack('<I',h[44:48])[0]
(po,pn,ps,eo,en,es,go,gn,gs,bo,bn,bs)=struct.unpack('<12I',h[80:128])
print('ver',major,minor,hsz,tsz)
f.seek(4096*3+hsz); t=f.read(tsz)
for i in range(pn):
    p=t[po+i*ps:po+(i+1)*ps]
    name=p[:36].split(b'\0')[0].decode(); attr,fe,ne,gi=struct.unpack('<IIII',p[36:52])
    ex=[struct.unpack('<QIQI',t[eo+(fe+k)*es:eo+(fe+k+1)*es]) for k in range(ne)]
    tot=sum(e[0] for e in ex)*512
    print(name,'attr',attr,'bytes',tot,'extents',[(e[0],e[1],e[2]) for e in ex])
    if tot and name.endswith(('_a','')):
        with open(f'{out}/{name}.img','wb') as o:
            for n,tt,start,_ in ex:
                assert tt==0
                f.seek(start*512); o.write(f.read(n*512))
