import os
import sys, json; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
b=Bin(sys.argv[1]); t=b.text; base=t['sh_addr']
md=capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM); md.detail=True
ins=list(md.disasm(b.read(base,t['sh_size']),base))
idx={i.address:k for k,i in enumerate(ins)}
res=[]
for k,i in enumerate(ins):
    if i.mnemonic=='bl' and i.op_str=='#0xc0a7c':
        regs={}
        for j in ins[max(0,k-30):k]:
            m=j.mnemonic; ops=[x.strip() for x in j.op_str.split(',')]
            r=ops[0].replace('w','x') if ops else ''
            try:
                if m=='mov' and ops[1].startswith('#'): regs[r]=int(ops[1][1:],16)
                elif m=='mov' : regs[r]=regs.get(ops[1].replace('w','x'))
                elif m=='movk': sh=int(ops[2].split('#')[1],0) if len(ops)>2 else 0; regs[r]=(regs.get(r) or 0)|(int(ops[1][1:],16)<<sh)
                elif m=='adrp': regs[r]=int(ops[1][1:],16)
                elif m=='add' and len(ops)==3 and ops[2].startswith('#') and regs.get(ops[1].replace('w','x')) is not None: regs[r]=regs[ops[1].replace('w','x')]+int(ops[2][1:],16)
                elif m in('add','sub','ldr','orr') : regs[r]=None if m!='orr' else regs.get(r)
            except Exception as e: regs[r]=None
        if m:=None: pass
        if True:
            # handle 'orr x0, xzr, #imm'
            pass
        res.append(dict(site=hex(i.address),target=hex(regs['x0']) if regs.get('x0') is not None else None,hook=hex(regs['x1']) if regs.get('x1') else None,orig=hex(regs['x2']) if regs.get('x2') else None))
for r in res: print(r)
json.dump(res,open(os.path.join(WORKDIR,'snowie_hooks.json'),'w'),indent=1)
