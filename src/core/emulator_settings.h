// SPDX-FileCopyrightText: Copyright 2025-2026 shadPS4 Emulator Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <nlohmann/json.hpp>
#include "common/logging/log.h"
#include "common/types.h"

#define EmulatorSettings (*EmulatorSettingsImpl::GetInstance())

enum class ConfigMode {
    Default,
    Global,
    Clean,
};

template <typename T>
struct Setting {
    T default_value{};
    T value{};
    std::optional<T> game_specific_value{};

    Setting() = default;
    // Single-argument ctor: initialises both default_value and value so
    // that CleanMode can always recover the intended factory default.
    /*implicit*/ Setting(T init) : default_value(std::move(init)), value(default_value) {}

    /// Return the active value under the given mode.
    T get(ConfigMode mode = ConfigMode::Default) const {
        switch (mode) {
        case ConfigMode::Default:
            return game_specific_value.value_or(value);
        case ConfigMode::Global:
            return value;
        case ConfigMode::Clean:
            return default_value;
        }
        return value;
    }

    /// Write v to the base layer.
    /// Set proper value as base or game_specific
    void set(const T& v, bool game_specific = false) {
        if (game_specific) {
            game_specific_value = v;
        } else {
            value = v;
        }
    }

    /// Discard the game-specific override; subsequent get(Default) will
    /// fall back to the base value.
    void reset_game_specific() {
        game_specific_value = std::nullopt;
    }
};

template <typename T>
void to_json(nlohmann::json& j, const Setting<T>& s) {
    j = s.value;
}

template <typename T>
void from_json(const nlohmann::json& j, Setting<T>& s) {
    s.value = j.get<T>();
}

struct OverrideItem {
    const char* key;
    std::function<void(void* group_ptr, const nlohmann::json& entry,
                       std::vector<std::string>& changed)>
        apply;
    /// The value the game has of its own, or nothing.
    std::function<std::optional<nlohmann::json>(const void* group_ptr)> get_game_specific;

    /// The global value.
    std::function<nlohmann::json(const void* group_ptr)> get_global;

    /// Clear game_specific_value for this field.
    std::function<void(void* group_ptr)> reset_game_specific;
};

template <typename Struct, typename T>
inline OverrideItem make_override(const char* key, Setting<T> Struct::* member) {
    return OverrideItem{
        key,
        [member, key](void* base, const nlohmann::json& entry, std::vector<std::string>& changed) {
            Struct* obj = reinterpret_cast<Struct*>(base);
            Setting<T>& dst = obj->*member;
            try {
                T newValue = entry.get<T>();
                if (dst.value != newValue) {
                    std::ostringstream oss;
                    oss << key << " ( " << dst.value << " -> " << newValue << " )";
                    changed.push_back(oss.str());
                }
                dst.game_specific_value = newValue;
            } catch (const std::exception& e) {
                LOG_ERROR(Config, "[make_override] error parsing {}: {}", key, e.what());
                LOG_ERROR(Config, "[make_override] Entry was: {}", entry.dump());
                LOG_ERROR(Config, "[make_override] Type name: {}", entry.type_name());
            }
        },

        // --- get_game_specific --------------------------------------
        [member](const void* base) -> std::optional<nlohmann::json> {
            const Struct* obj = reinterpret_cast<const Struct*>(base);
            const Setting<T>& src = obj->*member;
            if (!src.game_specific_value) {
                return std::nullopt;
            }
            return nlohmann::json(*src.game_specific_value);
        },

        // --- get_global ---------------------------------------------
        [member](const void* base) -> nlohmann::json {
            const Struct* obj = reinterpret_cast<const Struct*>(base);
            return nlohmann::json((obj->*member).value);
        },

        // --- reset_game_specific ------------------------------------
        [member](void* base) {
            Struct* obj = reinterpret_cast<Struct*>(base);
            (obj->*member).reset_game_specific();
        }};
}

