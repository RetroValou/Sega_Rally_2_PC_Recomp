# Ghidra headless post-script: every function of the program, with its body
# range. JSON with addresses and names only (rules.md #9).
#   study/ghidra/run.sh <binary> ListFunctions.py <out.json>
# @runtime Jython
import json

prog = currentProgram
out = getScriptArgs()[0]
funcs = []
for f in prog.getFunctionManager().getFunctions(True):
    body = f.getBody()
    funcs.append({"entry": f.getEntryPoint().getOffset(), "start": body.getMinAddress().getOffset(),
                  "end": body.getMaxAddress().getOffset(), "name": f.getName(), "thunk": f.isThunk()})
with open(out, "w") as fh:
    json.dump({"program": prog.getName(), "functions": funcs}, fh)
print("ListFunctions: %d -> %s" % (len(funcs), out))
