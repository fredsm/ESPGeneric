"""Adapted from Callisto 38e51cb scripts/prepare_catima_import.py.
Create a strictly bounded CSV with optional 48x32 monochrome previews.
"""
import csv
import io
import re
import sys
import zipfile
from pathlib import Path


def prepare(archive, dest):
    with zipfile.ZipFile(archive) as z:
        items = z.infolist()
        names = [i.filename for i in items]
        if (len(items) > 500 or len(names) != len(set(names)) or "catima.csv" not in names
                or sum(i.file_size for i in items) > 32 * 1024 * 1024
                or any(i.flag_bits & 1 or ".." in i.filename or i.filename.startswith(("/", "\\"))
                       for i in items) or z.getinfo("catima.csv").file_size > 524288):
            raise ValueError("Invalid or oversized archive")
        data = io.StringIO(z.read("catima.csv").decode("utf-8-sig"), newline="")
        reader = csv.reader(data, strict=True)
        header = next((h for h in reader if "store" in h and "cardid" in h), None)
        if not header or len(set(header)) != len(header):
            raise ValueError("Missing or ambiguous card columns")
        fields = "store cardid barcodeid barcodetype note expiry starstatus barcodeencoding front back".split()
        output = io.StringIO()
        writer = csv.DictWriter(output, fields, extrasaction="ignore")
        writer.writeheader()
        count = 0
        for row in reader:
            if not row:
                break
            if len(row) != len(header) or count >= 96:
                raise ValueError("Invalid row or too many cards")
            card = dict(zip(header, row))
            for side in ("front", "back"):
                card[side] = ""
                ident = card.get("_id", "")
                name = f"card_{ident}_{side}.png"
                if not re.fullmatch(r"[0-9]{1,10}", ident) or name not in names:
                    continue
                if z.getinfo(name).file_size > 2097152:
                    raise ValueError("Image too large")
                from PIL import Image, ImageOps
                with Image.open(io.BytesIO(z.read(name)), formats=["PNG"]) as im:
                    if im.width * im.height > 4000000:
                        raise ValueError("Image dimensions too large")
                    card[side] = ImageOps.pad(im.convert("L"), (48, 32), color=255).convert("1").tobytes().hex()
            writer.writerow(card)
            count += 1
        blob = output.getvalue().encode()
        if len(blob) > 32768:
            raise ValueError("Split the import into smaller batches")
        with Path(dest).open("xb") as f:
            f.write(blob)
        return count


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("Usage: python prepare_catima_import.py archive.zip catima.csv")
    print(prepare(*sys.argv[1:]), "cards prepared. Remove the plaintext staging file after import.")
