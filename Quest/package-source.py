"""Create a reproducible Quest source snapshot without the desktop distribution."""
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

root = Path(__file__).resolve().parents[1]
output = root / 'Quest/build/USC-VR-source.zip'
output.parent.mkdir(exist_ok=True)
files = (root / 'Quest/source-files.txt').read_text().splitlines()
with ZipFile(output.with_suffix('.tmp'), 'w') as archive:
    for name in files:
        path = root / name
        if not path.is_file() or path.resolve().relative_to(root).as_posix() != name:
            raise ValueError(f'Invalid source path: {name}')
        entry = ZipInfo('USC-VR/' + name)
        entry.create_system = 3
        entry.external_attr = (0o100755 if name == 'Quest/build-apk.sh' else 0o100644) << 16
        archive.writestr(entry, path.read_bytes(), compress_type=ZIP_DEFLATED)
output.with_suffix('.tmp').replace(output)
print(output)
