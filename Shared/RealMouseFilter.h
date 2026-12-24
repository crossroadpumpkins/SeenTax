#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace seentax
{
    enum class MouseButton : std::uint8_t
    {
        Left,
        Right,
        Middle,
        X1,
        X2,
    };

    inline constexpr std::size_t kMouseButtonCount = 5;

    struct RealMouseEvent
    {
        std::optional<MouseButton> button;
        bool pressed = false;
    };

    // A release follows its press, or Windows thinks the button is down and every move drags.
    class RealMouseFilter
    {
    public:
        bool Drop(const RealMouseEvent& event, bool blocking)
        {
            if (!event.button)
            {
                return blocking;
            }
            bool& pressDropped = m_pressDropped[static_cast<std::size_t>(*event.button)];
            if (event.pressed)
            {
                pressDropped = blocking;
                return blocking;
            }
            return std::exchange(pressDropped, false);
        }

        // A dropped press whose release hasn't come yet: that release has to be dropped too.
        bool WaitingForRelease() const
        {
            return std::ranges::any_of(m_pressDropped, [](bool dropped) { return dropped; });
        }

    private:
        std::array<bool, kMouseButtonCount> m_pressDropped{};
    };
}
