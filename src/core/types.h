#pragma once

#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <cstdio>

using u8  = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;

using i8  = int8_t;
using i16 = int16_t;
using i32 = int32_t;
using i64 = int64_t;

using f32 = float;
using f64 = double;

// Fatia de texto imutavel sem alocacao (zero-copy)
struct Str {
    const char* data = nullptr;
    size_t len = 0;
};

inline Str str_lit(const char* s) {
    return Str{ s, s ? std::strlen(s) : 0 };
}

inline bool str_eq(Str a, Str b) {
    if (a.len != b.len) return false;
    if (a.len == 0) return true;
    return std::memcmp(a.data, b.data, a.len) == 0;
}

inline bool str_eq_lit(Str a, const char* lit) {
    return str_eq(a, str_lit(lit));
}

// Alocador linear (Arena) estilo C: rapido, sem fragmentacao e deterministico
struct Arena {
    u8* base = nullptr;
    size_t capacity = 0;
    size_t offset = 0;
};

inline Arena arena_create(size_t capacity_bytes) {
    Arena a{};
    a.base = static_cast<u8*>(std::malloc(capacity_bytes));
    a.capacity = a.base ? capacity_bytes : 0;
    a.offset = 0;
    return a;
}

inline void arena_destroy(Arena* a) {
    if (a && a->base) {
        std::free(a->base);
        a->base = nullptr;
        a->capacity = 0;
        a->offset = 0;
    }
}

inline void arena_reset(Arena* a) {
    if (a) a->offset = 0;
}

inline void* arena_alloc(Arena* a, size_t size, size_t align = 8) {
    if (!a || !a->base) return nullptr;
    size_t mask = align - 1;
    size_t aligned = (a->offset + mask) & ~mask;
    if (aligned + size > a->capacity) return nullptr;
    void* ptr = a->base + aligned;
    std::memset(ptr, 0, size);
    a->offset = aligned + size;
    return ptr;
}

template <typename T>
inline T* arena_push_array(Arena* a, size_t count) {
    return static_cast<T*>(arena_alloc(a, sizeof(T) * count, alignof(T)));
}

// Le um arquivo inteiro para dentro da Arena (adiciona '\0' extra no final)
inline Str file_read_all(Arena* a, const char* path) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return Str{};

    std::fseek(f, 0, SEEK_END);
    long fsize = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);

    if (fsize < 0) {
        std::fclose(f);
        return Str{};
    }

    size_t len = static_cast<size_t>(fsize);
    char* buf = static_cast<char*>(arena_alloc(a, len + 1, 1));
    if (!buf) {
        std::fclose(f);
        return Str{};
    }

    size_t read_bytes = std::fread(buf, 1, len, f);
    std::fclose(f);
    buf[read_bytes] = '\0';
    return Str{ buf, read_bytes };
}

// Escreve um buffer inteiro em arquivo
inline bool file_write_all(const char* path, const char* data, size_t len) {
    if (!path || (!data && len > 0)) return false;
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    size_t written = len > 0 ? std::fwrite(data, 1, len, f) : 0;
    std::fclose(f);
    return written == len;
}