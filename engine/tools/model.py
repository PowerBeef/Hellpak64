"""Bake the original Sculta prop into the RDPQ title/loadout renderer.
Usage in engine/: python3 tools/model.py --sculta /path/to/sculta
"""
import argparse
import math
from pathlib import Path
import subprocess
import tempfile

def pack(obj):
    positions=[];faces=[];points={};normals={}
    for line in obj.splitlines():
        fields=line.split()
        if not fields: continue
        if fields[0]=='o':
            part=fields[1].split('_')[0]
        elif fields[0]=='v':
            positions.append(tuple(float(v) for v in fields[1:4]))
        elif fields[0]=='f':
            ids=[int(v.split('/')[0])-1 for v in fields[1:]]
            a,b,c=(positions[idx] for idx in ids[:3])
            u=[x-y for x,y in zip(b,a)]
            v=[x-y for x,y in zip(c,a)]
            n=[u[(i+1)%3]*v[(i+2)%3]-u[(i+2)%3]*v[(i+1)%3] for i in range(3)]
            norm=math.sqrt(sum(k*k for k in n))
            n=tuple(round(t*127/norm) for t in n)
            z=abs(sum(positions[idx][2] for idx in ids)/len(ids))
            if part in ('emitter','cap','button') and abs(n[2])==127:
                if part=='emitter' or z<(.9 if part=='cap' else .98):
                    continue # mating surfaces
            material={'clamp':0,'bracket':0,'button':2,'cap':1,'clip':1,'emitter':2}[part]
            if part=='clamp' and .59<z<.67:material=1
            if part=='emitter' and z<.06:material=3
            ni=normals.setdefault((n,material),len(normals))
            keys=[]
            for vi in ids:
                p=tuple(round(k*8192) for k in positions[vi])
                keys.append(points.setdefault(p,len(points)))
            for i in range(1,len(ids)-1):
                faces.append((keys[0],keys[i],keys[i+1],ni))
    assert len(points)<=65535 and len(normals)<=255
    out=['/* Generated from art/reactor.sculta by tools/model.py */']
    for ty,name,rows in [('int16_t','verts',points),('int8_t','shades', [(*n,k) for n,k in normals]),('uint16_t','tris',faces)]:
        out.append('static const %s %s[][%d] = {' % (ty,name,len(next(iter(rows)))))
        out.extend('    {'+', '.join(str(k) for k in r)+'},' for r in rows)
        out.append('};')
    print(len(points),'vertices',len(normals),'normals/materials',len(faces),'triangles')
    return '\n'.join(out)+'\n'

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--sculta',default='sculta')
    a=p.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        o=Path(temp)/'cell.obj'
        subprocess.run([a.sculta,'eval','--strict','--scene','--out',o,'art/reactor.sculta'],check=True)
        Path('art/reactor.inc').write_text(pack(o.read_text()))
