#include <assert.h>
#include "../src/Installer.c"

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    char tiny[2], normal[MAX_PATH]; Installer installer = new_Installer();
    assert(!getInstallDir(tiny, sizeof(tiny)));
    assert(!getInstalledExePath(&installer, tiny, sizeof(tiny)));
    assert(getInstalledExePath(&installer, normal, sizeof(normal)));
    assert(pathsEqual(normal, normal));
    char longPath[MAX_PATH * 2]; memset(longPath, 'x', sizeof(longPath) - 1); longPath[sizeof(longPath) - 1] = 0;
    assert(!pathsEqual(longPath, longPath));
    puts("Installer path truncation checks passed without installation or file writes.");
    return 0;
}
