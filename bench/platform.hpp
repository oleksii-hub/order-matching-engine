#pragma once

namespace ome::bench {

[[nodiscard]] bool pin_current_thread(unsigned int processor) noexcept;
[[nodiscard]] bool raise_priority() noexcept;

} // namespace ome::bench
