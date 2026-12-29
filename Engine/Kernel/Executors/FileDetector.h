#pragma once

#include "WindowsHeaders.h"

#include <objbase.h> // before UIAutomation.h, which doesn't compile without it
#include <UIAutomation.h>
#include <winrt/base.h>

#include "ImagePreprocessing.h"

namespace seentax
{
    class FileDetector
    {
    public:
        FileDetector();

        bool FileAt(Point2 desktopPixels) const;

    private:
        bool IsFile(POINT point) const;

        winrt::com_ptr<IUIAutomation2> m_automation;
        winrt::com_ptr<IUIAutomationTreeWalker> m_walker;
    };
}
