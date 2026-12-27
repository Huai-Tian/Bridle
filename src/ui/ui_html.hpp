#pragma once

#include <string>

namespace bridle::ui {

inline std::string get_ui_html() {
    static constexpr const char* kCss = R"BRIDLE_HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Bridle</title>
<style>
:root {
  --bg: #f3f3f3;
  --surface: #ffffff;
  --surface-2: #f9f9fb;
  --sidebar: #eceef2;
  --border: #e2e4ea;
  --border-strong: #ccd0da;
  --text: #1b1c1f;
  --text-muted: #5f6572;
  --accent: #0067c0;
  --accent-hover: #0058a8;
  --accent-soft: #e6f2fc;
  --ok: #107c10;
  --ok-soft: #e6f4ea;
  --warn: #9d5d00;
  --warn-soft: #fff4ce;
  --err: #c42b1c;
  --err-soft: #fde7e9;
  --mono: "Cascadia Mono", "Consolas", monospace;
  --sans: "Segoe UI Variable Text", "Segoe UI", "Microsoft YaHei UI", sans-serif;
  --radius: 8px;
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #202020;
    --surface: #2b2b2b;
    --surface-2: #242424;
    --sidebar: #1b1b1b;
    --border: #383838;
    --border-strong: #4d4d4d;
    --text: #f3f3f3;
    --text-muted: #a6aab2;
    --accent: #4cc2ff;
    --accent-hover: #6fd0ff;
    --accent-soft: rgba(76, 194, 255, 0.14);
    --ok: #6ccb5f;
    --ok-soft: rgba(108, 203, 95, 0.14);
    --warn: #fce100;
    --warn-soft: rgba(252, 225, 0, 0.14);
    --err: #ff99a4;
    --err-soft: rgba(255, 153, 164, 0.15);
  }
}
* { box-sizing: border-box; }
html, body {
  margin: 0; padding: 0; height: 100%;
  font-family: var(--sans); font-size: 13.5px; line-height: 1.45;
  background: var(--bg); color: var(--text);
  user-select: none; overflow: hidden;
}
.app { display: flex; height: 100vh; }

/* Sidebar */
.sidebar {
  width: 204px; flex-shrink: 0;
  background: var(--sidebar); border-right: 1px solid var(--border);
  display: flex; flex-direction: column; padding: 16px 10px 12px;
}
.brand { padding: 2px 10px 18px; }
.brand-title { font-size: 17px; font-weight: 700; }
.brand-sub { font-size: 11.5px; color: var(--text-muted); margin-top: 2px; }
.nav { display: flex; flex-direction: column; gap: 3px; flex: 1; }
.nav-btn {
  display: flex; align-items: center; gap: 10px;
  padding: 9px 12px; border: none; border-radius: 6px;
  background: transparent; color: var(--text); cursor: pointer;
  font: inherit; font-weight: 500; text-align: left; position: relative;
}
.nav-btn:hover { background: rgba(128,128,128,0.12); }
.nav-btn.active { background: var(--surface); font-weight: 600; box-shadow: 0 1px 2px rgba(0,0,0,0.06); }
.nav-btn.active::before {
  content: ""; position: absolute; left: 0; top: 8px; bottom: 8px; width: 3px;
  border-radius: 2px; background: var(--accent);
}
.nav-badge {
  margin-left: auto; font-size: 11px; padding: 1px 7px; border-radius: 10px;
  background: var(--warn-soft); color: var(--warn); font-weight: 600;
}
.sidebar-foot {
  padding-top: 10px; border-top: 1px solid var(--border);
  display: flex; flex-direction: column; gap: 6px;
}
.foot-meta { font-size: 11px; color: var(--text-muted); padding: 2px 6px 0; }

/* Main area */
.main { flex: 1; display: flex; flex-direction: column; min-width: 0; }
.page { display: none; flex: 1; overflow-y: auto; padding: 24px 28px; }
.page.active { display: block; }
.page-split.active { display: flex; flex-direction: column; padding: 0; overflow: hidden; }
.page-title { font-size: 20px; font-weight: 600; margin: 0 0 4px; }
.page-desc { font-size: 12.5px; color: var(--text-muted); margin: 0 0 18px; }

/* Cards */
.card {
  background: var(--surface); border: 1px solid var(--border);
  border-radius: var(--radius); padding: 16px 18px; margin-bottom: 14px;
}
.hero {
  display: flex; align-items: center; justify-content: space-between; gap: 16px;
  padding: 20px 22px; border-left: 4px solid var(--ok);
}
.hero.warn { border-left-color: var(--warn); }
.hero.err { border-left-color: var(--err); }
.hero.idle { border-left-color: var(--border-strong); }
.hero-title { font-size: 16px; font-weight: 600; }
.hero-sub { font-size: 12.5px; color: var(--text-muted); margin-top: 4px; }

.entry-grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 12px; margin-bottom: 14px; }
.entry-card {
  background: var(--surface); border: 1px solid var(--border); border-radius: var(--radius);
  padding: 16px 18px; cursor: pointer; text-align: left; color: var(--text); font: inherit;
  transition: border-color 0.12s, background 0.12s;
}
.entry-card:hover { border-color: var(--accent); background: var(--surface-2); }
.entry-label { font-size: 12px; color: var(--text-muted); }
.entry-val { font-size: 26px; font-weight: 700; margin: 4px 0 2px; }
.entry-sub { font-size: 12px; color: var(--text-muted); }

