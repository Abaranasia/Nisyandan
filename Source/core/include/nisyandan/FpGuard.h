#pragma once

// Core maths needs IEEE semantics: NaN/inf handling and the bit-exact guarantees break under fast-math, and fused
// multiply-add changes results between builds. Included by every public header with floating-point maths, so any
// translation unit that would compile that maths unsafely fails instead. MSVC defines _M_FP_FAST / _M_FP_CONTRACT for
// /fp:fast and /fp:contract; GCC and Clang define __FAST_MATH__ / __FINITE_MATH_ONLY__.
#if defined(_M_FP_FAST) || defined(_M_FP_CONTRACT) || defined(__FAST_MATH__) || \
    (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__ == 1)
#error "NISYANDAN_FP_GUARD: do not build Nisyandan core code with /fp:fast, /fp:contract or -ffast-math"
#endif

// MSVC cl before Visual Studio 2022 contracts multiply-add under the default /fp:precise (clang-cl is not affected).
#if defined(_MSC_VER) && !defined(__clang__) && _MSC_VER < 1930
#error "NISYANDAN_FP_GUARD: Visual Studio 2022 or newer is required (older MSVC contracts floating-point maths)"
#endif
