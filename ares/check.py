"""Run against a suite result folder or the bundled reference."""
import csv, pathlib, sys, re, zlib, json
root=pathlib.Path(sys.argv[1] if len(sys.argv)>1 else "reference")
from perf import matches
meta=json.loads((root/'run.json').read_text())
enhanced=meta.get('video')=='Enhanced'
manifest={s['name']:s for s in meta['scenes']}
expected={'solo-rdp','four-rdp','phase2-rdp','duel-rdp','trio-rdp','door','phase2','duel','trio','quad','checkpoint','resume','missing','no-pak','pal'}
if not expected.issubset(manifest):raise SystemExit("Incomplete run manifest")
if enhanced and set(manifest)!=expected:raise SystemExit("Unexpected suite contents")
for scene in manifest:
    if not (root/scene/'state.csv').is_file():raise SystemExit('FAIL  Missing scene '+scene)
def expect(pass_test,description):
    if not pass_test: raise SystemExit("FAIL  "+description)
    print("PASS ",description)
def trace(name, size):
    folder=root/name
    log=(folder/'run.log').read_text(errors='replace')
    with (folder/'state.csv').open() as f:
        rows=[{k:int(v,16 if k=='crc32' else 10) for k,v in r.items()} for r in csv.DictReader(f)]
    done=re.search(r"Fields (\d+) outputs (\d+) audio samples (\d+) peak (\d+) nonzero (\d+)",log)
    output_ok=bool(done and int(done[2])>=len(rows)-3)
    if name=='pal' and done:
        # The PAL VI can become active before ares emits a valid image.
        # Count from the first valid frame and check the entire subsequent
        # cadence, including output during movement and firing.
        first=next((r['field'] for r in rows if r['output']),None)
        legacy='PASS' if output_ok else 'FAIL'
        print(f'NOTE  PAL first output at field {first}, {done[2]} outputs for {size} fields. '
              f'Original startup check (at least {size-3} outputs) {legacy}.')
        output_ok=(first is not None and first<45 and int(done[2])>=len(rows)-first+1 and
                   all(abs(r['output']-(r['field']-first+1))<=1 for r in rows[first-1:]))
    if not (done and int(done[1])==len(rows)==size==manifest[name]['count'] and output_ok and
            'Vulkan Enabled: using paraLLEl-RDP' in log and
            ('4194304' if name=='no-pak' else '8388608')+' bytes RDRAM' in log and
            (name=='no-pak' or int(done[5])>0) and rows[-1]['field']==len(rows)):
        raise SystemExit('FAIL  Emulator, output or audio evidence for '+name)
    if enhanced and name not in ('no-pak','missing'):
        active=[r for r in rows if r['gametic']>0 and not r['inmenu']]
        if not active or not all(matches(r,'Enhanced') for r in active):
            raise SystemExit('FAIL  Enhanced renderer flags in '+name)
        if not max(r.get('fd_rdp_commands',0) for r in active):
            raise SystemExit('FAIL  No opaque hardware walls in '+name)
    if not enhanced and not name.endswith('-rdp') and any(r.get('fd_rdp',0) for r in rows):
        raise SystemExit('FAIL  RDP selected unexpectedly in '+name)
    if name in ('duel','trio','quad','duel-rdp','trio-rdp','four-rdp','four-speed','four-turbo'):
        if enhanced:
            # Retain primary captures exactly as recorded. The archived
            # release uses a second read-only replay to observe all ammo.
            # New captures collect these words along with the main trace.
            more=root/name/'weapons.csv'
            full=rows
            if more.exists():
                with more.open() as f:
                    full=[{k:int(v,16 if k=='crc32' else 10) for k,v in r.items()} for r in csv.DictReader(f)]
                if len(full)!=len(rows) or any(a[k]!=b[k] for a,b in zip(rows,full)
                      for k in rows[0] if k not in ('crc32','output')):
                    raise SystemExit('FAIL  Extra weapon trace differs from the primary gameplay trace in '+name)
            if full[-1]['fd_rdp_shots']<=0:raise SystemExit('FAIL  No ranged fire in '+name)
            for pad in range(1,rows[-1]['fd_pads']+1):
                prefix=f'p{pad}_'
                def spent(a,b):
                    return any(b[prefix+k]<a[prefix+k] for k in ('clip','shell','cell','rocket'))
                attacks=[]
                firing=0
                for a,b in zip(full,full[1:]):
                    if not (a['gametic']>10 and b['gametic']>=a['gametic']):continue
                    if b['gametic']-a['gametic']>12:raise SystemExit('FAIL  Command history exceeded')
                    attacks.extend([b['field'] for tick in range(a['gametic'],b['gametic']) if b[prefix+'cmd'+str(tick%12)]&1])
                    firing+=int(spent(a,b))
                if not attacks:raise SystemExit(f'FAIL  No attack commands from P{pad} in {name}')
                if not firing:
                    timeline=[r[prefix+'weapon'] for r in full if r['gametic']>10 and r['field']<=attacks[-1]]
                    switch=len(set(timeline))>1 and any(r[prefix+'weapon']!=1 for r in full if attacks[0]<=r['field']<=attacks[-1])
                    if switch:
                        print(f'NOTE  {name} P{pad} changed weapon ({timeline[0]} to {timeline[-1]}) and submitted {len(attacks)} attack ticks without an observed ammunition decrease. This route verifies commands only for that port.')
                    if name.endswith('-rdp') or not switch:
                        raise SystemExit(f'FAIL  No ammunition spent by P{pad} in {name}')
        else:
            keys=['ammo']+[f'p{i}_ammo' for i in range(2,rows[-1]['fd_pads']+1)]
            for key in keys:
                if min(x[key] for x in rows if x['gametic']>10)>=50:
                    raise SystemExit(f'FAIL  No firing evidence from {key} in {name}')
    return rows
