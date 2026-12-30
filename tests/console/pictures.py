#!/usr/bin/env python3
"""pictures.py RESULT.csv...: do all pictures match the values in the test ROM?"""
import re,sys
from pathlib import Path
want=re.findall(r'0x(\w{8})',(Path(__file__).resolve().parents[2]/'engine/src/fdtest_expected.h').read_text())
for f in sys.argv[1:]:
    got=[l.strip().split(',')[10] for l in open(f) if l.startswith('STEP,')]
    print(f,sum(a==b for a,b in zip(got,want)),'of',len(want))
    if got!=want:raise SystemExit(1)
