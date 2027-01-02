"""Bundle an offline Windows preview with dependency notices and launch shortcuts."""
import argparse
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from check import PROFILES, ROOT


def package(app, sdl, lvgl, output, crypto_license):
    with ZipFile(output, 'w', compression=ZIP_DEFLATED) as bundle:
        for name in ('esp_preview.exe', 'SDL2.dll'):
            bundle.write(app / name, name)
        libraries = list(app.glob("libcrypto-*-x64.dll"))
        if len(libraries) != 1:
            raise ValueError("Expected a single OpenSSL runtime")
        bundle.write(libraries[0], libraries[0].name)
        bundle.write(crypto_license, "OPENSSL-LICENSE.txt")
        encoders = ROOT.parent / "components/eg_wallet/callisto"
        for source in ("qrcodegen", "code128"):
            notice = (encoders / (source + ".c")).read_text(encoding="utf-8").split("#include")[0]
            bundle.writestr(source + "-LICENSE.txt", notice)
        stb = (ROOT.parent / "components/eg_geo/callisto/third_party/stb_image.h").read_text(encoding="utf-8")
        bundle.writestr("STB-LICENSE.txt", stb[stb.rindex("ALTERNATIVE A"):].split("ALTERNATIVE B")[0])
        for name in ('walkthrough.txt', 'mono.txt', 'managers.txt', 'inspector.txt', 'gps.txt', 'geo.txt', 'private.txt', 'private-workload.txt', 'private-files.txt', 'security.txt', 'verify_symbols.py', 'symbols18.txt', 'prepare_catima_import.py', 'endurance.txt', 'gps_bridge.py', 'gps-workload.txt', 'import_layout.py', 'README.md', 'CALLISTO-LICENSE.txt'):
            bundle.write(ROOT / name, name)
        bundle.write(ROOT / "panel.py", "panel.py")
        bundle.write(ROOT.parent / "components/eg_web_panel/studio.html", "studio.html")
        bundle.writestr("Open Panel.cmd", '@echo off\r\ncd /d "%~dp0"\r\nsetlocal\r\nset "PY=python"\r\nif defined IDF_PYTHON_ENV_PATH set "PY=%IDF_PYTHON_ENV_PATH%\\Scripts\\python.exe"\r\n"%PY%" -c "import cryptography" 2>nul\r\nif errorlevel 1 if exist "C:\\Espressif\\tools\\python\\v5.5.2\\venv\\Scripts\\python.exe" set "PY=C:\\Espressif\\tools\\python\\v5.5.2\\venv\\Scripts\\python.exe"\r\n"%PY%" panel.py %*\r\nif errorlevel 1 pause\r\n')
        bundle.write(sdl / 'LICENSE.txt', 'SDL2-LICENSE.txt')
        if lvgl:
            bundle.write(lvgl / 'LICENCE.txt', 'LVGL-LICENSE.txt')
            for font in ('Montserrat', 'FontAwesome', 'FontAwesome5'):
                for file in (lvgl / 'scripts/built_in_font/font_license' / font).glob('*.txt'):
                    bundle.write(file, font + '-' + file.name)
        # A pair must never share settings, credentials or simulated private records.
        paired = ['@echo off', 'setlocal', 'cd /d "%~dp0" || exit /b 1']
        for slot, size, ram in (('left', '240x320', 0), ('right', '480x800', 32)):
            paired.extend([f'if not exist "preview-{slot}" mkdir "preview-{slot}"',
                           f'set "EG_PREVIEW_SLOT={slot}"',
                           f'start "" /D "%~dp0preview-{slot}" "%~dp0esp_preview.exe" --size {size} --psram {ram}'])
        bundle.writestr('Compare devices.cmd', '\r\n'.join(paired)+'\r\n')
        for size, ram in PROFILES:
            for compare in ([False, True] if lvgl and size != '128x64' else [False]):
                label = 'LVGL' if compare else 'Packet'
                flags = ' --lvgl' if compare else ''
                bundle.writestr(f'{label} {size}.cmd', '@echo off\r\ncd /d "%~dp0"\r\n'
                                f'esp_preview.exe --size {size} --psram {ram}{flags}\r\n'
                                'if errorlevel 1 pause\r\n')
    with ZipFile(output) as bundle:
        if bundle.testzip():
            raise ValueError('Archive integrity check failed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ('app', 'sdl', 'output'):
        parser.add_argument(field, type=Path)
    parser.add_argument('--lvgl', type=Path)
    parser.add_argument('--crypto-license', type=Path, required=True)
    args = parser.parse_args()
    package(args.app, args.sdl, args.lvgl, args.output, args.crypto_license)
