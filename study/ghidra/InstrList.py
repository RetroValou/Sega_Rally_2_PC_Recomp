# Ghidra headless post-script: every instruction Ghidra decoded in the
# executable blocks, as "address length mnemonic" lines (addresses and
# mnemonics only, rules.md #9). For the decoder consensus of level 0
# (tests/lifter/static/level0.py).
#   study/ghidra/run.sh <binary> InstrList.py <out.txt>
# @runtime Jython
prog = currentProgram
out = getScriptArgs()[0]
n = 0
with open(out, "w") as fh:
    for blk in prog.getMemory().getBlocks():
        if not blk.isExecute():
            continue
        it = prog.getListing().getInstructions(blk.getStart(), True)
        while it.hasNext():
            ins = it.next()
            if not blk.contains(ins.getAddress()):
                break
            fh.write("%x %d %s\n" % (ins.getAddress().getOffset(), ins.getLength(), ins.getMnemonicString().lower()))
            n += 1
print("InstrList: %d instructions -> %s" % (n, out))
