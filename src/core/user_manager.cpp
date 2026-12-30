// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <filesystem>
#include <iostream>
#include <common/assert.h>
#include <common/path_util.h>
#include <fmt/format.h>
#include "user_manager.h"
#include "user_settings.h"

namespace fs = std::filesystem;

namespace {

// The user's directory name, as shadPS5 makes it.
std::string UserDirName(s32 user_id) {
    return fmt::format("{:08x}", static_cast<u32>(user_id));
}

std::array<fs::path, 2> SystemDataDirs(s32 user_id) {
    const auto system_data = Common::FS::GetUserPath(Common::FS::PathType::Ps5Dir) / "system_data";
    const auto name = UserDirName(user_id);
    return {system_data / "priv" / "home" / name, system_data / "savedata_prospero" / name};
}

} // namespace

fs::path UserManager::GetHomeDir(s32 user_id) {
    return Common::FS::GetUserPath(Common::FS::PathType::HomeDir) / UserDirName(user_id);
}

fs::path UserManager::GetTrophyFile(s32 user_id, const std::string& np_comm_id) {
    return GetHomeDir(user_id) / "trophy2" / "nobackup" / "data" / (np_comm_id + ".json");
}

fs::path UserManager::GetInputsDir(s32 user_id) {
    return Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "inputs" / UserDirName(user_id);
}

void UserManager::CreateUserDirs(s32 user_id) {
    const auto home = GetHomeDir(user_id);
    const auto system_data = SystemDataDirs(user_id);
    std::error_code ec;
    for (const auto& dir : {home / "savedata_prospero", home / "savedata_prospero_meta" / "user",
                            home / "trophy2" / "nobackup" / "data", home / "trophy", system_data[0],
                            system_data[1] / "db" / "user", GetInputsDir(user_id)}) {
        fs::create_directories(dir, ec);
    }
}

void UserManager::CreateAllUserDirs() const {
    for (const auto& user : m_users.user) {
        CreateUserDirs(user.user_id);
    }
}

bool UserManager::AddUser(const User& user) {
    if (user.user_id < USER_ID_FIRST || user.user_id > USER_ID_LAST ||
        GetUserByID(user.user_id) != nullptr) {
        return false;
    }
    m_users.user.push_back(user);
    CreateUserDirs(user.user_id);
    Save();
    return true;
}

bool UserManager::RemoveUser(s32 user_id) {
    auto it = std::remove_if(m_users.user.begin(), m_users.user.end(),
                             [user_id](const User& u) { return u.user_id == user_id; });
    if (it == m_users.user.end())
        return false; // not found

    std::error_code ec;
    fs::remove_all(GetHomeDir(user_id), ec);
    fs::remove_all(GetInputsDir(user_id), ec);
    for (const auto& dir : SystemDataDirs(user_id)) {
        fs::remove_all(dir, ec);
    }

    m_users.user.erase(it, m_users.user.end());
    Save();
    return true;
}

bool UserManager::RenameUser(s32 user_id, const std::string& new_name) {
    // Find user in the internal list
    for (auto& user : m_users.user) {
        if (user.user_id == user_id) {
            if (user.user_name == new_name)
                return true; // no change

            user.user_name = new_name;
            Save();
            return true;
        }
    }
    return false; // not found
}

User* UserManager::GetUserByID(s32 user_id) {
    for (auto& u : m_users.user) {
        if (u.user_id == user_id)
            return &u;
    }
    return nullptr;
}

User* UserManager::GetUserByPlayerIndex(s32 index) {
    for (auto& u : m_users.user) {
        if (u.player_index == index)
            return &u;
    }
    return nullptr;
}

const std::vector<User>& UserManager::GetAllUsers() const {
    return m_users.user;
}

