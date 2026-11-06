/* JF VIZ Desktop (JJ DA PLUG): the pad bus. MIT. */
#include "PadBus.h"
#include <atomic>
#include <cstring>
#include <mutex>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace jv
{
namespace padbus
{
static constexpr int N = 256;
static constexpr uint32_t MAGIC = 0x4a465042;   // "JFPB"
struct Slot
{
    std::atomic<uint64_t> seq;   // n + 1 once slot n is written
    int32_t ch, note;
    float vel;
};
struct Ring
{
    std::atomic<uint32_t> magic;
    std::atomic<uint64_t> next;
    Slot s[N];
};
static_assert (std::atomic<uint64_t>::is_always_lock_free, "the pad bus needs lock-free 64-bit atomics");

static Ring local;            // fallback: this module only
static Ring* ring = nullptr;
static bool isShared = false;
static std::once_flag once;

static void attach()
{
    std::call_once (once, [] {
        void* p = nullptr;
#ifdef _WIN32
        HANDLE h = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD) sizeof (Ring), L"Local\\JFVIZ_PADBUS_1");
        if (h) p = MapViewOfFile (h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof (Ring));   /* the handle stays open: the mapping lives with the process */
#else
        int fd = shm_open ("/jfviz_padbus_1", O_CREAT | O_RDWR, 0600);
        if (fd >= 0)
        {
            struct stat st {};
            if (fstat (fd, &st) == 0 && st.st_size < (off_t) sizeof (Ring)) (void) ftruncate (fd, (off_t) sizeof (Ring));
            void* m = mmap (nullptr, sizeof (Ring), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            close (fd);
            if (m != MAP_FAILED) p = m;
        }
#endif
        if (p)
        {
            ring = static_cast<Ring*> (p);   /* new mappings are zero-filled: a valid empty ring */
            isShared = true;
        }
        else ring = &local;
    });
}

bool shared() { attach(); return isShared; }

void send (int ch, int note, float vel)
{
    attach();
    uint64_t n = ring->next.fetch_add (1, std::memory_order_acq_rel);
    Slot& s = ring->s[n % N];
    s.seq.store (0, std::memory_order_relaxed);
    s.ch = ch; s.note = note; s.vel = vel;
    s.seq.store (n + 1, std::memory_order_release);
}

int Reader::read (PadNote* out, int max)
{
    attach();
    uint64_t end = ring->next.load (std::memory_order_acquire);
    if (! started) { started = true; pos = end; return 0; }
    if (end < pos) pos = end;            /* the ring was recreated */
    if (end - pos > (uint64_t) N) pos = end - N;
    int k = 0;
    while (pos < end && k < max)
    {
        const Slot& s = ring->s[pos % N];
        if (s.seq.load (std::memory_order_acquire) != pos + 1) break;   /* not written yet */
        out[k++] = { s.ch, s.note, s.vel };
        if (s.seq.load (std::memory_order_acquire) != pos + 1) k--;     /* overwritten while reading */
        pos++;
    }
    return k;
}
} // namespace padbus
} // namespace jv
