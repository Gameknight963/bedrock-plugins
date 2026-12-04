import { readOptions } from './options.js';

let native;

export function start(ctx) {
    native ||= Bedrock.require(`./native/${process.platform}-${process.arch}/effects.node`, import.meta.url);
    const windows = new Map();
    const apply = record => {
        if (ctx.signal.aborted || record.window.isDestroyed()) return;
        let url;
        try { url = new URL(record.window.webContents.getURL()); } catch { return; }
        if (url.protocol !== 'https:' || !['discord.com', 'canary.discord.com', 'ptb.discord.com'].includes(url.hostname)) return;
        const options = readOptions(ctx.settings);
        native.apply(record.handle, options);
    };
    const attach = window => {
        if (window.isDestroyed() || windows.has(window)) return;
        const record = { window, handle: window.getNativeWindowHandle(), pending: undefined };
        windows.set(window, record);
        const schedule = () => {
            if (record.pending || ctx.signal.aborted) return;
            // Electron processes these messages after hookWindowMessage callbacks run.
            record.pending = setImmediate(() => {
                record.pending = undefined;
                if (!windows.has(window)) return;
                try { apply(record); } catch (error) { ctx.log.error(error); }
            });
        };
        const messages = [0x0005, 0x0018, 0x0047, 0x007d, 0x031a, 0x031e]; // WM_SIZE, WM_SHOWWINDOW, WM_WINDOWPOSCHANGED, WM_STYLECHANGED, WM_THEMECHANGED, WM_DWMCOMPOSITIONCHANGED
        const hooked = [];
        const contents = window.webContents;
        const dispose = ctx.cleanup(() => {
            windows.delete(window);
            if (record.pending) clearImmediate(record.pending);
            window.off('closed', dispose);
            contents.off('did-finish-load', schedule);
            if (!window.isDestroyed()) for (const message of hooked) window.unhookWindowMessage(message);
            native.reset(record.handle);
        });
        window.once('closed', dispose);
        contents.on('did-finish-load', schedule);
        for (const message of messages) {
            if (window.isWindowMessageHooked(message)) continue;
            window.hookWindowMessage(message, schedule);
            hooked.push(message);
        }
        schedule();
    };
    ctx.cleanup(ctx.events.on('settings.changed', event => {
        if (event.id !== ctx.id) return;
        for (const record of windows.values()) {
            try { apply(record); } catch (error) { ctx.log.error(error); }
        }
    }));
    ctx.windows.onCreated(window => queueMicrotask(() => { if (!ctx.signal.aborted) attach(window); }));
    for (const window of ctx.windows.all()) attach(window);
}

export function unload() {
    if (!native) return;
    Bedrock.unloadAddon(native);
    native = undefined;
}
