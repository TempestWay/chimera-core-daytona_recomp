# SPDX-License-Identifier: GPL-3.0-or-later
"""Inspect two local Chimera 414da0c9 snapshots after replay (Python 3.14)."""
import argparse
from compression import zstd
import hashlib
from pathlib import Path
import struct
import zipfile


def payload(path):
    data = path.read_bytes()
    if data[:8] != b'CESTATE2' or data[16:39] != b'Chimera commit 414da0c9':
        raise ValueError('Expected a Chimera 12/12 state')
    tag = 16 + struct.unpack_from('<I', data, 12)[0]
    start = tag + 5 + struct.unpack_from('<I', data, tag+1)[0]
    if data[start:start+4] != bytes.fromhex('28b52ffd'):
        raise ValueError('Unknown compression header')
    return zstd.decompress(data[start:])


def symbols(elf):
    # Read only the three object addresses from the local ELF64 symbol table.
    if elf[:6] != b'\x7fELF\x02\x01':
        raise ValueError('Expected a little-endian 64-bit core')
    offset = struct.unpack_from('<Q', elf, 40)[0]
    size, count = struct.unpack_from('<HH', elf, 58)
    sections = [struct.unpack_from('<IIQQQQIIQQ', elf, offset+i*size)
                for i in range(count)]
    expected = {b's_context_mark': 8, b'vg': 72, b'map_table': 4096}
    result = {}
    for section in sections:
        if section[1] != 2:
            continue
        names = sections[section[6]][4]
        for pos in range(section[4], section[4]+section[5], 24):
            index, info, _, _, address, length = struct.unpack_from('<IBBHQQ', elf, pos)
            if info & 15 != 1:
                continue
            start = names + index
            name = elf[start:elf.index(b'\0', start)]
            if name in expected:
                if length != expected[name] or name in result:
                    raise ValueError('Unexpected Vulkan object layout')
                result[name] = address
    if result.keys() != expected.keys():
        raise ValueError('Missing Vulkan symbols')
    return result


def inspect(a, b, elf):
    digest = hashlib.sha256(elf).digest()
    for data in (a, b):
        if data[64:96] != digest or data[96:116] != b'ActivatedMemoryBlock':
            raise ValueError('Wrong core or memory format')
    if a == b:
        return 'Identical decompressed payloads'
    base, length = struct.unpack_from('<QQ', a, 148)
    pages = length // 4096
    start = 164 + 2*pages
    if len(a) != len(b) or start > len(a) or a[:start] != b[:start]:
        raise ValueError('Different headers or page maps. Replay both states before comparison.')
    mask = a[164+pages:start]
    # Only regular writable dirty pages have payload in this core.
    # Stack, guard and excluded regions may also have a dirty bit.
    kinds = a[164:164+pages]
    if set(mask) - {0, 1} or any(v and k not in (0, 3, 19, 32) for k, v in zip(kinds, mask)):
        raise ValueError('Unexpected page flags')
    mask = bytes(int(k == 3 and v) for k, v in zip(kinds, mask))
    if start + sum(mask)*4096 > len(a):
        raise ValueError('Unexpected page map')

    def position(address):
        page, byte = divmod(address-base, 4096)
        if not 0 <= page < pages or not mask[page]:
            raise ValueError('Missing Vulkan page')
        return start + 4096*sum(mask[:page]) + byte

    names = symbols(elf)
    mark = position(names[b's_context_mark'])
    slots = [mark+4, position(names[b'map_table']+4)]
    slots += [position(names[b'vg']+12+8*i) for i in range(8)]
    for data in (a, b):
        ordinal = data[mark+4:mark+8]
        if data[mark:mark+4] != b'MARK' or ordinal == bytes(4):
            raise ValueError('Unknown context mark')
        if any(data[i:i+4] != ordinal for i in slots):
            raise ValueError('Inconsistent Vulkan handle generation')
    # Compare every other byte, including all lower halves of the handles.
    left, right = memoryview(a), memoryview(b)
    begin = 0
    for end in sorted(slots) + [len(a)]:
        if left[begin:end] != right[begin:end]:
            raise ValueError('Difference outside Vulkan context ordinals')
        begin = end + 4
    old, new = (int.from_bytes(d[mark+4:mark+8], 'little') for d in (a, b))
    return f'Different payloads. Only Vulkan context ordinals differ ({old} vs {new}).'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('core', 'first', 'second'):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    with zipfile.ZipFile(args.core) as package:
        binary = package.read('core.wbx')
    print(inspect(payload(args.first), payload(args.second), binary))
