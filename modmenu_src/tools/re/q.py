import os
import sys, pickle, bisect; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
I=pickle.load(open(os.path.join(WORKDIR,'index.pkl'),'rb')); F=I['funcs']; FS=[f[0] for f in F]
B=Bin(PVZ2_SO)
def fn(a):
    i=bisect.bisect_right(FS,a)-1
    return F[i][0] if i>=0 and F[i][0]<=a<F[i][0]+F[i][1] else None
def fsize(f): i=bisect.bisect_left(FS,f); return F[i][1] if i<len(F) and F[i][0]==f else None
def strfind(s, exact=True):
    d=B.data; out=[]; pat=s.encode()+b'\0'
    i=d.find(b'\0'+pat if exact else pat)
    while i!=-1:
        o=i+1 if exact else i
        # file off->va (rodata in first LOAD: va==off)
        out.append(o); i=d.find(b'\0'+pat if exact else pat,i+1)
    return out
def refs(a): return I['refs'].get(a,[])
def callers(f): return I['calls'].get(f,[])
def strrefs(s):
    res=[]
    for a in strfind(s):
        for r in refs(a): res.append((hex(a),hex(r),hex(fn(r) or 0)))
    return res
if __name__=='__main__':
    for s in sys.argv[1:]:
        print(s, strrefs(s))
