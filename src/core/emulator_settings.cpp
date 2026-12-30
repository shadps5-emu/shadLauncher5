// SPDX-FileCopyrightText: Copyright 2025-2026 shadPS4 Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <type_traits>
#include <utility>
#include <common/path_util.h>
#include <common/scm_rev.h>
#include "common/logging/log.h"
#include "emulator_settings.h"
#include "emulator_state.h"

using json = nlohmann::json;

// ── Singleton storage ─────────────────────────────────────────────────
std::shared_ptr<EmulatorSettingsImpl> EmulatorSettingsImpl::s_instance = nullptr;
std::mutex EmulatorSettingsImpl::s_mutex;

// ── nlohmann helpers for std::filesystem::path ───────────────────────
namespace nlohmann {
template <>
struct adl_serializer<std::filesystem::path> {
    static void to_json(json& j, const std::filesystem::path& p) {
        const auto u8 = p.u8string();
        j = std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
    }
    static void from_json(const json& j, std::filesystem::path& p) {
        const std::string s = j.get<std::string>();
        p = std::filesystem::path(
            std::u8string_view(reinterpret_cast<const char8_t*>(s.data()), s.size()));
    }
};
} // namespace nlohmann

// ── Helpers ───────────────────────────────────────────────────────────

void EmulatorSettingsImpl::PrintChangedSummary(const std::vector<std::string>& changed) {
    if (changed.empty()) {
        return;
    }
    LOG_DEBUG(Config, "Game-specific overrides applied:");
    for (const auto& k : changed)
        LOG_DEBUG(Config, "    * {}", k);
}

// ── Singleton ────────────────────────────────────────────────────────
EmulatorSettingsImpl::EmulatorSettingsImpl() = default;

std::shared_ptr<EmulatorSettingsImpl> EmulatorSettingsImpl::GetInstance() {
    std::lock_guard lock(s_mutex);
    if (!s_instance)
        s_instance = std::make_shared<EmulatorSettingsImpl>();
    return s_instance;
}

void EmulatorSettingsImpl::SetInstance(std::shared_ptr<EmulatorSettingsImpl> instance) {
    std::lock_guard lock(s_mutex);
    s_instance = std::move(instance);
}

// --------------------
// General helpers
// --------------------
bool EmulatorSettingsImpl::AddGameInstallDir(const std::filesystem::path& dir, bool enabled) {
    for (const auto& d : m_general.install_dirs.value)
        if (d.path == dir)
            return false;
    m_general.install_dirs.value.push_back({dir, enabled});
    return true;
}

std::vector<std::filesystem::path> EmulatorSettingsImpl::GetGameInstallDirs() const {
    std::vector<std::filesystem::path> out;
    for (const auto& d : m_general.install_dirs.value)
        if (d.enabled)
            out.push_back(d.path);
    return out;
}

const std::vector<GameInstallDir>& EmulatorSettingsImpl::GetAllGameInstallDirs() const {
    return m_general.install_dirs.value;
}

void EmulatorSettingsImpl::SetAllGameInstallDirs(const std::vector<GameInstallDir>& dirs) {
    m_general.install_dirs.value = dirs;
}

void EmulatorSettingsImpl::RemoveGameInstallDir(const std::filesystem::path& dir) {
    auto iterator =
        std::find_if(m_general.install_dirs.value.begin(), m_general.install_dirs.value.end(),
                     [&dir](const GameInstallDir& install_dir) { return install_dir.path == dir; });
    if (iterator != m_general.install_dirs.value.end()) {
        m_general.install_dirs.value.erase(iterator);
    }
}

void EmulatorSettingsImpl::SetGameInstallDirEnabled(const std::filesystem::path& dir,
                                                    bool enabled) {
    auto iterator =
        std::find_if(m_general.install_dirs.value.begin(), m_general.install_dirs.value.end(),
                     [&dir](const GameInstallDir& install_dir) { return install_dir.path == dir; });
    if (iterator != m_general.install_dirs.value.end()) {
        iterator->enabled = enabled;
    }
}

void EmulatorSettingsImpl::SetGameInstallDirs(
    const std::vector<std::filesystem::path>& dirs_config) {
    m_general.install_dirs.value.clear();
    for (const auto& dir : dirs_config) {
        m_general.install_dirs.value.push_back({dir, true});
    }
}

