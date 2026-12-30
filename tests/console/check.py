#!/usr/bin/env python3
"""Check the stored console-test results and print the comparison.

Every game state must agree between all versions and both emulators. Pictures
must agree between the emulators and with the values built into the test ROM.
With still liquids, every picture of 0.11 must also agree with 0.10.1. 0.12
draws floors in other colors and compares them with a plain C version instead.
0.13 draws walls with exact geometry. tools/checkwall.py checks their pixels.
0.14 changes the sound only, so every picture must agree with 0.13.
0.15 draws sprites and grates at the full width. tools/checksprite.py checks
their pixels. 0.16 shows the same pictures. 0.17 draws straight into the output,
in 240 lines and 16-bit colors, so all pictures differ from those before. 0.18
changes the brightness from pixel to pixel, so they differ again. So do those of
0.19, with see-through effects, shadows, and columns of one pixel for one player.
0.20 only corrects the haze and the light of muzzle flashes with one player, so
all pictures for four must agree with 0.19.

Up to 0.16 the time of a picture is its drawing and the longer of the game step
and what the RDP still does after it, which overlapped in play. From 0.17 on the
RDP works ahead, and it is the game step and the drawing.
"""
import csv,re,sys
from pathlib import Path
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
NAMES=['4P DM01','4P DM08','4P DM11','4P DM18','1P E1M1','1P E3M9','1P P2 M11','1P P2 M26']
RUNS=['0.19-ares','0.20-ares','0.19-gopher64','0.20-gopher64']
OLD=['0.10-ares','0.10-gopher64','0.10.1-ares','0.10.1-gopher64','0.11-ares','0.11-gopher64','0.11-plain-liquids-ares','0.11-all-sound-ares','0.11-all-sound-gopher64','0.12-ares','0.12-gopher64','0.13-ares','0.13-gopher64','0.14-ares','0.14-gopher64','0.15-ares','0.15-gopher64','0.16-ares','0.16-gopher64','0.17-ares','0.17-gopher64','0.18-ares','0.18-gopher64']
def load(name):
    out={}
    for r in csv.reader(open(HERE/f'{name}.csv')):
        if r[0]=='STEP':out[int(r[1]),int(r[2])]=([int(x)/46875 for x in r[3:7]],r[10],r[11])
    assert len(out)==8*144,name
    return out
def main():
    data={n:load(n) for n in RUNS+OLD}
    first=data[RUNS[0]]
    last=data['0.20-ares']
    for n in data:
        assert all(first[k][2]==data[n][k][2] for k in first),n+' has a different game state'
    same=lambda a,b:[k for k in first if data[a][k][1]!=data[b][k][1]]
    # Step 47 on DM11 has a player exactly on a wall's line, where 0.10 used a stray value.
    assert same('0.10-ares','0.10.1-ares')==same('0.10-gopher64','0.10.1-gopher64')==[(2,47)]
    assert not same('0.10.1-ares','0.10.1-gopher64') and not same('0.11-ares','0.11-gopher64')
    assert not same('0.10.1-ares','0.11-plain-liquids-ares')
    liquids=len(same('0.10.1-ares','0.11-ares'))
    assert liquids==239,liquids
    # The same images of 0.11, built to count sound in the same way as 0.12.
    assert not same('0.11-ares','0.11-all-sound-ares') and not same('0.11-ares','0.11-all-sound-gopher64')
    assert not same('0.12-ares','0.12-gopher64') and not same('0.13-ares','0.13-gopher64')
    assert not same('0.13-ares','0.14-ares') and not same('0.13-ares','0.14-gopher64')
    assert not same('0.15-ares','0.15-gopher64')
    assert not same('0.15-ares','0.16-ares') and not same('0.15-ares','0.16-gopher64')
    assert not same('0.17-ares','0.17-gopher64') and len(same('0.16-ares','0.17-ares'))==8*144
    assert not same('0.18-ares','0.18-gopher64') and len(same('0.17-ares','0.18-ares'))==8*144
    assert not same('0.19-ares','0.19-gopher64')
    assert not same('0.20-ares','0.20-gopher64') and all(s>3 for s,i in same('0.19-ares','0.20-ares'))
    header=(HERE.parents[1]/'engine/src/fdtest_expected.h').read_text()
    assert [v[2:] for v in re.findall(r'0x\w{8}',header)]==[last[s,i][1] for s in range(8) for i in range(144)],'Test ROM values'
    print('1,152 game states agree in all versions and runs. Pictures agree between emulators and with the test ROM.')
    print('Milliseconds per picture in play')
    print(f"{'':11}"+''.join(f"{n:>17}" for n in RUNS))
    def time(n,t):return t[1]+(t[0] if n>='0.17' else max(t[0],t[3]))
    def mean(n,scenes):return sum(time(n,data[n][s,i][0]) for s in scenes for i in range(144))/144/len(scenes)
    for s,label in enumerate(NAMES):print(f'{label:11}'+''.join(f'{mean(n,[s]):17.2f}' for n in RUNS))
    for label,scenes in [('4 players',range(4)),('1 player',range(4,8)),('All',range(8))]:
        print(f'{label:11}'+''.join(f'{mean(n,scenes):17.2f}' for n in RUNS))
    rows=list(csv.DictReader(open(HERE/'maps.csv')))
    assert len(rows)==100 and all(r['same']=='1' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.11.csv')))
    assert len(rows)==100 and all(r['same']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.12.csv')))
    assert len(rows)==100 and all(r['same_world']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.13.csv')))
    assert len(rows)==100 and all(r['same_world']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.14.csv')))
    assert len(rows)==100 and all(r['same_world']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.15.csv')))
    assert len(rows)==100 and all(r['same_world']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.16.csv')))
    assert len(rows)==100 and all(r['same_world']==r['same_picture']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.17.csv')))
    assert len(rows)==100 and all(r['same_world']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.18.csv')))
    assert len(rows)==100 and all(r['same_world']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.19.csv')))
    assert len(rows)==100 and all(r['same_world']==r['pictures']=='48' for r in rows)
    rows=list(csv.DictReader(open(HERE/'maps-0.20.csv')))
    assert len(rows)==100 and all(r['same_world']==r['pictures']=='48' for r in rows)
    gain=sorted(float(r['ms_0.20'])/float(r['ms_0.19'])-1 for r in rows)
    print(f'100 maps with 48 pictures each have the game states of 0.19. Time per picture in ares changes by {gain[0]:+.1%} to {gain[-1]:+.1%}, median {(gain[49]+gain[50])/2:+.1%}.')
if __name__=='__main__':main()
