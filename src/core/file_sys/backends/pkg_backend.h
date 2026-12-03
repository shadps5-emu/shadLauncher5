// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/file_format/ps5_pkg.h"
#include "core/file_sys/game_backend.h"

namespace PS5Pkg {
struct KeyCheck;
class InnerImage;
} // namespace PS5Pkg

namespace Core::FileSys {

// Read-only view of a PS5 package (.pkg) laid out the same way as an
// installed game folder:
//
//   sce_sys/...  the package's metadata entries (param.json, icon0.png, ...),
//                decrypted on demand when they are encrypted.
//   ...          the game files of the inner image (eboot.bin, sce_module/...),
//                available when the package's keys verify (debug packages).
//
// The metadata entries are always available and cheap to read. The inner
// image is opened lazily, the first time a path outside the metadata is
// needed, because verifying the keys and parsing the layout takes a while.
class PkgGameBackend final : public IGameBackend {
public:
    explicit PkgGameBackend(std::filesystem::path pkg_path);
    ~PkgGameBackend() override;

    PkgGameBackend(const PkgGameBackend&) = delete;
    PkgGameBackend& operator=(const PkgGameBackend&) = delete;

    [[nodiscard]] bool Exists(std::string_view rel_path) const override;
    [[nodiscard]] bool IsDirectory(std::string_view rel_path) const override;
    [[nodiscard]] std::optional<std::vector<u8>> ReadFile(std::string_view rel_path) const override;
    [[nodiscard]] std::vector<DirEntry> ListDir(std::string_view rel_path) const override;
    [[nodiscard]] std::optional<std::filesystem::path> HostRootPath() const override {
        return std::nullopt;
    }
    [[nodiscard]] std::filesystem::path RootPath() const override {
        return m_pkg_path;
    }
    [[nodiscard]] bool IsArchive() const override {
        return true;
    }
    [[nodiscard]] bool IsOpen() const override {
        return m_open;
    }

    // Package details, for callers that want more than the file tree.
    [[nodiscard]] const PS5Pkg::PkgInfo& Info() const {
        return m_info;
    }

    // Whether the game files (outside sce_sys) can be read. Opens the inner
    // image if that has not happened yet.
    [[nodiscard]] bool HasGameFiles() const;

    // Why the game files are not available; empty when they are or before
    // the inner image was opened.
    [[nodiscard]] std::string GameFilesProblem() const;

private:
    // Where a file's bytes come from.
    struct FileSource {
        enum class Kind { CntEntry, InnerFile } kind;
        size_t index; // into m_info.entries or m_image->Files()
        u64 size;
    };

    struct Tree {
        std::map<std::string, FileSource, std::less<>> files;
        // Directory -> children (name -> is_directory). Holds every
        // directory, including the root "".
        std::map<std::string, std::map<std::string, bool>, std::less<>> dirs;

        void AddFile(const std::string& path, FileSource source, bool replace);
        void AddDir(const std::string& path);
    };

    // Opens the inner image once and merges its files into m_full.
    void EnsureGameFiles() const;

    // The tree to answer a lookup for `path` from: the metadata-only tree
    // when it is enough, else the full tree (opening the inner image).
    const Tree& TreeFor(std::string_view path) const;

    std::filesystem::path m_pkg_path;
    PS5Pkg::PkgInfo m_info;
    bool m_open{false};

    Tree m_meta; // sce_sys only

    mutable std::mutex m_mutex; // guards everything below
    mutable bool m_image_tried{false};
    mutable std::unique_ptr<PS5Pkg::KeyCheck> m_keys;
    mutable std::unique_ptr<PS5Pkg::InnerImage> m_image;
    mutable std::string m_image_problem;
    mutable Tree m_full; // m_meta plus the inner image, once opened
};

} // namespace Core::FileSys
