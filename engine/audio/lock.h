#pragma once
// Sperre zwischen Spielfaden und Tonfaden. Bewusst CRITICAL_SECTION: SRW-Sperren gibt es erst ab Vista, und
// std::mutex der v141-Laufzeit ist auf XP nicht verlässlich. Übernommen aus re-gruntz engine/audio/lock.h
// (derselbe Autor).
#ifdef _WIN32
#include <windows.h>
#else
#include <mutex>
#endif

namespace silver {

#ifdef _WIN32
class CriticalSection {
public:
    CriticalSection() { InitializeCriticalSection(&cs_); }
    ~CriticalSection() { DeleteCriticalSection(&cs_); }
    CriticalSection(const CriticalSection&) = delete;
    CriticalSection& operator=(const CriticalSection&) = delete;

    void lock() { EnterCriticalSection(&cs_); }
    void unlock() { LeaveCriticalSection(&cs_); }

private:
    CRITICAL_SECTION cs_;
};
#else
// Außerhalb von Windows gibt es die XP-Einschränkung nicht: std::mutex.
class CriticalSection {
public:
    void lock() { mutex_.lock(); }
    void unlock() { mutex_.unlock(); }

private:
    std::mutex mutex_;
};
#endif

class ScopedLock {
public:
    explicit ScopedLock(CriticalSection& cs) : cs_(cs) { cs_.lock(); }
    ~ScopedLock() { cs_.unlock(); }
    ScopedLock(const ScopedLock&) = delete;
    ScopedLock& operator=(const ScopedLock&) = delete;

private:
    CriticalSection& cs_;
};

}  // namespace silver
