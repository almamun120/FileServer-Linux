#include "platform.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <thread>

#include <fcntl.h>
#include <pwd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace fsrv {

namespace {

// ------------------------------------------------------------------------------------------------
// small helpers
// ------------------------------------------------------------------------------------------------

std::string envStr(const char* name) {
    const char* v = std::getenv(name);
    return (v && *v) ? std::string(v) : std::string();
}

std::string sanitizeKey(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (c == '/' || c == '\\' || c == ':' || c < 0x20) out.push_back('_');
        else out.push_back(static_cast<char>(c));
    }
    return out.empty() ? std::string("user") : out;
}

bool startsWith(const std::string& s, const std::string& prefix) { return s.compare(0, prefix.size(), prefix) == 0; }

/// true when `path` is `dir` or lies below it (string based, both absolute and normalized).
bool underDir(const std::string& path, const std::string& dir) {
    if (!startsWith(path, dir)) return false;
    return path.size() == dir.size() || dir == "/" || path[dir.size()] == '/';
}

/// Decodes the octal escapes used in /proc/self/mountinfo ("\040" = space, "\134" = backslash ...).
std::string unescapeMount(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 3 < s.size() && std::isdigit(static_cast<unsigned char>(s[i + 1])) &&
            std::isdigit(static_cast<unsigned char>(s[i + 2])) && std::isdigit(static_cast<unsigned char>(s[i + 3]))) {
            out.push_back(static_cast<char>(((s[i + 1] - '0') << 6) | ((s[i + 2] - '0') << 3) | (s[i + 3] - '0')));
            i += 3;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

/// Decodes the \xNN escapes udev puts into /dev/disk/by-label names ("USB\x20DISK").
std::string unescapeUdev(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 3 < s.size() && s[i + 1] == 'x' && std::isxdigit(static_cast<unsigned char>(s[i + 2])) &&
            std::isxdigit(static_cast<unsigned char>(s[i + 3]))) {
            out.push_back(static_cast<char>(std::stoi(s.substr(i + 2, 2), nullptr, 16)));
            i += 3;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string canonical(const std::string& p) {
    std::error_code ec;
    fs::path c = fs::canonical(p, ec);
    return ec ? std::string() : c.string();
}

std::string readSmallFile(const std::string& path) {
    std::ifstream f(path);
    std::string s;
    if (f) std::getline(f, s);
    return s;
}

/// device node (canonical, e.g. /dev/sdb1) -> filesystem label, from /dev/disk/by-label.
std::map<std::string, std::string> loadLabels() {
    std::map<std::string, std::string> out;
    std::error_code ec;
    for (fs::directory_iterator it("/dev/disk/by-label", ec), end; !ec && it != end; it.increment(ec)) {
        std::string dev = canonical(it->path().string());
        if (!dev.empty()) out[dev] = unescapeUdev(it->path().filename().string());
    }
    return out;
}

/// True when the block device behind `dev` (/dev/sdb1, /dev/mmcblk0p1, /dev/nvme0n1p1 ...) is removable / USB.
bool isRemovableDevice(const std::string& dev) {
    if (!startsWith(dev, "/dev/")) return false;
    std::string name = dev.substr(5);
    std::string sys = canonical("/sys/class/block/" + name);  // /sys/devices/.../usb1/.../sdb/sdb1
    if (sys.empty()) return false;
    if (sys.find("/usb") != std::string::npos) return true;
    // the partition's parent directory is the whole disk; a plain disk has the "removable" file itself
    if (readSmallFile(sys + "/removable") == "1") return true;
    fs::path parent = fs::path(sys).parent_path();
    if (parent.filename().string().compare(0, 2, "sd") == 0 || parent.filename().string().compare(0, 3, "mmc") == 0) {
        if (readSmallFile(parent.string() + "/removable") == "1") return true;
    }
    return false;
}

struct MountEntry {
    std::string majmin;
    std::string root;
    std::string mountPoint;
    std::string fsType;
    std::string source;
};

std::vector<MountEntry> readMounts() {
    std::vector<MountEntry> out;
    // FILESERVER_MOUNTINFO lets the automated tests feed a fake mount table.
    const char* override = std::getenv("FILESERVER_MOUNTINFO");
    std::ifstream f(override && *override ? override : "/proc/self/mountinfo");
    std::string line;
    while (std::getline(f, line)) {
        // 36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 - ext3 /dev/root rw,errors=continue
        std::istringstream ss(line);
        std::string id, parent, majmin, root, mp, opts, tok;
        if (!(ss >> id >> parent >> majmin >> root >> mp >> opts)) continue;
        while (ss >> tok && tok != "-") {}  // optional fields
        MountEntry e;
        e.majmin = majmin;
        e.root = unescapeMount(root);
        e.mountPoint = unescapeMount(mp);
        if (!(ss >> e.fsType >> e.source)) continue;
        e.source = unescapeMount(e.source);
        out.push_back(std::move(e));
    }
    return out;
}

bool isNetworkFs(const std::string& t) {
    static const std::set<std::string> k = {"nfs", "nfs4", "cifs", "smb3", "smbfs", "9p", "afs", "ceph", "glusterfs",
                                            "lustre", "davfs", "fuse.sshfs", "fuse.rclone", "fuse.davfs2", "fuse.s3fs",
                                            "fuse.gcsfuse", "fuse.curlftpfs", "fuse.smbnetfs"};
    return k.count(t) > 0;
}

bool isLocalDiskFs(const std::string& t) {
    static const std::set<std::string> k = {"ext2", "ext3", "ext4", "xfs", "btrfs", "f2fs", "jfs", "reiserfs", "reiser4",
                                            "vfat", "fat", "msdos", "exfat", "ntfs", "ntfs3", "fuseblk", "hfs", "hfsplus",
                                            "udf", "iso9660", "zfs", "bcachefs", "ufs", "nilfs2", "minix", "apfs", "erofs"};
    return k.count(t) > 0;
}

bool isInterestingFs(const std::string& t) {
    if (isNetworkFs(t) || isLocalDiskFs(t)) return true;
    // other FUSE file systems (mergerfs, encfs, cryfs ...) except the ones that are plumbing
    if (startsWith(t, "fuse.")) {
        static const std::set<std::string> skip = {"fuse.gvfsd-fuse", "fuse.portal", "fuse.snapfuse", "fuse.lxcfs",
                                                   "fuse.squashfuse", "fuse.appimage", "fuse.gvfs-fuse-daemon"};
        return skip.count(t) == 0;
    }
    return false;
}

/// Mount points that are system plumbing even when their file system looks like a real one.
bool excludedMountPoint(const std::string& mp) {
    static const char* const dirs[] = {"/proc", "/sys", "/dev", "/snap", "/boot", "/usr", "/etc", "/var/lib/docker",
                                       "/var/lib/containers", "/var/lib/snapd", "/var/snap", "/var/lib/lxcfs",
                                       "/var/lib/kubelet", "/mnt/wslg", "/mnt/wsl", "/usr/lib/wsl"};
    for (const char* d : dirs) {
        if (underDir(mp, d)) return true;
    }
    if (underDir(mp, "/run") && !underDir(mp, "/run/media") && !underDir(mp, "/run/mount")) return true;
    if (startsWith(mp, "/tmp/.mount_")) return true;  // AppImage mounts
    return false;
}

/// statvfs for `r.path`; network mounts get a time limit so a dead NFS server cannot freeze the web page.
void fillSpace(StorageRoot& r, bool withTimeout) {
    auto work = [](fs::path p) {
        std::error_code ec;
        fs::space_info sp = fs::space(p, ec);
        return ec ? std::pair<uint64_t, uint64_t>(0, 0)
                  : std::pair<uint64_t, uint64_t>(static_cast<uint64_t>(sp.capacity), static_cast<uint64_t>(sp.available));
    };
    std::pair<uint64_t, uint64_t> res(0, 0);
    if (!withTimeout) {
        res = work(r.path);
    } else {
        auto task = std::make_shared<std::packaged_task<std::pair<uint64_t, uint64_t>()>>([work, p = r.path] { return work(p); });
        std::future<std::pair<uint64_t, uint64_t>> fut = task->get_future();
        std::thread([task] { (*task)(); }).detach();  // may stay blocked forever on a dead mount; that is fine
        if (fut.wait_for(std::chrono::milliseconds(1500)) == std::future_status::ready) res = fut.get();
    }
    r.total = res.first;
    r.freeBytes = res.second;
}

std::string uniqueKey(const std::string& wanted, std::set<std::string>& used) {
    std::string key = wanted.empty() ? std::string("disk") : wanted;
    std::string cand = key;
    for (int i = 2; used.count(cand); i++) cand = key + "-" + std::to_string(i);
    used.insert(cand);
    return cand;
}

// ------------------------------------------------------------------------------------------------
// Trash (freedesktop.org Trash specification 1.0)
// ------------------------------------------------------------------------------------------------

std::string percentEncodePath(const std::string& p) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : p) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
            c == '~' || c == '/') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

