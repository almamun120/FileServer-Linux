#!/usr/bin/env python3
"""Linux-specific tests: Trash (freedesktop spec), mount discovery, about info.
Usage: test_linux.py <path-to-file-server-cli>"""
import json, os, subprocess, sys, tempfile, time, urllib.parse, http.client, shutil

CLI = sys.argv[1]
PORT = 18766
home = tempfile.mkdtemp(prefix="fshome_")
env = dict(os.environ, HOME=home, USER="tester")
env.pop("XDG_DATA_HOME", None)
proc = subprocess.Popen([CLI, "--port", str(PORT)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(0.8)
fails = []
q = urllib.parse.quote

def check(name, cond, extra=""):
    print(("PASS " if cond else "FAIL ") + name + (" " + str(extra) if not cond else ""))
    if not cond: fails.append(name)

def req(method, url, body=None):
    c = http.client.HTTPConnection("127.0.0.1", PORT, timeout=20)
    c.request(method, url, body=body, headers={"X-FS": "1"})
    r = c.getresponse(); d = r.read()
    return r.status, d

def jget(url):
    s, d = req("GET", url); return s, json.loads(d)

try:
    s, about = jget("/api/about")
    check("about reports linux + recycle on", s == 200 and about["os"] == "linux" and about["recycle"] is True, about)

    s, roots = jget("/api/list?path=/")
    kinds = [r["kind"] for r in roots]
    check("user folder first", roots[0]["kind"] == "user" and roots[0]["name"] == "tester", roots[:1])
    fsroot = [r for r in roots if r["realPath"] == "/"]
    check("root filesystem listed", len(fsroot) == 1 and fsroot[0]["kind"] == "fixed" and fsroot[0]["total"] > 0, fsroot)
    keys = [r["path"] for r in roots]
    check("keys are unique", len(keys) == len(set(keys)), keys)
    # no kernel / tmpfs plumbing should be listed
    bad = [r for r in roots if r["realPath"].startswith(("/proc", "/sys", "/dev", "/run/user", "/snap"))]
    check("no pseudo file systems listed", not bad, bad)
    # every listed mount must be browsable
    ok = True
    for r in roots:
        s, _ = req("GET", "/api/list?path=" + q(r["path"]))
        ok &= (s == 200)
    check("every root is browsable", ok)

    # ---- Trash in the home file system -------------------------------------------------------------
    upath = "/tester"
    name = "বাংলা file %20 #1.txt"
    open(os.path.join(home, name), "w").write("data")
    s, d = req("POST", "/api/delete", body=json.dumps([upath + "/" + urllib.parse.quote(name, safe="")]))
    trash = os.path.join(home, ".local/share/Trash")
    check("delete ok", s == 200, d)
    check("file left the folder", not os.path.exists(os.path.join(home, name)))
    check("file in Trash/files", os.path.exists(os.path.join(trash, "files", name)))
    info = open(os.path.join(trash, "info", name + ".trashinfo"), encoding="utf8").read()
    lines = info.splitlines()
    check("trashinfo header", lines[0] == "[Trash Info]", info)
    expected = "Path=" + urllib.parse.quote(os.path.join(home, name), safe="/")
    check("trashinfo path percent-encoded", lines[1] == expected, (lines[1], expected))
    check("trashinfo date", lines[2].startswith("DeletionDate=") and "T" in lines[2], info)
    check("trash dir mode 0700", oct(os.stat(trash).st_mode & 0o777) == "0o700", oct(os.stat(trash).st_mode & 0o777))

    # same name again -> unique name in the Trash
    open(os.path.join(home, name), "w").write("data2")
    req("POST", "/api/delete", body=json.dumps([upath + "/" + urllib.parse.quote(name, safe="")]))
    stem, ext = os.path.splitext(name)
    check("second file gets a unique name", os.path.exists(os.path.join(trash, "files", stem + ".2" + ext)))

    # a folder
    os.makedirs(os.path.join(home, "dir/sub")); open(os.path.join(home, "dir/sub/a"), "w").write("x")
    s, d = req("POST", "/api/delete", body=json.dumps([upath + "/dir"]))
    check("folder trashed", s == 200 and os.path.isfile(os.path.join(trash, "files/dir/sub/a")))

    # deleting something that is already in the Trash is permanent
    s, d = req("POST", "/api/delete", body=json.dumps([upath + "/.local/share/Trash/files/dir"]))
    check("delete inside Trash is permanent", s == 200 and not os.path.exists(os.path.join(trash, "files/dir"))
          and not os.path.exists(os.path.join(trash, "files/dir.2")))

    # symlink: the link itself is trashed, the target stays
    open(os.path.join(home, "target.txt"), "w").write("t"); os.symlink("target.txt", os.path.join(home, "lnk"))
    req("POST", "/api/delete", body=json.dumps([upath + "/lnk"]))
    check("symlink trashed, target kept", os.path.islink(os.path.join(trash, "files/lnk")) and os.path.exists(os.path.join(home, "target.txt")))

    # ---- Trash on another file system (top-dir trash) ------------------------------------------------
    shm = "/dev/shm"
    if os.path.isdir(shm) and os.stat(shm).st_dev != os.stat(home).st_dev and os.access(shm, os.W_OK):
        d1 = tempfile.mkdtemp(prefix="fs_t_", dir=shm)
        open(os.path.join(d1, "other.txt"), "w").write("o")
        vpath = "/filesystem" + d1 + "/other.txt"
        s, d = req("POST", "/api/delete", body=json.dumps([vpath]))
        top = os.path.join(shm, ".Trash-%d" % os.getuid())
        check("other disk: file moved", s == 200 and not os.path.exists(os.path.join(d1, "other.txt")))
        check("other disk: Trash-<uid> at disk top", os.path.exists(os.path.join(top, "files", "other.txt")), os.listdir(shm))
        ti = open(os.path.join(top, "info", "other.txt.trashinfo")).read().splitlines()
        rel = urllib.parse.quote(os.path.relpath(d1 + "/other.txt", shm), safe="/")
        check("other disk: Path is relative to the disk", ti[1] == "Path=" + rel, ti)
        shutil.rmtree(top, ignore_errors=True); shutil.rmtree(d1, ignore_errors=True)
    else:
        print("SKIP other-disk trash (no second file system available)")

    # hidden files: dot files and lost+found
    open(os.path.join(home, ".secret"), "w").write("s"); os.makedirs(os.path.join(home, "lost+found"))
    s, items = jget("/api/list?path=" + q(upath))
    names = [i["name"] for i in items]
    check("dot-files and lost+found hidden", ".secret" not in names and "lost+found" not in names, names)
    s, items = jget("/api/list?path=" + q(upath) + "&hidden=true")
    names = [i["name"] for i in items]
    check("shown when requested", ".secret" in names and "lost+found" in names, names)

    # search does not duplicate results through nested mounts and does not crash on /proc
    s, res = jget("/api/search?q=target.txt")
    check("search finds file once", s == 200 and sum(1 for r in res if r["name"] == "target.txt") == 1, res)
finally:
    proc.terminate()
    shutil.rmtree(home, ignore_errors=True)

# ---- mount discovery against a fake mount table -----------------------------------------------------------
sample = os.path.join(os.path.dirname(os.path.abspath(__file__)), "mountinfo.sample")
env2 = dict(env, FILESERVER_MOUNTINFO=sample)
p2 = subprocess.Popen([CLI, "--port", str(PORT + 1)], env=env2, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(0.8)
try:
    c = http.client.HTTPConnection("127.0.0.1", PORT + 1, timeout=20)
    c.request("GET", "/api/list?path=/", headers={"X-FS": "1"})
    got = json.loads(c.getresponse().read())
    by = {r["realPath"]: r["kind"] for r in got}
    check("mounts: root + /home + USB + NAS + DVD", by.get("/") == "fixed" and by.get("/home") == "fixed" and
          by.get("/media/rahim/My USB Disk") == "removable" and by.get("/mnt/nas") == "network" and
          by.get("/media/cdrom") == "cdrom", by)
    check("mounts: FUSE folder", by.get("/mnt/enc") == "mount", by)
    hidden = ["/boot/efi", "/dev", "/run", "/sys", "/proc", "/snap/core22/1380", "/home/rahim/Music",
              "/run/user/1000/gvfs", "/run/user/1000/doc", "/var/lib/docker/overlay2/abc/merged"]
    check("mounts: plumbing, snaps, bind mounts hidden", not [h for h in hidden if h in by], by)
    check("mounts: stacked mount point listed once", sum(1 for r in got if r["realPath"] == "/mnt/data") == 1, by)
    check("mounts: space in label decoded", any(r["name"].startswith("My USB Disk") for r in got), got)
finally:
    p2.terminate()

print("\nALL LINUX TESTS PASSED" if not fails else "\nFAILED: " + ", ".join(fails))
sys.exit(1 if fails else 0)
