import os
import sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
b=Bin(sys.argv[1]); t=b.text; base=t['sh_addr']; code=b.read(base,t['sh_size'])
md=capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
want=set(int(x,16) for x in sys.argv[2:])
ins=list(md.disasm_lite(code,base))
adrp={}
for i,(a,sz,m,o) in enumerate(ins):
    if m in('bl','b') and o.startswith('#'):
        if int(o[1:],16) in want: print(m,'xref',hex(a))
    if m=='adrp':
        r,v=o.split(', #'); adrp[r]=int(v,16)
    elif m=='add' and o.count(',')==2 and '#' in o:
        d,s,imm=[x.strip() for x in o.split(',')]
        if s in adrp:
            try: v=adrp[s]+int(imm.lstrip('#'),16)
            except: continue
            if v in want: print('adrp+add xref',hex(a))
    elif m=='ldr' and '#' in o and '[' in o:
        d,rest=o.split(', ',1); s=rest.strip('[]!').split(',')[0]
        if s in adrp:
            try:
                v=adrp[s]+int(rest.strip('[]!').split('#')[1],16)
                if v in want: print('ldr xref',hex(a))
            except: pass