std::string isoNow() {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
    localtime_r(&t, &tmv);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tmv);
    return buf;
}

fs::path dataHome() {
    std::string x = envStr("XDG_DATA_HOME");
    if (!x.empty() && x[0] == '/') return fs::path(x);
    fs::path h = userProfilePath();
    return h.empty() ? fs::path() : h / ".local" / "share";
}

bool ensureDir0700(const fs::path& d) {
    std::error_code ec;
    if (fs::is_directory(d, ec)) return true;
    if (!fs::create_directories(d, ec) && !fs::is_directory(d, ec)) return false;
    ::chmod(d.c_str(), 0700);
    return true;
}

/// Picks the Trash directory for a file that lives on device `dev`. `relativeTo` is filled with the
/// directory the .trashinfo "Path" must be relative to (empty = store an absolute path).
bool pickTrashDir(const fs::path& item, dev_t dev, fs::path& trash, fs::path& relativeTo) {
    // 1. the user's own Trash, when the file is on the same file system as the data home
    fs::path dh = dataHome();
    if (!dh.empty()) {
        struct stat st;
        // walk up to an existing ancestor of the data home (it may not exist yet on a fresh account)
        fs::path probe = dh;
        std::error_code ec;
        while (!probe.empty() && !fs::exists(probe, ec) && probe.has_parent_path() && probe.parent_path() != probe) probe = probe.parent_path();
        if (::stat(probe.c_str(), &st) == 0 && st.st_dev == dev) {
            trash = dh / "Trash";
            relativeTo.clear();
            return true;
        }
    }
    // 2. another disk: a Trash folder at the top of that disk's file system
    fs::path cur = item.parent_path();
    while (cur.has_parent_path() && cur.parent_path() != cur) {
        struct stat st;
        if (::stat(cur.parent_path().c_str(), &st) != 0 || st.st_dev != dev) break;
        cur = cur.parent_path();
    }
    const std::string uid = std::to_string(static_cast<unsigned long>(::getuid()));
    fs::path shared = cur / ".Trash";
    struct stat ss;
    if (::lstat(shared.c_str(), &ss) == 0 && S_ISDIR(ss.st_mode) && (ss.st_mode & S_ISVTX) && !S_ISLNK(ss.st_mode)) {
        trash = shared / uid;
    } else {
        trash = cur / (".Trash-" + uid);
    }
    relativeTo = cur;
    return true;
}

