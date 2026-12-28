#include "platform.hpp"

#if defined(_WIN32)
#include <windows.h>
#else
#include <sched.h>
#include <sys/resource.h>
#endif

namespace ome::bench {

#if defined(_WIN32)

bool pin_current_thread(unsigned int processor) noexcept {
    return SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << processor) != 0;
}

bool raise_priority() noexcept {
    return SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS) != 0 &&
           SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST) != 0;
}

#else

bool pin_current_thread(unsigned int processor) noexcept {
    cpu_set_t processors{};
    CPU_SET(processor, &processors);
    return sched_setaffinity(0, sizeof(processors), &processors) == 0;
}

bool raise_priority() noexcept {
    constexpr int high_priority = -10;
    return setpriority(PRIO_PROCESS, 0, high_priority) == 0;
}

#endif

} // namespace ome::bench
