import os
import sys; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from elfu import *
b=Bin(sys.argv[1] if sys.argv[1]!='P' else PVZ2_SO); a=int(sys.argv[2],16); n=int(sys.argv[3])
for i in b.dis(a,n): print('%x: %s %s'%(i.address,i.mnemonic,i.op_str))
