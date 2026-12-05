# Ghidra headless post-script: every function of the program, with its body
# range. JSON with addresses and names only (rules.md #9).
#   study/ghidra/run.sh <binary> ListFunctions.py <out.json> [<seeds.txt>]
# With a seed file (analysis/<module>/seeds.txt: one address per line, #
# comments), each seed that is not yet a function start is disassembled and
# made a function first (in memory: run.sh opens the project read-only).
# @runtime Jython
import json

prog = currentProgram
args = getScriptArgs()
out = args[0]
made = 0
if len(args) > 1:
    fm = prog.getFunctionManager()
    for line in open(args[1]):
        word = line.split("#")[0].strip()
        if not word:
            continue
        addr = toAddr(int(word, 16))
        if fm.getFunctionAt(addr) is None:
            disassemble(addr)
            if createFunction(addr, None) is not None:
                made += 1
    print("ListFunctions: %d functions made from seeds" % made)
funcs = []
for f in prog.getFunctionManager().getFunctions(True):
    body = f.getBody()
    funcs.append({"entry": f.getEntryPoint().getOffset(), "start": body.getMinAddress().getOffset(),
                  "end": body.getMaxAddress().getOffset(), "name": f.getName(), "thunk": f.isThunk()})
with open(out, "w") as fh:
    json.dump({"program": prog.getName(), "functions": funcs, "seeded": made}, fh)
print("ListFunctions: %d -> %s" % (len(funcs), out))
