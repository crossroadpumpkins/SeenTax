#pragma once

#include <utility>

namespace seentax
{
    // Stops the controls' change events from sending Engine state straight back.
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
