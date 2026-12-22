import sys,collections,json,os; sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),"..","..","..","prototypes","ai-dsp"))
import numpy as np, short_loops as L; from svproto import tempo_short as M, signals as S
def judge(r,bpm):
    if r.gate=='ok': return 'right' if abs(r.bpm-bpm)<=.01*bpm else 'octave' if min(abs(r.bpm-2*bpm)/2,abs(r.bpm-bpm/2)*2)<=.01*bpm else 'WRONG'
    if r.gate=='undetermined' and r.candidates: return 'both' if any(abs(c-bpm)<=.01*bpm for c,_ in r.candidates) else 'WRONGpair'
    return 'refused'
C=collections.defaultdict(collections.Counter); bad=[]
for sid,kind,g,bars,bpm,sr,x in L.stimuli('dev12'):
    if len(x)/sr>=2: continue
    r=M.estimate_tempo(x,sr)
    k=judge(r,bpm) if bpm else ('refused' if r.gate!='ok' and not r.candidates else 'pair-given' if r.candidates and r.gate!='ok' else 'ANSWERED')
    C['dev12 '+kind][k]+=1
    if kind=='loop' and k!='right': bad.append((sid,k,{a:(round(float(b),2) if np.isscalar(b) else b) for a,b in M.evidence(x,sr).items()}))
rng=np.random.default_rng(930001); sr=44100
P=list(L.DEV_PATTERNS)
for i in range(500):       # random hits, lengths from the bar range
    d=rng.uniform(1.2,1.99); k=int(rng.integers(6,14)); x=np.zeros(int(d*sr)+sr)
    for t in np.sort(rng.uniform(0,d-.05,k)):
        w=[S.kick,S.snare,S.hat][int(rng.integers(3))](sr,seed=int(rng.integers(1<<30))); a=int(t*sr); x[a:a+len(w)]+=rng.uniform(.3,1)*w[:len(x)-a]
    if i%2: w=S.kick(sr); x[:len(w)]+=w
    r=M.estimate_tempo(x[:int(d*sr)],sr); C['random hits'][r.gate+('+pair' if r.candidates else '')]+=1
for i in range(400):       # excerpts at any place and length
    p=P[int(rng.integers(len(P)))]; bpm=rng.uniform(80,185); y=L.loop(L.DEV_PATTERNS,p,bpm,4,L.DEV_KITS[i%3],sr,930100+i)
    d=rng.uniform(1.21,1.99); a=int(rng.uniform(0,2)*sr) if i%2 else int(rng.integers(0,16))*int(15/bpm*sr)   # half of them start on the grid
    x=y[a:a+int(d*sr)]; 
    if len(x)<int(d*sr): continue
    C['excerpt '+('anywhere' if i%2 else 'starting on the grid')][judge(M.estimate_tempo(x,sr),bpm)]+=1
for hum in (0,6,10,15):
  for pre in (0,.008,.02):
    for i in range(30):
        p=P[i%len(P)]; bpm=rng.uniform(121,190); kit=dict(L.DEV_KITS[i%3],hum=float(hum)); x=L.loop(L.DEV_PATTERNS,p,bpm,1,kit,sr,931000+i)
        n=int(pre*sr); x=np.concatenate([np.zeros(n),x])[:len(x)] 
        C[f'1 bar, timing sd {hum} ms, starts {pre*1000:g} ms early'][judge(M.estimate_tempo(x,sr),bpm)]+=1
for k,v in C.items(): print(f'{k:52s}',dict(v))
for b in bad: print(b[0],b[1],{k:b[2][k] for k in ('hits','aligned','rival','offset','beats_hit','repeat','beats') if k in b[2]})
