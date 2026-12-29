#include "FileDetector.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <string_view>

#include <shlobj_core.h>

#include "Log.h"
#include "Timing.h"

namespace seentax
{
    namespace
    {
        constexpr DWORD kTimeoutMs = 300; // UI Automation's own limits are seconds long, and the cursor thread waits for the answer
        constexpr int kMaxParents = 6;

        // The desktop, File Explorer and the Open and Save dialogs all show their files inside this window.
        constexpr std::wstring_view kFileViewClass = L"SHELLDLL_DefView";

        bool HasClass(HWND window, std::wstring_view wanted)
        {
            std::array<wchar_t, 64> className{};
            const int length = GetClassNameW(window, className.data(), static_cast<int>(className.size()));
            return std::wstring_view(className.data(), static_cast<std::size_t>(std::max(length, 0))) == wanted;
        }

        bool InFileView(HWND window)
        {
            while (window)
            {
                if (HasClass(window, kFileViewClass))
                {
                    return true;
                }
                window = GetAncestor(window, GA_PARENT);
            }
            return false;
        }

        // With "Single-click to open an item" chosen in Windows, a double click would open the file twice.
        bool FilesOpenWithDoubleClick()
        {
            SHELLSTATEW state{};
            SHGetSetSettings(&state, SSF_DOUBLECLICKINWEBVIEW, FALSE);
            return state.fDoubleClickInWebView;
        }
    }

    FileDetector::FileDetector()
        : m_automation(winrt::try_create_instance<IUIAutomation2>(__uuidof(CUIAutomation8)))
    {
        if (!m_automation || FAILED(m_automation->get_RawViewWalker(m_walker.put())))
        {
            Log("UI Automation isn't available, so a pinch won't open files");
            return;
        }
        m_automation->put_ConnectionTimeout(kTimeoutMs);
        m_automation->put_TransactionTimeout(kTimeoutMs);
    }

    bool FileDetector::FileAt(Point2 desktopPixels) const
    {
        const POINT point{ std::lround(desktopPixels.x) + GetSystemMetrics(SM_XVIRTUALSCREEN),
                           std::lround(desktopPixels.y) + GetSystemMetrics(SM_YVIRTUALSCREEN) };
        // The window check is quick, so clicks in other apps don't wait for UI Automation.
        return m_walker && InFileView(WindowFromPoint(point)) && FilesOpenWithDoubleClick() && IsFile(point);
    }

    bool FileDetector::IsFile(POINT point) const
    {
        // kTimeoutMs limits each call, and there can be many.
        const auto deadline = Clock::now() + std::chrono::milliseconds(kTimeoutMs);
        const auto late = [deadline] { return Clock::now() >= deadline; };
        winrt::com_ptr<IUIAutomationElement> element;
        if (FAILED(m_automation->ElementFromPoint(point, element.put())))
        {
            return false;
        }
        // The point is usually on a file's name or icon, which sit inside its list item.
        for (int i = 0; element && i <= kMaxParents; ++i)
        {
            CONTROLTYPEID type = 0;
            if (late() || FAILED(element->get_CurrentControlType(&type)))
            {
                return false;
            }
            if (type == UIA_CheckBoxControlTypeId)
            {
                return false; // an item's check box selects the file
            }
            if (type == UIA_ListItemControlTypeId || type == UIA_DataItemControlTypeId)
            {
                return true;
            }
            winrt::com_ptr<IUIAutomationElement> parent;
            if (late() || FAILED(m_walker->GetParentElement(element.get(), parent.put())))
            {
                return false;
            }
            element = parent;
        }
        return false;
    }
}
