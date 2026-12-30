// SPDX-FileCopyrightText: Copyright 2021 yuzu Emulator Project
// SPDX-FileCopyrightText: Copyright 2024-2026 shadPS4 Emulator Project
// SPDX-FileCopyrightText: Copyright 2025-2026 shadLauncher4 Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <unordered_map>
#include "common/path_util.h"
#include "core/file_sys/game_backend.h"

namespace Common::FS {

namespace fs = std::filesystem;

static void CreatePs5Folders(const fs::path& root) {
    for (const char* dir : {"system/common/lib", "system/priv/lib", "system_ex/common_ex/lib",
                            "system_data", HOME_DIR}) {
        std::error_code ec;
        fs::create_directories(root / dir, ec);
    }
}

static auto UserPaths = [] {
    auto user_dir = std::filesystem::current_path() / "user";

    std::unordered_map<PathType, fs::path> paths;

    const auto create_path = [&](PathType shad_path, const fs::path& new_path) {
        std::filesystem::create_directory(new_path);
        paths.insert_or_assign(shad_path, new_path);
    };

    create_path(PathType::UserDir, user_dir);
    create_path(PathType::VersionDir, user_dir / VERSION_DIR);
    create_path(PathType::AddonDir, user_dir / ADDON_DIR);
    CreatePs5Folders(user_dir / PS5_DIR);
    create_path(PathType::Ps5Dir, user_dir / PS5_DIR);
    create_path(PathType::HomeDir, user_dir / PS5_DIR / HOME_DIR);
    create_path(PathType::LogDir, user_dir / LOG_DIR);
    create_path(PathType::CustomConfigs, user_dir / CUSTOM_CONFIGS);
    create_path(PathType::CustomInputConfigs, user_dir / CUSTOM_INPUT_CONFIGS);
    create_path(PathType::CustomTrophy, user_dir / CUSTOM_TROPHY);
    create_path(PathType::PatchesDir, user_dir / PATCHES_DIR);
    create_path(PathType::CheatsDir, user_dir / CHEATS_DIR);
    create_path(PathType::CacheDir, user_dir / CACHE_DIR);
    create_path(PathType::FontsDir, user_dir / FONTS_DIR);
    create_path(PathType::ThemesDir, user_dir / THEMES_DIR);

    return paths;
}();

void SetPs5Root(const fs::path& root) {
    CreatePs5Folders(root);
    UserPaths.insert_or_assign(PathType::Ps5Dir, root);
    UserPaths.insert_or_assign(PathType::HomeDir, root / HOME_DIR);
}

const fs::path& GetUserPath(PathType shad_path) {
    return UserPaths.at(shad_path);
}

std::filesystem::path PathFromQString(const QString& path) {
#ifdef _WIN32
    return std::filesystem::path(path.toStdWString());
#else
    return std::filesystem::path(path.toStdString());
#endif
}

void PathToQString(QString& result, const std::filesystem::path& path) {
#ifdef _WIN32
    result = QString::fromStdWString(path.wstring());
#else
    result = QString::fromStdString(path.string());
#endif
}

QString QStringFromPath(const std::filesystem::path& path) {
    return QString::fromStdString(path.string());
}

std::string PathToUTF8String(const std::filesystem::path& path) {
    const auto u8_string = path.u8string();
    return std::string{u8_string.begin(), u8_string.end()};
}

std::optional<fs::path> FindParamPath(const fs::path& sce_sys_dir) {
    if (auto json = sce_sys_dir / "param.json"; fs::exists(json)) {
        return json;
    }
    return std::nullopt;
}

std::optional<fs::path> FindGameByID(const fs::path& dir, const std::string& game_id,
                                     int max_depth) {
    if (max_depth < 0) {
        return std::nullopt;
    }

    // A game lives either in a folder named <game_id>, in a "<game_id>.zar"
    // archive holding that same layout, or in a "<game_id>.pkg" package. HasParamFile() looks for
    // sce_sys/param.json through the game backend, so the packed game is
    // recognised the same way the unpacked one is.

    // Check if this is the game we're looking for
    if (dir.filename() == game_id && Core::FileSys::HasParamFile(dir)) {
        return dir;
    }

    // Look for the game as a child of this directory. An unpacked "<game_id>/"
    // folder is preferred over a packed "<game_id>.zar" sibling: converting a
    // game to an archive offers to keep the original, so both can be present,
    // and only the folder can accept an update merged into it.
    {
        std::error_code dir_ec;
        if (const auto folder_candidate = dir / game_id;
            fs::is_directory(folder_candidate, dir_ec) && !dir_ec &&
            Core::FileSys::HasParamFile(folder_candidate)) {
            return folder_candidate;
        }

        // The ZArchive packs the whole game folder (including sce_sys/param.json)
        // into a single read-only file instead of a directory.
        if (const auto zar_candidate = dir / (game_id + ".zar");
            Core::FileSys::IsZArchiveFile(zar_candidate) &&
            Core::FileSys::HasParamFile(zar_candidate)) {
            return zar_candidate;
        }

        // A PS5 package is read the same way, straight from the .pkg file.
        for (const char* ext : {".pkg", ".PKG"}) {
            if (const auto pkg_candidate = dir / (game_id + ext);
                Core::FileSys::IsPkgFile(pkg_candidate) &&
                Core::FileSys::HasParamFile(pkg_candidate)) {
                return pkg_candidate;
            }
        }
    }

    // Recursively search subdirectories
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        std::error_code entry_ec;
        if (!entry.is_directory(entry_ec) || entry_ec) {
            continue;
        }
        if (auto found = FindGameByID(entry.path(), game_id, max_depth - 1)) {
            return found;
        }
    }

    return std::nullopt;
}

} // namespace Common::FS
