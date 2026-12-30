"""After B5 was judged: where the extra onsets are. Explains, changes nothing.   where.py DUMP_DIR"""
import sys
import json, numpy as np
from pathlib import Path
from onset2 import *
F=Path(sys.argv[1])
print('Where the extra onsets of the dense breaks are (the seam: where a slice\'s own sound ends in its slot; the fade is the 3 ms before it)')
for key in ('0.80-gap','0.90-gap','1.10-gap','1.10-repeat','1.25-gap','1.25-repeat'):
    r=float(key[:4]); c=dict(seam=0,unprocessed=0,turn=0,hidden=0,other=0); lev=[]
    for j in sorted(F.glob('D??.json')):
        d=json.loads(j.read_text()); rate=d['rate']; x=np.fromfile(j.with_suffix('.f64')); y=np.fromfile(F/f'{j.stem}-{key}.f64')
        hits=[0]+[h for h in d['hits'] if h>0]; at=[round(h*r)/rate for h in hits]; len_=[(b-a)/rate for a,b in zip(hits,hits[1:]+[len(x)])]
        p=[q/rate for q in d['places'][key]]; got=detect(y,rate); used={b for _,b in match(p,got)}
        u=detect(x,rate); nx=novelty(x,rate); up={b for _,b in match([h/rate for h in d['hits']],u)}; un=[u[i] for i in range(len(u)) if i not in up]
        moved=[]
        for t in un:
            k=max(i for i,h in enumerate(hits) if h/rate<=t); moved.append(at[k]+t-hits[k]/rate)
        for i,t in enumerate(got):
            if i in used: continue
            k=max(i for i,a in enumerate(at) if a<=t+1e-9); after=(t-at[k]-len_[k])*1000; T=min(50,len_[k]*250)
            if any(abs(t-m)<=.02 for m in moved): c['unprocessed']+=1
            elif abs(after)<=15: c['seam']+=1
            elif 'repeat' in key and after>0: c['turn']+=1
            elif nx[max(0,int((hits[k]/rate+t-at[k])*1000)-3):int((hits[k]/rate+t-at[k])*1000)+4].max()>THRESHOLD: c['hidden']+=1
            else: c['other']+=1
            if abs(after)<=15:
                e=int((at[k]+len_[k])*rate); s=int(at[k]*rate); a=y[max(s,e-int(.015*rate)):max(1,e-int(.003*rate))]; b=y[s:s+int(.03*rate)]
                if len(a) and len(b): lev.append(20*np.log10((np.sqrt(np.mean(a*a))+1e-9)/(np.sqrt(np.mean(b*b))+1e-9)))
    print(f"  x{key:12s} at the seam {c['seam']}, also in the unprocessed break {c['unprocessed']}, in a repeated tail {c['turn']}, in the source too, where the next hit less than 30 ms later hid it {c['hidden']}, elsewhere {c['other']}"+(f"; level of the sound just before the seam against its own attack: median {np.median(lev):.1f} dB" if lev else ''))
