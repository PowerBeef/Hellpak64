"""Compile the original MIDI events into RDK MID64 with a locally generated GM bank.

No downloaded samples or external music. Sound design uses additive harmonics and
deterministic transient/noise drums. The source scores are never composed here.
"""
from pathlib import Path
from struct import pack, unpack_from, iter_unpack
from math import sin, pi, exp, tanh, log2
import argparse, hashlib, random, subprocess, tempfile, os, re, shutil

ROOT = Path(__file__).resolve().parents[1]
def chunk(kind, payload):
    return kind+pack('<I', len(payload))+payload+b'\0'*(len(payload)%2)
def section(kind, name, items):
    return chunk(kind, name+b''.join(chunk(k,v) for k,v in items))

# Harmonic amplitudes, attack seconds, fall seconds, sustain reduction in cB, release seconds.
voices=[
 ((1,.47,.16,.085,.03,.04),.003,1.26,230,.19), # keys
 ((1,.05,.12,.05,.18,.02,.055),.002,.67,390,.26),
 ((1,.54,.18,.53,.05,.08,.03,.1),.008,.50,10,.10),
 ((1,.49,.27,.21,.18,.14,.12,.04),.003,.55,195,.10), # plucked
 ((1,.4,.10,.11,.06,.04,.03),.006,.48,48,.065), # bass
 ((1,.48,.32,.25,.18,.15,.13,.09),.018,.56,28,.12),
 ((1,.40,.23,.16,.14,.1,.08,.06),.052,1.10,25,.28), # strings
 ((1,.84,.47,.26,.15,.16,.05,.05),.016,.28,48,.10),
 ((1,.15,.61,.14,.19,.08,.15),.008,.43,40,.11),
 ((1,.18,.052,.035,.01),.014,.35,22,.18),
 ((1,.30,.42,.21,.19,.17,.14,.12),.004,.34,26,.11),
 ((1,.54,.32,.08,.11,.06,.04),.11,.96,22,.40),
 ((1,.19,.07,.23,.08,.06,.02,.06),.036,.84,45,.40),
 ((1,.68,.52,.19,.034,.072,.034),.002,.36,160,.11),
 ((1,.082,.25,.08,.02,.001),.003,.51,610,.16),
 ((1,.15,.1,.13,.28,.02,.12),.012,.25,330,.14),
]
def tone(group, variant, period):
    harm=voices[group][0]
    # Half the bank uses a darker voicing, the other half a brighter one.
    def oscillator(i):
        p=2*pi*i/period
        v=sum(a*sin(p*n)*(1.0 if variant else .83**(n-1)) for n,a in enumerate(harm,1) if 2*n<period)
        if group==3 and variant: return tanh(3.3*v)
        return v
    return [oscillator(i%period) for i in range(512+32)]
def drum(k):
    r=random.Random(105+k)
    cym=k in [42,44,46,49,51,52,53,55,57,59]
    tom=k in [41,43,45,47,48,50]
    snare=k in [37,38,39,40]
    length=.41 if cym and k not in [42,44] else .23
    rate=14080
    wave=[];last=0
    for n in range(16*round(rate*length/16)):
        t=n/rate; noise=r.uniform(-1,1); high=(noise-last)*.5;last=noise
        if k in [35,36]:
            v=sin(2*pi*((47+3*(k-35))*t+1.60*(1-exp(-78*t))))*exp(-18*t)+.16*noise*exp(-260*t)
        elif cym:
            v=(high+.12*sin(2*pi*4121*t)+.04*sin(2*pi*5520*t))*exp(-t*(64 if k in [42,44] else 9))
        elif snare:
            v=(.9*noise*exp(-24*t)+.64*sin(2*pi*(221-7*(k-37))*t)*exp(-36*t))
        elif tom:
            v=sin(2*pi*((82+10*(k-41))*t+.45*(1-exp(-50*t))))*exp(-17*t)+.14*noise*exp(-140*t)
        else:
            v=(.42*high+sin(2*pi*(140+14*(k-35))*t))*exp(-42*t)
        wave.append(v*min(1,(16*round(rate*length/16)-n)/80))
    return wave

