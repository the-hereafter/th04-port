"""Package the standalone browser build. Run after node scripts/build-eagler.mjs."""
import hashlib
import json
from pathlib import Path
import subprocess
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ROOT / 'artifacts/runtime'


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT).decode().strip()


def verified_files():
    # A local runtime may also contain saves, fonts or game data. Never zip the directory.
    names = {p.removeprefix('web/') for p in git('ls-files', '--', 'web').splitlines()}
    names.update({'th04.mjs', 'th04.wasm', 'th04-import.mjs', 'th04-import.wasm',
                  'th04-opna.wasm', 'manifest.json', 'NOTICE.txt'})
    manifest = json.loads((RUNTIME / 'runtime-files.json').read_bytes())['files']
    if names != set(manifest):
        raise SystemExit(f'Unexpected or missing runtime entries: {sorted(names ^ set(manifest))}')
    for name in sorted(names):
        path = RUNTIME / name
        data = path.read_bytes()
        if manifest[name] != {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}:
            raise SystemExit(f'Runtime checksum mismatch: {name}')
        if name.endswith('.mjs'):
            subprocess.run(['node', '--check', path], check=True)
        elif name.endswith('.wasm'):
            subprocess.run(['node', '-e',
                            "new WebAssembly.Module(require('node:fs').readFileSync(process.argv[1]))",
                            path], check=True)
        yield name, data
    yield 'runtime-files.json', (RUNTIME / 'runtime-files.json').read_bytes()
    yield 'build.json', (RUNTIME / 'build.json').read_bytes()


def main():
    revision = git('rev-parse', 'HEAD')
    files = dict(verified_files())
    build = json.loads(files['build.json'])
    if build['sha256'] != hashlib.sha256(files['th04.wasm']).hexdigest():
        raise SystemExit('build.json does not match th04.wasm')
    name = 'th04-port-web'
    target = ROOT / 'dist' / f'{name}-{revision[:7]}.zip'
    target.parent.mkdir(exist_ok=True)
    with ZipFile(target, 'w', compression=ZIP_DEFLATED, compresslevel=9) as archive:
        for filename, data in files.items():
            archive.writestr(f'{name}/artifacts/runtime/{filename}', data)
        for filename in ['scripts/serve-web.py', 'LICENSE', 'THIRD_PARTY_NOTICES.txt',
                         'third_party/licenses/PMD-AGPL-3.0.txt']:
            archive.write(ROOT / filename, f'{name}/{filename}')
        archive.writestr(f'{name}/README.txt', f"""TH04 Web / {revision}

在解压目录运行下方命令，再在浏览器打开显示的地址。请自行提供游戏资源。
Run from the extracted folder with Python 3.10+ and open the printed URL.
Supply your own game files in the browser.

python scripts/serve-web.py
http://127.0.0.1:8044/

Static hosting: serve artifacts/runtime over HTTP(S) and open th04.html.
Source: https://github.com/the-hereafter/th04-port/tree/{revision}
""".encode('utf-8-sig'))
    with ZipFile(target) as archive:
        if archive.testzip() is not None:
            raise SystemExit('ZIP integrity check failed')
    digest = hashlib.sha256(target.read_bytes()).hexdigest()
    target.with_suffix('.zip.sha256').write_text(f'{digest}  {target.name}\n', encoding='ascii')
    print(target, digest)


if __name__ == '__main__':
    main()
