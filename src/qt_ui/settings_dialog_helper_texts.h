// SPDX-FileCopyrightText: Copyright 2025-2026 shadLauncher4 Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QObject>
#include <QString>

class SettingsDialogHelperTexts : public QObject {
    Q_OBJECT

public:
    SettingsDialogHelperTexts();

    const struct settings {
        // clang-format off
        //general
        const QString general_updater = tr("GUI Updates:\\nRelease: Official versions released every month that may be very outdated, but are more reliable and tested.\\nNightly: Development versions that have all the latest features and fixes, but may contain bugs and are less stable.\\n\\n*This update applies only to the Qt user interface. To update the emulator core, please use the 'Version Manager' menu.");
        const QString general_updater_check_startup = tr("Check for Updates at Startup:\\nAutomatically check for a new launcher version each time it starts.");
        const QString general_updater_changelog = tr("Always Show Changelog:\\nDisplay the changelog dialog after installing an update, even for minor releases.");
        const QString general_updater_check_now = tr("Check for Updates:\\nManually check right now for a newer launcher version.");
        //paths
        const QString paths_gameDir = tr("Game Folders:\\nThe list of folders to check for installed games.");
        const QString paths_gameDir_add = tr("Add Folder:\\nAdd a new folder to the list of game installation folders.");
        const QString paths_gameDir_remove = tr("Remove Folder:\\nRemove the selected folder from the list of game installation folders.");
        const QString paths_dlcDir = tr("DLC Path:\\nThe folder where game DLC is loaded from.");
        const QString paths_dlcDir_browse = tr("Browse:\\nBrowse for a folder to set as the DLC path.");
        const QString paths_sysFwDir = tr("System Firmware Folder:\\nThe console's root folder. System modules go to system/common/lib, system/priv/lib and system_ex/common_ex/lib in it.\\nThe users' save data and trophies are in it too: with another folder, games don't have those of this one.");
        const QString paths_sysFwDir_browse = tr("Browse:\\nBrowse for a folder to set as the System Firmware folder.");
        //log
        const QString log_filter = tr("Log Filter:\\nFilters the log to only print specific information.\\nExamples: \"Core:Debug\" \"Lib.Pad:Debug Common.Filesystem:Error\" \"*:Critical\"\\nLevels: trace, debug, info, warning, error, critical, off - in this order, a specific level silences all levels preceding it in the list and logs every level after it.");
        const QString log_enable = tr("Enable Logging:\\nEnables logging.\\nDo not change this if you do not know what you're doing!\\nWhen asking for help, make sure this setting is ENABLED.");
        const QString log_open_location = tr("Open Log Location:\\nOpen the folder where the log file is saved.");
        const QString log_separate_files = tr("Separate Log Files:\\nWrites a separate logfile for each game.");
        const QString log_sync = tr("Log Sync:\\nSwitch between sync (order) or async (performance).");
        const QString log_skip_duplicate = tr("Log Skip Duplicate:\\nSave storage by avoiding writing log that is identical.");
        const QString log_max_skip_duration = tr("Log Max Skip Duration:\\nInterval without writing same lines (ms) - only if 'Log Skip Duplicate' enabled.");
        const QString log_size_limit = tr("Log Size Limit:\\nMaximum size of log files (bytes).");
        const QString log_append = tr("Log Append:\\nAppend to existing logs.");
        const QString log_type = tr("Log Type:\\nChoose between wincolor or msvc log types.\\nwincolor: Default logging for Windows\\nmsvc: Logging for debugging");
        const QString log_section = tr("Log:\\nSettings that control what gets logged and how log files are written.");
        const QString log_flush_level = tr("Log Flush Level:\\nMessages at or above this level are written to the log file immediately instead of being buffered.\\n(default) leaves the emulator's own behavior unchanged.");
        const QString log_classes = tr("Recommended Classes...:\\nSet a level per log class from a list, with the classes most useful for troubleshooting marked. Builds the Log Filter for you.");
        const QString log_presets = tr("Load Presets...:\\nChoose from a list of common log filter presets instead of typing one by hand.");
        //gui
        const QString general_scan_depth_combo = tr("Directory Scan Depth:\\nSet the maximum depth when scanning for games in the specified game folders.\\n1 means one level of subfolders is scanned, and so on.");
        const QString gui_music = tr("Play Title Music:\\nIf a game supports it, enable playing special music when selecting the game in the GUI.");
        const QString gui_music_volume = tr("Music Volume:\\nAdjust the volume of the background/title music played in the GUI.");
        const QString gui_theme = tr("Theme:\\nChoose the stylesheet used for the launcher's interface. Drop .qss stylesheet files into the \"themes\" folder inside your user data directory to add custom themes.");
        const QString gui_background_image = tr("Background Image:\\nControl the opacity of the game background image.");
        const QString gui_show_background_image = tr("Show Background Image:\\nDisplay a background image behind the game list. Use the Opacity slider below to control how visible it is.");
        //system
        const QString system_language = tr("Language:\nThe console's language, which games use when they support it. It doesn't change the launcher's language.");
        const QString system_date_format = tr("Date Format:\nHow games write dates.");
        const QString system_time_format = tr("Time Format:\nWhether games write times with 12 or 24 hours.");
        const QString system_time_zone = tr("Time Zone:\nThe console's time zone. Type to search for a city.");
        const QString system_summertime = tr("Adjust for Daylight Saving Time:\nUses daylight saving time when the time zone has it.");
        const QString system_trophy_disabled = tr("Disable Trophy Notifications:\nDoesn't show a notification when a trophy is earned. The trophy is still earned.");
        const QString system_trophy_side = tr("Position:\nThe side of the screen that trophy notifications come from.");
        const QString system_trophy_duration = tr("Duration:\nHow long a trophy notification stays on the screen, in seconds.");
        //graphics
        const QString gpu_device = tr("Device:\nThe graphics card that runs the games. Automatic picks the best one.");
        const QString gpu_window_size = tr("Window Size:\nThe size of the game's window, in pixels. It doesn't change the resolution games render at.");
        const QString gpu_full_screen = tr("Start in Full Screen:\nGames start in full screen instead of in a window.");
        const QString gpu_full_screen_mode = tr("Full Screen Mode:\nBorderless: a window that covers the screen, for fast switching to other windows.\nExclusive: the game takes over the screen.");
        const QString gpu_present_mode = tr("Present Mode:\nMailbox: no tearing, with the newest frame shown at each refresh.\nFifo (VSync): no tearing, with every frame shown in order. Fifo is also used if the device doesn't support the chosen mode.\nImmediate: the lowest delay, but the picture can tear.");
        const QString gpu_fps_counter = tr("Show FPS Counter:\nShows the frame rate over the game.");
        const QString gpu_readbacks = tr("Readbacks:\nWhether games can read what the GPU wrote to memory. Some games need it to display or behave correctly, but it lowers performance.\nPrecise is the most accurate and the slowest.");
        const QString gpu_readback_images = tr("Read Back Linear Images:\nAlso lets games read the linear images that the GPU wrote. It can lower performance.");
        const QString gpu_dma = tr("Direct Memory Access:\nLets shaders read any memory through its address, if the device supports it. Some games need it, but it can lower performance.");
        const QString gpu_submit_interval = tr("Submit Interval:\nThe number of draws after which work is sent to the graphics card.\nAutomatic sends it only when the game's own work ends.");
        const QString gpu_userfaultfd = tr("Track Memory with userfaultfd:\nFollows the game's memory writes with Linux's userfaultfd instead of signals.");
        const QString gpu_shader_cache = tr("Shader Cache:\nSaves each game's compiled shaders and loads them the next time it starts, so that it stutters less. A new version of shadPS5 or of the graphics driver makes the cache anew. To delete it, right-click the game.");
        //audio
        const QString audio_volume = tr("Volume:\nThe volume of the games. Above 100% the sound can distort.\nIf a game is running, it changes when you apply or save.");
        const QString audio_backend = tr("Backend:\nThe library that plays the sound. OpenAL can also play surround sound over headphones (HRTF).");
        const QString audio_mic_device = tr("Microphone:\nThe microphone that games hear. It is only used while a game has it open.\nWith None, games hear silence. Bluetooth headphones can sound worse while their microphone is used: choose None or another microphone then.");
        const QString audio_main_device = tr("Main Device:\nThe device that plays the games' sound.");
        const QString audio_padspk_device = tr("Controller Speaker:\nThe device that plays what games send to the controller's speaker.");
        const QString audio_openal_main_device = tr("Main Device:\nThe device that plays the games' sound. OpenAL can know a device by another name than the one in the list: shadPS5 then uses the default device and writes this in its log. You can type a name.");
        const QString audio_openal_padspk_device = tr("Controller Speaker:\nThe device that plays what games send to the controller's speaker. You can type a name.");
        const QString audio_openal_mic_device = tr("Microphone:\nThe microphone that games hear. It is only used while a game has it open.\nWith None, games hear silence. You can type a name. Bluetooth headphones can sound worse while their microphone is used: choose None or another microphone then.");
        const QString audio_openal_hrtf = tr("HRTF:\nSurround sound over headphones. Automatic uses it when OpenAL detects headphones.");
        const QString audio_openal_output = tr("Speakers:\nThe speakers that the sound is mixed for.");
        //input
        const QString input_cursor = tr("Hide Cursor:\nWhen the mouse cursor is hidden over the game.");
        const QString input_cursor_timeout = tr("Hide After:\nHow long the cursor stays when it doesn't move, in seconds.");
        const QString input_circle_enter = tr("Confirm with the Circle Button:\nCircle confirms and cross cancels in the console's dialogs, as on Japanese consoles.");
        //debug
        const QString debug_vk_validation = tr("Enable Validation Layers:\nChecks how Vulkan is used and logs the errors. It needs the Vulkan SDK and makes games much slower.");
        const QString debug_vk_crash = tr("Enable Crash Diagnostics:\nLogs what the graphics card was doing when it stopped responding.");
        const QString debug_vk_host = tr("Host Markers:\nLabels the emulator's own work for graphics debuggers such as RenderDoc.");
        const QString debug_vk_guest = tr("Guest Markers:\nLabels the game's work for graphics debuggers such as RenderDoc.");
        const QString debug_dump_shaders = tr("Dump Shaders:\nWrites the game's shaders to files in the user folder.");
        const QString debug_shader_collect = tr("Collect Shaders:\nKeeps the game's shaders for the shader list in the emulator's developer tools.");
        const QString debug_null_gpu = tr("Null GPU:\nDoesn't draw the game. Do not enable it to play.");
        const QString debug_log_exceptions = tr("Log Exceptions:\nLogs the C++ exceptions that the game throws, with their type and where they come from.");
        const QString debug_redzone = tr("Protect the Red Zone:\nKeeps the data that games have below their stack pointers from being overwritten by Windows. Games take longer to load with it, but can crash without it.");
        const QString debug_aslr = tr("Randomize Addresses:\nPuts the game's memory at other addresses in each run, as the console does. Otherwise they are always the same.");
        const QString debug_aslr_seed = tr("Seed:\nUses the addresses of an earlier run again: its seed is in the log.");
        //compatibility
        const QString compat_section = tr("Compatibility:\\nSettings for displaying and updating the game compatibility database.");
        const QString compat_check_on_startup = tr("Update Compatibility On Startup:\\nAutomatically update the compatibility database when shadPS4 starts.");
        const QString compat_update_button = tr("Update Compatibility Database:\\nImmediately update the compatibility database.");
        // clang-format on
    } settings;
};
