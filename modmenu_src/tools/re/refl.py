import os
# Decode reflection property registrations: AddProperty(this, cls, std::string name(SSO on stack), offset, type)
import sys, struct, bisect, pickle; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
B=Bin(PVZ2_SO)
I=pickle.load(open(os.path.join(WORKDIR,'index.pkl'),'rb')); F=I['funcs']; FS=[f[0] for f in F]
md=capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
def X(r):
    if r.startswith('v') and '.' in r: return 'q'+r[1:r.index('.')]
    return 'x'+r[1:] if r[0]=='w' else r
def imm(s): return int(s.lstrip('#'),0)
def decode(fstart, absm=None, second=False):
    i=bisect.bisect_left(FS,fstart); n=F[i][1]
    if not second:
        a0={}; decode(fstart,a0,True); absm=a0
    regs={}; mem={}; out=[]
    for a,sz,m,o in md.disasm_lite(B.read(fstart,n),fstart):
        ops=[p.strip() for p in o.split(',')] if o else []
        try:
            if m in('mov','movz') and ops[1].startswith('#'): regs[X(ops[0])]=imm(ops[1]) & (0xffffffff if ops[0][0]=='w' else (1<<64)-1)
            elif m=='mov': regs[X(ops[0])]=regs.get(X(ops[1])) if ops[1] not in('xzr','wzr') else 0
            elif m=='movk':
                sh=int(ops[2].split('#')[1]) if len(ops)>2 else 0; v=regs.get(X(ops[0]))
                regs[X(ops[0])]=((v if isinstance(v,int) else 0)&~(0xffff<<sh))|(imm(ops[1])<<sh)
            elif m=='adrp': regs[X(ops[0])]=imm(ops[1])
            elif m in('add','sub') and len(ops)==3 and ops[2].startswith('#'):
                s=ops[1]; v=imm(ops[2])*(1 if m=='add' else -1)
                if s=='x29': regs[X(ops[0])]=('fp',v)
                elif s=='sp': regs[X(ops[0])]=('sp',v)
                elif isinstance(regs.get(X(s)),int): regs[X(ops[0])]=regs[X(s)]+v
                elif isinstance(regs.get(X(s)),tuple): t=regs[X(s)]; regs[X(ops[0])]=(t[0],t[1]+v)
                else: regs[X(ops[0])]=None
            elif m in('ldr','ldur') and '[' in o:
                base=ops[1].strip('[]!'); off=imm(ops[2].strip(']!')) if len(ops)>2 and '#' in ops[2] else 0
                bv=regs.get(base)
                if isinstance(bv,int) and B.off(bv+off) is not None and bv>0x1000000:
                    nb={'x':8,'w':4,'q':16,'d':8,'s':4}[ops[0][0]]
                    regs[X(ops[0])]=int.from_bytes(B.read(bv+off,nb),'little')
                else: regs[X(ops[0])]=None
            elif m=='mov' and ops[0].endswith('.d[0]'): regs[X(ops[0])]=regs.get(X(ops[1]))
            elif m=='dup': regs[X(ops[0])]=0
            elif m in('str','stur') and ops[0][0]=='q' and '[' in o and isinstance(regs.get(ops[1].strip('[]!')),int):
                base=ops[1].strip('[]!'); off=imm(ops[2].strip(']!')) if len(ops)>2 else 0
                v=regs.get(ops[0]); absm[regs[base]+off]=(v & ((1<<64)-1)) if isinstance(v,int) else None
            elif m in('str','stur','strb','sturb','strh','sturh','stp') and '[' in o:
                if m=='stp': srcs=ops[:2]; base=ops[2].strip('[]!'); off=imm(ops[3].strip(']!')) if len(ops)>3 else 0
                else: srcs=ops[:1]; base=ops[1].strip('[]!'); off=imm(ops[2].strip(']!')) if len(ops)>2 and '#' in ops[2] else 0
                key={'x29':'fp','sp':'sp'}.get(base)
                if key is None: continue
                for k,s in enumerate(srcs):
                    sizeb={'b':1,'h':2}.get(m[-1],None) or {'x':8,'w':4,'q':16,'d':8,'s':4}[s[0]]
                    v=regs.get(X(s)) if s not in('xzr','wzr') else 0
                    o2=off+k*sizeb
                    for j in range(sizeb):
                        mem[(key,o2+j)]=((v>>(8*j))&0xff) if isinstance(v,int) else None
            elif m in('blr','bl'):
                x2=regs.get('x2')
                if m=='blr' and isinstance(x2,tuple):
                    k,o2=x2; ln=mem.get((k,o2))
                    if isinstance(ln,int) and ln%2==0:
                        bs=bytes((mem.get((k,o2+1+j)) or 0x3f) for j in range(ln//2))
                        out.append((bs.decode('latin1'),regs.get('x3'),hex(a)))
                if m=='blr' and isinstance(regs.get('x3'),int) and regs['x3']>0x2000000: out[-1]=(out[-1][0],('M',regs['x3'],absm.get(regs['x3']+8)),out[-1][2])
                for r in ['x0','x1','x2','x3','x4','x5','x6','x7','x8']: regs[r]=None
            elif ops: regs[X(ops[0])]=None
        except Exception as e:
            pass
    return out
if __name__=='__main__':
    for f in sys.argv[1:]:
        for name,off,a in decode(int(f,16)): print(f, a, name, hex(off) if isinstance(off,int) else (off if not isinstance(off,tuple) else 'METHOD desc=%x fn=%s'%(off[1], hex(off[2]) if off[2] else None)))
