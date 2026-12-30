"""Generate a diagnostic build that samples counters on each call to the camera, in player order."""
from pathlib import Path as P
import shutil,sys
orig,new=map(P,sys.argv[1:])
shutil.copytree(orig,new,ignore=shutil.ignore_patterns('*.z64','build','*.pyc'))
p=new/'src/fdfront.c'
s=p.read_text()
stages='time_camera time_bsp time_planes time_masked time_walljoin time_submit time_copy time_reuse time_depth time_sort uploads commands flat_loads scene_hits replays pixels cpu_pixels'.split()
c='\n'.join('extern '+('volatile ' if st.startswith('time_') else '')+'unsigned fd_rdp_'+st+';' for st in stages)
c+='\n'+'\n'.join('unsigned fd_rdp_v%d_%s;'%(i,st) for i in range(1,5) for st in stages)
c+='\nstatic unsigned before_lens[%d];\nstatic void lens_start(void){'%len(stages)
c+='\n'.join(f'before_lens[{i}]=fd_rdp_{st};' for i,st in enumerate(stages))
c+='}\nstatic void lens_finish(int slot){switch(slot){'
for slot in range(4):
 c+=f'case {slot}:\n'
 for i,st in enumerate(stages):c+=f'fd_rdp_v{slot+1}_{st}+=fd_rdp_{st}-before_lens[{i}];\n'
 c+='break;\n'
c+='}}\n'
assert s.count('R_RenderPlayerView(pl);')==1
p.write_text(s.replace('static void split(void) {',c+'static void split(void) {').replace('R_RenderPlayerView(pl);','lens_start();R_RenderPlayerView(pl);lens_finish(p);'))
