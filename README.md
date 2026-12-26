# Bridle

**English** | [简体中文](README_ZH.md)

**Bridle** is an open-source, lightweight, rule-driven user-mode privacy boundary for Windows, bringing **least-privilege resource visibility scoping** to traditional desktop applications.

## The Problem Bridle Solves

Modern mobile operating systems (Android / iOS) grant permissions per application at fine granularity — allowing a user to let an app access only its own folders while keeping unrelated personal files and installed-app lists out of reach.

Traditional Windows desktop security, by contrast, is scoped around **user accounts and tokens**, leaving users with a longstanding **binary permission dilemma**:

- **Refuse Administrator elevation**: applications whose manifest requires elevation refuse to start at all;
- **Grant Administrator elevation** (or even standard user privileges): the process inherits broad visibility over the user's filesystem, running process list, and registry — forcing an **all-or-nothing choice** with no built-in way to say **"grant what you need to run, and nothing beyond that"**, and no visibility into whether unrelated personal paths are ever touched.

Existing approaches leave a practical gap for everyday desktop software:

| Approach | Primary Focus | Practical Gap for Daily Scoping |
|---|---|---|
| **Default Windows UAC** | Binary elevation prompt | Grants or denies elevation as a whole; no per-app directory, process, or registry visibility scoping |
| **Antivirus / EDR** | Malware detection & removal | Designed to stop malicious code rather than enforce custom per-path visibility boundaries on legitimate apps |
| **VMs / Heavy Sandboxes** | Full environment isolation | High resource overhead and friction for everyday file workflows and desktop integration |
| **Bridle** | **Lightweight user-mode visibility boundary** | **Zero kernel driver, zero resident daemon; apps run normally while declared sensitive resources stay invisible, with incidental audit counts** |

### How Bridle Bridges the Gap

Instead of breaking apps by stripping elevation or trapping them inside heavy virtual environments, Bridle injects a minimal user-mode filter at process startup, turning a binary permission decision into a **declarative, shareable, auditable visibility boundary**:

1. **Declarative JSON Rules**: Define which directories or executables a rule applies to (whole-directory recursive PE discovery for both x64 and x86, wildcards, and regex) and which paths, processes, and registry keys should stay hidden — with explicit allow-list overrides for needed subfolders.
2. **Consistent Process-Tree Coverage**: Any x64 or x86 child or detached helper process spawned by a constrained target automatically inherits the same restriction clauses, keeping the boundary intact across multi-process suites.
3. **Incidental Audit Visibility**: Counts blocked lookups only when an interception actually occurs, making unexpected resource probes observable so users can verify and refine their rules.

---

## Key Features

- **Rule-First Architecture**: Rules are plain `.json` files in `rules/` — edit, copy, and share them directly. The CLI reconciles and executes strictly according to disk rules.
- **Whole-Directory & Regex Target Matching**: Target rules accept directory paths (recursively matching every valid non-DLL PE executable inside), exact paths, wildcards, `re:` regular expressions, and exclusion patterns.
- **Native x64 + x86 Support**: Ships both `bridle_hook64.dll` and `bridle_hook32.dll` built from the same C++20 codebase.
- **Full Process-Spawn Propagation**: Intercepts processes launched by a constrained target (including detached process groups and all four `x64↔x86` cross-architecture transitions) and pushes the same restriction policy down the chain.
- **Four-Dimension Visibility Scoping**: Covers **Filesystem** (directory listing, open, attribute probes, 8.3 short paths), **Processes** (Toolhelp & Win11 PSAPI), **Registry** (enum, open, create probes, WOW64 redirection), and **Local Network Environment** (virtual adapter hiding, MAC fingerprint masking, LAN ARP neighbor table hiding, consistent local port table & active `127.0.0.1` connect blocking, plus opt-in RFC1918 LAN scan & proxy hiding — without touching normal internet traffic).
- **Late-Loaded DLL Hooking & Integrity Check**: Uses `LdrRegisterDllNotification` to hook `iphlpapi.dll` / `ws2_32.dll` / `winhttp.dll` if loaded dynamically after startup, and passively flags when hooked entry points are restored externally.
- **Incidental Audit Counting**: Counts blocked probes in memory only when an interception actually happens (recording exact process name, kind, target, and hit count), lazily flushing every 5s during long-lived runs and atomically on process exit to `stats/`.
- **Zero Kernel Driver, Zero Resident Service**: Uses standard Windows IFEO triggers; `bridle.exe` injects before OEP, detaches cleanly, and exits immediately.

