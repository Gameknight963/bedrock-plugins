export const defaults = {
    accent: 0,
    color: 0x202020,
    opacity: 40,
    blurBehind: false,
    frame: 'default',
    left: 0,
    right: 0,
    top: 0,
    bottom: 0
};

export const accentModes = [
    ['Disabled', 0], ['Gradient', 1], ['Transparent gradient', 2], ['Blur', 3], ['Acrylic', 4]
] as const;
export const frameModes = [
    ['Application default', 'default'], ['No extension', 'none'], ['Entire window', 'entire'], ['Custom margins', 'custom']
] as const;

export function readOptions(storage: { get(key: string, fallback: any): any }): typeof defaults {
    const result = { ...defaults };
    for (const key of Object.keys(defaults) as (keyof typeof defaults)[]) {
        const value = storage.get(key, defaults[key]);
        let valid: boolean;
        if (key === 'frame') valid = frameModes.some(([, mode]) => mode === value);
        else if (key === 'blurBehind') valid = typeof value === 'boolean';
        else {
            const max = key === 'accent' ? 4 : key === 'color' ? 0xffffff : key === 'opacity' ? 100 : 32767;
            valid = Number.isInteger(value) && value >= 0 && value <= max;
        }
        if (!valid) throw new TypeError(`Invalid Window Effects setting ${key}: ${JSON.stringify(value)}.`);
        Object.assign(result, { [key]: value });
    }
    return result;
}
