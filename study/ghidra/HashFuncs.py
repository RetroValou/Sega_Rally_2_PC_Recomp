# Ghidra headless post-script: per-function mnemonic hash + sample decompilation of the most x87-heavy function
# @runtime Jython
import hashlib, re
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor
prog = currentProgram; args = getScriptArgs()
listing = prog.getListing()
fh = open(args[0], 'w')
best = (0, None)
for f in prog.getFunctionManager().getFunctions(True):
    if f.isThunk() or f.isExternal(): continue
    ms = []; x = 0
    for ins in listing.getInstructions(f.getBody(), True):
        m = ins.getMnemonicString(); ms.append(m)
        if m.startswith('F'): x += 1
    h = hashlib.md5(' '.join(ms)).hexdigest()
    fh.write('%s %d %s %s\n' % (h, len(ms), f.getName(), f.getEntryPoint()))
    if x > best[0] and len(ms) < 400: best = (x, f)
fh.close()
if len(args) > 1 and best[1]:
    di = DecompInterface(); di.openProgram(prog)
    r = di.decompileFunction(best[1], 120, ConsoleTaskMonitor())
    o = open(args[1], 'w'); o.write(r.getDecompiledFunction().getC()); o.close()
print('DUMP_DONE')
