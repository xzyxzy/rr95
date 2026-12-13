"""Write the STRINGTABLE entries of a .RC file as a C table for POSIX builds.

Windows builds link the same .RC through the resource compiler; POSIX builds have no
resource section, so LoadString finds these entries in rr95_exe_strings instead.
"""
import re
import struct
import sys

ENTRY = re.compile(r'^\s*(\d+)\s*,?\s*L?"((?:[^"\\]|\\.)*)"\s*$')


def unescape(text):
    units = []
    i = 0
    while i < len(text):
        c = text[i]
        if c != '\\':
            encoded = c.encode('utf-16-le')
            units.extend(struct.unpack('<%dH' % (len(encoded) // 2), encoded))
            i += 1
            continue
        nxt = text[i + 1]
        if nxt == 'x':
            digits = re.match(r'[0-9a-fA-F]{1,4}', text[i + 2:]).group(0)
            units.append(int(digits, 16))
            i += 2 + len(digits)
        elif nxt == 'n':
            units.append(10)
            i += 2
        elif nxt == 't':
            units.append(9)
            i += 2
        elif nxt == 'r':
            units.append(13)
            i += 2
        elif nxt == '0':
            units.append(0)
            i += 2
        else:
            units.append(ord(nxt))
            i += 2
    return units


def main(source, output):
    entries = []
    inside = False
    with open(source, encoding='latin-1') as handle:
        for line in handle:
            stripped = line.strip()
            if stripped.startswith('STRINGTABLE'):
                inside = True
                continue
            if not inside:
                continue
            if stripped == 'END':
                inside = False
                continue
            match = ENTRY.match(line)
            if match:
                entries.append((int(match.group(1)), unescape(match.group(2))))
    if not entries:
        sys.exit('no STRINGTABLE entries in ' + source)
    lines = ['#include "resources.h"', '']
    for index, (_, units) in enumerate(entries):
        values = ', '.join('0x%04x' % unit for unit in units + [0])
        lines.append('static const uint16_t text_%d[] = {%s};' % (index, values))
    lines.append('')
    lines.append('const RR95ExeString rr95_exe_strings[] = {')
    for index, (ident, units) in enumerate(entries):
        lines.append('    {%d, %d, text_%d},' % (ident, len(units), index))
    lines.append('};')
    lines.append('const size_t rr95_exe_string_count = %d;' % len(entries))
    with open(output, 'w', newline='\n') as handle:
        handle.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
