#pragma once
// Besitzender COM-Zeiger für DirectSound (das SDK 7.1A hat noch kein Microsoft::WRL::ComPtr).
// Übernommen aus re-gruntz engine/audio/com_ptr.h (derselbe Autor).
#include <utility>

namespace silver {

template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    explicit ComPtr(T* p) : p_(p) {}
    ComPtr(const ComPtr& o) : p_(o.p_) {
        if (p_) p_->AddRef();
    }
    ComPtr(ComPtr&& o) noexcept : p_(std::exchange(o.p_, nullptr)) {}
    ~ComPtr() { reset(); }

    ComPtr& operator=(ComPtr o) noexcept {
        std::swap(p_, o.p_);
        return *this;
    }

    void reset() {
        if (p_) p_->Release();
        p_ = nullptr;
    }

    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }

    // Für Erzeugerfunktionen mit T** als Ausgabe.
    T** put() {
        reset();
        return &p_;
    }

private:
    T* p_ = nullptr;
};

}  // namespace silver
