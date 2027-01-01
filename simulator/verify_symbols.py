"""Independently decode the 13 public fixtures with Pillow and zxing-cpp."""
from io import BytesIO
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image
import zxingcpp


EXPECTED = {
    "AZTEC": "AZTEC123", "CODABAR": "A1234B", "CODE_128": "TEST123",
    "CODE_39": "ABC123", "CODE_93": "ABC", "DATA_MATRIX": "DATA123",
    "EAN_13": "5901234123457", "EAN_8": "96385074", "ITF": "12345678",
    "PDF_417": "PDF1234", "QR_CODE": "SYNTHETIC",
    "UPC_A": "0036000291452", "UPC_E": "0050968000093",
}


def verify(executable):
    with tempfile.TemporaryDirectory() as folder:
        script = Path(__file__).resolve().with_name("symbols18.txt")
        subprocess.run([Path(executable).resolve(), "--replay", script], cwd=folder, check=True)
        for code, expected in EXPECTED.items():
            with Image.open(BytesIO(Path(folder, f"test-{code}.pgm").read_bytes())) as img:
                result = zxingcpp.read_barcode(img)
                if not result or result.text != expected:
                    raise ValueError(f"Unexpected decode for {code}")
        print(f"{len(EXPECTED)} synthetic symbols decoded")


if __name__ == "__main__":
    verify(sys.argv[1])
