// CvBus.hpp - shared-memory bus between Maquina CV Tools plugins (writers) and the
// ES Out plugin (reader). POSIX shm, so it works between plugin processes too
// (Zynthian runs each LV2 plugin in its own jalv process, DAWs may sandbox).
//
// Real-time rules: open()/close()/registerWriter() allocate and make syscalls,
// call them off the audio thread. Everything else is lock-free atomics only.
//
// A zero-filled segment is a valid empty bus, so whoever creates it first needs
// no initialisation step (no init race). The layout version guards mismatches.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvSockets.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include <cerrno>
#include <csignal>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace maquina::cv {

constexpr uint32_t kBusMagic = 0x4d435642u; // "MCVB"
constexpr uint32_t kBusVersion = 1;
constexpr int kMaxWriters = 64;
constexpr int kWriterNameLen = 32;
// A slot not refreshed for this many reader ticks is stale: its output falls back
// to 0 V / gate off (plugin removed, bypassed or its host stopped). Every ES Out
// instance ticks once per block, so with 4 instances at 128 frames / 48 kHz this
// is about 170 ms; with one instance about 680 ms.
constexpr uint32_t kStaleBlocks = 256;

static_assert(std::atomic<uint32_t>::is_always_lock_free, "shm atomics must be lock-free");
static_assert(std::atomic<uint64_t>::is_always_lock_free, "shm atomics must be lock-free");

struct BusSlot {
    std::atomic<uint32_t> value;  // float bits: volts (CV sockets) or 0/1 (gate sockets)
    std::atomic<uint32_t> writer; // writer id + 1, 0 = none
    std::atomic<uint32_t> stamp;  // reader block counter when last written
    std::atomic<uint32_t> flags;  // kSlotSmooth: ES Out ramps to the value across a block
};

// Value is a slow modulation (LFO, chaos): ES Out ramps to it across the block.
// Without it the value steps at once (pitch, gates, triggers).
constexpr uint32_t kSlotSmooth = 1u;

struct BusWriter {
    std::atomic<uint32_t> inUse;     // 0 free, 1 taken
    std::atomic<uint32_t> pid;       // owning process (to free ids of crashed processes)
    std::atomic<uint32_t> heartbeat; // reader block counter when last active
    std::atomic<uint32_t> conflicts; // count of writes that took a socket from another writer
    std::atomic<uint32_t> nameSeq;   // even = name stable (seqlock)
    char name[kWriterNameLen];
};

struct BusLayout {
    std::atomic<uint32_t> magic;
    std::atomic<uint32_t> version;
    std::atomic<uint32_t> readerBlock; // ticks: advanced once per block by every ES Out instance
    std::atomic<uint32_t> pad;
    BusSlot slots[kNumSockets];
    BusWriter writers[kMaxWriters];
};

class CvBus {
public:
    CvBus() = default;
    CvBus(const CvBus &) = delete;
    CvBus &operator=(const CvBus &) = delete;
    ~CvBus() { close(); }

    // MAQUINA_CV_BUS=/name: another bus (tests, screenshots), never the rack's
    static const char *defaultName()
    {
        const char *e = std::getenv("MAQUINA_CV_BUS");
        return e && e[0] == '/' ? e : "/maquina-cv";
    }

    // Open or create the bus. Not real-time safe.
    bool open(const char *name = defaultName())
    {
        close();
        const mode_t old = umask(0);
        const int fd = shm_open(name, O_CREAT | O_RDWR, 0666);
        umask(old);
        if (fd < 0) return false;
        struct stat st{};
        if (fstat(fd, &st) != 0 || (st.st_size < off_t(sizeof(BusLayout)) && ftruncate(fd, sizeof(BusLayout)) != 0)) {
            ::close(fd);
            return false;
        }
        void *p = mmap(nullptr, sizeof(BusLayout), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        ::close(fd);
        if (p == MAP_FAILED) return false;
        fBus = static_cast<BusLayout *>(p);

        uint32_t expected = 0;
        if (fBus->magic.compare_exchange_strong(expected, kBusMagic))
            fBus->version.store(kBusVersion);
        else if (expected != kBusMagic || fBus->version.load() != kBusVersion) {
            close(); // another layout (old plugin version still running)
            return false;
        }
        return true;
    }

    void close()
    {
        if (fBus) {
            unregisterWriter();
            munmap(fBus, sizeof(BusLayout));
            fBus = nullptr;
        }
    }

    bool isOpen() const { return fBus != nullptr; }

    // --- writer side (CV plugins) -----------------------------------------

    // Take a writer id with a display name ("LFO 1"). Not real-time safe.
    // noinline: GCC's -Wstringop-overflow otherwise flags the atomics in the
    // mapped segment as writes to address zero after inlining (false positive).
    __attribute__((noinline)) bool registerWriter(const std::string &name)
    {
        if (!fBus) return false;
        if (fWriter < 0)
            for (int i = 0; i < kMaxWriters; ++i) {
                BusWriter &w = fBus->writers[i];
                const uint32_t me = uint32_t(getpid());
                uint32_t free = 0;
                if (w.inUse.compare_exchange_strong(free, 1u)) {
                    w.pid.store(me);
                    fWriter = i;
                    break;
                }
                // Take over an id whose process is gone (crashed or killed without
                // unregistering). Never one of a live process, even if it is quiet
                // (bypassed plugin): whoever swaps the pid first owns it.
                uint32_t owner = w.pid.load();
                if (owner != 0 && owner != me && kill(pid_t(owner), 0) != 0 && errno == ESRCH
                    && w.pid.compare_exchange_strong(owner, me)) {
                    fWriter = i;
                    break;
                }
            }
        if (fWriter < 0) return false;
        setWriterName(name);
        BusWriter &w = fBus->writers[fWriter];
        w.heartbeat.store(fBus->readerBlock.load());
        w.conflicts.store(0);
        return true;
    }

    void unregisterWriter()
    {
        if (!fBus || fWriter < 0) return;
        for (auto &s : fBus->slots) {
            uint32_t mine = uint32_t(fWriter) + 1;
            s.writer.compare_exchange_strong(mine, 0u);
        }
        fBus->writers[fWriter].inUse.store(0);
        fWriter = -1;
    }

    void setWriterName(const std::string &name)
    {
        if (!fBus || fWriter < 0) return;
        BusWriter &w = fBus->writers[fWriter];
        w.nameSeq.fetch_add(1, std::memory_order_acq_rel);
        std::memset(w.name, 0, sizeof w.name);
        std::strncpy(w.name, name.c_str(), kWriterNameLen - 1);
        w.nameSeq.fetch_add(1, std::memory_order_release);
    }

    int writerId() const { return fWriter; }

    // Write a value to a socket (real-time safe). Volts for CV, 0/1 for gates.
    // smooth = ramp to it across the block (modulation), else step (pitch, gates).
    void write(int socket, float value, bool smooth = false)
    {
        if (!fBus || fWriter < 0 || socket <= kSocketOff || socket >= kNumSockets) return;
        BusSlot &s = fBus->slots[socket];
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof bits);
        const uint32_t me = uint32_t(fWriter) + 1;
        const uint32_t prev = s.writer.exchange(me, std::memory_order_acq_rel);
        if (prev != 0 && prev != me && isSlotLive(s))
            fBus->writers[fWriter].conflicts.fetch_add(1, std::memory_order_relaxed);
        s.flags.store(smooth ? kSlotSmooth : 0u, std::memory_order_relaxed);
        s.value.store(bits, std::memory_order_release);
        s.stamp.store(fBus->readerBlock.load(std::memory_order_acquire), std::memory_order_release);
    }

