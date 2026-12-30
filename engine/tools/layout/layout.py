#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the linker includes from optimized cache positions.

layout.py FUNCTIONS.txt CODE.txt VARIABLES.json DATA.txt OUTDIR LINK.map
"""
import sys,json,re
units,code,pkl,data,out,mapf=sys.argv[1:]
from sections import sections
ALL=sections(mapf)
def order(R,mod):
    """Chain the units with the least padding: an assignment, then merged cycles."""
    import numpy as np
    from scipy.optimize import linear_sum_assignment
    n=len(R);S=np.array([x[0] for x in R]);E=np.array([(x[0]+x[1])%mod for x in R])
    if n<2: return 0,R
    C=(S[None,:]-E[:,None])%mod+np.eye(n)*mod*4
    nx=linear_sum_assignment(C)[1]
    def cycles():
        c=np.full(n,-1);k=0
        for i in range(n):
            if c[i]<0:
                j=i
                while c[j]<0:c[j]=k;j=nx[j]
                k+=1
        return c,k
    c,k=cycles()
    while k>1:
        # best exchange of two successors in different cycles
        D=C[:,nx];cur=np.diag(D);G=D+D.T-cur[:,None]-cur[None,:]
        G[c[:,None]==c[None,:]]=1e9
        i,j=np.unravel_index(np.argmin(G),G.shape);nx[i],nx[j]=nx[j],nx[i];c,k=cycles()
    # open the circle at its widest gap
    g=[C[i,nx[i]] for i in range(n)];i=int(np.argmax(g));o=[];j=nx[i]
    for _ in range(n):o.append(R[j]);j=nx[j]
    return int(sum(g)-g[i]),o
def pat(n,o):
    n=re.sub(r'\.\d+$','.*',n)   # numbered local statics
    o=o.replace('@d','')
    if '(' in o:
        a,m=o[:-1].split('(');return f'*{a}:{m}({n})'
    return f'*{o}({n})'
COUNT={}
for a,z,n,o in ALL: COUNT[n,o]=COUNT.get((n,o),0)+1
def fill(room,cold):
    # Largest first. Leave some slack, because sizes differ between builds.
    room-=64;t=[]
    for i,(z,n,o) in enumerate(cold):
        if z<=room: t.append(i);room-=z+15&~15
        if room<64 or len(t)>40: break
    r=[cold[i] for i in t]
    for i in reversed(t): cold.pop(i)
    return ' '.join(pat(n,o) for _,n,o in r),sum(x[0] for x in r)
def grp(n,o):
    if n.startswith('.text.'): return 'code'
    if n.startswith('.rodata.') and '.str' not in n and '.cst' not in n: return 'rodata'
    if n.startswith('.data.'): return 'ddata' if o.endswith('@d') else 'data'
    if n=='.bss.fd_views': return 'dbss'
    if n.startswith('.bss.'): return 'dbss' if o.endswith('@d') else 'bss'
def colds(g,used):
    return sorted([(z,n,o) for a,z,n,o in ALL if grp(n,o)==g and (n,o) not in used and COUNT[n,o]==1 and z>=48 and not re.search(r'\.\d+$',n)],reverse=True)
def emit(f,o,mod,unit,bias,cold,names):
    cur=None;filled=0;left=0
    for x in o:
        s=(x[0]-bias)%mod
        if cur is not None:
            gap=(x[0]-cur)%mod*unit;t,k=fill(gap,cold) if gap>127 else ('',0)
            filled+=k;left+=gap-k
            if t: f.write(t+'\n')
        f.write(f'. = ALIGN(. - 0x{s*unit:x}, 0x{mod*unit:x}) + 0x{s*unit:x}; {names(x)}\n')
        cur=(x[0]+x[1])%mod
    print('  filled',filled,'left',left)
head='/* Written by tools/layout/layout.py. Positions within the %s cache, chosen by\n   simulating it on recorded pictures. See research/Release-011.md. */\n'
U={(l.split()[2],l.split()[3]):int(l.split()[1]) for l in open(units)}
R=[]
for l in open(code):
    o,n,b=l.split();R.append((int(o),(U[n,b]+31)//32,n,b))
g,o=order(R,512);print('code',sum(x[1] for x in R)*32,'padding',g*32)
with open(out+'/code.ld','w') as f:
    f.write(head%'instruction')
    emit(f,o,512,32,32,colds('code',{(x[2],x[3]) for x in o}),lambda x:pat(x[2],x[3]))   # .text starts 0x400 above a cache boundary
Q=json.load(open(pkl));N={}
for g,sz,l in Q: N[l[0][0]+':'+l[0][1]+('+%d'%(len(l)-1) if len(l)>1 else '')]=(g,sz,l)
G={}
for l in open(data):
    o,g,n=l.split();G.setdefault(g,[]).append((int(o),(N[n][1]+15)//16,N[n][2]))
sec={'bss':'.bss','dbss':'.bss','data':'.data','ddata':'.data','rodata':'.rodata'}
small=None
for g in ('bss','dbss','data','ddata','rodata'):
    R=G.get(g,[])
    gap,o=order(R,512) if R else (0,[]);print(g,sum(x[1] for x in R)*16,'padding',gap*16)
    with open(f'{out}/{g}.ld','w') as f:
        f.write(head%'data')
        emit(f,o,512,16,0,colds(g,{(n,b) for x in o for n,b,_ in x[2]}),lambda x:' '.join(pat(n,b) for n,b,_ in x[2]))
if 'small' in G:
    open(out+'/small.ld','w').write(head%'data'+f'. = ALIGN(. - 0x{G["small"][0][0]*16:x}, 0x2000) + 0x{G["small"][0][0]*16:x};\n');print('small at',hex(G['small'][0][0]*16))
