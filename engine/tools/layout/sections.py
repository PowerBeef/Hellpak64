# SPDX-License-Identifier: GPL-2.0-or-later
"""sections.py LINK.map : list the functions of an image, one linker section each."""
import re,sys
def sections(mapf,out='.text'):
    S=[];name=None;on=False
    for l in open(mapf):
        if l.startswith('Linker script and memory map'):on=True
        if not on: continue
        m=re.match(r'^ (\.[\w.$*-]+|fd_\S+|fdtest_\S+|COMMON)\s*$',l)
        if m: name=m[1];continue
        m=re.match(r'^ (\.[\w.$*-]+|fd_\S+|fdtest_\S+|COMMON)?\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)',l)
        if m:
            n=m[1] or name;a=int(m[2],16);s=int(m[3],16);name=None
            if s and a>=0x80000400 and n: S.append((a&0x7fffff,s,n,m[4].split('/')[-1]+('@d' if '/vendor/doom/' in m[4] else '')))
    return S
if __name__=='__main__':
    for a,s,n,o in sections(sys.argv[1]):
        if n.startswith('.text'): print(a,s,n,o)
