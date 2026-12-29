"""Independent reference for the three Akai-style modes, written from the description (package D-66 section 2 and the header comment of
TimeStretch.h) in vectorised double precision. Compares itself with the original program."""
import numpy as np, subprocess, sys, itertools
def rd(x,p):
    n=len(x); a=np.floor(p).astype(np.int64); f=p-a
    g=lambda i: np.where((i>=0)&(i<n), x[np.clip(i,0,n-1)], 0.0)
    y=np.where(a+1<n, g(a)+(g(np.minimum(a+1,n-1))-g(a))*f, g(a)); return np.where(p<0,0.0,y)
def rnd(x): return int(np.floor(x+0.5))
def stretch(x,mode,T,cycle,fs):
    n,nc=x.shape; C=max(4,rnd(cycle*fs/44100)); N=max(1,int(np.round(n*T))); out=np.zeros((N,nc)); prev=None
    fade={0:max(1,rnd(C*2/3)),1:max(2,rnd(C*.3)),2:0}[mode]; R=max(1,C//20) if mode==1 else 0; m=x.mean(1)
    for o in range(0,N,C):
        st=o/T
        if prev is not None and R:
            j=np.arange(0,max(32,fade),2); a=rd(m,prev+j); best=-1e30; ideal=st
            for d in range(-R,R+1):
                p=ideal+d
                if p<0: continue
                b=rd(m,p+j); c=(a@b)/(np.sqrt((a@a)*(b@b))+1e-12)
                if c>best: best,st=c,p
        k=np.arange(min(C,N-o))
        for c in range(nc):
            v=rd(x[:,c],st+k)
            if prev is not None and fade:
                w=(k+1)/(fade+1); q=k<fade; v=np.where(q, v*w+rd(x[:,c],prev+k)*(1-w), v)
            out[o:o+len(k),c]=v
        prev=st+len(k)
    return out
if __name__=="__main__":
    rng=np.random.default_rng(67); worst={}
    for fs in (44100,48000,96000):
        n=int(.4*fs); t=np.arange(n)/fs
        noise=rng.normal(0,.2,(n,2))*np.exp(-((t*8)%1)*6)[:,None]
        for name,x in (("sine",np.stack([.5*np.sin(2*np.pi*440*t)]*1,1)),("hits",np.clip(noise,-1,1))):
            x=x.astype(np.float32); x.tofile("/tmp/i.f32")
            for mode,T,cyc in itertools.product((0,1,2),(.25,.5,.8,1,1.25,2,4),(400,1000)):
                subprocess.run(["./ref","/tmp/i.f32",str(x.shape[1]),str(mode),str(T),str(cyc),str(fs),"/tmp/o.f32"],check=True)
                y=np.fromfile("/tmp/o.f32",np.float32).reshape(-1,x.shape[1]); r=stretch(x.astype(float),mode,T,cyc,fs)
                k=(name,("CLASSIC","REVISED","HARD")[mode])
                if len(y)!=len(r): print("LENGTH",k,T,cyc,fs,len(y),len(r)); continue
                d=np.abs(y-r); w=worst.setdefault(k,[0,0,0,0]); w[0]=max(w[0],d.max()); w[1]+=int((d>1/32768).sum()); w[2]+=d.size; w[3]+=1
    for k,w in worst.items(): print(k,"runs",w[3],"largest difference %.2e"%w[0],"samples over 1/32768:",w[1],"of",w[2])
