#undef UNICODE
#undef _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>

#ifdef _MSC_VER
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "pdh.lib")
#endif

#include <mmsystem.h>

#include "platform.h"

struct PlatformWindow {
    HWND hwnd = nullptr;
    HDC hdc = nullptr;
    i32 client_width = 0;
    i32 client_height = 0;
    bool should_quit = false;
    bool has_prev_mouse = false;
    i32 prev_mouse_x = 0;
    i32 prev_mouse_y = 0;
    InputState* active_input = nullptr;
};

static KeyCode map_vk_to_keycode(WPARAM vk) {
    switch (vk) {
        case VK_ESCAPE: return KEY_ESCAPE;
        case VK_SPACE:  return KEY_SPACE;
        case VK_SHIFT:  return KEY_SHIFT;
        case VK_RETURN: return KEY_ENTER;
        case VK_TAB:    return KEY_TAB;
        case 'W':       return KEY_W;
        case 'A':       return KEY_A;
        case 'S':       return KEY_S;
        case 'D':       return KEY_D;
        case 'Q':       return KEY_Q;
        case 'E':       return KEY_E;
        case 'T':       return KEY_T;
        case 'F':       return KEY_F;
        case 'G':       return KEY_G;
        case 'C':       return KEY_C;
        case 'V':       return KEY_V;
        case 'Z':       return KEY_Z;
        case 'R':       return KEY_R;
        case 'M':       return KEY_M;
        case '1':       return KEY_1;
        case '2':       return KEY_2;
        case '3':       return KEY_3;
        case '4':       return KEY_4;
        case '5':       return KEY_5;
        case '6':       return KEY_6;
        case VK_OEM_4:  return KEY_LBRACKET;
        case VK_OEM_6:  return KEY_RBRACKET;
        case VK_F5:     return KEY_F5;
        case VK_F9:     return KEY_F9;
        case VK_UP:     return KEY_UP;
        case VK_DOWN:   return KEY_DOWN;
        case VK_LEFT:   return KEY_LEFT;
        case VK_RIGHT:  return KEY_RIGHT;
        case 'I':       return KEY_I;
        case 'J':       return KEY_J;
        case VK_F6:     return KEY_F6;
        case VK_F7:     return KEY_F7;
        default:        return KEY_NONE;
    }
}

