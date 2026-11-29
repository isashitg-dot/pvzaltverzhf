# @runtime Jython
from ghidra.app.decompiler import DecompInterface
from ghidra.app.cmd.disassemble import DisassembleCommand
from ghidra.app.cmd.function import CreateFunctionCmd
from ghidra.util.task import ConsoleTaskMonitor
import os
args=getScriptArgs(); out=open(args[0],'w')
af=currentProgram.getAddressFactory(); base=currentProgram.getImageBase()
di=DecompInterface(); di.openProgram(currentProgram)
for a in args[1:]:
    addr=base.add(int(a,16))
    f=getFunctionAt(addr)
    if f is None:
        DisassembleCommand(addr,None,True).applyTo(currentProgram,monitor)
        CreateFunctionCmd(addr).applyTo(currentProgram,monitor)
        f=getFunctionAt(addr)
    if f is None:
        out.write("// FAIL %s\n"%a); continue
    r=di.decompileFunction(f,90,monitor)
    out.write("// ===== %s =====\n"%a)
    out.write(r.getDecompiledFunction().getC() if r.decompileCompleted() else "// decompile failed\n")
out.close()
