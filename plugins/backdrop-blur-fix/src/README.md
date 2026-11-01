# Native backdrop blur experiment

The collection build produces `backdrop-blur-fix.dll` and includes it and its notices in the plugin package. The DLL is written in C and statically links MinHook. It exports the [Bedrock C plugin API](https://github.com/Gameknight963/Bedrock/blob/62ec664c173a306ad485d8f984435cb31a8382f3/include/README.md), with a GPU entrypoint declared in its manifest.

## Lifecycle and diagnostics

Bedrock's shared native host loads the DLL into each GPU process and provides logging and lifecycle callbacks. Starting installs the hooks; stopping disables replacement compositing. Re-enabling reuses the DLL and trampolines, and a replacement GPU process receives a fresh instance.

Signature failures identify the affected function and whether its signature is missing, ambiguous, lacks unwind information, lies inside another function, or has an unexpected function size. Installation failures identify the TLS or MinHook operation that failed. Diagnostics are sent through Bedrock's logging API.

## Sandbox investigation

A stock Electron 42.11.8 GPU process with its sandbox enabled rejected both `GetFileAttributesW` on the hook DLL and `LoadLibraryW` with error 5 (access denied). Moving the DLL beside the isolated Electron executable did not make loading succeed. This establishes a file-access restriction on the tested path; it does not identify every subsequent loader restriction.

The process also had Microsoft-only binary signature policy enabled, low integrity, and dynamic-code prohibition disabled. A small remote diagnostic stub was allocated, made executable and successfully run while the sandbox remained enabled. Thus remote-thread execution itself was not the blocked operation.

The shared native controller reads the DLL and uses [Simple Manual Map Injector](https://github.com/TheCruZ/Simple-Manual-Map-Injector/tree/c28a45e6ceee9acb1cf25cfeee9bdd707c6a78ea) to supply its bytes without the GPU process opening that file. The isolated rendering fixture passes with the sandbox enabled. Imports, relocations and unwind tables are initialized; headers and sections are retained and receive their normal protections.

The hook uses `TlsAlloc`, `TlsGetValue` and `TlsSetValue` rather than compiler-managed TLS. It has no C runtime dependency: a small memory helper supplies MinHook's copy/fill operations, and its entry point needs no runtime initialization. This avoids the static CRT's TLS requirements. The mapper's copied loader routine is compiled without stack-cookie instrumentation, and the shared controller disables incremental linking so the routine's address is not a linker jump stub. These settings are limited to the code that requires them.

## Rendering

The hook resolves six exact function names through Bedrock's symbol API. Bedrock downloads and caches the matching stock Electron binary and Breakpad symbols, then derives machine-code signatures from that reference. Address-dependent operands are masked; each match in the running executable must be unique and agree with PE unwind function boundaries. Discord's files are read only and are never patched.

Four additional guards compare the resolved functions against the implementation whose private layouts the hook understands. Finding an updated function does not establish that its internal structures are compatible.

The guards select a complete layout before installing any hooks:

| Reference layout | Renderer canvas | Draw-region presence flag |
| --- | --- | --- |
| Electron 42.11.8 | `0x408` | `0xfc` |
| Electron 44.9.3 | `0x3f0` | `0x100` |

Chromium 152 removed the `root_content_bounds` vector from the renderer's per-frame data and added a `material` field before `DrawQuadParams::draw_region`. These changes moved the canvas pointer and draw-region flag. The arithmetic blender also uses different temporary stack locations in the newer build, so it has a separate machine-code guard. The paint blender remains at `0x28`, and the blend-mode call still returns to `PrepareCanvasForRPDQ + 0xaa`.

All four guarded functions must match the same layout. These assumptions need revisiting when Electron changes; a signature match is not a promise of compatibility with every Discord build.

For supported backdrop layers, the DLL clips to their visible bounds and rounded shape, then replaces source-over with Skia's arithmetic blender:

```text
result = source + destination * (1 - effect opacity)
```

Skia has already multiplied source pixels by layer opacity. The rounded clip supplies coverage. Chromium's later clearing operation is skipped for this layer to avoid applying rounded coverage twice. At full opacity this replaces the backdrop; at zero opacity it retains it.

Layers with combined filters, shader masks or split draw regions use the original implementation. Foreground content extending outside the backdrop shape remains a limitation of clipping the whole layer.

Disabling switches the hooks to pass-through behavior. The DLL and trampolines stay loaded so rendering threads already executing them can return safely. Removing or replacing the package invokes `unload`, waits for active calls, disables all hooks and removes them individually with `MH_RemoveHook`. MinHook restores the original bytes and frees the trampolines. Late detour entries call the restored targets; their DLL and Windows TLS slots stay resident until process exit.

## Isolated test

Use a stock Electron 42.11.10 or 44.9.3 Windows x64 distribution in a scratch directory, with a copy of `electron.exe` named `Discord.exe` there. Build the Release x64 Bedrock launcher and this plugin collection first, then run from the collection root:

```powershell
& 'path/to/fixture/Discord.exe' "$PWD/plugins/backdrop-blur-fix/src/tests/fixture.cjs" "$PWD/plugins/backdrop-blur-fix/src/obj/fixture"
```

Set `BEDROCK_TEST_SYMBOL_CACHE` to an existing reference cache to reuse downloaded files. Otherwise the fixture prepares its own cache. The fixture expects a sibling `Bedrock` checkout; set `BEDROCK_CORE_ROOT` to use another checkout. It uses the collection package and defaults to the Release native host; set `BEDROCK_TEST_CONFIGURATION=Debug` to test Debug. The fixture uses its own profile and synthetic page. It verifies rounded corners, full/half/zero opacity, GPU process replacement, re-enabling the existing mapped DLL, restoring the original image when the plugin stops, and uninstalling/reinstalling in the same GPU process. Captures are written under the supplied output directory. It does not open Discord or access its profile.

The source references are [Chromium 148's Skia renderer](https://github.com/chromium/chromium/blob/148.0.7778.280/components/viz/service/display/skia_renderer.cc) and [Chromium 152's Skia renderer](https://github.com/chromium/chromium/blob/152.0.7977.167/components/viz/service/display/skia_renderer.cc), with their matching Skia revisions [3a90f666](https://github.com/google/skia/tree/3a90f6662a2c30a7d270c7738cc70e5980974b02) and [747cf654](https://github.com/google/skia/tree/747cf654ed6f864f4402e7d6eb54a6ede60141e5). Keep the included Chromium, Skia, MinHook notices with distributed plugin binaries; the shared host carries its manual mapper notice.
