#include "CameraSwitcher.h"

#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

#include <winrt/base.h>

#include "Log.h"

namespace seentax
{
    namespace
    {
        constexpr char kSimulatedFailure[] = "Simulated camera failure (--fail-camera-after)";
    }

    CameraSwitcher::CameraSwitcher(Camera::FrameHandler onFrame, std::function<void()> onChanged, FailureWindow simulatedFailure)
        : m_onFrame(std::move(onFrame)), m_onChanged(std::move(onChanged)), m_simulatedFailure(simulatedFailure),
          m_thread([this](std::stop_token stop) { Run(stop); })
    {
    }

    void CameraSwitcher::Want(bool on, std::wstring cameraId)
    {
        {
            std::scoped_lock lock(m_mutex);
            m_wanted = { on, std::move(cameraId) };
            m_retry = m_status.status == CameraStatus::Failed;
        }
        m_wake.notify_one();
    }

    void CameraSwitcher::RefreshList()
    {
        {
            std::scoped_lock lock(m_mutex);
            m_listWanted = true;
            m_retry = m_status.status == CameraStatus::Failed;
        }
        m_wake.notify_one();
    }

    CameraSwitcher::Status CameraSwitcher::CurrentStatus() const
    {
        std::scoped_lock lock(m_mutex);
        return m_status;
    }

    std::vector<CameraInfo> CameraSwitcher::Cameras() const
    {
        std::scoped_lock lock(m_mutex);
        return m_cameras;
    }

    void CameraSwitcher::Run(std::stop_token stop)
    {
        std::optional<Camera> camera;
        try
        {
            Wish applied;
            while (true)
            {
                Wish wish;
                bool listWanted = false;
                bool retry = false;
                {
                    std::unique_lock lock(m_mutex);
                    const auto asked = [&] { return m_wanted != applied || m_listWanted || m_retry; };
                    if (applied.on)
                    {
                        m_wake.wait_for(lock, stop, kCheckEvery, asked);
                    }
                    else
                    {
                        m_wake.wait(lock, stop, asked);
                    }
                    if (stop.stop_requested())
                    {
                        break;
                    }
                    wish = m_wanted;
                    listWanted = std::exchange(m_listWanted, false);
                    retry = std::exchange(m_retry, false);
                }
                if (wish != applied || retry)
                {
                    Switch(wish, camera);
                    applied = wish;
                    continue;
                }
                if (listWanted)
                {
                    UpdateList();
                }
                if (applied.on)
                {
                    Check(applied, camera);
                }
            }
        }
        catch (...)
        {
            Log("The camera thread stopped: {}", winrt::to_string(winrt::to_message()));
        }
        camera.reset();
    }

    void CameraSwitcher::Switch(const Wish& wish, std::optional<Camera>& camera)
    {
        if (camera)
        {
            camera.reset();
            Log("Camera stopped");
        }
        if (!wish.on)
        {
            Report({ CameraStatus::Off, {} });
            return;
        }
        Report({ CameraStatus::Starting, {} });
        UpdateList();
        Start(wish, camera);
    }

    // Check reports Running, because a camera can start fine and still never send a picture.
    void CameraSwitcher::Start(const Wish& wish, std::optional<Camera>& camera)
    {
        try
        {
            if (m_simulatedFailure.Open())
            {
                throw std::runtime_error(kSimulatedFailure);
            }
            camera.emplace(m_onFrame);
            camera->StartAsync(wish.cameraId).get();
            Log("Camera: {}", camera->Description());
        }
        catch (const winrt::hresult_error& error)
        {
            camera.reset();
            Fail(WindowsErrorText(error));
        }
        catch (const std::exception& error)
        {
            camera.reset();
            Fail(error.what());
        }
    }

    void CameraSwitcher::Check(const Wish& wish, std::optional<Camera>& camera)
    {
        if (!camera)
        {
            if (Clock::now() >= m_retryAt)
            {
                UpdateList();
                Start(wish, camera);
            }
            return;
        }
        const auto problem = m_simulatedFailure.Open() ? std::optional<std::string>(kSimulatedFailure) : camera->Problem();
        if (!problem)
        {
            if (camera->HasPicture())
            {
                Report({ CameraStatus::Running, camera->Name() });
            }
            return;
        }
        Log("Camera lost: {}", *problem);
        const bool worked = camera->HasPicture();
        camera.reset();
        if (worked)
        {
            Start(wish, camera); // right away, so waking from sleep doesn't flash an error
        }
        else
        {
            Fail(*problem);
        }
    }

    void CameraSwitcher::UpdateList()
    {
        std::vector<CameraInfo> cameras;
        try
        {
            cameras = FindCameras();
        }
        catch (const winrt::hresult_error& error)
        {
            Log("Couldn't list the cameras: {}", winrt::to_string(error.message()));
            return;
        }
        {
            std::scoped_lock lock(m_mutex);
            if (cameras == m_cameras)
            {
                return;
            }
            m_cameras = std::move(cameras);
        }
        m_onChanged();
    }

    void CameraSwitcher::Fail(std::string_view message)
    {
        m_retryAt = Clock::now() + kRetryAfter;
        Status failed{ CameraStatus::Failed, std::wstring(winrt::to_hstring(message)) };
        if (failed != CurrentStatus())
        {
            Log("The camera isn't working, trying again every {} seconds: {}", kRetryAfter.count(), message);
        }
        Report(std::move(failed));
    }

    void CameraSwitcher::Report(Status status)
    {
        {
            std::scoped_lock lock(m_mutex);
            if (m_status == status)
            {
                return;
            }
            m_status = std::move(status);
        }
        m_onChanged();
    }
}
