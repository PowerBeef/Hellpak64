"""Write the offline 0.19 benchmark page from the stored results: benchmarks.py OUT.html"""
import base64,csv,json,re,sys
from pathlib import Path
D=Path(__file__).resolve().parent;T=D.parent/'tests'
VERSIONS=('0.18','0.19');BENCHES=('costs','gopher64','ares')
steps={};ranges={}
maps=[[int(r['players']),round(100*(float(r['ms_0.19'])/float(r['ms_0.18'])-1),1)] for r in csv.DictReader(open(T/'console/maps-0.19.csv'))]
for v in VERSIONS:
    for e in BENCHES:
        rows=[[] for _ in range(8)]
        if e=='costs':
            # Without the first picture of each scene, which includes loading
            for r in csv.DictReader(open(T/f'console-cost/{v}.csv')):rows[int(r['scene'])].append([round(float(r[k]),2) for k in('game','draw','wait','out')])
        else:
            for r in csv.reader(open(T/f'console/{v}-{e}.csv')):
                # game step, drawing, waiting for the RDP in it, the RDP after it, in ms
                if r[0]=='STEP':rows[int(r[1])].append([round(int(x)/46875,2) for x in r[3:7]])
        steps[f'{v}-{e}']=rows
        ranges[f'{v}-{e}']=[dict(s=r['scene'],fps=float(r['fps']),low=float(r['low'])) for r in csv.DictReader(open(T/f'ranges/{v}-{e}.csv'))]
pace=[{k:r[k] if k in('version','bench','scene') else float(r[k] or 0) for k in r} for r in csv.DictReader(open(T/'ranges/pace.csv')) if r['version'] in VERSIONS]
img=lambda p:'data:image/png;base64,'+base64.b64encode((D/'pictures'/p).read_bytes()).decode()
page=(D/'benchmarks.html.in').read_text()
style=re.search(r'<style>.*?</style>',(D/'report.html.in').read_text(),re.S)[0]
page=page.replace('/*style*/',style).replace('/*data*/',json.dumps(dict(steps=steps,ranges=ranges,maps=maps,pace=pace),separators=(',',':')))
for p in(D/'pictures').glob('*.png'):
    if f'@{p.stem}@' in page:page=page.replace(f'@{p.stem}@',img(p.name))
for r in csv.DictReader(open(T/'ranges/lag.csv')):
    if r['version'] not in VERSIONS:continue
    page=page.replace(f"@LAG{r['players']}{'' if r['version']==VERSIONS[1] else 'OLD'}@",r['mean_ms'])
assert not re.search(r'src="@|@LAG',page)
Path(sys.argv[1]).write_text(page)
