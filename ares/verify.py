#!/usr/bin/env python3
"""Recheck hashes, every scene, screenshots, timing and the generated 0.10.1 report."""
from pathlib import Path
from PIL import Image
import csv,hashlib,json,subprocess,sys,tempfile,zlib
import numpy as np
from matching import matched
def require(test,msg):
    if not test: raise ValueError(msg)
def table(p):
    with p.open() as f:return list(csv.DictReader(f))
def verify(root):
    def run(name,*args):
        return subprocess.check_output([sys.executable,'-B',root/name,*args])
    hashes={}
    for line in (root/'SHA256SUMS').read_text().splitlines():
        h,name=line.split('  ',1)
        p=Path(name)
        require(not p.is_absolute() and '..' not in p.parts and p not in hashes,'Invalid checksum path')
        hashes[p]=h
    for path,digest in hashes.items():
        require(hashlib.sha256((root/path).read_bytes()).hexdigest()==digest,'Checksum failed '+str(path))
    # User-created trial folders and locally built frontend files can coexist with the archive.
    for part in ('baseline','reference'):
        for f in (root/part).rglob('*'):
            require(not f.is_symlink(),f'Linked file {f}')
            if f.is_file():
                require(f.relative_to(root) in hashes and f.suffix in ('.png','.csv','.sym','.json','.hex','.txt','.log'),f'Unexpected archive content {f}')
    old,new=[json.loads((root/path/'run.json').read_text()) for path in ('baseline','reference')]
    matched(old,new)
    require(old['rom']!=new['rom'],'Duplicate ROM')
    require((root/'f64.sym').read_bytes()==(root/'reference/f64.sym').read_bytes(),'Symbol mismatch')
    with tempfile.TemporaryDirectory() as tmp:
        temp=Path(tmp)
        for part,meta in [('baseline',old),('reference',new)]:
            p=root/part
            require((p/'results.txt').read_bytes()==run('check.py',p),'Check results changed')
            require(sum(line.startswith('PASS') for line in (p/'results.txt').read_text().splitlines())==15,'Expected 15 gameplay checks')
            trace=temp/part
            trace.mkdir()
            for f in ('run.json','f64.sym'):
                (trace/f).symlink_to(p/f)
            exact=near=0
            for scene in meta['scenes']:
                folder=p/scene['name']
                (trace/scene['name']).symlink_to(folder,target_is_directory=True)
                rows=table(folder/'state.csv')
                require(all(int(d['field'])==i for i,d in enumerate(rows,1)),f'Field sequence invalid {folder}')
                frames={(int(d['output']),int(d['crc32'],16)) for d in rows}
                ids={i for i,c in frames}
                images=sorted(folder.glob('vi-*.png'))
                require(images and [i.name for i in images]==sorted(i.name for i in (root/'baseline'/scene['name']).glob('vi-*.png')),f'Missing screenshot {folder}')
                for art in images:
                    fr=int(art.stem.split('-')[1])
                    with Image.open(art) as image:
                        require(image.size==(640,480),f'Unexpected dimensions {art}')
                        rgb=np.array(image.convert('RGB'))
                    bgra=np.empty((480,640,4),dtype=np.uint8)
                    bgra[:,:,:3]=rgb[:,:,::-1]
                    bgra[:,:,3]=255
                    crc=zlib.crc32(bgra.tobytes())
                    if (fr,crc) in frames:exact+=1
                    elif fr not in ids and ((fr-1,crc) in frames or (fr+1,crc) in frames):
                        near+=1
                        print(part,folder.name,art.name,'adjacent identical image')
                    else:raise ValueError(f'No matching trace evidence for {art}')
            print(part,meta['rom'],exact,'direct images,',near,'verified by adjacent CRC')
            run('perf.py',trace,*([temp/'baseline/metrics.csv'] if part=='reference' else []))
            files=['metrics.csv','metrics.txt','timing.csv','cadence.csv','rdp-work.csv']
            if part=='reference':
                run('motion.py',temp/'baseline',trace)
                run('quality.py',trace,temp/'baseline')
                files+=['quality.csv','motion.csv','rdp-comparison.csv','rdp-counters.csv','timing-comparison.csv']
            for f in files:
                require((trace/f).read_bytes()==(p/f).read_bytes(),f'Changed {part}/{f}')
            metrics=table(p/'metrics.csv')
            audio=table(p/'audio.csv')
            require(len(audio)==len(metrics)==14,'Missing audio or timing interval')
            for a,b in zip(metrics,audio):
                require(all(a[k]==b[k] for k in ('scene','first_field','last_field','video','activity')),'Incorrect audio interval')
                require(abs(float(a['seconds'])*48000-int(b['stereo_frames']))<0.5,'Audio sample count mismatch')
    require((root/'RESULTS.md').read_bytes()==run('summary.py',root),'Results report changed')
    print('Verified',len(hashes),'published files')
if __name__=='__main__':verify((Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parent).resolve())
