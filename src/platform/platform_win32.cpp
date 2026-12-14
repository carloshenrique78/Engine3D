#undef UNICODE
#undef _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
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