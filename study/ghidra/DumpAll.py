# @runtime Jython
# Decompile every function to one C file (header line per function with entry address)
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor
prog = currentProgram; out = open(getScriptArgs()[0], 'w')
di = DecompInterface(); di.openProgram(prog); mon = ConsoleTaskMonitor()
for f in prog.getFunctionManager().getFunctions(True):
    if f.isThunk() or f.isExternal(): continue
    r = di.decompileFunction(f, 90, mon)
    out.write('\n/* ===== %s @ %s ===== */\n' % (f.getName(), f.getEntryPoint()))
    out.write(r.getDecompiledFunction().getC() if r.decompileCompleted() else 'FAIL\n')
out.close(); print('DUMPALL_DONE')
