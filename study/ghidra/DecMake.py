# @runtime Jython
# args: outfile addr... ; like Dec.py, but an address Ghidra holds no function at (a vtable
# entry its analysis missed) gets one made first, in memory only (the project is opened
# read-only by run.sh: nothing is saved). For reading only (rules.md: Ghidra output stays
# in generated/).
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor
from ghidra.app.cmd.function import CreateFunctionCmd
prog = currentProgram; a = getScriptArgs(); out = open(a[0], 'w')
di = DecompInterface(); di.openProgram(prog); mon = ConsoleTaskMonitor()
fm = prog.getFunctionManager()
for s in a[1:]:
    ad = toAddr(s)
    f = fm.getFunctionAt(ad)
    why = 'asked'
    if f is None:
        disassemble(ad)
        CreateFunctionCmd(ad).applyTo(prog, mon)
        f = fm.getFunctionAt(ad); why = 'made'
    if f is None:
        out.write('\n/* ===== %s: no function ===== */\n' % s); continue
    r = di.decompileFunction(f, 120, mon)
    out.write('\n/* ===== %s @ %s (%s) ===== */\n' % (f.getName(), f.getEntryPoint(), why))
    out.write(r.getDecompiledFunction().getC() if r.decompileCompleted() else 'FAIL\n')
out.close(); print('DEC_DONE')
