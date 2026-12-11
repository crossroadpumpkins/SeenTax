#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>

#include "HandLandmarks.h"
#include "ImagePreprocessing.h"
#include "Pinch.h"
#include "PointerController.h"

namespace seentax
{
    enum class Pose : std::uint8_t
    {
        Off,
        IndexTap,
        IndexDoubleTap,
        IndexHold,
        MiddleTap,
        MiddleDoubleTap,
        MiddleHold,
        Fist,
    };

    enum class InferenceDevice : std::uint8_t
    {
        Auto,
        Cpu,
        Gpu,
    };

    // How long hand tracking runs with no hand in view before it turns itself off.
    enum class IdlePause : std::uint8_t
    {
        Never,
        After5Minutes,
        After10Minutes,
        After30Minutes,
    };

    constexpr std::optional<std::chrono::minutes> PauseAfter(IdlePause pause)
    {
        switch (pause)
        {
        case IdlePause::After5Minutes:
            return std::chrono::minutes(5);
        case IdlePause::After10Minutes:
            return std::chrono::minutes(10);
        case IdlePause::After30Minutes:
            return std::chrono::minutes(30);
        case IdlePause::Never:
            break;
        }
        return std::nullopt;
    }

    inline constexpr std::size_t kPoseCount = 8;

    using PoseBindings = std::array<Pose, kPointerActionCount>;

    inline constexpr PoseBindings kDefaultPoses{ Pose::IndexTap, Pose::MiddleTap, Pose::Off, Pose::IndexHold, Pose::Fist, Pose::MiddleHold };

    struct Settings
    {
        bool trackingOn = true;
        bool precisionMode = false; // steadier pointer for a shaking hand (HandPointer.cpp)
        PoseBindings poses = kDefaultPoses;
        std::wstring cameraId;
        Point2 center{ 0.5f, 0.5f };
        InferenceDevice inferenceDevice = InferenceDevice::Auto;
        IdlePause idlePause = IdlePause::After10Minutes;
        bool busyHandCheck = true;  // HandViewGate: a hand turned sideways or partly out of view holds the pointer
        bool blockRealMouse = true; // RealMouseBlocker: the mouse and trackpad are off while a hand is followed
        std::wstring trackingShortcut = L"Ctrl+Alt+H"; // turns hand tracking on and off; text as in Shortcut.h

        bool operator==(const Settings&) const = default;
    };

    inline constexpr std::array<std::string_view, 2> kHandNames{ "right", "left" };
    inline constexpr std::array<std::string_view, 3> kInferenceDeviceNames{ "auto", "cpu", "gpu" };
    inline constexpr std::array<std::string_view, 4> kIdlePauseNames{ "never", "5-minutes", "10-minutes", "30-minutes" };
    inline constexpr std::array<std::string_view, kPoseCount> kPoseNames{
        "off", "index-tap", "index-double-tap", "index-hold", "middle-tap", "middle-double-tap", "middle-hold", "fist",
    };
    inline constexpr std::array<std::string_view, kPointerActionCount> kPointerActionNames{
        "leftClick", "rightClick", "doubleClick", "pressAndHold", "minimizeWindow", "scroll",
    };

    template <typename Enum, std::size_t N>
    constexpr std::string_view NameOf(Enum value, const std::array<std::string_view, N>& names)
    {
        const auto index = static_cast<std::size_t>(value);
        return index < N ? names[index] : std::string_view();
    }

    template <typename Enum, std::size_t N>
    constexpr std::optional<Enum> FromName(std::string_view name, const std::array<std::string_view, N>& names)
    {
        const auto found = std::ranges::find(names, name);
        return found == names.end() ? std::nullopt : std::optional(static_cast<Enum>(found - names.begin()));
    }

    // The names an enum setting is saved as. Each enum used in Settings needs one of these.
    template <typename Enum>
    struct EnumNames;

    template <>
    struct EnumNames<InferenceDevice>
    {
        static constexpr const auto& kNames = kInferenceDeviceNames;
    };

    template <>
    struct EnumNames<IdlePause>
    {
        static constexpr const auto& kNames = kIdlePauseNames;
    };

    template <typename>
    struct MemberTraits;

    template <typename Class, typename Value>
    struct MemberTraits<Value Class::*>
    {
        using Type = Value;
    };

    // One setting: its field in Settings and its key in settings.json and in the pipe messages.
    template <auto Member>
    struct SettingField
    {
        using Type = typename MemberTraits<decltype(Member)>::Type;
        static constexpr auto kMember = Member;

        std::wstring_view key;
        bool fromControlPanel = true; // false: only the Engine changes it, and requests can't
    };

