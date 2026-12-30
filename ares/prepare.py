#!/usr/bin/env python3
"""Stage and verify the 0.10 and 0.10.1 Enhanced captures in a fresh package directory."""
import argparse, csv, hashlib, json, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path
from PIL import Image
from matching import matched

HERE=Path(__file__).resolve().parent
FILES="""Makefile ares-LICENSE bootstrap.sh benchmark.py perf.py play.sh check.py symbols.py
audio_check.py quality.py matching.py motion.py stable.py summary.py suite.sh state.py runner.cpp
scenes.py range.py README.md mesa/env.sh mesa/setup.sh mesa/summary.txt prepare.py verify.py""".split()

def capture(root,dst,manifest,original):
    dst.mkdir()
    (dst/'run.json').write_text(json.dumps(manifest,indent=2)+'\n')
    shutil.copyfile(root/'f64.sym',dst/'f64.sym')
    raw=root/'p2.flash'
    dump=raw.read_bytes() if raw.exists() else bytes.fromhex((root/'p2.flash.hex').read_text())
    (dst/'p2.flash.hex').write_text(dump.hex()+'\n')
    for scene in manifest['scenes']:
        name=scene['name']
        src=root/name
        folder=dst/name
        folder.mkdir()
        for f in ('state.csv','weapons.csv'):
            if f=='state.csv' or (src/f).is_file():shutil.copyfile(src/f,folder/f)
        log=(src/'run.log').read_text(errors='replace').replace('\0','')
        (folder/'run.log').write_text(re.sub(r'\x1b\[[0-9;]*[mK]','',log))
        for old in sorted((original/name).glob('vi-*.png')):
            # No matching VI/CRC observation at output 320 on 0.9. Keep the
            # paired 576 measurement and all fields of both raw traces.
            if name=='door' and old.name=='vi-0320.png':continue
            image=src/old.name
            if not image.exists():image=image.with_suffix('.ppm')
            target=folder/old.name
            with Image.open(image) as pic:
                rgb=pic.convert('RGB')
                rgb.save(target)
                with Image.open(target) as stored:
                    if stored.tobytes()!=rgb.tobytes():raise ValueError(f'Conversion failed on {image}')

def run(dst,program,*args,output=None):
    subprocess.run([sys.executable,'-B',dst/program,*args],check=True,stdout=output)

def stage(reference,out,baseline):
    previous,actual=[json.loads((root/'run.json').read_text()) for root in (baseline,reference)]
    matched(previous,actual)
    if previous['rom']==actual['rom']:raise ValueError('Cannot report 0.10 as a new build')
    for f in FILES:
        (out/f).parent.mkdir(exist_ok=True,parents=True)
        shutil.copy2(HERE/f,out/f)
    for root,part,manifest in [(baseline,'baseline',previous),(reference,'reference',actual)]:
        dst=out/part
        capture(root,dst,manifest,baseline)
        with (dst/'results.txt').open('w') as f:run(out,'check.py',dst,output=f)
        run(out,'perf.py',dst,*([out/'baseline/metrics.csv'] if part=='reference' else []))
        if not (dst/'timing.csv').exists():raise ValueError('Expected FD_TIMING on both releases')
        if part=='reference' and list(root.glob('*/audio.s16')):
            # Recompute audio statistics directly from retained PCM and the rebuilt windows.
            from audio_check import inspect
            data=[]
            with (dst/'metrics.csv').open() as f:
                for row in csv.DictReader(f):
                    source=root/row['scene']
                    with (source/'state.csv').open() as tr:
                        stamps=[int(line['audio_samples']) for line in csv.DictReader(tr)]
                    a,b=stamps[int(row['first_field'])-1],stamps[int(row['last_field'])-1]
                    data.append({**{k:row[k] for k in ('scene','video','activity','first_field','last_field')},
                                 **inspect(source/'audio.s16',a,b)})
            with (dst/'audio.csv').open('w') as f:
                writer=csv.DictWriter(f,fieldnames=data[0])
                writer.writeheader()
                writer.writerows(data)
            if (root/'audio.csv').is_file() and (root/'audio.csv').read_bytes()!=(dst/'audio.csv').read_bytes():
                raise ValueError('Archived audio values disagree with fresh PCM analysis')
        else:shutil.copyfile(root/'audio.csv',dst/'audio.csv')
    run(out,'matching.py',out)
    run(out,'motion.py',out/'baseline',out/'reference')
    run(out,'quality.py',out/'reference',out/'baseline')
    shutil.copyfile(out/'reference/f64.sym',out/'f64.sym')
    with (out/'RESULTS.md').open('w') as f:run(out,'summary.py',out,output=f)
    with (out/'SHA256SUMS').open('w') as f:
        for p in sorted(out.rglob('*')):
            if p.is_file() and p.name!='SHA256SUMS':
                f.write(hashlib.sha256(p.read_bytes()).hexdigest()+'  '+p.relative_to(out).as_posix()+'\n')
    run(out,'verify.py',out)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('reference',type=Path)
    ap.add_argument('out',type=Path,nargs='?',default=Path('ares'))
    ap.add_argument('--baseline',type=Path,default=HERE/'baseline')
    args=ap.parse_args()
    out=args.out.absolute()
    if out.exists() or out.is_symlink():raise FileExistsError(f'Use a fresh destination ({out})')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent,prefix='.stage-') as scratch:
        stage(args.reference.resolve(),Path(scratch),args.baseline.resolve())
        os.rename(scratch,out)
    print('Verified package',out)
if __name__=='__main__':main()
