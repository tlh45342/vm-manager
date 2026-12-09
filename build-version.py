import pathlib
import sys
import msvcrt

root = pathlib.Path(__file__).resolve().parent
version = sys.argv[1]
with (root / 'build-number.txt').open('r+b') as counter:
    msvcrt.locking(counter.fileno(), msvcrt.LK_LOCK, 1)
    try:
        number = int(counter.read().strip()) + 1
        counter.seek(0)
        counter.write(f'{number}\n'.encode('ascii'))
        counter.truncate()
        counter.flush()
        import os
        os.fsync(counter.fileno())
        title = f'{version} (build {number})'
        (root / 'build' / 'build_version.h').write_text(f'#define APP_VERSION "{title}"\n', encoding='ascii')
        print(f'VM Manager {title}')
    finally:
        counter.seek(0)
        msvcrt.locking(counter.fileno(), msvcrt.LK_UNLCK, 1)
