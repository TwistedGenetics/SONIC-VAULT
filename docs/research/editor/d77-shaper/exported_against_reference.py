"""The WAV that Export Audio wrote in the app against the independent reference on the source file (no product code). outside.py SOURCE.wav SHAPED.wav attack sustain speed gain_dB"""
import sys, numpy as np
sys.path.insert(0,'/home/claude/sv-wt/d77-shaper/tests/dsp/transient'); import reference as R
def wav(p):
    b=open(p,'rb').read(); at=12; f=None
    while at+8<=len(b):
        n=int.from_bytes(b[at+4:at+8],'little'); t=b[at:at+4]; d=b[at+8:at+8+n]
        if t==b'fmt ': f=(int.from_bytes(d[0:2],'little'),int.from_bytes(d[2:4],'little'),int.from_bytes(d[4:8],'little'),int.from_bytes(d[14:16],'little'))
        if t==b'data':
            k,c,fs,bits=f
            if bits==32: x=np.frombuffer(d,'<f4').astype(float)
            elif bits==16: x=np.frombuffer(d,'<i2')/32768.
            else: r=np.frombuffer(d,np.uint8).reshape(-1,3).astype(np.int64); v=r[:,0]|r[:,1]<<8|r[:,2]<<16; x=np.where(v>=1<<23,v-(1<<24),v)/2.**23
            return fs,x.reshape(-1,c).T
        at+=8+n+(n&1)
fs,x=wav(sys.argv[1]); fy,y=wav(sys.argv[2]); a,s,p,g=map(float,sys.argv[3:]); ref=R.apply(x,fs,a,s,p)[0]*10**(g/20)
print("frames",x.shape,y.shape,"rate",fs,fy,"largest difference from the reference %.3e, as 32-bit floats equal: %s of %d"%(np.abs(y-ref).max(),int((ref.astype(np.float32)==y.astype(np.float32)).sum()),y.size),"largest change by the shaper %.3f"%np.abs(ref-x*10**(g/20)).max())
