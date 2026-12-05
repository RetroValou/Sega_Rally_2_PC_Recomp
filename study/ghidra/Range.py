# @runtime Jython
# args: outfile start end -> decompile every function whose entry is in [start,end)
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor
prog = currentProgram; a = getScriptArgs(); out = open(a[0], 'w')
di = DecompInterface(); di.openProgram(prog); mon = ConsoleTaskMonitor()
lo = toAddr(a[1]); hi = toAddr(a[2])
for f in prog.getFunctionManager().getFunctions(lo, True):
    if f.getEntryPoint().compareTo(hi) >= 0: break
    r = di.decompileFunction(f, 120, mon)
    out.write('\n/* ===== %s @ %s ===== */\n' % (f.getName(), f.getEntryPoint()))
    out.write(r.getDecompiledFunction().getC() if r.decompileCompleted() else 'FAIL\n')
out.close(); print('RANGE_DONE')
