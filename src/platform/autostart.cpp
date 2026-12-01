// platform/autostart.cpp — per-user HKCU\...\Run registration.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "platform/autostart.h"

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace mag {
namespace {

std::string win32_error_text(LONG code) {
    return "Win32 error " + std::to_string(static_cast<unsigned long>(code));
}

}  // namespace

std::wstring current_executable_path() {
    std::vector<wchar_t> buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = ::GetModuleFileNameW(nullptr, buffer.data(),
                                               static_cast<DWORD>(buffer.size()));
        if (len == 0) return {};
        if (len < buffer.size() - 1) {
            return std::wstring(buffer.data(), len);
        }
        if (buffer.size() >= 32768) {
            return std::wstring(buffer.data(), len);
        }
        buffer.resize(buffer.size() * 2, L'\0');
    }
}

std::wstring format_startup_command(const std::wstring& exe_path) {
    if (exe_path.empty()) return {};
    if (exe_path.size() >= 2 && exe_path.front() == L'"' && exe_path.back() == L'"') {
        return exe_path;
    }
    std::wstring out;
    out.reserve(exe_path.size() + 2);
    out.push_back(L'"');
    out += exe_path;
    out.push_back(L'"');
    return out;
}

bool set_launch_at_startup(bool enabled, std::string* out_error) {
    if (out_error) out_error->clear();

    if (enabled) {
        const std::wstring exe = current_executable_path();
        if (exe.empty()) {
            if (out_error) *out_error = "GetModuleFileNameW returned an empty path";
            return false;
        }
        const std::wstring cmd = format_startup_command(exe);

        HKEY key = nullptr;
        const LONG open_rc = ::RegCreateKeyExW(HKEY_CURRENT_USER, kStartupRegSubkey, 0, nullptr,
                                               REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr,
                                               &key, nullptr);
        if (open_rc != ERROR_SUCCESS) {
            if (out_error) *out_error = win32_error_text(open_rc);
            return false;
        }
        const DWORD bytes = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
        const LONG set_rc = ::RegSetValueExW(key, kStartupRegValueName, 0, REG_SZ,
                                             reinterpret_cast<const BYTE*>(cmd.c_str()), bytes);
        ::RegCloseKey(key);
        if (set_rc != ERROR_SUCCESS) {
            if (out_error) *out_error = win32_error_text(set_rc);
            return false;
        }
        // Security software can silently swallow HKCU\...\Run writes while
        // returning ERROR_SUCCESS; verify the value actually landed.
        if (!is_launch_at_startup_enabled()) {
            if (out_error) *out_error = "startup entry was blocked by system or security software";
            return false;
        }
        return true;
    }

    HKEY key = nullptr;
    const LONG open_rc =
        ::RegOpenKeyExW(HKEY_CURRENT_USER, kStartupRegSubkey, 0, KEY_SET_VALUE, &key);
    if (open_rc == ERROR_FILE_NOT_FOUND) {
        return true;
    }
    if (open_rc != ERROR_SUCCESS) {
        if (out_error) *out_error = win32_error_text(open_rc);
        return false;
    }
    const LONG del_rc = ::RegDeleteValueW(key, kStartupRegValueName);
    ::RegCloseKey(key);
    if (del_rc != ERROR_SUCCESS && del_rc != ERROR_FILE_NOT_FOUND) {
        if (out_error) *out_error = win32_error_text(del_rc);
        return false;
    }
    if (is_launch_at_startup_enabled()) {
        if (out_error) *out_error = "startup entry removal was blocked by system or security software";
        return false;
    }
    return true;
}

bool is_launch_at_startup_enabled() {
    HKEY key = nullptr;
    const LONG open_rc =
        ::RegOpenKeyExW(HKEY_CURRENT_USER, kStartupRegSubkey, 0, KEY_QUERY_VALUE, &key);
    if (open_rc != ERROR_SUCCESS) return false;

    DWORD type = 0;
    DWORD bytes = 0;
    const LONG rc = ::RegQueryValueExW(key, kStartupRegValueName, nullptr, &type, nullptr, &bytes);
    ::RegCloseKey(key);
    return rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) &&
           bytes > sizeof(wchar_t);
}

}  // namespace mag
