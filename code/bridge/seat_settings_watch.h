#pragma once
#include "../shared/bike_settings.h"
#include <cstdint>

namespace gx_seat
{
// Re-read the Trainer files once when opened and when Windows signals a write.
// Directory creation, deletion and unavailable notifications also support a timed retry.
class SettingsWatch
{
  public:
    SettingsWatch() = default;
    SettingsWatch(const SettingsWatch&) = delete;
    SettingsWatch& operator=(const SettingsWatch&) = delete;
    ~SettingsWatch() { reset(); }
    void reset()
    {
        if (handle_!=INVALID_HANDLE_VALUE) FindCloseChangeNotification(handle_);
        handle_=INVALID_HANDLE_VALUE;
        nextCheck_=0;
    }
    bool changed(uint64_t now)
    {
        if (now<nextCheck_) return false;
        if (handle_!=INVALID_HANDLE_VALUE)
        {
            nextCheck_=now+100;
            const DWORD result=WaitForSingleObject(handle_,0);
            if (result==WAIT_TIMEOUT) return false;
            if (result==WAIT_OBJECT_0 && FindNextChangeNotification(handle_)) return true;
            reset();
        }
        const auto dir=gx_bike_settings::directory();
        if (!dir.empty()) handle_=FindFirstChangeNotificationW(dir.c_str(),FALSE,
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
        nextCheck_=now+(handle_==INVALID_HANDLE_VALUE ? 2000 : 100);
        return true;
    }
  private:
    HANDLE handle_=INVALID_HANDLE_VALUE;
    uint64_t nextCheck_=0;
};
}