// -------------------------------
// Support types
// -------------------------------
struct GameInstallDir {
    std::filesystem::path path;
    bool enabled;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(GameInstallDir, path, enabled)

// -------------------------------
// General settings
// -------------------------------
struct GeneralSettings {
    Setting<std::vector<GameInstallDir>> install_dirs;
    Setting<std::filesystem::path> addon_install_dir;
    // The PS5's root folder: its system modules, and the users with their save data and trophies.
    // Empty is the user folder's sys_fw.
    Setting<std::filesystem::path> sys_fw_dir;

    Setting<bool> show_fps_counter{false};
    // The system language, as sceSystemServiceParamGetInt gives it: 1 is English (US).
    Setting<int> console_language{1};
    // 0 is YYYY/MM/DD, 1 is DD/MM/YYYY and 2 is MM/DD/YYYY.
    Setting<int> date_format{1};
    // 0 is 12 hours and 1 is 24.
    Setting<int> time_format{1};
    // A city's name such as "Europe/Athens". Empty is the host's.
    Setting<std::string> time_zone{""};
    Setting<bool> summertime_auto{true};
    // In percent.
    Setting<int> volume_slider{100};
    Setting<bool> trophy_popup_disabled{false};
    // In seconds.
    Setting<double> trophy_notification_duration{6.0};
    // "right", "left", "top" or "bottom".
    Setting<std::string> trophy_notification_side{"right"};
    // Only for Windows.
    Setting<bool> redzone_patches{true};

    std::vector<OverrideItem> GetOverrideableFields() const {
        return std::vector<OverrideItem>{
            make_override<GeneralSettings>("show_fps_counter", &GeneralSettings::show_fps_counter),
            make_override<GeneralSettings>("console_language", &GeneralSettings::console_language),
            make_override<GeneralSettings>("date_format", &GeneralSettings::date_format),
            make_override<GeneralSettings>("time_format", &GeneralSettings::time_format),
            make_override<GeneralSettings>("time_zone", &GeneralSettings::time_zone),
            make_override<GeneralSettings>("summertime_auto", &GeneralSettings::summertime_auto),
            make_override<GeneralSettings>("volume_slider", &GeneralSettings::volume_slider),
            make_override<GeneralSettings>("trophy_popup_disabled",
                                           &GeneralSettings::trophy_popup_disabled),
            make_override<GeneralSettings>("trophy_notification_duration",
                                           &GeneralSettings::trophy_notification_duration),
            make_override<GeneralSettings>("trophy_notification_side",
                                           &GeneralSettings::trophy_notification_side),
            make_override<GeneralSettings>("redzone_patches", &GeneralSettings::redzone_patches),
        };
    }
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(GeneralSettings, install_dirs, addon_install_dir, sys_fw_dir,
                                   show_fps_counter, console_language, date_format, time_format,
                                   time_zone, summertime_auto, volume_slider, trophy_popup_disabled,
                                   trophy_notification_duration, trophy_notification_side,
                                   redzone_patches)

// -------------------------------
// Log settings
// -------------------------------
struct LogSettings {
    Setting<bool> append{false}; // specific
    Setting<bool> enable{true};  // specific
    Setting<std::string> filter{""};
    // spdlog level name that forces a flush; empty leaves the emulator's own default.
    Setting<std::string> flush_level{""};
    Setting<u32> max_skip_duration{5'000};
    Setting<bool> separate{false}; // specific
    Setting<unsigned long long> size_limit{100_MB};
    Setting<bool> skip_duplicate{true};
    Setting<bool> sync{true};
#ifdef _WIN32
    Setting<std::string> type{"wincolor"};
#endif

    // return a vector of override descriptors (runtime, but tiny)
    std::vector<OverrideItem> GetOverrideableFields() const {
        return std::vector<OverrideItem>{
            make_override<LogSettings>("append", &LogSettings::append),
            make_override<LogSettings>("enable", &LogSettings::enable),
            make_override<LogSettings>("filter", &LogSettings::filter),
            make_override<LogSettings>("flush_level", &LogSettings::flush_level),
            make_override<LogSettings>("max_skip_duration", &LogSettings::max_skip_duration),
            make_override<LogSettings>("separate", &LogSettings::separate),
            make_override<LogSettings>("size_limit", &LogSettings::size_limit),
            make_override<LogSettings>("skip_duplicate", &LogSettings::skip_duplicate),
            make_override<LogSettings>("sync", &LogSettings::sync),
#ifdef _WIN32
            make_override<LogSettings>("type", &LogSettings::type),
#endif
        };
    }
};
#ifdef _WIN32
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(LogSettings, append, enable, filter, flush_level,
                                   max_skip_duration, separate, size_limit, skip_duplicate, sync,
                                   type)
#else
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(LogSettings, append, enable, filter, flush_level,
                                   max_skip_duration, separate, size_limit, skip_duplicate, sync)
#endif

// -------------------------------
// Debug settings
// -------------------------------
struct DebugSettings {
    Setting<std::string> config_version{""};
    Setting<bool> log_exceptions{false};
    Setting<bool> shader_collect{false};
    Setting<bool> aslr{false};
    // 0 is a new seed for each run.
    Setting<u32> aslr_seed{0};