def sf2():
    fmt=lambda fmt,*a: pack('<'+fmt,*a)
    hdr=section(b'LIST',b'INFO',[(b'ifil',fmt('HH',2,1)),(b'isng',b'EMU8000\0'),(b'INAM',b'FD64 synthesis\0\0')])
    pcm=bytearray()
    samples=[]
    def sample(pcm_float,root,loop,amplitude):
        gain=amplitude*32767/max(abs(v) for v in pcm_float)
        x=[round(gain*v) for v in pcm_float]
        first=len(pcm)//2
        pcm.extend(fmt(f'{len(x)}h',*x));pcm.extend(bytes(92))
        idx=len(samples)
        samples.append(fmt('20sIIIIIBbHH',('tone-%03d'%idx).encode(),first,first+len(x),first,first+(512 if loop else len(x)),14080,root,0,0,1))
        return idx
    # Pitch ranges keep high-register mixer reads and folded harmonics bounded.
    ranges=[(0,77,69,32),(78,100,93,8),(101,127,105,4)]
    waves={(g,b,root):sample(tone(g,b,period),root,True,.48 if g==4 else .39)
           for g in range(16) for b in (0,1) for _,_,root,period in ranges}
    percussion={k:sample(drum(k),k,False,.72 if k in [35,36,38,40] else .48) for k in range(35,82)}
    ph=[];pb=[];pg=[];inst=[];ib=[];ig=[]
    def gen(i,val):ig.append(fmt('HH',i,val&65535))
    for prog in range(129):
        label=('timbre-%03d'%prog).encode()
        ph.append(fmt('20sHHHIII',label,prog if prog<128 else 0,128 if prog==128 else 0,len(pb),0,0,0))
        pb.append(fmt('HH',len(pg),0))
        pg.append(fmt('HH',41,len(inst)))
        inst.append(fmt('20sH',label,len(ib)))
        if prog==128:
            for key,index in percussion.items():
                ib.append(fmt('HH',len(ig),0))
                gen(43,key|(key<<8));gen(38,-2100);gen(56,0);gen(53,index)
        else:
            g=prog//8
            _,attack,decay,sustain,release=voices[g]
            for low,high,root,_ in ranges:
                ib.append(fmt('HH',len(ig),0))
                gen(43,low|(high<<8));gen(34,round(1200*log2(attack*(1+.07*(prog%4)))))
                gen(36,round(1200*log2(decay)));gen(37,sustain)
                gen(38,round(1200*log2(release)));gen(54,1)
                gen(53,waves[g,int(prog%8>=4),root])
    ph.append(fmt('20sHHHIII',b'EOP',0,0,len(pb),0,0,0))
    pb.append(fmt('HH',len(pg),0));pg.append(bytes(4))
    inst.append(fmt('20sH',b'EOI',len(ib)))
    ib.append(fmt('HH',len(ig),0));ig.append(bytes(4))
    samples.append(fmt('20sIIIIIBbHH',b'EOS',0,0,0,0,0,0,0,0,0))
    parts=[(b'phdr',ph),(b'pbag',pb),(b'pmod',[bytes(10)]),(b'pgen',pg),(b'inst',inst),
           (b'ibag',ib),(b'imod',[bytes(10)]),(b'igen',ig),(b'shdr',samples)]
    return chunk(b'RIFF',b'sfbk'+hdr+section(b'LIST',b'sdta',[(b'smpl',pcm)])+section(b'LIST',b'pdta',[(k,b''.join(v)) for k,v in parts]))

def songs(file):
    raw=file.read_bytes()
    magic,n,o=unpack_from('<4sII',raw)
    if magic!=b'IWAD' or o+16*n>len(raw): raise ValueError('invalid WAD')
    for offset,size,name in iter_unpack('<II8s',raw[o:o+16*n]):
        name=name.rstrip(b'\0')
        if not name.startswith(b'D_'):continue
        if not re.fullmatch(rb'D_[A-Z0-9_]{1,6}',name):raise ValueError('invalid music name')
        mid=raw[offset:offset+size]
        if len(mid)!=size or not mid.startswith(b'MThd'): raise ValueError(f'expected complete MIDI in {file}/{name}')
        yield name.decode(),mid

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('wads',nargs=3,type=Path,help='freedoom1.wad freedoom2.wad freedm.wad, version 0.13.0')
    p.add_argument('--out',type=Path,default=ROOT/'filesystem/cart/music')
    a=p.parse_args()
    converter=shutil.which('audioconv64')
    if not converter:raise RuntimeError('Add the RealityDevKit tools to PATH')
    with tempfile.TemporaryDirectory() as td:
        stage=Path(td)
        bank=stage/'bank.sf2'; bank.write_bytes(sf2())
        out=stage/'cart';out.mkdir()
        subprocess.run([converter,'--sf-compress','0','-o',str(out),str(bank)],check=True)
        preset,region,sample=unpack_from('>HHH',(out/'bank.sf64').read_bytes(),6)
        if (preset,region)!=(129,431) or not 0<sample<=143:raise ValueError((preset,region,sample))
        print(f'Bank: {preset} presets, {region} regions, {sample} distinct samples')
        for i,wad in enumerate(a.wads):
            music=dict(songs(wad))
            if i==0 and music.pop('D_INTROA')!=music['D_INTRO']:raise ValueError('intro alias mismatch')
            if len(music)!=(40,35,35)[i]:raise ValueError('unsupported input version or order')
            dest=out/str(i);dest.mkdir()
            files=[]
            for name,mid in sorted(music.items()):
                fp=stage/(name+'.mid');fp.write_bytes(mid);files.append(str(fp))
            subprocess.run([converter,'--mid-compress','1','-o',str(dest),*files],check=True)
            if not all((dest/(name+'.mid64')).stat().st_size>=24 for name in music):raise ValueError('missing track')
            print(f'Mode {i}: {len(files)} compiled sequences')
        a.out.mkdir(exist_ok=True,parents=True)
        shutil.copytree(out,a.out,dirs_exist_ok=True)
        print('Total music bytes:',sum(q.stat().st_size for q in out.rglob('*') if q.is_file()))
if __name__=='__main__':main()
