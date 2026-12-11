#pragma once

#include <utility>

namespace seentax
{
    // Marks that controls are being set from the Engine's state, so their change events don't send the same
    // values straight back. Both windows of the Control Panel use it around their ApplySettings.
    class Applying
    {
    public:
        explicit Applying(bool& flag) : m_flag(flag), m_was(std::exchange(flag, true)) {}
        ~Applying() { m_flag = m_was; }
        Applying(const Applying&) = delete;
        Applying& operator=(const Applying&) = delete;

    private:
        bool& m_flag;
        bool m_was;
    };
}
