const Gio = imports.gi.Gio;

const htmlDir = ARGV[0];
if (!htmlDir) {
  throw new Error("Usage: gjs check_monitor.js <html_dir>");
}

const scriptDir = Gio.File.new_for_path(imports.system.programPath).get_parent().get_path();
imports.searchPath.unshift(scriptDir);
const {
  readHtml, extractScripts, assert, collectText, findAllByClass, createTestEnv
} = imports.test_harness;

const env = createTestEnv("/monitor-test.html");
const { body, themeButton, dash, ctrls, subtitle, dataEl, dispatchDoc } = env;

const options = [];
globalThis.echarts = {
  init() {
    return {
      setOption(o) { options.push(o); },
      resize() {},
      dispose() {}
    };
  }
};

function runMonitorHtml(name, preserveStorage = false) {
  const parts = extractScripts(readHtml(htmlDir + "/" + name + ".html"), htmlDir);
  options.length = 0;
  env.reset(preserveStorage);
  dataEl.textContent = parts.data;
  (0, eval)(parts.app);
}

// 1. One-shot monitor HTML: single run view (no accordions), histogram baseline, dynamic tabs, hidden cipher/hold
{
  runMonitorHtml("monitor_oneshot");
  assert(findAllByClass(dash, "run-section").length === 0, "monitor must not render stacked run accordions");
  assert(options.length === 4, "expected exactly 1 chart per active panel (4 total), got " + options.length);
  assert(findAllByClass(ctrls, "wopr-cipher").length === 0, "one-shot monitor must hide cipher");
  assert(findAllByClass(ctrls, "hold-btn").length === 0, "one-shot monitor must hide hold btn");
  assert(collectText(subtitle).includes("Run 1 (2 runs)"), "expected Latest Run 1 in subtitle");

  assert(options[2].title.text.includes("Generation 1"), "expected Run 1 layer fit Generation 1");

  const prevBtn = findAllByClass(ctrls, "run-prev")[0];
  const nextBtn = findAllByClass(ctrls, "run-next")[0];
  const runSel = findAllByClass(ctrls, "run-select")[0];
  assert(prevBtn && nextBtn && runSel, "expected run picker controls");
  assert(!prevBtn.disabled && nextBtn.disabled, "latest run should enable prev and disable next");

  options.length = 0;
  prevBtn.dispatch("click");
  assert(collectText(subtitle).includes("Run 0 (2 runs)"), "prev must select Run 0");
  assert(prevBtn.disabled && !nextBtn.disabled, "Run 0 should disable prev and enable next");
  assert(options[2].title.text.includes("Generation 0"), "expected Run 0 layer fit Generation 0");

  assert(options[0].yAxis.name === "Fit" && options[0].series.length === 3,
    "expected initial dynamic fitness tab");
  assert(options[0].series[0].name === "StdDev" && options[0].series[0].itemStyle.color === "#9aa8b8",
    "expected #9aa8b8 legend itemStyle color on StdDev custom series");
  const rangeApi = {
    value: (i) => [2, 4, 8][i],
    coord: ([x, y]) => [10 * x, 10 * y]
  };
  const deviation = options[0].series[0].renderItem({}, rangeApi);
  assert(JSON.stringify(deviation.shape) === JSON.stringify({ x1: 20, y1: 40, x2: 20, y2: 80 }),
    "standard deviation must retain its vertical endpoints");
  assert(deviation.type === "line" && deviation.style.lineWidth === 1 && deviation.style.opacity === 0.7,
    "standard deviation must remain an uncapped thin line");
  const ageRange = options[3].series[0].renderItem({}, rangeApi);
  assert(ageRange.type === "group" && ageRange.children.length === 3,
    "age range must retain both end caps");
  assert(JSON.stringify(ageRange.children[0].shape) === JSON.stringify({ x1: 40, y1: 20, x2: 80, y2: 20 }),
    "age range must retain its horizontal endpoints");
  assert(JSON.stringify(ageRange.children[1].shape) === JSON.stringify({ x1: 40, y1: 14, x2: 40, y2: 26 }),
    "age range end cap must remain six pixels wide on each side");
  assert(ageRange.children[0].style.lineWidth === 3 && ageRange.children[1].style.lineWidth === 2,
    "age range must retain distinct stem and cap widths");
  assert(options[1].yAxis.name === "Individuals" && options[1].yAxis.min === 0 && options[1].yAxis.scale === undefined,
    "expected histogram count axis with min: 0 baseline");

  const tabs = findAllByClass(dash, "tabs");
  assert(tabs.length === 1, "expected dynamic tab bar only");

  options.length = 0;
  tabs[0].children[3].dispatch("click");
  assert(options[0].yAxis.name === "Entropy" && options[0].yAxis.scale === true,
    "expected entropy yAxis scale: true");
  assert(options[0].legend === undefined, "single-series entropy chart should not show a legend");
  const entropyPoints = options[0].series[0].data;
  assert(entropyPoints.length === 2 && entropyPoints[0][0] === 0 && entropyPoints[1][0] === 1,
    "entropy chart must retain generation indices");
  assert(entropyPoints[0][1] < 1 && entropyPoints[1][1] === 1,
    "entropy chart must preserve the entropy for each generation");

  options.length = 0;
  tabs[0].children[1].dispatch("click");
  assert(options[0].yAxis.name === "Length" && options[0].series.length === 3,
    "expected length tab with Longest series");

  const toolbars = findAllByClass(dash, "toolbar");
  const longestCb = toolbars[0].children[0].children[0];
  longestCb.checked = false;
  options.length = 0;
  longestCb.dispatch("change");
  assert(options[0].yAxis.name === "Length" && options[0].series.length === 2,
    "expected Longest toggle to remove Longest series");

  options.length = 0;
  tabs[0].children[2].dispatch("click");
  assert(options[0].yAxis.name === "Crossover spreading" && options[0].series.length === 2,
    "expected crossover tab with CT0 and CT1");

  runSel.value = "latest";
  options.length = 0;
  runSel.dispatch("change");
  assert(collectText(subtitle).includes("Run 1 (2 runs)"), "select Latest must return to Run 1");
  assert(options[2].title.text.includes("Generation 1"), "select Latest must show Run 1 layer fit");
}

