#!/usr/bin/env python3
"""Measure emulator PCM during gameplay windows. Exact silence may be intentional."""
from array import array
from itertools import groupby
import csv,sys
from pathlib import Path

def inspect(pcm,start,stop):
    count=stop-start
    samples=array('h')
    with pcm.open('rb') as stream:
        stream.seek(start*4)
        samples.fromfile(stream,count*2)
    if sys.byteorder!='little':samples.byteswap()
    peak=max(abs(min(samples)),max(samples))
    limit=samples.count(32767)+samples.count(-32767)+samples.count(-32768)
    # A 32-bit all-zero frame has both output channels at exactly zero.
    zeros=[sum(1 for _ in run) for silent,run in groupby(memoryview(samples).cast('B').cast('I'),key=bool) if not silent]
    return dict(stereo_frames=count,peak=peak,full_scale_samples=limit,longest_zero_ms=round(max(zeros,default=0)/48,3),
                zero_runs_5ms=sum(x>=240 for x in zeros),zero_ms_5ms=round(sum(x for x in zeros if x>=240)/48,3))

def report(root):
    with (root/'metrics.csv').open() as f:windows=list(csv.DictReader(f))
    data=[]
    for w in windows:
        scene=root/w['scene']
        if not (scene/'audio.s16').exists():continue
        with (scene/'state.csv').open() as f:times=[int(x['audio_samples']) for x in csv.DictReader(f)]
        a=times[int(w['first_field'])-1]
        b=times[int(w['last_field'])-1]
        row={k:w[k] for k in ('scene','video','activity','first_field','last_field')}
        data.append({**row,**inspect(scene/'audio.s16',a,b)})
    if data:
        with (root/'audio.csv').open('w') as f:
            writer=csv.DictWriter(f,fieldnames=data[0])
            writer.writeheader()
            writer.writerows(data)
        print('PCM statistics in',root/'audio.csv')

if __name__=='__main__':report(Path(sys.argv[1]))
