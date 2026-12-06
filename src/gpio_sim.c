#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>

#include "gpio_sim.h"

#define NUM_LEDS      4
#define NUM_SWITCHES  4
#define WM_GPIO_UPDATE (WM_APP + 1)

/* LED window controls */
#define IDC_BTN_PAUSE      1001
#define IDC_BTN_ALLOFF     1002

/* Switch window controls */
#define IDC_BTN_SW_MODE    2001
#define IDC_BTN_SW_ALLOFF  2002

typedef struct {
    gpio_num_t  pin;
    const char *name;
    gpio_mode_t mode;
    int         level;
    COLORREF    on_color;
    COLORREF    off_color;
    RECT        hit_rect;
} sim_led_t;

typedef struct {
    gpio_num_t  pin;
    const char *label;
    const char *pin_label;
    gpio_mode_t mode;
    int         level;
    int         visual_pressed;
    RECT        hit_rect;
} sim_switch_t;

static sim_led_t g_leds[NUM_LEDS] = {
    { GPIO_NUM_2,  "LED 1 (GPIO 2)",  GPIO_MODE_DISABLE, 0, RGB(255, 70,  70),  RGB(70, 24, 24), {0} },
    { GPIO_NUM_4,  "LED 2 (GPIO 4)",  GPIO_MODE_DISABLE, 0, RGB(60,  220, 100), RGB(22, 65, 34), {0} },
    { GPIO_NUM_5,  "LED 3 (GPIO 5)",  GPIO_MODE_DISABLE, 0, RGB(255, 200, 50),  RGB(72, 58, 18), {0} },
    { GPIO_NUM_18, "LED 4 (GPIO 18)", GPIO_MODE_DISABLE, 0, RGB(70,  160, 255), RGB(22, 48, 75), {0} }
};

static sim_switch_t g_switches[NUM_SWITCHES] = {
    { GPIO_NUM_19, "SW 1", "GPIO 19", GPIO_MODE_DISABLE, 0, 0, {0} },
    { GPIO_NUM_21, "SW 2", "GPIO 21", GPIO_MODE_DISABLE, 0, 0, {0} },
    { GPIO_NUM_22, "SW 3", "GPIO 22", GPIO_MODE_DISABLE, 0, 0, {0} },
    { GPIO_NUM_23, "SW 4", "GPIO 23", GPIO_MODE_DISABLE, 0, 0, {0} }
};

static CRITICAL_SECTION g_lock;
static HWND             g_hwnd            = NULL;
static HWND             g_switch_hwnd     = NULL;
static HWND             g_btn_pause       = NULL;
static HWND             g_btn_sw_mode     = NULL;
static HANDLE           g_worker          = NULL;
static volatile LONG    g_running         = 1;
static volatile LONG    g_paused          = 0;
static volatile LONG    g_momentary_mode  = 0; /* 0 = latching toggle switch, 1 = momentary push */
static int              g_active_sw_idx   = -1;
static const char      *g_script_path     = "blink.lua";

static int find_led_index(gpio_num_t gpio_num) {
    for (int i = 0; i < NUM_LEDS; ++i) {
        if (g_leds[i].pin == gpio_num) {
            return i;
        }
    }
    return -1;
}

static int find_switch_index(gpio_num_t gpio_num) {
    for (int i = 0; i < NUM_SWITCHES; ++i) {
        if (g_switches[i].pin == gpio_num) {
            return i;
        }
    }
    return -1;
}

/* --------------------------------------------------------------------------
 * Simulated ESP-IDF GPIO API
 * -------------------------------------------------------------------------- */