// 2. Live monitor HTML: progressive CPE1704TKS cipher locking, HOLD/P & completion payoff
{
  runMonitorHtml("monitor_live");
  const ciphers = findAllByClass(ctrls, "wopr-cipher");
  assert(ciphers.length === 1 && ciphers[0].children.length === 10, "live monitor must show cipher");
  assert(ciphers[0].hidden, "live monitor cipher must stay hidden in standard theme");

  const holds = findAllByClass(ctrls, "hold-btn");
  assert(holds.length === 1 && collectText(holds[0]).includes("LIVE"), "live monitor must show LIVE btn");
  dispatchDoc("keydown", { key: "p", target: body });
  assert(collectText(holds[0]).includes("HOLD"), "P shortcut must toggle monitor HOLD");

  // Terminal theme shows cipher with progress-locked CPE1704TKS chars and switches monitor diagram colors
  assert(options[1].series[0].itemStyle.color === "#4aa8ff", "expected standard blue histogram");
  options.length = 0;
  themeButton.onclick();
  assert(!ciphers[0].hidden, "live monitor cipher must show in WOPR terminal mode");
  const locked = ciphers[0].children.filter((s) => s.classList.contains("locked")).length;
  // monitor_live has 4 observed generation steps (2 in Run 0 + 2 in Run 1): floor((4 / 24) * 10) = 1
  assert(locked === 1, "live monitor cipher must lock 1 char for 4 observed steps, got " + locked);
  for (let i = 0; i < 10; ++i) {
    const slot = ciphers[0].children[i];
    if (slot.classList.contains("locked")) {
      assert(slot.textContent === "CPE1704TKS"[i],
        `locked slot ${i} must match CPE1704TKS, got ${slot.textContent}`);
    }
  }
  assert(options[0].series[1].itemStyle.color === "#ffd43b", "expected yellow dynamic line in terminal mode");
  assert(options[1].series[0].itemStyle.color === "#38c96c", "expected phosphor green histogram in terminal mode");
  themeButton.onclick();
  assert(ciphers[0].hidden, "live monitor cipher must hide when leaving WOPR terminal mode");

  // Re-enter terminal mode, clear greeting toast, and transition to final monitor HTML
  const origSetInterval = globalThis.setInterval;
  const origClearInterval = globalThis.clearInterval;
  const intervals = new Map();
  let nextId = 1;
  globalThis.setInterval = (cb) => { const id = nextId++; intervals.set(id, cb); return id; };
  globalThis.clearInterval = (id) => intervals.delete(id);

  themeButton.onclick();
  const key = "wopr-monitor:/monitor-test.html";
  const st = JSON.parse(env.storage.getItem(key));
  st.themeMsg = null;
  env.storage.setItem(key, JSON.stringify(st));
  intervals.clear();
  runMonitorHtml("monitor_final", true);
  const acceptedMsg = findAllByClass(body, "theme-message").slice(-1)[0];
  assert(acceptedMsg && !acceptedMsg.hidden && acceptedMsg.textContent === "L",
    "completing live monitor in terminal mode must begin teletype reveal of LAUNCH CODE ACCEPTED");
  while (intervals.size > 0) {
    for (const cb of Array.from(intervals.values())) cb();
  }
  assert(acceptedMsg.textContent === "LAUNCH CODE ACCEPTED",
    "completing live monitor in terminal mode must reveal LAUNCH CODE ACCEPTED");

  globalThis.setInterval = origSetInterval;
  globalThis.clearInterval = origClearInterval;
}
