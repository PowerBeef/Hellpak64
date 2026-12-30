#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""recordings.py OLD.s16 NEW.s16: align two recordings of the same music (48 kHz
stereo from ares) and compare them. Needs numpy and scipy."""
import sys,numpy as np
from scipy.signal import stft
a,b=[np.fromfile(f,'<i2').reshape(-1,2).astype(np.float32) for f in sys.argv[1:3]]
def start(x):return int(np.nonzero(np.abs(x).max(1)>40)[0][0])
sa,sb=start(a),start(b);print('starts',sa/48000,sb/48000)
n=min(len(a)-sa,len(b)-sb)-48000
# exact offset on 20 s in the middle
m=np.array([]);lag=[]
for t in range(5,int(n/48000)-6,6):
    x=a[sa+t*48000:sa+t*48000+96000].mean(1);y=b[sb+t*48000-2400:sb+t*48000+96000+2400].mean(1)
    N=1<<18;c=np.fft.irfft(np.fft.rfft(y,N)*np.conj(np.fft.rfft(x,N)),N)[:4800];lag.append(int(c.argmax())-2400)
print('lags (48 kHz samples)',lag)
l=int(np.median(lag))
x=a[sa+48000:sa+n];y=b[sb+48000+l:sb+n+l];k=min(len(x),len(y));x,y=x[:k],y[:k]
d=x-y;print('sample difference %.1f dB below the sound'%(10*np.log10((x**2).mean()/(d**2).mean())))
for c in (0,1):print('side',c,'loudness difference %.3f dB'%(10*np.log10((y[:,c]**2).mean()/(x[:,c]**2).mean())))
f,t,X=stft(x.mean(1),48000,nperseg=2048);_,_,Y=stft(y.mean(1),48000,nperseg=2048)
edges=[0,100,200,400,800,1600,3200,6400,11025]
P,Q=np.abs(X)**2,np.abs(Y)**2
for lo,hi in zip(edges,edges[1:]):
    s=(f>=lo)&(f<hi);p,q=P[s].sum(0),Q[s].sum(0);on=p>p.max()*1e-4
    e=10*np.log10(q[on]/p[on]);print(f'{lo:5}-{hi:5} Hz: all {10*np.log10(q.sum()/p.sum()):+.3f} dB, each 43 ms: median {np.median(e):+.3f}, 95% within {np.percentile(np.abs(e),95):.2f}, worst {np.abs(e).max():.2f}')
