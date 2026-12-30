"""Render a single offline benchmark viewer using the archived ares observations."""
import base64,json,csv,sys
from pathlib import Path as P
d=P(__file__).resolve().parent
def read(p):
 with (d/p).open() as f:return list(csv.DictReader(f))
def img(path):return 'data:image/png;base64,'+base64.b64encode((d/path).read_bytes()).decode()
data=dict(pace=[r for r in read('pace.csv') if r['build'].startswith('0.')], gaps=[r for r in read('gaps.csv') if r['build'].startswith('0.')],replay=[r for r in read('../tests/replay/budget.csv') if r['build'] in ['visplay','live']], roster=read('players.csv'), shots=[img('../tests/trio/quick3/vi-0350.png'),img('../tests/trio/quick3/vi-0075.png'),img('../tests/trio/missing3/vi-0250.png')])
template=(d/'report.html.in').read_text()
P(sys.argv[1]).write_text(template.replace('/*input*/',json.dumps(data,separators=(',',':'))))
