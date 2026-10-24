# Ghidra headless post-script: for each FP site, the function that holds it and
# the tree of its callers, up to functions with no direct caller (called
# through a pointer: their data references, usually vtable slots, are listed).
# Writes JSON with addresses and counts only (rules.md #9).
#   study/ghidra/run.sh <binary> FpCallers.py <out.json> <depth> <addr> [<addr>...]
# @runtime Jython
import json

prog = currentProgram
args = list(getScriptArgs())
out, depth, sites = args[0], int(args[1]), [int(a, 16) for a in args[2:]]
fm = prog.getFunctionManager()
rm = prog.getReferenceManager()
listing = prog.getListing()
space = prog.getAddressFactory().getDefaultAddressSpace()


def addr(v):
    return space.getAddress(v)


def callers_of(f):
    """direct callers (call references to the entry) and pointer references"""
    calls, ptrs = set(), set()
    for r in rm.getReferencesTo(f.getEntryPoint()):
        src = r.getFromAddress()
        if r.getReferenceType().isCall():
            g = fm.getFunctionContaining(src)
            calls.add(g.getEntryPoint().getOffset() if g else src.getOffset())
        elif r.getReferenceType().isData():
            ptrs.add(src.getOffset())
    return sorted(calls), sorted(ptrs)


def fp_count(f):
    n = 0
    for ins in listing.getInstructions(f.getBody(), True):
        m = ins.getMnemonicString()
        if m.startswith("F") and m not in ("FWAIT",):
            n += 1
    return n


def describe(entry):
    f = fm.getFunctionAt(addr(entry))
    if f is None:
        return {"entry": entry, "known": False}
    calls, ptrs = callers_of(f)
    return {"entry": entry, "known": True, "size": f.getBody().getNumAddresses(),
            "fp_instructions": fp_count(f), "callers": calls, "pointer_refs": ptrs}


result = {"program": prog.getName(), "functions": len(list(fm.getFunctions(True))), "sites": []}
for s in sites:
    f = fm.getFunctionContaining(addr(s))
    item = {"site": s, "function": f.getEntryPoint().getOffset() if f else None}
    if f is not None:
        tree, frontier, seen = {}, [f.getEntryPoint().getOffset()], set()
        for level in range(depth):
            nxt = []
            for e in frontier:
                if e in seen:
                    continue
                seen.add(e)
                d = describe(e)
                tree[e] = d
                nxt += d.get("callers", [])
            frontier = nxt
        item["tree"] = tree
        item["all_callers_depth"] = len(seen)
    result["sites"].append(item)

with open(out, "w") as fh:
    json.dump(result, fh, indent=1, sort_keys=True)
print("FpCallers: %d sites -> %s" % (len(sites), out))
