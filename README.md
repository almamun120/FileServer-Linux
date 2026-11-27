# File Server for Linux

অ্যান্ড্রয়েড **File Server** অ্যাপ ও Windows ভার্সনের Linux ভার্সন। পিসি চালু রেখে ফোন বা অন্য কম্পিউটারের ব্রাউজার থেকে ফাইল দেখা, ডাউনলোড, আপলোড ও ম্যানেজ করা যায় (একই Wi-Fi / নেটওয়ার্কে)।

**সাপোর্টেড সিস্টেম (.deb):** Ubuntu 22.04+ · Linux Mint 21+ · Debian 12+ (এবং এগুলোর উপর ভিত্তি করা ডিস্ট্রো, যেমন Pop!_OS, Zorin, Raspberry Pi OS 64-bit)।
> Ubuntu 20.04 / Linux Mint 20 / Debian 11-এ Qt 6 নেই, তাই GUI অ্যাপ চলবে না। সেখানে শুধু `file-server-cli` সোর্স থেকে বিল্ড করে চালানো যায় (`-DBUILD_GUI=OFF`)।

## ওয়েব ইন্টারফেসে কী দেখা যায়
- **User folder** – বর্তমান ইউজারের হোম ফোল্ডার (যেমন `/home/rahim`), আলাদা সেকশনে।
- **Drives** – *Root filesystem (/)*, আলাদা মাউন্ট করা ডিস্ক/পার্টিশন (`/home`, `/mnt/...`), **USB / SD কার্ড** (`/media/...`), DVD, **নেটওয়ার্ক মাউন্ট** (NFS, Samba/CIFS, sshfs), এবং FUSE মাউন্ট। প্রতিটির খালি/মোট জায়গাসহ। সিস্টেমের ভেতরের জিনিস (`/proc`, `/sys`, `/dev`, snap, Docker, `/boot/efi`) দেখানো হয় না।
- ফোল্ডার ও ফাইল: ব্রাউজ, সার্চ, প্রিভিউ (ছবি/ভিডিও/অডিও/PDF/টেক্সট), টেক্সট এডিট, থাম্বনেইল, ড্র্যাগ-ড্রপ আপলোড, ডাউনলোড (ফোল্ডার ZIP হয়ে), রিনেম, কপি/কাট/পেস্ট, ডিলিট (**Trash**-এ যায়), ZIP তৈরি ও Unzip।
- ডট-ফাইল (`.bashrc` ইত্যাদি) ও `lost+found` ডিফল্টে লুকানো; ওয়েব UI-তে "hidden" অন করলে দেখা যায়।

## ইনস্টল
**১) GitHub Releases থেকে (সবচেয়ে সহজ)**
```bash
sudo apt install ./file-server_*_amd64.deb      # Raspberry Pi হলে arm64
```
এরপর অ্যাপ মেনু থেকে **File Server** খুলুন। (`apt install ./...` ব্যবহার করুন, `dpkg -i` নয়; তাহলে Qt লাইব্রেরি নিজে নেমে আসবে।)

**২) নিজে বিল্ড করে**
```bash
./build-deb.sh --install
```
স্ক্রিপ্টটি দরকারি প্যাকেজ (`cmake`, `qt6-base-dev` ...) নামায়, বিল্ড করে `.deb` বানায় ও ইনস্টল করে। শুধু `.deb` বানাতে `./build-deb.sh`। ইন্টারনেট লাগবে (QR কোড লাইব্রেরি `qrcodegen` নামানোর জন্য)।

**আনইনস্টল:** `sudo apt remove file-server`

## ব্যবহার
1. অ্যাপ খুলে **Start server** চাপুন (ডিফল্টে অ্যাপ খুললেই অটো-স্টার্ট)।
2. ফোনের ব্রাউজারে অ্যাপে দেখানো লিঙ্ক খুলুন বা QR স্ক্যান করুন।
3. **ফায়ারওয়াল:** Ubuntu/Mint-এ `ufw` ডিফল্টে বন্ধ, তাই সাধারণত কিছু করতে হয় না। `ufw` চালু থাকলে অ্যাপের *Allow in firewall (ufw)...* বাটন চাপুন (পাসওয়ার্ড চাইবে), অথবা টার্মিনালে: `sudo ufw allow 8080/tcp`।

সেটিংস: পোর্ট, পাসওয়ার্ড, সব ডিস্ক / ইউজার ফোল্ডার শেয়ার চালু-বন্ধ, **Read-only mode**, Trash, অ্যাপ খুললে অটো-স্টার্ট, লগইনের সময় স্টার্ট (`~/.config/autostart`), ট্রে-তে চলা।

> ⚠️ সংযোগ সাধারণ HTTP। শুধু বিশ্বস্ত নেটওয়ার্কে চালান এবং পাসওয়ার্ড দিন।
> ⚠️ **root হিসেবে চালাবেন না।** সাধারণ ইউজার হিসেবে চালালে শুধু সেই ইউজারের পড়া/লেখার অনুমতি থাকা ফাইলই দেখা যায়। root-এ চালালে নেটওয়ার্কের যে কেউ পুরো সিস্টেমের ফাইল পাবে।