    // config_version is bookkeeping, not a per-game override.
    std::vector<OverrideItem> GetOverrideableFields() const {
        return std::vector<OverrideItem>{
            make_override<DebugSettings>("log_exceptions", &DebugSettings::log_exceptions),
            make_override<DebugSettings>("shader_collect", &DebugSettings::shader_collect),
            make_override<DebugSettings>("aslr", &DebugSettings::aslr),
            make_override<DebugSettings>("aslr_seed", &DebugSettings::aslr_seed),
        };
    }
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(DebugSettings, config_version, log_exceptions, shader_collect,
                                   aslr, aslr_seed)

// -------------------------------
// Input settings
// -------------------------------
struct InputSettings {
    // When the cursor is hidden: 0 is never, 1 when it's idle and 2 always.
    Setting<int> cursor_state{1};
    // In seconds.
    Setting<int> cursor_hide_timeout{5};
    Setting<bool> is_circle_enter{false};

    std::vector<OverrideItem> GetOverrideableFields() const {
        return std::vector<OverrideItem>{
            make_override<InputSettings>("cursor_state", &InputSettings::cursor_state),
            make_override<InputSettings>("cursor_hide_timeout",
                                         &InputSettings::cursor_hide_timeout),
            make_override<InputSettings>("is_circle_enter", &InputSettings::is_circle_enter),
        };
    }
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(InputSettings, cursor_state, cursor_hide_timeout,
                                   is_circle_enter)

// -------------------------------
// Audio settings
// -------------------------------
struct AudioSettings {
    // 0 is SDL and 1 is OpenAL.
    Setting<u32> audio_backend{0};
    // A device's name, "Default Device" or "None".
    Setting<std::string> sdl_main_output_device{"Default Device"};
    Setting<std::string> sdl_padSpk_output_device{"Default Device"};
    // A recording device's name, "Default Device" or "None".
    Setting<std::string> sdl_mic_device{"Default Device"};
    Setting<std::string> openal_main_output_device{"Default Device"};
    Setting<std::string> openal_padSpk_output_device{"Default Device"};
    Setting<std::string> openal_mic_device{"Default Device"};
    // 0 is automatic, 1 on and 2 off.
    Setting<u32> openal_hrtf{0};
    // 0 is automatic, 1 stereo, 2 quadraphonic, 3 5.1 and 4 7.1.
    Setting<u32> openal_output_mode{0};

