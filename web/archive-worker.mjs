import createImporter from './th04-import.mjs';

self.onmessage = async ({data: file}) => {
    try {
        const m = await createImporter();
        const ptr = m._malloc(file.size);
        if (!ptr) throw Error('可用内存不足，请解压后直接选择原版文件');
        // Avoid keeping an additional copy of the entire disk image in JS.
        const chunk = 4 * 1024 * 1024;
        for (let i = 0; i < file.size; i += chunk) {
            const data = await file.slice(i, i + chunk).arrayBuffer();
            m.HEAPU8.set(new Uint8Array(data), ptr + i);
        }
        const error = m._import_archive(ptr, file.size, Number(/\.zip$/i.test(file.name)));
        if (error) throw Error(m.UTF8ToString(error));
        const files = [];
        for (let i = 0; m._asset_name(i); ++i) {
            const size = m._asset_size(i);
            if (!size) continue;
            const start = m._asset_data(i);
            files.push([m.UTF8ToString(m._asset_name(i)), m.HEAPU8.slice(start, start + size)]);
        }
        self.postMessage({files}, files.map(([, bytes]) => bytes.buffer));
    } catch (e) {
        self.postMessage({error: e.message || String(e)});
    }
};
