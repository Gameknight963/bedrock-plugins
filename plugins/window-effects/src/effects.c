#include <windows.h>
#include <dwmapi.h>
#include <node_api.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int state;
    DWORD flags;
    DWORD color;
    int animation;
} AccentPolicy;

typedef struct {
    int attribute;
    void *data;
    SIZE_T size;
} CompositionAttributeData;

typedef BOOL (WINAPI *SetCompositionAttribute)(HWND, CompositionAttributeData *);

typedef struct WindowState {
    HWND window;
    bool accent, blur, frame;
    struct WindowState *next;
} WindowState;

typedef struct {
    int accent;
    DWORD color;
    bool blur;
    int frame;
    MARGINS margins;
} Options;

static WindowState *windows;

static bool check(napi_env env, napi_status status)
{
    if (status == napi_ok) return true;
    if (status != napi_pending_exception) napi_throw_error(env, NULL, "Window Effects: Node-API call failed.");
    return false;
}

static bool integer(napi_env env, napi_value object, const char *name, uint32_t max, uint32_t *result)
{
    napi_value value;
    double number;
    if (!check(env, napi_get_named_property(env, object, name, &value))) return false;
    if (napi_get_value_double(env, value, &number) != napi_ok) {
        char message[160];
        sprintf_s(message, sizeof(message), "Invalid Window Effects option %s: expected an integer from 0 to %lu.", name, (unsigned long)max);
        napi_throw_type_error(env, NULL, message);
        return false;
    }
    if (!(number >= 0 && number <= max) || number != (uint32_t)number) {
        char message[180];
        sprintf_s(message, sizeof(message), "Invalid Window Effects option %s: %.17g. Expected an integer from 0 to %lu.", name, number, (unsigned long)max);
        napi_throw_range_error(env, NULL, message);
        return false;
    }
    *result = (uint32_t)number;
    return true;
}

static bool get_options(napi_env env, napi_value value, Options *options)
{
    uint32_t accent, color, opacity, left, right, top, bottom;
    napi_value item;
    char frame[32];
    size_t length;
    if (!integer(env, value, "accent", 4, &accent) || !integer(env, value, "color", 0xffffff, &color) ||
        !integer(env, value, "opacity", 100, &opacity) || !integer(env, value, "left", 32767, &left) ||
        !integer(env, value, "right", 32767, &right) || !integer(env, value, "top", 32767, &top) ||
        !integer(env, value, "bottom", 32767, &bottom)) return false;
    if (!check(env, napi_get_named_property(env, value, "blurBehind", &item))) return false;
    if (napi_get_value_bool(env, item, &options->blur) != napi_ok) {
        napi_throw_type_error(env, NULL, "Invalid Window Effects option blurBehind: expected a boolean."); return false;
    }
    if (!check(env, napi_get_named_property(env, value, "frame", &item)) ||
        !check(env, napi_get_value_string_utf8(env, item, frame, sizeof(frame), &length))) return false;
    if (!strcmp(frame, "default")) options->frame = 0;
    else if (!strcmp(frame, "none")) options->frame = 1;
    else if (!strcmp(frame, "entire")) options->frame = 2;
    else if (!strcmp(frame, "custom")) options->frame = 3;
    else {
        char message[160];
        sprintf_s(message, sizeof(message), "Invalid Window Effects frame mode: \"%s\". Expected default, none, entire or custom.", frame);
        napi_throw_range_error(env, NULL, message); return false;
    }
    options->accent = (int)accent;
    // ACCENT_POLICY takes 0xAABBGGRR; the picker supplies 0xRRGGBB.
    options->color = (((opacity * 255 + 50) / 100) << 24) | ((color & 0xff) << 16) |
        (color & 0xff00) | ((color >> 16) & 0xff);
    options->margins = (MARGINS){ (int)left, (int)right, (int)top, (int)bottom };
    if (options->frame == 2) options->margins = (MARGINS){ -1, -1, -1, -1 };
    if (options->frame == 1) options->margins = (MARGINS){ 0 };
    return true;
}

static bool get_window(napi_env env, napi_value value, HWND *window)
{
    bool buffer;
    size_t size;
    void *data;
    if (!check(env, napi_is_buffer(env, value, &buffer))) return false;
    if (!buffer) { napi_throw_type_error(env, NULL, "Expected Electron's native window handle Buffer."); return false; }
    if (!check(env, napi_get_buffer_info(env, value, &data, &size))) return false;
    if (size != sizeof(HWND)) { napi_throw_range_error(env, NULL, "Expected an x64 HWND Buffer containing 8 bytes."); return false; }
    memcpy(window, data, sizeof(HWND));
    return true;
}

static bool owns_window(napi_env env, HWND window)
{
    DWORD process;
    DWORD thread = GetWindowThreadProcessId(window, &process);
    if (!thread || process != GetCurrentProcessId() || thread != GetCurrentThreadId()) {
        napi_throw_error(env, NULL, "Window Effects requires a live window on Electron's main thread."); return false;
    }
    return true;
}

