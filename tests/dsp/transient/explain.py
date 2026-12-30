"""Written AFTER the first measurement, to explain its 48 faults on the separate sounds and to look at tones below 26 Hz. It judges nothing.
    explain.py SV_EFFECT_TOOL"""
import os, sys; sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','effects'))
import numpy as np
from tool import Tool,shaper,load
F=load("fixtures","fixtures.py"); R=load("r","..","transient","reference.py"); t=Tool(sys.argv[1]); kinds={}
for name,(fs,x,d,h) in F.make().items():
    for p in (0,.5,1):
        for a,s in ((12,12),(12,-12),(-12,12),(-12,-12)):
            y=t.render(shaper(a,s,p),x,fs); tiny=(y!=0)&(abs(y)<2.**-126); k=kinds.setdefault(name,[0,0,0,0])
            k[0]+=not np.isfinite(y).all(); k[1]+=bool(tiny.any()); k[2]+=int((tiny&(abs(x)>=2.**-100)).sum()); k[3]+="opposed" in name and not np.array_equal(y[0],-y[1])
            if tiny.any() and p==.5 and a==s==12: print(name,"tiny results",int(tiny.sum()),"their inputs at most %.2e"%abs(x[tiny]).max(),"changed",int((y[tiny]!=x[tiny]).sum()))
print({k:v for k,v in kinds.items() if any(v)}); print("sums: not finite, runs with tiny results, tiny results from an input of 2^-100 or more, opposed:",np.sum(list(kinds.values()),0))
for f in (8,10,12,15,18,20,22,25):
    x=(.5*np.sin(2*np.pi*f*np.arange(3*44100)/44100)); print(f,"Hz:",*("p %g: %.2f dB"%(p,abs(R.gain(x,44100,12,12,p)[88200:-44]).max()) for p in (0,.5,1)))