---

## Layout

```text
Bridle/
├── bridle-ui.exe       (x64) Lightweight Win32 + WebView2 rule configurator & audit viewer
├── bridle.exe          (x64) Rule engine, PE directory scanner, IFEO reconciler & dual-arch injector
├── bridle_hook64.dll   (x64) 64-bit filter runtime, spawn propagation & incidental audit
├── bridle_hook32.dll   (x86) 32-bit filter runtime, spawn propagation & incidental audit
├── rules/              Plain JSON rule files (single source of truth)
└── stats/              Aggregated interception statistics JSON
```

---

## Writing Rules

Drop any `.json` file into `rules/`. A rule may optionally inherit shared restrictions from a base rule via `extends` (such as `rules/privacy-baseline.json`), or stand completely on its own.

```json
{
  "version": 1,
  "name": "Example Suite",
  "enabled": true,
  "extends": ["privacy-baseline"],
  "target": {
    "include": [
      "C:\\Program Files\\SomeApp",
      "re:^D:\\\\Tools\\\\SomeApp_v[0-9]+\\\\.*\\.exe$"
    ],
    "exclude": [
      "*\\uninst*.exe"
    ]
  },
  "restrict": {
    "fs": {
      "hide": [
        "%USERPROFILE%\\.ssh",
        "%USERPROFILE%\\Documents\\Private",
        "re:.*\\.(kdbx|pem|key)$"
      ],
      "allow": [
        "%USERPROFILE%\\Documents\\Private\\PublicShare"
      ]
    },
    "process": {
      "hide": [
        "KeePass*.exe",
        "re:^(clash|v2ray|mihomo).*\\.exe$"
      ]
    },
    "registry": {
      "hide": [
        "HKCU\\Software\\Telegram Desktop",
        "re:HKCU\\\\Software\\\\(Clash|V2Ray).*"
      ]
    },
    "network": {
      "hide_adapters": [
        "re:(wintun|wireguard|tailscale|clash|mihomo|vmware|vbox|hyper-v)"
      ],
      "mask_mac": true,
      "hide_arp": true,
      "hide_lan": false,
      "hide_ports": [7890, 7891, 10808, 10809],
      "hide_proxy": false
    }
  }
}
```

### Matching Semantics

- **Whole Directory**: Putting a directory path in `target.include` recursively matches every valid non-DLL executable PE (`.exe` / `.com` / `.scr`) inside it.
- **Wildcards**: Case-insensitive `*` and `?`.
- **Regular Expressions**: Prefix with `re:` for case-insensitive ECMAScript regexes. Environment variables like `%USERPROFILE%` inside `re:` are automatically regex-escaped on expansion; registry regexes accept `re:HKCU\\...` and `re:HKLM\\...` shorthands.
- **Allow-List Priority**: `restrict.fs.allow` always overrides `restrict.fs.hide`.
- **Multi-Rule Merging**: When multiple enabled rules match the same executable, their restrictions are merged as a union.

---

## Quick Start

For everyday use, launch `bridle-ui.exe` directly for a lightweight graphical configurator (visual rule editing, native folder/exe picker, offline simulation, one-click IFEO sync, and audit viewer).

Every capability is also available from the CLI. By default, Bridle reads `rules/` and `stats/` next to `bridle.exe` (override the root via `BRIDLE_HOME`):

```powershell
# 0. Show overall status summary (rules, discovered targets, IFEO diff; supports --json)
.\bridle.exe status

# 1. Validate JSON, regex syntax, and inspect discovered x64/x86 executables
.\bridle.exe validate

# 2. Dry-simulate rule matching and restriction checks for a given executable
.\bridle.exe explain "C:\Program Files\SomeApp\Helper.exe" `
  --fs "$env:USERPROFILE\.ssh\id_rsa" `
  --proc "KeePassXC.exe" `
  --reg "HKCU\Software\Telegram Desktop"

# 3. Preview and reconcile IFEO triggers (Administrator terminal required to write IFEO)
.\bridle.exe apply --dry-run
.\bridle.exe apply

# 4. Launch an executable directly under rules without touching IFEO
.\bridle.exe run --wait "D:\Tools\SomeApp.exe"

# 5. View or clear recorded interception counts
.\bridle.exe stats
.\bridle.exe stats --clear

