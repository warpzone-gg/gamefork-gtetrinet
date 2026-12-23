/*
 * gtetrinet-ng — crash handling.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "fault.h"
#include "version.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Release builds with Warpzone send faults to Warpzone's feedback API (wz_report_problem): a
 * crash leaves a note in the settings folder, the next start sends it in a background thread and
 * deletes it once the server took it; a fault sends its fixed name. Nothing else reports. */
#if defined(GTN_WARPZONE) && (defined(__GLIBC__) || defined(__APPLE__) || defined(__ANDROID__) || defined(_WIN32))
#define GTN_WZ_FAULTS 1
#include <SDL.h>
#include "warpzone.h"
#ifndef GTN_WZ_REPORT_TEST
#define GTN_WZ_REPORT_TEST 0
#endif
#ifdef _WIN32
static SDL_RWops *crash_rw;
#else
static int crash_fd = -1;
#endif
#endif

#ifdef __ANDROID__
/* Android: no backtrace in the C library before API 33, so the note holds the signal only. */
#include <fcntl.h>
#include <unistd.h>
static void on_crash(int sig)
{
#ifdef GTN_WZ_FAULTS
    char note[32];
    int n = snprintf(note, sizeof note, "signal %d\n", sig);
    if (crash_fd >= 0 && write(crash_fd, note, (size_t)n) < 0) {}
#endif
    signal(sig, SIG_DFL);
    raise(sig);
}
#elif defined(__GLIBC__) || defined(__APPLE__)
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
static void on_crash(int sig)
{
    void *frames[48];
    char head[96];
    int n = snprintf(head, sizeof head, "CRASH: %s %s, signal %d\n", TN_APP_NAME, TN_VERSION, sig);
    if (write(2, head, (size_t)n) < 0) {}
    int k = backtrace(frames, 48);
    backtrace_symbols_fd(frames, k, 2);
#ifdef GTN_WZ_FAULTS
    if (crash_fd >= 0) {
        char note[32];
        int m = snprintf(note, sizeof note, "signal %d\n", sig);
        if (write(crash_fd, note, (size_t)m) < 0) {}
        backtrace_symbols_fd(frames, k, crash_fd);
    }
#endif
    signal(sig, SIG_DFL);
    _exit(128 + sig);
}
#elif defined(_WIN32)
#include <windows.h>
static LONG WINAPI on_exception(EXCEPTION_POINTERS *e)
{
    fprintf(stderr, "CRASH: %s %s, exception 0x%08lx at %p\n", TN_APP_NAME, TN_VERSION,
            (unsigned long)e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress);
    fflush(stderr);
#ifdef GTN_WZ_FAULTS
    if (crash_rw) {
        /* no symbols on Windows: the address as an offset into the game's own image */
        char note[96];
        size_t base = (size_t)GetModuleHandleA(NULL), at = (size_t)e->ExceptionRecord->ExceptionAddress;
        int m = snprintf(note, sizeof note, "exception 0x%08lx\ngtetrinet-ng.exe+0x%zx\n",
                         (unsigned long)e->ExceptionRecord->ExceptionCode, at >= base ? at - base : at);
        SDL_RWwrite(crash_rw, note, 1, (size_t)m);
        SDL_RWclose(crash_rw);
        crash_rw = NULL;
    }
#endif
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

#ifdef __ANDROID__
#define GTN_PLATFORM "Android"
#elif defined(_WIN32)
#define GTN_PLATFORM "Windows x86_64"
#elif defined(__APPLE__)
#define GTN_PLATFORM "macOS"
#else
#define GTN_PLATFORM "Linux x86_64"
#endif

#ifdef GTN_WZ_FAULTS
static char note_path[600], pending_path[600];
static SDL_atomic_t in_flight;

static int wz_reports_on(void)
{
    const char *off = getenv("GTN_NO_REPORT");
    return (TN_FAULT_REPORTS || GTN_WZ_REPORT_TEST) && !(off && !strcmp(off, "1"));
}

static void remove_file(const char *path)
{
#ifdef _WIN32
    wchar_t w[600];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 600)) _wremove(w);
#else
    remove(path);
#endif
}

/* whole file (at most cap-1 bytes); 0 when missing or empty */
static size_t read_file(const char *path, char *buf, size_t cap)
{
    SDL_RWops *rw = SDL_RWFromFile(path, "rb");
    if (!rw) return 0;
    size_t n = SDL_RWread(rw, buf, 1, cap - 1);
    SDL_RWclose(rw);
    buf[n] = 0;
    return n;
}

/* Only the signal and the frames leave the device: every path is cut to its last part (the
 * folders can hold the player's name), anything but printable ASCII becomes '?'. */
static void tidy_note(const char *in, char *out, size_t cap)
{
    size_t o = 0;
    while (*in && o + 2 < cap) {
        const char *end = strchr(in, '\n');
        size_t len = end ? (size_t)(end - in) : strlen(in);
        const char *start = in;
        for (const char *q = in; q < in + len && *q != '('; q++)
            if (*q == '/' || *q == '\\') start = q + 1;
        for (const char *q = start; q < in + len && o + 2 < cap; q++)
            out[o++] = (*q >= 32 && *q < 127) ? *q : '?';
        out[o++] = '\n';
        in += len + (end ? 1 : 0);
    }
    out[o] = 0;
}

typedef struct { char kind[8], title[96], detail[4096]; int crash; } wz_fault;

