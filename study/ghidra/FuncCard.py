# Ghidra headless post-script: the static part of a function card
# (docs/testing/before-you-start.md) for one or more addresses. JSON with
# addresses, names, counts and mnemonics only (rules.md #9).
#   study/ghidra/run.sh <binary> FuncCard.py <out.json> <addr> [<addr>...]
# @runtime Jython
import json

prog = currentProgram
args = list(getScriptArgs())
out, addrs = args[0], [int(a, 16) for a in args[1:]]
fm = prog.getFunctionManager()
rm = prog.getReferenceManager()
listing = prog.getListing()
space = prog.getAddressFactory().getDefaultAddressSpace()
SPECIAL = set(["FSIN", "FCOS", "FSINCOS", "FPTAN", "FPATAN", "FYL2X", "FYL2XP1", "F2XM1", "FSCALE",
               "FLDCW", "FISTP", "FIST", "FPREM", "FPREM1", "FRNDINT",
               "RCPSS", "RCPPS", "RSQRTSS", "RSQRTPS"])


def fn_entry(a):
    g = fm.getFunctionContaining(a)
    return g.getEntryPoint().getOffset() if g else None


def card(v):
    a = space.getAddress(v)
    f = fm.getFunctionContaining(a)
    if f is None:
        return {"addr": v, "function": None}
    callers, ptrs = set(), set()
    for r in rm.getReferencesTo(f.getEntryPoint()):
        if r.getReferenceType().isCall():
            callers.add(fn_entry(r.getFromAddress()) or r.getFromAddress().getOffset())
        elif r.getReferenceType().isData():
            ptrs.add(r.getFromAddress().getOffset())
    callees, special, n_fp, n_icall, n_ijmp, fs = set(), {}, 0, 0, 0, 0
    for ins in listing.getInstructions(f.getBody(), True):
        m = ins.getMnemonicString()
        if m.startswith("F") and m != "FWAIT":
            n_fp += 1
        if m in SPECIAL or (m in ("FLD", "FSTP") and "tword" in ins.toString().lower()):
            key = m if m in SPECIAL else m + " tbyte"
            special[key] = special.get(key, 0) + 1
        if m == "CALL":
            flows = ins.getFlows()
            if flows:
                for t in flows:
                    callees.add(t.getOffset())
            else:
                n_icall += 1
        if m == "JMP" and not ins.getFlows():
            n_ijmp += 1
        if "FS:" in ins.toString().upper():
            fs += 1
    name = f.getName()
    body = f.getBody()
    return {"addr": v, "function": f.getEntryPoint().getOffset(), "name": name,
            "library_name": not name.startswith("FUN_"), "thunk": f.isThunk(),
            "start": body.getMinAddress().getOffset(), "end": body.getMaxAddress().getOffset(),
            "size": body.getNumAddresses(), "callers": sorted(callers), "pointer_refs": sorted(ptrs),
            "callees": sorted(callees), "indirect_calls": n_icall, "indirect_jumps": n_ijmp,
            "fp_instructions": n_fp, "special": special, "fs_uses": fs}


with open(out, "w") as fh:
    json.dump({"program": prog.getName(), "cards": [card(v) for v in addrs]}, fh, indent=1, sort_keys=True)
print("FuncCard: %d -> %s" % (len(addrs), out))
