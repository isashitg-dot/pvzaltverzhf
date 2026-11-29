import os, sys, struct, capstone
PVZ2_SO=os.environ.get('PVZ2_SO','libPVZ2.so')
SNOWIE_SO=os.environ.get('SNOWIE_SO','libSnowie.so')
WORKDIR=os.environ.get('RE_WORKDIR','.')
from elftools.elf.elffile import ELFFile
class Bin:
    def __init__(s, path):
        s.f=open(path,'rb'); s.data=s.f.read(); s.elf=ELFFile(open(path,'rb'))
        s.segs=[(p['p_vaddr'],p['p_offset'],p['p_filesz'],p['p_memsz']) for p in s.elf.iter_segments() if p['p_type']=='PT_LOAD']
        s.md=capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM); s.md.detail=True
        s.text=s.elf.get_section_by_name('.text')
    def off(s,va):
        for v,o,fs,ms in s.segs:
            if v<=va<v+fs: return va-v+o
        return None
    def read(s,va,n): o=s.off(va); return s.data[o:o+n]
    def q(s,va): return struct.unpack('<Q',s.read(va,8))[0]
    def cstr(s,va):
        o=s.off(va); e=s.data.index(b'\0',o); return s.data[o:e].decode('latin1')
    def dis(s,va,n): return list(s.md.disasm(s.read(va,n*4),va))