const std::vector<bool> EmulatorSettingsImpl::GetGameInstallDirsEnabled() {
    std::vector<bool> enabled_dirs;
    for (const auto& dir : m_general.install_dirs.value) {
        enabled_dirs.push_back(dir.enabled);
    }
    return enabled_dirs;
}

static std::filesystem::path DefaultSysFwDir() {
    return Common::FS::GetUserPath(Common::FS::PathType::UserDir) / Common::FS::PS5_DIR;
}

std::filesystem::path EmulatorSettingsImpl::GetSysFwDir() {
    return m_general.sys_fw_dir.value.empty() ? DefaultSysFwDir() : m_general.sys_fw_dir.value;
}

void EmulatorSettingsImpl::SetSysFwDir(const std::filesystem::path& dir) {
    // The user folder's is stored as empty, so that it's still right when that folder is moved.
    m_general.sys_fw_dir.value = dir == DefaultSysFwDir() ? std::filesystem::path{} : dir;
    ApplySysFwDir();
}

void EmulatorSettingsImpl::ApplySysFwDir() {
    std::error_code ec;
    const auto dir = GetSysFwDir();
    // As shadPS5 does when it isn't there
    Common::FS::SetPs5Root(std::filesystem::is_directory(dir, ec) ? dir : DefaultSysFwDir());
}

std::filesystem::path EmulatorSettingsImpl::GetAddonInstallDir() {
    if (m_general.addon_install_dir.value.empty()) {
        return Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "addcont";
    }
    return m_general.addon_install_dir.value;
}

void EmulatorSettingsImpl::SetAddonInstallDir(const std::filesystem::path& dir) {
    m_general.addon_install_dir.value = dir;
}

// ── Game-specific override management ────────────────────────────────
void EmulatorSettingsImpl::ClearGameSpecificOverrides() {
    ForEachGroup(*this, [](auto& group, const char*) { ClearGroupOverrides(group); });
}

void EmulatorSettingsImpl::ResetGameSpecificValue(const std::string& key) {
    bool found = false;
    ForEachGroup(*this, [&](auto& group, const char*) {
        for (auto& item : group.GetOverrideableFields()) {
            if (key == item.key) {
                item.reset_game_specific(&group);
                found = true;
            }
        }
    });
    if (found) {
        return;
    }
    LOG_DEBUG(Config, "ResetGameSpecificValue: key '{}' not found", key);
}

bool EmulatorSettingsImpl::Save(const std::string& serial) {
    try {
        if (!serial.empty()) {
            const auto cfgDir = Common::FS::GetUserPath(Common::FS::PathType::CustomConfigs);
            std::filesystem::create_directories(cfgDir);
            const auto path = cfgDir / (serial + ".json");

            // Start from the file, as shadPS5 has more settings in it than this launcher knows.
            json j = json::object();
            const bool exists = std::filesystem::exists(path);
            if (exists) {
                std::ifstream in{path};
                j = json::parse(in, nullptr, /*allow_exceptions=*/false);
                if (!j.is_object()) {
                    LOG_WARNING(Config, "Replacing unreadable game config: {}", path.string());
                    j = json::object();
                }
            }

            ForEachGroup(*this, [&j](const auto& group, const char* section) {
                SaveGroupGameSpecific(group, j, section);
            });

            // The game has only the global settings.
            if (j.empty()) {
                if (exists) {
                    std::filesystem::remove(path);
                }
                return true;
            }

            std::ofstream out(path);
            if (!out) {
                LOG_DEBUG(Config, "Failed to open game config for writing: {}", path.string());
                return false;
            }
            out << std::setw(2) << j;
            return !out.fail();

        } else {
            // ── Global config.json ─────────────────────────────────────
            const auto path =
                Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "config.json";

            SetConfigVersion(Common::g_scm_rev);

            json j;
            ForEachGroup(*this,
                         [&j](const auto& group, const char* section) { j[section] = group; });

            // Read the existing file so we can preserve keys unknown to this build
            json existing = json::object();
            if (std::ifstream existingIn{path}; existingIn.good()) {
                try {
                    existingIn >> existing;
                } catch (...) {
                    existing = json::object();
                }
            }

            // Merge: update each section's known keys, but leave unknown keys intact
            for (auto& [section, val] : j.items()) {
                if (existing.contains(section) && existing[section].is_object() && val.is_object())
                    existing[section].update(val); // overwrites known keys, keeps unknown ones
                else
                    existing[section] = val;
            }

            std::ofstream out(path);
            if (!out) {
                LOG_DEBUG(Config, "Failed to open config for writing: {}", path.string());
                return false;
            }
            out << std::setw(2) << existing;
            return !out.fail();
        }
    } catch (const std::exception& e) {
        LOG_DEBUG(Config, "Error saving settings: {}", e.what());
        return false;
    }
}

