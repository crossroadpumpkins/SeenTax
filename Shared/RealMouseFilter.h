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

    // One event of the real mouse or trackpad; a move or a wheel turn has no button.
    struct RealMouseEvent
    {
        std::optional<MouseButton> button;
        bool pressed = false; // the button went down, not up
    };

    // Which events of the real mouse and trackpad to drop while the hand drives the cursor (RealMouseBlocker in the
    // Engine). A button's release goes the way its press went: if a press got through and its release didn't,
    // Windows would think the button is still down, and every move of the hand would drag.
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