esp_err_t gpio_set_direction(gpio_num_t gpio_num, gpio_mode_t mode) {
    int led_idx = find_led_index(gpio_num);
    int sw_idx  = (led_idx < 0) ? find_switch_index(gpio_num) : -1;

    if (led_idx < 0 && sw_idx < 0) {
        return ESP_ERR_INVALID_ARG;
    }

    EnterCriticalSection(&g_lock);
    if (led_idx >= 0) {
        g_leds[led_idx].mode = mode;
    } else {
        g_switches[sw_idx].mode = mode;
    }
    LeaveCriticalSection(&g_lock);

    printf("[GPIO] pin=%d mode=%s\n",
           (int)gpio_num,
           mode == GPIO_MODE_OUTPUT ? "OUTPUT" :
           mode == GPIO_MODE_INPUT  ? "INPUT"  : "DISABLE");
    fflush(stdout);

    if (led_idx >= 0 && g_hwnd) {
        PostMessageA(g_hwnd, WM_GPIO_UPDATE, 0, 0);
    } else if (sw_idx >= 0 && g_switch_hwnd) {
        PostMessageA(g_switch_hwnd, WM_GPIO_UPDATE, 0, 0);
    }
    return ESP_OK;
}

esp_err_t gpio_set_level(gpio_num_t gpio_num, uint32_t level) {
    int idx = find_led_index(gpio_num);
    if (idx < 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int clamped = level ? 1 : 0;
    int changed = 0;

    EnterCriticalSection(&g_lock);
    if (g_leds[idx].level != clamped) {
        g_leds[idx].level = clamped;
        changed = 1;
    }
    LeaveCriticalSection(&g_lock);

    if (changed && g_hwnd) {
        PostMessageA(g_hwnd, WM_GPIO_UPDATE, 0, 0);
    }
    return ESP_OK;
}

int gpio_get_level(gpio_num_t gpio_num) {
    int led_idx = find_led_index(gpio_num);
    if (led_idx >= 0) {
        EnterCriticalSection(&g_lock);
        int lvl = g_leds[led_idx].level;
        LeaveCriticalSection(&g_lock);
        return lvl;
    }

    int sw_idx = find_switch_index(gpio_num);
    if (sw_idx >= 0) {
        EnterCriticalSection(&g_lock);
        int lvl = g_switches[sw_idx].level;
        LeaveCriticalSection(&g_lock);
        return lvl;
    }

    return 0;
}

bool sim_is_running(void) {
    return InterlockedCompareExchange(&g_running, 0, 0) != 0;
}

const char *sim_get_script_path(void) {
    return g_script_path;
}

void vTaskDelay(uint32_t ticks_ms) {
    DWORD elapsed = 0;
    const DWORD step = 15;

    while (sim_is_running()) {
        if (InterlockedCompareExchange(&g_paused, 0, 0) != 0) {
            Sleep(25);
            continue;
        }
        if (elapsed >= ticks_ms) {
            break;
        }
        DWORD chunk = (ticks_ms - elapsed) < step ? (ticks_ms - elapsed) : step;
        Sleep(chunk);
        elapsed += chunk;
    }
}

/* --------------------------------------------------------------------------
 * Background worker thread running app_main()
 * -------------------------------------------------------------------------- */

static DWORD WINAPI app_worker_proc(LPVOID lpParam) {
    (void)lpParam;
    printf("[SIM] Starting app_main()...\n");
    fflush(stdout);
    app_main();
    printf("[SIM] app_main() exited.\n");
    fflush(stdout);
    return 0;
}

/* --------------------------------------------------------------------------
 * Win32 GUI rendering: LED Window
 * -------------------------------------------------------------------------- */

static void draw_led_scene(HWND hwnd, HDC hdc_out) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    HDC mem_dc = CreateCompatibleDC(hdc_out);
    HBITMAP bmp = CreateCompatibleBitmap(hdc_out, w, h);
    HGDIOBJ old_bmp = SelectObject(mem_dc, bmp);

    HBRUSH bg_brush = CreateSolidBrush(RGB(24, 28, 36));
    FillRect(mem_dc, &rc, bg_brush);
    DeleteObject(bg_brush);

    HFONT title_font = CreateFontA(
        22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI"
    );
    HFONT label_font = CreateFontA(
        16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI"
    );
    HFONT small_font = CreateFontA(
        14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI"
    );

    SetBkMode(mem_dc, TRANSPARENT);

    HGDIOBJ old_font = SelectObject(mem_dc, title_font);
    SetTextColor(mem_dc, RGB(235, 240, 248));
    RECT title_rc = { 24, 18, w - 24, 48 };
    DrawTextA(mem_dc, "ESP-IDF GPIO Simulator (4 LEDs)", -1, &title_rc, DT_LEFT | DT_SINGLELINE);

    SelectObject(mem_dc, small_font);
    SetTextColor(mem_dc, RGB(155, 168, 188));
    RECT sub_rc = { 24, 48, w - 24, 70 };
    const char *status_text = InterlockedCompareExchange(&g_paused, 0, 0)
        ? "PAUSED - Click any LED to toggle manually, or press Resume"
        : "RUNNING Lua script - gpio_set_level() controlled by Lua";
    DrawTextA(mem_dc, status_text, -1, &sub_rc, DT_LEFT | DT_SINGLELINE);

    sim_led_t snap[NUM_LEDS];
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < NUM_LEDS; ++i) {
        snap[i] = g_leds[i];
    }
    LeaveCriticalSection(&g_lock);

    int margin_x = 32;
    int usable_w = w - margin_x * 2;
    int slot_w = usable_w / NUM_LEDS;
    int radius = 38;
    int center_y = 148;

    for (int i = 0; i < NUM_LEDS; ++i) {
        int cx = margin_x + slot_w * i + slot_w / 2;
        int cy = center_y;

        EnterCriticalSection(&g_lock);
        g_leds[i].hit_rect.left   = cx - radius;
        g_leds[i].hit_rect.top    = cy - radius;
        g_leds[i].hit_rect.right  = cx + radius;
        g_leds[i].hit_rect.bottom = cy + radius;
        LeaveCriticalSection(&g_lock);

        if (snap[i].level) {
            HPEN glow_pen = CreatePen(PS_SOLID, 4, snap[i].on_color);
            HBRUSH null_brush = (HBRUSH)GetStockObject(NULL_BRUSH);
            HGDIOBJ old_p = SelectObject(mem_dc, glow_pen);
            HGDIOBJ old_b = SelectObject(mem_dc, null_brush);
            Ellipse(mem_dc, cx - radius - 6, cy - radius - 6, cx + radius + 6, cy + radius + 6);
            SelectObject(mem_dc, old_p);
            SelectObject(mem_dc, old_b);
            DeleteObject(glow_pen);
        }

        COLORREF fill = snap[i].level ? snap[i].on_color : snap[i].off_color;
        COLORREF rim  = snap[i].level ? RGB(245, 245, 245) : RGB(95, 105, 120);
        HPEN rim_pen  = CreatePen(PS_SOLID, 2, rim);
        HBRUSH body_brush = CreateSolidBrush(fill);
        HGDIOBJ old_p = SelectObject(mem_dc, rim_pen);
        HGDIOBJ old_b = SelectObject(mem_dc, body_brush);
        Ellipse(mem_dc, cx - radius, cy - radius, cx + radius, cy + radius);
        SelectObject(mem_dc, old_p);
        SelectObject(mem_dc, old_b);
        DeleteObject(rim_pen);
        DeleteObject(body_brush);

        if (snap[i].level) {
            HBRUSH hi_brush = CreateSolidBrush(RGB(255, 255, 255));
            HPEN null_pen = (HPEN)GetStockObject(NULL_PEN);
            old_p = SelectObject(mem_dc, null_pen);
            old_b = SelectObject(mem_dc, hi_brush);
            Ellipse(mem_dc, cx - 16, cy - 18, cx - 4, cy - 6);
            SelectObject(mem_dc, old_p);
            SelectObject(mem_dc, old_b);
            DeleteObject(hi_brush);
        }

        SelectObject(mem_dc, label_font);
        SetTextColor(mem_dc, RGB(225, 232, 242));
        RECT lbl_rc = { cx - slot_w / 2, cy + radius + 16, cx + slot_w / 2, cy + radius + 40 };
        DrawTextA(mem_dc, snap[i].name, -1, &lbl_rc, DT_CENTER | DT_SINGLELINE);

        SelectObject(mem_dc, small_font);
        SetTextColor(mem_dc, snap[i].level ? snap[i].on_color : RGB(130, 140, 155));
        RECT st_rc = { cx - slot_w / 2, cy + radius + 42, cx + slot_w / 2, cy + radius + 64 };
        DrawTextA(mem_dc, snap[i].level ? "HIGH (1)" : "LOW (0)", -1, &st_rc, DT_CENTER | DT_SINGLELINE);
    }

    SelectObject(mem_dc, old_font);
    DeleteObject(title_font);
    DeleteObject(label_font);
    DeleteObject(small_font);

    BitBlt(hdc_out, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
    SelectObject(mem_dc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem_dc);
}