d=trace('door',960)
expect(d[-1]['fd_mode']==0 and d[-1]['gamemap']==1 and max(r['health'] for r in d)>=102 and d[-1]['kills']>=2 and max(r['viewy'] for r in d)>700*65536, 'Phase 1 • pickups, two kills and first doorway')
d=trace('phase2',865)
expect(d[-1]['fd_mode']==1 and d[-1]['gamemap']==1 and any(r['automapactive'] for r in d) and not d[-1]['automapactive'] and (enhanced or d[-1]['fd_fast']) and not d[-1]['inmenu'], 'Phase 2 • automap on and off, pause and resume')
for i,(name,count) in enumerate([('duel',600),('trio',600),('quad',850)],2):
    d=trace(name,count)
    expect(d[-1]['fd_mode']==2 and d[-1]['fd_pads']==i and not d[-1]['inmenu'] and d[-1]['gametic']>100 and (enhanced or min(r['ammo'] for r in d if r['gametic']>0)<50) and len(set(r['crc32'] for r in d[-150:]))>5, f'FreeDM • {i} players in motion')
d=trace('checkpoint',760)
r=next((x for x in d if x['notice']==1),None)
data=(root/'p2.flash').read_bytes() if (root/'p2.flash').is_file() else bytes.fromhex((root/'p2.flash.hex').read_text())
# The Phase 2 record starts at byte 56 up to 0.10 and at byte 96 from 0.10.1.
record=data[96 if data[4]==2 else 56:][:20]
expect(r and 0<r['ammo']<50 and r['health']>0 and r['fd_mode']==1 and r['gamemap']==1 and int.from_bytes(record[12:14],'big')==r['ammo'] and record[4]==r['health'] and len(data)==131072 and data[:4]==b'FD64' and zlib.crc32(data[:124])==int.from_bytes(data[124:128],'big'), 'FlashRAM • saved and verified first 128-byte page')
u=trace('resume',540)[-1]
expect(u['fd_continue'] and u['gametic']>50 and all(u[k]==r[k] for k in ('fd_mode','gamemap','health','ammo')), f"Cold restart • continued MAP01 with {r['ammo']} rounds")
d=trace('no-pak',100)
expect(not any(x['gametic'] or x['gamemap'] for x in d) and len(set(x['crc32'] for x in d[-20:]))==1, '4 MiB • gameplay blocked, inspect warning screenshot')
d=trace('missing',400)
expect(d[-1]['fd_pads']==2 and d[-1]['paused'] and d[-1]['inmenu'] and not d[-1]['gametic'], 'Missing controller • two-player simulation paused')
d=trace('pal',390)
expect(d[-1]['gametic']>100 and d[-1]['ammo']<50 and d[-1]['audio_samples']>350000, 'PAL • boot, move and fire')
for name,size in [('solo-speed',1295),('four-speed',1440)]:
    if name not in manifest:continue
    d=trace(name,size)
    expect(not d[360]['fd_fast'] and d[360]['fd_bloom'] and not d[-1]['fd_bloom'] and d[-1]['fd_fast'] and not d[-1]['inmenu'], name+' • Fine + Glow to Fast')

for name,size,at,players in [('solo-turbo',1295,605,1),('four-turbo',1440,804,4)]:
    if name not in manifest:continue
    rows=trace(name,size)
    expect(all(r['fd_turbo']==r['fd_fast']==1 and r['fd_bloom']==0 and r['fd_pads']==players
               and not r['inmenu'] for r in rows[at-1:]) and
           min(r['ammo'] for r in rows[at-1:])<50 and rows[-1]['gametic']>rows[at-1]['gametic']+200,
           name+' • Turbo selection, sustained simulation and firing')

def rdp(r,pads):
    return (matches(r,'Enhanced' if enhanced else 'RDP') and
            r['fd_pads']==pads and r['gamemap']==1 and not (r['inmenu'] or r['paused'] or r['automapactive']))

def rasterized(rows):
    keys=('fd_rdp_pixels','fd_rdp_commands','fd_rdp_uploads')
    return all((rows[-1][key]-rows[0][key])&0xffffffff for key in keys)

for name,size,at,players in [('solo-rdp',1295,605,1),('four-rdp',1440,804,4),
                             ('duel-rdp',680,380,2),('trio-rdp',850,580,3)]:
    if name not in manifest:continue
    d=trace(name,size)
    rows=d[at-1:]
    expect((enhanced or not d[at//2]['fd_rdp']) and any(r['paused'] for r in d[:at]) and rasterized(rows) and all(rdp(r,players) and r['fd_mode']==(2 if players>1 else 0)
           for r in rows) and (min(r['ammo'] for r in rows)<50 or (enhanced and players>1)) and
           rows[-1]['gametic']-rows[0]['gametic']>(size-at)//2 and len({r['crc32'] for r in rows})>5,
           name+' • pause, hardware wall draws, simulation and firing by every player')

if 'phase2-rdp' in manifest:
    d=trace('phase2-rdp',990)
    expect(all(matches(r,'Enhanced' if enhanced else 'RDP') and r['automapactive'] for r in d[425:448]) and
           d[420]['readyweapon']==d[539]['readyweapon'] and rasterized(d[499:700]) and
           all(rdp(r,1) and r['fd_mode']==1 for r in d[499:700]) and
           min(r['ammo'] for r in d[499:700])<50 and
           all(matches(r,'Enhanced' if enhanced else 'Fine + Glow') and not any(r[k] for k in ('paused','inmenu','automapactive'))
               for r in d[899:]) and d[-1]['gametic']>d[899]['gametic']+35,
           'Phase 2 • hardware walls, zoom without weapon change, firing and resume')