static LRESULT CALLBACK win32_wndproc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    PlatformWindow* win = reinterpret_cast<PlatformWindow*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));

    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY: {
            if (win) win->should_quit = true;
            PostQuitMessage(0);
            return 0;
        }
        case WM_SIZE: {
            if (win) {
                win->client_width = LOWORD(lParam);
                win->client_height = HIWORD(lParam);
            }
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE: {
            if (win && win->active_input) {
                win->active_input->mouse_x = static_cast<i16>(LOWORD(lParam));
                win->active_input->mouse_y = static_cast<i16>(HIWORD(lParam));
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN: {
            if (win && win->active_input) {
                i32 btn = (msg == WM_LBUTTONDOWN) ? 0 : (msg == WM_RBUTTONDOWN ? 1 : 2);
                win->active_input->mouse_x = static_cast<i16>(LOWORD(lParam));
                win->active_input->mouse_y = static_cast<i16>(HIWORD(lParam));
                if (!win->active_input->mouse_down[btn]) {
                    win->active_input->mouse_pressed[btn] = true;
                }
                win->active_input->mouse_down[btn] = true;
            }
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP: {
            if (win && win->active_input) {
                i32 btn = (msg == WM_LBUTTONUP) ? 0 : (msg == WM_RBUTTONUP ? 1 : 2);
                win->active_input->mouse_down[btn] = false;
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (win && win->active_input) {
                i16 delta = static_cast<i16>(HIWORD(wParam));
                win->active_input->mouse_wheel += delta / WHEEL_DELTA;
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if (win && win->active_input) {
                KeyCode k = map_vk_to_keycode(wParam);
                if (k != KEY_NONE) {
                    if (!win->active_input->down[k]) {
                        win->active_input->pressed[k] = true;
                    }
                    win->active_input->down[k] = true;
                }
            }
            return 0;
        }
        case WM_KEYUP: {
            if (win && win->active_input) {
                KeyCode k = map_vk_to_keycode(wParam);
                if (k != KEY_NONE) {
                    win->active_input->down[k] = false;
                }
            }
            return 0;
        }
        default:
            return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

PlatformWindow* platform_window_create(Arena* arena, const char* title, i32 width, i32 height) {
    HINSTANCE hinst = GetModuleHandleA(nullptr);

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = win32_wndproc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.lpszClassName = "Engine3DWindowClass";

    RegisterClassExA(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    RECT rect = { 0, 0, width, height };
    AdjustWindowRect(&rect, style, FALSE);

    PlatformWindow* win = static_cast<PlatformWindow*>(arena_alloc(arena, sizeof(PlatformWindow), alignof(PlatformWindow)));
    if (!win) return nullptr;

    win->client_width = width;
    win->client_height = height;

    win->hwnd = CreateWindowExA(
        0,
        wc.lpszClassName,
        title,
        style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left,
        rect.bottom - rect.top,
        nullptr, nullptr, hinst, nullptr
    );

    if (!win->hwnd) return nullptr;

    SetWindowLongPtrA(win->hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(win));
    win->hdc = GetDC(win->hwnd);
    SetStretchBltMode(win->hdc, COLORONCOLOR);
    return win;
}

void platform_window_destroy(PlatformWindow* win) {
    if (!win) return;
    if (win->hwnd && win->hdc) {
        ReleaseDC(win->hwnd, win->hdc);
        win->hdc = nullptr;
    }
    if (win->hwnd) {
        DestroyWindow(win->hwnd);
        win->hwnd = nullptr;
    }
}

bool platform_poll_events(PlatformWindow* win, InputState* input) {
    if (!win) return false;
    for (i32 i = 0; i < KEY_COUNT; ++i) {
        input->pressed[i] = false;
    }
    for (i32 b = 0; b < 3; ++b) {
        input->mouse_pressed[b] = false;
    }
    input->mouse_wheel = 0;
    input->mouse_dx = 0;
    input->mouse_dy = 0;
    input->window_width = win->client_width > 0 ? win->client_width : 1;
    input->window_height = win->client_height > 0 ? win->client_height : 1;
    win->active_input = input;

    MSG msg{};
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            win->should_quit = true;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    if (win->has_prev_mouse) {
        input->mouse_dx = input->mouse_x - win->prev_mouse_x;
        input->mouse_dy = input->mouse_y - win->prev_mouse_y;
    } else if (input->mouse_x != 0 || input->mouse_y != 0) {
        win->has_prev_mouse = true;
    }
    win->prev_mouse_x = input->mouse_x;
    win->prev_mouse_y = input->mouse_y;

    return !win->should_quit;
}

void platform_present_framebuffer(PlatformWindow* win, const Framebuffer* fb) {
    if (!win || !win->hdc || !fb || !fb->pixels) return;
    if (win->client_width <= 0 || win->client_height <= 0) return;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = fb->width;
    bmi.bmiHeader.biHeight = -fb->height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    StretchDIBits(
        win->hdc,
        0, 0, win->client_width, win->client_height,
        0, 0, fb->width, fb->height,
        fb->pixels,
        &bmi,
        DIB_RGB_COLORS,
        SRCCOPY
    );
}

void platform_set_title(PlatformWindow* win, const char* title) {
    if (win && win->hwnd) {
        SetWindowTextA(win->hwnd, title);
    }
}

static LARGE_INTEGER g_qpc_freq{};

void platform_time_init() {
    QueryPerformanceFrequency(&g_qpc_freq);
    timeBeginPeriod(1);
}

f64 platform_time_seconds() {
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<f64>(now.QuadPart) / static_cast<f64>(g_qpc_freq.QuadPart);
}

void platform_sleep_ms(u32 ms) {
    if (ms > 0) Sleep(ms);
}

void platform_init_working_dir() {
    char exe_path[MAX_PATH]{};
    DWORD len = GetModuleFileNameA(nullptr, exe_path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;

    // Remove o nome do executavel (ex: ...\engine3d\build\engine3d.exe -> ...\engine3d\build)
    for (i32 i = static_cast<i32>(len) - 1; i >= 0; --i) {
        if (exe_path[i] == '\\' || exe_path[i] == '/') {
            exe_path[i] = '\0';
            break;
        }
    }
    SetCurrentDirectoryA(exe_path);

    // Se assets/ estiver um nivel acima (pasta raiz engine3d), sobe para ela
    DWORD attr = GetFileAttributesA("assets");
    if (attr == INVALID_FILE_ATTRIBUTES) {
        SetCurrentDirectoryA("..");
    }
}

void platform_show_error(const char* title, const char* message) {
    MessageBoxA(nullptr, message, title, MB_OK | MB_ICONERROR);
}
void platform_attach_console() {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out == nullptr || out == INVALID_HANDLE_VALUE || GetFileType(out) == FILE_TYPE_UNKNOWN) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            (void)std::freopen("CONOUT$", "w", stdout);
            (void)std::freopen("CONOUT$", "w", stderr);
        }
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
}

constexpr i32 PLATFORM_AUDIO_MAX_BUFFERS = 8;

struct PlatformAudio {
    HWAVEOUT hwo = nullptr;
    WAVEHDR headers[PLATFORM_AUDIO_MAX_BUFFERS]{};
    i16* buffers[PLATFORM_AUDIO_MAX_BUFFERS]{};
    i32 buffer_frames = 0;
    i32 buffer_count = 0;
    i32 channels = 2;
};

PlatformAudio* platform_audio_open(Arena* arena, i32 sample_rate, i32 channels, i32 buffer_frames, i32 buffer_count) {
    if (!arena || sample_rate <= 0 || channels <= 0 || buffer_frames <= 0) return nullptr;
    if (buffer_count < 2) buffer_count = 2;
    if (buffer_count > PLATFORM_AUDIO_MAX_BUFFERS) buffer_count = PLATFORM_AUDIO_MAX_BUFFERS;

    WAVEFORMATEX wfx{};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = static_cast<WORD>(channels);
    wfx.nSamplesPerSec = static_cast<DWORD>(sample_rate);
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = static_cast<WORD>((wfx.nChannels * wfx.wBitsPerSample) / 8);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

    HWAVEOUT hwo = nullptr;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR || !hwo) {
        return nullptr;
    }

    PlatformAudio* audio = static_cast<PlatformAudio*>(arena_alloc(arena, sizeof(PlatformAudio), alignof(PlatformAudio)));
    if (!audio) {
        waveOutClose(hwo);
        return nullptr;
    }

    audio->hwo = hwo;
    audio->buffer_frames = buffer_frames;
    audio->buffer_count = buffer_count;
    audio->channels = channels;

    size_t samples_per_buf = static_cast<size_t>(buffer_frames) * static_cast<size_t>(channels);
    DWORD bytes_per_buf = static_cast<DWORD>(samples_per_buf * sizeof(i16));

    for (i32 i = 0; i < buffer_count; ++i) {
        audio->buffers[i] = arena_push_array<i16>(arena, samples_per_buf);
        if (!audio->buffers[i]) {
            platform_audio_close(audio);
            return nullptr;
        }
        WAVEHDR& hdr = audio->headers[i];
        hdr.lpData = reinterpret_cast<LPSTR>(audio->buffers[i]);
        hdr.dwBufferLength = bytes_per_buf;
        hdr.dwFlags = 0;
        if (waveOutPrepareHeader(hwo, &hdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            platform_audio_close(audio);
            return nullptr;
        }
        hdr.dwFlags |= WHDR_DONE;
    }

    return audio;
}

void platform_audio_close(PlatformAudio* audio) {
    if (!audio || !audio->hwo) return;
    waveOutReset(audio->hwo);
    for (i32 i = 0; i < audio->buffer_count; ++i) {
        if (audio->headers[i].dwFlags & WHDR_PREPARED) {
            waveOutUnprepareHeader(audio->hwo, &audio->headers[i], sizeof(WAVEHDR));
        }
    }
    waveOutClose(audio->hwo);
    audio->hwo = nullptr;
}

i32 platform_audio_pump(PlatformAudio* audio, PlatformAudioFillFn fill_fn, void* user) {
    if (!audio || !audio->hwo || !fill_fn) return 0;
    i32 submitted = 0;
    for (i32 i = 0; i < audio->buffer_count; ++i) {
        WAVEHDR& hdr = audio->headers[i];
        if (hdr.dwFlags & WHDR_DONE) {
            hdr.dwFlags &= ~static_cast<DWORD>(WHDR_DONE);
            fill_fn(audio->buffers[i], audio->buffer_frames, user);
            if (waveOutWrite(audio->hwo, &hdr, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
                submitted++;
            }
        }
    }
    return submitted;
}

// Estruturas e constantes WDDM (d3dkmthk.h) para consultar a temperatura sem depender do WDK
using D3DKMT_HANDLE = UINT32;

struct D3DKMT_ADAPTERINFO {
    D3DKMT_HANDLE hAdapter;
    LUID          AdapterLuid;
    UINT32        NumOfSources;
    BOOL          bPresentMoveRegionsPreferred;
};

struct D3DKMT_ENUMADAPTERS2 {
    ULONG               NumAdapters;
    D3DKMT_ADAPTERINFO* pAdapters;
};

struct D3DKMT_CLOSEADAPTER {
    D3DKMT_HANDLE hAdapter;
};

struct D3DKMT_QUERYADAPTERINFO {
    D3DKMT_HANDLE hAdapter;
    UINT32        Type;
    void*         pPrivateDriverData;
    UINT32        PrivateDriverDataSize;
};

struct D3DKMT_ADAPTERREGISTRYINFO {
    WCHAR AdapterString[260];
    WCHAR BiosString[260];
    WCHAR DacType[260];
    WCHAR ChipType[260];
};

struct D3DKMT_ADAPTER_PERFDATA {
    UINT32 PhysicalAdapterIndex;
    UINT64 MemoryFrequency;
    UINT64 MaxMemoryFrequency;
    UINT64 MaxMemoryFrequencyOC;
    UINT64 MemoryBandwidth;
    UINT64 PCIEBandwidth;
    UINT32 FanRPM;
    UINT32 Power;
    UINT32 Temperature; // Em decimos de grau Celsius (ex.: 485 = 48.5 C)
    UCHAR  PowerStateOverride;
};

constexpr UINT32 KMTQAITYPE_ADAPTERREGISTRYINFO = 8;
constexpr UINT32 KMTQAITYPE_ADAPTERTYPE         = 15;
constexpr UINT32 KMTQAITYPE_ADAPTERPERFDATA     = 62;

constexpr UINT32 ADAPTER_TYPE_RENDER_SUPPORTED  = 1u << 0;
constexpr UINT32 ADAPTER_TYPE_SOFTWARE_DEVICE   = 1u << 2;
constexpr UINT32 ADAPTER_TYPE_HYBRID_DISCRETE   = 1u << 4;
constexpr UINT32 ADAPTER_TYPE_HYBRID_INTEGRATED = 1u << 5;

using PFN_D3DKMTEnumAdapters2    = LONG (APIENTRY*)(D3DKMT_ENUMADAPTERS2*);
using PFN_D3DKMTQueryAdapterInfo = LONG (APIENTRY*)(const D3DKMT_QUERYADAPTERINFO*);
using PFN_D3DKMTCloseAdapter     = LONG (APIENTRY*)(const D3DKMT_CLOSEADAPTER*);

static struct Win32SysStatsState {
    bool cpu_initialized = false;
    u64 prev_idle = 0;
    u64 prev_kernel = 0;
    u64 prev_user = 0;
    f32 last_cpu_percent = 0.0f;

    bool temp_attempted = false;
    PDH_HQUERY temp_query = nullptr;
    PDH_HCOUNTER temp_counter = nullptr;

    bool igpu_attempted = false;
    PFN_D3DKMTQueryAdapterInfo fn_query_adapter = nullptr;
    PFN_D3DKMTCloseAdapter     fn_close_adapter = nullptr;
    D3DKMT_HANDLE igpu_adapter = 0;
} g_sys_stats{};

static u64 filetime_to_u64(const FILETIME& ft) {
    return (static_cast<u64>(ft.dwHighDateTime) << 32) | static_cast<u64>(ft.dwLowDateTime);
}

static bool query_acpi_thermal_celsius(f32* out_celsius) {
    if (!g_sys_stats.temp_attempted) {
        g_sys_stats.temp_attempted = true;
        if (PdhOpenQueryA(nullptr, 0, &g_sys_stats.temp_query) == ERROR_SUCCESS) {
            if (PdhAddEnglishCounterA(
                    g_sys_stats.temp_query,
                    "\\Thermal Zone Information(*)\\Temperature",
                    0,
                    &g_sys_stats.temp_counter
                ) != ERROR_SUCCESS) {
                PdhCloseQuery(g_sys_stats.temp_query);
                g_sys_stats.temp_query = nullptr;
                g_sys_stats.temp_counter = nullptr;
            }
        }
    }

    if (!g_sys_stats.temp_query || !g_sys_stats.temp_counter) {
        return false;
    }

    if (PdhCollectQueryData(g_sys_stats.temp_query) != ERROR_SUCCESS) {
        return false;
    }

    alignas(PDH_FMT_COUNTERVALUE_ITEM_A) u8 raw_buf[4096]{};
    DWORD buf_size = 0;
    DWORD item_count = 0;
    PDH_STATUS st = PdhGetFormattedCounterArrayA(
        g_sys_stats.temp_counter, PDH_FMT_DOUBLE, &buf_size, &item_count, nullptr
    );
    if (st != static_cast<PDH_STATUS>(PDH_MORE_DATA) || buf_size == 0 || buf_size > sizeof(raw_buf)) {
        return false;
    }

    auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_A*>(raw_buf);
    st = PdhGetFormattedCounterArrayA(
        g_sys_stats.temp_counter, PDH_FMT_DOUBLE, &buf_size, &item_count, items
    );
    if (st != ERROR_SUCCESS) {
        return false;
    }

    bool found = false;
    f32 max_c = 0.0f;
    for (DWORD i = 0; i < item_count; ++i) {
        DWORD cst = items[i].FmtValue.CStatus;
        if (cst != PDH_CSTATUS_VALID_DATA && cst != PDH_CSTATUS_NEW_DATA) continue;

        double val = items[i].FmtValue.doubleValue;
        // Alguns drivers reportam decimos de Kelvin em vez de Kelvin inteiros
        if (val > 1000.0 && val < 4200.0) {
            val *= 0.1;
        }
        if (val > 250.0 && val < 420.0) {
            f32 celsius = static_cast<f32>(val - 273.15);
            if (!found || celsius > max_c) {
                max_c = celsius;
                found = true;
            }
        }
    }

    if (found && out_celsius) {
        *out_celsius = max_c;
    }
    return found;
}

static char ascii_lower_ch(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

static bool wstr_contains_ci(const WCHAR* hay, const char* needle) {
    if (!hay || !needle || needle[0] == '\0') return false;
    for (size_t i = 0; hay[i] != L'\0'; ++i) {
        size_t j = 0;
        while (needle[j] != '\0' && hay[i + j] != L'\0') {
            WCHAR hc = hay[i + j];
            if (hc > 127) break;
            if (ascii_lower_ch(static_cast<char>(hc)) != ascii_lower_ch(needle[j])) break;
            ++j;
        }
        if (needle[j] == '\0') return true;
    }
    return false;
}

static void wstr_to_ascii_buf(const WCHAR* src, char* dst, size_t dst_cap) {
    if (!dst || dst_cap == 0) return;
    size_t i = 0;
    if (src) {
        for (; src[i] != L'\0' && i + 1 < dst_cap; ++i) {
            WCHAR c = src[i];
            dst[i] = (c >= 32 && c <= 126) ? static_cast<char>(c) : '?';
        }
    }
    dst[i] = '\0';
}

static bool read_adapter_temp_celsius(
    PFN_D3DKMTQueryAdapterInfo fn_query,
    D3DKMT_HANDLE h_adapter,
    f32* out_celsius,
    LONG* out_status = nullptr,
    UINT32* out_raw_temp = nullptr,
    UINT32* out_power = nullptr,
    UINT32* out_fan_rpm = nullptr
) {
    static_assert(sizeof(D3DKMT_ADAPTER_PERFDATA) == 64, "Layout inesperado em D3DKMT_ADAPTER_PERFDATA");

    D3DKMT_ADAPTER_PERFDATA perf{};
    perf.PhysicalAdapterIndex = 0;

    D3DKMT_QUERYADAPTERINFO qi{};
    qi.hAdapter = h_adapter;
    qi.Type = KMTQAITYPE_ADAPTERPERFDATA;
    qi.pPrivateDriverData = &perf;
    qi.PrivateDriverDataSize = sizeof(perf);

    LONG st = fn_query(&qi);
    if (out_status)   *out_status = st;
    if (out_raw_temp) *out_raw_temp = perf.Temperature;
    if (out_power)    *out_power = perf.Power;
    if (out_fan_rpm)  *out_fan_rpm = perf.FanRPM;

    if (st != 0) return false;

    f32 c = 0.0f;
    // WDDM especifica deci-Celsius (ex.: 455 = 45.5 C); alguns drivers reportam Celsius inteiro
    if (perf.Temperature >= 150 && perf.Temperature <= 1500) {
        c = static_cast<f32>(perf.Temperature) * 0.1f;
    } else if (perf.Temperature >= 15 && perf.Temperature <= 115) {
        c = static_cast<f32>(perf.Temperature);
    } else {
        return false;
    }

    if (out_celsius) *out_celsius = c;
    return true;
}

static bool query_igpu_temp_celsius(f32* out_celsius) {
    if (!g_sys_stats.igpu_attempted) {
        g_sys_stats.igpu_attempted = true;

        FILE* dbg = std::fopen("build/temp_debug.txt", "w");
        HMODULE gdi = GetModuleHandleA("gdi32.dll");
        if (!gdi) {
            if (dbg) { std::fprintf(dbg, "gdi32.dll nao encontrada\n"); std::fclose(dbg); }
            return false;
        }

        auto fn_enum = reinterpret_cast<PFN_D3DKMTEnumAdapters2>(
            reinterpret_cast<void*>(GetProcAddress(gdi, "D3DKMTEnumAdapters2"))
        );
        g_sys_stats.fn_query_adapter = reinterpret_cast<PFN_D3DKMTQueryAdapterInfo>(
            reinterpret_cast<void*>(GetProcAddress(gdi, "D3DKMTQueryAdapterInfo"))
        );
        g_sys_stats.fn_close_adapter = reinterpret_cast<PFN_D3DKMTCloseAdapter>(
            reinterpret_cast<void*>(GetProcAddress(gdi, "D3DKMTCloseAdapter"))
        );

        if (!fn_enum || !g_sys_stats.fn_query_adapter || !g_sys_stats.fn_close_adapter) {
            if (dbg) {
                std::fprintf(dbg, "Funcoes D3DKMT ausentes: enum=%d query=%d close=%d\n",
                             fn_enum != nullptr,
                             g_sys_stats.fn_query_adapter != nullptr,
                             g_sys_stats.fn_close_adapter != nullptr);
                std::fclose(dbg);
            }
            return false;
        }

        D3DKMT_ENUMADAPTERS2 enum_a{};
        LONG enum_st = fn_enum(&enum_a);
        if (enum_st != 0 || enum_a.NumAdapters == 0) {
            if (dbg) {
                std::fprintf(dbg, "EnumAdapters2(count) falhou: status=0x%08lX num=%lu\n",
                             static_cast<unsigned long>(enum_st),
                             static_cast<unsigned long>(enum_a.NumAdapters));
                std::fclose(dbg);
            }
            return false;
        }

        constexpr UINT32 MAX_ADAPTERS = 128;
        if (enum_a.NumAdapters > MAX_ADAPTERS) {
            if (dbg) {
                std::fprintf(dbg, "NumAdapters=%lu acima de MAX_ADAPTERS\n",
                             static_cast<unsigned long>(enum_a.NumAdapters));
                std::fclose(dbg);
            }
            return false;
        }

        D3DKMT_ADAPTERINFO infos[MAX_ADAPTERS]{};
        enum_a.pAdapters = infos;
        enum_st = fn_enum(&enum_a);
        if (enum_st != 0) {
            if (dbg) {
                std::fprintf(dbg, "EnumAdapters2(fill) falhou: status=0x%08lX\n",
                             static_cast<unsigned long>(enum_st));
                std::fclose(dbg);
            }
            return false;
        }

        if (dbg) {
            std::fprintf(dbg, "NumAdapters=%lu\n", static_cast<unsigned long>(enum_a.NumAdapters));
        }

        D3DKMT_HANDLE chosen = 0;

        for (UINT32 i = 0; i < enum_a.NumAdapters; ++i) {
            D3DKMT_HANDLE h = infos[i].hAdapter;
            bool keep = false;

            UINT32 type_flags = 0;
            D3DKMT_QUERYADAPTERINFO qt{};
            qt.hAdapter = h;
            qt.Type = KMTQAITYPE_ADAPTERTYPE;
            qt.pPrivateDriverData = &type_flags;
            qt.PrivateDriverDataSize = sizeof(type_flags);
            LONG qt_st = g_sys_stats.fn_query_adapter(&qt);
            bool has_type = (qt_st == 0);

            D3DKMT_ADAPTERREGISTRYINFO reg{};
            D3DKMT_QUERYADAPTERINFO qr{};
            qr.hAdapter = h;
            qr.Type = KMTQAITYPE_ADAPTERREGISTRYINFO;
            qr.pPrivateDriverData = &reg;
            qr.PrivateDriverDataSize = sizeof(reg);
            LONG qr_st = g_sys_stats.fn_query_adapter(&qr);

            char name_ascii[260]{};
            if (qr_st == 0) wstr_to_ascii_buf(reg.AdapterString, name_ascii, sizeof(name_ascii));

            f32 test_c = 0.0f;
            LONG perf_st = -1;
            UINT32 raw_temp = 0, raw_power = 0, raw_fan = 0;
            bool temp_ok = read_adapter_temp_celsius(
                g_sys_stats.fn_query_adapter, h, &test_c, &perf_st, &raw_temp, &raw_power, &raw_fan
            );

            bool skip = has_type && (
                !(type_flags & ADAPTER_TYPE_RENDER_SUPPORTED) ||
                (type_flags & ADAPTER_TYPE_SOFTWARE_DEVICE) ||
                (type_flags & ADAPTER_TYPE_HYBRID_DISCRETE)
            );

            bool is_hybrid_igpu = has_type && ((type_flags & ADAPTER_TYPE_HYBRID_INTEGRATED) != 0);
            bool is_discrete_name = (qr_st == 0) && (
                wstr_contains_ci(reg.AdapterString, "nvidia") ||
                wstr_contains_ci(reg.AdapterString, "geforce") ||
                wstr_contains_ci(reg.AdapterString, "quadro") ||
                wstr_contains_ci(reg.AdapterString, "tesla") ||
                (wstr_contains_ci(reg.AdapterString, " rx ") && !wstr_contains_ci(reg.AdapterString, "vega")) ||
                wstr_contains_ci(reg.AdapterString, "arc ") ||
                wstr_contains_ci(reg.AdapterString, "arc(")
            );

            bool name_looks_igpu = (qr_st == 0) && !is_discrete_name && (
                wstr_contains_ci(reg.AdapterString, "radeon(tm) graphics") ||
                wstr_contains_ci(reg.AdapterString, "vega") ||
                wstr_contains_ci(reg.AdapterString, "uhd graphics") ||
                wstr_contains_ci(reg.AdapterString, "iris") ||
                wstr_contains_ci(reg.AdapterString, "hd graphics") ||
                (wstr_contains_ci(reg.AdapterString, "radeon") &&
                 wstr_contains_ci(reg.AdapterString, "graphics"))
            );

            if (!chosen && !skip && (is_hybrid_igpu || name_looks_igpu) && temp_ok) {
                chosen = h;
                keep = true;
            }

            if (dbg) {
                std::fprintf(
                    dbg,
                    "[%u] name=\"%s\" qr_st=0x%08lX | type_flags=0x%08X qt_st=0x%08lX | "
                    "perf_st=0x%08lX raw_temp=%u power=%u fan=%u | "
                    "skip=%d hybrid_igpu=%d name_igpu=%d temp_ok=%d chosen=%d\n",
                    static_cast<unsigned int>(i),
                    name_ascii,
                    static_cast<unsigned long>(qr_st),
                    static_cast<unsigned int>(type_flags),
                    static_cast<unsigned long>(qt_st),
                    static_cast<unsigned long>(perf_st),
                    static_cast<unsigned int>(raw_temp),
                    static_cast<unsigned int>(raw_power),
                    static_cast<unsigned int>(raw_fan),
                    skip ? 1 : 0,
                    is_hybrid_igpu ? 1 : 0,
                    name_looks_igpu ? 1 : 0,
                    temp_ok ? 1 : 0,
                    keep ? 1 : 0
                );
            }

            if (!keep) {
                D3DKMT_CLOSEADAPTER ca{ h };
                g_sys_stats.fn_close_adapter(&ca);
            }
        }

        if (dbg) std::fclose(dbg);
        g_sys_stats.igpu_adapter = chosen;
    }

    if (!g_sys_stats.igpu_adapter || !g_sys_stats.fn_query_adapter) {
        return false;
    }

    return read_adapter_temp_celsius(g_sys_stats.fn_query_adapter, g_sys_stats.igpu_adapter, out_celsius);
}

void platform_query_system_stats(SystemStats* out) {
    if (!out) return;

    // 1. Memoria RAM fisica usada pelo processo (Working Set)
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        out->ram_mb = static_cast<f32>(pmc.WorkingSetSize) / (1024.0f * 1024.0f);
    }

    // 2. Uso total de CPU (lpKernelTime ja inclui lpIdleTime)
    FILETIME idle_ft{}, kernel_ft{}, user_ft{};
    if (GetSystemTimes(&idle_ft, &kernel_ft, &user_ft)) {
        u64 idle = filetime_to_u64(idle_ft);
        u64 kernel = filetime_to_u64(kernel_ft);
        u64 user = filetime_to_u64(user_ft);

        if (g_sys_stats.cpu_initialized) {
            u64 d_idle = idle - g_sys_stats.prev_idle;
            u64 d_kernel = kernel - g_sys_stats.prev_kernel;
            u64 d_user = user - g_sys_stats.prev_user;
            u64 d_total = d_kernel + d_user;
            if (d_total > 0) {
                u64 d_busy = (d_total > d_idle) ? (d_total - d_idle) : 0;
                f32 pct = 100.0f * static_cast<f32>(d_busy) / static_cast<f32>(d_total);
                if (pct < 0.0f) pct = 0.0f;
                if (pct > 100.0f) pct = 100.0f;
                g_sys_stats.last_cpu_percent = pct;
            }
        } else {
            g_sys_stats.cpu_initialized = true;
        }

        g_sys_stats.prev_idle = idle;
        g_sys_stats.prev_kernel = kernel;
        g_sys_stats.prev_user = user;
        out->cpu_percent = g_sys_stats.last_cpu_percent;
    }

    // 3. Temperatura: tenta ACPI/CPU primeiro; se nao houver, faz fallback para a iGPU
    f32 temp_c = 0.0f;
    if (query_acpi_thermal_celsius(&temp_c)) {
        out->cpu_temp_c = temp_c;
        out->cpu_temp_valid = true;
        out->cpu_temp_is_igpu = false;
    } else if (query_igpu_temp_celsius(&temp_c)) {
        out->cpu_temp_c = temp_c;
        out->cpu_temp_valid = true;
        out->cpu_temp_is_igpu = true;
    } else {
        out->cpu_temp_valid = false;
        out->cpu_temp_is_igpu = false;
    }
}

void platform_sys_stats_shutdown() {
    if (g_sys_stats.temp_query) {
        PdhCloseQuery(g_sys_stats.temp_query);
        g_sys_stats.temp_query = nullptr;
        g_sys_stats.temp_counter = nullptr;
    }
    g_sys_stats.temp_attempted = false;

    if (g_sys_stats.igpu_adapter && g_sys_stats.fn_close_adapter) {
        D3DKMT_CLOSEADAPTER ca{ g_sys_stats.igpu_adapter };
        g_sys_stats.fn_close_adapter(&ca);
        g_sys_stats.igpu_adapter = 0;
    }
    g_sys_stats.igpu_attempted = false;
}