/* --------------------------------------------------------------------------
 * Win32 GUI rendering: 4-Switch Window
 * -------------------------------------------------------------------------- */

static void draw_switch_scene(HWND hwnd, HDC hdc_out) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;

    HDC mem_dc = CreateCompatibleDC(hdc_out);
    HBITMAP bmp = CreateCompatibleBitmap(hdc_out, w, h);
    HGDIOBJ old_bmp = SelectObject(mem_dc, bmp);

    HBRUSH bg_brush = CreateSolidBrush(RGB(28, 32, 42));
    FillRect(mem_dc, &rc, bg_brush);
    DeleteObject(bg_brush);

    HFONT title_font = CreateFontA(
        22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI"
    );
    HFONT btn_font = CreateFontA(
        18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI"
    );
    HFONT small_font = CreateFontA(
        14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI"
    );

    SetBkMode(mem_dc, TRANSPARENT);

    HGDIOBJ old_font = SelectObject(mem_dc, title_font);
    SetTextColor(mem_dc, RGB(235, 240, 248));
    RECT title_rc = { 24, 18, w - 24, 48 };
    DrawTextA(mem_dc, "ESP-IDF Input Switches (4 Push Buttons)", -1, &title_rc, DT_LEFT | DT_SINGLELINE);

    SelectObject(mem_dc, small_font);
    SetTextColor(mem_dc, RGB(155, 168, 188));
    RECT sub_rc = { 24, 48, w - 24, 70 };
    const char *mode_hint = InterlockedCompareExchange(&g_momentary_mode, 0, 0)
        ? "MOMENTARY MODE - Hold button for HIGH (1), release for LOW (0)"
        : "TOGGLE SWITCH MODE - Click button to latch ON (1) / OFF (0)";
    DrawTextA(mem_dc, mode_hint, -1, &sub_rc, DT_LEFT | DT_SINGLELINE);

    sim_switch_t snap[NUM_SWITCHES];
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < NUM_SWITCHES; ++i) {
        snap[i] = g_switches[i];
    }
    LeaveCriticalSection(&g_lock);

    int margin_x = 32;
    int usable_w = w - margin_x * 2;
    int slot_w = usable_w / NUM_SWITCHES;
    int btn_w = 118;
    int btn_h = 96;
    int top_y = 88;

    for (int i = 0; i < NUM_SWITCHES; ++i) {
        int bx = margin_x + slot_w * i + (slot_w - btn_w) / 2;
        int by = top_y;
        int offset = snap[i].visual_pressed ? 2 : 0;

        EnterCriticalSection(&g_lock);
        g_switches[i].hit_rect.left   = bx;
        g_switches[i].hit_rect.top    = by;
        g_switches[i].hit_rect.right  = bx + btn_w;
        g_switches[i].hit_rect.bottom = by + btn_h;
        LeaveCriticalSection(&g_lock);

        /* Shadow behind push button */
        RECT shadow_rc = { bx + 3, by + 4, bx + btn_w + 3, by + btn_h + 4 };
        HBRUSH sh_brush = CreateSolidBrush(RGB(14, 16, 22));
        FillRect(mem_dc, &shadow_rc, sh_brush);
        DeleteObject(sh_brush);

        /* Button body */
        COLORREF body_col = snap[i].level
            ? RGB(46, 86, 62)
            : (snap[i].visual_pressed ? RGB(48, 54, 68) : RGB(56, 63, 78));
        COLORREF border_col = snap[i].level
            ? RGB(80, 220, 130)
            : RGB(110, 122, 142);

        HPEN pen = CreatePen(PS_SOLID, 2, border_col);
        HBRUSH brush = CreateSolidBrush(body_col);
        HGDIOBJ old_p = SelectObject(mem_dc, pen);
        HGDIOBJ old_b = SelectObject(mem_dc, brush);
        RoundRect(mem_dc, bx + offset, by + offset, bx + btn_w + offset, by + btn_h + offset, 12, 12);
        SelectObject(mem_dc, old_p);
        SelectObject(mem_dc, old_b);
        DeleteObject(pen);
        DeleteObject(brush);

        /* Top status bar on switch cap */
        RECT bar_rc = { bx + 18 + offset, by + 12 + offset, bx + btn_w - 18 + offset, by + 19 + offset };
        HBRUSH bar_brush = CreateSolidBrush(snap[i].level ? RGB(85, 235, 135) : RGB(80, 88, 104));
        FillRect(mem_dc, &bar_rc, bar_brush);
        DeleteObject(bar_brush);

        /* Button title */
        SelectObject(mem_dc, btn_font);
        SetTextColor(mem_dc, RGB(240, 245, 252));
        RECT cap_rc = { bx + offset, by + 28 + offset, bx + btn_w + offset, by + 54 + offset };
        DrawTextA(mem_dc, snap[i].label, -1, &cap_rc, DT_CENTER | DT_SINGLELINE);

        /* Pin name */
        SelectObject(mem_dc, small_font);
        SetTextColor(mem_dc, RGB(180, 192, 210));
        RECT pin_rc = { bx + offset, by + 54 + offset, bx + btn_w + offset, by + 74 + offset };
        DrawTextA(mem_dc, snap[i].pin_label, -1, &pin_rc, DT_CENTER | DT_SINGLELINE);

        /* ON/OFF state text */
        SetTextColor(mem_dc, snap[i].level ? RGB(110, 245, 155) : RGB(150, 160, 176));
        RECT st_rc = { bx + offset, by + 73 + offset, bx + btn_w + offset, by + 92 + offset };
        DrawTextA(mem_dc, snap[i].level ? "ON (1)" : "OFF (0)", -1, &st_rc, DT_CENTER | DT_SINGLELINE);
    }

    SelectObject(mem_dc, old_font);
    DeleteObject(title_font);
    DeleteObject(btn_font);
    DeleteObject(small_font);

    BitBlt(hdc_out, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
    SelectObject(mem_dc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem_dc);
}

