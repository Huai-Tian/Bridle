#pragma once

#include <string>

namespace bridle::ui {

inline std::string get_ui_html() {
    static constexpr const char* kPart1 = R"BRIDLE_HTML(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Bridle</title>
<style>
:root {
  --bg: #f3f3f3;
  --surface: #ffffff;
  --surface-2: #fafafa;
  --sidebar: #eceef2;
  --border: #e1e3e8;
  --border-strong: #cdd1da;
  --text: #1b1c1f;
  --text-muted: #5e6470;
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
    --surface-2: #252525;
    --sidebar: #1c1c1c;
    --border: #383838;
    --border-strong: #4a4a4a;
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
  width: 212px; flex-shrink: 0;
  background: var(--sidebar); border-right: 1px solid var(--border);
  display: flex; flex-direction: column; padding: 14px 10px;
}
.brand { padding: 4px 10px 16px; }
.brand-title { font-size: 17px; font-weight: 700; letter-spacing: 0.2px; }
.brand-sub { font-size: 11.5px; color: var(--text-muted); margin-top: 2px; }
.nav { display: flex; flex-direction: column; gap: 3px; flex: 1; }
.nav-btn {
  display: flex; align-items: center; gap: 10px;
  padding: 9px 12px; border: none; border-radius: 6px;
  background: transparent; color: var(--text); cursor: pointer;
  font: inherit; font-weight: 500; text-align: left; position: relative;
  transition: background 0.12s;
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
  padding: 10px 8px 2px; border-top: 1px solid var(--border);
  display: flex; flex-direction: column; gap: 6px;
}
.foot-meta { font-size: 11.5px; color: var(--text-muted); padding: 0 4px; }

/* Main content */
.main { flex: 1; display: flex; flex-direction: column; min-width: 0; }
.page { display: none; flex: 1; overflow-y: auto; padding: 22px 26px; }
.page.active { display: block; }
.page-rules.active { display: flex; flex-direction: column; padding: 0; overflow: hidden; }
.page-head { display: flex; align-items: center; justify-content: space-between; margin-bottom: 16px; gap: 12px; }
.page-title { font-size: 20px; font-weight: 600; margin: 0; }
.page-desc { font-size: 12.5px; color: var(--text-muted); margin: 2px 0 0; }

/* Cards & controls */
.card {
  background: var(--surface); border: 1px solid var(--border);
  border-radius: var(--radius); padding: 16px 18px; margin-bottom: 14px;
}
.banner { display: flex; align-items: center; justify-content: space-between; gap: 16px; border-left: 4px solid var(--ok); }
.banner.warn { border-left-color: var(--warn); }
.banner.err { border-left-color: var(--err); }
.banner-title { font-size: 15px; font-weight: 600; }
.banner-sub { font-size: 12.5px; color: var(--text-muted); margin-top: 3px; }
.btn-row { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; }

button.btn {
  padding: 6px 13px; border-radius: 6px; border: 1px solid var(--border-strong);
  background: var(--surface); color: var(--text); font: inherit; font-size: 13px;
  font-weight: 500; cursor: pointer; transition: background 0.12s, border-color 0.12s;
}
button.btn:hover { background: rgba(128,128,128,0.1); }
button.btn:disabled { opacity: 0.5; cursor: not-allowed; }
button.btn-primary { background: var(--accent); color: #fff; border-color: var(--accent); }
button.btn-primary:hover { background: var(--accent-hover); border-color: var(--accent-hover); }
@media (prefers-color-scheme: dark) {
  button.btn-primary { color: #111; }
}
button.btn-danger { color: var(--err); border-color: var(--err); }
button.btn-danger:hover { background: var(--err-soft); }
button.btn-sm { padding: 4px 9px; font-size: 12px; }

.grid-4 { display: grid; grid-template-columns: repeat(4, 1fr); gap: 12px; margin-bottom: 14px; }
.kpi { background: var(--surface); border: 1px solid var(--border); border-radius: var(--radius); padding: 14px 16px; }
.kpi-label { font-size: 12px; color: var(--text-muted); }
.kpi-val { font-size: 24px; font-weight: 700; margin-top: 4px; }
.kpi-sub { font-size: 11.5px; color: var(--text-muted); margin-top: 2px; }

.pill {
  display: inline-block; padding: 2px 8px; border-radius: 10px;
  font-size: 11.5px; font-weight: 600;
}
.pill-ok { background: var(--ok-soft); color: var(--ok); }
.pill-warn { background: var(--warn-soft); color: var(--warn); }
.pill-err { background: var(--err-soft); color: var(--err); }
.pill-accent { background: var(--accent-soft); color: var(--accent); }
.pill-muted { background: rgba(128,128,128,0.14); color: var(--text-muted); }

.mono { font-family: var(--mono); font-size: 12px; user-select: text; word-break: break-all; }

/* Rules split pane */
.rules-split { display: flex; flex: 1; min-height: 0; }
.rules-list-pane {
  width: 270px; flex-shrink: 0; border-right: 1px solid var(--border);
  background: var(--surface-2); display: flex; flex-direction: column;
}
.rules-list-head {
  padding: 12px 14px; border-bottom: 1px solid var(--border);
  display: flex; align-items: center; justify-content: space-between;
}
.rules-list-body { flex: 1; overflow-y: auto; padding: 8px; display: flex; flex-direction: column; gap: 4px; }
.rule-item {
  padding: 10px 12px; border-radius: 6px; border: 1px solid transparent;
  cursor: pointer; background: transparent; transition: background 0.1s;
}
.rule-item:hover { background: rgba(128,128,128,0.08); }
.rule-item.selected { background: var(--surface); border-color: var(--border-strong); }
.rule-item-top { display: flex; align-items: center; justify-content: space-between; gap: 6px; }
.rule-item-name { font-weight: 600; font-size: 13px; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.rule-item-id { font-family: var(--mono); font-size: 11px; color: var(--text-muted); margin-top: 2px; }

.rules-editor-pane { flex: 1; display: flex; flex-direction: column; min-width: 0; }
.editor-scroll { flex: 1; overflow-y: auto; padding: 18px 22px; }
.editor-bar {
  padding: 12px 22px; border-top: 1px solid var(--border); background: var(--surface);
  display: flex; align-items: center; justify-content: space-between; gap: 10px;
}

.form-row { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-bottom: 12px; }
.field { margin-bottom: 14px; }
.field-head { display: flex; align-items: center; justify-content: space-between; margin-bottom: 5px; gap: 8px; }
label.lbl { font-size: 12.5px; font-weight: 600; color: var(--text); }
.hint { font-size: 11.5px; color: var(--text-muted); }
input[type="text"], textarea, select {
  width: 100%; padding: 7px 10px; border-radius: 6px;
  border: 1px solid var(--border-strong); background: var(--surface-2); color: var(--text);
  font-family: var(--sans); font-size: 13px; outline: none; user-select: text;
}
textarea { font-family: var(--mono); font-size: 12px; min-height: 76px; resize: vertical; line-height: 1.5; }
input[type="text"]:focus, textarea:focus { border-color: var(--accent); }

.chips { display: flex; flex-wrap: wrap; gap: 6px; }
.chip {
  padding: 4px 10px; border-radius: 14px; font-size: 12px; cursor: pointer;
  border: 1px solid var(--border-strong); background: var(--surface-2); color: var(--text-muted);
}
.chip.on { background: var(--accent-soft); border-color: var(--accent); color: var(--accent); font-weight: 600; }

/* Toggle switch */
.switch { position: relative; display: inline-block; width: 34px; height: 18px; flex-shrink: 0; }
.switch input { opacity: 0; width: 0; height: 0; }
.slider {
  position: absolute; inset: 0; background: var(--border-strong); border-radius: 18px;
  cursor: pointer; transition: 0.15s;
}
.slider::before {
  content: ""; position: absolute; width: 12px; height: 12px; left: 3px; top: 3px;
  background: #fff; border-radius: 50%; transition: 0.15s;
}
.switch input:checked + .slider { background: var(--accent); }
.switch input:checked + .slider::before { transform: translateX(16px); }

/* Table */
.tbl { width: 100%; border-collapse: collapse; font-size: 12.5px; }
.tbl th, .tbl td { text-align: left; padding: 8px 10px; border-bottom: 1px solid var(--border); }
.tbl th { font-size: 11.5px; color: var(--text-muted); font-weight: 600; }
.empty { text-align: center; padding: 36px 16px; color: var(--text-muted); }

/* Toast */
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
    static constexpr const char* kPart1b = R"BRIDLE_HTML(
<body>
<div class="app">
  <aside class="sidebar">
    <div class="brand">
      <div class="brand-title">Bridle</div>
      <div class="brand-sub">用户态隐私边界配置器</div>
    </div>
    <nav class="nav">
      <button class="nav-btn active" data-tab="overview">概览 <span class="nav-badge" id="navDiffBadge" style="display:none">0</span></button>
      <button class="nav-btn" data-tab="rules">规则管理</button>
      <button class="nav-btn" data-tab="explain">模拟检测</button>
      <button class="nav-btn" data-tab="stats">拦截记录</button>
    </nav>
    <div class="sidebar-foot">
      <button class="btn btn-sm" id="btnOpenRulesDir">打开规则目录</button>
      <button class="btn btn-sm" id="btnRefreshAll">刷新状态</button>
      <div class="foot-meta" id="footVer">v0.2.0 · x64 + x86</div>
    </div>
  </aside>

  <main class="main">
    <!-- Page 1: Overview -->
    <section class="page active" id="page-overview">
      <div class="page-head">
        <div>
          <h1 class="page-title">系统概览</h1>
          <div class="page-desc">规则文件即唯一配置源，修改规则后点击「应用规则」即可同步到系统 IFEO 触发器。</div>
        </div>
      </div>

      <div class="card banner" id="ovBanner">
        <div>
          <div class="banner-title" id="ovBannerTitle">正在加载状态...</div>
          <div class="banner-sub" id="ovBannerSub"></div>
        </div>
        <div class="btn-row">
          <button class="btn btn-primary" id="btnApply">应用规则 (Apply)</button>
          <button class="btn btn-danger" id="btnReset">撤销全部 (Reset)</button>
        </div>
      </div>

      <div class="grid-4">
        <div class="kpi"><div class="kpi-label">启用规则</div><div class="kpi-val" id="kpiRules">-</div><div class="kpi-sub" id="kpiRulesSub"></div></div>
        <div class="kpi"><div class="kpi-label">受控目标</div><div class="kpi-val" id="kpiTargets">-</div><div class="kpi-sub" id="kpiTargetsSub"></div></div>
        <div class="kpi"><div class="kpi-label">已生效 IFEO</div><div class="kpi-val" id="kpiIfeo">-</div><div class="kpi-sub" id="kpiIfeoSub"></div></div>
        <div class="kpi"><div class="kpi-label">累计拦截</div><div class="kpi-val" id="kpiBlocked">-</div><div class="kpi-sub">拦截时顺手计数</div></div>
      </div>

      <div class="card">
        <div class="field-head"><label class="lbl">核心组件状态</label><span class="mono" id="ovRulesDir"></span></div>
        <div class="btn-row" id="ovRuntimePills"></div>
      </div>

      <div class="card" id="ovDiffCard">
        <div class="field-head"><label class="lbl">IFEO 同步差异预览</label></div>
        <div id="ovDiffBody"></div>
      </div>

      <div class="card">
        <div class="field-head"><label class="lbl">已扫描到的目标可执行文件</label></div>
        <div id="ovTargetsBody"></div>
      </div>
    </section>

    <!-- Page 2: Rules -->
    <section class="page page-rules" id="page-rules">
      <div class="rules-split">
        <div class="rules-list-pane">
          <div class="rules-list-head">
            <span style="font-weight:600">规则列表</span>
            <button class="btn btn-sm btn-primary" id="btnNewRule">+ 新建</button>
          </div>
          <div class="rules-list-body" id="rulesList"></div>
        </div>
        <div class="rules-editor-pane">
          <div class="editor-scroll" id="ruleEditorWrap">
            <div class="form-row">
              <div>
                <div class="field-head"><label class="lbl">规则文件名 ID（rules/&lt;id&gt;.json）</label></div>
                <input type="text" id="edId" placeholder="例如: some-app">
              </div>
              <div>
                <div class="field-head">
                  <label class="lbl">显示名称</label>
                  <label style="display:flex;align-items:center;gap:6px;font-size:12px">
                    启用
                    <span class="switch"><input type="checkbox" id="edEnabled" checked><span class="slider"></span></span>
                  </label>
                </div>
                <input type="text" id="edName" placeholder="例如: 某软件全家桶">
              </div>
            </div>

            <div class="field">
              <div class="field-head"><label class="lbl">继承公共规则（extends）</label><span class="hint">点击切换要复用的基线规则</span></div>
              <div class="chips" id="edExtends"></div>
            </div>

            <div class="field">
              <div class="field-head">
                <label class="lbl">管控目标（target.include，每行一条）</label>
                <div class="btn-row">
                  <button class="btn btn-sm" id="btnAddTargetDir">+ 添加目录</button>
                  <button class="btn btn-sm" id="btnAddTargetExe">+ 添加程序</button>
                </div>
              </div>
              <textarea id="edTargetInc" placeholder="直接写目录路径即匹配其下全部 exe/com/scr（如 C:\Program Files\SomeApp）；支持 * 通配符与 re: 正则。留空则作为纯基线规则。"></textarea>
            </div>

            <div class="field">
              <div class="field-head"><label class="lbl">排除目标（target.exclude，每行一条）</label><span class="hint">例如 *\uninst*.exe</span></div>
              <textarea id="edTargetExc" style="min-height:48px" placeholder="*\uninst*.exe"></textarea>
            </div>

            <div class="field">
              <div class="field-head">
                <label class="lbl">隐藏文件 / 目录（restrict.fs.hide）</label>
                <div class="btn-row">
                  <button class="btn btn-sm" id="btnAddFsDir">+ 添加目录</button>
                  <button class="btn btn-sm" id="btnQuickKeyRegex">+ 密钥后缀正则</button>
                </div>
              </div>
              <textarea id="edFsHide" placeholder="支持 %USERPROFILE%、通配符与 re: 正则，例如:&#10;%USERPROFILE%\.ssh&#10;re:.*\.(kdbx|pem|key)$"></textarea>
            </div>

            <div class="field">
              <div class="field-head">
                <label class="lbl">文件白名单例外（restrict.fs.allow，优先级高于隐藏）</label>
                <button class="btn btn-sm" id="btnAddFsAllow">+ 添加目录</button>
              </div>
              <textarea id="edFsAllow" style="min-height:48px" placeholder="允许目标读取的特定子目录"></textarea>
            </div>

            <div class="form-row">
              <div>
                <div class="field-head"><label class="lbl">隐藏进程（restrict.process.hide）</label></div>
                <textarea id="edProcHide" placeholder="KeePass*.exe&#10;re:^(clash|v2ray).*\.exe$"></textarea>
              </div>
              <div>
                <div class="field-head"><label class="lbl">隐藏注册表（restrict.registry.hide）</label></div>
                <textarea id="edRegHide" placeholder="HKCU\Software\Telegram Desktop&#10;re:HKCU\\Software\\(Clash|V2Ray).*"></textarea>
              </div>
            </div>
          </div>

          <div class="editor-bar">
            <button class="btn btn-danger" id="btnDeleteRule">删除规则</button>
            <div class="btn-row">
              <button class="btn" id="btnSaveRule">仅保存 JSON</button>
              <button class="btn btn-primary" id="btnSaveAndApply">保存并同步 IFEO</button>
            </div>
          </div>
        </div>
      </div>
    </section>

    <!-- Page 3: Explain / Test -->
    <section class="page" id="page-explain">
      <div class="page-head">
        <div>
          <h1 class="page-title">模拟检测（Explain）</h1>
          <div class="page-desc">不真正启动目标程序，离线验证某个可执行文件会命中哪些规则、以及具体探测是否会被隐藏。</div>
        </div>
      </div>
      <div class="card">
        <div class="field">
          <div class="field-head">
            <label class="lbl">目标可执行文件路径</label>
            <button class="btn btn-sm" id="btnPickTestExe">选择程序</button>
          </div>
          <input type="text" id="exExe" placeholder="C:\Program Files\SomeApp\Helper.exe">
        </div>
        <div class="form-row">
          <div class="field">
            <div class="field-head"><label class="lbl">测试文件路径（可选）</label></div>
            <input type="text" id="exFs" placeholder="%USERPROFILE%\.ssh\id_rsa">
          </div>
          <div class="field">
            <div class="field-head"><label class="lbl">测试进程名（可选）</label></div>
            <input type="text" id="exProc" placeholder="KeePassXC.exe">
          </div>
        </div>
        <div class="field">
          <div class="field-head"><label class="lbl">测试注册表路径（可选）</label></div>
          <input type="text" id="exReg" placeholder="HKCU\Software\Telegram Desktop">
        </div>
        <button class="btn btn-primary" id="btnRunExplain">立即检测</button>
      </div>
      <div class="card" id="exResultCard" style="display:none">
        <div class="field-head"><label class="lbl">检测结果</label></div>
        <div id="exResultBody"></div>
      </div>
    </section>

    <!-- Page 4: Stats / Audit -->
    <section class="page" id="page-stats">
      <div class="page-head">
        <div>
          <h1 class="page-title">拦截记录</h1>
          <div class="page-desc">规则拦截时顺手聚合记录的访问统计（精确到具体触发拦截的进程名）。</div>
        </div>
        <div class="btn-row">
          <input type="text" id="statsFilter" placeholder="搜索进程或路径..." style="width:220px">
          <button class="btn btn-danger" id="btnClearStats">清空全部记录</button>
        </div>
      </div>
      <div id="statsContainer"></div>
    </section>
  </main>
</div>

<div class="toast" id="toast"></div>
)BRIDLE_HTML";
    static constexpr const char* kPart2 = R"BRIDLE_HTML(
<script>
(() => {
  let state = null;
  let selectedRuleId = null;
  let originalRuleId = null;
  let reqSeq = 0;
  const pending = new Map();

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

  function splitLines(s) {
    return s.split(/\r?\n/).map(x => x.trim()).filter(Boolean);
  }
  function appendLine(textareaId, val) {
    if (!val) return;
    const el = document.getElementById(textareaId);
    const lines = splitLines(el.value);
    if (!lines.includes(val)) lines.push(val);
    el.value = lines.join('\n');
  }

  function switchTab(tab) {
    document.querySelectorAll('.nav-btn').forEach(b => b.classList.toggle('active', b.dataset.tab === tab));
    document.querySelectorAll('.page').forEach(p => p.classList.remove('active'));
    document.getElementById('page-' + tab).classList.add('active');
  }
  document.querySelectorAll('.nav-btn').forEach(b => b.addEventListener('click', () => switchTab(b.dataset.tab)));

  function handleDroppedPath(p) {
    if (!p) return;
    const activeTab = document.querySelector('.nav-btn.active')?.dataset.tab;
    if (activeTab === 'explain') {
      document.getElementById('exExe').value = p;
      toast('已填入检测程序: ' + p, 'ok');
    } else {
      switchTab('rules');
      if (!selectedRuleId) startNewRule();
      appendLine('edTargetInc', p);
      toast('已添加到管控目标: ' + p, 'ok');
    }
  }

  function renderOverview() {
    const s = state;
    const rules = s.rules || [];
    const enabledRules = rules.filter(r => r.enabled).length;
    const disc = s.discovered || { total: 0, x64: 0, x86: 0, items: [], warnings: [] };
    const ifeo = s.ifeo || { to_add: [], to_remove: [], unchanged: [], conflicts: [] };
    const stats = s.stats || [];
    const totalBlocked = stats.reduce((a, b) => a + (b.total_blocked || 0), 0);
    const pendingChanges = ifeo.to_add.length + ifeo.to_remove.length;

    const badge = document.getElementById('navDiffBadge');
    if (pendingChanges > 0) {
      badge.style.display = 'inline-block';
      badge.textContent = String(pendingChanges);
    } else {
      badge.style.display = 'none';
    }

    const banner = document.getElementById('ovBanner');
    const bTitle = document.getElementById('ovBannerTitle');
    const bSub = document.getElementById('ovBannerSub');
    banner.className = 'card banner';
    if (s.errors && s.errors.length > 0) {
      banner.classList.add('err');
      bTitle.textContent = '发现 ' + s.errors.length + ' 项规则错误';
      bSub.textContent = s.errors[0];
    } else if (pendingChanges > 0) {
      banner.classList.add('warn');
      bTitle.textContent = '有 ' + pendingChanges + ' 项 IFEO 变更尚未同步';
      bSub.textContent = '待新增 ' + ifeo.to_add.length + ' 项、待移除 ' + ifeo.to_remove.length + ' 项。点击右侧「应用规则」立即生效。';
    } else if (ifeo.unchanged.length > 0) {
      bTitle.textContent = '规则已同步，正在保护 ' + ifeo.unchanged.length + ' 个可执行触发器';
      bSub.textContent = '直接正常双击目标快捷方式即可自动受控，无需后台常驻。';
    } else {
      bTitle.textContent = '尚无已同步的目标规则';
      bSub.textContent = '前往「规则管理」新建规则并添加目标目录或程序，然后点击「应用规则」。';
    }

    document.getElementById('kpiRules').textContent = String(enabledRules);
    document.getElementById('kpiRulesSub').textContent = '共 ' + rules.length + ' 份 JSON 文件';
    document.getElementById('kpiTargets').textContent = String(disc.total);
    document.getElementById('kpiTargetsSub').textContent = disc.x64 + ' 个 x64 · ' + disc.x86 + ' 个 x86';
    document.getElementById('kpiIfeo').textContent = String(ifeo.unchanged.length);
    document.getElementById('kpiIfeoSub').textContent = pendingChanges > 0 ? ('待同步 +' + ifeo.to_add.length + ' / -' + ifeo.to_remove.length) : '已全部对齐';
    document.getElementById('kpiBlocked').textContent = String(totalBlocked);

    document.getElementById('ovRulesDir').textContent = s.rules_dir || '';
    const pills = document.getElementById('ovRuntimePills');
    clearEl(pills);
    pills.appendChild(mk('span', 'pill ' + (s.hook64_present ? 'pill-ok' : 'pill-err'), s.hook64_present ? '64位核心就绪 (bridle_hook64.dll)' : '缺少 bridle_hook64.dll'));
    pills.appendChild(mk('span', 'pill ' + (s.hook32_present ? 'pill-ok' : 'pill-err'), s.hook32_present ? '32位核心就绪 (bridle_hook32.dll)' : '缺少 bridle_hook32.dll'));

    const diffBody = document.getElementById('ovDiffBody');
    clearEl(diffBody);
    if (pendingChanges === 0 && ifeo.conflicts.length === 0 && disc.warnings.length === 0) {
      diffBody.appendChild(mk('div', 'hint', '当前系统 IFEO 与磁盘规则完全一致，无待同步变更。'));
    } else {
      const addList = (label, cls, arr) => {
        if (!arr || !arr.length) return;
        const row = mk('div', 'field');
        row.appendChild(mk('span', 'pill ' + cls, label + ' (' + arr.length + ')'));
        const list = mk('div', 'mono');
        list.style.marginTop = '6px';
        list.textContent = arr.join('   ');
        row.appendChild(list);
        diffBody.appendChild(row);
      };
      addList('待新增 IFEO', 'pill-accent', ifeo.to_add);
      addList('待移除 IFEO', 'pill-warn', ifeo.to_remove);
      addList('冲突跳过', 'pill-err', ifeo.conflicts);
      addList('扫描提示', 'pill-muted', disc.warnings);
    }

    const tBody = document.getElementById('ovTargetsBody');
    clearEl(tBody);
    if (!disc.items || disc.items.length === 0) {
      tBody.appendChild(mk('div', 'empty', '暂未扫描到可执行目标。前往「规则管理」配置目标目录或程序。'));
    } else {
      const tbl = mk('table', 'tbl');
      const thead = mk('thead');
      const hr = mk('tr');
      ['架构', '所属规则', '目标路径'].forEach(t => hr.appendChild(mk('th', '', t)));
      thead.appendChild(hr);
      tbl.appendChild(thead);
      const tb = mk('tbody');
      disc.items.forEach(it => {
        const tr = mk('tr');
        const tdA = mk('td');
        tdA.appendChild(mk('span', 'pill ' + (it.arch === 'x64' ? 'pill-accent' : 'pill-warn'), it.arch));
        tr.appendChild(tdA);
        tr.appendChild(mk('td', '', it.rule_id));
        tr.appendChild(mk('td', 'mono', it.path));
        tb.appendChild(tr);
      });
      tbl.appendChild(tb);
      tBody.appendChild(tbl);
    }
  }

  function renderRulesList() {
    const list = document.getElementById('rulesList');
    clearEl(list);
    const rules = (state && state.rules) || [];
    if (rules.length === 0) {
      list.appendChild(mk('div', 'empty', '暂无规则文件，点右上角「+ 新建」'));
      return;
    }
    rules.forEach(r => {
      const item = mk('div', 'rule-item' + (r.id === selectedRuleId ? ' selected' : ''));
      const top = mk('div', 'rule-item-top');
      top.appendChild(mk('span', 'rule-item-name', r.name || r.id));
      const tag = !r.enabled ? mk('span', 'pill pill-muted', '停用')
        : (!r.has_targets ? mk('span', 'pill pill-accent', '基线') : mk('span', 'pill pill-ok', '启用'));
      top.appendChild(tag);
      item.appendChild(top);
      item.appendChild(mk('div', 'rule-item-id', r.id + '.json'));
      item.addEventListener('click', () => loadRuleIntoEditor(r));
      list.appendChild(item);
    });
  }

  function renderExtendsChips(currentId, selectedList) {
    const wrap = document.getElementById('edExtends');
    clearEl(wrap);
    const rules = (state && state.rules) || [];
    const sel = new Set(selectedList || []);
    let count = 0;
    rules.forEach(r => {
      if (r.id === currentId) return;
      count++;
      const ch = mk('span', 'chip' + (sel.has(r.id) ? ' on' : ''), r.id);
      ch.dataset.id = r.id;
      ch.addEventListener('click', () => ch.classList.toggle('on'));
      wrap.appendChild(ch);
    });
    if (count === 0) {
      wrap.appendChild(mk('span', 'hint', '暂无其他可供继承的规则'));
    }
  }

  function loadRuleIntoEditor(r) {
    selectedRuleId = r.id;
    originalRuleId = r.id;
    document.getElementById('edId').value = r.id;
    document.getElementById('edName').value = r.name || '';
    document.getElementById('edEnabled').checked = !!r.enabled;
    document.getElementById('edTargetInc').value = (r.target_include || []).join('\n');
    document.getElementById('edTargetExc').value = (r.target_exclude || []).join('\n');
    document.getElementById('edFsHide').value = (r.fs_hide || []).join('\n');
    document.getElementById('edFsAllow').value = (r.fs_allow || []).join('\n');
    document.getElementById('edProcHide').value = (r.proc_hide || []).join('\n');
    document.getElementById('edRegHide').value = (r.reg_hide || []).join('\n');
    document.getElementById('btnDeleteRule').disabled = false;
    renderExtendsChips(r.id, r.extends || []);
    renderRulesList();
  }

  function startNewRule() {
    selectedRuleId = '__new__';
    originalRuleId = null;
    document.getElementById('edId').value = '';
    document.getElementById('edName').value = '';
    document.getElementById('edEnabled').checked = true;
    document.getElementById('edTargetInc').value = '';
    document.getElementById('edTargetExc').value = '*\\uninst*.exe';
    document.getElementById('edFsHide').value = '';
    document.getElementById('edFsAllow').value = '';
    document.getElementById('edProcHide').value = '';
    document.getElementById('edRegHide').value = '';
    document.getElementById('btnDeleteRule').disabled = true;
    const hasBaseline = (state && state.rules || []).some(r => r.id === 'privacy-baseline');
    renderExtendsChips('', hasBaseline ? ['privacy-baseline'] : []);
    renderRulesList();
    document.getElementById('edId').focus();
  }

  function collectEditorPayload() {
    const exts = [];
    document.querySelectorAll('#edExtends .chip.on').forEach(c => exts.push(c.dataset.id));
    return {
      id: document.getElementById('edId').value.trim(),
      old_id: originalRuleId || '',
      name: document.getElementById('edName').value.trim(),
      enabled: document.getElementById('edEnabled').checked,
      extends: exts,
      target_include: splitLines(document.getElementById('edTargetInc').value),
      target_exclude: splitLines(document.getElementById('edTargetExc').value),
      fs_hide: splitLines(document.getElementById('edFsHide').value),
      fs_allow: splitLines(document.getElementById('edFsAllow').value),
      proc_hide: splitLines(document.getElementById('edProcHide').value),
      reg_hide: splitLines(document.getElementById('edRegHide').value)
    };
  }

  function renderStats() {
)BRIDLE_HTML";
    static constexpr const char* kPart3 = R"BRIDLE_HTML(
    const wrap = document.getElementById('statsContainer');
    clearEl(wrap);
    const q = document.getElementById('statsFilter').value.trim().toLowerCase();
    const all = (state && state.stats) || [];
    if (all.length === 0) {
      wrap.appendChild(mk('div', 'card empty', '尚未记录到拦截事件。当受控目标试图读取隐藏资源时，拦截统计会自动出现在这里。'));
      return;
    }
    let shown = 0;
    all.forEach(rs => {
      const evs = (rs.events || []).filter(ev => {
        if (!q) return true;
        return (ev.proc || '').toLowerCase().includes(q) ||
               (ev.target || '').toLowerCase().includes(q) ||
               (ev.kind || '').toLowerCase().includes(q) ||
               (rs.rule || '').toLowerCase().includes(q);
      });
      if (evs.length === 0) return;
      shown++;
      const card = mk('div', 'card');
      const head = mk('div', 'field-head');
      head.appendChild(mk('label', 'lbl', '规则: ' + rs.rule));
      head.appendChild(mk('span', 'pill pill-err', '累计拦截 ' + rs.total_blocked + ' 次'));
      card.appendChild(head);

      const tbl = mk('table', 'tbl');
      const thead = mk('thead');
      const hr = mk('tr');
      ['类型', '触发进程', '次数', '试图访问的目标'].forEach(t => hr.appendChild(mk('th', '', t)));
      thead.appendChild(hr);
      tbl.appendChild(thead);
      const tb = mk('tbody');
      evs.forEach(ev => {
        const tr = mk('tr');
        const tdK = mk('td');
        const kcls = ev.kind === 'fs' ? 'pill-accent' : (ev.kind === 'proc' ? 'pill-warn' : 'pill-muted');
        tdK.appendChild(mk('span', 'pill ' + kcls, (ev.kind || '').toUpperCase()));
        tr.appendChild(tdK);
        tr.appendChild(mk('td', 'mono', ev.proc || '-'));
        tr.appendChild(mk('td', '', 'x' + ev.count));
        tr.appendChild(mk('td', 'mono', ev.target));
        tb.appendChild(tr);
      });
      tbl.appendChild(tb);
      card.appendChild(tbl);
      wrap.appendChild(card);
    });
    if (shown === 0) {
      wrap.appendChild(mk('div', 'card empty', '没有匹配筛选条件的拦截记录'));
    }
  }

  async function refreshAll(selectIdAfter) {
    try {
      state = await rpc('getStatus');
      renderOverview();
      renderStats();
      const rules = state.rules || [];
      const wanted = selectIdAfter || selectedRuleId;
      const found = rules.find(r => r.id === wanted);
      if (found) loadRuleIntoEditor(found);
      else if (rules.length > 0 && selectedRuleId !== '__new__') loadRuleIntoEditor(rules[0]);
      else renderRulesList();
    } catch (e) {
      toast(e.message, 'err');
    }
  }

  document.getElementById('btnRefreshAll').addEventListener('click', () => refreshAll().then(() => toast('已刷新', 'ok')));
  document.getElementById('btnOpenRulesDir').addEventListener('click', () => rpc('openRulesDir'));
  document.getElementById('btnNewRule').addEventListener('click', startNewRule);

  document.getElementById('btnAddTargetDir').addEventListener('click', async () => {
    const p = await rpc('pickFolder');
    appendLine('edTargetInc', p);
  });
  document.getElementById('btnAddTargetExe').addEventListener('click', async () => {
    const p = await rpc('pickExe');
    appendLine('edTargetInc', p);
  });
  document.getElementById('btnAddFsDir').addEventListener('click', async () => {
    const p = await rpc('pickFolder');
    appendLine('edFsHide', p);
  });
  document.getElementById('btnAddFsAllow').addEventListener('click', async () => {
    const p = await rpc('pickFolder');
    appendLine('edFsAllow', p);
  });
  document.getElementById('btnQuickKeyRegex').addEventListener('click', () => {
    appendLine('edFsHide', 're:.*\\.(kdbx|pem|key|p12|pfx)$');
  });

  async function saveCurrent(alsoApply) {
    const payload = collectEditorPayload();
    if (!payload.id) { toast('请先填写规则文件名 ID（如 wechat）', 'err'); return; }
    try {
      const res = await rpc('saveRule', payload);
      if (alsoApply) {
        await rpc('applyIfeo');
        toast('已保存规则 ' + res.id + '.json 并同步 IFEO', 'ok');
      } else {
        toast('已校验并保存 rules/' + res.id + '.json', 'ok');
      }
      await refreshAll(res.id);
    } catch (e) {
      toast(e.message, 'err');
    }
  }
  document.getElementById('btnSaveRule').addEventListener('click', () => saveCurrent(false));
  document.getElementById('btnSaveAndApply').addEventListener('click', () => saveCurrent(true));

  document.getElementById('btnDeleteRule').addEventListener('click', async () => {
    if (!originalRuleId) return;
    try {
      await rpc('deleteRule', { id: originalRuleId });
      toast('已删除 rules/' + originalRuleId + '.json（记得点击「应用规则」同步移除对应 IFEO）', 'ok');
      selectedRuleId = null;
      originalRuleId = null;
      await refreshAll();
    } catch (e) {
      toast(e.message, 'err');
    }
  });

  document.getElementById('btnApply').addEventListener('click', async () => {
    try {
      await rpc('applyIfeo');
      toast('IFEO 同步完成，所有启用规则已生效', 'ok');
      await refreshAll();
    } catch (e) {
      toast(e.message, 'err');
    }
  });
  document.getElementById('btnReset').addEventListener('click', async () => {
    try {
      await rpc('resetIfeo');
      toast('已撤销 Bridle 写入的全部 IFEO 触发器', 'ok');
      await refreshAll();
    } catch (e) {
      toast(e.message, 'err');
    }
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

      const rowM = mk('div', 'field');
      rowM.appendChild(mk('span', 'lbl', '命中规则：'));
      if (!r.matched_rules || r.matched_rules.length === 0) {
        rowM.appendChild(mk('span', 'pill pill-muted', '未命中（原样启动，不注入）'));
      } else {
        r.matched_rules.forEach(id => {
          const p = mk('span', 'pill pill-ok', id);
          p.style.marginRight = '6px';
          rowM.appendChild(p);
        });
      }
      body.appendChild(rowM);

      const addCheck = (label, norm, hidden) => {
        if (norm === undefined) return;
        const row = mk('div', 'field');
        row.appendChild(mk('span', 'pill ' + (hidden ? 'pill-err' : 'pill-ok'), hidden ? 'HIDDEN (已拦截隐藏)' : 'VISIBLE (允许可见)'));
        const txt = mk('span', 'mono', '  [' + label + '] ' + norm);
        row.appendChild(txt);
        body.appendChild(row);
      };
      addCheck('FS', r.fs_norm, r.fs_hidden);
      addCheck('PROC', r.proc_norm, r.proc_hidden);
      addCheck('REG', r.reg_norm, r.reg_hidden);
    } catch (e) {
      toast(e.message, 'err');
    }
  });

  document.getElementById('statsFilter').addEventListener('input', renderStats);
  document.getElementById('btnClearStats').addEventListener('click', async () => {
    try {
      await rpc('clearStats');
      toast('已清空全部拦截记录', 'ok');
      await refreshAll();
    } catch (e) {
      toast(e.message, 'err');
    }
  });

  refreshAll();
})();
</script>
</body>
</html>
)BRIDLE_HTML";
    std::string s;
    s.reserve(32768);
    s += kPart1;
    s += kPart1b;
    s += kPart2;
    s += kPart3;
    return s;
}

} // namespace bridle::ui
