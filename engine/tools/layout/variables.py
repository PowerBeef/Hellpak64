#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""variables.py LINK.map TRACE OUT : list the busy variables of an image.

Each larger array is a unit of its own. The small variables of one source file
stay together. OUT holds the units and the pieces that make them up for data.c,
and OUT.json holds the section names for layout.py.
"""
import sys,numpy as np
from sections import sections
S=sorted(x for x in sections(sys.argv[1]) if not x[2].startswith('.text') and not x[2].startswith(('.debug','.pdr','.mdebug','.reginfo','.comment','.gnu')) and x[0]<0x7e0000)
e=np.fromfile(sys.argv[2],np.uint32);t=e&7;a=(e>>3)[(t>=1)&(t<=3)];pics=(t==7).sum()
K=np.array([s[0] for s in S]);end=K+np.array([s[1] for s in S])
i=np.searchsorted(K,a,'right')-1;ok=(i>=0)&(a<end[i.clip(0)]);n=np.bincount(i[ok],minlength=len(S))/pics
P=[];U=[];cl={}
def cls(nm,ob):
    if nm.startswith('.rodata'): return 'rodata'
    if nm.startswith('.data'): return 'ddata' if ob.endswith('@d') else 'data'
    return 'dbss' if ob.endswith('@d') or nm=='.bss.fd_views' else 'bss'
small=[s for s in S if s[2].startswith(('.sdata','.sbss'))]
lo=min(s[0] for s in small);hi=max(s[0]+s[1] for s in small)
for j,(ad,sz,nm,ob) in enumerate(S):
    if n[j]<3 or not nm.startswith(('.bss','.data','.rodata','fd_')): continue
    g=cls(nm,ob)
    if g=='rodata' and (sz<=64 or '.str' in nm):continue
    if sz<=64:cl.setdefault((g,ob),[]).append((ad,sz,nm,ob))
    else:
        u=len(U);U.append((g,sz,[(nm,ob,0)]));P.append((ad,sz,u,0))
u=len(U);U.append(('small',hi-lo&~15,[('small','-',0)]));P.append((lo&~15,hi-lo&~15,u,0))
for (g,mod),c in cl.items():
    u=len(U);o=0;l=[]
    # largest alignment first keeps the packing tight
    for ad,sz,nm,ob in sorted(c,key=lambda x:(-min(16,(x[0]&-x[0])),x[0])):
        al=16 if sz>=16 and ad%16==0 else 8 if sz>=8 and ad%8==0 else 4 if ad%4==0 and sz>=4 else 2 if ad%2==0 and sz>=2 else 1
        o=(o+al-1)//al*al;P.append((ad,sz,u,o));l.append((nm,ob,o));o+=sz
    U.append((g,o,l))
import subprocess,glob,re,os
AL={}
base=os.path.dirname(sys.argv[1])
for f in glob.glob(base+'/**/*.o',recursive=True):
    o=subprocess.run(['mips64-elf-objdump','-h',f],capture_output=True,text=True).stdout
    b=os.path.basename(f)+('@d' if '/vendor/doom/' in f else '')
    for m in re.finditer(r'^\s*\d+ (\S+)\s.*2\*\*(\d+)',o,re.M): AL[m[1],b]=1<<int(m[2])
u=len(U);U.append(('stack',0x20000,[('stack','-',0)]));P.append((0x7e0000,0x20000,u,0))
with open(sys.argv[3],'w') as f:
    print(len(U),len(P),file=f)
    for q,(g,sz,l) in enumerate(U): print(g,sz,max(1,max(AL.get((x[0],x[1]),16) for x in l)//16),l[0][0]+':'+l[0][1]+('+%d'%(len(l)-1) if len(l)>1 else ''),file=f)
    for p in P: print(*p,file=f)
import json;json.dump(U,open(sys.argv[3]+'.json','w'))
print('units',len(U),'pieces',len(P),{g:sum(x[1] for x in U if x[0]==g) for g in('bss','dbss','data','ddata','rodata')})
