import sys,zlib,lzma,re
for p in sys.argv[1:]:
    b=open(p,'rb').read(); out=None
    for m in re.finditer(b'\x1f\x8b\x08',b):
        try:
            d=zlib.decompressobj(31).decompress(b[m.start():])
            if len(d)>4<<20: out=d;break
        except Exception: pass
    if out is None:
        for m in re.finditer(b'\xfd7zXZ\x00',b):
            try:
                d=lzma.LZMADecompressor().decompress(b[m.start():])
                if len(d)>4<<20: out=d;break
            except Exception: pass
    if out is None: print(p,'no payload found');continue
    open(p+'.Image','wb').write(out)
    v=re.search(rb'Linux version [^\n]+',out); print(p,len(out),v.group(0).decode() if v else '?')
    i=out.find(b'IKCFG_ST')
    if i>=0:
        cfg=zlib.decompressobj(31).decompress(out[i+8:]); open(p+'.config','wb').write(cfg); print('  ikconfig',len(cfg))
    else: print('  no ikconfig')
