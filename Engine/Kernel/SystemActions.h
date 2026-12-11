#pragma once

namespace seentax
{
    enum class MinimizeResult
    {
        Sent,
        NoWindow,
        ShellWindow,
        OwnWindow,
        Refused,
    };

    // Like the minimize button of the window in front: WM_SYSCOMMAND with SC_MINIMIZE, so an app that minimizes
    // in its own way (to the tray, say) still does.
    MinimizeResult MinimizeFocusedWindow();

    // Win+PrtScn: Windows' own screenshot, saved in the Screenshots folder and numbered after the highest number
    // left there (NumberAfterLastScreenshot in SystemActions.cpp says why).
    bool TakeScreenshot();

    // In File Explorer.
    void OpenScreenshotsFolder();
}
