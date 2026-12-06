// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cerrno>
#include <cstdlib>

namespace
{
thread_local bool countAllocations = false;
thread_local size_t allocations = 0;
}

#if defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define PTM_ADDRESS_SANITIZED 1
#  endif
#endif

// Interpose the glibc allocator so Qt and C++ allocations count too.
// Sanitized executables leave allocator interception to ASan.
#if defined(__GLIBC__) && !defined(__SANITIZE_ADDRESS__) && !defined(PTM_ADDRESS_SANITIZED)
#define PTM_COUNT_ALLOCATIONS 1
extern "C" {
void *__libc_malloc(size_t) noexcept;
void *__libc_calloc(size_t, size_t) noexcept;
void *__libc_realloc(void *, size_t) noexcept;
void *__libc_memalign(size_t, size_t) noexcept;

void *malloc(size_t size) noexcept
{
    allocations += countAllocations;
    return __libc_malloc(size);
}

void *calloc(size_t count, size_t size) noexcept
{
    allocations += countAllocations;
    return __libc_calloc(count, size);
}

void *realloc(void *ptr, size_t size) noexcept
{
    allocations += countAllocations;
    return __libc_realloc(ptr, size);
}

void *aligned_alloc(size_t alignment, size_t size) noexcept
{
    allocations += countAllocations;
    return __libc_memalign(alignment, size);
}

void *memalign(size_t alignment, size_t size) noexcept
{
    allocations += countAllocations;
    return __libc_memalign(alignment, size);
}

int posix_memalign(void **ptr, size_t alignment, size_t size) noexcept
{
    if (alignment % sizeof(void *) || alignment == 0 || (alignment & (alignment - 1))) {
        return EINVAL;
    }
    allocations += countAllocations;
    const int previousError = errno;
    auto *aligned = __libc_memalign(alignment, size);
    errno = previousError;
    if (!aligned) {
        return ENOMEM;
    }
    *ptr = aligned;
    return 0;
}
}
#endif
