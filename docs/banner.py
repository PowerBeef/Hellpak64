"""Draws the banner of the front page from the title picture of Freedoom and the logo of the game."""
import zipfile,struct
import numpy as np
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,ImageFilter
root=Path(__file__).resolve().parents[1];out=root/'docs/banner.png'
d=zipfile.ZipFile(root/'upload/freedoom-0.13.0.zip').read('freedoom-0.13.0/freedoom1.wad')
_,n,pos=struct.unpack_from('<4sII',d);w={}
for i in range(n):
    a,b,k=struct.unpack_from('<II8s',d,pos+i*16);w[k.rstrip(b'\0').decode()]=d[a:a+b]
pal=np.frombuffer(w['PLAYPAL'][:768],np.uint8).reshape(256,3)
t=w['TITLEPIC'];W,H=struct.unpack_from('<hh',t);px=np.zeros((H,W),np.uint8)
for x in range(W):
    p=struct.unpack_from('<I',t,8+4*x)[0]
    while t[p]!=255:
        y,c=t[p],t[p+1];px[y:y+c,x]=np.frombuffer(t[p+3:p+3+c],np.uint8);p+=c+4
B,T,K=1280,392,4
art=np.asarray(Image.fromarray(pal[px[57:155]]).resize((W*K,98*K),Image.NEAREST)).astype(float)
c=np.zeros((T,B,3));off=310;c[:,off:]=art[:,:B-off]
c[:,:off]=art[:,:1]
x=np.linspace(0,1,B)[None,:,None];y=np.linspace(0,1,T)[:,None,None]
night=np.array([9,8,14.])
a=np.clip((x-.30)/.34,0,1);a=a*a*(3-2*a)
c=night*(1-a)+c*a
c=c*(1-.55*np.clip((y-.72)/.28,0,1)**1.5)*(1-.35*np.clip((.14-y)/.14,0,1))
rng=np.random.default_rng(64);im=Image.fromarray(np.clip(c,0,255).astype('uint8'))
glow=Image.new('RGB',(B,T));g=ImageDraw.Draw(glow);g.ellipse((-60,60,780,360),fill=(70,22,4));glow=glow.filter(ImageFilter.GaussianBlur(90))
im=Image.fromarray(np.clip(np.asarray(im).astype(int)+np.asarray(glow),0,255).astype('uint8'))
q=ImageDraw.Draw(im)
for _ in range(90):   # embers, as on the title screen
    ex,ey=int(rng.random()*B),int(rng.random()*T);e=rng.random();r=4 if e>.75 else 2
    q.rectangle((ex,ey,ex+r-1,ey+r-1),fill=(int(255*(.5+e/2)),int(150*(.4+e/2)),int(40*e)))
L=Image.open(root/'engine/ui/logo.png');l=np.asarray(L);S=4
mask=Image.fromarray((l>0).astype('uint8')*255).resize((159*S,40*S),Image.NEAREST);im.paste(Image.fromarray(pal[l]).resize((159*S,40*S),Image.NEAREST),(52,78),mask)
f=ImageFont.truetype(str(root/'engine/ui/BarlowCondensed_700Bold.ttf'),40);m=ImageFont.truetype(str(root/'engine/ui/DMMono_400Regular.ttf'),19)
q.rectangle((60,262,66,300),fill=(247,178,58));q.text((80,256),'A free homebrew shooter for the Nintendo 64',font=f,fill=(250,248,232))
q.text((80,312),'100 MAPS  /  1 TO 4 PLAYERS  /  BUILT WITH FREEDOOM',font=m,fill=(247,178,58))
im.save(out,optimize=True);print(im.size)
