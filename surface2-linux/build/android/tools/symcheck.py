#!/usr/bin/env python3
"""symcheck.py TARGET_ELF [--extra DIR ...]
Resolve NEEDED of an ARMv7 ELF against the Waydroid image layout (read-only, uses readelf only),
then check undefined symbols against exports of the resolved NEEDED closure."""
import subprocess, sys, os, re, functools
W='/home/user/surface2-linux/build/android/images/waydroid'
V=W+'/vendor-tree'; S=W+'/system-tree/system'; A=S+'/apex/com.android.vndk.current'
RE='arm-linux-gnueabihf-readelf'
llndk=set(open(A+'/etc/llndk.libraries.33.txt').read().split())
vndk=set()
for n in ('vndkcore','vndksp','vndkproduct'): vndk|=set(open(f'{A}/etc/{n}.libraries.33.txt').read().split())
def run(*a): return subprocess.run([RE,*a],capture_output=True,text=True).stdout
@functools.lru_cache(None)
def needed(p): return re.findall(r'Shared library: \[(.*?)\]',run('-d',p))
@functools.lru_cache(None)
@functools.lru_cache(None)
def nm(l):
    f=l.split()
    if f and f[-1].startswith('(') and f[-1].endswith(')'): f=f[:-1]
    return f[-1].split('@')[0]
def exports(p):
    ex=set()
    for l in run('--dyn-syms','-W',p).splitlines():
        f=l.split()
        if len(f)>=8 and f[0].endswith(':') and ' UND ' not in l and ' SECTION ' not in l and ' FILE ' not in l and ('GLOBAL' in l or 'WEAK' in l):
            ex.add(nm(l))
    return ex
@functools.lru_cache(None)
def _x(p): return exports(p)
def undefs(p):
    out=[]
    for l in run('--dyn-syms','-W',p).splitlines():
        f=l.split()
        if len(f)>=8 and ' UND ' in l and not nm(l).startswith('_ITM'):
            out.append((nm(l),'WEAK' if ' WEAK ' in l else 'GLOBAL'))
    return out
def resolve(so,extra):
    c=[]
    for d in extra: c.append((d,'extra'))
    c+= [(V+'/lib','vendor/lib'),(V+'/lib/hw','vendor/lib/hw'),(A+'/lib','vndk apex v33 lib'),(S+'/apex/com.android.runtime/lib/bionic','runtime apex bionic (libc/libm/libdl)')]
    for d,tag in c:
        if os.path.exists(f'{d}/{so}'): return f'{d}/{so}',tag
    p=f'{S}/lib/{so}'
    if os.path.exists(p):
        if so in llndk: return p,'system/lib (LLNDK, visible)'
        return p,'system/lib (NOT in llndk/vndk lists -> not visible to vendor)'
    return None,'MISSING'
def main():
    t=sys.argv[1]; extra=[]
    if '--extra' in sys.argv: extra=sys.argv[sys.argv.index('--extra')+1:]
    print('TARGET',t)
    seen={}; q=[(n,t) for n in needed(t)]; order=[]
    while q:
        n,by=q.pop(0)
        if n in seen: continue
        p,tag=resolve(n,extra); seen[n]=(p,tag,by); order.append(n)
        if p and not (n in llndk and 'system/lib' in tag): q+=[(m,n) for m in needed(p)]
    for n in order:
        p,tag,by=seen[n]; d='direct' if by==t else 'via '+by
        print(f'  NEEDED {n:50s} -> {tag:55s} [{d}] {p or ""}'.replace(W+'/',''))
    pool=set()
    for n in order:
        if seen[n][0]: pool|=_x(seen[n][0])
    if os.path.exists('/home/user/surface2-linux/build/android/tools/.bionic'): pass
    miss=[(s,b) for s,b in undefs(t) if s not in pool]
    strong=[s for s,b in miss if b!='WEAK']
    print(f'  undefined symbols total={len(undefs(t))} unresolved={len(miss)} (strong {len(strong)})')
    for s,b in miss: print('   UNRESOLVED',b,s)
main()
