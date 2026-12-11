#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace seentax
{
    // A keyboard shortcut, saved as text such as "Ctrl+Alt+H" so settings.json stays readable.
    // The key is a Windows virtual-key code, but only ones whose values are fixed and plain: 'A' to 'Z' and
    // '0' to '9' are their own characters, and F1 to F12 are 0x70 to 0x7B. So nothing here needs Windows.
    struct Shortcut
    {
        static constexpr std::uint8_t kCtrl = 1;
        static constexpr std::uint8_t kAlt = 2;
        static constexpr std::uint8_t kShift = 4;

        std::uint8_t modifiers = 0;
        std::uint8_t key = 0;

        bool operator==(const Shortcut&) const = default;
    };

    inline constexpr std::uint8_t kKeyF1 = 0x70;
    inline constexpr std::uint8_t kKeyF12 = 0x7B;

    inline constexpr Shortcut kDefaultTrackingShortcut{ Shortcut::kCtrl | Shortcut::kAlt, 'H' };

    constexpr bool IsShortcutKey(std::uint32_t key)
    {
        return (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') || (key >= kKeyF1 && key <= kKeyF12);
    }

    // Ctrl or Alt is needed: a letter with only Shift would take that key from every app's typing. The
    // Windows key isn't offered, since Windows keeps most of its shortcuts for itself.
    constexpr bool Usable(const Shortcut& shortcut)
    {
        return (shortcut.modifiers & (Shortcut::kCtrl | Shortcut::kAlt)) != 0 && IsShortcutKey(shortcut.key);
    }

    inline std::wstring KeyName(std::uint8_t key)
    {
        if (key >= kKeyF1 && key <= kKeyF12)
        {
            return L"F" + std::to_wstring(key - kKeyF1 + 1);
        }
        return std::wstring(1, static_cast<wchar_t>(key));
    }

    inline std::wstring ToText(const Shortcut& shortcut)
    {
        std::wstring text;
        if (shortcut.modifiers & Shortcut::kCtrl)
        {
            text += L"Ctrl+";
        }
        if (shortcut.modifiers & Shortcut::kAlt)
        {
            text += L"Alt+";
        }
        if (shortcut.modifiers & Shortcut::kShift)
        {
            text += L"Shift+";
        }
        return text + KeyName(shortcut.key);
    }

    inline std::optional<std::uint8_t> KeyFromName(std::wstring_view name)
    {
        if (name.size() == 1 && IsShortcutKey(name[0]))
        {
            return static_cast<std::uint8_t>(name[0]);
        }
        if (name.size() >= 2 && name.size() <= 3 && name[0] == L'F')
        {
            int number = 0;
            for (const auto digit : name.substr(1))
            {
                if (digit < L'0' || digit > L'9')
                {
                    return std::nullopt;
                }
                number = number * 10 + (digit - L'0');
            }
            if (number >= 1 && number <= kKeyF12 - kKeyF1 + 1)
            {
                return static_cast<std::uint8_t>(kKeyF1 + number - 1);
            }
        }
        return std::nullopt;
    }

    // Nullopt for text that isn't a usable shortcut, such as a hand-edited settings.json.
    inline std::optional<Shortcut> ShortcutFromText(std::wstring_view text)
    {
        Shortcut shortcut;
        while (true)
        {
            const auto plus = text.find(L'+');
            if (plus == std::wstring_view::npos)
            {
                break;
            }
            const auto part = text.substr(0, plus);
            if (part == L"Ctrl")
            {
                shortcut.modifiers |= Shortcut::kCtrl;
            }
            else if (part == L"Alt")
            {
                shortcut.modifiers |= Shortcut::kAlt;
            }
            else if (part == L"Shift")
            {
                shortcut.modifiers |= Shortcut::kShift;
            }
            else
            {
                return std::nullopt;
            }
            text.remove_prefix(plus + 1);
        }
        const auto key = KeyFromName(text);
        if (!key)
        {
            return std::nullopt;
        }
        shortcut.key = *key;
        return Usable(shortcut) ? std::optional(shortcut) : std::nullopt;
    }

    inline Shortcut ShortcutOrDefault(std::wstring_view text)
    {
        return ShortcutFromText(text).value_or(kDefaultTrackingShortcut);
    }
}
