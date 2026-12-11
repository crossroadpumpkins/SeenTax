#include "TextCard.h"

#include <cmath>
#include <stdexcept>

#pragma comment(lib, "d2d1")
#pragma comment(lib, "dwrite")

namespace seentax
{
    namespace
    {
        constexpr wchar_t kCardClass[] = L"SeenTaxCard";
        constexpr wchar_t kDimClass[] = L"SeenTaxDim";
        constexpr float kStandardDpi = 96.0f;
        constexpr float kNoLimit = 100000.0f;

        // WinUI's tooltip colors, as solid colors: the card has no acrylic or shadow behind it.
        constexpr CardColors kLightColors{ { 0xF9F9F9 }, { 0x000000, 0.12f }, { 0x1A1A1A } };
        constexpr CardColors kDarkColors{ { 0x2C2C2C }, { 0xFFFFFF, 0.10f }, { 0xFFFFFF } };

        void RegisterOverlayClass(const wchar_t* name, HBRUSH background)
        {
            WNDCLASSEXW windowClass{};
            windowClass.cbSize = sizeof(windowClass);
            windowClass.lpfnWndProc = DefWindowProcW;
            windowClass.hInstance = GetModuleHandleW(nullptr);
            windowClass.hbrBackground = background;
            windowClass.lpszClassName = name;
            if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            {
                throw std::runtime_error("Couldn't register the overlay window class");
            }
        }

        bool AppsUseLightTheme()
        {
            DWORD value = 1;
            DWORD size = sizeof(value);
            RegGetValueW(HKEY_CURRENT_USER, LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)", L"AppsUseLightTheme",
                         RRF_RT_REG_DWORD, nullptr, &value, &size);
            return value != 0;
        }

        CardColor SystemColor(int index)
        {
            const COLORREF color = GetSysColor(index);
            return { (static_cast<std::uint32_t>(GetRValue(color)) << 16) | (static_cast<std::uint32_t>(GetGValue(color)) << 8) | GetBValue(color) };
        }

        D2D1_COLOR_F ToD2D(const CardColor& color)
        {
            return D2D1::ColorF(color.rgb, color.alpha);
        }

