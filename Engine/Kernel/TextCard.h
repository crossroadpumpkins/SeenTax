#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>

#include "WindowsHeaders.h"

#include <d2d1.h>
#include <dwrite.h>
#include <winrt/base.h>

namespace seentax
{
    struct WindowDeleter
    {
        void operator()(HWND window) const { DestroyWindow(window); }
    };

    using UniqueWindow = std::unique_ptr<std::remove_pointer_t<HWND>, WindowDeleter>;

    // A window on top of everything that never takes the focus or a click: layered with WS_EX_TRANSPARENT,
    // so clicks go to the window underneath, and a tool window, so it's not in the taskbar or Alt+Tab.
    // `black` paints it black, for dimming the screen. `owner` (or nullptr) is a window it stays above.
    UniqueWindow CreateOverlayWindow(HWND owner, bool black);

    struct CardColor
    {
        std::uint32_t rgb = 0; // 0xRRGGBB
        float alpha = 1.0f;

        bool operator==(const CardColor&) const = default;
    };

    struct CardColors
    {
        CardColor background;
        CardColor border;
        CardColor text;

        bool operator==(const CardColors&) const = default;
    };

    // Like a Windows tooltip in the light or dark app theme, or the high-contrast colors while that's on.
    CardColors CurrentCardColors();

    // One line of text on a rounded card, in an overlay window. Drawn with Direct2D and DirectWrite into a
    // bitmap with per-pixel alpha (UpdateLayeredWindow), so the corners are smooth and the rest of the window
    // is see-through. Main thread only; sizes are in DIPs (1/96 inch) unless they say pixels.
    class TextCard
    {
    public:
        struct Style
        {
            const wchar_t* fontFamily = L"Segoe UI Variable Text";
            float fontSize = 12.0f;
            DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL;
            float paddingX = 8.0f;
            float paddingY = 4.0f;
            float cornerRadius = 4.0f;
        };

        TextCard(const Style& style, HWND owner);
        ~TextCard();
        TextCard(const TextCard&) = delete;
        TextCard& operator=(const TextCard&) = delete;

        // Draws the card for a monitor with this DPI, unless it already shows exactly this. The size is in pixels.
        SIZE Draw(std::wstring_view text, UINT dpi, const CardColors& colors);

        // Puts the drawn card on the screen, or moves it; opacity 0 to 255. Does nothing if nothing changed.
        void Show(POINT topLeft, BYTE opacity);
        void Hide();
        bool Shown() const { return m_shown; }

    private:
        void UseBitmapOfSize(SIZE pixels);
        void Render(IDWriteTextLayout& layout, const DWRITE_TEXT_METRICS& metrics);

        const Style m_style;
        UniqueWindow m_window;
        winrt::com_ptr<ID2D1Factory> m_d2d;
        winrt::com_ptr<IDWriteFactory> m_dwrite;
        winrt::com_ptr<IDWriteTextFormat> m_format;
        winrt::com_ptr<ID2D1DCRenderTarget> m_target;

        // What UpdateLayeredWindow copies from: a 32-bit bitmap with premultiplied alpha, selected into m_dc.
        HDC m_dc = nullptr;
        HBITMAP m_bitmap = nullptr;
        HGDIOBJ m_originalBitmap = nullptr;
        SIZE m_size{};

        std::wstring m_text;
        UINT m_dpi = 0;
        CardColors m_colors;
        bool m_drawn = false;
        bool m_changed = false; // drawn again since it was last shown
        bool m_shown = false;
        POINT m_shownAt{};
        BYTE m_shownOpacity = 0;
    };
}