/* --------------------------------------------------------------------------
 * Window procedures
 * -------------------------------------------------------------------------- */

static void close_all_windows(void) {
    InterlockedExchange(&g_running, 0);
    if (g_hwnd && IsWindow(g_hwnd)) {
        DestroyWindow(g_hwnd);
    }
    if (g_switch_hwnd && IsWindow(g_switch_hwnd)) {
        DestroyWindow(g_switch_hwnd);
    }
}

static LRESULT CALLBACK LedWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_btn_pause = CreateWindowA(
                "BUTTON", "Pause Blink",
                WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                24, 275, 130, 34,
                hwnd, (HMENU)(INT_PTR)IDC_BTN_PAUSE,
                (HINSTANCE)GetWindowLongPtrA(hwnd, GWLP_HINSTANCE), NULL
            );
            CreateWindowA(
                "BUTTON", "All LEDs Off",
                WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                168, 275, 130, 34,
                hwnd, (HMENU)(INT_PTR)IDC_BTN_ALLOFF,
                (HINSTANCE)GetWindowLongPtrA(hwnd, GWLP_HINSTANCE), NULL
            );
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == IDC_BTN_PAUSE) {
                LONG was_paused = InterlockedCompareExchange(&g_paused, 0, 0);
                LONG now_paused = was_paused ? 0 : 1;
                InterlockedExchange(&g_paused, now_paused);
                SetWindowTextA(g_btn_pause, now_paused ? "Resume Blink" : "Pause Blink");
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (id == IDC_BTN_ALLOFF) {
                for (int i = 0; i < NUM_LEDS; ++i) {
                    gpio_set_level(g_leds[i].pin, 0);
                }
            }
            return 0;
        }

        case WM_LBUTTONDOWN: {
            if (InterlockedCompareExchange(&g_paused, 0, 0) != 0) {
                POINT pt = { (LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam) };
                for (int i = 0; i < NUM_LEDS; ++i) {
                    RECT r;
                    EnterCriticalSection(&g_lock);
                    r = g_leds[i].hit_rect;
                    LeaveCriticalSection(&g_lock);

                    if (PtInRect(&r, pt)) {
                        int cur = gpio_get_level(g_leds[i].pin);
                        gpio_set_level(g_leds[i].pin, cur ? 0 : 1);
                        break;
                    }
                }
            }
            return 0;
        }

        case WM_GPIO_UPDATE:
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            draw_led_scene(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CLOSE:
            close_all_windows();
            return 0;

        case WM_DESTROY:
            g_hwnd = NULL;
            InterlockedExchange(&g_running, 0);
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK SwitchWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            g_btn_sw_mode = CreateWindowA(
                "BUTTON", "Mode: Toggle Switch",
                WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                24, 206, 175, 34,
                hwnd, (HMENU)(INT_PTR)IDC_BTN_SW_MODE,
                (HINSTANCE)GetWindowLongPtrA(hwnd, GWLP_HINSTANCE), NULL
            );
            CreateWindowA(
                "BUTTON", "All Switches Off",
                WS_TABSTOP | WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
                212, 206, 145, 34,
                hwnd, (HMENU)(INT_PTR)IDC_BTN_SW_ALLOFF,
                (HINSTANCE)GetWindowLongPtrA(hwnd, GWLP_HINSTANCE), NULL
            );
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == IDC_BTN_SW_MODE) {
                LONG was_mom = InterlockedCompareExchange(&g_momentary_mode, 0, 0);
                LONG now_mom = was_mom ? 0 : 1;
                InterlockedExchange(&g_momentary_mode, now_mom);
                SetWindowTextA(g_btn_sw_mode, now_mom ? "Mode: Momentary Push" : "Mode: Toggle Switch");
                if (now_mom) {
                    EnterCriticalSection(&g_lock);
                    for (int i = 0; i < NUM_SWITCHES; ++i) {
                        g_switches[i].level = 0;
                        g_switches[i].visual_pressed = 0;
                    }
                    LeaveCriticalSection(&g_lock);
                }
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (id == IDC_BTN_SW_ALLOFF) {
                EnterCriticalSection(&g_lock);
                for (int i = 0; i < NUM_SWITCHES; ++i) {
                    g_switches[i].level = 0;
                    g_switches[i].visual_pressed = 0;
                }
                LeaveCriticalSection(&g_lock);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONDOWN: {
            POINT pt = { (LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam) };
            for (int i = 0; i < NUM_SWITCHES; ++i) {
                RECT r;
                EnterCriticalSection(&g_lock);
                r = g_switches[i].hit_rect;
                LeaveCriticalSection(&g_lock);

                if (PtInRect(&r, pt)) {
                    g_active_sw_idx = i;
                    SetCapture(hwnd);

                    EnterCriticalSection(&g_lock);
                    g_switches[i].visual_pressed = 1;
                    if (InterlockedCompareExchange(&g_momentary_mode, 0, 0) != 0) {
                        g_switches[i].level = 1;
                    }
                    LeaveCriticalSection(&g_lock);

                    InvalidateRect(hwnd, NULL, FALSE);
                    break;
                }
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            if (g_active_sw_idx >= 0) {
                int idx = g_active_sw_idx;
                g_active_sw_idx = -1;
                ReleaseCapture();

                POINT pt = { (LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam) };
                RECT r;
                int new_lvl = 0;
                int pin = 0;

                EnterCriticalSection(&g_lock);
                r = g_switches[idx].hit_rect;
                g_switches[idx].visual_pressed = 0;
                if (InterlockedCompareExchange(&g_momentary_mode, 0, 0) != 0) {
                    g_switches[idx].level = 0;
                } else if (PtInRect(&r, pt)) {
                    g_switches[idx].level = g_switches[idx].level ? 0 : 1;
                }
                new_lvl = g_switches[idx].level;
                pin = (int)g_switches[idx].pin;
                LeaveCriticalSection(&g_lock);

                printf("[SWITCH] %s (GPIO %d) -> %d\n", g_switches[idx].label, pin, new_lvl);
                fflush(stdout);

                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_CAPTURECHANGED: {
            if (g_active_sw_idx >= 0) {
                int idx = g_active_sw_idx;
                g_active_sw_idx = -1;
                EnterCriticalSection(&g_lock);
                g_switches[idx].visual_pressed = 0;
                if (InterlockedCompareExchange(&g_momentary_mode, 0, 0) != 0) {
                    g_switches[idx].level = 0;
                }
                LeaveCriticalSection(&g_lock);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_GPIO_UPDATE:
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            draw_switch_scene(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CLOSE:
            close_all_windows();
            return 0;

        case WM_DESTROY:
            g_switch_hwnd = NULL;
            InterlockedExchange(&g_running, 0);
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int main(int argc, char **argv) {
    if (argc > 1 && argv[1][0] != '\0') {
        g_script_path = argv[1];
    }

    InitializeCriticalSection(&g_lock);

    HINSTANCE hInst = GetModuleHandleA(NULL);
    const char *LED_CLASS    = "EspLedSimWindow";
    const char *SWITCH_CLASS = "EspSwitchSimWindow";

    WNDCLASSEXA wc_led = {0};
    wc_led.cbSize        = sizeof(wc_led);
    wc_led.style         = CS_HREDRAW | CS_VREDRAW;
    wc_led.lpfnWndProc   = LedWndProc;
    wc_led.hInstance     = hInst;
    wc_led.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc_led.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc_led.lpszClassName = LED_CLASS;

    WNDCLASSEXA wc_sw = {0};
    wc_sw.cbSize        = sizeof(wc_sw);
    wc_sw.style         = CS_HREDRAW | CS_VREDRAW;
    wc_sw.lpfnWndProc   = SwitchWndProc;
    wc_sw.hInstance     = hInst;
    wc_sw.hCursor       = LoadCursorA(NULL, IDC_ARROW);
    wc_sw.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc_sw.lpszClassName = SWITCH_CLASS;

    if (!RegisterClassExA(&wc_led) || !RegisterClassExA(&wc_sw)) {
        fprintf(stderr, "Failed to register window classes.\n");
        DeleteCriticalSection(&g_lock);
        return 1;
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

    RECT wr_led = { 0, 0, 660, 330 };
    AdjustWindowRect(&wr_led, style, FALSE);
    int led_w = wr_led.right - wr_led.left;
    int led_h = wr_led.bottom - wr_led.top;

    RECT wr_sw = { 0, 0, 660, 260 };
    AdjustWindowRect(&wr_sw, style, FALSE);
    int sw_w = wr_sw.right - wr_sw.left;
    int sw_h = wr_sw.bottom - wr_sw.top;

    int screen_w = GetSystemMetrics(SM_CXSCREEN);
    int screen_h = GetSystemMetrics(SM_CYSCREEN);
    int led_x = 80;
    int led_y = 60;
    int sw_x = led_x;
    int sw_y = led_y + led_h + 14;

    if (led_x + led_w + 16 + sw_w <= screen_w) {
        sw_x = led_x + led_w + 16;
        sw_y = led_y;
    } else if (sw_y + sw_h > screen_h) {
        led_y = 20;
        sw_y = led_y + led_h + 10;
    }

    g_hwnd = CreateWindowExA(
        0, LED_CLASS, "ESP-IDF 4-LED GPIO Simulator (C + Lua)",
        style, led_x, led_y, led_w, led_h,
        NULL, NULL, hInst, NULL
    );

    g_switch_hwnd = CreateWindowExA(
        0, SWITCH_CLASS, "ESP-IDF 4-Switch Input Simulator",
        style, sw_x, sw_y, sw_w, sw_h,
        NULL, NULL, hInst, NULL
    );

    if (!g_hwnd || !g_switch_hwnd) {
        fprintf(stderr, "Failed to create simulator windows.\n");
        close_all_windows();
        DeleteCriticalSection(&g_lock);
        return 1;
    }

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    ShowWindow(g_switch_hwnd, SW_SHOW);
    UpdateWindow(g_switch_hwnd);

    g_worker = CreateThread(NULL, 0, app_worker_proc, NULL, 0, NULL);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    InterlockedExchange(&g_running, 0);
    if (g_worker) {
        WaitForSingleObject(g_worker, INFINITE);
        CloseHandle(g_worker);
        g_worker = NULL;
    }

    DeleteCriticalSection(&g_lock);
    return (int)msg.wParam;
}
