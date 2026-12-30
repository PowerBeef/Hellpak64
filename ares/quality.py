#!/usr/bin/env python3
"""Measure captured RGB differences at two fixed spawns. Requires NumPy and Pillow."""
import argparse, csv, json, math, zlib
from pathlib import Path
import numpy as np
from PIL import Image

def read_frame(root, group, mode, evidence=False):
    # These are output frame numbers, not controller field numbers.
    frame=700 if group=='solo' else 900
    folder=root/(group+'-'+mode)
    p=folder/f'vi-{frame:04d}.png'
    if not p.exists(): p=p.with_suffix('.ppm')
    with Image.open(p) as img:
        if img.size!=(640,480):raise ValueError(f'{p} must be a native test capture')
        rgb=np.array(img.convert('RGB'))
    # The emitter saves RGB, while runner.cpp records the CRC of little-endian BGRA.
    bgra=np.empty((480,640,4),dtype=np.uint8)
    bgra[:,:,:3]=rgb[:,:,::-1]
    bgra[:,:,3]=255
    crc=zlib.crc32(bgra.tobytes())
    with (folder/'state.csv').open() as f:
        nearby=[x for x in csv.DictReader(f) if abs(int(x['output'])-frame)<=1]
    exact=[x for x in nearby if int(x['output'])==frame]
    row=next((x for x in exact if int(x['crc32'],16)==crc),None)
    # ares can produce two callback images between logs. Keep the original
    # capture. Accept its metadata from an adjacent, identical image only
    # if the field log skipped this output number entirely and brackets it.
    if not exact and {int(x['output']) for x in nearby}=={frame-1,frame+1}:
        row=next((x for x in nearby if int(x['crc32'],16)==crc),None)
        if row:
            print(f"Output {frame} for {group}-{mode} fell between field samples. "
                  f"Capture CRC agrees with adjacent output {row['output']}.")
    if row is None:raise ValueError(f'{p} did not match a frame in state.csv')
    build=json.loads((root/'run.json').read_text()).get('video')
    expected={'fd_pads' :1 if group=='solo' else 4,'fd_mode':0 if group=='solo' else 2,
              'gamemap':1,'fd_bloom':int(build=='Enhanced'),'fd_fast':int(mode!='fine'),'fd_turbo':int(mode=='turbo'),
              'fd_rdp':int(mode=='rdp'),'inmenu':0,'paused':0,'automapactive':0}
    for k,v in expected.items():
        if k not in row and k in ('fd_bloom','fd_rdp','fd_fast','fd_turbo'):continue
        if int(row[k])!=v:raise ValueError(f'{p} expected {k}={v}')
    result=rgb.astype(np.float32),int(row['gametic']),frame
    return result+(int(row['output']),) if evidence else result

def mask(group):
    # Exclude outer margins, HUD/score strips, guns and four-player crosshairs.
    keep=np.zeros((480,640),dtype=bool)
    if group=='solo':
        keep[4:400,10:630]=True
        keep[248:,232:408]=False
    else:
        part=keep[:240,:320]
        part[34:236,10:310]=True
        part[148:,112:208]=False
        part[106:134,146:174]=False
        keep=np.tile(part,(2,2))
    return keep

def difference(a,b,keep):
    err=(a-b)[keep]
    mae=float(np.abs(err).mean(dtype=np.float64))
    rms=float(np.sqrt(np.mean(err*err,dtype=np.float64)))
    return dict(pixels=len(err),same_rgb_percent=round(np.all(err==0,axis=1).mean()*100,4),
                mae=round(mae,4),rmse=round(rms,4),
                psnr_db=round(20*math.log10(255/rms),4) if rms else 'inf',
                max_channel_error=int(np.abs(err).max()))

def stationary_signatures(root,group,mode,output):
    first,last=(605,815) if group=='solo' else (804,994)
    with (root/(group+'-'+mode)/'state.csv').open() as f:
        rows=[r for r in csv.DictReader(f) if first<=int(r['field'])<=last]
    if len(rows)!=last-first+1:raise ValueError('Incomplete stationary trace')
    return {r['crc32'] for r in rows},{r['crc32'] for r in rows if int(r['output'])==output}

def report(root,base):
    data=[]
    for group in ['solo','four']:
        keep=mask(group)
        for mode,label in [('rdp',json.loads((root/'run.json').read_text()).get('video','RDP'))]:
            if not (root/(group+'-'+mode)).is_dir():continue
            target,ref_tic,output,old_meta=read_frame(base,group,mode,True)
            rgb,tic,check_output,new_meta=read_frame(root,group,mode,True)
            assert output==check_output
            prior,prior_frame=stationary_signatures(base,group,mode,old_meta)
            new,new_frame=stationary_signatures(root,group,mode,new_meta)
            full=np.any(rgb!=target,axis=2)
            metrics=difference(rgb,target,keep)
            info=dict(scene=group,output=output,video=label,tic=tic,baseline_tic=ref_tic,
                      metadata_output=new_meta,baseline_metadata_output=old_meta,
                      full_frame_pixels=full.size,full_frame_changed=int(full.sum()),
                      world_changed=int(full[keep].sum()),**metrics,
                      baseline_unique_crcs=len(prior),candidate_unique_crcs=len(new),
                      shared_crcs=len(prior&new),
                      frame_crc_seen_in_baseline=int(bool(new_frame&prior)),
                      old_frame_crc_seen_in_candidate=int(bool(prior_frame&new)))
            data.append(info)
            print(f"{group} {label}: {info['full_frame_changed']}/{full.size} RGB pixels changed, "
                  f"{info['world_changed']} in world mask, MAE {metrics['mae']:.4f}. "
                  f"{len(prior&new)} shared stationary CRCs.")
    if not data:raise ValueError('Missing candidate scenes')
    with (root/'quality.csv').open('w') as f:
        writer=csv.DictWriter(f,fieldnames=data[0])
        writer.writeheader()
        writer.writerows(data)

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('directory',type=Path)
    ap.add_argument('baseline',type=Path,nargs='?',default=Path(__file__).resolve().parent/'baseline')
    op=ap.parse_args()
    report(op.directory,op.baseline)
