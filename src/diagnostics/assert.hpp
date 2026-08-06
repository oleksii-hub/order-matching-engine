#ifndef ORDER_MATCHING_ENGINE_ASSERT_HPP
#define ORDER_MATCHING_ENGINE_ASSERT_HPP

#include <cstdio>
#include <cstdlib>

// ---- One switch controls the whole mechanism -------------------------------
//
// Precedence, strongest first:
//   OME_DISABLE_ASSERTS  -- explicitly off, whatever else is set
//   OME_FORCE_ASSERTS    -- explicitly on, even where NDEBUG is defined
//   NDEBUG               -- off by default in an optimised build
//   (otherwise)          -- on
//
#if defined(OME_DISABLE_ASSERTS) && defined(OME_FORCE_ASSERTS)
  #error "OME_DISABLE_ASSERTS and OME_FORCE_ASSERTS are mutually exclusive"
#endif

#if defined(OME_DISABLE_ASSERTS)
  #define OME_ASSERTS_ENABLED 0
#elif defined(OME_FORCE_ASSERTS)
  #define OME_ASSERTS_ENABLED 1
#elif defined(NDEBUG)
  #define OME_ASSERTS_ENABLED 0
#else
  #define OME_ASSERTS_ENABLED 1
#endif

namespace ome::detail {

[[noreturn]] inline void assert_fail(const char* expr,
                                     const char* msg,
                                     const char* file,
                                     int         line,
                                     const char* func) noexcept {
    std::fprintf(stderr,
                 "OME_ASSERT failed\n"
                 "  expr : %s\n"
                 "  msg  : %s\n"
                 "  where: %s:%d\n"
                 "  func : %s\n",
                 expr, (msg ? msg : "-"), file, line, func);
    std::abort();
}

} // namespace ome::detail

#if OME_ASSERTS_ENABLED

#define OME_ASSERT_MSG(cond, msg)                                              \
      ((cond) ? (void)0                                                        \
              : ::ome::detail::assert_fail(#cond, (msg),                       \
                                           __FILE__, __LINE__, __func__))

#define OME_ASSERT(cond) OME_ASSERT_MSG((cond), nullptr)

#else

// Release: don't *evaluate*, but keep `cond` compiled so a stale assert
// (e.g. one referencing a renamed variable) still fails the build.
#define OME_ASSERT_MSG(cond, msg) ((void)sizeof((cond) ? 1 : 0))
#define OME_ASSERT(cond)          ((void)sizeof((cond) ? 1 : 0))

#endif

#endif // ORDER_MATCHING_ENGINE_ASSERT_HPP