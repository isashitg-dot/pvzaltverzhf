import os
# find functions storing to [reg,#off] with given width; print function + size
import sys, pickle, bisect, re; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
B=Bin(PVZ2_SO)
I=pickle.load(open(os.path.join(WORKDIR,'index.pkl'),'rb')); F=I['funcs']; FS=[f[0] for f in F]
md=capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
off=sys.argv[1]; mn=sys.argv[2] if len(sys.argv)>2 else 'str'; rp=sys.argv[3] if len(sys.argv)>3 else 'w'
pat=re.compile(r'^%s\d+, \[x\d+, #%s\]$'%(rp,off))
t=B.text; base=t['sh_addr']; code=B.read(base,t['sh_size'])
hits={}
off_=0; mv=memoryview(code)
while off_<len(code):
    nxt=off_
    for a,sz,m,o in md.disasm_lite(bytes(mv[off_:off_+0x100000]),base+off_):
        nxt=a-base+4
        if m in (mn,) and pat.match(o):
            i=bisect.bisect_right(FS,a)-1; f=F[i]
            hits.setdefault(f,[]).append(a)
    off_=nxt+4 if nxt<off_+0x100000 else nxt
for f,l in sorted(hits.items(), key=lambda x:x[0][1]):
    print(hex(f[0]), f[1], [hex(x) for x in l][:4])