        winrt::com_ptr<ID2D1SolidColorBrush> MakeBrush(ID2D1RenderTarget& target, const CardColor& color)
        {
            winrt::com_ptr<ID2D1SolidColorBrush> brush;
            winrt::check_hresult(target.CreateSolidColorBrush(ToD2D(color), brush.put()));
            return brush;
        }
    }

    UniqueWindow CreateOverlayWindow(HWND owner, bool black)
    {
        const wchar_t* name = black ? kDimClass : kCardClass;
        RegisterOverlayClass(name, black ? static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)) : nullptr);
        constexpr DWORD kExtendedStyle = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        UniqueWindow window(CreateWindowExW(kExtendedStyle, name, L"", WS_POPUP, 0, 0, 0, 0, owner, nullptr, GetModuleHandleW(nullptr), nullptr));
        if (!window)
        {
            throw std::runtime_error("Couldn't create an overlay window");
        }
        return window;
    }

    CardColors CurrentCardColors()
    {
        HIGHCONTRASTW contrast{};
        contrast.cbSize = sizeof(contrast);
        if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) && (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0)
        {
            return { SystemColor(COLOR_WINDOW), SystemColor(COLOR_WINDOWTEXT), SystemColor(COLOR_WINDOWTEXT) };
        }
        return AppsUseLightTheme() ? kLightColors : kDarkColors;
    }

    TextCard::TextCard(const Style& style, HWND owner)
        : m_style(style), m_window(CreateOverlayWindow(owner, false)), m_dc(CreateCompatibleDC(nullptr))
    {
        if (!m_dc)
        {
            throw std::runtime_error("Couldn't create a memory DC for an overlay");
        }
        winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, m_d2d.put()));
        winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<::IUnknown**>(m_dwrite.put())));
        winrt::check_hresult(m_dwrite->CreateTextFormat(m_style.fontFamily, nullptr, m_style.weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                        m_style.fontSize, L"en-us", m_format.put()));
        winrt::check_hresult(m_format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
    }

    TextCard::~TextCard()
    {
        m_target = nullptr; // it draws into m_dc, so it goes first
        if (m_originalBitmap)
        {
            SelectObject(m_dc, m_originalBitmap);
        }
        DeleteObject(m_bitmap);
        DeleteDC(m_dc);
    }

    SIZE TextCard::Draw(std::wstring_view text, UINT dpi, const CardColors& colors)
    {
        if (m_drawn && text == m_text && dpi == m_dpi && colors == m_colors)
        {
            return m_size;
        }
        m_text = text;
        m_dpi = dpi;
        m_colors = colors;

        winrt::com_ptr<IDWriteTextLayout> layout;
        winrt::check_hresult(m_dwrite->CreateTextLayout(m_text.data(), static_cast<UINT32>(m_text.size()), m_format.get(), kNoLimit, kNoLimit, layout.put()));
        DWRITE_TEXT_METRICS metrics{};
        winrt::check_hresult(layout->GetMetrics(&metrics));
        const float scale = static_cast<float>(dpi) / kStandardDpi;
        UseBitmapOfSize({ static_cast<LONG>(std::ceil((metrics.widthIncludingTrailingWhitespace + 2.0f * m_style.paddingX) * scale)),
                          static_cast<LONG>(std::ceil((metrics.height + 2.0f * m_style.paddingY) * scale)) });
        m_drawn = false; // until Render succeeds
        Render(*layout, metrics);
        m_drawn = true;
        m_changed = true;
        return m_size;
    }

    void TextCard::UseBitmapOfSize(SIZE pixels)
    {
        if (m_bitmap && pixels.cx == m_size.cx && pixels.cy == m_size.cy)
        {
            return;
        }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = pixels.cx;
        info.bmiHeader.biHeight = -pixels.cy; // negative: the first row is the top one, as Direct2D draws it
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        const HBITMAP bitmap = CreateDIBSection(m_dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap)
        {
            throw std::runtime_error("Couldn't create the bitmap for an overlay");
        }
        const HGDIOBJ previous = SelectObject(m_dc, bitmap);
        if (m_bitmap)
        {
            DeleteObject(m_bitmap);
        }
        else
        {
            m_originalBitmap = previous;
        }
        m_bitmap = bitmap;
        m_size = pixels;
    }

    void TextCard::Render(IDWriteTextLayout& layout, const DWRITE_TEXT_METRICS& metrics)
    {
        if (!m_target)
        {
            // Software: the card is tiny, and the GPU may be busy running the hand models.
            const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                                 D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
            winrt::check_hresult(m_d2d->CreateDCRenderTarget(&properties, m_target.put()));
            // ClearType needs an opaque background to blend with; the card's corners are see-through.
            m_target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        }
        const RECT bounds{ 0, 0, m_size.cx, m_size.cy };
        winrt::check_hresult(m_target->BindDC(m_dc, &bounds));
        m_target->SetDpi(static_cast<float>(m_dpi), static_cast<float>(m_dpi)); // so everything below is in DIPs

        const float pixel = kStandardDpi / static_cast<float>(m_dpi);
        const float width = static_cast<float>(m_size.cx) * pixel;
        const float height = static_cast<float>(m_size.cy) * pixel;
        // Half a pixel in from the edge, so the one-pixel border lands on whole pixels.
        const D2D1_ROUNDED_RECT card{ D2D1::RectF(pixel / 2.0f, pixel / 2.0f, width - pixel / 2.0f, height - pixel / 2.0f), m_style.cornerRadius,
                                      m_style.cornerRadius };
        const auto background = MakeBrush(*m_target, m_colors.background);
        const auto border = MakeBrush(*m_target, m_colors.border);
        const auto text = MakeBrush(*m_target, m_colors.text);

        m_target->BeginDraw();
        m_target->Clear(D2D1::ColorF(0, 0.0f));
        m_target->FillRoundedRectangle(card, background.get());
        m_target->DrawRoundedRectangle(card, border.get(), pixel);
        m_target->DrawTextLayout(D2D1::Point2F((width - metrics.widthIncludingTrailingWhitespace) / 2.0f, (height - metrics.height) / 2.0f), &layout,
                                 text.get());
        const HRESULT result = m_target->EndDraw();
        if (result == D2DERR_RECREATE_TARGET)
        {
            m_target = nullptr; // a new one next time
        }
        winrt::check_hresult(result);
    }

    void TextCard::Show(POINT topLeft, BYTE opacity)
    {
        if (!m_drawn)
        {
            return;
        }
        if (m_shown && !m_changed && topLeft.x == m_shownAt.x && topLeft.y == m_shownAt.y && opacity == m_shownOpacity)
        {
            return;
        }
        POINT source{ 0, 0 };
        SIZE size = m_size;
        BLENDFUNCTION blend{ AC_SRC_OVER, 0, opacity, AC_SRC_ALPHA };
        UpdateLayeredWindow(m_window.get(), nullptr, &topLeft, &size, m_dc, &source, 0, &blend, ULW_ALPHA);
        if (!m_shown)
        {
            // To the top of the always-on-top windows, in case another one came up since.
            SetWindowPos(m_window.get(), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        m_shown = true;
        m_changed = false;
        m_shownAt = topLeft;
        m_shownOpacity = opacity;
    }

    void TextCard::Hide()
    {
        if (m_shown)
        {
            ShowWindow(m_window.get(), SW_HIDE);
            m_shown = false;
        }
    }
}