Users UserManager::CreateDefaultUsers() {
    Users default_users;
    default_users.user = {
        {.user_id = USER_ID_FIRST, .user_name = "shadPS5", .user_color = 1, .player_index = 1},
        {.user_id = USER_ID_FIRST + 1,
         .user_name = "shadPS5-2",
         .user_color = 2,
         .player_index = 2},
        {.user_id = USER_ID_FIRST + 2,
         .user_name = "shadPS5-3",
         .user_color = 3,
         .player_index = 3},
        {.user_id = USER_ID_FIRST + 3,
         .user_name = "shadPS5-4",
         .user_color = 4,
         .player_index = 4},
    };

    for (const auto& u : default_users.user) {
        CreateUserDirs(u.user_id);
    }

    return default_users;
}

bool UserManager::FixUserIds() {
    bool changed = false;
    for (auto& u : m_users.user) {
        if (u.user_id >= 1000 && u.user_id < USER_ID_FIRST) {
            u.user_id = USER_ID_FIRST + (u.user_id - 1000);
            CreateUserDirs(u.user_id);
            changed = true;
        }
    }
    changed |= std::erase_if(m_users.user, [](const User& u) {
                   return u.user_id < USER_ID_FIRST || u.user_id > USER_ID_LAST;
               }) > 0;
    if (m_users.user.empty()) {
        m_users = CreateDefaultUsers();
        changed = true;
    } else if (GetUserByPlayerIndex(1) == nullptr) {
        m_users.user.front().player_index = 1;
        changed = true;
    }
    return changed;
}

bool UserManager::SetDefaultUser(u32 user_id) {
    auto it = std::find_if(m_users.user.begin(), m_users.user.end(),
                           [user_id](const User& u) { return u.user_id == user_id; });
    if (it == m_users.user.end())
        return false;

    SetControllerPort(user_id, 1); // Set default user to port 1
    return Save();
}

User UserManager::GetDefaultUser() {
    const auto* user = GetUserByPlayerIndex(1);
    return user != nullptr ? *user : User{};
}

void UserManager::ClearPinnedDevice(u32 user_id) {
    for (auto& u : m_users.user) {
        if (u.user_id == user_id) {
            u.device_guid.clear();
            u.device_serial.clear();
            u.device_path.clear();
        }
    }
    Save();
}

void UserManager::SetPinnedDevice(u32 user_id, const std::string& guid, const std::string& serial,
                                  const std::string& path) {
    if (guid.empty()) {
        return;
    }
    for (auto& u : m_users.user) {
        if (u.user_id == user_id) {
            u.device_guid = guid;
            u.device_serial = serial;
            u.device_path = path;
        } else if (IsSameDevice(u, guid, serial, path)) {
            u.device_guid.clear();
            u.device_serial.clear();
            u.device_path.clear();
        }
    }
    Save();
}

bool UserManager::IsSameDevice(const User& u, const std::string& guid, const std::string& serial,
                               const std::string& path) {
    if (u.device_guid.empty() || u.device_guid != guid) {
        return false;
    }
    if (!u.device_serial.empty() || !serial.empty()) {
        return u.device_serial == serial;
    }
    if (!u.device_path.empty() || !path.empty()) {
        return u.device_path == path;
    }
    return true;
}

void UserManager::SetControllerPort(u32 user_id, int port) {
    for (auto& u : m_users.user) {
        if (u.user_id != user_id && u.player_index == port)
            u.player_index = -1;
        if (u.user_id == user_id)
            u.player_index = port;
    }
    Save();
}
// Returns a list of users that have valid home directories
std::vector<User> UserManager::GetValidUsers() const {
    std::vector<User> result;
    result.reserve(m_users.user.size());

    for (const auto& user : m_users.user) {
        if (fs::exists(GetHomeDir(user.user_id))) {
            result.push_back(user);
        }
    }

    return result;
}

LoggedInUsers UserManager::GetLoggedInUsers() const {
    return logged_in_users;
}

bool UserManager::Save() const {
    return UserSettings.Save();
}
