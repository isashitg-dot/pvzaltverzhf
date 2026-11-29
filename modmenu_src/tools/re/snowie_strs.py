import os
import sys, json, bisect; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
from elftools.dwarf.callframe import FDE
b=Bin(SNOWIE_SO)
F=sorted((e.header['initial_location'],e.header['address_range']) for e in b.elf.get_dwarf_info().EH_CFI_entries() if isinstance(e,FDE))
FS=[f[0] for f in F]
def frange(a):
    i=bisect.bisect_right(FS,a)-1; return F[i]
md=capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
H=json.load(open(os.path.join(WORKDIR,'snowie_hooks.json')))
ro=b.elf.get_section_by_name('.rodata'); rlo=ro['sh_addr']; rhi=rlo+ro['sh_size']
for h in H:
    if not h['hook']: continue
    s,n=frange(int(h['hook'],16)); pg={}; strs=[]; calls=[]
    for a,sz,m,o in md.disasm_lite(b.read(s,n),s):
        if m=='adrp': r,v=o.split(', #'); pg[r]=int(v,16)
        elif m=='add':
            p=o.split(', ')
            if len(p)==3 and p[1] in pg and p[2].startswith('#'):
                v=pg[p[1]]+int(p[2][1:],16)
                if rlo<=v<rhi:
                    try: strs.append(b.cstr(v)[:40])
                    except: pass
    print(h['target'], 'hook',h['hook'],'size',n, strs[:8])