bool inAnyTrash(const fs::path& abs) {
    for (const auto& part : abs) {
        std::string s = part.string();
        if (s == ".Trash" || startsWith(s, ".Trash-")) return true;
    }
    fs::path dh = dataHome();
    return !dh.empty() && underDir(abs.string(), (dh / "Trash").string());
}

}  // namespace

// ------------------------------------------------------------------------------------------------
// public API
// ------------------------------------------------------------------------------------------------

void platformInit() { std::signal(SIGPIPE, SIG_IGN); }

std::string computerName() {
    char buf[256] = {0};
    if (gethostname(buf, sizeof(buf) - 1) == 0 && buf[0]) return buf;
    return "Linux PC";
}

std::string currentUserName() {
    std::string u = envStr("USER");
    if (u.empty()) u = envStr("LOGNAME");
    if (u.empty()) {
        if (const passwd* pw = getpwuid(getuid())) u = pw->pw_name;
    }
    return u.empty() ? std::string("user") : u;
}

fs::path userProfilePath() {
    std::string h = envStr("HOME");
    if (h.empty()) {
        if (const passwd* pw = getpwuid(getuid())) h = pw->pw_dir ? pw->pw_dir : "";
    }
    return h.empty() ? fs::path() : fs::path(h);
}

std::vector<StorageRoot> discoverRoots(const RootOptions& opts) {
    std::vector<StorageRoot> roots;
    std::set<std::string> usedKeys;

    // The user's own folder first, shown separately from the disks.
    if (opts.userFolder) {
        fs::path prof = userProfilePath();
        std::error_code ec;
        if (!prof.empty() && fs::is_directory(prof, ec)) {
            StorageRoot r;
            r.label = currentUserName();
            r.key = uniqueKey(sanitizeKey(r.label), usedKeys);
            r.kind = "user";
            r.path = prof;
            fillSpace(r, false);
            roots.push_back(std::move(r));
        }
    }
    if (!opts.drives) return roots;

    // ---- the root filesystem and every real mounted disk -------------------------------------------------
    std::vector<MountEntry> mounts = readMounts();

    // later entries on the same mount point are the visible ones (stacked mounts)
    std::map<std::string, size_t> lastAt;
    for (size_t i = 0; i < mounts.size(); i++) lastAt[mounts[i].mountPoint] = i;

    const std::map<std::string, std::string> labels = loadLabels();

    StorageRoot rootFs;
    rootFs.key = uniqueKey("filesystem", usedKeys);
    rootFs.label = "Root filesystem (/)";
    rootFs.kind = "fixed";
    rootFs.path = fs::path("/");
    fillSpace(rootFs, false);
    roots.push_back(std::move(rootFs));

    std::set<std::string> seenDevices;  // one card per partition, even when mounted twice
    for (size_t i = 0; i < mounts.size(); i++) {
        const MountEntry& m = mounts[i];
        if (m.mountPoint == "/" || lastAt[m.mountPoint] != i) continue;
        if (!isInterestingFs(m.fsType) || excludedMountPoint(m.mountPoint)) continue;
        const bool network = isNetworkFs(m.fsType);
        const bool fuseOther = startsWith(m.fsType, "fuse.") && !network;  // mergerfs, encfs, cryfs ...
        // bind mounts of a sub-folder (root != "/") are not separate disks; btrfs/zfs sub-volumes are
        if (!network && !fuseOther && m.root != "/" && m.fsType != "btrfs" && m.fsType != "zfs" && m.fsType != "bcachefs") continue;
        if (m.fsType != "btrfs" && !seenDevices.insert(m.majmin).second) continue;

        const std::string dev = startsWith(m.source, "/dev/") ? canonical(m.source) : std::string();

        StorageRoot r;
        r.path = fs::path(m.mountPoint);
        std::string base = fs::path(m.mountPoint).filename().string();
        std::string label;
        auto lab = labels.find(dev);
        if (lab != labels.end()) label = lab->second;

        if (network) {
            r.kind = "network";
            if (label.empty()) label = m.source.empty() || m.source == "none" ? base : m.source;
        } else if (fuseOther) {
            r.kind = "mount";
            if (label.empty()) label = base.empty() ? std::string("Mounted folder") : base;
        } else if (m.fsType == "iso9660" || m.fsType == "udf") {
            r.kind = "cdrom";
            if (label.empty()) label = base.empty() ? std::string("CD/DVD") : base;
        } else if ((!dev.empty() && isRemovableDevice(dev)) ||
                   (dev.empty() && (underDir(m.mountPoint, "/media") || underDir(m.mountPoint, "/run/media")))) {
            r.kind = "removable";
            if (label.empty()) label = base.empty() ? std::string("Removable disk") : base;
        } else {
            r.kind = "fixed";
            if (label.empty()) label = base.empty() ? std::string("Disk") : base;
        }
        r.label = label + " (" + m.mountPoint + ")";
        std::string rawKey = m.mountPoint.substr(1);
        std::replace(rawKey.begin(), rawKey.end(), '/', '-');
        r.key = uniqueKey(sanitizeKey(rawKey), usedKeys);
        fillSpace(r, network || fuseOther);
        roots.push_back(std::move(r));
    }
    return roots;
}

