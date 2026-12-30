// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <array>
#include <filesystem>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "common/types.h"

// Same as shadPS5's. The vibration and trigger effect are an intensity: 0 off, 1 strong,
// 2 medium, 3 weak. The others are 0 off or 1 on.
struct UserAccessibility {
    s32 chat_transcription = 0;
    s32 press_and_hold_delay = 0;
    s32 trigger_effect = 1;
    s32 vibration = 1;
    s32 zoom_enabled = 0;
    s32 zoom_follow_focus = 0;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(UserAccessibility, chat_transcription,
                                                press_and_hold_delay, trigger_effect, vibration,
                                                zoom_enabled, zoom_follow_focus)

struct UserGamePresets {
    u32 difficulty = 0;
    u32 priority = 0;
    std::array<u32, 4> invert_flags{};
    u32 display_subtitles = 0;
    u32 audio_language = 0;
    u32 joinable_user_type = 0;
    u32 invitable_user_type = 0;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(UserGamePresets, difficulty, priority, invert_flags,
                                                display_subtitles, audio_language,
                                                joinable_user_type, invitable_user_type)

// The range of a user's ID in shadPS5
constexpr s32 USER_ID_FIRST = 0x10000000;
constexpr s32 USER_ID_LAST = 0x3FFFFFFF;
constexpr int MAX_REGISTERED_USERS = 16;

struct User {
    s32 user_id = -1;
    std::string user_name = "";
    u32 user_color = 1;
    int player_index = 0; // 1-4
    bool logged_in = false;
    std::string device_guid = "";
    std::string device_serial = "";
    std::string device_path = "";
    u32 age_level = 0xFFFFFFFF; // no age restriction
    UserAccessibility accessibility{};
    UserGamePresets game_presets{};
};

struct Users {
    std::vector<User> user{};
    std::string commit_hash{};
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(User, user_id, user_color, user_name, player_index,
                                                device_guid, device_serial, device_path, age_level,
                                                accessibility, game_presets)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(Users, user, commit_hash)

using LoggedInUsers = std::array<User*, 4>;

class UserManager {
public:
    UserManager() = default;

    bool AddUser(const User& user);
    bool RemoveUser(s32 user_id);
    bool RenameUser(s32 user_id, const std::string& new_name);
    User* GetUserByID(s32 user_id);
    User* GetUserByPlayerIndex(s32 index);
    const std::vector<User>& GetAllUsers() const;
    static std::filesystem::path GetHomeDir(s32 user_id);
    static std::filesystem::path GetInputsDir(s32 user_id);
    // Creates the folders that the users don't have, as when the PS5's root folder is a new one.
    void CreateAllUserDirs() const;
    // Where shadPS5 writes the trophies that the user has earned in a set
    static std::filesystem::path GetTrophyFile(s32 user_id, const std::string& np_comm_id);
    Users CreateDefaultUsers();
    // Moves the old 1000-based IDs into shadPS5's range and drops the rest of the invalid ones.
    bool FixUserIds();
    bool SetDefaultUser(u32 user_id);
    User GetDefaultUser();
    void SetControllerPort(u32 user_id, int port);
    void ClearPinnedDevice(u32 user_id);
    void SetPinnedDevice(u32 user_id, const std::string& guid, const std::string& serial,
                         const std::string& path);
    static bool IsSameDevice(const User& u, const std::string& guid, const std::string& serial,
                             const std::string& path);
    std::vector<User> GetValidUsers() const;
    LoggedInUsers GetLoggedInUsers() const;

    Users& GetUsers() {
        return m_users;
    }
    const Users& GetUsers() const {
        return m_users;
    }

    bool Save() const;

private:
    static void CreateUserDirs(s32 user_id);

    Users m_users;
    LoggedInUsers logged_in_users{};
};
