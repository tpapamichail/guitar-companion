#pragma once

/** Value types compare their float members exactly, like Swift's synthesized
    Equatable. These macros silence clang/gcc's -Wfloat-equal around such
    defaulted comparisons (MSVC has no equivalent warning). */
#if defined(__clang__)
    #define GC_BEGIN_EXACT_FLOAT_COMPARE _Pragma ("clang diagnostic push") _Pragma ("clang diagnostic ignored \"-Wfloat-equal\"")
    #define GC_END_EXACT_FLOAT_COMPARE _Pragma ("clang diagnostic pop")
#elif defined(__GNUC__)
    #define GC_BEGIN_EXACT_FLOAT_COMPARE _Pragma ("GCC diagnostic push") _Pragma ("GCC diagnostic ignored \"-Wfloat-equal\"")
    #define GC_END_EXACT_FLOAT_COMPARE _Pragma ("GCC diagnostic pop")
#else
    #define GC_BEGIN_EXACT_FLOAT_COMPARE
    #define GC_END_EXACT_FLOAT_COMPARE
#endif