    // Let go of a socket this writer was using (Output changed): its output falls
    // back to 0 V / gate off at once instead of after the stale time. Real-time safe.
    void release(int socket)
    {
        if (!fBus || fWriter < 0 || socket <= kSocketOff || socket >= kNumSockets) return;
        uint32_t mine = uint32_t(fWriter) + 1;
        fBus->slots[socket].writer.compare_exchange_strong(mine, 0u, std::memory_order_acq_rel);
    }

    // Call once per block from each writer (real-time safe).
    void heartbeat()
    {
        if (fBus && fWriter >= 0)
            fBus->writers[fWriter].heartbeat.store(fBus->readerBlock.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

    // Writes by this plugin that took a socket another live plugin was using.
    uint32_t conflicts() const { return fBus && fWriter >= 0 ? fBus->writers[fWriter].conflicts.load() : 0; }

    // --- reader side (ES Out) ---------------------------------------------

    // Advance the tick counter, once per block from every ES Out instance. Real-time safe.
    void tick()
    {
        if (fBus) fBus->readerBlock.fetch_add(1, std::memory_order_acq_rel);
    }

    // Current value of a socket, or `fallback` when nobody wrote it recently.
    float read(int socket, float fallback = 0.f) const
    {
        if (!fBus || socket <= kSocketOff || socket >= kNumSockets) return fallback;
        const BusSlot &s = fBus->slots[socket];
        if (s.writer.load(std::memory_order_acquire) == 0 || !isSlotLive(s)) return fallback;
        const uint32_t bits = s.value.load(std::memory_order_acquire);
        float v;
        std::memcpy(&v, &bits, sizeof v);
        return v;
    }

    // Value and smooth flag; false (and v = fallback) when nobody wrote it recently.
    bool readSlot(int socket, float &v, bool &smooth, float fallback = 0.f) const
    {
        v = fallback;
        smooth = false;
        if (!fBus || socket <= kSocketOff || socket >= kNumSockets) return false;
        const BusSlot &s = fBus->slots[socket];
        if (s.writer.load(std::memory_order_acquire) == 0 || !isSlotLive(s)) return false;
        const uint32_t bits = s.value.load(std::memory_order_acquire);
        std::memcpy(&v, &bits, sizeof v);
        smooth = (s.flags.load(std::memory_order_relaxed) & kSlotSmooth) != 0;
        return true;
    }

    // --- menu side (plugin UIs, parameter labels) -------------------------

    // Name of the plugin currently writing a socket ("" if free). Not for the audio thread.
    std::string ownerName(int socket) const
    {
        if (!fBus || socket <= kSocketOff || socket >= kNumSockets) return {};
        const BusSlot &s = fBus->slots[socket];
        const uint32_t w = s.writer.load();
        if (w == 0 || w > kMaxWriters || !isSlotLive(s)) return {};
        const BusWriter &bw = fBus->writers[w - 1];
        char buf[kWriterNameLen];
        for (int tries = 0; tries < 8; ++tries) {
            const uint32_t a = bw.nameSeq.load(std::memory_order_acquire);
            if (a & 1u) continue;
            std::memcpy(buf, bw.name, sizeof buf);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (bw.nameSeq.load(std::memory_order_relaxed) == a) {
                buf[kWriterNameLen - 1] = 0;
                return buf;
            }
        }
        return "?";
    }

    // For tests and the hub fallback.
    BusLayout *layout() { return fBus; }

private:
    bool isSlotLive(const BusSlot &s) const
    {
        return fBus->readerBlock.load(std::memory_order_relaxed) - s.stamp.load(std::memory_order_relaxed) <= kStaleBlocks;
    }

    BusLayout *fBus = nullptr;
    int fWriter = -1;
};

} // namespace maquina::cv
