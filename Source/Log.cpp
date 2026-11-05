/* JF VIZ Desktop (JJ DA PLUG): step log and crash note. MIT. */
#include "Log.h"
#include "Clip.h"
#include <cstdarg>
#include <cstdio>
#include <mutex>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

namespace jv
{
static std::mutex& logMx() { static std::mutex m; return m; }
static char logPath[1024];
static bool logReady = false;

static void openLog()
{
    if (logReady) return;
    auto f = dataDir().getChildFile ("log.txt");
    f.getParentDirectory().createDirectory();
    if (f.getSize() > 1024 * 1024) f.deleteFile();
    snprintf (logPath, sizeof logPath, "%s", f.getFullPathName().toRawUTF8());
    logReady = true;
}

static void writeLine (const char* s)
{
    std::lock_guard<std::mutex> g (logMx());
    openLog();
#if JUCE_WINDOWS
    FILE* fp = _wfopen (juce::String::fromUTF8 (logPath).toWideCharPointer(), L"a");
#else
    FILE* fp = fopen (logPath, "a");
#endif
    if (! fp) return;
    auto t = juce::Time::getCurrentTime();
    fprintf (fp, "%s.%03d  %s\n", t.formatted ("%Y-%m-%d %H:%M:%S").toRawUTF8(), t.getMilliseconds(), s);
    fflush (fp);
    fclose (fp);
}

void logStep (const char* fmt, ...)
{
    char b[1024];
    va_list ap;
    va_start (ap, fmt);
    vsnprintf (b, sizeof b, fmt, ap);
    va_end (ap);
    writeLine (b);
}

#if JUCE_WINDOWS
static HMODULE selfModule()
{
    HMODULE h = nullptr;
    GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) &selfModule, &h);
    return h;
}
static bool inSelf (void* a, uintptr_t& off)
{
    static HMODULE self = selfModule();
    HMODULE h = nullptr;
    if (! GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) a, &h)) return false;
    off = (uintptr_t) a - (uintptr_t) self;
    return h == self;
}
static LONG CALLBACK crashNote (EXCEPTION_POINTERS* ep)
{
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code < 0xC0000000u || code == 0xE06D7363u) return EXCEPTION_CONTINUE_SEARCH;   /* only real crashes, not C++ throws */
    void* at = ep->ExceptionRecord->ExceptionAddress;
    uintptr_t off = 0;
    void* frames[32];
    USHORT n = RtlCaptureStackBackTrace (0, 32, frames, nullptr);
    bool mine = inSelf (at, off);
    char b[1024];
    int k = snprintf (b, sizeof b, "CRASH code %08lX at %s+0x%llx  stack:", (unsigned long) code, mine ? "JFVIZ" : "elsewhere",
                      (unsigned long long) (mine ? off : (uintptr_t) at));
    int shown = 0;
    for (USHORT i = 0; i < n && k < (int) sizeof b - 24 && shown < 24; i++)
    {
        uintptr_t o = 0;
        if (inSelf (frames[i], o)) { k += snprintf (b + k, sizeof b - (size_t) k, " +0x%llx", (unsigned long long) o); shown++; }
    }
    if (mine || shown > 2) writeLine (b);   /* crashes of the host itself are not ours to note */
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

#if JUCE_WINDOWS
static int noteUsers = 0;
static void* noteHandle = nullptr;
#endif
void installCrashNote()
{
#if JUCE_WINDOWS
    std::lock_guard<std::mutex> g (logMx());
    if (noteUsers++ == 0) noteHandle = AddVectoredExceptionHandler (0, crashNote);
#endif
}
void removeCrashNote()   /* before the DLL can be unloaded: the handler must not outlive the code */
{
#if JUCE_WINDOWS
    std::lock_guard<std::mutex> g (logMx());
    if (noteUsers > 0 && --noteUsers == 0 && noteHandle) { RemoveVectoredExceptionHandler (noteHandle); noteHandle = nullptr; }
#endif
}
} // namespace jv
