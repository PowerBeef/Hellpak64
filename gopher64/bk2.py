"""Turn the ares runner's event list (1:40-56:START) into a BizHawk input log."""
import sys
B=['DPad U','DPad D','DPad L','DPad R','Start','Z','B','A','C Up','C Down','C Left','C Right','L','R']
NAME={'UP':'DPad U','DOWN':'DPad D','LEFT':'DPad L','RIGHT':'DPad R','START':'Start','Z':'Z','B':'B','A':'A','CU':'C Up','CD':'C Down','CL':'C Left','CR':'C Right','L':'L','R':'R'}
AX={'FWD':('y',85),'BACK':('y',-85),'SR':('x',85),'SL':('x',-85)}
def log(events,pads,fields,shift=0):
    ev=[]
    for e in events:
        p,span,keys=e.split(':');lo,hi=map(int,span.split('-'))
        ev.append((int(p),lo+shift,hi+shift,keys.split('+')))
    cols=[f'P{p} X Axis|P{p} Y Axis|'+'|'.join(f'P{p} {b}' for b in B) for p in range(1,pads+1)]
    out=['[Input]','LogKey:#'+'#'.join('|'.join(c.split('|'))+'|' for c in cols)]
    for f in range(fields):
        line='|'
        for p in range(1,pads+1):
            x=y=0;down=set()
            for q,lo,hi,keys in ev:
                if q==p and lo<=f<=hi:
                    for k in keys:
                        if k in AX:
                            a,v=AX[k]
                            if a=='x':x+=v
                            else:y+=v
                        elif k in NAME:down.add(NAME[k])
                        elif k[0] in 'XY':
                            v=round(int(k[1:])/32767*85)
                            if k[0]=='X':x+=v
                            else:y-=v
                        else:raise SystemExit('Bad button '+k)
            line+=f'{x:5d},{y:5d},'+''.join('X' if b in down else '.' for b in B)+'|'
        out.append(line)
    return '\n'.join(out+['[/Input]',''])
if __name__=='__main__':
    print(log(sys.argv[3:],int(sys.argv[1]),int(sys.argv[2])),end='')
