#!/usr/bin/env python3
"""Extract content patterns from Suricata .rules file, decode hex, deduplicate."""
import re, sys

rules_file = sys.argv[1] if len(sys.argv) > 1 else "emerging-all.rules"

patterns = set()
hex_re = re.compile(r'\|([0-9a-fA-F ]+)\|')

with open(rules_file, 'r', errors='replace') as f:
    for line in f:
        # Find all content:"..." fields
        for m in re.finditer(r'content:"([^"]+)"', line):
            raw = m.group(1)
            # Decode Suricata hex escapes: |XX XX XX|
            decoded = b''
            pos = 0
            while pos < len(raw):
                hm = hex_re.search(raw, pos)
                if hm:
                    # Text before hex block
                    decoded += raw[pos:hm.start()].encode('latin-1')
                    # Hex bytes
                    hex_str = hm.group(1).replace(' ', '')
                    decoded += bytes.fromhex(hex_str)
                    pos = hm.end()
                else:
                    decoded += raw[pos:].encode('latin-1')
                    break
            # Skip patterns that are too short or purely binary (non-printable)
            if len(decoded) >= 3:
                # Keep it as raw bytes, write as escaped string
                patterns.add(decoded)

# Write patterns: one per line, hex-encoded for safe transport
with open("snort_patterns.txt", "w") as out:
    for p in sorted(patterns, key=lambda x: (len(x), x)):
        # Write as hex-encoded line
        out.write(p.hex() + "\n")

print(f"Extracted {len(patterns)} unique patterns")

# Stats
lens = [len(p) for p in patterns]
print(f"  Length range: {min(lens)} - {max(lens)} bytes")
print(f"  Median: {sorted(lens)[len(lens)//2]} bytes")
print(f"  Printable-only: {sum(1 for p in patterns if all(32 <= b < 127 for b in p))}")
print(f"  Contains binary: {sum(1 for p in patterns if any(b < 32 or b >= 127 for b in p))}")