    std::vector<OverrideItem> GetOverrideableFields() const {
        return std::vector<OverrideItem>{
            make_override<AudioSettings>("audio_backend", &AudioSettings::audio_backend),
            make_override<AudioSettings>("sdl_main_output_device",
                                         &AudioSettings::sdl_main_output_device),
            make_override<AudioSettings>("sdl_padSpk_output_device",
                                         &AudioSettings::sdl_padSpk_output_device),
            make_override<AudioSettings>("sdl_mic_device", &AudioSettings::sdl_mic_device),
            make_override<AudioSettings>("openal_main_output_device",
                                         &AudioSettings::openal_main_output_device),
            make_override<AudioSettings>("openal_padSpk_output_device",
                                         &AudioSettings::openal_padSpk_output_device),
            make_override<AudioSettings>("openal_mic_device", &AudioSettings::openal_mic_device),
            make_override<AudioSettings>("openal_hrtf", &AudioSettings::openal_hrtf),
            make_override<AudioSettings>("openal_output_mode", &AudioSettings::openal_output_mode),
        };
    }
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(AudioSettings, audio_backend, sdl_main_output_device,
                                   sdl_padSpk_output_device, sdl_mic_device,
                                   openal_main_output_device, openal_padSpk_output_device,
                                   openal_mic_device, openal_hrtf, openal_output_mode)

// -------------------------------
// GPU settings
// -------------------------------
struct GPUSettings {
    Setting<u32> window_width{1280};
    Setting<u32> window_height{720};
    Setting<bool> null_gpu{false};
    Setting<bool> full_screen{false};
    // "Windowed" is a borderless window and "Fullscreen" is exclusive.
    Setting<std::string> full_screen_mode{"Windowed"};
    // "Mailbox", "Fifo" or "Immediate".
    Setting<std::string> present_mode{"Mailbox"};
    Setting<bool> dump_shaders{false};
    Setting<bool> direct_memory_access_enabled{false};
    // 0 is disabled, 1 relaxed and 2 precise.
    Setting<u32> readbacks_mode{0};
    Setting<bool> readback_linear_images_enabled{false};
    // Only for Linux.
    Setting<bool> userfaultfd{false};
    // 0 submits only at the end.
    Setting<u32> submit_draw_interval{0};

    std::vector<OverrideItem> GetOverrideableFields() const {
        return std::vector<OverrideItem>{
            make_override<GPUSettings>("window_width", &GPUSettings::window_width),
            make_override<GPUSettings>("window_height", &GPUSettings::window_height),
            make_override<GPUSettings>("null_gpu", &GPUSettings::null_gpu),
            make_override<GPUSettings>("full_screen", &GPUSettings::full_screen),
            make_override<GPUSettings>("full_screen_mode", &GPUSettings::full_screen_mode),
            make_override<GPUSettings>("present_mode", &GPUSettings::present_mode),
            make_override<GPUSettings>("dump_shaders", &GPUSettings::dump_shaders),
            make_override<GPUSettings>("direct_memory_access_enabled",
                                       &GPUSettings::direct_memory_access_enabled),
            make_override<GPUSettings>("readbacks_mode", &GPUSettings::readbacks_mode),
            make_override<GPUSettings>("readback_linear_images_enabled",
                                       &GPUSettings::readback_linear_images_enabled),
            make_override<GPUSettings>("userfaultfd", &GPUSettings::userfaultfd),
            make_override<GPUSettings>("submit_draw_interval", &GPUSettings::submit_draw_interval),
        };
    }
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(GPUSettings, window_width, window_height, null_gpu, full_screen,
                                   full_screen_mode, present_mode, dump_shaders,
                                   direct_memory_access_enabled, readbacks_mode,
                                   readback_linear_images_enabled, userfaultfd,
                                   submit_draw_interval)

// -------------------------------
// Vulkan settings
// -------------------------------
struct VulkanSettings {
    // The device's index; -1 picks the best one.
    Setting<s32> gpu_id{-1};
    Setting<bool> vkvalidation_enabled{false};
    Setting<bool> vkhost_markers{false};
    Setting<bool> vkguest_markers{false};
    Setting<bool> vkcrash_diagnostic_enabled{false};
    Setting<bool> pipeline_cache_enabled{true};

