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
    // Create it on the message loop's thread; Show and Hide work from any thread.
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

        // Call it every frame: only a change does anything; Unknown undims after a moment.
        void ShowDistance(HandDistance distance);

    private:
        struct LabelRequest
        {
            std::wstring text;
            std::optional<Clock::time_point> until;
            std::uint64_t number = 0;
        };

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
