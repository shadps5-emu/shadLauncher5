// SPDX-FileCopyrightText: Copyright 2026 shadLauncher5 Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>

#include "common/logging/log.h"
#include "core/file_format/ps5_pkg_extract.h"
#include "core/file_format/ps5_pkg_image.h"
#include "core/file_format/ps5_pkg_keys.h"
#include "core/file_sys/backends/pkg_backend.h"

namespace Core::FileSys {

namespace {

constexpr std::string_view SceSysDir = "sce_sys";

// "/sce_sys\\param.json/" -> "sce_sys/param.json". Empty components and "."
// are dropped; ".." is kept so that it simply never matches anything.
std::string NormalizePkgPath(std::string_view rel) {
    std::string out;
    out.reserve(rel.size());
    size_t start = 0;
    while (start <= rel.size()) {
        size_t end = rel.find_first_of("/\\", start);
        if (end == std::string_view::npos) {
            end = rel.size();
        }
        const std::string_view part = rel.substr(start, end - start);
        if (!part.empty() && part != ".") {
            if (!out.empty()) {
                out += '/';
            }
            out += part;
        }
        start = end + 1;
    }
    return out;
}

std::string ParentOf(const std::string& path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string{} : path.substr(0, slash);
}

std::string NameOf(const std::string& path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool CanOpen(const PS5Pkg::PkgInfo& info) {
    if (!info.error.empty() || !info.has_cnt) {
        return false;
    }
    switch (info.kind) {
    case PS5Pkg::PackageKind::Debug:
    case PS5Pkg::PackageKind::Retail:
    case PS5Pkg::PackageKind::Patch:
    case PS5Pkg::PackageKind::MetadataOnly:
        return true;
    case PS5Pkg::PackageKind::PS4:
    case PS5Pkg::PackageKind::Unknown:
    default:
        return false;
    }
}

} // namespace

void PkgGameBackend::Tree::AddDir(const std::string& path) {
    std::string dir = path;
    while (true) {
        const bool inserted = dirs.try_emplace(dir).second;
        if (dir.empty()) {
            break;
        }
        const std::string parent = ParentOf(dir);
        dirs[parent][NameOf(dir)] = true;
        if (!inserted) {
            break; // the rest of the chain is already there
        }
        dir = parent;
    }
}

void PkgGameBackend::Tree::AddFile(const std::string& path, FileSource source, bool replace) {
    if (path.empty() || dirs.contains(path)) {
        return; // a directory already uses this name
    }
    const auto [it, inserted] = files.try_emplace(path, source);
    if (!inserted) {
        if (replace) {
            it->second = source;
        }
        return;
    }
    const std::string parent = ParentOf(path);
    AddDir(parent);
    dirs[parent].try_emplace(NameOf(path), false);
}

PkgGameBackend::PkgGameBackend(std::filesystem::path pkg_path) : m_pkg_path(std::move(pkg_path)) {
    m_info = PS5Pkg::ReadPkgInfo(m_pkg_path);
    if (!CanOpen(m_info)) {
        LOG_ERROR(Common_Filesystem, "Failed to open PKG {}: {}", m_pkg_path.string(),
                  !m_info.error.empty() ? m_info.error
                                        : std::string(PS5Pkg::KindName(m_info.kind)));
        return;
    }
    m_open = true;

    m_meta.AddDir({});
    for (const auto& item : PS5Pkg::ListSceSysItems(m_info)) {
        const auto it =
            std::find_if(m_info.entries.begin(), m_info.entries.end(),
                         [&](const PS5Pkg::CntEntry& e) { return e.id == item.entry.id; });
        if (it == m_info.entries.end()) {
            continue;
        }
        const std::string path = NormalizePkgPath(std::string(SceSysDir) + "/" + item.path);
        m_meta.AddFile(path,
                       FileSource{FileSource::Kind::CntEntry,
                                  static_cast<size_t>(it - m_info.entries.begin()),
                                  item.entry.size},
                       /*replace=*/false);
    }
    m_full = m_meta;
}

PkgGameBackend::~PkgGameBackend() = default;

void PkgGameBackend::EnsureGameFiles() const {
    std::scoped_lock lock(m_mutex);
    if (m_image_tried) {
        return;
    }
    m_image_tried = true;
    if (!m_open) {
        return;
    }
    if (m_info.kind == PS5Pkg::PackageKind::Patch) {
        m_image_problem = "Game files of update packages are not supported yet.";
        return;
    }
    if (m_info.kind != PS5Pkg::PackageKind::Debug && m_info.kind != PS5Pkg::PackageKind::Retail) {
        m_image_problem = "The package holds metadata only.";
        return;
    }

    m_keys = std::make_unique<PS5Pkg::KeyCheck>(PS5Pkg::VerifyKeys(m_info));
    if (m_keys->scheme.empty()) {
        m_image_problem =
            m_keys->error.empty() ? "The package keys could not be verified." : m_keys->error;
    } else {
        auto image = std::make_unique<PS5Pkg::InnerImage>();
        std::string why;
        if (image->Open(m_info, *m_keys, &why)) {
            m_image = std::move(image);
        } else {
            m_image_problem = why.empty() ? "The game image could not be opened." : why;
        }
    }
    if (!m_image) {
        LOG_WARNING(Common_Filesystem,
                    "PKG {}: game files unavailable, only sce_sys is readable: {}",
                    m_pkg_path.string(), m_image_problem);
        return;
    }

    const auto& files = m_image->Files();
    for (size_t i = 0; i < files.size(); ++i) {
        // The metadata entries win over the inner image's own sce_sys copies,
        // matching what the installer writes.
        m_full.AddFile(NormalizePkgPath(files[i].path),
                       FileSource{FileSource::Kind::InnerFile, i, files[i].size},
                       /*replace=*/false);
    }
}

const PkgGameBackend::Tree& PkgGameBackend::TreeFor(std::string_view path) const {
    if (m_meta.files.contains(path)) {
        return m_meta;
    }
    // Directories that only hold metadata entries (sce_sys/trophy2, ...) are
    // answered without opening the image. The root and sce_sys itself may
    // also hold game files, so they are not.
    if (!path.empty() && path != SceSysDir && m_meta.dirs.contains(path)) {
        return m_meta;
    }
    EnsureGameFiles();
    return m_full;
}

bool PkgGameBackend::HasGameFiles() const {
    EnsureGameFiles();
    std::scoped_lock lock(m_mutex);
    return m_image != nullptr;
}

std::string PkgGameBackend::GameFilesProblem() const {
    std::scoped_lock lock(m_mutex);
    return m_image_problem;
}

bool PkgGameBackend::Exists(std::string_view rel_path) const {
    if (!IsOpen()) {
        return false;
    }
    const std::string path = NormalizePkgPath(rel_path);
    if (path.empty()) {
        return true;
    }
    const Tree& tree = TreeFor(path);
    return tree.files.contains(path) || tree.dirs.contains(path);
}

bool PkgGameBackend::IsDirectory(std::string_view rel_path) const {
    if (!IsOpen()) {
        return false;
    }
    const std::string path = NormalizePkgPath(rel_path);
    if (path.empty()) {
        return true;
    }
    return TreeFor(path).dirs.contains(path);
}

std::optional<std::vector<u8>> PkgGameBackend::ReadFile(std::string_view rel_path) const {
    if (!IsOpen()) {
        return std::nullopt;
    }
    const std::string path = NormalizePkgPath(rel_path);
    const Tree& tree = TreeFor(path);
    const auto it = tree.files.find(path);
    if (it == tree.files.end()) {
        return std::nullopt;
    }
    const FileSource& source = it->second;
    std::string problem;

    if (source.kind == FileSource::Kind::CntEntry) {
        const PS5Pkg::CntEntry& entry = m_info.entries[source.index];
        auto data = entry.IsEncrypted()
                        ? PS5Pkg::DecryptEntry(m_info, entry, PS5Pkg::DEFAULT_PASSCODE, &problem)
                        : PS5Pkg::ReadEntryData(m_info, entry, &problem);
        if (!data) {
            LOG_ERROR(Common_Filesystem, "Failed to read {} from PKG {}: {}", path,
                      m_pkg_path.string(), problem);
        }
        return data;
    }

    std::vector<u8> data(static_cast<size_t>(source.size));
    if (data.empty()) {
        return data;
    }
    std::scoped_lock lock(m_mutex);
    const PS5Pkg::InnerFile& file = m_image->Files()[source.index];
    if (!m_image->Read(file.offset, data, &problem)) {
        LOG_ERROR(Common_Filesystem, "Failed to read {} from PKG {}: {}", path, m_pkg_path.string(),
                  problem);
        return std::nullopt;
    }
    return data;
}

std::vector<DirEntry> PkgGameBackend::ListDir(std::string_view rel_path) const {
    std::vector<DirEntry> entries;
    if (!IsOpen()) {
        return entries;
    }
    const std::string path = NormalizePkgPath(rel_path);
    const Tree& tree = TreeFor(path);
    const auto it = tree.dirs.find(path);
    if (it == tree.dirs.end()) {
        return entries;
    }
    entries.reserve(it->second.size());
    for (const auto& [name, is_dir] : it->second) {
        entries.push_back(DirEntry{.name = name, .is_directory = is_dir});
    }
    return entries;
}

} // namespace Core::FileSys
