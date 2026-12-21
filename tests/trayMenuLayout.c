#include <assert.h>
#include "../inc/main.h"
#include "../src/TrayMenuLayout.inc"

static void checkMonitor(RECT work) {
    int widths[] = {188, 208, 328};
    int heights[] = {168, 200, 248, 330};
    for (int corner = 0; corner < 4; corner++) {
        int x = corner & 1 ? work.right - 212 : work.left + 4;
        int y = corner & 2 ? work.bottom - 334 : work.top + 12;
        RECT parent = clampTrayMenuRect(x, y, 208, 330, work);
        int preferred = chooseTrayMenuDirection(parent, work, 588);
        for (int rowIndex = 0; rowIndex < 9; rowIndex++) {
            RECT row = {parent.left + 4, parent.top + 4 + rowIndex * 32,
                parent.right - 4, parent.top + 36 + rowIndex * 32};
            int center = (row.top + row.bottom) / 2;
            for (int w = 0; w < 3; w++) for (int h = 0; h < 4; h++) {
                int direction;
                RECT child = placeTrayMenuChild(parent, row, widths[w], heights[h], work, preferred, &direction);
                assert(child.left >= work.left && child.right <= work.right);
                assert(child.top >= work.top && child.bottom <= work.bottom);
                assert(center >= child.top + 4 && center <= child.bottom - 4);
                assert(direction == preferred);
                if (direction < 0) assert(child.right <= parent.left + TRAY_MENU_JOIN);
                else assert(child.left >= parent.right - TRAY_MENU_JOIN);
                if (parent.top - TRAY_MENU_RISE >= work.top &&
                    center + TRAY_MENU_ENTRY <= parent.top - TRAY_MENU_RISE + heights[h])
                    assert(child.top == parent.top - TRAY_MENU_RISE);
            }
        }
    }
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    checkMonitor((RECT){0, 0, 2560, 1440});
    checkMonitor((RECT){-1920, -180, 0, 900});
    checkMonitor((RECT){100, -1440, 2660, 0});
    checkMonitor((RECT){-2560, 0, -1280, 1024});
    RECT work = {0, 0, 1920, 1080};
    assert(chooseTrayMenuDirection((RECT){900, 400, 1108, 730}, work, 588) == -1);
    assert(chooseTrayMenuDirection((RECT){200, 400, 408, 730}, work, 588) == 1);
    int direction;
    RECT parent = {80, 300, 288, 630}, row = {84, 400, 284, 432};
    RECT child = placeTrayMenuChild(parent, row, 328, 200, work, -1, &direction);
    assert(direction == 1 && child.left == parent.right - TRAY_MENU_JOIN);
    POINT origin = {800, 540}, previous = {760, 530};
    assert(trayMenuAimContains(origin, previous, (POINT){730, 520}, (RECT){400, 400, 600, 700}, -1));
    assert(!trayMenuAimContains(origin, previous, (POINT){780, 520}, (RECT){400, 400, 600, 700}, -1));
    assert(!trayMenuAimContains(origin, previous, (POINT){730, 200}, (RECT){400, 400, 600, 700}, -1));
    assert(trayMenuAimContains((POINT){600, 540}, (POINT){640, 530}, (POINT){670, 520}, (RECT){800, 400, 1000, 700}, 1));
    puts("Cascade layout, negative monitor coordinates, direct entry and pointer intent checks passed.");
    return 0;
}