// ── Load ──────────────────────────────────────────────────────────────

bool EmulatorSettingsImpl::Load(const std::string& serial) {
    try {
        if (serial.empty()) {
            // ── Global config ──────────────────────────────────────────
            const auto userDir = Common::FS::GetUserPath(Common::FS::PathType::UserDir);
            const auto configPath = userDir / "config.json";

            if (std::ifstream in{configPath}; in.good()) {
                json gj;
                in >> gj;

                // One setting at a time, so that one with a wrong value doesn't lose the others.
                ForEachGroup(*this, [&gj](auto& group, const char* section) {
                    const auto values = gj.find(section);
                    if (values == gj.end() || !values->is_object()) {
                        return;
                    }
                    json current = group;
                    for (const auto& [key, value] : values->items()) {
                        const auto setting = current.find(key);
                        if (setting == current.end()) {
                            continue;
                        }
                        const json previous = std::exchange(*setting, value);
                        try {
                            group = current.get<std::remove_reference_t<decltype(group)>>();
                        } catch (const json::exception& e) {
                            LOG_WARNING(Config, "Ignoring {}.{} in config.json: {}", section, key,
                                        e.what());
                            *setting = previous;
                        }
                    }
                });
                ApplySysFwDir();
            } else {
                // No config.json yet: start from defaults and write them out.
                SetDefaultValues();
                Save();
            }
            if (GetConfigVersion() != Common::g_scm_rev) {
                Save();
            }
            return true;
        } else {
            // ── Per-game override file ─────────────────────────────────
            // Never reloads global settings. Only applies
            // game_specific_value overrides on top of the already-loaded
            // base configuration.
            const auto gamePath =
                Common::FS::GetUserPath(Common::FS::PathType::CustomConfigs) / (serial + ".json");

            if (!std::filesystem::exists(gamePath)) {
                return false;
            }

            std::ifstream in(gamePath);
            if (!in) {
                return false;
            }

            json gj;
            in >> gj;

            std::vector<std::string> changed;

            // ApplyGroupOverrides now correctly stores values as
            // game_specific_value (see make_override in the header).
            // ConfigMode::Default will then resolve them at getter call
            // time without ever touching the base values.
            ForEachGroup(*this, [&](auto& group, const char* section) {
                if (gj.contains(section)) {
                    ApplyGroupOverrides(group, gj.at(section), changed);
                }
            });

            PrintChangedSummary(changed);
            EmulatorState::GetInstance()->SetGameSpecifigConfigUsed(true);
            return true;
        }
    } catch (const std::exception& e) {
        LOG_DEBUG(Config, "Error loading settings: {}", e.what());
        return false;
    }
}

void EmulatorSettingsImpl::SetDefaultValues() {
    ForEachGroup(*this, [](auto& group, const char*) {
        group = std::remove_reference_t<decltype(group)>{};
    });
    ApplySysFwDir();
}

std::vector<std::string> EmulatorSettingsImpl::GetAllOverrideableKeys() const {
    std::vector<std::string> keys;
    ForEachGroup(*this, [&keys](const auto& group, const char*) {
        for (const auto& item : group.GetOverrideableFields()) {
            keys.push_back(item.key);
        }
    });
    return keys;
}

bool EmulatorSettingsImpl::IsOverrideable(std::string_view section, std::string_view key) const {
    bool found = false;
    ForEachGroup(*this, [&](const auto& group, const char* group_section) {
        if (section == group_section) {
            found = std::ranges::any_of(group.GetOverrideableFields(),
                                        [key](const auto& item) { return key == item.key; });
        }
    });
    return found;
}