    std::vector<OverrideItem> GetOverrideableFields() const {
        return std::vector<OverrideItem>{
            make_override<VulkanSettings>("gpu_id", &VulkanSettings::gpu_id),
            make_override<VulkanSettings>("vkvalidation_enabled",
                                          &VulkanSettings::vkvalidation_enabled),
            make_override<VulkanSettings>("vkhost_markers", &VulkanSettings::vkhost_markers),
            make_override<VulkanSettings>("vkguest_markers", &VulkanSettings::vkguest_markers),
            make_override<VulkanSettings>("vkcrash_diagnostic_enabled",
                                          &VulkanSettings::vkcrash_diagnostic_enabled),
            make_override<VulkanSettings>("pipeline_cache_enabled",
                                          &VulkanSettings::pipeline_cache_enabled),
        };
    }
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(VulkanSettings, gpu_id, vkvalidation_enabled, vkhost_markers,
                                   vkguest_markers, vkcrash_diagnostic_enabled,
                                   pipeline_cache_enabled)

// -------------------------------
// Main manager
// -------------------------------
class EmulatorSettingsImpl {
public:
    EmulatorSettingsImpl();

    static std::shared_ptr<EmulatorSettingsImpl> GetInstance();
    static void SetInstance(std::shared_ptr<EmulatorSettingsImpl> instance);

    bool Save(const std::string& serial = "");
    bool Load(const std::string& serial = "");
    void SetDefaultValues();

    // Config mode
    ConfigMode GetConfigMode() const {
        return m_configMode;
    }
    void SetConfigMode(ConfigMode mode) {
        m_configMode = mode;
    }

    //
    // Game-specific override management
    /// Clears all per-game overrides.  Call this when a game exits so
    /// the emulator reverts to global settings.
    void ClearGameSpecificOverrides();

    /// Reset a single field's game-specific override by its JSON ke
    void ResetGameSpecificValue(const std::string& key);

    // general accessors
    bool AddGameInstallDir(const std::filesystem::path& dir, bool enabled = true);
    std::vector<std::filesystem::path> GetGameInstallDirs() const;
    void SetAllGameInstallDirs(const std::vector<GameInstallDir>& dirs);
    void RemoveGameInstallDir(const std::filesystem::path& dir);
    void SetGameInstallDirEnabled(const std::filesystem::path& dir, bool enabled);
    void SetGameInstallDirs(const std::vector<std::filesystem::path>& dirs_config);
    const std::vector<bool> GetGameInstallDirsEnabled();
    const std::vector<GameInstallDir>& GetAllGameInstallDirs() const;

    std::filesystem::path GetSysFwDir();
    void SetSysFwDir(const std::filesystem::path& dir);
    std::filesystem::path GetAddonInstallDir();
    void SetAddonInstallDir(const std::filesystem::path& dir);

private:
    GeneralSettings m_general{};
    LogSettings m_log{};
    DebugSettings m_debug{};
    InputSettings m_input{};
    AudioSettings m_audio{};
    GPUSettings m_gpu{};
    VulkanSettings m_vulkan{};
    ConfigMode m_configMode{ConfigMode::Default};

    // Makes it the PS5's root folder, for the users' paths.
    void ApplySysFwDir();

    // Calls func with each group and its section's name.
    template <typename Self, typename Func>
    static void ForEachGroup(Self& self, Func&& func) {
        func(self.m_general, "General");
        func(self.m_log, "Log");
        func(self.m_debug, "Debug");
        func(self.m_input, "Input");
        func(self.m_audio, "Audio");
        func(self.m_gpu, "GPU");
        func(self.m_vulkan, "Vulkan");
    }

    static std::shared_ptr<EmulatorSettingsImpl> s_instance;
    static std::mutex s_mutex;

