import os
# Index: (1) function starts from .eh_frame, (2) adrp+add/ldr refs, (3) bl call graph
import sys, pickle, bisect; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
from elftools.dwarf.callframe import FDE
b=Bin(PVZ2_SO)
dw=b.elf.get_dwarf_info()
funcs=[]
for e in dw.EH_CFI_entries():
    if isinstance(e,FDE): funcs.append((e.header['initial_location'], e.header['address_range']))
funcs.sort(); print('funcs',len(funcs))
t=b.text; base=t['sh_addr']; code=b.read(base,t['sh_size'])
import capstone
md=capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
refs={}; calls={}
pg={}
n=0
def gen():
    off=0; mv=memoryview(code); bad=0
    while off<len(code):
        nxt=off
        for x in md.disasm_lite(bytes(mv[off:off+0x100000]),base+off):
            nxt=x[0]-base+4; yield x
        if nxt==off or nxt<off+0x100000 and nxt<len(code): nxt+=4 if nxt!=off else 4
        off=nxt
for a,sz,m,o in gen():
    if m=='adrp':
        r,v=o.split(', #'); pg[r]=(int(v,16),a)
    elif m=='add' or m=='ldr' or m=='ldrb' or m=='ldrsw' or m=='str':
        parts=o.split(', ')
        if m=='add':
            if len(parts)==3 and parts[1] in pg and parts[2].startswith('#'):
                p,pa=pg[parts[1]]
                if a-pa<64: refs.setdefault(p+int(parts[2][1:],16),[]).append(a)
        else:
            if len(parts)>=2 and parts[1].startswith('['):
                rr=parts[1].strip('[]!')
                if rr in pg:
                    p,pa=pg[rr]
                    try: off=int(parts[2].strip(']!#'),16) if len(parts)>2 else 0
                    except ValueError: continue
                    if a-pa<64: refs.setdefault(p+off,[]).append(a)
    elif m in ('bl','b') and o.startswith('#'):
        calls.setdefault(int(o[1:],16),[]).append(a)
    n+=1
    if (n & 0xfffff)==0: print(n,hex(a),flush=True)
pickle.dump(dict(funcs=funcs,refs=refs,calls=calls),open(os.path.join(WORKDIR,'index.pkl'),'wb'))
print('done')
