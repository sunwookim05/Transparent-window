#ifndef __SHELL_TAP_PROTOCOL_H
#define __SHELL_TAP_PROTOCOL_H

#include <windows.h>

/* Contract between the tray app and ShellTap.dll inside the shell processes.
 * A loaded DLL stays until its process restarts, so an updated app may meet an
 * older one: change the class name whenever the meaning of the message changes. */
#define SHELL_TAP_CONTROL_CLASS L"SystemTransparency.ShellTap.Control.4"

typedef enum {
    SHELL_TASKBAR, SHELL_START, SHELL_NOTIFICATIONS,
    SHELL_TRAY, SHELL_QUICK_SETTINGS, SHELL_MEDIA, SHELL_AREA_COUNT
} ShellArea;

/* Message: WM_SHELL_TAP_LEVEL + ShellArea.
 * wParam: background opacity 0..255, or SHELL_LEVEL_OFF for the system look.
 * lParam: a window of the app. The DLL restores the system look by itself when
 * that window disappears, so a crashed app cannot leave the shell modified. */
#define WM_SHELL_TAP_LEVEL (WM_APP + 1)
#define SHELL_LEVEL_OFF (-1)

/* Passed as XAML diagnostics initialization data: what the process displays. */
#define SHELL_AREA_TASKBAR L"taskbar"
#define SHELL_AREA_START L"start"
#define SHELL_AREA_NOTIFICATIONS L"notifications"

static inline const WCHAR* shellAreaGroup(ShellArea area) {
    return area == SHELL_TASKBAR || area == SHELL_TRAY ? SHELL_AREA_TASKBAR :
        area == SHELL_START ? SHELL_AREA_START : SHELL_AREA_NOTIFICATIONS;
}

/* {7C1E6B0A-3D4F-4E0B-9A57-52D1B5A6F3C4} */
static const CLSID CLSID_ShellTap =
    {0x7c1e6b0a, 0x3d4f, 0x4e0b, {0x9a, 0x57, 0x52, 0xd1, 0xb5, 0xa6, 0xf3, 0xc4}};

#endif