# 6. Remove all IFEO triggers created by Bridle
.\bridle.exe reset
```

---

## Build & Test

Requirements: Windows 10/11 (x64), Visual Studio 2022 (MSVC C++20 with both x64 and x86 toolsets), CMake 3.20+.

```powershell
# Build both x64 and x86 Release binaries into dist/
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Config Release

# Run all 10 dual-arch end-to-end test suites (directory PE scan, regex, 8.3 paths, x64<->x86 spawn, live IFEO)
powershell -ExecutionPolicy Bypass -File tests\run_tests.ps1
```

---

## 🚫 Non-Commercial Statement

This project was initiated by the developer out of personal interest and technical research, and is strictly **non-commercial** in nature:

- **Permanently Free**:
  This project is completely free, with **no paid features, memberships, subscriptions, or in-app purchases**. Every feature is fully open to all users.

- **No Sponsorship Channels**:
  The author has **never opened any sponsorship channels**, nor does the author **accept any financial donations** — to maintain the project's neutrality and purity.

- **Non-Profit Purpose**:
  This project involves no commercial operations, and the author derives no direct or indirect financial benefit from it.

- **Privacy & Research Oriented**:
  This project is positioned for **personal privacy protection, Windows internals research, software behavior observation, and education** — providing an open-source tool for the community, not a commercial product. Any commercial use of this project is the user's own initiative and is unrelated to this project.

- **License is GPL-3.0-only — no commercial exceptions**:
  This project is offered under the terms of the GPL-3.0 (see LICENSE), and every use must comply with that license in full. The author does not offer, and will not negotiate, dual licensing, commercial exceptions, or proprietary redistribution. Reselling this project for profit while ignoring GPL-3.0 obligations is copyright infringement.

- **Attribution and statement integrity (GPL-3.0 section 7(b) additional term)**:
  Under GPL-3.0 section 7(b) — the license's own mechanism for "requiring preservation of specified reasonable legal notices or author attributions": redistributing this project (modified or not) requires preserving this non-commercial statement and the author's attribution; removing, altering, or obscuring it is a license violation. This is not a further restriction on GPL-3.0 rights — it is the notice-preservation channel GPL-3.0 explicitly provides.

- **Official channels only**:
  Obtain this project only from this repository (GitHub) or other officially designated channels. Builds from any other source are unofficial, unverified, and used entirely at the downloader's own risk.

---

## ⚖️ Disclaimer

- **Purpose Limitation**:
  This project is intended for **personal privacy protection, systems security research, auditing software environments you own or are authorized to test, and educational purposes** only.
  Do not use this project for any illegal purposes (including but not limited to unauthorized interference with third-party computer systems, circumventing anti-cheat or game security mechanisms, bypassing software licensing protections, or any activity violating applicable laws).

- **Self-Authored Rule Responsibility**:
  This repository does not target or bundle rules for any specific third-party commercial software. Rule files are authored, reviewed, and enabled solely by the user, who assumes full responsibility for the scope and effects of their configuration.

- **No Third-Party Proprietary Code**:
  This project contains and distributes no proprietary third-party code or binaries; included open-source third-party libraries (such as Microsoft Detours) are redistributed in full compliance with their respective licenses.

- **Consequences Warning**:
  Modifying Windows IFEO registry keys or intercepting user-mode system calls **may cause target software to malfunction, fail to read settings, crash, or trigger integrity checks and terms-of-service restrictions**. Evaluate risks and back up important data before use. The developer and contributors **are not responsible for any data loss, account sanctions, legal liabilities, or other consequences** arising from such use.

- **No Warranty**:
  This software is provided under the terms of its license **"AS IS"**, **without any express or implied warranties**, including but not limited to the warranties of merchantability, fitness for a particular purpose, and non-infringement.

- **Limitation of Liability**:
  To the fullest extent permitted by applicable law, **in no event shall the author or contributors be liable** for any direct, indirect, incidental, special, or consequential damages arising out of or in connection with the use or inability to use this software, even if advised of the possibility of such damages.

- **User Responsibility**:
  Users assume all technical and legal responsibilities arising from the use of this project.

- **Final Interpretation**:
  The final interpretation of this disclaimer belongs to the author of this project.

---

## 💬 Contact

You are welcome to submit issues, suggestions, and bug reports via GitHub Issues.

## ⭐ Support the Project

If you find this project helpful, or appreciate its value in privacy protection and systems research, consider giving it a ⭐ on GitHub.

Thank you for your recognition.
