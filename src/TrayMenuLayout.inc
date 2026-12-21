/* Layout uses the click monitor's coordinate space for the entire cascade. */
#define TRAY_MENU_JOIN 2
#define TRAY_MENU_RISE 8
#define TRAY_MENU_ENTRY 16

static RECT clampTrayMenuRect(int x, int y, int width, int height, RECT work) {
    x = max(work.left, min(x, work.right - width));
    y = max(work.top, min(y, work.bottom - height));
    return (RECT){x, y, x + width, y + height};
}

static int chooseTrayMenuDirection(RECT root, RECT work, int branchWidth) {
    int left = root.left - work.left, right = work.right - root.right;
    if (left >= branchWidth) return -1;
    if (right >= branchWidth) return 1;
    return left >= right ? -1 : 1;
}

static RECT placeTrayMenuChild(RECT parent, RECT row, int width, int height,
        RECT work, int preferredDirection, int* direction) {
    int left = parent.left - width + TRAY_MENU_JOIN;
    int right = parent.right - TRAY_MENU_JOIN;
    boolean fitsLeft = left >= work.left && left + width <= work.right;
    boolean fitsRight = right >= work.left && right + width <= work.right;
    *direction = preferredDirection;
    if (*direction < 0 && !fitsLeft && fitsRight) *direction = 1;
    if (*direction > 0 && !fitsRight && fitsLeft) *direction = -1;
    int center = (row.top + row.bottom) / 2;
    int inset = min(TRAY_MENU_ENTRY, max(1, height / 2));
    // A gentle rise, corrected only enough to retain a direct path from the
    // selected row into even a short submenu opened from a low parent row.
    int y = max(parent.top - TRAY_MENU_RISE, center + inset - height);
    y = min(y, center - inset);
    return clampTrayMenuRect(*direction < 0 ? left : right, y, width, height, work);
}

static long long trayMenuCross(POINT a, POINT b, POINT p) {
    return (long long)(b.x - a.x) * (p.y - a.y) - (long long)(b.y - a.y) * (p.x - a.x);
}

static boolean trayMenuAimContains(POINT origin, POINT previous, POINT point, RECT child, int direction) {
    int edge = direction < 0 ? child.right : child.left;
    if (abs(point.x - edge) > abs(previous.x - edge)) return false;
    if (abs(origin.x - edge) <= TRAY_MENU_JOIN) return false;
    POINT top = {edge, child.top - TRAY_MENU_RISE};
    POINT bottom = {edge, child.bottom + TRAY_MENU_RISE};
    long long a = trayMenuCross(origin, top, point);
    long long b = trayMenuCross(top, bottom, point);
    long long c = trayMenuCross(bottom, origin, point);
    return (a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0);
}