    // Every setting, listed once. Saving, loading, the Engine's state and the Control Panel's requests all
    // loop over this list (ControlMessages.h), so a new setting needs a field in Settings, a line here and the
    // code that uses it. A field missing here is never saved or sent. The order is the order in the JSON.
    inline constexpr std::tuple kSettingFields{
        SettingField<&Settings::trackingOn>{ L"trackingOn" },
        SettingField<&Settings::precisionMode>{ L"precisionMode" },
        SettingField<&Settings::poses>{ L"poses" },
        SettingField<&Settings::cameraId>{ L"camera" },
        SettingField<&Settings::inferenceDevice>{ L"inferenceDevice" },
        SettingField<&Settings::idlePause>{ L"idlePause" },
        SettingField<&Settings::busyHandCheck>{ L"busyHandCheck" },
        SettingField<&Settings::blockRealMouse>{ L"blockRealMouse" },
        SettingField<&Settings::trackingShortcut>{ L"trackingShortcut" },
        SettingField<&Settings::center>{ L"center", false }, // Recenter moves it inside the Engine
    };

    inline constexpr std::size_t kSettingFieldCount = std::tuple_size_v<decltype(kSettingFields)>;

    // Calls visit(field) for each entry of kSettingFields, in order. A tuple rather than an array because
    // each entry has its own type, which carries the field's C++ type.
    template <typename Visit>
    constexpr void ForEachSettingField(Visit&& visit)
    {
        std::apply([&visit](const auto&... fields) { (visit(fields), ...); }, kSettingFields);
    }

    // The place of a field in kSettingFields, or kSettingFieldCount if it isn't listed.
    template <auto Member>
    constexpr std::size_t SettingIndex()
    {
        std::size_t index = kSettingFieldCount;
        std::size_t at = 0;
        ForEachSettingField([&](const auto& field) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(field)>, SettingField<Member>>)
            {
                index = at;
            }
            ++at;
        });
        return index;
    }

    template <auto Member>
    inline constexpr std::size_t kSettingIndex = SettingIndex<Member>();

    constexpr Trigger TriggerOf(Pose pose)
    {
        switch (pose)
        {
        case Pose::MiddleTap:
        case Pose::MiddleDoubleTap:
        case Pose::MiddleHold:
            return Trigger::MiddlePinch;
        case Pose::Fist:
            return Trigger::Fist;
        default:
            return Trigger::IndexPinch;
        }
    }

    constexpr Gesture GestureOf(Pose pose)
    {
        switch (pose)
        {
        case Pose::IndexDoubleTap:
        case Pose::MiddleDoubleTap:
            return Gesture::DoubleTap;
        case Pose::IndexHold:
        case Pose::MiddleHold:
            return Gesture::Hold;
        default:
            return Gesture::Tap;
        }
    }

    constexpr bool NeedsHold(PointerAction action)
    {
        return action == PointerAction::PressAndHold || action == PointerAction::Scroll;
    }

    constexpr bool Allows(PointerAction action, Pose pose)
    {
        if (action == PointerAction::MinimizeWindow)
        {
            return pose == Pose::Fist;
        }
        if (pose == Pose::Off)
        {
            return true;
        }
        if (TriggerOf(pose) == Trigger::Fist)
        {
            return false;
        }
        switch (GestureOf(pose))
        {
        case Gesture::Tap:
            return action == PointerAction::LeftClick || action == PointerAction::RightClick;
        case Gesture::DoubleTap:
            return action == PointerAction::DoubleClick;
        case Gesture::Hold:
            return NeedsHold(action);
        }
        return false;
    }

    inline Settings Normalized(Settings settings)
    {
        settings.center = { std::clamp(settings.center.x, 0.0f, 1.0f), std::clamp(settings.center.y, 0.0f, 1.0f) };
        settings.poses[static_cast<std::size_t>(PointerAction::MinimizeWindow)] = Pose::Fist;
        std::array<bool, kPoseCount> taken{};
        for (std::size_t i = 0; i < settings.poses.size(); ++i)
        {
            auto& pose = settings.poses[i];
            const auto slot = static_cast<std::size_t>(pose);
            if (pose == Pose::Off)
            {
                continue;
            }
            if (slot >= kPoseCount || taken[slot] || !Allows(static_cast<PointerAction>(i), pose))
            {
                pose = Pose::Off;
                continue;
            }
            taken[slot] = true;
        }
        return settings;
    }

    inline GestureMap MapGestures(const PoseBindings& poses)
    {
        GestureMap gestures{};
        for (std::size_t i = 0; i < poses.size(); ++i)
        {
            if (poses[i] != Pose::Off)
            {
                gestures[SlotOf(TriggerOf(poses[i]))][static_cast<std::size_t>(GestureOf(poses[i]))] = static_cast<PointerAction>(i);
            }
        }
        return gestures;
    }

    inline std::array<bool, kPinchFingerCount> FingersUsed(const PoseBindings& poses)
    {
        std::array<bool, kPinchFingerCount> used{};
        for (const auto pose : poses)
        {
            if (pose != Pose::Off && TriggerOf(pose) != Trigger::Fist)
            {
                used[SlotOf(FingerOf(TriggerOf(pose)))] = true;
            }
        }
        return used;
    }

    inline bool UsesFist(const PoseBindings& poses)
    {
        return std::ranges::any_of(poses, [](Pose pose) { return pose != Pose::Off && TriggerOf(pose) == Trigger::Fist; });
    }
}
