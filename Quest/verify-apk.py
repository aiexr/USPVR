"""Check the Quest payload against its source before handing it to players."""
import gzip
from pathlib import Path
import re
import struct
import sys
import zipfile

quest = Path(__file__).resolve().parent
expected = {
    'assets/readings.tsv': quest / 'readings.tsv.gz',
    'assets/Elise.ksh': quest / 'Elise.ksh',
    'assets/Elise.pcm': quest / 'Elise.pcm',
    'assets/licenses/LICENSE.md': quest.parent / 'LICENSE.md',
    'assets/licenses/THIRD_PARTY_NOTICES.md': quest.parent / 'THIRD_PARTY_NOTICES.md',
}
for song in ('Switchyard', 'Undertow'):
    for ext in ('pcm', 'ksh'):
        expected[f'assets/{song}.{ext}'] = quest / f'{song}.{ext}'
for name in ('Apache-2.0.txt', 'ChakraPetch-OFL.txt', 'RussoOne-OFL.txt', 'NotoSansCJKjp-OFL.txt',
             'JSON.txt', 'JsonCpp.txt', 'WashingVR.txt', 'KSH.txt', 'UTF8.txt', 'UniDic.txt',
             'android-jni-wrappers.txt', 'jlib.txt', 'jnipp.txt', 'native_app_glue.txt',
             'libogg.txt', 'libvorbis.txt', 'NOTICE.gz', 'NOTICE.toolchain.gz'):
    expected['assets/licenses/' + name.removesuffix('.gz')] = quest / 'licenses' / name

with zipfile.ZipFile(sys.argv[1]) as apk:
    names = apk.namelist()
    signature = re.compile(r'META-INF/(?:MANIFEST\.MF|[A-Za-z0-9_-]{1,8}\.(?:SF|RSA|DSA|EC))')
    payload = {name for name in names if not signature.fullmatch(name)}
    allowed = set(expected) | {
        'AndroidManifest.xml', 'classes.dex', 'resources.arsc', 'res/drawable/launcher.xml',
        'lib/arm64-v8a/libuscvr.so', 'lib/arm64-v8a/libopenxr_loader.so', 'assets/type.bin',
    }
    if payload != allowed or len(names) != len(set(names)) or apk.testzip():
        sys.exit(f'Unexpected or corrupt APK contents: {payload ^ allowed}')
    for name, path in expected.items():
        data = path.read_bytes()
        if path.suffix == '.gz':
            data = gzip.decompress(data)
        if apk.read(name) != data:
            sys.exit(f'APK differs from source: {name}')
    dex = apk.read('classes.dex')
    manifest = apk.read('AndroidManifest.xml')
    if b'ksm.dev' in dex or any('android.permission.INTERNET'.encode(enc) in manifest for enc in ('utf-8', 'utf-16-le')):
        sys.exit('Unexpected network access in offline build')
    if not dex.startswith(b'dex\n') or b'Ldev/uscvr/rhythm/SongActivity;' not in dex:
        sys.exit('Missing song service')
    font = apk.read('assets/type.bin')
    header = 192 + 4 * 128 * 128
    if len(font) != header + 4096 * 4096:
        sys.exit('Invalid glyph atlas')
    cells = struct.unpack_from('>16384I', font, 192)
    slots = {cell >> 8: i for i, cell in enumerate(cells) if cell}
    if len(slots) < 11000:
        sys.exit('Incomplete Japanese font')
    for char in '夜空のカナあ音楽ｶ☆！𠮟':
        slot = slots.get(ord(char))
        if slot is None or not (cells[slot] & 255):
            sys.exit(f'Missing glyph for {char}')
        start = header + (slot // 128) * 32 * 4096 + (slot % 128) * 32
        if not any(any(font[row:row+32]) for row in range(start, start+32*4096, 4096)):
            sys.exit(f'Empty glyph for {char}')
print('Verified Quest payload and notices')
