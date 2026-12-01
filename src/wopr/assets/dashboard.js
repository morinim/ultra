/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2026 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

function isEditableTarget(target) {
  const tag = target && target.tagName ? target.tagName.toUpperCase() : "";
  return tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT" || Boolean(target && target.isContentEditable);
}

function createDashboard(cfg) {
  const data = JSON.parse(document.getElementById("wopr-data").textContent);
  const panels = cfg.getPanels(data);
  const storageKey = cfg.storagePrefix + location.pathname;
  const saved = (() => {
    try { return JSON.parse(sessionStorage.getItem(storageKey) || "{}"); }
    catch { return {}; }
  })();

  const hasLiveRefresh = Boolean(data.live) && data.refresh_seconds > 0;
  let refreshRemaining = data.refresh_seconds || 0;
  let refreshTimer = null;
  let holdBtn = null;

  const state = Object.assign({}, cfg.initState ? cfg.initState(data, saved) : {}, {
    maximised: saved.maximised || null,
    hold: hasLiveRefresh ? Boolean(saved.hold) : false,
    visible: Object.assign({},
      Object.fromEntries(panels.map((p) => [p.key, p.available !== false])), saved.visible || {})
  });

  function saveState() {
    try {
      const extra = cfg.serializeState ? cfg.serializeState(state) : {};
      sessionStorage.setItem(storageKey, JSON.stringify(Object.assign({}, extra, {
        maximised: state.maximised,
        hold: hasLiveRefresh ? state.hold : false,
        visible: state.visible,
        scrollY: window.scrollY
      }, terminal.snapshot())));
    } catch {}
  }

  const terminal = createTerminal({
    saved, h, saveState, isEditableTarget,
    onThemeChange: renderAll,
    getCipherState: cfg.getCipherState,
    getStatus: () => {
      const sub = document.getElementById("subtitle");
      const titles = visiblePanels().map((p) => p.title).join(", ") || "NONE";
      const mode = hasLiveRefresh ? (state.hold ? "HOLD" : `LIVE (${refreshRemaining}s)`) : "STATIC";
      return `MODE: ${mode}\nSUMMARY: ${sub ? sub.textContent : "N/A"}\nPANELS: ${titles}`;
    }
  });

  let charts = [];
  function disposeCharts(list = charts) {
    for (const c of list) {
      c.dispose();
      if (list !== charts) {
        const idx = charts.indexOf(c);
        if (idx >= 0) charts.splice(idx, 1);
      }
    }
    list.length = 0;
  }

  function initChart(dom, list = null) {
    const c = echarts.init(dom, "dark", { renderer: "canvas" });
    charts.push(c);
    if (list) list.push(c);
    return c;
  }

  function h(tag, attrs = {}, text = null) {
    const node = document.createElement(tag);
    for (const [k, v] of Object.entries(attrs)) {
      if (k === "className") node.className = v;
      else if (v !== null && v !== undefined) node.setAttribute(k, String(v));
    }
    if (text !== null) node.textContent = text;
    return node;
  }

  function makeCheckbox(label, checked, onChange) {
    const lbl = h("label");
    const cb = h("input", { type: "checkbox" });
    cb.checked = checked;
    cb.addEventListener("change", () => onChange(cb.checked));
    lbl.appendChild(cb);
    lbl.appendChild(document.createTextNode(label));
    return lbl;
  }

  function makeCodeBlock(text) {
    const wrap = h("div", { className: "code-wrap" });
    const btn = h("button", { type: "button", className: "copy-btn" }, "COPY");
    let timer = null;
    btn.addEventListener("click", () => {
      const finish = () => {
        btn.textContent = "COPIED";
        btn.classList.add("copied");
        if (timer) clearTimeout(timer);
        timer = setTimeout(() => {
          btn.textContent = "COPY";
          btn.classList.remove("copied");
        }, 1500);
      };
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).then(finish).catch(() => fallbackCopy(text, finish));
      } else {
        fallbackCopy(text, finish);
      }
    });
    wrap.appendChild(btn);
    wrap.appendChild(h("pre", { className: "code" }, text));
    return wrap;
  }

  function fallbackCopy(text, done) {
    const ta = h("textarea");
    ta.value = text;
    ta.style.position = "fixed";
    ta.style.opacity = "0";
    document.body.appendChild(ta);
    ta.select();
    try { if (document.execCommand && document.execCommand("copy")) done(); }
    catch {}
    document.body.removeChild(ta);
  }

  function primaryColor() {
    return terminal.isActive() ? "#ffd43b" : "#4aa8ff";
  }

  function barColor() {
    return terminal.isActive() ? "#38c96c" : "#4aa8ff";
  }

  function primaryFill(alpha) {
    return terminal.isActive()
      ? `rgba(255, 212, 59, ${alpha})`
      : `rgba(74, 168, 255, ${alpha})`;
  }

  function updateHoldButton() {
    if (!holdBtn) return;
    holdBtn.className = "hold-btn " + (state.hold ? "paused" : "live");
    holdBtn.innerHTML = "";
    holdBtn.appendChild(h("span", { className: "live-dot", "aria-hidden": "true" }));
    holdBtn.appendChild(document.createTextNode(
      state.hold ? "HOLD (P)" : `LIVE \u00b7 ${refreshRemaining}s`
    ));
    holdBtn.title = state.hold ? "Resume auto-refresh (P)" : "Pause auto-refresh (P)";
  }

  function startRefreshTimer() {
    if (refreshTimer) {
      clearInterval(refreshTimer);
      refreshTimer = null;
    }
    if (!hasLiveRefresh || state.hold) {
      updateHoldButton();
      return;
    }
    refreshRemaining = data.refresh_seconds;
    updateHoldButton();
    refreshTimer = setInterval(() => {
      if (state.hold) return;
      --refreshRemaining;
      if (refreshRemaining <= 0) {
        clearInterval(refreshTimer);
        refreshTimer = null;
        saveState();
        location.reload();
        return;
      }
      updateHoldButton();
    }, 1000);
  }

  function toggleHold() {
    if (!hasLiveRefresh) return;
    state.hold = !state.hold;
    saveState();
    startRefreshTimer();
  }

  function renderControls(appendExtra) {
    const controls = document.getElementById("controls");
    controls.innerHTML = "";
    for (const { key, label } of panels) {
      controls.appendChild(makeCheckbox(label, state.visible[key], (checked) => {
        state.visible[key] = checked;
        if (state.maximised === key && !checked) state.maximised = null;
        renderAll();
      }));
    }
    if (appendExtra) appendExtra(controls);
    if (hasLiveRefresh) {
      holdBtn = h("button", { type: "button", className: "hold-btn" });
      holdBtn.addEventListener("click", toggleHold);
      updateHoldButton();
      controls.appendChild(holdBtn);
    }
    terminal.initCipher(controls);
  }

  function visiblePanels() {
    return panels.filter(
      (p) => !p.standalone && p.available !== false && state.visible[p.key]
    );
  }

  function renderAll() {
    disposeCharts();
    if (cfg.renderHeader) cfg.renderHeader();

    const dash = document.getElementById("dashboard");
    dash.innerHTML = "";

    const active = visiblePanels().filter((p) => !state.maximised || state.maximised === p.key);
    dash.classList.toggle("single-col", active.length <= 1);

    for (const p of active) {
      const isMax = state.maximised === p.key;
      const panel = h("article", { className: "panel" + (isMax ? " maximised" : "") });
      const header = h("div", { className: "panel-header" });
      header.appendChild(h("div", { className: "panel-title" }, p.title));
      const actions = h("div", { className: "panel-actions" });
      const btn = h("button", { type: "button" }, isMax ? "Minimise" : "Maximise");
      btn.addEventListener("click", () => {
        state.maximised = isMax ? null : p.key;
        renderAll();
      });
      actions.appendChild(btn);
      header.appendChild(actions);

      const body = h("div", { className: "panel-body" });
      panel.appendChild(header);
      panel.appendChild(body);
      dash.appendChild(panel);
      p.render(body);
    }

    if (cfg.afterRender) cfg.afterRender();
    saveState();
  }

  function handleKeydown(ev) {
    if (!ev || ev.ctrlKey || ev.metaKey || ev.altKey) return;
    if (terminal.handleKeydown(ev) || isEditableTarget(ev.target)) return;

    if (ev.key === "Escape" && state.maximised) {
      state.maximised = null;
      renderAll();
    } else if ((ev.key === "p" || ev.key === "P") && hasLiveRefresh) {
      if (ev.preventDefault) ev.preventDefault();
      toggleHold();
    } else if (ev.key >= "1" && ev.key <= "9") {
      const target = visiblePanels()[Number(ev.key) - 1];
      if (target) {
        state.maximised = state.maximised === target.key ? null : target.key;
        renderAll();
      }
    }
  }

  function start() {
    terminal.start();
    renderControls(cfg.appendControls);
    startRefreshTimer();
    renderAll();
    if (typeof saved.scrollY === "number") window.scrollTo(0, saved.scrollY);

    window.addEventListener("resize", () => {
      for (const c of charts) c.resize();
    });
    document.addEventListener("keydown", handleKeydown);
  }

  return {
    data, state, saveState, charts, disposeCharts, initChart, h,
    makeCheckbox, makeCodeBlock,
    primaryColor, barColor, primaryFill, isTerminal: () => terminal.isActive(), renderAll, start
  };
}
