/* Capture stdout and mock cursor movement; no interactive console is needed. */
#include <assert.h>
#include <fcntl.h>
#include <io.h>
#include "../inc/System.h"
#include "../inc/console.h"

extern SYSTEM System;

static COORD cursorMoves[16];
static size_t cursorMoveCount;
static HANDLE WINAPI mockGetStdHandle(DWORD kind) {
    assert(kind == STD_OUTPUT_HANDLE);
    return (HANDLE)(ULONG_PTR)0x1234;
}
static BOOL WINAPI mockSetConsoleCursorPosition(HANDLE handle, COORD position) {
    assert(handle == (HANDLE)(ULONG_PTR)0x1234);
    assert(cursorMoveCount < sizeof(cursorMoves) / sizeof(cursorMoves[0]));
    cursorMoves[cursorMoveCount++] = position;
    return TRUE;
}

#define GetStdHandle mockGetStdHandle
#define SetConsoleCursorPosition mockSetConsoleCursorPosition
#include "../src/console.c"
#undef GetStdHandle
#undef SetConsoleCursorPosition

typedef struct {
    FILE* file;
    int originalFd;
} OutputCapture;

static OutputCapture beginCapture(void) {
    assert(fflush(stdout) == 0);
    OutputCapture capture = {tmpfile(), _dup(_fileno(stdout))};
    assert(capture.file && capture.originalFd >= 0);
    assert(_setmode(_fileno(capture.file), _O_BINARY) != -1);
    assert(_dup2(_fileno(capture.file), _fileno(stdout)) == 0);
    assert(_setmode(_fileno(stdout), _O_BINARY) != -1);
    return capture;
}

static char* endCapture(OutputCapture capture, size_t* length) {
    assert(fflush(stdout) == 0);
    assert(_dup2(capture.originalFd, _fileno(stdout)) == 0);
    assert(_close(capture.originalFd) == 0);
    assert(fseek(capture.file, 0, SEEK_END) == 0);
    long size = ftell(capture.file);
    assert(size >= 0 && fseek(capture.file, 0, SEEK_SET) == 0);
    char* data = malloc((size_t)size + 1);
    assert(data && fread(data, 1, (size_t)size, capture.file) == (size_t)size);
    data[size] = '\0';
    *length = (size_t)size;
    assert(fclose(capture.file) == 0);
    return data;
}

int main(void) {
    _set_error_mode(_OUT_TO_STDERR);
    Console console = new_Console();
    OutputCapture capture = beginCapture();
    System.out.printf("%s:%d:%.2f", "value", 42, 3.5);
    System.out.println("%s/%X", "line", 0x2A);
    console.printfXY(7, 9, "[%s] %d", "point", -4);
    console.printlnXY(-3, 0, "%s%%", "done");
    System.out.printf("");
    System.out.println("");
    size_t length;
    char* output = endCapture(capture, &length);
    const char expected[] = "value:42:3.50line/2A\n[point] -4done%\n\n";
    assert(length == sizeof(expected) - 1 && memcmp(output, expected, length) == 0);
    free(output);
    assert(cursorMoveCount == 2);
    assert(cursorMoves[0].X == 7 && cursorMoves[0].Y == 9);
    assert(cursorMoves[1].X == -3 && cursorMoves[1].Y == 0);

    const size_t longLength = 65536;
    char* longText = malloc(longLength + 1);
    assert(longText);
    for (size_t i = 0; i < longLength; i++) longText[i] = (char)('a' + i % 26);
    longText[longLength] = '\0';
    capture = beginCapture();
    System.out.printf("%s", longText);
    System.out.println("%s", longText);
    console.printfXY(13, 17, "%s", longText);
    console.printlnXY(19, 23, "%s", longText);
    output = endCapture(capture, &length);
    assert(length == 4 * longLength + 2);
    size_t offset = 0;
    assert(memcmp(output + offset, longText, longLength) == 0); offset += longLength;
    assert(memcmp(output + offset, longText, longLength) == 0); offset += longLength;
    assert(output[offset++] == '\n');
    assert(memcmp(output + offset, longText, longLength) == 0); offset += longLength;
    assert(memcmp(output + offset, longText, longLength) == 0); offset += longLength;
    assert(output[offset++] == '\n' && offset == length);
    assert(cursorMoveCount == 4);
    assert(cursorMoves[2].X == 13 && cursorMoves[2].Y == 17);
    assert(cursorMoves[3].X == 19 && cursorMoves[3].Y == 23);
    free(output); free(longText);
    puts("Formatted support output and 64-KiB strings passed without console or buffer side effects.");
    return 0;
}
