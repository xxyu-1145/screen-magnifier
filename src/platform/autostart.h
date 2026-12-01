// platform/autostart.h — per-user Windows logon startup entry (HKCU\...\Run).
//
// Uses the current user's Run key so toggling launch-at-startup never requires
// elevation (UAC) and leaves other user accounts untouched.
#pragma once

#include <string>

namespace mag {

inline constexpr const wchar_t* kStartupRegSubkey =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr const wchar_t* kStartupRegValueName = L"ScreenMagnifier";

// Full path to the running executable, or empty on Win32 failure.
std::wstring current_executable_path();

// Wraps an executable path in double quotes so paths containing spaces launch
// unambiguously from the Run key.
std::wstring format_startup_command(const std::wstring& exe_path);

// Creates/updates or removes HKCU\Software\Microsoft\Windows\CurrentVersion\Run\ScreenMagnifier.
// Returns true on success; on failure writes a short diagnostic to `out_error`.
bool set_launch_at_startup(bool enabled, std::string* out_error = nullptr);

// Queries whether the current-user Run value exists and is non-empty.
bool is_launch_at_startup_enabled();

}  // namespace mag
