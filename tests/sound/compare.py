#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Difference between two recordings: compare.py A.s16 B.s16"""
import sys
import numpy as np
def compare(a,b):
    a=np.fromfile(a,'<i2').reshape(-1,2).astype(np.float32);b=np.fromfile(b,'<i2').reshape(-1,2).astype(np.float32)
    assert a.shape==b.shape
    d=a-b
    noise=10*np.log10((a**2).mean()/max((d**2).mean(),1e-9))
    # Loudness of every 1024 samples, where there is something to hear.
    n=len(a)//1024
    p=(a[:n*1024].reshape(n,1024,2)**2).mean((1,2));q=(b[:n*1024].reshape(n,1024,2)**2).mean((1,2))
    on=np.maximum(p,q)>32768**2*1e-5
    level=np.abs(10*np.log10((p[on]+1)/(q[on]+1)))
    return dict(noise_db=round(float(noise),1),level_db=round(float(level.max()),3) if on.any() else 0,largest=int(np.abs(d).max()),peak=int(np.abs(a).max()))
if __name__=='__main__':print(compare(*sys.argv[1:3]))
