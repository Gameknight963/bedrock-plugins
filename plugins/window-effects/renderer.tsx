import type { RendererSettingsProps } from '@bedrock/renderer';
import { accentModes, defaults, frameModes, readOptions } from './options.js';

export function start(): void {}

export function Settings({ ctx }: RendererSettingsProps): any {
    const React = ctx.react;
    const [values, setValues] = React.useState(() => readOptions(ctx.settings));
    const [error, setError] = React.useState('');
    const pending = React.useRef(new Map<string, unknown>());
    React.useEffect(() => ctx.events.on('settings.changed', event => {
        if (event.id !== ctx.id) return;
        try { setValues(Object.assign(readOptions(ctx.settings), Object.fromEntries(pending.current))); }
        catch (error) { setError(String(error)); }
    }), [ctx]);
    const save = (key: keyof typeof defaults, value: any) => {
        setValues(current => ({ ...current, [key]: value }));
        pending.current.set(key, value);
        setError('');
        void ctx.settings.set(key, value).catch(error => {
            if (!ctx.signal.aborted) { setError(String(error)); ctx.log.error(error); }
        }).finally(() => {
            if (pending.current.get(key) === value) pending.current.delete(key);
            if (!ctx.signal.aborted) {
                try { setValues(Object.assign(readOptions(ctx.settings), Object.fromEntries(pending.current))); }
                catch (error) { setError(String(error)); }
            }
        });
    };
    const row = (key: keyof typeof defaults, label: string, control: any, description?: any) =>
        <div className="bedrock-setting">
            <div className="bedrock-setting-header"><label htmlFor={`window-effects-${key}`}>{label}</label>
                {key === 'blurBehind' && control}</div>
            {description && <p className="bedrock-muted">{description}</p>}
            {key !== 'blurBehind' && control}
            <div className="bedrock-setting-footer"><span />
                <button className="bedrock-button" disabled={values[key] === defaults[key]} onClick={() => save(key, defaults[key])}>Reset</button></div>
        </div>;
    const ColorPicker = ctx.components.ColorPicker;
    return <>
        {error && <p className="bedrock-error" role="alert">{error}</p>}
        {row('accent', 'Accent effect',
            <select id="window-effects-accent" value={values.accent} onChange={(event: any) => save('accent', Number(event.target.value))}>
                {accentModes.map(([label, value]) => <option key={value} value={value}>{label}</option>)}
            </select>, 'SetWindowCompositionAttribute (ACCENT_POLICY).')}
        {values.accent !== 0 && <>
            {row('color', 'Tint color', <ColorPicker color={values.color} onChange={(value: number) => save('color', value)} showEyeDropper={false} />)}
            {values.accent !== 1 && row('opacity', 'Tint opacity', <>
                <input id="window-effects-opacity" type="range" min={0} max={100} value={values.opacity}
                    onChange={(event: any) => save('opacity', Number(event.target.value))} />
                <span className="bedrock-muted">{values.opacity}%</span>
            </>)}
        </>}
        {row('blurBehind', 'DWM blur behind',
            <button id="window-effects-blurBehind" className="bedrock-switch" role="switch" aria-checked={values.blurBehind}
                onClick={() => save('blurBehind', !values.blurBehind)}><span /></button>,
            <>DwmEnableBlurBehindWindow. Has no blur effect on standard Windows 10/11. Requires a desktop modification such as{' '}
                <a href="https://github.com/maplespe/DWMBlurGlass" target="_blank" rel="noreferrer">DWMBlurGlass</a> or{' '}
                <a href="https://github.com/ALTaleX531/OpenGlass" target="_blank" rel="noreferrer">OpenGlass</a>.</>)}
        {row('frame', 'Extend frame into client area',
            <select id="window-effects-frame" value={values.frame} onChange={(event: any) => save('frame', event.target.value)}>
                {frameModes.map(([label, value]) => <option key={value} value={value}>{label}</option>)}
            </select>, 'DwmExtendFrameIntoClientArea. Application default leaves the margins under Electron’s control.')}
        {values.frame === 'custom' && <div style={{ display: 'grid', gridTemplateColumns: 'repeat(2, minmax(0, 1fr))', gap: '0 16px' }}>
            {(['left', 'right', 'top', 'bottom'] as const).map(key => <div key={key}>
                {row(key, `${key[0].toUpperCase()}${key.slice(1)} margin (px)`,
                    <input id={`window-effects-${key}`} type="number" min={0} max={32767} step={1} value={values[key]}
                        onChange={(event: any) => {
                            const value = event.target.valueAsNumber;
                            if (Number.isInteger(value) && value >= 0 && value <= 32767) save(key, value);
                        }} />)}
            </div>)}
        </div>}
    </>;
}

declare global { namespace JSX { interface IntrinsicElements { [tag: string]: any } } }
