"""Write a resource-only PE file holding the STRINGTABLE of a .RC file.

POSIX builds have no resource compiler, so the language tests build their fixture DLLs with
this instead. The layout is the one a resource compiler and linker produce for strings:
RT_STRING blocks of sixteen counted UTF-16 strings, one language each.
"""
import struct
import sys

from rc_strings import ENTRY, unescape


def read_table(source):
    table = {}
    inside = False
    with open(source, encoding='latin-1') as handle:
        for line in handle:
            stripped = line.strip()
            if stripped.startswith('STRINGTABLE'):
                inside = True
                continue
            if not inside or stripped == 'BEGIN':
                continue
            if stripped == 'END':
                inside = False
                continue
            match = ENTRY.match(line)
            if match:
                table[int(match.group(1))] = unescape(match.group(2))
    return table


def blocks(table):
    grouped = {}
    for ident, units in table.items():
        grouped.setdefault((ident >> 4) + 1, {})[ident & 15] = units
    result = {}
    for block, strings in grouped.items():
        data = b''
        for index in range(16):
            units = strings.get(index, [])
            data += struct.pack('<H', len(units)) + struct.pack('<%dH' % len(units), *units)
        result[block] = data
    return dict(sorted(result.items()))


def resource_section(table, rva):
    block_data = blocks(table)
    count = len(block_data)
    root = struct.pack('<IIHHHH', 0, 0, 0, 0, 0, 1)
    type_dir_offset = 16 + 8
    root += struct.pack('<II', 6, 0x80000000 | type_dir_offset)
    type_dir = struct.pack('<IIHHHH', 0, 0, 0, 0, 0, count)
    name_dirs_offset = type_dir_offset + 16 + 8 * count
    name_dir_size = 16 + 8
    entries_offset = name_dirs_offset + name_dir_size * count
    data_offset = entries_offset + 16 * count
    name_dirs = b''
    data_entries = b''
    payload = b''
    for position, (block, data) in enumerate(block_data.items()):
        type_dir += struct.pack('<II', block, 0x80000000 | (name_dirs_offset + name_dir_size * position))
        name_dirs += struct.pack('<IIHHHH', 0, 0, 0, 0, 0, 1)
        name_dirs += struct.pack('<II', 0x409, entries_offset + 16 * position)
        here = data_offset + len(payload)
        data_entries += struct.pack('<IIII', rva + here, len(data), 0, 0)
        payload += data + b'\0' * ((-len(data)) % 4)
    return root + type_dir + name_dirs + data_entries + payload


def write_pe(section, output):
    file_align, section_align = 0x200, 0x1000
    rva = 0x1000
    raw_size = (len(section) + file_align - 1) // file_align * file_align
    virtual_size = (len(section) + section_align - 1) // section_align * section_align
    dos = b'MZ' + b'\0' * 58 + struct.pack('<I', 0x40)
    coff = struct.pack('<4sHHIIIHH', b'PE\0\0', 0x14c, 1, 0, 0, 0, 224, 0x2102)
    optional = struct.pack('<HBBIIIIIIIIIHHHHHHIIIIHHIIIIII', 0x10b, 6, 0, 0, raw_size, 0, 0, 0, rva,
                           0x10000000, section_align, file_align, 4, 0, 0, 0, 4, 0, 0,
                           rva + virtual_size, 0x200, 0, 2, 0, 0x100000, 0x1000, 0x100000, 0x1000, 0, 16)
    directories = [(0, 0)] * 16
    directories[2] = (rva, len(section))
    optional += b''.join(struct.pack('<II', *entry) for entry in directories)
    header = struct.pack('<8sIIIIIIHHI', b'.rsrc', len(section), rva, raw_size, 0x200, 0, 0, 0, 0, 0x40000040)
    image = dos + coff + optional + header
    image += b'\0' * (0x200 - len(image))
    image += section + b'\0' * (raw_size - len(section))
    with open(output, 'wb') as handle:
        handle.write(image)


def main(source, output):
    table = read_table(source)
    if not table:
        sys.exit('no STRINGTABLE entries in ' + source)
    write_pe(resource_section(table, 0x1000), output)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