    /// Apply overrideable fields from groupJson into group.game_specific_value.
    template <typename Group>
    void ApplyGroupOverrides(Group& group, const nlohmann::json& groupJson,
                             std::vector<std::string>& changed) {
        for (auto& item : group.GetOverrideableFields()) {
            if (!groupJson.contains(item.key))
                continue;
            item.apply(&group, groupJson.at(item.key), changed);
        }
    }

    // Writes the game's own values from group into its section of the game's file. The dialog sets
    // every field, so one that's the same as the global value isn't the game's own, unless the file
    // has it already. The keys this launcher doesn't know are kept.
    template <typename Group>
    static void SaveGroupGameSpecific(const Group& group, nlohmann::json& root,
                                      const char* section) {
        nlohmann::json out = nlohmann::json::object();
        if (root.contains(section) && root[section].is_object()) {
            out = root[section];
        }
        for (auto& item : group.GetOverrideableFields()) {
            const auto value = item.get_game_specific(&group);
            if (!value) {
                out.erase(item.key);
            } else if (out.contains(item.key) || *value != item.get_global(&group)) {
                out[item.key] = *value;
            }
        }
        if (out.empty()) {
            root.erase(section);
        } else {
            root[section] = std::move(out);
        }
    }

    // Discard every game-specific override in group.
    template <typename Group>
    static void ClearGroupOverrides(Group& group) {
        for (auto& item : group.GetOverrideableFields())
            item.reset_game_specific(&group);
    }

    static void PrintChangedSummary(const std::vector<std::string>& changed);

public:
    // Whether a game can have its own value for the setting in the section.
    bool IsOverrideable(std::string_view section, std::string_view key) const;
    std::vector<std::string> GetAllOverrideableKeys() const;

#define SETTING_FORWARD(group, Name, field)                                                        \
    auto Get##Name() const {                                                                       \
        return (group).field.get(m_configMode);                                                    \
    }                                                                                              \
    void Set##Name(const decltype((group).field.value)& v, bool specific = false) {                \
        (group).field.set(v, specific);                                                            \
    }
#define SETTING_FORWARD_BOOL(group, Name, field)                                                   \
    bool Is##Name() const {                                                                        \
        return (group).field.get(m_configMode);                                                    \
    }                                                                                              \
    void Set##Name(bool v, bool specific = false) {                                                \
        (group).field.set(v, specific);                                                            \
    }
#define SETTING_FORWARD_BOOL_READONLY(group, Name, field)                                          \
    bool Is##Name() const {                                                                        \
        return (group).field.get(m_configMode);                                                    \
    }

    // General settings
    SETTING_FORWARD_BOOL(m_general, ShowFpsCounter, show_fps_counter)
    SETTING_FORWARD(m_general, ConsoleLanguage, console_language)
    SETTING_FORWARD(m_general, DateFormat, date_format)
    SETTING_FORWARD(m_general, TimeFormat, time_format)
    SETTING_FORWARD(m_general, TimeZone, time_zone)
    SETTING_FORWARD_BOOL(m_general, SummertimeAuto, summertime_auto)
    SETTING_FORWARD(m_general, VolumeSlider, volume_slider)
    SETTING_FORWARD_BOOL(m_general, TrophyPopupDisabled, trophy_popup_disabled)
    SETTING_FORWARD(m_general, TrophyNotificationDuration, trophy_notification_duration)
    SETTING_FORWARD(m_general, TrophyNotificationSide, trophy_notification_side)
    SETTING_FORWARD_BOOL(m_general, RedzonePatches, redzone_patches)

    // Log settings
    SETTING_FORWARD_BOOL(m_log, LogAppend, append)
    SETTING_FORWARD_BOOL(m_log, LogEnable, enable)
    SETTING_FORWARD(m_log, LogFilter, filter)
    SETTING_FORWARD(m_log, LogFlushLevel, flush_level)
    SETTING_FORWARD(m_log, LogMaxSkipDuration, max_skip_duration)
    SETTING_FORWARD_BOOL(m_log, LogSeparate, separate)
    SETTING_FORWARD(m_log, LogSizeLimit, size_limit)
    SETTING_FORWARD_BOOL(m_log, LogSkipDuplicate, skip_duplicate)
    SETTING_FORWARD_BOOL(m_log, LogSync, sync)
#ifdef _WIN32
    SETTING_FORWARD(m_log, LogType, type)
#endif

