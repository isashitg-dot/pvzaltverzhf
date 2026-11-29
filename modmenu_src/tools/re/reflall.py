import os
import sys, pickle; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import refl
from refl import *
res={}
k=0
for f,n in F:
    if n<200: continue
    code=B.read(f,n)
    if code.count(b'\xa0\x02\x3f\xd6')==0 and b'\x3f\xd6' not in code: continue
    try: o=decode(f)
    except Exception as e: continue
    if len(o)>=2: res[f]=o
    k+=1
pickle.dump(res,open(os.path.join(WORKDIR,'reflall.pkl'),'wb'))
print(len(res))
