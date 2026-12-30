#!/usr/bin/env python3
"""Resolve F64 counters from the matching unstripped MIPS ELF."""
from pathlib import Path
import argparse
import subprocess
import os
import sys

WATCH = """automapactive cursor fd_continue fd_fraglimit fd_mode fd_pads
fd_skill menufield framecount gameaction gameepisode gamemap gamestate gametic inmenu
leveltime netcmds notice paused pick players screenblocks stage victory viewangle viewx viewy""".split()

def player_layout(elf, array_size):
    # Use target DWARF instead of assuming host packing or a fixed build layout.
    args = ['mips64-elf-readelf', '--debug-dump=info', str(elf)]
    with subprocess.Popen(args, stdout=subprocess.PIPE, text=True, errors='replace',
                          env={**os.environ, 'LC_ALL':'C'}) as proc:
        match = False
        stride = 0
        members = {}
        name = ''
        try:
            for line in proc.stdout:
                if 'DW_AT_name ' in line:
                    name = line.split(':')[-1].strip()
                    if name == 'player_s':
                        match = True
                        members = {}
                        stride = 0
                    continue
                if not match: continue
                if 'DW_AT_byte_size ' in line and not stride:
                    stride = int(line.split(':')[-1].strip(), 0)
                    if stride * 4 != array_size:
                        raise ValueError('player_s size does not match players[4]')
                if 'DW_AT_data_member_location:' in line and name in ('ammo','health','killcount','readyweapon','cmd'):
                    members[name] = int(line.split(':')[-1].strip(), 0)
                    if len(members)==5 and stride:
                        return stride, members
            raise ValueError('Missing player_s layout. Supply an ELF with debug information.')
        finally:
            if proc.poll() is None: proc.terminate()

def symbols(elf):
    # -p preserves the source-file group for locals with duplicate names.
    raw = subprocess.check_output(['mips64-elf-nm','-apS',str(elf)],text=True)
    unit = ''
    table = {}
    for line in raw.splitlines():
        parts = line.split()
        if len(parts)==3 and parts[1]=='a' and parts[2].endswith('.c'):
            unit = Path(parts[2]).name
        elif len(parts)==4 and parts[2] in 'BbDdGgSsRr':
            addr,size,kind,name = parts
            if name=='cursor' and unit!='fdfront.c':continue
            if name=='field': name='menufield'
            if name in WATCH or name in ('fd_turbo','fd_rdp','fd_fast','fd_bloom') or (
                name.startswith('fd_rdp_') and name.isidentifier() and int(size,16)==4):
                if name in table:raise ValueError(f'Ambiguous ELF data symbol {name}')
                table[name] = int(addr,16),int(size,16)
    missing = set(WATCH)-table.keys()
    if missing: raise ValueError('Missing symbols '+str(sorted(missing)))
    stride, layout = player_layout(elf,table['players'][1])
    probes = {k:table[k][0] for k in WATCH}
    for key in ['fd_bloom','fd_fast','fd_turbo','fd_rdp',*sorted(k for k in table if k.startswith('fd_rdp_'))]:
        if key in table:
            if table[key][1]!=4:raise ValueError(f'Expected a 32-bit word for {key}')
            probes[key] = table[key][0]
    for i in range(4):
        # First command word packs forward, strafe and turn components.
        probes[f'p{i+1}_move']=probes['players']+stride*i+layout['cmd']
        for key,member in [('health','health'), ('ammo','ammo'), ('kills','killcount')]:
            probes[('' if not i else f'p{i+1}_')+key]=probes['players']+stride*i+layout[member]
    probes['readyweapon']=probes['players']+layout['readyweapon']
    # A pickup can change weapon before the first pistol shot. Observe
    # all four ammo pools, weapon transitions and completed tic commands.
    for i in range(4):
        for j,key in enumerate(('clip','shell','cell','rocket')):
            probes[f'p{i+1}_{key}']=probes['ammo']+i*stride+j*4
        for key,j in [('weapon',0),('pending',4)]:
            probes[f'p{i+1}_{key}']=probes['readyweapon']+i*stride+j
        for j in range(12):
            probes[f'p{i+1}_cmd{j}']=probes['netcmds']+(i*12+j)*8+4

    if any(x%4 or not 0x80000000 <= x < 0x80800000 for x in probes.values()):
        raise ValueError('Invalid RDRAM address')
    return ''.join(f'{key} {value:08x}\n' for key,value in probes.items())

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('elf', type=Path)
    ap.add_argument('output', nargs='?', type=Path)
    args=ap.parse_args()
    s=symbols(args.elf)
    if args.output: args.output.write_text(s)
    else: sys.stdout.write(s)
