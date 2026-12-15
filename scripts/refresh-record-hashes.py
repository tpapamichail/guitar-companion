#!/usr/bin/env python3
"""Updates wheel RECORD hashes of Mach-O files after code signing.

Signing rewrites each binary's signature, so its sha256 no longer matches the
RECORD written at install time; mlx-audio-io refuses to load its extension
when they differ. Only entries for Mach-O files are rewritten, so any other
change to the installed packages still shows up as a mismatch.

    python3 -I scripts/refresh-record-hashes.py <site-packages>
"""
import base64, csv, hashlib, io, pathlib, sys

MACHO = {b"\xcf\xfa\xed\xfe", b"\xce\xfa\xed\xfe", b"\xca\xfe\xba\xbe", b"\xbe\xba\xfe\xca"}

def main(site: pathlib.Path) -> int:
    updated = 0
    for record in site.glob("*.dist-info/RECORD"):
        rows = list(csv.reader(record.read_text().splitlines()))
        changed = False
        for row in rows:
            if len(row) < 3 or not row[1].startswith("sha256="):
                continue
            path = (site / row[0]).resolve()
            if not path.is_file():
                continue
            data = path.read_bytes()
            if data[:4] not in MACHO:
                continue
            digest = "sha256=" + base64.urlsafe_b64encode(hashlib.sha256(data).digest()).decode().rstrip("=")
            if row[1] != digest:
                row[1], row[2] = digest, str(len(data))
                changed = True
                updated += 1
        if changed:
            out = io.StringIO()
            csv.writer(out, lineterminator="\n").writerows(rows)
            record.write_text(out.getvalue())
    print(f"Refreshed {updated} RECORD entries for signed binaries")
    return 0

if __name__ == "__main__":
    sys.exit(main(pathlib.Path(sys.argv[1])))
