"""Exercise archive import using a local copy of the two retail files.

python tools/check_archive_import.py --assets build/GENSO --exe build/th04-port.exe
Add --url http://127.0.0.1:8044/ for the Playwright cache and worker checks.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zipfile

NAMES = ('東方幻想.郷', '幻想郷ED.DAT')


def image(files, fat16):
    """Build a small partitioned HDI with a subdirectory and noncontiguous files."""
    sector, header, start = 512, 4096, 16
    sectors, spc, fat_sectors = (16384, 1, 64) if fat16 else (8192, 4, 8)
    disk = bytearray(header + (sectors + start) * sector)
    struct.pack_into('<8I', disk, 0, 0, 0, header, len(disk) - header, sector, 8, 2, 1 + sectors // start)
    struct.pack_into('<BB8xH', disk, header + sector, 0xa1, 0x81, 1)
    base = header + start * sector
    struct.pack_into('<HBHBHHBH', disk, base + 11, sector, spc, 1, 1, 16, sectors, 0xf8, fat_sectors)
    fat = base + sector
    root = fat + sector * fat_sectors
    data = root + sector
    block = spc * sector

    def link(cluster, nxt):
        pos = fat + (cluster * 2 if fat16 else cluster * 3 // 2)
        if not fat16:
            old, = struct.unpack_from('<H', disk, pos)
            nxt = (old & 15) | (nxt << 4) if cluster % 2 else (old & 0xf000) | nxt
        struct.pack_into('<H', disk, pos, nxt)

    end = 0xffff if fat16 else 0xfff
    link(0, end - 7)
    link(1, end)
    link(2, end)
    struct.pack_into('<11sB14xH', disk, root, b'GENSO      ', 16, 2)
    for i, (name, contents) in enumerate(files.items()):
        stem, ext = name.split('.')
        dos = stem.encode('cp932').ljust(8) + ext.encode('cp932').ljust(3)
        cluster = 3 + i
        struct.pack_into('<11sB14xHI', disk, data + 32*i, dos, 32, cluster, len(contents))
        for offset in range(0, len(contents), block):
            chunk = contents[offset:offset + block]
            at = data + (cluster - 2) * block
            assert at + len(chunk) <= len(disk)
            disk[at:at + len(chunk)] = chunk
            link(cluster, cluster + 2 if offset + block < len(contents) else end)
            cluster += 2
    return disk


def fixtures(tmp, files):
    with zipfile.ZipFile(tmp/'game.zip', 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in files.items():
            z.writestr('folder/sub/' + name, data)
        z.writestr('../unrelated.txt', b'not game data')
    with zipfile.ZipFile(tmp/'stored.zip', 'w') as z:
        for name, data in files.items():
            z.writestr(name, data)
    # DOS ZIPs may carry unflagged CP932 names rather than UTF-8.
    legacy = tmp/'japanese.ZIP'
    aliases = ['A' * len(name.encode('cp932')) for name in files]
    with zipfile.ZipFile(legacy, 'w') as z:
        for alias, data in zip(aliases, files.values()):
            z.writestr(alias, data)
    raw = bytearray(legacy.read_bytes())
    with zipfile.ZipFile(legacy) as z:
        pos = z.start_dir
        for name, entry in zip(files, z.infolist()):
            for at in (entry.header_offset + 30, pos + 46):
                raw[at:at + len(entry.filename)] = name.encode('cp932')
            pos += 46 + len(entry.filename)
    legacy.write_bytes(raw)
    for kind in (12, 16):
        (tmp/f'game{kind}.hdi').write_bytes(image(files, kind == 16))
    with zipfile.ZipFile(tmp/'disk.zip', 'w', zipfile.ZIP_DEFLATED) as z:
        z.write(tmp/'game12.hdi', 'disk/game.HDI')

    with zipfile.ZipFile(tmp/'split.zip', 'w') as z:
        for index, (name, data) in enumerate(files.items()):
            z.writestr(f'{index}/{name}', data)
    damaged = bytearray((tmp/'game.zip').read_bytes())
    with zipfile.ZipFile(tmp/'game.zip') as z:
        damaged[z.start_dir + 16] ^= 1
    (tmp/'crc.zip').write_bytes(damaged)
    disk = image(files, True)
    struct.pack_into('<H', disk, 4096 + 17 * 512 + 3 * 2, 3)
    (tmp/'loop.hdi').write_bytes(disk)
    (tmp/'truncated.hdi').write_bytes(disk[:5000])
    return ([tmp/n for n in ('game.zip', 'stored.zip', 'japanese.ZIP', 'game12.hdi', 'game16.hdi', 'disk.zip')],
            [tmp/n for n in ('crc.zip', 'split.zip', 'loop.hdi', 'truncated.hdi')])


def desktop(exe, tmp, good, bad):
    # A fresh executable directory ensures no local GENSO can mask a bad import.
    run = tmp/'run'
    run.mkdir()
    for name in (exe.name, 'SDL3.dll', 'libwinpthread-1.dll'):
        shutil.copyfile(exe.parent/name, run/name)

    def start(path):
        cmd = [run/exe.name, '--mute', '--smoke-frames', '360', '--stage', '0', '--seed', '1234',
               '--key', '5-320:37', '--dump-trace', 'stage.jsonl']
        if path:
            cmd.extend(['--assets', path])
        res = subprocess.run(cmd, cwd=run, capture_output=True, timeout=45)
        if path in bad:
            assert res.returncode == 1, (path, res.returncode)
            return
        assert res.returncode == 0, (path, res.stderr[-300:])
        trace = (run/'stage.jsonl').read_bytes()
        frames = [json.loads(row) for row in trace.splitlines() if b'"type":"frame"' in row]
        assert len(frames) > 100 and frames[90]['px'] < frames[2]['px']
        return hashlib.sha256(trace).digest()

    expected = start(tmp/'loose')
    for path in good:
        assert start(path) == expected, path
    for path in bad:
        start(path)
    (run/'GENSO').mkdir()
    shutil.copyfile(good[0], run/'GENSO'/'原版.ZIP')
    assert start(None) == expected
    assert not (tmp/'unrelated.txt').exists()
    print('Windows: all input formats match loose-file trace, invalid imports rejected')


def browser(url, files, good, bad):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as pw:
        chrome = pw.chromium.launch()
        page = chrome.new_page()
        page.goto(url)
        expected = {name: hashlib.sha256(data).hexdigest() for name, data in files.items()}
        for path in good + bad:
            page.set_input_files('#files', path)
            page.wait_for_function("!document.querySelector('#files').disabled")
            assert ('已就绪' in page.inner_text('#status')) == (path in good), path
            cached = page.evaluate("""async () => {
                const entries = await (await import('./data.mjs')).loadAssets();
                const result = {};
                for (const [name, data] of entries) {
                    const hash = new Uint8Array(await crypto.subtle.digest('SHA-256', data));
                    result[name] = Array.from(hash, b => b.toString(16).padStart(2, '0')).join('');
                }
                return result;
            }""")
            assert cached == expected, path
        page.reload()
        page.wait_for_function("!document.querySelector('#start').disabled")
        chrome.close()
    print('Web: exact cached bytes, rejected inputs preserve cache, reload ready')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets', type=Path, required=True)
    parser.add_argument('--exe', type=Path)
    parser.add_argument('--url')
    args = parser.parse_args()
    if not args.exe and not args.url:
        parser.error('choose --exe or --url or both')
    files = {name: (args.assets/name).read_bytes() for name in NAMES}
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        (tmp/'loose').mkdir()
        for name, data in files.items():
            (tmp/'loose'/name).write_bytes(data)
        good, bad = fixtures(tmp, files)
        if args.exe:
            desktop(args.exe.resolve(), tmp, good, bad)
        if args.url:
            browser(args.url, files, good, bad)


if __name__ == '__main__':
    main()
