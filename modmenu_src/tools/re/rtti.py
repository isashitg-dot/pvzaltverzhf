import os
# Build typeinfo-name -> typeinfo -> vtable map using relocations (PIE: R_AARCH64_RELATIVE addends)
import sys, json, struct; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
b=Bin(sys.argv[1])
rel={}  # address -> addend (RELATIVE) or symbol name
sec=b.elf.get_section_by_name('.rela.dyn'); sym=b.elf.get_section(sec['sh_link'])
for r in sec.iter_relocations():
    t=r['r_info_type']
    if t==1027: rel[r['r_offset']]=r['r_addend']
    elif t in (257,1025): rel[r['r_offset']]=('S',sym.get_symbol(r['r_info_sym']).name)
# rodata strings that look like type names
ro=b.elf.get_section_by_name('.rodata'); rb=ro.data(); rbase=ro['sh_addr']
import re
names={}
for m in re.finditer(rb'(?<=\0)(N?[0-9]+[A-Za-z_][A-Za-z0-9_]*(?:E)?)\0',rb):
    names[rbase+m.start(1)]=m.group(1).decode()
# typeinfo: [vptr(sym __class_type_info...)] [name ptr] ...; find reloc entries whose addend is a name
byaddend={}
for a,v in rel.items():
    if isinstance(v,int): byaddend.setdefault(v,[]).append(a)
ti={}
for na,n in names.items():
    for a in byaddend.get(na,[]):
        vp=rel.get(a-8)
        if isinstance(vp,tuple) and 'class_type_info' in vp[1]:
            ti[n]=dict(typeinfo=a-8,kind=vp[1],parent=None)
            if 'si_class' in vp[1]:
                p=rel.get(a+8); ti[n]['parent_ti']=p
tiaddr={v['typeinfo']:k for k,v in ti.items()}
for k,v in ti.items():
    if v.get('parent_ti') in tiaddr: v['parent']=tiaddr[v['parent_ti']]
    v.pop('parent_ti',None)
# vtables: reloc at X whose addend == typeinfo, and X-8 holds offset-to-top 0 (no reloc), X+8 is function ptr
for k,v in ti.items():
    vts=[]
    for a in byaddend.get(v['typeinfo'],[]):
        if a-8 in rel: continue
        if b.q(a-8)!=0: 
            vts.append(('secondary',a+8)); continue
        vts.append(('primary',a+8))
    v['vtables']=[(t,x) for t,x in vts]
json.dump(dict(ti=ti,rel={str(k):v for k,v in rel.items() if isinstance(v,int)}),open(os.path.join(WORKDIR,'rtti.json'),'w'))
print(len(ti))
for n in sys.argv[2:]:
    for k in ti:
        if k.endswith(n): print(k, {x:(hex(y) if isinstance(y,int) else y) for x,y in ti[k].items()}, [(t,hex(x)) for t,x in ti[k]['vtables']])
