"""Append the 0.10 evidence once or compare the intact SQLite copy with the archive."""
import csv, sqlite3, sys, json
from pathlib import Path
root=Path(__file__).resolve().parents[1]
source=root/'research/F64-Nightshift-References.sqlite'
write=sys.argv[1:]==['--append']
db=sqlite3.connect(source.as_uri()+'?mode='+('rw' if write else 'ro'),uri=True)
def quoted(name):
    assert name.replace('_','').isalnum()
    return '"'+name+'"'
notes={
    'release_10':'F64 Nightshift 0.10 Enhanced alpha. 22429696 bytes. SHA-256 0e0659f07ff98dad73b797ddee60aec45c81343b1a476219412a73f90c56d43f',
    'sweep_10': (root/'tests/maps/summary10.json').read_text(),
    'decisions_10': (root/'research/README.md').read_text(),
}
with db:
    if write:db.execute("BEGIN IMMEDIATE")
    for table,src in {
        'benchmark_10':'research/tables10/metrics.csv','pacing_10':'research/pace.csv',
        'gaps_10':'research/gaps.csv','cameras_10':'tests/replay/cameras.csv',
        'timing_10':'tests/replay/timings.csv','replay_10':'tests/replay/budget.csv',
        'players_10':'research/players.csv','cadence_10':'research/tables10/cadence.csv',
    }.items():
        with (root/src).open(newline='') as f: head,*rows=csv.reader(f)
        assert rows and all(len(row)==len(head) for row in rows)
        def kind(col):
            for conv,affinity in [(int,'INTEGER'),(float,'REAL')]:
                try:list(map(conv,col))
                except ValueError:continue
                return conv,affinity
            return str,'TEXT'
        casts,types=zip(*(kind(col) for col in zip(*rows)))
        data=[tuple(c(x) for c,x in zip(casts,row)) for row in rows]
        if write:
            db.execute('CREATE TABLE '+quoted(table)+' ('+', '.join(quoted(h)+' '+t for h,t in zip(head,types))+')')
            db.executemany('INSERT INTO '+quoted(table)+' VALUES ('+','.join('?'*len(head))+')',data)
        assert db.execute('SELECT * FROM '+quoted(table)+' ORDER BY rowid').fetchall()==data,src
    if write:db.executemany('INSERT INTO notes VALUES (?,?)',notes.items())
    assert notes.items()<=dict(db.execute('SELECT * FROM notes')).items()
    for tab,count in [('sources',12),('concepts',44),('evidence',122)]:assert db.execute('SELECT COUNT(*) FROM '+tab).fetchone()==(count,)
    assert db.execute('PRAGMA integrity_check').fetchall()==[('ok',)]
    assert not db.execute('PRAGMA foreign_key_check').fetchall()
db.close()
print('Verified the 0.10 reference tables, notes and historical source inventory.')
