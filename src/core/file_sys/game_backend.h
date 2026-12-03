// SPDX-FileCopyrightText: Copyright 2025-2026 shadLauncher4 Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/types.h"

namespace Core::FileSys {

struct DirEntry {
    std::string name;
    bool is_directory{false};
};

class IGameBackend {
public:
    virtual ~IGameBackend() = default;

    [[nodiscard]] virtual bool Exists(std::string_view rel_path) const = 0;
    [[nodiscard]] virtual bool IsDirectory(std::string_view rel_path) const = 0;

    // Reads an entire file into memory. Returns nullopt if it doesn't
    // exist or isn't a file.
    [[nodiscard]] virtual std::optional<std::vector<u8>> ReadFile(
        std::string_view rel_path) const = 0;

    // Lists immediate children of rel_path ("" for the root). Returns an
    // empty vector if rel_path doesn't exist or isn't a directory.
    [[nodiscard]] virtual std::vector<DirEntry> ListDir(std::string_view rel_path) const = 0;

    [[nodiscard]] virtual std::optional<std::filesystem::path> HostRootPath() const = 0;
    [[nodiscard]] virtual std::filesystem::path RootPath() const = 0;
    [[nodiscard]] virtual bool IsArchive() const = 0;
    [[nodiscard]] virtual bool IsOpen() const = 0;
};

// Relative path of the PS5 title metadata file inside a game root.
inline constexpr std::string_view ParamRelPath = "sce_sys/param.json";

// Relative path of the PS5 trophy directory inside a game root.
inline constexpr std::string_view TrophyRelDir = "sce_sys/trophy2";

// True if path is a regular file with a ".zar" extension
[[nodiscard]] bool IsZArchiveFile(const std::filesystem::path& path);

// True if path is a regular file with a ".pkg" extension (any case) that
// starts with a PS5 package header
[[nodiscard]] bool IsPkgFile(const std::filesystem::path& path);

// True if path is a .pkg that belongs in the game list: a base game, or an
// update named like an overlay ("<game>-UPDATE.pkg" / "<game>-patch.pkg").
// Add-on (DLC) packages and loosely named updates are left out so they do not
// show up as games of their own.
[[nodiscard]] bool IsListablePkgFile(const std::filesystem::path& path);

// True if path is a single-file game root (.zar or .pkg) rather than a folder
[[nodiscard]] bool IsGameArchiveFile(const std::filesystem::path& path);

// Strips a trailing ".zar" or ".pkg" (any case) so overlay suffixes
// ("-UPDATE", "-patch") can be appended to an archive's stem the same way
// they are to a folder. Other paths are returned unchanged.
[[nodiscard]] std::filesystem::path StripGameArchiveExtension(const std::filesystem::path& path);

// Resolves a candidate game/overlay root to an existing directory, .zar
// archive or .pkg package file. A bare root also matches "<root>.zar" and
// then "<root>.pkg".
[[nodiscard]] std::optional<std::filesystem::path> ResolveGameRoot(
    const std::filesystem::path& root);

// Opens the appropriate backend for root
[[nodiscard]] std::unique_ptr<IGameBackend> OpenGameBackend(const std::filesystem::path& root);

[[nodiscard]] std::optional<std::vector<u8>> ReadGameFile(const std::filesystem::path& game_root,
                                                          std::string_view rel_path);

[[nodiscard]] std::optional<std::filesystem::path> ResolveGameFilePath(
    const std::filesystem::path& game_root, std::string_view rel_path);

// Lists the immediate children of rel_path inside game_root, working for both
// directory- and archive-backed games. Empty if rel_path doesn't exist or
// isn't a directory.
[[nodiscard]] std::vector<DirEntry> ListGameDir(const std::filesystem::path& game_root,
                                                std::string_view rel_path);

[[nodiscard]] bool HasParamFile(const std::filesystem::path& game_root);

[[nodiscard]] std::optional<std::filesystem::path> ResolveParamPath(
    const std::filesystem::path& game_root);

} // namespace Core::FileSys