### সিস্টেম ট্রে নিয়ে
- Linux Mint, Ubuntu, KDE, Xfce, Cinnamon: ট্রে আইকন ঠিকঠাক কাজ করে।
- **Debian-এর GNOME**-এ ডিফল্টে ট্রে নেই: `sudo apt install gnome-shell-extension-appindicator` করে এক্সটেনশন চালু করুন। ট্রে না থাকলে অ্যাপ নিজেই ধরে নেয় এবং জানালা বন্ধ করলে সার্ভারও বন্ধ হয়ে যায়।

### Trash কীভাবে কাজ করে
ডিলিট করলে ফাইল ডেস্কটপের Trash-এ যায় (freedesktop.org স্ট্যান্ডার্ড), তাই ফাইল ম্যানেজার (Nemo/Nautilus/Dolphin) থেকে **Restore** করা যায়। হোম ডিস্কের ফাইল যায় `~/.local/share/Trash`-এ, অন্য ডিস্ক/USB-র ফাইল যায় সেই ডিস্কের `.Trash-<uid>` ফোল্ডারে। Trash-এর ভেতরের ফাইল ডিলিট করলে সরাসরি মুছে যায়। Trash করা সম্ভব না হলে (যেমন কিছু নেটওয়ার্ক শেয়ার) ফাইল স্থায়ীভাবে মুছে যায়, ডিলিটের আগে ওয়েব UI সেটা জানায়।

## GUI ছাড়া (সার্ভার / SSH / Raspberry Pi)
প্যাকেজের সাথে `file-server-cli` আসে:
```bash
file-server-cli --port 8080 --password mypass          # --readonly, --no-trash, --help
```
লগইন ছাড়াই ব্যাকগ্রাউন্ডে চালাতে (systemd user service):
```bash
mkdir -p ~/.config/systemd/user
cat > ~/.config/systemd/user/file-server.service <<'UNIT'
[Unit]
Description=File Server
After=network-online.target
[Service]
ExecStart=/usr/bin/file-server-cli --port 8080 --password CHANGE_ME
Restart=on-failure
[Install]
WantedBy=default.target
UNIT
systemctl --user enable --now file-server
loginctl enable-linger "$USER"      # লগআউট করলেও চলতে থাকবে
```

## GitHub-এ অটো বিল্ড ও রিলিজ
`.github/workflows/build.yml` প্রতিটি `main`/`master` পুশে:
1. Ubuntu 22.04-এ Qt 6 দিয়ে বিল্ড করে (amd64 এবং arm64), 2. সার্ভারের অটোমেটেড টেস্ট চালায়, 3. `.deb` প্যাকেজ বানায়, 4. **নতুন GitHub Release** প্রকাশ করে (ভার্সন = `VERSION` ফাইল + রান নম্বর, যেমন `v1.0.7`)।

নির্দিষ্ট ভার্সন চাইলে `git tag v2.0.0 && git push origin v2.0.0`। মেজর/মাইনর বদলাতে `VERSION` ফাইল এডিট করুন।
রিপোজিটরিতে *Settings → Actions → General → Workflow permissions → Read and write* থাকতে হবে। arm64 রানার না থাকলে সেই অংশ চুপচাপ বাদ পড়ে, amd64 রিলিজ ঠিকই হয়।

## কাঠামো
| ফোল্ডার | কাজ |
|---|---|
| `src/core` | Qt-মুক্ত C++17 সার্ভার: HTTP, ফাইল API, ZIP/Unzip (নিজস্ব inflate)। `platform.cpp` = Linux-এর মাউন্ট শনাক্তকরণ, Trash, ইউজার ফোল্ডার |
| `src/gui` | Qt 6 Widgets GUI: স্ট্যাটাস, QR, সেটিংস, ট্রে, autostart, ufw |
| `web` | ব্রাউজার UI (`index.html`) |
| `tools` | `cli_main.cpp` – GUI ছাড়া সার্ভার (`file-server-cli`) |
| `packaging` | `.desktop` ফাইল (অ্যাপ মেনুর এন্ট্রি) |
| `tests` | `test_server.py` (সার্ভারের সাধারণ টেস্ট), `test_linux.py` (Trash, মাউন্ট শনাক্তকরণ) |

লোকাল বিল্ড:
```bash
sudo apt install build-essential cmake git qt6-base-dev libgl1-mesa-dev libxkbcommon-dev
cmake -S . -B build && cmake --build build -j
python3 tests/test_server.py build/file-server-cli && python3 tests/test_linux.py build/file-server-cli
```
শুধু সার্ভার (Qt ছাড়া): `cmake -S . -B build -DBUILD_GUI=OFF`।
