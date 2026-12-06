// ok no namespace fl
#pragma once

// IWYU pragma: private

// TI Arm Clang's C library defines uint32_t as unsigned int and int32_t as
// int (the shared ARM header uses long). A typedef must match it exactly.
namespace fl {
    typedef short i16;
    typedef unsigned short u16;
    typedef int i32;
    typedef unsigned int u32;
    typedef long long i64;
    typedef unsigned long long u64;
    typedef unsigned int size;
    typedef unsigned int uptr;
    typedef int iptr;
    typedef int ptrdiff;
}
