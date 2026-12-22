"""Check the Quest payload against its source before handing it to players."""
import gzip
from pathlib import Path
import re
import sys
import zipfile

quest = Path(__file__).resolve().parent
expected = {
    'assets/Elise.ksh': quest / 'Elise.ksh',
    'assets/Elise.pcm': quest / 'Elise.pcm',
    'assets/licenses/LICENSE.md': quest.parent / 'LICENSE.md',
    'assets/licenses/THIRD_PARTY_NOTICES.md': quest.parent / 'THIRD_PARTY_NOTICES.md',
}
for song in ('Switchyard', 'Undertow'):
    for ext in ('pcm', 'ksh'):
        expected[f'assets/{song}.{ext}'] = quest / f'{song}.{ext}'
for name in ('Apache-2.0.txt', 'ChakraPetch-OFL.txt', 'RussoOne-OFL.txt', 'JSON.txt', 'JsonCpp.txt', 'WashingVR.txt', 'KSH.txt', 'UTF8.txt',
             'android-jni-wrappers.txt', 'jlib.txt', 'jnipp.txt', 'native_app_glue.txt',
             'NOTICE.gz', 'NOTICE.toolchain.gz'):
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
    if not dex.startswith(b'dex\n') or b'Ldev/uscvr/rhythm/SongActivity;' not in dex:
        sys.exit('Missing song service')
    if len(apk.read('assets/type.bin')) != 192 + 1536 * 1152:
        sys.exit('Invalid glyph atlas')
print('Verified Quest payload and notices')