static bool accent(napi_env env, HWND window, int mode, DWORD color)
{
    SetCompositionAttribute set = (SetCompositionAttribute)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute");
    if (!set) { napi_throw_error(env, NULL, "SetWindowCompositionAttribute is not exported by user32.dll."); return false; }
    AccentPolicy policy = { mode, 0, color, 0 };
    CompositionAttributeData data = { 19, &policy, sizeof(policy) }; // WCA_ACCENT_POLICY
    SetLastError(ERROR_SUCCESS);
    if (set(window, &data)) return true;
    DWORD error = GetLastError();
    char message[250];
    sprintf_s(message, sizeof(message), "SetWindowCompositionAttribute rejected ACCENT_POLICY: state=%d, flags=0, color=0x%08lX. Last error: %lu (the undocumented API may not set it).", mode, color, error);
    napi_throw_error(env, NULL, message);
    return false;
}

static bool dwm_check(napi_env env, HRESULT result, const char *operation, const char *values)
{
    if (SUCCEEDED(result)) return true;
    char message[250];
    sprintf_s(message, sizeof(message), "%s failed with HRESULT 0x%08lX (%s).", operation, (unsigned long)result, values);
    napi_throw_error(env, NULL, message);
    return false;
}

static bool blur(napi_env env, HWND window, bool enabled)
{
    DWM_BLURBEHIND options = { 0 };
    options.dwFlags = DWM_BB_ENABLE;
    options.fEnable = enabled;
    return dwm_check(env, DwmEnableBlurBehindWindow(window, &options), "DwmEnableBlurBehindWindow", enabled ? "enable=true, entire client area" : "enable=false");
}

static bool frame(napi_env env, HWND window, const MARGINS *margins)
{
    char values[120];
    sprintf_s(values, sizeof(values), "left=%d, right=%d, top=%d, bottom=%d", margins->cxLeftWidth, margins->cxRightWidth, margins->cyTopHeight, margins->cyBottomHeight);
    return dwm_check(env, DwmExtendFrameIntoClientArea(window, margins), "DwmExtendFrameIntoClientArea", values);
}

static bool reset_state(napi_env env, WindowState *state)
{
    if (!IsWindow(state->window)) return true;
    if (!owns_window(env, state->window)) return false;
    if (state->accent) {
        if (!accent(env, state->window, 0, 0)) return false;
        state->accent = false;
    }
    if (state->blur) {
        if (!blur(env, state->window, false)) return false;
        state->blur = false;
    }
    if (state->frame) {
        MARGINS zero = { 0 };
        if (!frame(env, state->window, &zero)) return false;
        state->frame = false;
        SetWindowPos(state->window, NULL, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    }
    return true;
}

static napi_value apply(napi_env env, napi_callback_info info)
{
    size_t argc = 2;
    napi_value args[2], result;
    HWND window;
    Options options;
    if (!check(env, napi_get_cb_info(env, info, &argc, args, NULL, NULL))) return NULL;
    if (argc != 2) { napi_throw_type_error(env, NULL, "Expected a window handle and Window Effects options."); return NULL; }
    if (!get_window(env, args[0], &window) || !owns_window(env, window) || !get_options(env, args[1], &options)) return NULL;
    WindowState *state = windows;
    while (state && state->window != window) state = state->next;
    if (!state) {
        state = calloc(1, sizeof(*state));
        if (!state) { napi_throw_error(env, NULL, "Could not allocate Window Effects state."); return NULL; }
        state->window = window; state->next = windows; windows = state;
    }
    if (options.accent || state->accent) {
        if (!accent(env, window, options.accent, options.color)) return NULL;
        state->accent = options.accent != 0;
    }
    if (options.blur || state->blur) {
        if (!blur(env, window, options.blur)) return NULL;
        state->blur = options.blur;
    }
    if (options.frame) {
        if (!frame(env, window, &options.margins)) return NULL;
        state->frame = true;
    } else if (state->frame) {
        MARGINS zero = { 0 };
        if (!frame(env, window, &zero)) return NULL;
        state->frame = false;
        SetWindowPos(window, NULL, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    }
    if (!check(env, napi_get_undefined(env, &result))) return NULL;
    return result;
}

static napi_value reset(napi_env env, napi_callback_info info)
{
    size_t argc = 1;
    napi_value arg, result;
    HWND window;
    if (!check(env, napi_get_cb_info(env, info, &argc, &arg, NULL, NULL))) return NULL;
    if (argc != 1) { napi_throw_type_error(env, NULL, "Expected a window handle."); return NULL; }
    if (!get_window(env, arg, &window)) return NULL;
    WindowState **link = &windows;
    while (*link && (*link)->window != window) link = &(*link)->next;
    if (*link) {
        WindowState *state = *link;
        if (!reset_state(env, state)) return NULL;
        *link = state->next; free(state);
    }
    if (!check(env, napi_get_undefined(env, &result))) return NULL;
    return result;
}

static napi_value dispose(napi_env env, napi_callback_info info)
{
    (void)info;
    while (windows) {
        WindowState *state = windows;
        if (!reset_state(env, state)) return NULL;
        windows = state->next; free(state);
    }
    napi_value result;
    if (!check(env, napi_get_undefined(env, &result))) return NULL;
    return result;
}

NAPI_MODULE_INIT()
{
    napi_property_descriptor methods[] = {
        { "apply", NULL, apply, NULL, NULL, NULL, napi_default, NULL },
        { "reset", NULL, reset, NULL, NULL, NULL, napi_default, NULL },
        { "dispose", NULL, dispose, NULL, NULL, NULL, napi_default, NULL }
    };
    if (!check(env, napi_define_properties(env, exports, sizeof(methods) / sizeof(methods[0]), methods))) return NULL;
    return exports;
}
