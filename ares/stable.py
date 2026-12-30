#!/usr/bin/env python3
"""Verify a second capture of the Enhanced comparison pair."""
import argparse, csv, json
from pathlib import Path

def same_pair(original,rerun):
    before,after=[json.loads((f/'run.json').read_text()) for f in (original,rerun)]
    if (before['rom'],before['elf'])!=(after['rom'],after['elf']):raise ValueError('Different input files')
    expected=[d for d in before['scenes'] if d['name'] in ('solo-rdp','four-rdp')]
    if expected!=after['scenes']:raise ValueError('Changed controller inputs')
    def read(path): 
        with path.open() as f:return list(csv.DictReader(f))
    report=[]
    for scene in expected:
        name=scene['name']
        old,new=[read(f/name/'state.csv') for f in (original,rerun)]
        if len(old)!=len(new) or len(new)!=scene['count']:raise ValueError('Trace truncated')
        keys=['framecount','audio_samples','gametic','crc32','output','viewx','viewy','viewangle','ammo','health','fd_rdp_uploads']
        info={'scene':name,'fields':scene['count']}
        for key in keys:
            info['changed_'+key]=sum(o[key]!=n[key] for o,n in zip(old,new))
        # Output callbacks and field samples need not coincide. Compare the
        # actual images by output number separately from per-field timing.
        outputs=[{r['output']:r['crc32'] for r in trace if int(r['output'])} for trace in (old,new)]
        ids=set(outputs[0]).intersection(outputs[1])
        info['common_outputs']=len(ids)
        info['different_output_crcs']=sum(outputs[0][i]!=outputs[1][i] for i in ids)
        before_rates=[x for x in read(original/'metrics.csv') if x['scene']==name]
        after_rates=[x for x in read(rerun/'metrics.csv') if x['scene']==name]
        if len(before_rates)!=3 or len(after_rates)!=3:raise ValueError('Incomplete comparison')
        for key in ['fps','min_fps_120vi']:
            info['max_difference_'+key]=round(max(abs(float(a[key])-float(b[key])) for a,b in zip(before_rates,after_rates)),4)
        report.append(info)
    return report

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('original',type=Path)
    ap.add_argument('rerun',type=Path)
    args=ap.parse_args()
    rows=same_pair(args.original,args.rerun)
    for d in rows:print(d)
