// SPDX-FileCopyrightText: Copyright 2025-2026 shadLauncher4 Project
// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

#include "common/logging/log.h"
#include "common/path_util.h"
#include "core/file_format/ps5_pkg.h"
#include "core/file_format/ps5_pkg_extract.h"
#include "core/file_sys/backends/host_directory_backend.h"
#include "core/file_sys/backends/pkg_backend.h"
#include "core/file_sys/backends/zarchive_backend.h"
#include "core/file_sys/game_backend.h"

namespace Core::FileSys {

bool IsZArchiveFile(const std::filesystem::path& path) {
    std::error_code ec;
    return path.extension() == ".zar" && std::filesystem::is_regular_file(path, ec) && !ec;
}

namespace {
std::string LowerExtension(const std::filesystem::path& path) {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}
} // namespace

bool IsPkgFile(const std::filesystem::path& path) {
    std::error_code ec;
    return LowerExtension(path) == ".pkg" && std::filesystem::is_regular_file(path, ec) && !ec &&
           PS5Pkg::LooksLikePackage(path);
}

bool IsListablePkgFile(const std::filesystem::path& path) {
    if (!IsPkgFile(path)) {
        return false;
    }
    const PS5Pkg::PkgInfo info = PS5Pkg::ReadPkgInfo(path);
    if (!info.error.empty()) {
        return false;
    }
    switch (PS5Pkg::GetInstallKind(info)) {
    case PS5Pkg::InstallKind::Game:
        return true;
    case PS5Pkg::InstallKind::Patch: {
        const std::string stem = path.stem().string();
        return stem.ends_with("-UPDATE") || stem.ends_with("-patch");
    }
    case PS5Pkg::InstallKind::AddOn:
    default:
        return false;
    }
}

bool IsGameArchiveFile(const std::filesystem::path& path) {
    return IsZArchiveFile(path) || IsPkgFile(path);
}

std::filesystem::path StripGameArchiveExtension(const std::filesystem::path& path) {
    const std::string ext = LowerExtension(path);
    if (path.extension() == ".zar" || ext == ".pkg") {
        std::filesystem::path stripped = path;
        stripped.replace_extension();
        return stripped;
    }
    return path;
}

std::optional<std::filesystem::path> ResolveGameRoot(const std::filesystem::path& root) {
    std::error_code ec;
    if (std::filesystem::is_directory(root, ec)) {
        return root;
    }
    if (IsGameArchiveFile(root)) {
        return root;
    }
    std::filesystem::path with_zar = root;
    with_zar += ".zar";
    if (IsZArchiveFile(with_zar)) {
        return with_zar;
    }
    std::filesystem::path with_pkg = root;
    with_pkg += ".pkg";
    if (IsPkgFile(with_pkg)) {
        return with_pkg;
    }
    return std::nullopt;
}

std::unique_ptr<IGameBackend> OpenGameBackend(const std::filesystem::path& root) {
    const auto resolved = ResolveGameRoot(root);
    if (!resolved.has_value()) {
        return nullptr;
    }

    if (IsZArchiveFile(*resolved)) {
        auto backend = std::make_unique<ZArchiveGameBackend>(*resolved);
        if (!backend->IsOpen()) {
            return nullptr;
        }
        return backend;
    }

    if (IsPkgFile(*resolved)) {
        auto backend = std::make_unique<PkgGameBackend>(*resolved);
        if (!backend->IsOpen()) {
            return nullptr;
        }
        return backend;
    }

    return std::make_unique<HostDirectoryBackend>(*resolved);
}

bool HasParamFile(const std::filesystem::path& game_root) {
    const auto backend = OpenGameBackend(game_root);
    return backend && backend->Exists(ParamRelPath) && !backend->IsDirectory(ParamRelPath);
}

std::optional<std::vector<u8>> ReadGameFile(const std::filesystem::path& game_root,
                                            std::string_view rel_path) {
    const auto backend = OpenGameBackend(game_root);
    if (!backend) {
        return std::nullopt;
    }
    return backend->ReadFile(rel_path);
}

std::vector<DirEntry> ListGameDir(const std::filesystem::path& game_root,
                                  std::string_view rel_path) {
    const auto backend = OpenGameBackend(game_root);
    if (!backend) {
        return {};
    }
    return backend->ListDir(rel_path);
}

std::optional<std::filesystem::path> ResolveGameFilePath(const std::filesystem::path& game_root,
                                                         std::string_view rel_path) {
    const auto backend = OpenGameBackend(game_root);
    if (!backend) {
        return std::nullopt;
    }

    // Directory-backed: just hand back the real path if the file exists.
    if (const auto host_root = backend->HostRootPath()) {
        const std::filesystem::path full_path = *host_root / rel_path;
        std::error_code ec;
        if (std::filesystem::is_regular_file(full_path, ec) && !ec) {
            return full_path;
        }
        return std::nullopt;
    }

    const std::string archive_key = std::to_string(
        std::hash<std::string>{}(std::filesystem::absolute(backend->RootPath()).string()));
    // Files pulled out of an archive (.zar or .pkg) are cached per archive.
    const std::filesystem::path cache_dir =
        Common::FS::GetUserPath(Common::FS::PathType::CacheDir) / "zar_meta" / archive_key;
    const std::filesystem::path dest = cache_dir / std::filesystem::path(rel_path);

    std::error_code ec;
    const auto archive_time = std::filesystem::last_write_time(backend->RootPath(), ec);
    if (!ec && std::filesystem::is_regular_file(dest, ec) && !ec) {
        const auto dest_time = std::filesystem::last_write_time(dest, ec);
        if (!ec && dest_time >= archive_time) {
            return dest;
        }
    }

    const auto data = backend->ReadFile(rel_path);
    if (!data.has_value()) {
        return std::nullopt;
    }

    std::error_code mkdir_ec;
    std::filesystem::create_directories(dest.parent_path(), mkdir_ec);

    std::ofstream out(dest, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        LOG_ERROR(Common_Filesystem, "Failed to open destination for archive extraction: {}",
                  dest.string());
        return std::nullopt;
    }
    out.write(reinterpret_cast<const char*>(data->data()),
              static_cast<std::streamsize>(data->size()));
    if (!out.good()) {
        return std::nullopt;
    }
    return dest;
}

std::optional<std::filesystem::path> ResolveParamPath(const std::filesystem::path& game_root) {
    return ResolveGameFilePath(game_root, ParamRelPath);
}

} // namespace Core::FileSys
