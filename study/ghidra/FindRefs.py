# @runtime Jython
# Decompile functions referencing replay-related strings (and their callers)
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor
prog = currentProgram; out = open(getScriptArgs()[0], 'w')
di = DecompInterface(); di.openProgram(prog); mon = ConsoleTaskMonitor()
fm = prog.getFunctionManager(); rm = prog.getReferenceManager()
keys = ['.SR2', '.rep', 'REPLAY', 'SR2_SAVE', 'Filename']
done = set()
def dec(f, why):
    if f is None or f.getEntryPoint() in done: return
    done.add(f.getEntryPoint())
    r = di.decompileFunction(f, 120, mon)
    out.write('\n/* ===== %s @ %s  (%s) ===== */\n' % (f.getName(), f.getEntryPoint(), why))
    out.write(r.getDecompiledFunction().getC() if r.decompileCompleted() else 'FAIL\n')
for d in prog.getListing().getDefinedData(True):
    v = d.getValue()
    if not isinstance(v, unicode) and not isinstance(v, str): continue
    if not any(k in v for k in keys): continue
    for ref in rm.getReferencesTo(d.getAddress()):
        f = fm.getFunctionContaining(ref.getFromAddress())
        if f is None: continue
        out.write('\n// string "%s" @ %s used in %s\n' % (v, d.getAddress(), f.getName()))
        dec(f, 'uses "%s"' % v)
        for c in f.getCallingFunctions(mon): dec(c, 'caller of ' + f.getName())
out.close(); print('REFS_DONE')
