# @runtime Jython
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor
prog = currentProgram
di = DecompInterface(); di.openProgram(prog)
for f in prog.getFunctionManager().getFunctions(True):
    if f.isThunk() or f.isExternal(): continue
    r = di.decompileFunction(f, 60, ConsoleTaskMonitor())
    if not r.decompileCompleted():
        n = len(list(prog.getListing().getInstructions(f.getBody(), True)))
        print('FAIL %s %s size=%d body=%s msg=%s' % (prog.getName(), f.getName(), n, f.getBody(), r.getErrorMessage().strip().replace('\n',' | ')))
        for ins in list(prog.getListing().getInstructions(f.getBody(), True))[:12]:
            print('   %s %s' % (ins.getAddress(), ins))
