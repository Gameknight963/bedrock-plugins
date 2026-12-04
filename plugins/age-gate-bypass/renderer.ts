import type { SourcePatch } from '@bedrock/renderer';

const identifier = '[A-Za-z_$][\\w$]*';

function replaceExactly(source: string, description: string, pattern: RegExp, replacement: string, expected = 1): string {
    const matches = [...source.matchAll(new RegExp(pattern.source, 'g'))].length;
    if (matches !== expected)
        throw new Error(`Age Gate Bypass: ${description} matched ${matches} locations; expected ${expected}. Discord's age-gate implementation has changed.`);
    return source.replace(pattern, replacement);
}

export function patchChannelGate(source: string): string {
    source = replaceExactly(source, 'channel/server gate',
        new RegExp(String.raw`return!0!==\i\.nsfwAllowed\|\|\i`.replaceAll('\\i', identifier)), 'return false');
    source = replaceExactly(source, 'agreement and regional gates',
        new RegExp(String.raw`(\i)=!\(\i&&!\i\)\|\|\i&&\i`.replaceAll('\\i', identifier), 'g'), '$1=false', 2);
    // Keep the reactive predicate's hooks intact; only its computed gate changes above.
    return replaceExactly(source, 'age-only channel gate',
        new RegExp(String.raw`function\((\i)\)\{if\(null==\1\)return!1;let (\i)=\(0,\i\.\i\)\(\);return\(0,\i\.\i\)\(\1\)&&\2\}`.replaceAll('\\i', identifier)),
        'function($1){return false}');
}

export function patchLegacyGate(source: string): string {
    return replaceExactly(source, 'NSFW-access predicate',
        new RegExp(String.raw`return \i\.default\.getCurrentUser\(\)\?\.nsfwAllowed===!0`.replaceAll('\\i', identifier)), 'return true');
}

export const patches: SourcePatch[] = [
    {
        id: 'channel-server-age-gates',
        find: 'new Date("06/16/2020")',
        replacement: { match: /^[\s\S]*$/, replace: patchChannelGate }
    },
    {
        id: 'legacy-nsfw-access',
        find: 'userCanSeeNSFW??',
        replacement: { match: /^[\s\S]*$/, replace: patchLegacyGate }
    }
];

export function start(): void {}
