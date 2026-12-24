#!/usr/bin/env python3
# decode.py <trace> : host1x gather trace -> ordered register writes per submit; prints state at each draw
import sys, re, struct
def words(path):
    jobs=[]; cur=None
    for l in open(path, errors='replace'):
        if 'host1x_channel_submit:' in l:
            cur=[]; jobs.append((l.split('name=')[1].split(',')[0], cur)); continue
        m=re.search(r'contents=\[([0-9a-f ]*)\]', l)
        if m and cur is not None:
            b=bytes(int(x,16) for x in m.group(1).split())
            cur.extend(struct.unpack('<%dI'%(len(b)//4), b[:len(b)//4*4]))
    return jobs
def writes(ws):
    out=[]; i=0; cls=None
    while i < len(ws):
        w=ws[i]; op=w>>28; i+=1
        if op==0:
            cls=(w>>6)&0x3ff; off=(w>>16)&0xfff; mask=w&0x3f
            for b in range(6):
                if mask>>b&1: out.append((cls,off+b,ws[i] if i<len(ws) else None)); i+=1
        elif op==1:
            off=(w>>16)&0xfff; n=w&0xffff
            for k in range(n): out.append((cls,off+k,ws[i] if i<len(ws) else None)); i+=1
        elif op==2:
            off=(w>>16)&0xfff; n=w&0xffff
            for k in range(n): out.append((cls,off,ws[i] if i<len(ws) else None)); i+=1
        elif op==3:
            off=(w>>16)&0xfff; mask=w&0xffff
            for b in range(16):
                if mask>>b&1: out.append((cls,off+b,ws[i] if i<len(ws) else None)); i+=1
        elif op==4:
            out.append((cls,(w>>16)&0xfff,w&0xffff))
        else:
            out.append((cls,-op,w))
    return out
if __name__=='__main__':
    full = len(sys.argv)>2
    for n,(name,ws) in enumerate(words(sys.argv[1])):
        if 'gr3d' not in name: continue
        wr=writes(ws)
        print('--- job %d (%s) %d words, %d writes, draw=%s'%(n,name,len(ws),len(wr),any(r==0x123 for c,r,v in wr)))
        if full:
            for c,r,v in wr: print('  %03x = %s'%(r, '%08x'%v if v is not None else '????'))
