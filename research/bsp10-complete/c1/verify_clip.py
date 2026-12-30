"""Compare the candidate's small clip copy with memcpy. The scale step that it
also changed went away in 0.13, when walls got exact geometry."""
import os,subprocess,tempfile,sys
from pathlib import Path as P
source=(P(sys.argv[1])/'vendor/doom/linuxdoom-1.10/r_segs.c').read_text()
fn=source.index('static inline __attribute__((always_inline)) void save_clip(')
copy=source[fn:source.index('\n}',fn)+2]
test='''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
'''+copy+'''
int main(void) {
 int cases=0;
 srand(5);
 short src[320],ref[336],trial[336];
 for(int i=0; i<320; ++i) src[i]=(short)rand();
 for(int width=1;width<=320;++width){
  for(int start=0;start<=320-width;start++){
   for(int left=0;left<8;++left) {
    memset(ref,0xaa,sizeof ref);
    memset(trial,0xaa,sizeof trial);
    memcpy(ref+left,src+start,width*sizeof(short));
    save_clip(trial+left,src+start,width);
    assert(memcmp(ref,trial,sizeof ref)==0);
    cases++;
   }
  }
 }
 printf("Verified %d clip copies and red zones.\\n",cases);
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=P(tmp)/'check.c'
 p.write_text(test)
 subprocess.run(['cc','-fsanitize=address,undefined','-fno-sanitize-recover','-O1',str(p),'-o',str(p.with_suffix(''))],check=True)
 subprocess.run([str(p.with_suffix(''))],env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'),check=True)
