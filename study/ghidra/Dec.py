# @runtime Jython
# args: outfile addr... ; addr prefixed with 'D' => decompile all functions referencing that data address
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor
prog = currentProgram; a = getScriptArgs(); out = open(a[0], 'w')
di = DecompInterface(); di.openProgram(prog); mon = ConsoleTaskMonitor()
fm = prog.getFunctionManager(); rm = prog.getReferenceManager(); done = set()
def dec(f, why):
    if f is None or f.getEntryPoint() in done: return
    done.add(f.getEntryPoint())
    r = di.decompileFunction(f, 120, mon)
    out.write('\n/* ===== %s @ %s (%s) ===== */\n' % (f.getName(), f.getEntryPoint(), why))
    out.write(r.getDecompiledFunction().getC() if r.decompileCompleted() else 'FAIL\n')
for s in a[1:]:
    if s.startswith('D'):
        ad = toAddr(s[1:])
        for i in range(0, 4):
            for ref in rm.getReferencesTo(ad.add(i)):
                dec(fm.getFunctionContaining(ref.getFromAddress()), 'refs ' + s[1:])
    else:
        # an address inside a function: the function that holds it
        dec(fm.getFunctionAt(toAddr(s)) or fm.getFunctionContaining(toAddr(s)), 'asked')
out.close(); print('DEC_DONE')
