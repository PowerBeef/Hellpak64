"""Draws the title logo of Hellpak 64: hot letters with flames, in the colors of the game.
Writes logo.png, which tools/build-ui.py puts into the cartridge, and a large big.png
to look at."""
import sys,zipfile,struct
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw,ImageFont,ImageFilter
W,H,S=159,40,8
root=str(Path(__file__).resolve().parents[2])+'/'
z=zipfile.ZipFile(root+'upload/freedoom-0.13.0.zip');d=z.read('freedoom-0.13.0/freedoom1.wad')
_,n,pos=struct.unpack_from('<4sII',d);pal=None
for i in range(n):
    a,b,k=struct.unpack_from('<II8s',d,pos+i*16)
    if k.rstrip(b'\0')==b'PLAYPAL':pal=np.frombuffer(d[a:a+768],np.uint8).reshape(256,3).astype(float)
def mask(text,size,x,y,stretch=1.0,skew=0):
    f=ImageFont.truetype(root+'engine/ui/BarlowCondensed_700Bold.ttf',size*S)
    im=Image.new('L',(W*S,H*S));t=Image.new('L',(int(f.getlength(text))+40,size*S*2));ImageDraw.Draw(t).text((10,0),text,font=f,fill=255,stroke_width=int(.45*S),stroke_fill=255)
    t=t.resize((int(t.width*stretch),t.height),Image.LANCZOS);b=t.getbbox();t=t.crop(b);im.paste(t,(int(x*S),int(y*S)));return np.asarray(im)/255.,t.width/S,t.height/S
def grow(m,r):return np.asarray(Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.MaxFilter(int(r*S)//2*2+1)))/255.
rng=np.random.default_rng(64)
def noise(w,h,cells,seed):
    r=np.random.default_rng(seed).random((cells[1]+2,cells[0]+2));y=np.linspace(0,cells[1],h);x=np.linspace(0,cells[0],w)
    xi,yi=x.astype(int),y.astype(int);fx,fy=x-xi,y-yi;fx=fx*fx*(3-2*fx);fy=(fy*fy*(3-2*fy))[:,None]
    a=r[yi][:,xi]*(1-fx)+r[yi][:,xi+1]*fx;b=r[yi+1][:,xi]*(1-fx)+r[yi+1][:,xi+1]*fx;return a*(1-fy)+b*fy
size=float(sys.argv[1]) if len(sys.argv)>1 else 33
word,ww,wh=mask('HELLPAK',int(size),1.5,13,1.1);num,nw,nh=mask('64',int(size),1.5+ww+5,13,1.1)
print('word',ww,wh,'number',nw,nh,'end',2+ww+7+nw)
m=np.maximum(word,num);yy,xx=np.mgrid[0:H*S,0:W*S]/S
top=13;t=np.clip((yy-top)/wh,0,1)
def ramp(t,stops):
    p=[s[0] for s in stops];return np.stack([np.interp(t,p,[s[1][c] for s in stops]) for c in range(3)],-1)
crack=noise(W*S,H*S,(40,14),3)*.6+noise(W*S,H*S,(90,30),4)*.4
fire=ramp(np.clip(t+(crack-.5)*.35,0,1),[(0,(255,246,170)),(.22,(255,206,64)),(.5,(247,120,20)),(.78,(190,30,8)),(1,(92,6,4))])
steel=ramp(np.clip(t+(crack-.5)*.15,0,1),[(0,(255,255,255)),(.3,(214,214,220)),(.5,(120,120,130)),(.55,(196,196,204)),(1,(70,70,80))])
# Flames rise from the tops of the letters
img=np.zeros((H*S,W*S,3));alpha=np.zeros((H*S,W*S))
column=np.array([np.argmax(word[:,x]>.5) if (word[:,x]>.5).any() else -1 for x in range(W*S)])
fl=noise(W*S,H*S,(34,7),11)*.65+noise(W*S,H*S,(80,16),12)*.35
tips=noise(W*S,1,(26,1),21)[0]*.7+noise(W*S,1,(60,1),22)[0]*.3
for x in range(W*S):
    if column[x]<0 or column[x]>(top+3)*S:continue
    base=column[x]+2*S;hgt=(3+15*max(0,tips[x]-.3)/.7)*S
    y=np.arange(max(0,int(base-hgt)),base);u=(base-y)/hgt
    v=fl[y,x]+.55-u;on=v>.42
    c=ramp(np.clip(1-u+(fl[y,x]-.5)*.5,0,1),[(0,(110,8,4)),(.35,(200,40,8)),(.65,(250,130,24)),(1,(255,226,110))])
    img[y[on],x]=c[on];alpha[y[on],x]=1
alpha=np.asarray(Image.fromarray((alpha*255).astype('uint8')).filter(ImageFilter.GaussianBlur(S*.22)))/255.
out=grow(m,1.1);shade=np.roll(np.roll(out,int(1.2*S),0),int(.8*S),1)
dark=np.array([8,6,8.])
def over(img,al,c,a):return img*(1-a[...,None])+c*a[...,None],al+(1-al)*a
img,alpha=over(img,alpha,dark,np.maximum(out,shade))
img,alpha=over(img,alpha,fire,word);img,alpha=over(img,alpha,steel,num)
# light along the upper edges
edge=np.clip(m-np.roll(m,int(.9*S),0),0,1);img,alpha=over(img,alpha,np.array([255,250,214.]),edge*.55*m)
A=alpha.reshape(H,S,W,S).mean((1,3));C=(img*alpha[...,None]).reshape(H,S,W,S,3).mean((1,3))/np.maximum(A,1e-6)[...,None]
back=np.array([9,10,15.]);C=C*A[...,None]+back*(1-A[...,None])
D=((C[:,:,None]-pal[None,None])**2*np.array([.3,.59,.11])).sum(-1);D[:,:,0]=1e9;idx=D.argmin(-1).astype(np.uint8);idx[A<.3]=0
im=Image.fromarray(idx,'P');im.putpalette(pal.astype('uint8').tobytes());im.save('logo.png',optimize=True)
p=np.where(idx[...,None]>0,pal[idx],back).astype('uint8');Image.fromarray(p).resize((W*6,H*6),Image.NEAREST).save('big.png')
