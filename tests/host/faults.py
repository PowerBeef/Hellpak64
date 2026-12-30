#!/usr/bin/env python3
"""faults.py RESULT.txt...: does every game of play.sh end well, without a report?"""
import re,sys
games=bad=0
for f in sys.argv[1:]:
    for l in open(f):
        games+=1
        m=re.search(r'exit (\d+) reports (\d+) (.*)',l)
        starts=re.search(r'DONE starts (\d+) good (\d+)',l)     # STARTS=1: is the fog where it belongs?
        if not m or m[1]!='0' or m[2]!='0' or 'DONE' not in m[3] or (starts and starts[1]!=starts[2]):bad+=1;print('FAULT',l.strip())
print(f'{games} games, {bad} with a fault')
raise SystemExit(bad>0 or not games)
