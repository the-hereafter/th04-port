// The game sends commands and small decoded DAT members, never queued PCM.
// Compile on the main thread and clone the Module to avoid worklet compilation.
export async function createAudio() {
    const context = new AudioContext({ latencyHint: 'interactive' });
    try {
        const [module] = await Promise.all([
            fetch(new URL('./th04-opna.wasm', import.meta.url)).then(async response => {
                if (!response.ok) throw Error('OPNA download failed: ' + response.status);
                return WebAssembly.compile(await response.arrayBuffer());
            }),
            context.resume(),
            context.audioWorklet.addModule(new URL('./opna-worklet.mjs', import.meta.url))
        ]);
        const node = new AudioWorkletNode(context, 'th04-opna', {
            numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2],
            processorOptions: { module }
        });
        const analyser = context.createAnalyser();
        let bar = -1, generation = 0;
        await new Promise((resolve, reject) => {
            node.onprocessorerror = () => {
                bar = -1;
                const error = Error('TH04 OPNA processor stopped');
                console.error(error);
                reject(error);
            };
            node.port.onmessage = ({ data }) => {
                if (data.ready) resolve();
                else if (data.error) console.error(data.error);
                else if (data.generation === generation) bar = data.bar;
            };
            node.connect(analyser).connect(context.destination);
        });
        function transfer(bytes, bank, board26 = false) {
            if (!bank) { generation++; bar = 0; }
            node.port.postMessage({ bytes, bank, generation, board26 }, [bytes.buffer]);
        }
        return {
            context, analyser,
            bank(bytes, kind = 1) { transfer(bytes, kind); },
            song(bytes, board26 = false) { transfer(bytes, false, board26); },
            select(name, title) { this.track = { name, title }; },
            measure() { return context.state === 'running' ? bar : -1; },
            action(command, value = 0) {
                if (command === 0) { generation++; bar = -1; }
                node.port.postMessage({ command, value, generation });
            },
            sound(id, beep = false) { this.action(beep ? 9 : 7, id); },
            focus(active) {
                if (context.state !== 'closed') return active ? context.resume() : context.suspend();
            },
            close() {
                node.port.close();
                node.disconnect();
                analyser.disconnect();
                return context.close();
            }
        };
    } catch (error) {
        await context.close();
        throw error;
    }
}
