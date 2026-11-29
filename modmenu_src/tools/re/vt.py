import os
import sys, json; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
b=Bin(PVZ2_SO)
R=json.load(open(os.path.join(WORKDIR,'rtti.json'))); rel={int(k):v for k,v in R['rel'].items()}; ti=R['ti']
tx=b.text; lo,hi=tx['sh_addr'],tx['sh_addr']+tx['sh_size']
def vt(name):
    a=[x for t,x in ti[name]['vtables'] if t=='primary'][0]; out=[]
    while True:
        v=rel.get(a)
        if v is None or not (lo<=v<hi) and v!=0: break
        out.append(v); a+=8
    return out
if __name__=='__main__':
    names=sys.argv[1:]; vs=[vt(n) for n in names]
    print('slot', *names)
    for i in range(max(map(len,vs))):
        row=[hex(v[i]) if i<len(v) else '-' for v in vs]
        print(hex(i*8), *row)