bool isHiddenOrSystem(const fs::path& p, const std::string& name) {
    (void)p;
    return !name.empty() && (name[0] == '.' || name == "lost+found");
}

bool isReadOnlyFile(const fs::path& p) { return access(p.c_str(), W_OK) != 0; }

void makeWritable(const fs::path& p) {
    std::error_code ec;
    fs::permissions(p, fs::perms::owner_write, fs::perm_options::add, ec);
}

bool moveToTrash(const fs::path& p) {
    std::error_code ec;
    fs::path abs = fs::absolute(p, ec).lexically_normal();
    if (ec || abs.empty() || abs == "/") return false;
    if (abs.filename().empty()) abs = abs.parent_path();  // strip a trailing slash
    if (inAnyTrash(abs)) return false;                    // already in the Trash: delete for real

    struct stat st;
    if (::lstat(abs.c_str(), &st) != 0) return false;

    fs::path trash, relativeTo;
    if (!pickTrashDir(abs, st.st_dev, trash, relativeTo)) return false;
    const fs::path filesDir = trash / "files";
    const fs::path infoDir = trash / "info";
    if (!ensureDir0700(trash) || !ensureDir0700(filesDir) || !ensureDir0700(infoDir)) return false;

    std::string recorded = abs.string();
    if (!relativeTo.empty()) {
        std::string root = relativeTo.string();
        if (root != "/" && underDir(recorded, root)) recorded = recorded.substr(root.size() + 1);
    }

    const std::string name = abs.filename().string();
    const std::string stem = stemOf(name);
    const std::string ext = name.size() > stem.size() ? name.substr(stem.size()) : std::string();

    std::string chosen;
    for (int i = 1; i < 10000; i++) {
        std::string cand = i == 1 ? name : stem + "." + std::to_string(i) + ext;
        fs::path info = infoDir / (cand + ".trashinfo");
        fs::path dest = filesDir / cand;
        if (::lstat(dest.c_str(), &st) == 0) continue;  // name taken (even without an info file)
        int fd = ::open(info.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd < 0) continue;
        std::string body = "[Trash Info]\nPath=" + percentEncodePath(recorded) + "\nDeletionDate=" + isoNow() + "\n";
        ssize_t w = ::write(fd, body.data(), body.size());
        ::close(fd);
        if (w != static_cast<ssize_t>(body.size())) {
            ::unlink(info.c_str());
            return false;
        }
        chosen = cand;
        break;
    }
    if (chosen.empty()) return false;

    if (::rename(abs.c_str(), (filesDir / chosen).c_str()) != 0) {
        ::unlink((infoDir / (chosen + ".trashinfo")).c_str());
        return false;
    }
    return true;
}

fs::path withLongPathPrefix(const fs::path& p) { return p; }

std::string displayPath(const fs::path& p) { return pathToUtf8(p); }

bool skipInSearch(const fs::path& p) {
    const std::string s = p.string();
    return s == "/proc" || s == "/sys" || s == "/dev";
}

}  // namespace fsrv