static int send_fault(void *arg)
{
    wz_fault *f = arg;
    int ok = wz_report_problem(NULL, "gtetrinet-ng", TN_VERSION, f->kind, f->title, f->detail) == 0;
    if (ok && f->crash) remove_file(pending_path);
    if (!ok) fprintf(stderr, "fault report to Warpzone failed: %s\n", wz_last_error());
    free(f);
    SDL_AtomicAdd(&in_flight, -1);
    return 0;
}

static void send_async(wz_fault *f)
{
    SDL_AtomicAdd(&in_flight, 1);
    SDL_Thread *t = SDL_CreateThread(send_fault, "fault-report", f);
    if (t) SDL_DetachThread(t);
    else { free(f); SDL_AtomicAdd(&in_flight, -1); }
}

/* a fault right before the game exits still gets its report out (bounded wait) */
static void wait_reports(void)
{
    for (int i = 0; i < 120 && SDL_AtomicGet(&in_flight) > 0; i++) SDL_Delay(50);
}

static void wz_faults_install(void)
{
    if (!wz_reports_on()) return;
    char *dir = SDL_GetPrefPath("gtetrinet-ng", "gtetrinet-ng");
    if (!dir) return;
    snprintf(note_path, sizeof note_path, "%scrash-note.txt", dir);
    snprintf(pending_path, sizeof pending_path, "%scrash-pending.txt", dir);
    SDL_free(dir);
    atexit(wait_reports);
    static char raw[8192], tidy[3584];  /* leaves room in detail for the header line */
    if (read_file(note_path, raw, sizeof raw)) {
        /* a crash on the previous start: keep it as pending until the server has it */
        tidy_note(raw, tidy, sizeof tidy);
        SDL_RWops *rw = SDL_RWFromFile(pending_path, "wb");
        if (rw) { SDL_RWwrite(rw, tidy, 1, strlen(tidy)); SDL_RWclose(rw); }
    }
    if (read_file(pending_path, tidy, sizeof tidy)) {
        wz_fault *f = calloc(1, sizeof *f);
        if (f) {
            char first[48] = "";
            sscanf(tidy, "%47[^\n]", first);
            snprintf(f->kind, sizeof f->kind, "crash");
            snprintf(f->title, sizeof f->title, "crash (%s)", first);
            snprintf(f->detail, sizeof f->detail, "%s %s %s, previous start\n%s", TN_APP_NAME, TN_VERSION,
                     GTN_PLATFORM, tidy);
            f->crash = 1;
            send_async(f);
        }
    }
#ifdef _WIN32
    crash_rw = SDL_RWFromFile(note_path, "wb");
#else
    crash_fd = open(note_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
#endif
}

static void wz_fault_report(const char *what)
{
    static int sent;
    if (sent || !wz_reports_on()) return;
    sent = 1;
    wz_fault *f = calloc(1, sizeof *f);
    if (!f) return;
    snprintf(f->kind, sizeof f->kind, "bug");
    tidy_note(what, f->title, sizeof f->title);
    f->title[strcspn(f->title, "\n")] = 0;
    snprintf(f->detail, sizeof f->detail, "%s %s %s: application fault: %s", TN_APP_NAME, TN_VERSION,
             GTN_PLATFORM, f->title);
    send_async(f);
}

#ifdef __ANDROID__
#include <jni.h>
/* GameActivity.nativeReport: an uncaught Java exception, sent from the activity's own thread
 * (it waits for the answer before Android ends the process). */
JNIEXPORT void JNICALL Java_gg_warpzone_gtetrinetng_GameActivity_nativeReport(JNIEnv *env, jclass cls, jstring title, jstring detail)
{
    (void)cls;
    if (!wz_reports_on()) return;
    const char *t = (*env)->GetStringUTFChars(env, title, NULL), *d = (*env)->GetStringUTFChars(env, detail, NULL);
    if (t && d) {
        char line[96], body[512];
        tidy_note(t, line, sizeof line);
        line[strcspn(line, "\n")] = 0;
        snprintf(body, sizeof body, "%s %s %s: %s", TN_APP_NAME, TN_VERSION, GTN_PLATFORM, d);
        if (wz_report_problem(NULL, "gtetrinet-ng", TN_VERSION, "bug", line, body) != 0)
            SDL_Log("fault report to Warpzone failed: %s", wz_last_error());
    }
    if (t) (*env)->ReleaseStringUTFChars(env, title, t);
    if (d) (*env)->ReleaseStringUTFChars(env, detail, d);
}
#endif
#endif

void gtn_fault_test_crash(void)
{
#ifdef __SANITIZE_ADDRESS__
    _Exit(77); /* no crash handler under ASan */
#endif
#ifdef _WIN32
    RaiseException(0xC0000005u, 0, 0, NULL);
#else
    raise(SIGSEGV);
#endif
}

void gtn_fault_install(void)
{
#ifdef __SANITIZE_ADDRESS__
    return; /* Preserve the sanitizer's own signal handler in diagnostic builds. */
#endif
#ifdef GTN_WZ_FAULTS
    wz_faults_install();
#endif
#if defined(__GLIBC__) || defined(__APPLE__) || defined(__ANDROID__)
    signal(SIGSEGV, on_crash);
    signal(SIGBUS, on_crash);
    signal(SIGFPE, on_crash);
    signal(SIGILL, on_crash);
    signal(SIGABRT, on_crash);
#elif defined(_WIN32)
    SetUnhandledExceptionFilter(on_exception);
#endif
}

void gtn_fault(const char *what, const char *detail)
{
    fprintf(stderr, "FAULT: %s: %s\n", what, detail ? detail : "");
    fflush(stderr);
#ifdef GTN_WZ_FAULTS
    wz_fault_report(what);
#endif
}
