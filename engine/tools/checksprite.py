#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run random sprites, spectres, grates and copies of a view through the command builder,
draw the commands with a software RDP and check each pixel. See checksprite.c."""
from pathlib import Path
import os,re,subprocess,sys,tempfile
root=Path(__file__).resolve().parents[1]
doom=root/'vendor/doom/linuxdoom-1.10'
RDK=re.search(r"RDK=r'''(.*?)'''",(root/'tools/checkwall.py').read_text(),re.S)[1]
RDK=RDK.replace('#define rdpq_attach(...) ((void)0)','void test_attach(void);\n#define rdpq_attach(...) test_attach()')
JOIN='#define JOIN(a,b,hi) ((int)((hi)?((p[a]&0xffff0000u)|(p[b]>>16)):((p[a]<<16)|(p[b]&0xffff))))\n'
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp);(d/'rdk.h').write_text(RDK+JOIN);(d/'debug.h').write_text('')
    cc=os.getenv('CC_HOST','cc')
    subprocess.run([cc,'-std=gnu11','-g','-O2','-w','-fcommon','-fwrapv','-DFD_RENDER_FAST','-DNORMALUNIX','-DLINUX',
        '-fsanitize=address,undefined','-fno-sanitize-recover','-fno-sanitize=shift','-ffunction-sections','-fdata-sections','-Wl,--gc-sections',
        '-I'+tmp,'-I'+str(doom),'-I'+str(root/'src'),'-include','string.h','-include','strings.h',
        str(root/'tools/checksprite.c'),str(root/'src/fdpool.c'),str(root/'src/fdtone.c'),str(doom/'tables.c'),'-o',str(d/'sprite'),'-lm'],check=True)
    sys.exit(subprocess.run([str(d/'sprite')],env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')).returncode)
