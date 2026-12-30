from pathlib import Path
import tempfile,subprocess,sys,os
p=Path(sys.argv[1])/'vendor/doom/linuxdoom-1.10'
q=Path(sys.argv[2])/'vendor/doom/linuxdoom-1.10'
s='''
#include "tables.h"
#include "doomtype.h"
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include <stdio.h>
enum {FIELDOFVIEW=2048};
angle_t xtoviewangle[321],clipangle;
short viewangletox[FINEANGLES/2];
int wide_angletox[FINEANGLES/2];
int centerxfrac,centerx,viewwidth;
fixed_t FixedDiv(fixed_t a,fixed_t b){
 if((abs(a)>>14)>=abs(b))return (a^b)<0?MININT:MAXINT;
 return ((long long)a*FRACUNIT)/b;
}
'''
for name,source in [('base',p/'r_main.c'),('edited',q/'r_main.c')]:
 t=source.read_text()
 a=t.index('void R_InitTextureMapping (void)')
 b=t.index('\n}',a)+2
 text=t[a:b].replace('R_InitTextureMapping',name)
 if name=='base':text=text.replace('viewangletox','wide_angletox')
 s+=text+'\n'
s+='''
int main(void){
 for (int w=2; w<=320; ++w){
  viewwidth=w; centerx=w/2; centerxfrac=centerx*FRACUNIT;
  base();
  angle_t oldx[321], oldclip=clipangle;

  memcpy(oldx,xtoviewangle,sizeof(oldx));

  edited();
  assert(!memcmp(oldx,xtoviewangle,sizeof(oldx)));
  for(int i=0;i<FINEANGLES/2;i++)assert(wide_angletox[i]==viewangletox[i]);
  assert(oldclip==clipangle);
 }
 puts("All 319 widths matched all projection table entries");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 c=Path(tmp)/'projection.c'
 c.write_text(s)
 exe=c.with_suffix('')
 subprocess.run([os.getenv('CC_HOST','cc'),'-I'+str(q),'-O2','-DFD_RENDER_FAST','-fwrapv',str(c),str(q/'tables.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
