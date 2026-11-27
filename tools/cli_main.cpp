// Headless server (no Qt, no desktop needed). Handy for servers, Raspberry Pi, SSH sessions and for the
// automated tests:
//   file-server-cli [--port 8080] [--password secret] [--readonly] [--no-trash] [--html path/to/index.html]
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

#include "core/fileservice.h"
#include "core/platform.h"

namespace {

bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return !out.empty();
}

/// The web UI is installed next to the program (…/share/file-server/web/index.html).
std::string findInstalledHtml() {
    std::string html;
    char exe[4096] = {0};
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        std::string dir(exe, static_cast<size_t>(n));
        size_t slash = dir.find_last_of('/');
        if (slash != std::string::npos) {
            dir.resize(slash);
            if (readFile(dir + "/../share/file-server/web/index.html", html)) return html;
            if (readFile(dir + "/../web/index.html", html)) return html;  // running from the source tree
        }
    }
    if (readFile("/usr/share/file-server/web/index.html", html)) return html;
    if (readFile("/usr/local/share/file-server/web/index.html", html)) return html;
    return "<html><body>File Server (web interface not found; use --html)</body></html>";
}

void usage() {
    std::puts(
        "file-server-cli - share this computer's files over HTTP (no GUI)\n"
        "\n"
        "  --port N          port to listen on (default 8080)\n"
        "  --password TEXT   require this password (HTTP Basic, any user name)\n"
        "  --readonly        browse and download only\n"
        "  --no-trash        delete permanently instead of using the Trash\n"
        "  --html FILE       use another web interface file\n"
        "  --help            this text\n");
}

}  // namespace

int main(int argc, char** argv) {
    int port = 8080;
    std::string html;
    bool htmlGiven = false;
    fsrv::ServiceOptions opts;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            usage();
            return 0;
        } else if (a == "--port" && i + 1 < argc) {
            port = std::atoi(argv[++i]);
        } else if (a == "--password" && i + 1 < argc) {
            opts.password = argv[++i];
        } else if (a == "--readonly") {
            opts.readOnly = true;
        } else if (a == "--no-trash" || a == "--no-recycle") {
            opts.useRecycleBin = false;
        } else if (a == "--html" && i + 1 < argc) {
            if (!readFile(argv[++i], html)) {
                std::fprintf(stderr, "Cannot read %s\n", argv[i]);
                return 2;
            }
            htmlGiven = true;
        } else {
            std::fprintf(stderr, "Unknown option: %s (try --help)\n", argv[i]);
            return 2;
        }
    }
    if (!htmlGiven) html = findInstalledHtml();
    if (port < 1 || port > 65535) {
        std::fprintf(stderr, "Invalid port\n");
        return 2;
    }

    fsrv::platformInit();
    if (geteuid() == 0) {
        std::fprintf(stderr, "WARNING: running as root gives every device on the network access to ALL files. "
                             "Run it as a normal user, and set --password.\n");
    }
    auto logger = [](const std::string& s) {
        std::printf("%s\n", s.c_str());
        std::fflush(stdout);
    };
    fsrv::FileService service(opts, html, logger);
    fsrv::HttpServer server([&](fsrv::HttpRequest& r) { return service.handle(r); }, logger);
    std::string err;
    if (!server.start(port, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    std::printf("Listening on port %d\n", port);
    std::fflush(stdout);
    while (true) std::this_thread::sleep_for(std::chrono::seconds(1));
}