    // Debug settings
    SETTING_FORWARD(m_debug, ConfigVersion, config_version)
    SETTING_FORWARD_BOOL(m_debug, LogExceptions, log_exceptions)
    SETTING_FORWARD_BOOL(m_debug, ShaderCollect, shader_collect)
    SETTING_FORWARD_BOOL(m_debug, Aslr, aslr)
    SETTING_FORWARD(m_debug, AslrSeed, aslr_seed)

    // Input settings
    SETTING_FORWARD(m_input, CursorState, cursor_state)
    SETTING_FORWARD(m_input, CursorHideTimeout, cursor_hide_timeout)
    SETTING_FORWARD_BOOL(m_input, CircleEnter, is_circle_enter)

    // Audio settings
    SETTING_FORWARD(m_audio, AudioBackend, audio_backend)
    SETTING_FORWARD(m_audio, SdlMainOutputDevice, sdl_main_output_device)
    SETTING_FORWARD(m_audio, SdlMicDevice, sdl_mic_device)
    SETTING_FORWARD(m_audio, OpenALMicDevice, openal_mic_device)
    SETTING_FORWARD(m_audio, SdlPadSpkOutputDevice, sdl_padSpk_output_device)
    SETTING_FORWARD(m_audio, OpenALMainOutputDevice, openal_main_output_device)
    SETTING_FORWARD(m_audio, OpenALPadSpkOutputDevice, openal_padSpk_output_device)
    SETTING_FORWARD(m_audio, OpenALHrtf, openal_hrtf)
    SETTING_FORWARD(m_audio, OpenALOutputMode, openal_output_mode)

    // GPU settings
    SETTING_FORWARD(m_gpu, WindowWidth, window_width)
    SETTING_FORWARD(m_gpu, WindowHeight, window_height)
    SETTING_FORWARD_BOOL(m_gpu, NullGpu, null_gpu)
    SETTING_FORWARD_BOOL(m_gpu, FullScreen, full_screen)
    SETTING_FORWARD(m_gpu, FullScreenMode, full_screen_mode)
    SETTING_FORWARD(m_gpu, PresentMode, present_mode)
    SETTING_FORWARD_BOOL(m_gpu, DumpShaders, dump_shaders)
    SETTING_FORWARD_BOOL(m_gpu, DirectMemoryAccessEnabled, direct_memory_access_enabled)
    SETTING_FORWARD(m_gpu, ReadbacksMode, readbacks_mode)
    SETTING_FORWARD_BOOL(m_gpu, ReadbackLinearImagesEnabled, readback_linear_images_enabled)
    SETTING_FORWARD_BOOL(m_gpu, Userfaultfd, userfaultfd)
    SETTING_FORWARD(m_gpu, SubmitDrawInterval, submit_draw_interval)

    // Vulkan settings
    SETTING_FORWARD(m_vulkan, GpuId, gpu_id)
    SETTING_FORWARD_BOOL(m_vulkan, VkValidationEnabled, vkvalidation_enabled)
    SETTING_FORWARD_BOOL(m_vulkan, VkHostMarkers, vkhost_markers)
    SETTING_FORWARD_BOOL(m_vulkan, VkGuestMarkers, vkguest_markers)
    SETTING_FORWARD_BOOL(m_vulkan, VkCrashDiagnosticEnabled, vkcrash_diagnostic_enabled)
    SETTING_FORWARD_BOOL(m_vulkan, PipelineCacheEnabled, pipeline_cache_enabled)

#undef SETTING_FORWARD
#undef SETTING_FORWARD_BOOL
#undef SETTING_FORWARD_BOOL_READONLY
};