/* Buttons & badges */
.row { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; }
.between { display: flex; align-items: center; justify-content: space-between; gap: 10px; }
button.btn {
  padding: 6px 13px; border-radius: 6px; border: 1px solid var(--border-strong);
  background: var(--surface); color: var(--text); font: inherit; font-size: 13px;
  font-weight: 500; cursor: pointer;
}
button.btn:hover { background: rgba(128,128,128,0.1); }
button.btn:disabled { opacity: 0.45; cursor: not-allowed; }
button.btn-primary { background: var(--accent); color: #fff; border-color: var(--accent); }
button.btn-primary:hover { background: var(--accent-hover); border-color: var(--accent-hover); }
@media (prefers-color-scheme: dark) { button.btn-primary { color: #111; } }
button.btn-danger { color: var(--err); border-color: var(--err); }
button.btn-danger:hover { background: var(--err-soft); }
button.btn-sm { padding: 4px 10px; font-size: 12px; }
button.icon-del {
  border: none; background: transparent; color: var(--text-muted); cursor: pointer;
  font-size: 15px; line-height: 1; padding: 2px 6px; border-radius: 4px;
}
button.icon-del:hover { background: var(--err-soft); color: var(--err); }

.pill { display: inline-block; padding: 2px 8px; border-radius: 10px; font-size: 11.5px; font-weight: 600; }
.pill-ok { background: var(--ok-soft); color: var(--ok); }
.pill-warn { background: var(--warn-soft); color: var(--warn); }
.pill-err { background: var(--err-soft); color: var(--err); }
.pill-accent { background: var(--accent-soft); color: var(--accent); }
.pill-muted { background: rgba(128,128,128,0.14); color: var(--text-muted); }
.mono { font-family: var(--mono); font-size: 12px; user-select: text; word-break: break-all; }
.hint { font-size: 12px; color: var(--text-muted); }

/* Split workspaces (Apps & Templates) */
.split { display: flex; flex: 1; min-height: 0; }
.list-col {
  width: 280px; flex-shrink: 0; border-right: 1px solid var(--border);
  background: var(--surface-2); display: flex; flex-direction: column;
}
.list-head {
  padding: 12px 14px; border-bottom: 1px solid var(--border);
  display: flex; align-items: center; justify-content: space-between; gap: 6px;
}
.list-body { flex: 1; overflow-y: auto; padding: 8px; display: flex; flex-direction: column; gap: 5px; }
.list-card {
  padding: 10px 12px; border-radius: 7px; border: 1px solid transparent;
  cursor: pointer; background: transparent;
}
.list-card:hover { background: rgba(128,128,128,0.08); }
.list-card.selected { background: var(--surface); border-color: var(--border-strong); }
.list-card-name { font-weight: 600; font-size: 13.5px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.list-card-sub { font-size: 11.5px; color: var(--text-muted); margin-top: 3px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }

.detail-col { flex: 1; display: flex; flex-direction: column; min-width: 0; }
.detail-scroll { flex: 1; overflow-y: auto; padding: 20px 24px; }
.detail-bar {
  padding: 12px 24px; border-top: 1px solid var(--border); background: var(--surface);
  display: flex; align-items: center; justify-content: space-between; gap: 10px;
}

/* HMA-style rows & switches */
.setting-row {
  display: flex; align-items: center; justify-content: space-between; gap: 14px;
  padding: 12px 14px; border: 1px solid var(--border); border-radius: 7px;
  background: var(--surface-2); margin-bottom: 8px; cursor: pointer;
}
.setting-row:hover { border-color: var(--border-strong); }
.setting-row.checked { border-color: var(--accent); background: var(--accent-soft); }
.item-row {
  display: flex; align-items: center; justify-content: space-between; gap: 10px;
  padding: 8px 11px; border: 1px solid var(--border); border-radius: 6px;
  background: var(--surface-2); margin-bottom: 6px;
}

.switch { position: relative; display: inline-block; width: 36px; height: 20px; flex-shrink: 0; }
.switch input { opacity: 0; width: 0; height: 0; }
.slider {
  position: absolute; inset: 0; background: var(--border-strong); border-radius: 20px;
  cursor: pointer; transition: 0.15s;
}
.slider::before {
  content: ""; position: absolute; width: 14px; height: 14px; left: 3px; top: 3px;
  background: #fff; border-radius: 50%; transition: 0.15s;
}
.switch input:checked + .slider { background: var(--accent); }
.switch input:checked + .slider::before { transform: translateX(16px); }

/* Inputs & tabs */
input[type="text"], textarea, select {
  width: 100%; padding: 7px 10px; border-radius: 6px;
  border: 1px solid var(--border-strong); background: var(--surface-2); color: var(--text);
  font-family: var(--sans); font-size: 13px; outline: none; user-select: text;
}
textarea { font-family: var(--mono); font-size: 12px; min-height: 68px; resize: vertical; }
input[type="text"]:focus, textarea:focus, select:focus { border-color: var(--accent); }
label.sec-title { display: block; font-size: 13px; font-weight: 600; margin-bottom: 8px; }

.subtabs { display: flex; gap: 4px; border-bottom: 1px solid var(--border); margin-bottom: 14px; }
.subtab {
  padding: 7px 14px; border: none; border-bottom: 2px solid transparent;
  background: transparent; color: var(--text-muted); font: inherit; font-weight: 500; cursor: pointer;
}
.subtab.active { color: var(--accent); border-bottom-color: var(--accent); font-weight: 600; }

details.adv {
  border: 1px solid var(--border); border-radius: var(--radius);
  background: var(--surface); margin-top: 14px;
}
details.adv summary {
  padding: 12px 16px; cursor: pointer; font-weight: 600; font-size: 13px;
  color: var(--text-muted); list-style: none; display: flex; justify-content: space-between;
}
details.adv summary::after { content: "展开 ▾"; font-size: 12px; font-weight: 400; }
details.adv[open] summary::after { content: "收起 ▴"; }
details.adv .adv-body { padding: 4px 16px 16px; border-top: 1px solid var(--border); }

.chips { display: flex; flex-wrap: wrap; gap: 6px; margin-bottom: 10px; }
.chip {
  padding: 4px 10px; border-radius: 14px; font-size: 12px; cursor: pointer;
  border: 1px solid var(--border-strong); background: var(--surface-2); color: var(--text-muted);
}
.chip.on { background: var(--accent-soft); border-color: var(--accent); color: var(--accent); font-weight: 600; }

.tbl { width: 100%; border-collapse: collapse; font-size: 12.5px; }
.tbl th, .tbl td { text-align: left; padding: 8px 10px; border-bottom: 1px solid var(--border); }
.tbl th { font-size: 11.5px; color: var(--text-muted); font-weight: 600; }
.empty { text-align: center; padding: 40px 18px; color: var(--text-muted); }

.toast {
  position: fixed; right: 20px; bottom: 20px; z-index: 99;
  padding: 10px 16px; border-radius: 6px; font-size: 13px; font-weight: 500;
  background: var(--surface); border: 1px solid var(--border-strong);
  box-shadow: 0 6px 20px rgba(0,0,0,0.18); display: none; max-width: 460px;
}
.toast.show { display: block; }
.toast.err { border-color: var(--err); color: var(--err); }
.toast.ok { border-color: var(--ok); color: var(--ok); }
</style>
</head>
)BRIDLE_HTML";

    static constexpr const char* kHtml = R"BRIDLE_HTML(<body>
<div class="app">
  <aside class="sidebar">
    <div class="brand">
      <div class="brand-title">Bridle</div>
      <div class="brand-sub">用户态隐私边界</div>
    </div>
    <nav class="nav">
      <button class="nav-btn active" data-tab="home">首页 <span class="nav-badge" id="navDiffBadge" style="display:none">0</span></button>
      <button class="nav-btn" data-tab="apps">受控软件</button>
      <button class="nav-btn" data-tab="templates">隐私模板</button>
      <button class="nav-btn" data-tab="audit">记录与检测</button>
    </nav>
    <div class="sidebar-foot">
      <button class="btn btn-sm" id="btnOpenRulesDir">打开规则文件夹</button>
      <button class="btn btn-sm" id="btnRefresh">刷新状态</button>
      <div class="foot-meta">v0.2.0 · x64 + x86</div>
    </div>
  </aside>

  <main class="main">
    <!-- 1. Home -->
    <section class="page active" id="page-home">
      <h1 class="page-title">概览</h1>
      <p class="page-desc">选择软件、勾选模板、同步生效——规则全部以纯 JSON 保存在磁盘，零后台常驻。</p>

      <div class="card hero" id="heroCard">
        <div>
          <div class="hero-title" id="heroTitle">正在读取状态...</div>
          <div class="hero-sub" id="heroSub"></div>
        </div>
        <div class="row">
          <button class="btn btn-primary" id="btnApply">同步生效</button>
          <button class="btn btn-danger" id="btnReset">撤销全部</button>
        </div>
      </div>

      <div class="entry-grid">
        <button class="entry-card" id="goApps">
          <div class="entry-label">受控软件</div>
          <div class="entry-val" id="valApps">0</div>
          <div class="entry-sub" id="subApps">点击管理要限制的软件</div>
        </button>
        <button class="entry-card" id="goTemplates">
          <div class="entry-label">隐私模板</div>
          <div class="entry-val" id="valTemplates">0</div>
          <div class="entry-sub" id="subTemplates">定义要隐藏哪些资源</div>
        </button>
        <button class="entry-card" id="goAudit">
          <div class="entry-label">累计拦截</div>
          <div class="entry-val" id="valBlocked">0</div>
          <div class="entry-sub">查看拦截记录与离线检测</div>
        </button>
      </div>

      <details class="adv" id="homeDetails">
        <summary>系统与 IFEO 同步详情</summary>
        <div class="adv-body">
          <div class="row" id="runtimePills" style="margin:10px 0"></div>
          <div class="hint" style="margin-bottom:10px">规则目录：<span class="mono" id="homeRulesDir"></span></div>
          <div id="homeDiffBox" style="margin-bottom:12px"></div>
          <div id="homeTargetsBox"></div>
        </div>
      </details>
    </section>

    <!-- 2. Apps (HMA-OSS App Manage style) -->
    <section class="page page-split" id="page-apps">
      <div class="split">
        <div class="list-col">
          <div class="list-head">
            <span style="font-weight:600">受控软件</span>
            <div class="row" style="gap:4px">
              <button class="btn btn-sm btn-primary" id="btnAddAppDir">+ 目录</button>
              <button class="btn btn-sm" id="btnAddAppExe">+ 程序</button>
            </div>
          </div>
          <div class="list-body" id="appsList"></div>
        </div>

        <div class="detail-col">
          <div class="detail-scroll" id="appDetailEmpty">
            <div class="empty">
              <div style="font-size:15px;font-weight:600;color:var(--text);margin-bottom:6px">还没有选中受控软件</div>
              <div class="hint" style="margin-bottom:16px">点击左上角「+ 目录」选择软件安装文件夹（自动覆盖其中全部 64/32 位 exe），或直接将文件夹 / 快捷方式拖进窗口。</div>
              <div class="row" style="justify-content:center">
                <button class="btn btn-primary" id="btnEmptyAddDir">选择软件目录</button>
                <button class="btn" id="btnEmptyAddExe">选择单个程序</button>
              </div>
            </div>
          </div>

          <div class="detail-scroll" id="appDetailBody" style="display:none">
            <div class="card">
              <div class="between" style="margin-bottom:12px">
                <input type="text" id="appName" placeholder="软件名称" style="font-size:15px;font-weight:600;max-width:340px">
                <label class="row" style="font-size:13px;font-weight:600">
                  启用管控
                  <span class="switch"><input type="checkbox" id="appEnabled"><span class="slider"></span></span>
                </label>
              </div>
              <div class="between" style="margin-bottom:6px">
                <span class="hint">生效范围（目录将自动覆盖其下全部可执行文件）</span>
                <div class="row">
                  <button class="btn btn-sm" id="btnAppAddDir">+ 目录</button>
                  <button class="btn btn-sm" id="btnAppAddExe">+ 程序</button>
                </div>
              </div>
              <div id="appTargetsList"></div>
            </div>

            <div class="card">
              <label class="sec-title">套用隐私模板</label>
              <div class="hint" style="margin-bottom:10px">勾选即可隐藏模板中声明的所有敏感文件、进程与注册表，无需重复配置。</div>
              <div id="appTemplatesBox"></div>
            </div>

            <details class="adv" id="appAdv">
              <summary>进阶设置（白名单 / 排除项 / 专属规则与正则）</summary>
              <div class="adv-body">
                <div style="margin-top:10px;margin-bottom:12px">
                  <div class="between" style="margin-bottom:6px">
                    <label class="sec-title" style="margin:0">文件白名单例外（优先放行）</label>
                    <button class="btn btn-sm" id="btnAppAllowDir">+ 添加目录</button>
                  </div>
                  <div id="appAllowList"></div>
                </div>
                <div style="margin-bottom:12px">
                  <label class="sec-title">排除的可执行文件（每行一条）</label>
                  <textarea id="appExclude" style="min-height:48px" placeholder="*\uninst*.exe"></textarea>
                </div>
                <div style="margin-bottom:12px">
                  <label class="sec-title">手动添加目标路径或正则（re:）</label>
                  <div class="row">
                    <input type="text" id="appManualTarget" placeholder="例如 re:^D:\\Tools\\App_v[0-9]+\\.*\.exe$" style="flex:1">
                    <button class="btn btn-sm" id="btnAppAddManual">添加</button>
                  </div>
                </div>
                <div style="margin-bottom:12px">
                  <label class="sec-title">此软件专属隐藏文件（每行一条，支持 re:）</label>
                  <textarea id="appExtraFs" placeholder="仅对该软件额外隐藏的路径或正则"></textarea>
                </div>
                <div style="display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:12px">
                  <div>
                    <label class="sec-title">专属隐藏进程</label>
                    <textarea id="appExtraProc" style="min-height:54px"></textarea>
                  </div>
                  <div>
                    <label class="sec-title">专属隐藏注册表</label>
                    <textarea id="appExtraReg" style="min-height:54px"></textarea>
                  </div>
                </div>
                <div style="display:grid;grid-template-columns:1fr 1fr 1fr;gap:10px;margin-bottom:12px">
                  <div>
                    <label class="sec-title">黑白名单模式（覆盖模板）</label>
                    <select id="appListMode">
                      <option value="inherit">跟随模板</option>
                      <option value="blacklist">黑名单（仅隐藏指定项）</option>
                      <option value="whitelist">白名单（仅放行指定项）</option>
                    </select>
                  </div>
                  <div>
                    <label class="sec-title">专属放行进程（每行一条）</label>
                    <textarea id="appAllowProc" style="min-height:54px" placeholder="白名单模式下允许看见的进程"></textarea>
                  </div>
                  <div>
                    <label class="sec-title">专属放行注册表（每行一条）</label>
                    <textarea id="appAllowReg" style="min-height:54px" placeholder="白名单模式下允许访问的注册表"></textarea>
                  </div>
                </div>
                <div style="display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:12px">
                  <div>
                    <label class="sec-title">系统代理隐藏（覆盖模板）</label>
                    <select id="appNetHideProxy">
                      <option value="inherit">跟随模板</option>
                      <option value="on">强制开启（隐藏代理）</option>
                      <option value="off">强制关闭（允许直读代理）</option>
                    </select>
                  </div>
                  <div>
                    <label class="sec-title">局域网扫描拦截（覆盖模板）</label>
                    <select id="appNetHideLan">
                      <option value="inherit">跟随模板</option>
                      <option value="on">强制开启（放行网关/DNS）</option>
                      <option value="off">强制关闭</option>
                    </select>
                  </div>
                  <div>
                    <label class="sec-title">MAC 地址脱敏（覆盖模板）</label>
                    <select id="appNetMaskMac">
                      <option value="inherit">跟随模板</option>
                      <option value="on">强制开启</option>
                      <option value="off">强制关闭</option>
                    </select>
                  </div>
                  <div>
                    <label class="sec-title">ARP 邻居表隐藏（覆盖模板）</label>
                    <select id="appNetHideArp">
                      <option value="inherit">跟随模板</option>
                      <option value="on">强制开启</option>
                      <option value="off">强制关闭</option>
                    </select>
                  </div>
                </div>
                <div style="margin-bottom:12px;padding:10px 12px;border:1px solid var(--border);border-radius:8px;background:var(--surface-2)">
                  <div class="between" style="margin-bottom:8px">
                    <span class="sec-title" style="margin:0">独立设备指纹覆写（留空则跟随模板）</span>
                    <div class="row">
                      <button class="btn btn-sm btn-primary" id="btnRandAppAllFp">🎲 一键随机独立指纹</button>
                      <button class="btn btn-sm" id="btnClearAppAllFp">跟随模板</button>
                    </div>
                  </div>
                  <div style="display:grid;grid-template-columns:1fr 1fr;gap:8px">
                    <div>
                      <div class="hint" style="margin-bottom:3px">MAC 地址</div>
                      <input type="text" id="appFakeMac" placeholder="留空跟随模板">
                    </div>
                    <div>
                      <div class="hint" style="margin-bottom:3px">机器指纹 MachineGuid</div>
                      <input type="text" id="appFakeGuid" placeholder="留空跟随模板">
                    </div>
                    <div>
                      <div class="hint" style="margin-bottom:3px">系统卷序列号 VolumeSerial</div>
                      <input type="text" id="appFakeVol" placeholder="如 A4F2-1C9E（留空跟随模板）">
                    </div>
                    <div>
                      <div class="hint" style="margin-bottom:3px">计算机名 ComputerName</div>
                      <input type="text" id="appFakeComp" placeholder="如 DESKTOP-7F2A9C1（留空跟随模板）">
                    </div>
                    <div style="grid-column:span 2">
                      <div class="hint" style="margin-bottom:3px">系统产品 ID (ProductId)</div>
                      <input type="text" id="appFakeProd" placeholder="如 00330-80000-00000-AA123（留空跟随模板）">
                    </div>
                  </div>
                </div>
                <div class="between">
                  <span class="hint">对应文件：<span class="mono" id="appFileHint"></span></span>
                  <button class="btn btn-sm btn-danger" id="btnDeleteApp">删除此软件配置</button>
                </div>
              </div>
            </details>
          </div>

          <div class="detail-bar" id="appDetailBar" style="display:none">
            <span class="hint">保存后同步 IFEO 即刻生效</span>
            <div class="row">
              <button class="btn" id="btnSaveApp">仅保存</button>
              <button class="btn btn-primary" id="btnSaveApplyApp">保存并同步生效</button>
            </div>
          </div>
        </div>
      </div>
    </section>

    <!-- 3. Templates (HMA-OSS Template Manage style) -->
)BRIDLE_HTML";

    static constexpr const char* kHtml2 = R"BRIDLE_HTML(
    <section class="page page-split" id="page-templates">
      <div class="split">
        <div class="list-col">
          <div class="list-head">
            <span style="font-weight:600">隐私模板</span>
            <button class="btn btn-sm btn-primary" id="btnNewTpl">+ 新建</button>
          </div>
          <div class="list-body" id="tplList"></div>
        </div>

        <div class="detail-col">
          <div class="detail-scroll" id="tplDetailWrap">
            <div class="card">
              <div class="between" style="margin-bottom:10px">
                <input type="text" id="tplName" placeholder="模板名称（如 隐私基线）" style="font-size:15px;font-weight:600;max-width:340px">
                <span class="hint">文件：<span class="mono" id="tplFileHint"></span></span>
              </div>
              <div class="between" style="margin-bottom:14px;gap:12px">
                <div class="row">
                  <span style="font-size:13px;font-weight:600">列表模式：</span>
                  <select id="tplMode" style="width:auto;min-width:260px">
                    <option value="blacklist">黑名单模板（隐藏清单项）</option>
                    <option value="whitelist">白名单模板（仅放行清单项，留空=什么都不给）</option>
                  </select>
                </div>
                <span class="hint" id="tplModeHint"></span>
              </div>

              <div class="subtabs" id="tplSubtabs">
                <button class="subtab active" data-sub="fs" id="tabTplFs">隐藏文件 / 目录</button>
                <button class="subtab" data-sub="proc" id="tabTplProc">隐藏进程</button>
                <button class="subtab" data-sub="reg" id="tabTplReg">隐藏注册表</button>
                <button class="subtab" data-sub="net">网络与指纹</button>
              </div>

              <div id="tplStdPane">
                <div id="tplQuickBar" style="margin-bottom:10px">
                  <div class="hint" id="tplQuickTitle" style="margin-bottom:6px">常用隐私项一键勾选：</div>
                  <div class="chips" id="tplQuickChips"></div>
                </div>

                <div id="tplItemsList"></div>

                <div class="row" style="margin-top:12px">
                  <input type="text" id="tplAddInput" placeholder="输入路径、通配符或 re:正则..." style="flex:1">
                  <button class="btn btn-sm" id="btnTplPickDir">选目录</button>
                  <button class="btn btn-sm btn-primary" id="btnTplAddItem">添加</button>
                </div>
              </div>

              <div id="tplNetPane" style="display:none">
                <div style="padding:12px 14px;border:1px solid var(--border);border-radius:8px;background:var(--surface-2);margin-bottom:12px">
                  <div class="between" style="gap:10px">
                    <div>
                      <div style="font-weight:600;font-size:13.5px">设备指纹脱敏（给假值，不报错不罢工）</div>
                      <div class="hint" id="tplFpSummary" style="margin-top:2px">点击右侧按钮即可一键生成 5 项逼真假指纹（MAC / MachineGuid / 卷序列号 / 计算机名 / ProductId）</div>
                    </div>
                    <div class="row">
                      <button class="btn btn-sm btn-primary" id="btnRandTplAllFp">🎲 一键随机指纹</button>
                      <button class="btn btn-sm" id="btnClearTplAllFp">恢复真实</button>
                    </div>
                  </div>
                </div>

                <div class="setting-row" id="rowMaskMac">
                  <div><div>脱敏真实 MAC 地址</div><div class="hint">保留主网卡联网能力，替换真实硬件 MAC</div></div>
                  <label class="switch"><input type="checkbox" id="tplMaskMac"><span class="slider"></span></label>
                </div>
                <div class="setting-row" id="rowHideArp">
                  <div><div>隐藏局域网 ARP 邻居表</div><div class="hint">阻止通过 ARP 缓存枚举同网段在线主机</div></div>
                  <label class="switch"><input type="checkbox" id="tplHideArp"><span class="slider"></span></label>
                </div>

                <details id="tplNetAdv" style="margin-top:12px">
                  <summary style="cursor:pointer;font-size:13px;font-weight:600;color:var(--text-muted);padding:6px 0">
                    进阶：逐项微调 5 项设备指纹、局域网扫描、代理与网卡端口
                  </summary>
                  <div style="padding-top:10px">
                    <div style="display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:12px">
                      <div>
                        <label class="sec-title">MAC 地址</label>
                        <div class="row">
                          <input type="text" id="tplFakeMac" placeholder="默认 02:00:00:00:00:01" style="flex:1">
                          <button class="btn btn-sm" id="btnRandTplMac">随机</button>
                        </div>
                      </div>
                      <div>
                        <label class="sec-title">MachineGuid（机器唯一 ID）</label>
                        <div class="row">
                          <input type="text" id="tplFakeGuid" placeholder="留空=读取真实值" style="flex:1">
                          <button class="btn btn-sm" id="btnRandTplGuid">随机</button>
                        </div>
                      </div>
                      <div>
                        <label class="sec-title">系统卷序列号（VolumeSerial）</label>
                        <div class="row">
                          <input type="text" id="tplFakeVol" placeholder="留空=读取真实值（如 A4F2-1C9E）" style="flex:1">
                          <button class="btn btn-sm" id="btnRandTplVol">随机</button>
                        </div>
                      </div>
                      <div>
                        <label class="sec-title">计算机名（ComputerName）</label>
                        <div class="row">
                          <input type="text" id="tplFakeComp" placeholder="留空=读取真实值（如 DESKTOP-7F2A9C1）" style="flex:1">
                          <button class="btn btn-sm" id="btnRandTplComp">随机</button>
                        </div>
                      </div>
                      <div style="grid-column:span 2">
                        <label class="sec-title">系统产品 ID（ProductId）</label>
                        <div class="row">
                          <input type="text" id="tplFakeProd" placeholder="留空=读取真实值（如 00330-80000-00000-AA123）" style="flex:1">
                          <button class="btn btn-sm" id="btnRandTplProd">随机</button>
                        </div>
                      </div>
                    </div>

                    <div class="setting-row" id="rowHideLan">
                      <div><div>阻止局域网私有网段主动扫描</div><div class="hint">拦截 RFC1918 私有网段探测与 ICMP Ping（自动放行网关与 DNS）</div></div>
                      <label class="switch"><input type="checkbox" id="tplHideLan"><span class="slider"></span></label>
                    </div>
                    <div class="setting-row" id="rowHideProxy">
                      <div><div>隐藏系统代理与代理环境变量</div><div class="hint">隐藏 WinHTTP 代理配置与 HTTP_PROXY 等变量（需走代理的软件请勿开启）</div></div>
                      <label class="switch"><input type="checkbox" id="tplHideProxy"><span class="slider"></span></label>
                    </div>

                    <div style="margin-top:12px">
                      <div class="between" style="margin-bottom:6px">
                        <label class="sec-title" style="margin:0">隐藏虚拟 / 代理网卡（支持 re: 正则）</label>
                        <button class="btn btn-sm" id="btnQuickVirtNic">+ 常见虚拟/代理网卡</button>
                      </div>
                      <div id="tplAdaptersList"></div>
                      <div class="row" style="margin-top:6px">
                        <input type="text" id="tplAddAdapterInput" placeholder="例如 re:(wintun|wireguard|clash|vmware)" style="flex:1">
                        <button class="btn btn-sm btn-primary" id="btnTplAddAdapter">添加</button>
                      </div>
                    </div>

                    <div style="margin-top:12px">
                      <label class="sec-title">隐藏本机端口（同步拦截端口表枚举与 127.0.0.1 主动探测）</label>
                      <div class="chips" id="tplPortChips"></div>
                      <div class="row" style="margin-top:6px">
                        <input type="text" id="tplAddPortInput" placeholder="输入端口号，如 7890" style="max-width:180px">
                        <button class="btn btn-sm btn-primary" id="btnTplAddPort">添加端口</button>
                      </div>
                    </div>
                  </div>
                </details>
              </div>
            </div>
          </div>

          <div class="detail-bar">
            <button class="btn btn-danger" id="btnDeleteTpl">删除模板</button>
            <div class="row">
              <button class="btn" id="btnSaveTpl">保存模板</button>
              <button class="btn btn-primary" id="btnSaveApplyTpl">保存并同步</button>
            </div>
          </div>
        </div>
      </div>
    </section>

    <!-- 4. Audit & Check -->
    <section class="page" id="page-audit">
      <div class="between" style="margin-bottom:10px">
        <h1 class="page-title" style="margin:0">记录与检测</h1>
      </div>
      <div class="subtabs" id="auditSubtabs">
        <button class="subtab active" data-sub="logs">拦截记录</button>
        <button class="subtab" data-sub="check">模拟检测</button>
      </div>

      <div id="audit-logs">
        <div class="between" style="margin-bottom:12px">
          <input type="text" id="statsFilter" placeholder="搜索进程名或被拦截的路径..." style="max-width:280px">
          <div class="row">
            <button class="btn btn-sm" id="btnRefreshStats">刷新记录</button>
            <button class="btn btn-sm btn-danger" id="btnClearStats">清空全部记录</button>
          </div>
        </div>
        <div id="statsBox"></div>
      </div>

      <div id="audit-check" style="display:none">
        <div class="card">
          <div class="between" style="margin-bottom:6px">
            <label class="sec-title" style="margin:0">目标程序路径</label>
            <button class="btn btn-sm" id="btnPickTestExe">选择程序</button>
          </div>
          <input type="text" id="exExe" placeholder="C:\Program Files\SomeApp\Helper.exe" style="margin-bottom:12px">
          <div style="display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:12px">
            <div>
              <label class="sec-title">测试文件路径（可选）</label>
              <input type="text" id="exFs" placeholder="%USERPROFILE%\.ssh\id_rsa">
            </div>
            <div>
              <label class="sec-title">测试进程名（可选）</label>
              <input type="text" id="exProc" placeholder="KeePassXC.exe">
            </div>
          </div>
          <div style="margin-bottom:12px">
            <label class="sec-title">测试注册表路径（可选）</label>
            <input type="text" id="exReg" placeholder="HKCU\Software\Telegram Desktop">
          </div>
          <button class="btn btn-primary" id="btnRunExplain">立即检测</button>
        </div>
        <div class="card" id="exResultCard" style="display:none">
          <label class="sec-title">检测结果</label>
          <div id="exResultBody"></div>
        </div>
      </div>
    </section>
  </main>
</div>
<div class="toast" id="toast"></div>
)BRIDLE_HTML";

    static constexpr const char* kJs1 = R"BRIDLE_HTML(<script>
(() => {
  let state = null;
  let curApp = null;     // working copy of selected app rule
  let curTpl = null;     // working copy of selected template rule
  let tplSub = 'fs';     // 'fs' | 'proc' | 'reg'
  let reqSeq = 0;
  const pending = new Map();

  const QUICK_FS = [
    { label: 'SSH 密钥 (.ssh)', val: '%USERPROFILE%\\.ssh' },
    { label: 'GPG 密钥 (.gnupg)', val: '%USERPROFILE%\\.gnupg' },
    { label: 'AWS 凭证 (.aws)', val: '%USERPROFILE%\\.aws' },
    { label: 'Chrome 数据', val: '%LOCALAPPDATA%\\Google\\Chrome\\User Data' },
    { label: 'Edge 数据', val: '%LOCALAPPDATA%\\Microsoft\\Edge\\User Data' },
    { label: 'Firefox 配置', val: '%APPDATA%\\Mozilla\\Firefox\\Profiles' },
    { label: '密钥后缀正则 (.kdbx/.pem)', val: 're:.*\\.(kdbx|pem|p12|pfx)$' }
  ];
  const QUICK_WL_FS = [
    { label: '+ C:\\Windows', val: 'C:\\Windows' },
    { label: '+ %TEMP%', val: '%TEMP%' },
    { label: '+ ProgramData\\Microsoft', val: 'C:\\ProgramData\\Microsoft' },
    { label: '+ Common Files', val: 'C:\\Program Files\\Common Files' }
  ];
  const QUICK_WL_REG = [
    { label: '+ HKLM\\System', val: 'HKLM\\System' },
    { label: '+ HKLM\\Software\\Microsoft', val: 'HKLM\\Software\\Microsoft' },
    { label: '+ HKLM\\Software\\Classes', val: 'HKLM\\Software\\Classes' },
    { label: '+ HKCU\\Software\\Microsoft', val: 'HKCU\\Software\\Microsoft' },
    { label: '+ HKCU\\Control Panel', val: 'HKCU\\Control Panel' }
  ];

  function rpc(action, payload) {
    return new Promise((resolve, reject) => {
      const id = String(++reqSeq);
      pending.set(id, { resolve, reject });
      window.chrome.webview.postMessage(JSON.stringify({ id, action, payload: payload || {} }));
    });
  }

  window.chrome.webview.addEventListener('message', (ev) => {
    const msg = typeof ev.data === 'string' ? JSON.parse(ev.data) : ev.data;
    if (msg && msg.event === 'droppedPath') {
      handleDroppedPath(msg.path);
      return;
    }
    const p = pending.get(msg.id);
    if (!p) return;
    pending.delete(msg.id);
    if (msg.ok) p.resolve(msg.data);
    else p.reject(new Error(msg.error || '操作失败'));
  });

  function toast(text, type) {
    const el = document.getElementById('toast');
    el.textContent = text;
    el.className = 'toast show ' + (type || '');
    clearTimeout(el._t);
    el._t = setTimeout(() => { el.className = 'toast'; }, 3200);
  }
  function clearEl(el) { while (el.firstChild) el.removeChild(el.firstChild); }
  function mk(tag, cls, text) {
    const e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }
  function splitLines(s) { return (s || '').split(/\r?\n/).map(x => x.trim()).filter(Boolean); }
  function basenameOf(p) {
    const clean = p.replace(/[\\/]+$/, '');
    const parts = clean.split(/[\\/]/);
    return (parts[parts.length - 1] || 'app').replace(/\.(exe|com|scr)$/i, '');
  }
  function makeUniqueId(label, prefix) {
    const base = (label || '').toLowerCase().replace(/[^a-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '') ||
                 (prefix + '-' + String(Date.now()).slice(-5));
    const used = new Set(((state && state.rules) || []).map(r => r.id));
    if (!used.has(base)) return base;
    for (let i = 2; i < 999; i++) {
      if (!used.has(base + '-' + i)) return base + '-' + i;
    }
    return base + '-' + Date.now();
  }

  function allApps() { return ((state && state.rules) || []).filter(r => r.has_targets); }
  function allTpls() { return ((state && state.rules) || []).filter(r => !r.has_targets); }

  function switchTab(tab) {
    document.querySelectorAll('.nav-btn').forEach(b => b.classList.toggle('active', b.dataset.tab === tab));
    document.querySelectorAll('.page').forEach(p => p.classList.remove('active'));
    document.getElementById('page-' + tab).classList.add('active');
  }
  document.querySelectorAll('.nav-btn').forEach(b => b.addEventListener('click', () => switchTab(b.dataset.tab)));
  document.getElementById('goApps').addEventListener('click', () => switchTab('apps'));
  document.getElementById('goTemplates').addEventListener('click', () => switchTab('templates'));
  document.getElementById('goAudit').addEventListener('click', () => switchTab('audit'));

  /* -------- Home -------- */
  function renderHome() {
    const s = state;
    const apps = allApps();
    const tpls = allTpls();
    const disc = s.discovered || { total: 0, x64: 0, x86: 0, items: [], warnings: [] };
    const ifeo = s.ifeo || { to_add: [], to_remove: [], unchanged: [], conflicts: [] };
    const stats = s.stats || [];
    const totalBlocked = stats.reduce((a, b) => a + (b.total_blocked || 0), 0);
    const pendingCnt = ifeo.to_add.length + ifeo.to_remove.length;

    const badge = document.getElementById('navDiffBadge');
    badge.style.display = pendingCnt > 0 ? 'inline-block' : 'none';
    badge.textContent = String(pendingCnt);

    const hero = document.getElementById('heroCard');
    const hTitle = document.getElementById('heroTitle');
    const hSub = document.getElementById('heroSub');
    hero.className = 'card hero';
    if (s.errors && s.errors.length > 0) {
      hero.classList.add('err');
      hTitle.textContent = '规则校验异常（' + s.errors.length + ' 项）';
      hSub.textContent = s.errors[0];
    } else if (pendingCnt > 0) {
      hero.classList.add('warn');
      hTitle.textContent = '有 ' + pendingCnt + ' 项规则变更尚未同步';
      hSub.textContent = '待新增 ' + ifeo.to_add.length + ' 个、待移除 ' + ifeo.to_remove.length + ' 个 IFEO 触发器，点击右侧「同步生效」。';
    } else if (ifeo.unchanged.length > 0) {
      hTitle.textContent = '防护已同步 · 覆盖 ' + ifeo.unchanged.length + ' 个程序入口';
      hSub.textContent = '正常双击受控软件即可自动生效，无需打开本窗口。';
    } else {
      hero.classList.add('idle');
      hTitle.textContent = '准备就绪，尚未添加受控软件';
      hSub.textContent = '进入「受控软件」添加一个软件目录，或直接把文件夹拖进本窗口。';
    }

    const enabledApps = apps.filter(a => a.enabled).length;
    document.getElementById('valApps').textContent = String(enabledApps);
    document.getElementById('subApps').textContent = '共 ' + apps.length + ' 项 · 扫描到 ' + disc.x64 + ' 个64位 / ' + disc.x86 + ' 个32位';
    document.getElementById('valTemplates').textContent = String(tpls.length);
    document.getElementById('valBlocked').textContent = String(totalBlocked);

    document.getElementById('homeRulesDir').textContent = s.rules_dir || '';
    const pills = document.getElementById('runtimePills');
    clearEl(pills);
    pills.appendChild(mk('span', 'pill ' + (s.hook64_present ? 'pill-ok' : 'pill-err'), s.hook64_present ? '64位核心就绪' : '缺少 bridle_hook64.dll'));
    pills.appendChild(mk('span', 'pill ' + (s.hook32_present ? 'pill-ok' : 'pill-err'), s.hook32_present ? '32位核心就绪' : '缺少 bridle_hook32.dll'));

    const diffBox = document.getElementById('homeDiffBox');
    clearEl(diffBox);
    if (pendingCnt === 0 && ifeo.conflicts.length === 0) {
      diffBox.appendChild(mk('div', 'hint', '当前系统 IFEO 与规则目录完全一致。'));
    } else {
      const showDiff = (lbl, cls, arr) => {
        if (!arr || !arr.length) return;
        const d = mk('div');
        d.style.marginBottom = '6px';
        d.appendChild(mk('span', 'pill ' + cls, lbl + ' (' + arr.length + ')'));
        d.appendChild(mk('span', 'mono', '  ' + arr.join(', ')));
        diffBox.appendChild(d);
      };
      showDiff('待新增', 'pill-accent', ifeo.to_add);
      showDiff('待移除', 'pill-warn', ifeo.to_remove);
      showDiff('冲突跳过', 'pill-err', ifeo.conflicts);
    }

    const tBox = document.getElementById('homeTargetsBox');
    clearEl(tBox);
    if (disc.items && disc.items.length > 0) {
      const tbl = mk('table', 'tbl');
      const th = mk('thead');
      const hr = mk('tr');
      ['架构', '规则', '可执行文件路径'].forEach(t => hr.appendChild(mk('th', '', t)));
      th.appendChild(hr); tbl.appendChild(th);
      const tb = mk('tbody');
      disc.items.forEach(it => {
        const tr = mk('tr');
        const td = mk('td');
        td.appendChild(mk('span', 'pill ' + (it.arch === 'x64' ? 'pill-accent' : 'pill-warn'), it.arch));
        tr.appendChild(td);
        tr.appendChild(mk('td', '', it.rule_id));
        tr.appendChild(mk('td', 'mono', it.path));
        tb.appendChild(tr);
      });
      tbl.appendChild(tb);
      tBox.appendChild(tbl);
    }
  }
)BRIDLE_HTML";

    static constexpr const char* kJs2 = R"BRIDLE_HTML(
  /* -------- Apps (HMA-OSS style) -------- */
  function renderAppsList() {
    const list = document.getElementById('appsList');
    clearEl(list);
    const apps = allApps();
    if (apps.length === 0) {
      list.appendChild(mk('div', 'empty', '暂无受控软件'));
      return;
    }
    apps.forEach(a => {
      const card = mk('div', 'list-card' + (curApp && curApp.id === a.id ? ' selected' : ''));
      const top = mk('div', 'between');
      top.appendChild(mk('div', 'list-card-name', a.name || a.id));
      const sw = mk('label', 'switch');
      const cb = mk('input');
      cb.type = 'checkbox';
      cb.checked = !!a.enabled;
      cb.addEventListener('click', (e) => e.stopPropagation());
      cb.addEventListener('change', async () => {
        try {
          const copy = Object.assign({}, a, { old_id: a.id, enabled: cb.checked });
          await rpc('saveRule', copy);
          toast((cb.checked ? '已启用 ' : '已停用 ') + (a.name || a.id) + '（记得点击「同步生效」）', 'ok');
          await refreshAll(a.id);
        } catch (err) {
          cb.checked = !cb.checked;
          toast(err.message, 'err');
        }
      });
      sw.appendChild(cb);
      sw.appendChild(mk('span', 'slider'));
      top.appendChild(sw);
      card.appendChild(top);

      const subText = (a.extends && a.extends.length)
        ? ('模板: ' + a.extends.join(', '))
        : ((a.target_include && a.target_include[0]) || a.id);
      card.appendChild(mk('div', 'list-card-sub', subText));
      card.addEventListener('click', () => selectApp(a));
      list.appendChild(card);
    });
  }

  function renderAppTargets() {
    const box = document.getElementById('appTargetsList');
    clearEl(box);
    const list = curApp ? (curApp.target_include || []) : [];
    if (list.length === 0) {
      box.appendChild(mk('div', 'hint', '请点击上方「+ 目录」或「+ 程序」添加目标。'));
      return;
    }
    list.forEach((p, idx) => {
      const row = mk('div', 'item-row');
      const left = mk('div', 'row');
      left.style.flex = '1';
      if (/^re:/i.test(p)) left.appendChild(mk('span', 'pill pill-warn', '正则'));
      else if (/\.(exe|com|scr)$/i.test(p)) left.appendChild(mk('span', 'pill pill-muted', '程序'));
      else left.appendChild(mk('span', 'pill pill-accent', '整目录'));
      left.appendChild(mk('span', 'mono', p));
      row.appendChild(left);
      const del = mk('button', 'icon-del', '×');
      del.addEventListener('click', () => {
        curApp.target_include.splice(idx, 1);
        renderAppTargets();
      });
      row.appendChild(del);
      box.appendChild(row);
    });
  }

  function renderAppAllowList() {
    const box = document.getElementById('appAllowList');
    clearEl(box);
    const list = curApp ? (curApp.fs_allow || []) : [];
    if (list.length === 0) {
      box.appendChild(mk('div', 'hint', '暂无白名单例外'));
      return;
    }
    list.forEach((p, idx) => {
      const row = mk('div', 'item-row');
      row.appendChild(mk('span', 'mono', p));
      const del = mk('button', 'icon-del', '×');
      del.addEventListener('click', () => {
        curApp.fs_allow.splice(idx, 1);
        renderAppAllowList();
      });
      row.appendChild(del);
      box.appendChild(row);
    });
  }

  function renderAppTemplates() {
    const box = document.getElementById('appTemplatesBox');
    clearEl(box);
    const tpls = allTpls();
    if (tpls.length === 0) {
      box.appendChild(mk('div', 'hint', '暂无隐私模板，可前往「隐私模板」新建。'));
      return;
    }
    const sel = new Set((curApp && curApp.extends) || []);
    tpls.forEach(t => {
      const on = sel.has(t.id);
      const isWL = t.fs_mode === 'whitelist' || t.proc_mode === 'whitelist' || t.reg_mode === 'whitelist';
      const row = mk('div', 'setting-row' + (on ? ' checked' : ''));
      const info = mk('div');
      const titleRow = mk('div', 'row');
      titleRow.appendChild(mk('span', '', t.name || t.id));
      titleRow.appendChild(mk('span', 'pill ' + (isWL ? 'pill-warn' : 'pill-ok'), isWL ? '白名单' : '黑名单'));
      info.appendChild(titleRow);
      const sum = isWL
        ? ('仅放行：文件 ' + (t.fs_allow || []).length + ' · 进程 ' + (t.proc_allow || []).length + ' · 注册表 ' + (t.reg_allow || []).length)
        : ('隐藏：文件 ' + (t.fs_hide || []).length + ' · 进程 ' + (t.proc_hide || []).length + ' · 注册表 ' + (t.reg_hide || []).length);
      info.appendChild(mk('div', 'hint', sum));
      row.appendChild(info);

      const cb = mk('input');
      cb.type = 'checkbox';
      cb.checked = on;
      cb.style.width = '16px'; cb.style.height = '16px';
      row.appendChild(cb);

      const toggle = () => {
        if (!curApp) return;
        const set = new Set(curApp.extends || []);
        if (set.has(t.id)) set.delete(t.id);
        else set.add(t.id);
        curApp.extends = Array.from(set);
        renderAppTemplates();
      };
      row.addEventListener('click', toggle);
      cb.addEventListener('click', (e) => { e.stopPropagation(); toggle(); });
      box.appendChild(row);
    });
  }

  function genRandomMac() {
    const b = new Uint8Array(6);
    crypto.getRandomValues(b);
    b[0] = (b[0] & 0xFE) | 0x02; // locally administered unicast MAC
    return Array.from(b, x => x.toString(16).padStart(2, '0').toUpperCase()).join(':');
  }
  function genRandomGuid() {
    const b = new Uint8Array(16);
    crypto.getRandomValues(b);
    b[6] = (b[6] & 0x0F) | 0x40;
    b[8] = (b[8] & 0x3F) | 0x80;
    const h = Array.from(b, x => x.toString(16).padStart(2, '0')).join('');
    return h.slice(0,8)+'-'+h.slice(8,12)+'-'+h.slice(12,16)+'-'+h.slice(16,20)+'-'+h.slice(20);
  }
  function genRandomVolSerial() {
    const b = new Uint8Array(4);
    crypto.getRandomValues(b);
    const h = Array.from(b, x => x.toString(16).padStart(2, '0').toUpperCase()).join('');
    return h.slice(0,4) + '-' + h.slice(4,8);
  }
  function genRandomCompName() {
    const chars = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';
    const b = new Uint8Array(7);
    crypto.getRandomValues(b);
    return 'DESKTOP-' + Array.from(b, x => chars[x % chars.length]).join('');
  }
  function genRandomProdId() {
    const b = new Uint8Array(4);
    crypto.getRandomValues(b);
    const n1 = String(10000 + (b[0] * 256 + b[1]) % 89999);
    const n2 = String(100 + b[2] % 899);
    return '00330-' + n1 + '-00000-AA' + n2;
  }
  function optToTri(v) { return v === true ? 'on' : (v === false ? 'off' : 'inherit'); }
  function triToOpt(v) { return v === 'on' ? true : (v === 'off' ? false : null); }

  function selectApp(a) {
    curApp = JSON.parse(JSON.stringify(a));
    curApp.old_id = a.id;
    document.getElementById('appDetailEmpty').style.display = 'none';
    document.getElementById('appDetailBody').style.display = 'block';
    document.getElementById('appDetailBar').style.display = 'flex';
    document.getElementById('appName').value = curApp.name || curApp.id;
    document.getElementById('appEnabled').checked = !!curApp.enabled;
    document.getElementById('appExclude').value = (curApp.target_exclude || []).join('\n');
    document.getElementById('appExtraFs').value = (curApp.fs_hide || []).join('\n');
    document.getElementById('appExtraProc').value = (curApp.proc_hide || []).join('\n');
    document.getElementById('appExtraReg').value = (curApp.reg_hide || []).join('\n');
    document.getElementById('appAllowProc').value = (curApp.proc_allow || []).join('\n');
    document.getElementById('appAllowReg').value = (curApp.reg_allow || []).join('\n');
    const appMode = curApp.fs_mode || curApp.proc_mode || curApp.reg_mode || 'inherit';
    document.getElementById('appListMode').value = appMode;
    document.getElementById('appNetHideProxy').value = optToTri(curApp.net_hide_proxy);
    document.getElementById('appNetHideLan').value = optToTri(curApp.net_hide_lan);
    document.getElementById('appNetMaskMac').value = optToTri(curApp.net_mask_mac);
    document.getElementById('appNetHideArp').value = optToTri(curApp.net_hide_arp);
    document.getElementById('appFakeMac').value = curApp.net_fake_mac || '';
    document.getElementById('appFakeGuid').value = curApp.reg_fake_machine_guid || '';
    document.getElementById('appFakeVol').value = curApp.fp_volume_serial || '';
    document.getElementById('appFakeComp').value = curApp.fp_computer_name || '';
    document.getElementById('appFakeProd').value = curApp.reg_fake_product_id || '';
    document.getElementById('appFileHint').textContent = 'rules/' + curApp.id + '.json';
    document.getElementById('appAdv').open = false;
    renderAppTargets();
    renderAppAllowList();
    renderAppTemplates();
    renderAppsList();
  }

  function dirOfPath(p) {
    if (!p) return '';
    const cleaned = p.replace(/[\\/]+$/, '');
    if (/\.(exe|com|scr|bat|cmd)$/i.test(cleaned)) {
      const idx = Math.max(cleaned.lastIndexOf('\\'), cleaned.lastIndexOf('/'));
      return idx > 2 ? cleaned.slice(0, idx) : '';
    }
    return cleaned;
  }

  function createAppFromPath(path) {
    if (!path) return;
    const label = basenameOf(path);
    const id = makeUniqueId(label, 'app');
    const hasBase = allTpls().some(t => t.id === 'privacy-baseline');
    const selfDir = dirOfPath(path);
    const draft = {
      id, old_id: '', name: label, enabled: true, has_targets: true,
      extends: hasBase ? ['privacy-baseline'] : [],
      target_include: [path],
      target_exclude: ['*\\uninst*.exe'],
      fs_hide: [], fs_allow: selfDir ? [selfDir] : [], proc_hide: [], proc_allow: [], reg_hide: [], reg_allow: [],
      fs_mode: null, proc_mode: null, reg_mode: null,
      net_mask_mac: null, net_hide_arp: null, net_hide_lan: null, net_hide_proxy: null
    };
    selectApp(draft);
    toast('已创建「' + label + '」，默认套用隐私基线并放行自身目录，点「保存并同步生效」即可', 'ok');
  }

  async function saveCurrentApp(alsoApply) {
    if (!curApp) return;
    curApp.name = document.getElementById('appName').value.trim() || curApp.id;
    curApp.enabled = document.getElementById('appEnabled').checked;
    curApp.target_exclude = splitLines(document.getElementById('appExclude').value);
    curApp.fs_hide = splitLines(document.getElementById('appExtraFs').value);
    curApp.proc_hide = splitLines(document.getElementById('appExtraProc').value);
    curApp.reg_hide = splitLines(document.getElementById('appExtraReg').value);
    curApp.proc_allow = splitLines(document.getElementById('appAllowProc').value);
    curApp.reg_allow = splitLines(document.getElementById('appAllowReg').value);
    const lm = document.getElementById('appListMode').value;
    const lmVal = (lm === 'blacklist' || lm === 'whitelist') ? lm : null;
    curApp.fs_mode = lmVal;
    curApp.proc_mode = lmVal;
    curApp.reg_mode = lmVal;
    curApp.net_hide_proxy = triToOpt(document.getElementById('appNetHideProxy').value);
    curApp.net_hide_lan = triToOpt(document.getElementById('appNetHideLan').value);
    curApp.net_mask_mac = triToOpt(document.getElementById('appNetMaskMac').value);
    curApp.net_hide_arp = triToOpt(document.getElementById('appNetHideArp').value);
    curApp.net_fake_mac = document.getElementById('appFakeMac').value.trim();
    curApp.reg_fake_machine_guid = document.getElementById('appFakeGuid').value.trim();
    curApp.fp_volume_serial = document.getElementById('appFakeVol').value.trim();
    curApp.fp_computer_name = document.getElementById('appFakeComp').value.trim();
    curApp.reg_fake_product_id = document.getElementById('appFakeProd').value.trim();
    if (!curApp.target_include || curApp.target_include.length === 0) {
      toast('请至少保留一个目标目录或程序', 'err');
      return;
    }
    try {
      const res = await rpc('saveRule', curApp);
      if (alsoApply) {
        await rpc('applyIfeo');
        toast('已保存并同步生效：' + curApp.name, 'ok');
      } else {
        toast('已保存：rules/' + res.id + '.json', 'ok');
      }
      await refreshAll(res.id);
    } catch (e) {
      toast(e.message, 'err');
    }
  }
)BRIDLE_HTML";

    static constexpr const char* kJs3 = R"BRIDLE_HTML(
  /* -------- Templates (HMA-OSS style) -------- */
  function isTplWhitelist(t) {
    return !!t && (t.fs_mode === 'whitelist' || t.proc_mode === 'whitelist' || t.reg_mode === 'whitelist');
  }

  function tplArrayRef() {
    if (!curTpl) return [];
    const wl = isTplWhitelist(curTpl);
    if (tplSub === 'fs') return wl ? curTpl.fs_allow : curTpl.fs_hide;
    if (tplSub === 'proc') return wl ? curTpl.proc_allow : curTpl.proc_hide;
    return wl ? curTpl.reg_allow : curTpl.reg_hide;
  }

  function renderTplList() {
    const list = document.getElementById('tplList');
    clearEl(list);
    const tpls = allTpls();
    if (tpls.length === 0) {
      list.appendChild(mk('div', 'empty', '暂无模板，点击「+ 新建」'));
      return;
    }
    tpls.forEach(t => {
      const wl = isTplWhitelist(t);
      const card = mk('div', 'list-card' + (curTpl && curTpl.id === t.id ? ' selected' : ''));
      const head = mk('div', 'between');
      head.appendChild(mk('div', 'list-card-name', t.name || t.id));
      head.appendChild(mk('span', 'pill ' + (wl ? 'pill-warn' : 'pill-ok'), wl ? '白名单' : '黑名单'));
      card.appendChild(head);
      const cnt = wl
        ? ((t.fs_allow || []).length + (t.proc_allow || []).length + (t.reg_allow || []).length)
        : ((t.fs_hide || []).length + (t.proc_hide || []).length + (t.reg_hide || []).length);
      const desc = wl
        ? (cnt === 0 ? '白名单留空（什么都不给）' : ('仅放行 ' + cnt + ' 项'))
        : ('共 ' + cnt + ' 条隐藏项');
      card.appendChild(mk('div', 'list-card-sub', desc + ' · ' + t.id + '.json'));
      card.addEventListener('click', () => selectTpl(t));
      list.appendChild(card);
    });
  }

  function renderTplNetPane() {
    if (!curTpl) return;
    document.getElementById('tplMaskMac').checked = !!curTpl.net_mask_mac;
    document.getElementById('tplFakeMac').value = curTpl.net_fake_mac || '';
    document.getElementById('tplFakeGuid').value = curTpl.reg_fake_machine_guid || '';
    document.getElementById('tplFakeVol').value = curTpl.fp_volume_serial || '';
    document.getElementById('tplFakeComp').value = curTpl.fp_computer_name || '';
    document.getElementById('tplFakeProd').value = curTpl.reg_fake_product_id || '';
    const activeFps = [];
    if (curTpl.net_mask_mac) activeFps.push('MAC');
    if (curTpl.reg_fake_machine_guid) activeFps.push('MachineGuid');
    if (curTpl.fp_volume_serial) activeFps.push('卷序列号');
    if (curTpl.fp_computer_name) activeFps.push('计算机名');
    if (curTpl.reg_fake_product_id) activeFps.push('ProductId');
    document.getElementById('tplFpSummary').textContent = activeFps.length
      ? ('已启用 ' + activeFps.length + '/5 项伪装：' + activeFps.join(' · '))
      : '尚未启用假指纹（点击右侧「一键随机指纹」即可自动生成全套假指纹）';
    document.getElementById('tplHideArp').checked = !!curTpl.net_hide_arp;
    document.getElementById('tplHideLan').checked = !!curTpl.net_hide_lan;
    document.getElementById('tplHideProxy').checked = !!curTpl.net_hide_proxy;

    const aBox = document.getElementById('tplAdaptersList');
    clearEl(aBox);
    const adpts = curTpl.net_hide_adapters || [];
    if (!adpts.length) {
      aBox.appendChild(mk('div', 'hint', '暂未配置隐藏网卡'));
    } else {
      adpts.forEach((v, idx) => {
        const row = mk('div', 'item-row');
        const left = mk('div', 'row');
        left.style.flex = '1';
        if (/^re:/i.test(v)) left.appendChild(mk('span', 'pill pill-warn', '正则'));
        left.appendChild(mk('span', 'mono', v));
        row.appendChild(left);
        const del = mk('button', 'icon-del', '×');
        del.addEventListener('click', () => { adpts.splice(idx, 1); renderTplNetPane(); });
        row.appendChild(del);
        aBox.appendChild(row);
      });
    }

    const pBox = document.getElementById('tplPortChips');
    clearEl(pBox);
    const ports = curTpl.net_hide_ports || [];
    const presets = [7890, 7891, 10808, 10809, 22, 3306];
    const allPorts = Array.from(new Set([...presets, ...ports])).sort((a, b) => a - b);
    allPorts.forEach(p => {
      const on = ports.includes(p);
      const ch = mk('span', 'chip' + (on ? ' on' : ''), ':' + p);
      ch.addEventListener('click', () => {
        const i = ports.indexOf(p);
        if (i >= 0) ports.splice(i, 1);
        else ports.push(p);
        curTpl.net_hide_ports = ports;
        renderTplNetPane();
      });
      pBox.appendChild(ch);
    });
  }

  function renderTplItems() {
    if (!curTpl) return;
    const wl = isTplWhitelist(curTpl);
    document.getElementById('tplMode').value = wl ? 'whitelist' : 'blacklist';
    document.getElementById('tplModeHint').textContent = wl
      ? '默认全部不可见，仅放行下方清单（留空即彻底什么都不给）'
      : '默认全部可见，仅隐藏下方清单中的敏感项';
    document.getElementById('tabTplFs').textContent = wl ? '允许文件 / 目录' : '隐藏文件 / 目录';
    document.getElementById('tabTplProc').textContent = wl ? '允许进程' : '隐藏进程';
    document.getElementById('tabTplReg').textContent = wl ? '允许注册表' : '隐藏注册表';

    const isNet = tplSub === 'net';
    document.getElementById('tplStdPane').style.display = isNet ? 'none' : 'block';
    document.getElementById('tplNetPane').style.display = isNet ? 'block' : 'none';
    if (isNet) { renderTplNetPane(); return; }

    const qBar = document.getElementById('tplQuickBar');
    const qTitle = document.getElementById('tplQuickTitle');
    const pickBtn = document.getElementById('btnTplPickDir');
    const inp = document.getElementById('tplAddInput');
    const quickList = wl
      ? (tplSub === 'fs' ? QUICK_WL_FS : (tplSub === 'reg' ? QUICK_WL_REG : []))
      : (tplSub === 'fs' ? QUICK_FS : []);
    qBar.style.display = quickList.length ? 'block' : 'none';
    qTitle.textContent = wl ? '可选运行底座快捷放行（不选即什么都不给）：' : '常用隐私项一键勾选：';
    pickBtn.style.display = tplSub === 'fs' ? 'inline-block' : 'none';
    inp.placeholder = tplSub === 'fs' ? (wl ? '输入允许访问的目录/文件或 re:正则...' : '输入隐藏文件夹/文件路径或 re:正则...')
                    : (tplSub === 'proc' ? (wl ? '输入允许看见的进程名（如 explorer.exe）...' : '输入隐藏进程名（如 KeePass*.exe）...')
                                         : (wl ? '输入允许访问的注册表键（如 HKCU\\Software\\MyApp）...' : '输入隐藏注册表键（如 HKCU\\Software\\...）...'));

    const arr = tplArrayRef();
    if (quickList.length) {
      const chips = document.getElementById('tplQuickChips');
      clearEl(chips);
      quickList.forEach(q => {
        const on = arr.includes(q.val);
        const ch = mk('span', 'chip' + (on ? ' on' : ''), q.label);
        ch.addEventListener('click', () => {
          const i = arr.indexOf(q.val);
          if (i >= 0) arr.splice(i, 1);
          else arr.push(q.val);
          renderTplItems();
        });
        chips.appendChild(ch);
      });
    }

    const box = document.getElementById('tplItemsList');
    clearEl(box);
    if (arr.length === 0) {
      box.appendChild(mk('div', 'empty', wl
        ? '白名单为空 —— 此维度下目标程序将看不到任何条目（什么都不给）'
        : '此分类下暂无隐藏条目'));
      return;
    }
    arr.forEach((v, idx) => {
      const row = mk('div', 'item-row');
      const left = mk('div', 'row');
      left.style.flex = '1';
      if (/^re:/i.test(v)) left.appendChild(mk('span', 'pill pill-warn', '正则'));
      left.appendChild(mk('span', 'mono', v));
      row.appendChild(left);
      const del = mk('button', 'icon-del', '×');
      del.addEventListener('click', () => {
        arr.splice(idx, 1);
        renderTplItems();
      });
      row.appendChild(del);
      box.appendChild(row);
    });
  }

  function selectTpl(t) {
    curTpl = JSON.parse(JSON.stringify(t));
    curTpl.old_id = t.id;
    curTpl.fs_hide = curTpl.fs_hide || [];
    curTpl.fs_allow = curTpl.fs_allow || [];
    curTpl.proc_hide = curTpl.proc_hide || [];
    curTpl.proc_allow = curTpl.proc_allow || [];
    curTpl.reg_hide = curTpl.reg_hide || [];
    curTpl.reg_allow = curTpl.reg_allow || [];
    curTpl.net_hide_adapters = curTpl.net_hide_adapters || [];
    curTpl.net_hide_ports = curTpl.net_hide_ports || [];
    const m = isTplWhitelist(curTpl) ? 'whitelist' : 'blacklist';
    curTpl.fs_mode = m;
    curTpl.proc_mode = m;
    curTpl.reg_mode = m;
    document.getElementById('tplName').value = curTpl.name || curTpl.id;
    document.getElementById('tplFileHint').textContent = 'rules/' + curTpl.id + '.json';
    renderTplList();
    renderTplItems();
  }

  async function saveCurrentTpl(alsoApply) {
    if (!curTpl) return;
    curTpl.name = document.getElementById('tplName').value.trim() || curTpl.id;
    curTpl.enabled = true;
    curTpl.target_include = [];
    curTpl.target_exclude = [];
    const m = document.getElementById('tplMode').value === 'whitelist' ? 'whitelist' : 'blacklist';
    curTpl.fs_mode = m;
    curTpl.proc_mode = m;
    curTpl.reg_mode = m;
    curTpl.net_mask_mac = document.getElementById('tplMaskMac').checked;
    curTpl.net_fake_mac = document.getElementById('tplFakeMac').value.trim();
    curTpl.reg_fake_machine_guid = document.getElementById('tplFakeGuid').value.trim();
    curTpl.fp_volume_serial = document.getElementById('tplFakeVol').value.trim();
    curTpl.fp_computer_name = document.getElementById('tplFakeComp').value.trim();
    curTpl.reg_fake_product_id = document.getElementById('tplFakeProd').value.trim();
    curTpl.net_hide_arp = document.getElementById('tplHideArp').checked;
    curTpl.net_hide_lan = document.getElementById('tplHideLan').checked;
    curTpl.net_hide_proxy = document.getElementById('tplHideProxy').checked;
    try {
      const res = await rpc('saveRule', curTpl);
      if (alsoApply) {
        await rpc('applyIfeo');
        toast('模板已保存并同步生效', 'ok');
      } else {
        toast('模板已保存：rules/' + res.id + '.json', 'ok');
      }
      await refreshAll(null, res.id);
    } catch (e) {
      toast(e.message, 'err');
    }
  }

  /* -------- Audit & Explain -------- */
  function renderStats() {
    const box = document.getElementById('statsBox');
    clearEl(box);
    const q = document.getElementById('statsFilter').value.trim().toLowerCase();
    const all = (state && state.stats) || [];
    if (all.length === 0) {
      box.appendChild(mk('div', 'card empty', '尚未记录到拦截事件。'));
      return;
    }
    let shown = 0;
    all.forEach(rs => {
      const evs = (rs.events || []).filter(ev => !q ||
        (ev.proc || '').toLowerCase().includes(q) ||
        (ev.target || '').toLowerCase().includes(q) ||
        (rs.rule || '').toLowerCase().includes(q));
      if (!evs.length) return;
      shown++;
      const card = mk('div', 'card');
      const head = mk('div', 'between');
      head.style.marginBottom = '10px';
      head.appendChild(mk('span', 'sec-title', '规则：' + rs.rule));
      head.appendChild(mk('span', 'pill pill-err', '拦截 ' + rs.total_blocked + ' 次'));
      card.appendChild(head);

      const tbl = mk('table', 'tbl');
      const th = mk('thead');
      const hr = mk('tr');
      ['类型', '触发进程', '次数', '目标资源'].forEach(t => hr.appendChild(mk('th', '', t)));
      th.appendChild(hr); tbl.appendChild(th);
      const tb = mk('tbody');
      evs.forEach(ev => {
        const tr = mk('tr');
        const tdK = mk('td');
        const isWarn = ev.kind === 'warn';
        const kcls = isWarn ? 'pill-err' : (ev.kind === 'fs' ? 'pill-accent' : (ev.kind === 'proc' ? 'pill-warn' : 'pill-muted'));
        tdK.appendChild(mk('span', 'pill ' + kcls, isWarn ? '告警' : (ev.kind || '').toUpperCase()));
        tr.appendChild(tdK);
        tr.appendChild(mk('td', 'mono', ev.proc || '-'));
        tr.appendChild(mk('td', '', 'x' + ev.count));
        const desc = (isWarn && ev.target === 'hook_removed')
          ? ('目标进程 ' + (ev.proc || 'unknown') + ' 的 HOOK 被摘除')
          : ev.target;
        tr.appendChild(mk('td', isWarn ? '' : 'mono', desc));
        tb.appendChild(tr);
      });
      tbl.appendChild(tb);
      card.appendChild(tbl);
      box.appendChild(card);
    });
    if (shown === 0) box.appendChild(mk('div', 'card empty', '没有匹配的记录'));
  }

  function handleDroppedPath(p) {
    if (!p) return;
    const activeTab = document.querySelector('.nav-btn.active')?.dataset.tab;
    if (activeTab === 'audit') {
      document.getElementById('exExe').value = p;
      toast('已填入检测目标', 'ok');
    } else {
      switchTab('apps');
      createAppFromPath(p);
    }
  }

  async function refreshAll(selAppId, selTplId) {
    try {
      state = await rpc('getStatus');
      renderHome();
      renderStats();

      const apps = allApps();
      const targetAppId = selAppId || (curApp && curApp.id);
      const foundApp = apps.find(a => a.id === targetAppId);
      if (foundApp) selectApp(foundApp);
      else if (apps.length > 0) selectApp(apps[0]);
      else {
        curApp = null;
        document.getElementById('appDetailEmpty').style.display = 'block';
        document.getElementById('appDetailBody').style.display = 'none';
        document.getElementById('appDetailBar').style.display = 'none';
        renderAppsList();
      }

      const tpls = allTpls();
      const targetTplId = selTplId || (curTpl && curTpl.id);
      const foundTpl = tpls.find(t => t.id === targetTplId);
      if (foundTpl) selectTpl(foundTpl);
      else if (tpls.length > 0) selectTpl(tpls[0]);
      else renderTplList();
    } catch (e) {
      toast(e.message, 'err');
    }
  }

  /* -------- Event bindings -------- */
)BRIDLE_HTML";

    static constexpr const char* kJs4 = R"BRIDLE_HTML(
  document.getElementById('btnOpenRulesDir').addEventListener('click', () => rpc('openRulesDir'));
  document.getElementById('btnRefresh').addEventListener('click', () => refreshAll().then(() => toast('已刷新', 'ok')));
  document.getElementById('btnApply').addEventListener('click', async () => {
    try { await rpc('applyIfeo'); toast('同步完成，规则已生效', 'ok'); await refreshAll(); }
    catch (e) { toast(e.message, 'err'); }
  });
  document.getElementById('btnReset').addEventListener('click', async () => {
    try { await rpc('resetIfeo'); toast('已撤销全部 IFEO 触发器', 'ok'); await refreshAll(); }
    catch (e) { toast(e.message, 'err'); }
  });

  const pickNewDir = async () => createAppFromPath(await rpc('pickFolder'));
  const pickNewExe = async () => createAppFromPath(await rpc('pickExe'));
  document.getElementById('btnAddAppDir').addEventListener('click', pickNewDir);
  document.getElementById('btnAddAppExe').addEventListener('click', pickNewExe);
  document.getElementById('btnEmptyAddDir').addEventListener('click', pickNewDir);
  document.getElementById('btnEmptyAddExe').addEventListener('click', pickNewExe);

  document.getElementById('btnAppAddDir').addEventListener('click', async () => {
    const p = await rpc('pickFolder');
    if (p && curApp && !curApp.target_include.includes(p)) { curApp.target_include.push(p); renderAppTargets(); }
  });
  document.getElementById('btnAppAddExe').addEventListener('click', async () => {
    const p = await rpc('pickExe');
    if (p && curApp && !curApp.target_include.includes(p)) { curApp.target_include.push(p); renderAppTargets(); }
  });
  document.getElementById('btnAppAllowDir').addEventListener('click', async () => {
    const p = await rpc('pickFolder');
    if (p && curApp && !curApp.fs_allow.includes(p)) { curApp.fs_allow.push(p); renderAppAllowList(); }
  });
  document.getElementById('btnAppAddManual').addEventListener('click', () => {
    const inp = document.getElementById('appManualTarget');
    const v = inp.value.trim();
    if (v && curApp && !curApp.target_include.includes(v)) {
      curApp.target_include.push(v);
      inp.value = '';
      renderAppTargets();
    }
  });
  document.getElementById('btnSaveApp').addEventListener('click', () => saveCurrentApp(false));
  document.getElementById('btnSaveApplyApp').addEventListener('click', () => saveCurrentApp(true));
  document.getElementById('btnDeleteApp').addEventListener('click', async () => {
    if (!curApp || !curApp.old_id) return;
    try {
      await rpc('deleteRule', { id: curApp.old_id });
      toast('已删除配置，请点击「同步生效」清理 IFEO', 'ok');
      curApp = null;
      await refreshAll();
    } catch (e) { toast(e.message, 'err'); }
  });

  document.querySelectorAll('#tplSubtabs .subtab').forEach(b => b.addEventListener('click', () => {
    document.querySelectorAll('#tplSubtabs .subtab').forEach(x => x.classList.toggle('active', x === b));
    tplSub = b.dataset.sub;
    renderTplItems();
  }));
  document.getElementById('tplMode').addEventListener('change', (e) => {
    if (!curTpl) return;
    const m = e.target.value === 'whitelist' ? 'whitelist' : 'blacklist';
    curTpl.fs_mode = m;
    curTpl.proc_mode = m;
    curTpl.reg_mode = m;
    renderTplList();
    renderTplItems();
  });
  document.getElementById('btnNewTpl').addEventListener('click', () => {
    const id = makeUniqueId('custom-template', 'tpl');
    selectTpl({ id, old_id: '', name: '自定义模板', enabled: true, has_targets: false, fs_mode: 'blacklist', proc_mode: 'blacklist', reg_mode: 'blacklist', fs_hide: [], fs_allow: [], proc_hide: [], proc_allow: [], reg_hide: [], reg_allow: [] });
    document.getElementById('tplName').focus();
  });
  document.getElementById('btnTplPickDir').addEventListener('click', async () => {
    const p = await rpc('pickFolder');
    if (p && curTpl) {
      const arr = tplArrayRef();
      if (!arr.includes(p)) arr.push(p);
      renderTplItems();
    }
  });
  document.getElementById('btnTplAddItem').addEventListener('click', () => {
    const inp = document.getElementById('tplAddInput');
    const v = inp.value.trim();
    if (v && curTpl) {
      const arr = tplArrayRef();
      if (!arr.includes(v)) arr.push(v);
      inp.value = '';
      renderTplItems();
    }
  });
  document.getElementById('tplMaskMac').addEventListener('change', (e) => { if (curTpl) curTpl.net_mask_mac = e.target.checked; });
  document.getElementById('tplHideArp').addEventListener('change', (e) => { if (curTpl) curTpl.net_hide_arp = e.target.checked; });
  document.getElementById('tplHideLan').addEventListener('change', (e) => { if (curTpl) curTpl.net_hide_lan = e.target.checked; });
  document.getElementById('tplHideProxy').addEventListener('change', (e) => { if (curTpl) curTpl.net_hide_proxy = e.target.checked; });
  document.getElementById('btnQuickVirtNic').addEventListener('click', () => {
    if (!curTpl) return;
    const pat = 're:(wintun|wireguard|tailscale|clash|mihomo|vmware|vbox|tap-windows|hyper-v)';
    if (!curTpl.net_hide_adapters.includes(pat)) curTpl.net_hide_adapters.push(pat);
    renderTplNetPane();
  });
  document.getElementById('btnTplAddAdapter').addEventListener('click', () => {
    const inp = document.getElementById('tplAddAdapterInput');
    const v = inp.value.trim();
    if (v && curTpl && !curTpl.net_hide_adapters.includes(v)) {
      curTpl.net_hide_adapters.push(v);
      inp.value = '';
      renderTplNetPane();
    }
  });
  document.getElementById('btnTplAddPort').addEventListener('click', () => {
    const inp = document.getElementById('tplAddPortInput');
    const p = parseInt(inp.value.trim(), 10);
    if (p >= 1 && p <= 65535 && curTpl) {
      if (!curTpl.net_hide_ports.includes(p)) curTpl.net_hide_ports.push(p);
      inp.value = '';
      renderTplNetPane();
    } else {
      toast('请输入 1~65535 的有效端口号', 'err');
    }
  });
  document.getElementById('btnSaveTpl').addEventListener('click', () => saveCurrentTpl(false));
  document.getElementById('btnSaveApplyTpl').addEventListener('click', () => saveCurrentTpl(true));
  document.getElementById('btnDeleteTpl').addEventListener('click', async () => {
    if (!curTpl || !curTpl.old_id) return;
    try {
      await rpc('deleteRule', { id: curTpl.old_id });
      toast('已删除模板', 'ok');
      curTpl = null;
      await refreshAll();
    } catch (e) { toast(e.message, 'err'); }
  });

  document.querySelectorAll('#auditSubtabs .subtab').forEach(b => b.addEventListener('click', () => {
    document.querySelectorAll('#auditSubtabs .subtab').forEach(x => x.classList.toggle('active', x === b));
    document.getElementById('audit-logs').style.display = b.dataset.sub === 'logs' ? 'block' : 'none';
    document.getElementById('audit-check').style.display = b.dataset.sub === 'check' ? 'block' : 'none';
  }));
  document.getElementById('btnRandAppAllFp').addEventListener('click', () => {
    document.getElementById('appFakeMac').value = genRandomMac();
    document.getElementById('appFakeGuid').value = genRandomGuid();
    document.getElementById('appFakeVol').value = genRandomVolSerial();
    document.getElementById('appFakeComp').value = genRandomCompName();
    document.getElementById('appFakeProd').value = genRandomProdId();
    document.getElementById('appNetMaskMac').value = 'on';
    toast('已为本软件生成一套独立随机指纹（保存并同步后生效）', 'ok');
  });
  document.getElementById('btnClearAppAllFp').addEventListener('click', () => {
    ['appFakeMac','appFakeGuid','appFakeVol','appFakeComp','appFakeProd'].forEach(id => { document.getElementById(id).value = ''; });
    document.getElementById('appNetMaskMac').value = 'inherit';
  });
  document.getElementById('btnRandTplAllFp').addEventListener('click', () => {
    if (!curTpl) return;
    curTpl.net_mask_mac = true;
    curTpl.net_fake_mac = genRandomMac();
    curTpl.reg_fake_machine_guid = genRandomGuid();
    curTpl.fp_volume_serial = genRandomVolSerial();
    curTpl.fp_computer_name = genRandomCompName();
    curTpl.reg_fake_product_id = genRandomProdId();
    renderTplNetPane();
    toast('已生成全套 5 项随机设备指纹（记得点「保存并同步」）', 'ok');
  });
  document.getElementById('btnClearTplAllFp').addEventListener('click', () => {
    if (!curTpl) return;
    curTpl.net_mask_mac = false;
    curTpl.net_fake_mac = '';
    curTpl.reg_fake_machine_guid = '';
    curTpl.fp_volume_serial = '';
    curTpl.fp_computer_name = '';
    curTpl.reg_fake_product_id = '';
    renderTplNetPane();
    toast('已恢复全部真实指纹', 'ok');
  });
  document.getElementById('btnRandTplMac').addEventListener('click', () => {
    if (!curTpl) return;
    curTpl.net_fake_mac = genRandomMac();
    curTpl.net_mask_mac = true;
    renderTplNetPane();
  });
  document.getElementById('btnRandTplGuid').addEventListener('click', () => { if (curTpl) { curTpl.reg_fake_machine_guid = genRandomGuid(); renderTplNetPane(); } });
  document.getElementById('btnRandTplVol').addEventListener('click', () => { if (curTpl) { curTpl.fp_volume_serial = genRandomVolSerial(); renderTplNetPane(); } });
  document.getElementById('btnRandTplComp').addEventListener('click', () => { if (curTpl) { curTpl.fp_computer_name = genRandomCompName(); renderTplNetPane(); } });
  document.getElementById('btnRandTplProd').addEventListener('click', () => { if (curTpl) { curTpl.reg_fake_product_id = genRandomProdId(); renderTplNetPane(); } });
  document.getElementById('tplFakeMac').addEventListener('input', (e) => { if (curTpl) curTpl.net_fake_mac = e.target.value.trim(); });
  document.getElementById('tplFakeGuid').addEventListener('input', (e) => { if (curTpl) curTpl.reg_fake_machine_guid = e.target.value.trim(); });
  document.getElementById('tplFakeVol').addEventListener('input', (e) => { if (curTpl) curTpl.fp_volume_serial = e.target.value.trim(); });
  document.getElementById('tplFakeComp').addEventListener('input', (e) => { if (curTpl) curTpl.fp_computer_name = e.target.value.trim(); });
  document.getElementById('tplFakeProd').addEventListener('input', (e) => { if (curTpl) curTpl.reg_fake_product_id = e.target.value.trim(); });
  document.getElementById('statsFilter').addEventListener('input', renderStats);
  document.getElementById('btnRefreshStats').addEventListener('click', async () => {
    const btn = document.getElementById('btnRefreshStats');
    btn.disabled = true;
    btn.textContent = '刷新中...';
    try {
      const r = await rpc('getStats');
      if (state) state.stats = r.stats || [];
      renderStats();
      toast('已刷新拦截记录', 'ok');
    } catch (e) { toast(e.message, 'err'); }
    finally { btn.disabled = false; btn.textContent = '刷新记录'; }
  });
  document.getElementById('btnClearStats').addEventListener('click', async () => {
    try { await rpc('clearStats'); toast('已清空拦截记录', 'ok'); await refreshAll(); }
    catch (e) { toast(e.message, 'err'); }
  });
  document.getElementById('btnPickTestExe').addEventListener('click', async () => {
    const p = await rpc('pickExe');
    if (p) document.getElementById('exExe').value = p;
  });
  document.getElementById('btnRunExplain').addEventListener('click', async () => {
    try {
      const r = await rpc('explain', {
        exe: document.getElementById('exExe').value.trim(),
        fs: document.getElementById('exFs').value.trim(),
        proc: document.getElementById('exProc').value.trim(),
        reg: document.getElementById('exReg').value.trim()
      });
      const card = document.getElementById('exResultCard');
      const body = document.getElementById('exResultBody');
      card.style.display = 'block';
      clearEl(body);
      const rowM = mk('div', 'row');
      rowM.style.marginBottom = '10px';
      rowM.appendChild(mk('span', '', '命中规则：'));
      if (!r.matched_rules || !r.matched_rules.length) {
        rowM.appendChild(mk('span', 'pill pill-muted', '未命中（原样启动）'));
      } else {
        r.matched_rules.forEach(id => rowM.appendChild(mk('span', 'pill pill-ok', id)));
      }
      body.appendChild(rowM);
      const addCheck = (lbl, norm, hidden) => {
        if (norm === undefined) return;
        const row = mk('div', 'item-row');
        row.appendChild(mk('span', 'mono', '[' + lbl + '] ' + norm));
        row.appendChild(mk('span', 'pill ' + (hidden ? 'pill-err' : 'pill-ok'), hidden ? '已拦截隐藏' : '允许可见'));
        body.appendChild(row);
      };
      addCheck('FS', r.fs_norm, r.fs_hidden);
      addCheck('PROC', r.proc_norm, r.proc_hidden);
      addCheck('REG', r.reg_norm, r.reg_hidden);
    } catch (e) { toast(e.message, 'err'); }
  });

  refreshAll();
})();
</script>
</body>
</html>
)BRIDLE_HTML";

    std::string s;
    s.reserve(40960);
    s += kCss;
    s += kHtml;
    s += kHtml2;
    s += kJs1;
    s += kJs2;
    s += kJs3;
    s += kJs4;
    return s;
}

} // namespace bridle::ui
