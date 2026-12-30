#!/usr/bin/env python3
"""record.py RESULT.csv : store its picture checks in the test ROM's source.

Run this only when a picture is meant to change. A faster renderer must match
the pictures that are already recorded.
"""
import sys
from pathlib import Path
rows={}
for line in open(sys.argv[1]):
    v=line.strip().split(',')
    if v[0]=='STEP':rows.setdefault(int(v[1]),{})[int(v[2])]=v[10]
assert len(rows)==8 and all(len(r)==144 for r in rows.values())
out=['// Picture checks recorded by tests/console/record.py. Do not edit.','TEST_DATA static const unsigned test_expected[TESTS][TEST_STEPS]={']
for s in range(8):
    out.append('{')
    for i in range(0,144,8):out.append(','.join('0x'+rows[s][j] for j in range(i,i+8))+',')
    out.append('},')
(Path(__file__).resolve().parents[2]/'engine/src/fdtest_expected.h').write_text('\n'.join(out+['};',''])) 
