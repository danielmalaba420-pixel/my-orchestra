// Lien entre « My Orchestra KEYS » (dans le slot MIDI FX de la piste) et « My Orchestra » (effet audio
// de la même piste). KEYS voit les touches jouées et les dépose dans une petite mémoire partagée ;
// My Orchestra les lit à chaque bloc. Rien ne passe par le réseau : tout reste dans l'ordinateur.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cstdio>
#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #define MO_HAS_WINSHM 1
#elif defined(__APPLE__) || defined(__linux__)
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <fcntl.h>
 #include <unistd.h>
 #define MO_HAS_SHM 1
#endif

namespace mokeys
{
struct Event { int32_t offset; int16_t note; uint8_t vel; uint8_t on; };

struct Shared
{
    std::atomic<uint32_t> magic;
    std::atomic<uint32_t> writeIdx;
    std::atomic<uint64_t> heartbeat;   // compteur de blocs de KEYS (pour savoir s'il est branché)
    Event ev[1024];
};

class Link
{
public:
    ~Link() { close(); }

    // channel : 0..3 (A, B, C, D) — pour plusieurs pistes de cordes dans le même projet
    bool open (int channel)
    {
        if (shared != nullptr && channel == chan) return true;
        close();
        chan = channel;
#if MO_HAS_SHM
        char name[32]; std::snprintf (name, sizeof (name), "/dnva.myorch.%c", 'A' + (char) channel);
        const int fd = shm_open (name, O_CREAT | O_RDWR, 0666);
        if (fd < 0) return false;
        struct stat st {};
        if (fstat (fd, &st) == 0 && st.st_size < (off_t) sizeof (Shared)) (void) ftruncate (fd, (off_t) sizeof (Shared));
        void* p = mmap (nullptr, sizeof (Shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        ::close (fd);
        if (p == MAP_FAILED) return false;
        shared = static_cast<Shared*> (p);
#elif MO_HAS_WINSHM
        char name[40]; std::snprintf (name, sizeof (name), "Local\\dnva.myorch.%c", 'A' + (char) channel);
        mapping = CreateFileMappingA (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, (DWORD) sizeof (Shared), name);
        if (mapping == nullptr) return false;
        void* p = MapViewOfFile (mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof (Shared));
        if (p == nullptr) { CloseHandle (mapping); mapping = nullptr; return false; }
        shared = static_cast<Shared*> (p);
#else
        static Shared local[4] {};
        shared = &local[channel & 3];
#endif
        if (shared->magic.load() != 0x4D594F52u) { shared->writeIdx.store (0); shared->magic.store (0x4D594F52u); }
        readIdx = shared->writeIdx.load (std::memory_order_acquire);
        return true;
    }

    void close()
    {
#if MO_HAS_SHM
        if (shared != nullptr) munmap (shared, sizeof (Shared));
#elif MO_HAS_WINSHM
        if (shared != nullptr) UnmapViewOfFile (shared);
        if (mapping != nullptr) CloseHandle (mapping);
        mapping = nullptr;
#endif
        shared = nullptr;
    }

    // côté KEYS
    void push (int offset, int note, int vel, bool on)
    {
        if (shared == nullptr) return;
        const uint32_t w = shared->writeIdx.load (std::memory_order_relaxed);
        auto& e = shared->ev[w & 1023u];
        e.offset = offset; e.note = (int16_t) note; e.vel = (uint8_t) vel; e.on = on ? 1 : 0;
        shared->writeIdx.store (w + 1, std::memory_order_release);
    }
    void beat() { if (shared != nullptr) shared->heartbeat.fetch_add (1, std::memory_order_relaxed); }

    // côté My Orchestra : récupère les touches arrivées depuis le dernier bloc
    template <typename Fn> void pull (Fn&& fn)
    {
        if (shared == nullptr) return;
        const uint32_t w = shared->writeIdx.load (std::memory_order_acquire);
        if (w - readIdx > 1024u) readIdx = w - 1024u;
        while (readIdx != w) { const Event e = shared->ev[readIdx & 1023u]; ++readIdx; fn (e); }
    }
    uint64_t heartbeat() const { return shared != nullptr ? shared->heartbeat.load (std::memory_order_relaxed) : 0; }

private:
    Shared* shared = nullptr;
#if MO_HAS_WINSHM
    HANDLE mapping = nullptr;
#endif
    int chan = -1;
    uint32_t readIdx = 0;
};
} // namespace mokeys
