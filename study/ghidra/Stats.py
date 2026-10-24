# Ghidra headless post-script: decompile every function, collect difficulty metrics
# @runtime Jython
import re, json
from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor

prog = currentProgram
out = getScriptArgs()[0]
fm = prog.getFunctionManager()
listing = prog.getListing()
di = DecompInterface(); di.openProgram(prog)
mon = ConsoleTaskMonitor()

pat = {
 'warning': re.compile(r'WARNING'),
 'badjump': re.compile(r'UNRECOVERED_JUMPTABLE|halt_baddata|BADSPACEBASE'),
 'unaff': re.compile(r'\bunaff_|\bin_[A-Z]{2,3}\b|\bextraout_'),
 'concat': re.compile(r'CONCAT\d+|SUB\d+\(|ZEXT\d+|SEXT\d+'),
 'icall': re.compile(r'\(\*\*?\(code \*\*?\)'),
 'float': re.compile(r'\bfloat\b|\bdouble\b|float10'),
}
tot = {'funcs':0,'thunks':0,'decomp_fail':0,'lines':0,'instr':0,'bytes':0,'x87':0,'sse_mmx':0,'lib_named':0,'lib_instr':0}
cnt = dict((k,0) for k in pat)
sizes = []
examples = {}
X87 = re.compile(r'^F[A-Z]+')
for f in fm.getFunctions(True):
    if f.isThunk() or f.isExternal():
        tot['thunks'] += 1; continue
    tot['funcs'] += 1
    n = 0; b = 0
    for ins in listing.getInstructions(f.getBody(), True):
        n += 1; b += ins.getLength()
        m = ins.getMnemonicString()
        if X87.match(m) and m not in ('FWAIT',): tot['x87'] += 1
        if m.startswith('MOVQ') or m.startswith('PADD') or 'PS' in m[-2:] and m.startswith(('MOVAP','MOVUP','ADDP','MULP')): tot['sse_mmx'] += 1
    tot['instr'] += n; tot['bytes'] += b; sizes.append(n)
    if not f.getName().startswith('FUN_'):
        tot['lib_named'] += 1; tot['lib_instr'] += n
    r = di.decompileFunction(f, 60, mon)
    if not r.decompileCompleted():
        tot['decomp_fail'] += 1; continue
    c = r.getDecompiledFunction().getC()
    tot['lines'] += c.count('\n')
    for k,p in pat.items():
        if p.search(c):
            cnt[k] += 1
            examples.setdefault(k, [])
            if len(examples[k]) < 3: examples[k].append(f.getName()+'@'+str(f.getEntryPoint()))
sizes.sort()
def pct(q): return sizes[int(len(sizes)*q)] if sizes else 0
res = {'program':prog.getName(),'totals':tot,'flagged_funcs':cnt,'examples':examples,
       'size_instr':{'p50':pct(.5),'p90':pct(.9),'p99':pct(.99),'max':sizes[-1] if sizes else 0,
                     'over200':len([s for s in sizes if s>200]),'over1000':len([s for s in sizes if s>1000])},
       'imports':len(list(prog.getSymbolTable().getExternalSymbols())),
       'strings_rtti':len([s for s in prog.getSymbolTable().getAllSymbols(True) if 'RTTI' in s.getName() or 'vftable' in s.getName()])}
fh = open(out,'w'); fh.write(json.dumps(res, indent=1)); fh.close()
print('STATS_DONE '+prog.getName())
