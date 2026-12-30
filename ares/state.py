import argparse,csv,json
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument("folders",nargs='+')
p.add_argument("-n",type=int,default=30)
a=p.parse_args()
for path in a.folders:
 print(path)
 meta=Path(path).parent/"run.json"
 fixed=json.loads(meta.read_text()).get("video") if meta.exists() else None
 rows=list(csv.DictReader(open(path+'/state.csv')))
 last=None
 for r in rows:
  if not r.get('kills'):continue
  d={k:int(v) for k,v in r.items() if k!='crc32'}
  def line(d):
   video='RDP' if d.get('fd_rdp') else 'Turbo' if d.get('fd_turbo') else 'Fast' if d.get('fd_fast') else 'Fine'
   if d.get('fd_bloom'):video+=' + Glow'
   if fixed:video=fixed
   return '%4d /%4d  tic %4d  %d:%d %dP  (%6d,%6d) %3d° HP %3d ammo %3d K %d   f %3d  menu %d.%d  paused %d.%d  save %d   %s'%(
 d['field'],d['output'],d['gametic'],d['fd_mode'],d['gamemap'],d['fd_pads'],d['viewx']>>16,d['viewy']>>16,(d['viewangle']%2**32)*360/2**32,d['health'],d['ammo'],d['kills'],d['framecount'],d['stage'],d.get('pick',0),d['paused'],d['cursor'],d['fd_continue'],video)
  keep=tuple(d.get(k) for k in ('gamemap','fd_mode','fd_pads','paused','inmenu','cursor','fd_continue','fd_fast','fd_turbo','fd_rdp','fd_bloom','stage','health','kills','notice'))
  if keep!=last or d['field']%a.n==0 or r is rows[-1]:print(line(d))
  last=keep
