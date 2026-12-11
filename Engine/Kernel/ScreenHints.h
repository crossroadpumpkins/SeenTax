#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "HandRegion.h"
#include "TextCard.h"
#include "Timing.h"
#include "WindowsHeaders.h"

namespace seentax
{
    // What the Engine shows on top of everything: a label next to the pointer while a gesture acts on it
    // ("Clicking", "Scrolling"), and a dimmed screen that says Move back or Move closer while the hand is too
    // close to the camera or too far from it. Nothing in it takes a click or the focus.
    //
    // Create it on the thread that runs the message loop: its windows live there. The Show and Hide calls are
    // safe from any thread; they only leave a request and post a message, so the tracking and cursor threads
    // never wait for the screen.
    class ScreenHints
    {
    public:
        ScreenHints();
        ~ScreenHints();
        ScreenHints(const ScreenHints&) = delete;
        ScreenHints& operator=(const ScreenHints&) = delete;

        // For `duration`, or until HideLabel without one. A new label replaces the one showing.
        void ShowLabel(std::wstring_view text, std::optional<std::chrono::milliseconds> duration);
        void HideLabel();

        // Call it for every camera frame: only a change does anything. Unknown (no hand) undims after a moment.
        void ShowDistance(HandDistance distance);

    private:
        struct LabelRequest
        {
            std::wstring text; // empty: hide
            std::optional<Clock::time_point> until;
            std::uint64_t number = 0;
        };

        // An opacity from 0 to 1 that eases to `to` over kFadeTime.
        struct Fade
        {
            float from = 0.0f;
            float to = 0.0f;
            Clock::time_point start{};

            float At(Clock::time_point now) const;
            bool Finished(Clock::time_point now) const;
            void Toward(float target, Clock::time_point now);
        };

        static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
        void Handle(UINT message) noexcept;
        void TakeLabelRequest();
        void TakeDistanceRequest();
        void Tick();
        void PlaceLabel(Clock::time_point now);
        void Dim(std::wstring_view text, Clock::time_point now);
        void ShowDimAt(float opacity);
        void Undim();
        void KeepTicking(bool needed);

        // Any thread:
        std::mutex m_mutex;
        LabelRequest m_labelRequest;
        HandDistance m_distanceRequest = HandDistance::Unknown;

        // The message loop's thread only:
        UniqueWindow m_window; // message-only: the requests and the timer arrive here
        TextCard m_label;
        UniqueWindow m_dim;
        TextCard m_distanceCard; // owned by m_dim, so always above it
        std::uint64_t m_labelNumber = 0;
        std::wstring m_labelText;
        CardColors m_labelColors;
        std::optional<Clock::time_point> m_labelUntil;
        Fade m_labelFade;
        bool m_dimShown = false;
        BYTE m_dimAlpha = 0;
        POINT m_distanceCardAt{};
        std::optional<Clock::time_point> m_undimAt;
        Fade m_dimFade;
        bool m_ticking = false;
        bool m_loggedFailure = false;
    };
}
