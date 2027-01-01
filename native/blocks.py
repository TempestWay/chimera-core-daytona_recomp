"""Specialize local, frequently executed PPC blocks for the miniBox build.

The generated header and compiled core contain constants from the local
executable. Keep both in the private build directory.
"""
import struct
import sys
from pathlib import Path

BASE = 0x82000000
FIRST, LIMIT = 0x120000, 0x4FE82C


def blocks(image, counts, limit):
    sites = sorted(range(FIRST // 4, LIMIT // 4),
                   key=counts.__getitem__, reverse=True)[:limit]
    words = {4*i: struct.unpack_from(">I", image, 4*i)[0]
             for i in sites if counts[i]}
    targets = set()
    for pc, word in words.items():
        op = word >> 26
        if op in (16, 18) and not word & 2:
            sign = 1 << (15 if op == 16 else 25)
            delta = (word & (2*sign - 4) ^ sign) - sign
            targets.add(pc + delta)

    group = []
    for pc, word in sorted(words.items()):
        # Preserve the outer poll shortcut and the spin hint's clock update.
        if pc == 0x130D90 or word == 0x7C210B78:
            continue
        if group and (pc != group[-1][0]+4 or pc in targets):
            if len(group) > 1:
                yield group
            group = []
        group.append((pc, word))
        # Branches and potential GPU doorbell writes terminate the block.
        if word >> 26 in (16, 18, 19, 36) or len(group) == 24:
            if len(group) > 1:
                yield group
            group = []
    if len(group) > 1:
        yield group


def generate(groups, output):
    mask = bytearray(0x500000 // 32)
    emit = lambda line: print(line, file=output)
    emit('__attribute__((target("sse4.1"),noinline)) static int hot(unsigned *left){')
    emit('    switch(cpu.pc){')
    for group in groups:
        start = group[0][0]
        mask[start // 32] |= 1 << (start // 4 % 8)
        emit(f'    case {BASE+start:#x}u: if(*left<{len(group)-1})return 0;')
        for index, (pc, word) in enumerate(group):
            # Recheck each word immediately before execution, even after
            # stores within this block. A partial hit resumes at cpu.pc.
            emit(f'        if(read_be(image+{pc:#x},4)!={word:#x}u)return {int(index>0)};')
            if index:
                emit('        cpu.ticks++;cpu.slice++;--*left;')
            emit(f'        cpu.opcode={word:#x}u;execute_ppc({BASE+pc:#x}u,{word:#x}u,left);')
            if index+1 < len(group):
                emit('        if(cpu.fault)return 1;')
        emit('        return 1;')
    emit('    default:return 0;')
    emit('    }')
    emit('}')
    emit('static const uint8_t activeblocks[0x28000]={')
    for i, value in enumerate(mask):
        if value:
            emit(f'    [{i}]={value},')
    emit('};')


if __name__ == '__main__':
    boot, profile, limit, dest = sys.argv[1:]
    image = Path(boot).read_bytes()
    data = Path(profile).read_bytes()
    if len(image) != 0x1464000 or len(data) != 0x600000 or sys.byteorder != 'little':
        raise SystemExit('Expected local boot.img and a little-endian Freq dump')
    counts = memoryview(data).cast('I')
    groups = list(blocks(image, counts, int(limit)))
    if not groups:
        raise SystemExit('No usable blocks in profile')
    hits = sum(counts[pc//4] for group in groups for pc, _ in group)
    print(f'{len(groups)} blocks cover {hits/sum(counts):.2%} of profiled instructions')
    with Path(dest).open('w', encoding='ascii') as output:
        generate(groups, output)
