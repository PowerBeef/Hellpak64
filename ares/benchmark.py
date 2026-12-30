#!/usr/bin/env python3
"""Collect paired rendering rates on a release ROM using ares v148."""
import argparse, concurrent.futures, hashlib, json, os, subprocess, sys, time
from pathlib import Path
from symbols import symbols
HERE=Path(__file__).resolve().parent

def paired(pads,mode='rdp',quick=False):
    # Scene identifiers retain their 0.9 names to join the traces.
    if mode!='rdp':raise ValueError('0.10 has a single renderer')
    name=('solo' if pads==1 else 'four')+'-'+mode
    if pads==1:
        events=f"1:45-63:START 1:390-407:START 1:545-565:B"
        if not quick:
            events+=" 1:846-969:FWD 1:905-1218:Z 1:970-992:SL 1:1110-1200:FWD 1:1166-1188:A"
        count=825 if quick else 1295
    else:
        events=(f"1:42-60:UP 1:85-105:A 1:130-147:DOWN 1:165-184:DOWN 1:205-224:LEFT "
                f"1:250-270:START 1:588-608:START 1:735-755:B")
        if not quick:
            events+=(" 1:1035-1210:Z+FWD 2:1055-1145:Z+CR 3:1038-1180:Z+CL 4:1060-1240:Z+BACK "
                     "2:1150-1216:FWD 1:1264-1308:SR+Z 4:1242-1308:SL+Z 3:1250-1350:FWD+Z")
        count=1005 if quick else 1440
    return dict(name=name,pads=pads,count=count,interval=100,events=events)

def run_scene(job,root,opts):
    folder=root/job['name']
    folder.mkdir()
    env=os.environ.copy()
    for option in ('PADS','NO_PAK','PAL','WATCH','SAVE','RAW','PCM','RECORD'):env.pop(option,None)
    env.update(ROM=str(opts.rom),WATCH=str(root/'f64.sym'),PADS=str(job['pads']))
    env.setdefault('LP_NUM_THREADS','2')
    if job.get('save'):env['SAVE']=str(root/'p2.flash')
    if job.get('no_pak'):env['NO_PAK']='1'
    if job.get('pal'):env['PAL']='1'
    if opts.pcm:env['PCM']=str(folder/'audio.s16')
    if opts.record:env['RECORD']='1'
    args=[str(HERE/'play.sh'),str(folder),str(job['count']),str(opts.interval if opts.interval is not None else job['interval']),*job['events'].split()]
    start=time.monotonic()
    print('Running',folder.name,flush=True)
    result=subprocess.run(args,env=env,cwd=HERE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    if result.returncode:
        raise RuntimeError(folder.name+' failed\n'+result.stdout.decode(errors='replace')[-1200:])
    print('Finished',folder.name,'in',round(time.monotonic()-start),'s',flush=True)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('rom', type=lambda p: Path(p).resolve(strict=True))
    ap.add_argument('elf', type=lambda p: Path(p).resolve(strict=True))
    ap.add_argument('out', type=lambda p: Path(p).resolve(), help='new directory for telemetry and screenshots')
    ap.add_argument('-j','--jobs',type=int,default=2)
    ap.add_argument('--players',type=int,choices=[1,4],help='run only the solo or four-player pair')
    ap.add_argument('--interval',type=int,help='override snapshot interval, 0 for first/last only')
    ap.add_argument('--quick',action='store_true',help='stop after the stationary windows')
    ap.add_argument('--suite',action='store_true',help='also check campaigns, FreeDM, save and negative cases')
    ap.add_argument('--rdp-only',action='store_true',help='match the Enhanced pair, also the default')
    ap.add_argument('--no-effects',action='store_true',help='declare an effects-disabled diagnostic ROM')
    audio=ap.add_mutually_exclusive_group()
    audio.add_argument('--pcm',action='store_true',help='keep raw 48 kHz stereo s16le as audio.s16 in each scene')
    audio.add_argument('--record',action='store_true',help='record H.264/AAC clips')
    ap.add_argument('--compare',type=Path,help='prior metrics.csv to compare')
    ap.add_argument('--quality',action='store_true',help='compare captures against the 0.9 Enhanced captures')
    op=ap.parse_args()
    if op.suite and (op.players or op.quick or op.no_effects):
        ap.error('--suite needs both full-length Enhanced runs')
    if op.quality and op.interval is not None and (op.interval<=0 or 100%op.interval):
        ap.error('--quality needs the default snapshot interval or a divisor of 100')
    sym=symbols(op.elf)
    root=op.out
    root.mkdir(parents=True,exist_ok=False)
    (root/'f64.sym').write_text(sym)
    jobs=[paired(players,quick=op.quick) for players in ([op.players] if op.players else [1,4])]
    if op.suite:
        from scenes import SCENES,RDP_SCENES
        jobs += RDP_SCENES+SCENES
    def digest(p): return hashlib.sha256(p.read_bytes()).hexdigest()
    if op.interval is not None:
        jobs=[dict(job,interval=op.interval) for job in jobs]
    meta=dict(rom=digest(op.rom),elf=digest(op.elf),scenes=jobs,video='Diagnostic' if op.no_effects else 'Enhanced')
    if op.suite and op.interval is None:
        from matching import matched
        matched(json.loads((HERE/'baseline/run.json').read_text()),meta)
    (root/'run.json').write_text(json.dumps(meta,indent=2)+'\n')
    print('Results in',root,flush=True)
    def chain(task):
        for job in task:run_scene(job,root,op)
    # Only checkpoint and resume share state. Run them sequentially in a fresh directory.
    tasks=[[job] for job in jobs if not job.get('save')]
    if op.suite:tasks.insert(0,[job for job in jobs if job.get('save')])
    with concurrent.futures.ThreadPoolExecutor(max_workers=op.jobs) as pool:
        list(pool.map(chain,tasks))
    if digest(op.rom)!=meta['rom'] or digest(op.elf)!=meta['elf']:
        raise SystemExit('ROM or ELF changed during measurement')
    subprocess.run([sys.executable,HERE/'perf.py',root,*([op.compare] if op.compare else [])],check=True)
    if op.pcm:subprocess.run([sys.executable,HERE/"audio_check.py",root],check=True)
    if op.quality:subprocess.run([sys.executable,HERE/'quality.py',root],check=True)
    if op.compare and not op.quick:
        subprocess.run([sys.executable,HERE/'motion.py',op.compare.parent,root],check=True)
    if op.suite:subprocess.run([sys.executable,HERE/'check.py',root],check=True)

if __name__=='__main__':main()
