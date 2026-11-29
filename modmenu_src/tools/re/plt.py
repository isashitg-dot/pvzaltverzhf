import os
import sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
b=Bin(sys.argv[1]); p=b.elf.get_section_by_name('.plt')
md=capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
ins=list(md.disasm_lite(b.read(p['sh_addr'],p['sh_size']),p['sh_addr']))
from elftools.elf.relocation import RelocationSection
rp=b.elf.get_section_by_name('.rela.plt'); sym=b.elf.get_section(rp['sh_link'])
got2name={r['r_offset']:sym.get_symbol(r['r_info_sym']).name for r in rp.iter_relocations()}
for i in range(len(ins)-1):
    if ins[i][2]=='adrp' and ins[i+1][2]=='ldr':
        pg=int(ins[i][3].split('#')[1],16); off=int(ins[i+1][3].split('#')[1].rstrip(']'),16)
        print(hex(ins[i][0]), got2name.get(pg+off,'?'))
