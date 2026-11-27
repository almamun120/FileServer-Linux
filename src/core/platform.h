// Everything that depends on the operating system (Linux): disk / mount discovery, the user's home
// folder, hidden files, and the desktop Trash (freedesktop.org Trash specification).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "util.h"

namespace fsrv {

struct StorageRoot {
    std::string key;    // URL segment used in web paths, e.g. "filesystem", "media-rahim-USB" or the user name
    std::string label;  // display name, e.g. "Root filesystem (/)" or "USB DISK (/media/rahim/USB DISK)"
    std::string kind;   // "user", "fixed", "removable", "cdrom", "network", "ram", "mount"
    fs::path path;      // real location, e.g. / or /home/rahim or /media/rahim/USB
    uint64_t total = 0;
    uint64_t freeBytes = 0;
};

struct RootOptions {
    bool drives = true;      // the root filesystem and every real mounted disk (internal, USB, optical, network)
    bool userFolder = true;  // the signed-in user's home folder, listed separately
};

/// One-time process setup (ignores SIGPIPE so a browser that disconnects mid-download cannot kill us).
void platformInit();

std::vector<StorageRoot> discoverRoots(const RootOptions& opts);

std::string computerName();
std::string currentUserName();
fs::path userProfilePath();

/// Dot-files and "lost+found" are hidden unless the web UI asks for them.
bool isHiddenOrSystem(const fs::path& p, const std::string& name);
bool isReadOnlyFile(const fs::path& p);
void makeWritable(const fs::path& p);
/// Moves a file/folder to the desktop Trash (~/.local/share/Trash, or <mount>/.Trash-<uid> for other disks).
/// Returns false if that was not possible (the caller then deletes permanently).
bool moveToTrash(const fs::path& p);

/// Kept for source compatibility with the cross-platform core; no-ops on Linux.
fs::path withLongPathPrefix(const fs::path& p);
std::string displayPath(const fs::path& p);

/// Virtual kernel folders (/proc, /sys, /dev) that make no sense to search.
bool skipInSearch(const fs::path& p);

}  // namespace fsrv
