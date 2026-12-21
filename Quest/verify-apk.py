"""Check the Quest payload against its source before handing it to players."""
import gzip
from pathlib import Path
import re
import sys
import zipfile

quest = Path(__file__).resolve().parent
expected = {
    'assets/Afterglow.ksh': quest / 'Afterglow.ksh',
    'assets/licenses/LICENSE.md': quest.parent / 'LICENSE.md',
    'assets/licenses/THIRD_PARTY_NOTICES.md': quest.parent / 'THIRD_PARTY_NOTICES.md',
    'assets/licenses/Noto-OFL.txt': quest / 'Noto-OFL.txt',
}
for name in ('Apache-2.0.txt', 'JSON.txt', 'JsonCpp.txt', 'KSH.txt', 'UTF8.txt',
             'android-jni-wrappers.txt', 'jlib.txt', 'jnipp.txt', 'native_app_glue.txt',
             'NOTICE.gz', 'NOTICE.toolchain.gz'):
    expected['assets/licenses/' + name.removesuffix('.gz')] = quest / 'licenses' / name

with zipfile.ZipFile(sys.argv[1]) as apk:
    names = apk.namelist()
    signature = re.compile(r'META-INF/(?:MANIFEST\.MF|[A-Za-z0-9_-]{1,8}\.(?:SF|RSA|DSA|EC))')
    payload = {name for name in names if not signature.fullmatch(name)}
    allowed = set(expected) | {
        'AndroidManifest.xml', 'resources.arsc', 'res/drawable/launcher.xml',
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
    if len(apk.read('assets/type.bin')) != 96 + 1536 * 576:
        sys.exit('Invalid glyph atlas')
print('Verified Quest payload and notices')
