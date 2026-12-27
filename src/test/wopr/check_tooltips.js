const Gio = imports.gi.Gio;

const htmlDir = ARGV[0];
if (!htmlDir) {
  throw new Error("Usage: gjs check_tooltips.js <html_dir>");
}

const scriptDir = Gio.File.new_for_path(imports.system.programPath).get_parent().get_path();
imports.searchPath.unshift(scriptDir);
const {
  readHtml, extractScripts, assert, collectText, findAllByClass, createTestEnv
} = imports.test_harness;

const env = createTestEnv("/tooltip-test.html");
const {
  body, themeButton, dash, ctrls, subtitle, detailsBody, dataEl, copiedTexts, dispatchDoc
} = env;

let echartsLoaded = false;
const charts = [];
function runHtml(name, preserveStorage = false) {
  const parts = extractScripts(readHtml(htmlDir + "/" + name + ".html"), htmlDir);
  if (!echartsLoaded) {
    (0, eval)(parts.echarts);
    const origInit = globalThis.echarts.init;
    globalThis.echarts.init = function(dom, theme, opts) {
      const ch = origInit.call(this, dom, theme, opts);
      charts.push(ch);
      return ch;
    };
    echartsLoaded = true;
  }
  charts.length = 0;
  env.reset(preserveStorage);
  dataEl.textContent = parts.data;
  (0, eval)(parts.app);
  return charts[1];  // Panel 0: Runs, Panel 1: Success rate or Time per run
}

function findRefCheckbox() {
  for (const lbl of ctrls.children) {
    if (lbl.children.length === 2 &&
        lbl.children[0].tagName === "INPUT" &&
        lbl.children[0].type === "checkbox" &&
        lbl.children[1].textContent === "reference values") {
      return lbl.children[0];
    }
  }
  return null;
}

// Threshold sensitivity uses every completed run and holds the other criterion fixed.
{
  runHtml("sensitivity");
  assert(charts.length === 4, "sensitivity must stay closed until a dataset is selected");
  const bar = charts[1];
  charts.length = 0;
  bar.trigger("click", { componentType: "series", dataIndex: 0 });
  let sensitivity = charts[4].getOption();
  assert(sensitivity.series.length === 2, "expected current and reference sensitivity curves");
  const current = sensitivity.series[0];
  assert(current.step === "start", "success rates must form an empirical step curve");
  assert(current.data.some(([t, rate]) => t === 95 && rate === 50),
    "configured threshold must include equality and hold fitness fixed");
  assert(current.data.some(([t, rate]) => t === 97 && rate === 25),
    "stricter accuracy must reduce success to one of four runs");
  assert(current.data.every((p, i, a) => i === 0 || p[1] <= a[i - 1][1]),
    "success rate must never increase towards stricter thresholds");
  assert(sensitivity.series[1].lineStyle.type === "dashed", "reference curve must be dashed");
  assert(sensitivity.tooltip[0].formatter([{ value: [95, 50] }]).includes("Reference: 75.0% (3 of 4 runs)"),
    "tooltip must report counts against all completed runs");
  assert(current.markPoint.data[0].coord[0] === 95 && current.markPoint.data[0].coord[1] === 50,
    "configured threshold must be highlighted at its measured success rate");
  assert(collectText(dash).includes("Fitness remains ≥ -2"), "fixed fitness criterion must be visible");

  runHtml("sensitivity", true);
  assert(charts.length === 5, "selected dataset must survive refresh");
  const panel = dash.children[dash.children.length - 1];
  const criterion = panel.children[1].children[0].children[0];
  criterion.value = "fit";
  charts.length = 0;
  criterion.dispatch("change");
  sensitivity = charts[4].getOption();
  assert(sensitivity.series[0].data.some(([t, rate]) => t === -2 && rate === 50),
    "negative fitness thresholds must use the same success comparison");
  assert(collectText(dash).includes("Accuracy remains ≥ 95%"), "fixed accuracy criterion must be visible");

  const ref = findRefCheckbox();
  ref.checked = false;
  charts.length = 0;
  ref.dispatch("change");
  assert(charts[4].getOption().series.length === 1, "reference toggle must apply to sensitivity");
  const close = dash.children[dash.children.length - 1].children[0].children[1];
  charts.length = 0;
  close.dispatch("click");
  assert(charts.length === 4, "Close must restore the overview");
  runHtml("sensitivity", true);
  assert(charts.length === 4, "closed sensitivity panel must stay closed after refresh");

  runHtml("sr_missing_thresh");
  const unavailable = charts[1];
  const overviewCount = charts.length;
  charts.length = 0;
  unavailable.trigger("click", { componentType: "series", dataIndex: 0 });
  assert(charts.length === overviewCount && collectText(dash).includes("requires complete per-run measurements"),
    "summaries without measurements must not produce estimated curves");

  runHtml("sensitivity_no_ref");
  const noRefBar = charts[1];
  charts.length = 0;
  noRefBar.trigger("click", { componentType: "series", dataIndex: 0 });
  const noRefText = collectText(dash);
  assert(noRefText.includes("Reference: no reference."),
    "missing per-dataset reference must report no reference in sensitivity: " + noRefText);

  // Pure calculation helper works directly without a dashboard or DOM.
  const regression = {
    threshold_r2: -0.5, threshold_fitness: -2,
    current: { runs: 4, run_measurements: [
      { fit: -2, r2: -0.5 }, { fit: -3, r2: 1 },
      { fit: -1, r2: -1 }, { fit: -1, r2: null }
    ] }
  };
  const score = computeSensitivity(regression);
  assert(score.metric === "r2" && score.configured === -0.5 &&
    score.curves[0].configuredRate === 25 && score.curves[0].rateAt(-1) === 50,
    "R² uses raw scores and counts failed predictions as unsuccessful");
  assert(computeSensitivity(regression, { metric: "fit" }).curves[0].configuredRate === 25,
    "fitness sensitivity must hold R² fixed");

  const noThreshold = computeSensitivity({
    threshold_accuracy: null, threshold_fitness: null,
    current: { runs: 1, run_measurements: [{ id: 0, fit: -1, acc: 0.9 }] },
    reference: { runs: 0, run_measurements: [] }
  });
  assert(!noThreshold.available && noThreshold.reason.includes("No configured threshold"),
    "computeSensitivity must report missing thresholds");

  const sample = {
    threshold_accuracy: 0.95,
    threshold_fitness: -2,
    current: {
      runs: 4,
      run_measurements: [
        { id: 0, fit: -4, acc: 0.93 },
        { id: 1, fit: -2, acc: 0.95 },
        { id: 2, fit: -1, acc: 0.97 },
        { id: 3, fit: -3, acc: 0.99 }
      ]
    },
    reference: { runs: 0, run_measurements: [] }
  };
  const accSens = computeSensitivity(sample, { metric: "acc", showRef: true });
  assert(accSens.available && accSens.metric === "acc" && accSens.configured === 95,
    "accuracy sensitivity must use configured percentage");
  assert(accSens.otherConfigured === -2 && accSens.curves.length === 1,
    "missing reference must be reported in unavailable without blocking current curve");
  assert(accSens.unavailable[0].name === "Reference" && accSens.unavailable[0].reason === "no reference.",
    "missing reference reason must match");
  assert(accSens.curves[0].configuredRate === 50 && accSens.curves[0].configuredCount === 2,
    "configured accuracy rate must match fixed-fitness filtered count");
  assert(accSens.curves[0].rateAt(97) === 25 && accSens.curves[0].rateAt(98) === 0,
    "accuracy sensitivity curve must evaluate exact thresholds");

  const fitSens = computeSensitivity(sample, { metric: "fit", showRef: false });
  assert(fitSens.available && fitSens.metric === "fit" && fitSens.configured === -2,
    "fitness sensitivity must support negative configured threshold");
  assert(fitSens.otherConfigured === 95 && fitSens.unavailable.length === 0,
    "showRef: false must skip reference checks");
  assert(fitSens.curves[0].configuredRate === 50 && fitSens.curves[0].rateAt(-3) === 75,
    "fitness sensitivity must hold accuracy fixed");
}

// 1. Success rate tooltip comparisons and missing results
{
  assert(runHtml("sr_external").getOption().series[0].data[0] === 20,
    "live reports must load the companion ECharts script");
  const srChart = runHtml("sr_default");
  const fmt = srChart.getOption().tooltip[0].formatter;
  const measured = fmt([{ dataIndex: 0 }]);
  assert(measured.startsWith("Measured<br>"), "measured prefix: " + measured);
  assert(measured.includes("Current: 20.0% (10 completed runs)"), measured);
  assert(measured.includes("Reference: 50.0% (20 completed runs)"), measured);
  assert(measured.includes("Difference: -30.0 percentage points"), measured);

  const pending = fmt([{ dataIndex: 1 }]);
  assert(pending.includes("Current: awaiting results"), pending);
  assert(pending.includes("Reference: no reference"), pending);
  assert(!pending.includes("Difference:"), pending);

  const zero = fmt([{ dataIndex: 2 }]);
  assert(zero.includes("Current: 0.0% (5 completed runs)"), zero);
  assert(zero.includes("Difference: -50.0 percentage points"), zero);

  const refCb = findRefCheckbox();
  assert(refCb !== null && refCb.checked, "expected Reference checkbox");
  refCb.checked = false;
  charts.length = 0;
  refCb.dispatch("change");
  const currentOnly = charts[1].getOption().tooltip[0].formatter([{ dataIndex: 0 }]);
  assert(currentOnly.includes("Current: 20.0% (10 completed runs)"), currentOnly);
  assert(!currentOnly.includes("Reference:"), currentOnly);
  assert(!currentOnly.includes("Difference:"), currentOnly);
}

{
  const imp = runHtml("sr_improved").getOption().tooltip[0].formatter([{ dataIndex: 0 }]);
  assert(imp.includes("Difference: +25.0 percentage points"), imp);
}

{
  const awaitTxt = runHtml("sr_awaiting").getOption().tooltip[0].formatter([{ dataIndex: 0 }]);
  assert(awaitTxt.includes("Current: awaiting results"), awaitTxt);
  assert(awaitTxt.includes("Reference: 50.0% (20 completed runs)"), awaitTxt);
  assert(!awaitTxt.includes("Difference:"), awaitTxt);
}

{
  const noThresh = runHtml("sr_missing_thresh").getOption().tooltip[0].formatter([{ dataIndex: 2 }]);
  assert(noThresh.includes("No success threshold defined"), noThresh);
}

// 2. Time per run tooltips describe timings, pending and remaining estimates
{
  const tprChart = runHtml("tpr_default");
  const fmt = tprChart.getOption().tooltip[0].formatter;
  const measured = fmt([{ dataIndex: 0 }]);
  assert(measured.startsWith("Measured<br>"), measured);
  assert(measured.includes("Current: 1.250 s/run (10 completed runs)"), measured);
  assert(measured.includes("Reference: 4.500 s/run (20 completed runs)"), measured);

  const pending = fmt([{ dataIndex: 1 }]);
  assert(pending.includes("Current: awaiting results"), pending);
  assert(pending.includes("Reference: no reference"), pending);

  const refCb = findRefCheckbox();
  assert(refCb !== null && refCb.checked, "expected Reference checkbox");
  refCb.checked = false;
  charts.length = 0;
  refCb.dispatch("change");
  const noRefFmt = charts[1].getOption().tooltip[0].formatter;
  assert(noRefFmt([{ dataIndex: 2 }]).includes("Current: 0.000 s/run (5 completed runs)"), "zero tpr");
  assert(noRefFmt([{ dataIndex: 0 }]).includes("Current: 1.250 s/run (10 completed runs)"), "measured no ref tpr");
  assert(!noRefFmt([{ dataIndex: 0 }]).includes("Reference:"), "no ref tpr");
}

{
  const rem = runHtml("tpr_remaining").getOption().tooltip[0].formatter([{ dataIndex: 0 }]);
  assert(rem.includes("Runs left: 10<br>Estimated time remaining: ~13s"), rem);
}

for (const name of ["tpr_done20", "tpr_done21"]) {
  const done = runHtml(name).getOption().tooltip[0].formatter([{ dataIndex: 0 }]);
  assert(done.includes("Runs left: 0"), done);
  assert(done.includes("Estimated time remaining: Complete"), done);
}

// Predictive charts rank independently of the program selected by fitness.
{
  runHtml("regression");
  const summary = charts[2].getOption();
  const elite = charts[3].getOption();
  assert(summary.series[2].data[0][1] === 1 &&
    Math.abs(summary.series[1].data[0][1] + 0.5) < 1e-10,
    "R² median and best must exclude failed predictions");
  assert(summary.tooltip[0].formatter().includes("Median -0.5") &&
    summary.tooltip[0].formatter().includes("1 run with invalid predictions") &&
    collectText(dash).includes("1 run with invalid predictions"), "missing R² distribution details");
  assert(elite.series[0].data.join() === "1,-0.5,-2" && elite.xAxis[1].data[0] === "1",
    "elite runs must rank by R² and retain their original IDs");
  const tip = elite.tooltip[0].formatter([{ dataIndex: 0 }]);
  assert(!elite.series[0].label?.show, "elite bars should omit R² labels");
  assert(tip.includes("Fitness -2") && tip.includes("R² 1"), tip);
  assert(collectText(detailsBody).includes("R² -0.5"),
    "the program selected by fitness must show its own R²");

  const selector = Array.from(ctrls.children).find((c) => c.tagName === "SELECT");
  selector.value = "fitness";
  charts.length = 0;
  selector.dispatch("change");
  assert(charts[3].getOption().series[0].data.join() === "-1,-2,-3,-4",
    "fitness mode must restore the original ordering");
  runHtml("regression", true);
  assert(charts[2].getOption().series[0].data[0][1] === -1,
    "fitness selection must survive refresh");

  runHtml("legacy_reference");
  assert(collectText(dash).includes("Fitness (fallback)") &&
    charts[3].getOption().series[0].data[0] === -1,
    "comparison with a fitness-only reference must use a common metric");
  const ref = findRefCheckbox();
  ref.checked = false;
  charts.length = 0;
  ref.dispatch("change");
  assert(charts[3].getOption().series[0].data[0] === 1,
    "hidden references must not force a fallback");

  runHtml("best_only");
  const details = collectText(detailsBody);
  assert(details.includes("R² -0.25") && details.includes("87.50%"),
    "best programs must retain XML scores without per-run measurements");
  assert(collectText(dash).includes("Fitness (fallback)"),
    "best-program scores must not stand in for per-run statistics");

  runHtml("invalid_best_run");
  assert(collectText(detailsBody).includes("R² 0.75"),
    "a malformed best-run ID must preserve the explicit program score");

  runHtml("invalid_accuracy");
  assert(collectText(dash).includes("Fitness (fallback)") &&
    charts[3].getOption().series[0].data.join() === "-1,-2",
    "invalid accuracy must trigger fitness fallback and fitness ranking");

  runHtml("failed_predictions");
  assert(collectText(dash).includes("all runs had invalid predictions.") &&
    collectText(dash).includes("No elite runs recorded."),
    "failed predictions must not produce a zero score or an elite bar");

  runHtml("r2_outlier");
  const robust = charts[2].getOption();
  const performanceGrid = robust.grid[0];
  assert(performanceGrid.containLabel && performanceGrid.left === performanceGrid.right,
    "predictive charts should reserve equal margins outside the axis labels");
  assert(robust.series[0].data[0].join() === "5,0.99864,0.99995" &&
    robust.series[1].data[0][1] === 0.99971 && robust.series[2].data[0][1] === 0.9999999,
    "extreme R² must not distort quartiles, median or best");
  assert(robust.series[3].lineStyle.type === "dashed" &&
    robust.series[3].data.every((point) => point[1] === 0.9999),
    "R² threshold must be drawn at its unrounded value");
  const outlierTip = robust.tooltip[0].formatter();
  assert(outlierTip.includes("Minimum -8.48e+78") && outlierTip.includes("Negative R² scores: 1") &&
    outlierTip.includes("Median 0.99971") && outlierTip.includes("best 1−1.00e-7") &&
    outlierTip.includes("Threshold ≥ 0.9999"), outlierTip);

  const success = charts[1];
  charts.length = 0;
  success.trigger("click", { componentType: "series", dataIndex: 0 });
  const sensitivity = charts[4].getOption();
  assert(sensitivity.series[0].markLine.label.formatter === "Configured: 0.9999",
    "configured R² threshold must retain its precision");
  for (const threshold of [0.9999, 0.99995, 1])
    assert(sensitivity.tooltip[0].formatter([{ value: [threshold] }]).includes(`Threshold: ${threshold} R²`),
      "sensitivity tooltips must distinguish near-perfect R² thresholds");

  runHtml("sensitivity");
  const accuracy = charts[2].getOption().series;
  assert(accuracy[0].data[0].join() === "4,94.5,97.5" &&
    accuracy[3].data[0].slice(1).join() === "95.5,98.5" &&
    accuracy[6].data[0][1] === 95, "accuracy quartiles and threshold must use percentages");
  assert(charts[3].getOption().series[0].data.join() === "99,97,95,93" &&
    charts[2].getOption().series[1].data[0][1] === 96,
    "classification charts must use percentage accuracy");
}

// Equal run counts keep the shifted reference fitness points inside the axis.
{
  runHtml("fitness_single_run");
  const model = charts[2].getModel();
  const axis = model.getComponent("xAxis").axis;
  const reference = model.getSeries().filter((s) => s.name.startsWith("Reference"));
  assert(reference.length === 3, "expected reference range, mean and best fitness");
  for (const series of reference) {
    const x = series.getData().get("x", 0);
    assert(x > 1, "reference points should be separated from current points");
    assert(axis.containData(x), series.name + " lies outside the fitness axis: " + x);
  }
}

// 3. RUNS legend visibility & Target runs color, ELITE 10-bar cap & rotated inside labels
{
  runHtml("runs_no_ref");
  const runsOpt = charts[0].getOption();
  assert(runsOpt.legend[0].show === false, "runs without ref must hide legend");
  assert(runsOpt.series.some((s) => s.name === "Target runs"), "expected Target runs series");
  assert(findAllByClass(ctrls, "wopr-cipher").length === 0, "non-live report must hide cipher");
  assert(findAllByClass(ctrls, "hold-btn").length === 0, "non-live report must hide hold btn");

  runHtml("elite_cap");
  const refRunsOpt = charts[0].getOption();
  assert(refRunsOpt.legend[0].show === true, "runs with ref must show legend");
  const targetSeries = refRunsOpt.series.find((s) => s.name === "Target runs");
  assert(targetSeries && targetSeries.itemStyle && targetSeries.itemStyle.color === "#ff6666",
    "Target runs legend color must match #ff6666 marker");

  const eliteChart = charts[charts.length - 1];
  const eliteOpt = eliteChart.getOption();
  const grid = eliteOpt.grid[0];
  assert(grid.containLabel && grid.left === grid.right,
    "elite charts should reserve equal margins outside the axis labels");
  assert(eliteOpt.series[0].data.length === 10, "expected Current elite capped at 10");
  assert(eliteOpt.series[1].data.length === 10, "expected Reference elite capped at 10");
  assert(eliteOpt.xAxis[0].data.length === 10, "expected 10 elite rank labels");
  assert(eliteOpt.series.every((s) => !s.label?.show),
    "current and reference elite bars should omit accuracy labels");
  assert(eliteOpt.tooltip[0].formatter([{ dataIndex: 0 }]).includes("%"),
    "elite tooltips should retain accuracy");
  const gap = eliteOpt.yAxis[0].boundaryGap;
  assert(Array.isArray(gap) && gap[0] === "10%" && gap[1] === "10%",
    "expected 10% yAxis boundaryGap on elite chart");
}

// Terminal RUNS trajectories follow completed runs and survive theme changes.
{
  runHtml("sr_default");
  const datasets = JSON.parse(dataEl.textContent).datasets;
  charts.length = 0;
  themeButton.onclick();
  const option = charts[0].getOption();
  const trajectory = option.series[0];
  assert(trajectory.type === "custom" && trajectory.data.length === datasets.length,
    "terminal RUNS must draw one trajectory per dataset");
  function draw(index) {
    return trajectory.renderItem({}, {
      value: (i) => trajectory.data[index][i],
      coord: ([x, y]) => [300 * x, 100 * y],
      size: () => [300, 100]
    });
  }
  const half = draw(0);
  const outline = half.children[0].shape.points;
  const trail = half.children[1].shape.points;
  assert(trajectory.data[0][0] === 0.5, "10 of 20 runs must give half progress");
  assert(trail[trail.length - 1][0] === 150 && trail[trail.length - 1][1] < trail[0][1],
    "half progress must put the missile at the parabola's apex");
  assert(outline[0][1] === outline[outline.length - 1][1],
    "full trajectory must return to launch height");
  const pending = draw(1).children[1].shape.points;
  assert(pending.every((p) => p[0] === 0), "pending dataset must remain at launch");
  assert(option.tooltip[0].formatter({ dataIndex: 0 }).includes("Reference: 20 runs"),
    "terminal trajectories must retain reference run counts in tooltips");
  charts.length = 0;
  themeButton.onclick();
  assert(charts[0].getOption().series[0].type === "bar",
    "leaving terminal mode must restore run bars");

  runHtml("tpr_done21");
  charts.length = 0;
  themeButton.onclick();
  assert(charts[0].getOption().series[0].data[0][0] === 1,
    "runs beyond the target must stop at the end of the trajectory");

  runHtml("live_ui");
  charts.length = 0;
  themeButton.onclick();
  const live = charts[0].getOption().series[0];
  const liveDatasets = JSON.parse(dataEl.textContent).datasets;
  const failed = liveDatasets.findIndex((d) => d.status === "Failed");
  assert(failed >= 0 && live.data[failed][0] < 1,
    "failed datasets must preserve their actual completed-run progress");
  assert(live.data.every(([p]) => Number.isFinite(p) && p >= 0 && p <= 1),
    "all trajectories must have finite, bounded progress");
}

// Shared range drawing must preserve the results plot's vertical caps.
{
  runHtml("fitness_single_run");
  const range = charts[2].getOption().series.find((s) => s.name === "Current");
  const shape = range.renderItem({}, {
    value: (i) => [2, 4, 8][i],
    coord: ([x, y]) => [10 * x, 10 * y]
  });
  assert(shape.type === "group" && shape.children.length === 3,
    "fitness range must retain both end caps");
  assert(JSON.stringify(shape.children[0].shape) === JSON.stringify({ x1: 20, y1: 40, x2: 20, y2: 80 }),
    "fitness range must retain its vertical endpoints");
  assert(JSON.stringify(shape.children[1].shape) === JSON.stringify({ x1: 15, y1: 40, x2: 25, y2: 40 }),
    "fitness range end cap must remain five pixels wide on each side");
  assert(shape.children.every((line) => line.style.lineWidth === 2),
    "fitness range must retain two-pixel lines");
}

// 4. Live dashboard controls: header alerts, cipher locking, HOLD/P, 1-4/Esc, [NO HIT] & COPY
{
  runHtml("live_ui");
  const subText = collectText(subtitle);
  assert(subText.includes("1 FAILED"), "expected failed alert in subtitle: " + subText);
  assert(subText.includes("1 REGRESSION"), "expected regression alert in subtitle: " + subText);

  const ciphers = findAllByClass(ctrls, "wopr-cipher");
  assert(ciphers.length === 1 && ciphers[0].children.length === 10, "expected 10-char cipher");
  assert(ciphers[0].hidden, "cipher must stay hidden in standard theme");
  themeButton.onclick();
  assert(!ciphers[0].hidden, "cipher must become visible in WOPR terminal mode");
  const lockedCount = ciphers[0].children.filter((s) => s.classList.contains("locked")).length;
  // bad: failed (10/10) + nohit: 5/10 => 15/20 => floor(0.75 * 10) = 7 locked
  assert(lockedCount === 7, "expected 7 locked cipher chars, got " + lockedCount);
  for (let i = 0; i < 10; ++i) {
    const slot = ciphers[0].children[i];
    if (slot.classList.contains("locked")) {
      assert(slot.textContent === "CPE1704TKS"[i],
        `locked slot ${i} must match CPE1704TKS, got ${slot.textContent}`);
    }
  }
  themeButton.onclick();
  assert(ciphers[0].hidden, "cipher must hide again when leaving WOPR terminal mode");

  const holds = findAllByClass(ctrls, "hold-btn");
  assert(holds.length === 1 && collectText(holds[0]).includes("LIVE"), "expected LIVE hold btn");
  holds[0].dispatch("click");
  assert(collectText(holds[0]).includes("HOLD"), "click must pause live refresh");
  dispatchDoc("keydown", { key: "p", ctrlKey: true, target: body });
  assert(collectText(holds[0]).includes("HOLD"), "Ctrl+P must not toggle HOLD");
  dispatchDoc("keydown", { key: "p", target: { tagName: "INPUT" } });
  assert(collectText(holds[0]).includes("HOLD"), "input P must not toggle HOLD");
  dispatchDoc("keydown", { key: "p", target: body });
  assert(collectText(holds[0]).includes("LIVE"), "P shortcut must resume LIVE");

  dispatchDoc("keydown", { key: "2", target: body });
  assert(dash.children.length === 1 && dash.children[0].classList.contains("maximised"),
    "key 2 must maximise second panel");
  dispatchDoc("keydown", { key: "Escape", target: body });
  assert(dash.children.length === 4, "Escape must restore 2x2 grid");

  const dashText = collectText(dash);
  assert(dashText.includes("No elite runs recorded."), "expected empty elite note for failed run");

  const copyBtns = findAllByClass(detailsBody, "copy-btn");
  assert(copyBtns.length === 3, "expected 3 copy buttons, got " + copyBtns.length);
  for (const btn of copyBtns) btn.dispatch("click");
  assert(JSON.stringify(copiedTexts) === JSON.stringify(["ref_p", "x + 1", "x"]),
    "unexpected clipboard contents: " + JSON.stringify(copiedTexts));
  assert(findAllByClass(detailsBody, "num").length > 0, "expected tabular .num cells");

  runHtml("queued_only");
  assert(findAllByClass(ctrls, "wopr-cipher").length === 0,
    "queued-only live report must hide cipher");
  themeButton.onclick();
  assert(findAllByClass(ctrls, "wopr-cipher").length === 0,
    "queued-only live report must stay without cipher even in terminal mode");

  // Transition from active live cipher (in terminal mode) to finished report flashes LAUNCH CODE ACCEPTED
  {
    const origSetInterval = globalThis.setInterval;
    const origClearInterval = globalThis.clearInterval;
    const intervals = new Map();
    let nextId = 1;
    globalThis.setInterval = (cb) => { const id = nextId++; intervals.set(id, cb); return id; };
    globalThis.clearInterval = (id) => intervals.delete(id);

    runHtml("live_ui");
    themeButton.onclick();
    const key = "wopr-results:/tooltip-test.html";
    const st = JSON.parse(env.storage.getItem(key));
    st.themeMsg = null;
    env.storage.setItem(key, JSON.stringify(st));
    intervals.clear();
    runHtml("runs_no_ref", true);
    const acceptedMsg = findAllByClass(body, "theme-message").slice(-1)[0];
    assert(acceptedMsg && !acceptedMsg.hidden && acceptedMsg.textContent === "L",
      "completing live cipher in terminal mode must begin teletype reveal of LAUNCH CODE ACCEPTED");
    while (intervals.size > 0) {
      for (const cb of Array.from(intervals.values())) cb();
    }
    assert(acceptedMsg.textContent === "LAUNCH CODE ACCEPTED",
      "completing live cipher in terminal mode must reveal LAUNCH CODE ACCEPTED");

    // Subsequent reload must not re-flash LAUNCH CODE ACCEPTED
    {
      const s2 = JSON.parse(env.storage.getItem(key));
      s2.themeMsg = null;
      env.storage.setItem(key, JSON.stringify(s2));
    }
    runHtml("runs_no_ref", true);
    const nextMsg = findAllByClass(body, "theme-message").slice(-1)[0];
    assert(nextMsg.hidden, "subsequent reload after completion must not re-flash LAUNCH CODE ACCEPTED");

    globalThis.setInterval = origSetInterval;
    globalThis.clearInterval = origClearInterval;
  }
}

// Completion during a greeting must wait, including across another refresh.
{
  const originalSetTimeout = globalThis.setTimeout;
  const timers = [];
  globalThis.setTimeout = (callback) => { timers.push(callback); return timers.length; };
  runHtml("live_ui");
  themeButton.onclick();
  runHtml("runs_no_ref", true);
  let message = findAllByClass(body, "theme-message").slice(-1)[0];
  assert(message.textContent === "GREETINGS PROFESSOR FALKEN",
    "completion must preserve the active greeting");
  runHtml("runs_no_ref", true);
  message = findAllByClass(body, "theme-message").slice(-1)[0];
  timers.pop()();
  assert(!message.hidden && message.textContent === "L",
    "pending completion must appear after the greeting expires across refreshes");
  timers.pop()();
  assert(message.hidden, "completion message must expire");
  runHtml("runs_no_ref", true);
  assert(findAllByClass(body, "theme-message").slice(-1)[0].hidden,
    "queued completion must only appear once");
  globalThis.setTimeout = originalSetTimeout;
}

// 5. Theme toggle toast quotes, teletype reveal & persistence across reload
{
  const originalSetTimeout = globalThis.setTimeout;
  const originalClearTimeout = globalThis.clearTimeout;
  const originalSetInterval = globalThis.setInterval;
  const originalClearInterval = globalThis.clearInterval;
  const timers = new Map();
  const intervals = new Map();
  let nextTimer = 1;
  let nextInterval = 1;
  globalThis.setTimeout = (callback, delay) => {
    const id = nextTimer++;
    timers.set(id, { callback, delay });
    return id;
  };
  globalThis.clearTimeout = (id) => timers.delete(id);
  globalThis.setInterval = (callback, delay) => {
    const id = nextInterval++;
    intervals.set(id, { callback, delay });
    return id;
  };
  globalThis.clearInterval = (id) => intervals.delete(id);
  const drainTyping = (id) => {
    while (intervals.has(id)) intervals.get(id).callback();
  };
  runHtml("sr_default");
  const message = findAllByClass(body, "theme-message").slice(-1)[0];
  assert(message.hidden, "theme message must be hidden on page load");
  assert(!body.classList.contains("terminal"), "standard theme must be the default");
  assert(charts[0].getOption().series[0].itemStyle.color === "#4aa8ff",
    "standard theme must use blue diagram color");
  assert(themeButton.getAttribute("aria-pressed") === "false", "theme toggle must start unpressed");
  charts.length = 0;
  themeButton.onclick();
  assert(!message.hidden && message.textContent === "G",
    "activation must begin teletype reveal of greeting, got " + JSON.stringify(message.textContent));
  const greetingTypeId = nextInterval - 1;
  assert(intervals.has(greetingTypeId), "activation must start a typing interval");
  drainTyping(greetingTypeId);
  assert(message.textContent === "GREETINGS PROFESSOR FALKEN",
    "activation must complete the greeting");
  assert(!intervals.has(greetingTypeId), "typing interval must stop once greeting finishes");
  assert(charts[0].getOption().series[0].itemStyle.color === "#38c96c",
    "WOPR terminal theme must use phosphor green bar color");
  assert(charts[1].getOption().series[0].itemStyle.color === "#38c96c",
    "WOPR terminal theme must use phosphor green success-rate bar color");
  const greetingTimer = nextTimer - 1;
  themeButton.onclick();
  assert(!message.hidden && message.textContent === "T",
    "deactivation must begin teletype reveal of farewell");
  const farewellTypeId = nextInterval - 1;
  drainTyping(farewellTypeId);
  assert(message.textContent === "THE ONLY WINNING MOVE IS NOT TO PLAY",
    "deactivation must complete the farewell");
  assert(!timers.has(greetingTimer), "switching themes must cancel the previous message timeout");
  const farewellTimer = timers.get(nextTimer - 1);
  assert(farewellTimer.delay === 4000, "theme message must last four seconds");
  farewellTimer.callback();
  assert(message.hidden, "theme message must disappear after its timeout");
  themeButton.onclick();
  assert(body.classList.contains("terminal"), "clicking WOPR must enable the terminal theme");
  assert(themeButton.getAttribute("aria-pressed") === "true", "theme toggle must reflect the active theme");
  let midTypeId = nextInterval - 1;
  assert(intervals.has(midTypeId), "re-activation must start typing interval");
  themeButton.onclick();
  assert(!intervals.has(midTypeId), "toggling themes mid-typing must cancel the previous typing interval");
  themeButton.onclick();
  midTypeId = nextInterval - 1;
  runHtml("sr_default", true);
  assert(body.classList.contains("terminal"), "terminal theme must survive a refresh");
  const persistedMsg = findAllByClass(body, "theme-message").slice(-1)[0];
  assert(persistedMsg && !persistedMsg.hidden &&
    persistedMsg.textContent === "GREETINGS PROFESSOR FALKEN",
    "active theme message must survive a refresh immediately without re-typing");
  assert(nextInterval - 1 === midTypeId, "refresh restore must not start a typing interval");
  themeButton.onclick();
  assert(!body.classList.contains("terminal"), "clicking WOPR again must restore the standard theme");
  runHtml("sr_default", true);
  assert(!body.classList.contains("terminal"), "standard theme choice must survive a refresh");
  globalThis.setTimeout = originalSetTimeout;
  globalThis.clearTimeout = originalClearTimeout;
  globalThis.setInterval = originalSetInterval;
  globalThis.clearInterval = originalClearInterval;

  runHtml("fitness_single_run");
  charts.length = 0;
  themeButton.onclick();
  assert(charts[2].getOption().series.find((s) => s.name === "Current mean").itemStyle.color === "#ffd43b",
    "WOPR terminal theme must keep yellow error-bar color");
}

// 6. Hidden WOPR command console: triggers, movie commands, Tic-Tac-Toe & reload persistence
{
  const origSetInterval = globalThis.setInterval;
  const origClearInterval = globalThis.clearInterval;
  const intervals = new Map();
  let nextId = 1;
  globalThis.setInterval = (cb) => { const id = nextId++; intervals.set(id, cb); return id; };
  globalThis.clearInterval = (id) => intervals.delete(id);

  runHtml("sr_default");
  const consoleEl = findAllByClass(body, "wopr-console").slice(-1)[0];
  const logEl = findAllByClass(consoleEl, "wopr-console-log")[0];
  const inputEl = findAllByClass(consoleEl, "wopr-console-input")[0];
  assert(consoleEl && consoleEl.hidden, "WOPR console must start hidden");

  dispatchDoc("keydown", { key: "/", target: body });
  assert(consoleEl.hidden, "WOPR console must stay hidden in standard theme");

  themeButton.onclick();
  dispatchDoc("keydown", { key: "/", target: body });
  assert(!consoleEl.hidden, "pressing / in WOPR terminal mode must open console");
  assert(document.activeElement === inputEl, "opening console must focus its input");

  const submit = (cmd) => {
    inputEl.value = cmd;
    inputEl.dispatch("keydown", { key: "Enter" });
  };

  assert(logEl.textContent.includes("IDENTIFICATION REQUIRED. ENTER LOGON:"),
    "opening console with / must prompt for logon");
  assert(collectText(findAllByClass(consoleEl, "wopr-console-bar")[0]).includes("LOGON REQUIRED"),
    "console bar must indicate logon required before authentication");

  submit("list games");
  assert(logEl.textContent.includes("IDENTIFICATION NOT RECOGNIZED BY SYSTEM.") &&
    !logEl.textContent.includes("FALKEN'S MAZE"),
    "commands must be rejected before logon");

  submit("help");
  assert(logEl.textContent.includes("HELP NOT AVAILABLE. (HINT: JOSHUA)"),
    "help before logon must give logon hint");

  submit("joshua");
  assert(logEl.textContent.includes("GREETINGS PROFESSOR FALKEN.") &&
    collectText(findAllByClass(consoleEl, "wopr-console-bar")[0]).includes("LOGON: JOSHUA"),
    "entering joshua must authenticate console");

  submit("list games");
  assert(logEl.textContent.includes("FALKEN'S MAZE") &&
    logEl.textContent.includes("GLOBAL THERMONUCLEAR WAR"),
    "list games must output the movie simulation list");

  submit("global thermonuclear war");
  assert(logEl.textContent.includes("WOULDN'T YOU PREFER A GOOD GAME OF CHESS?") &&
    logEl.textContent.includes("WINNER: NONE"),
    "global thermonuclear war must respond with movie quote");

  submit("status");
  assert(logEl.textContent.includes("PANELS:") && logEl.textContent.includes("SUMMARY:"),
    "status command must report live dashboard telemetry");

  submit("tic-tac-toe 1");
  submit("0");
  assert(logEl.textContent.includes("VALID MOVES ARE 1-9"),
    "0 during 1-player game must explain valid moves");
  submit("5");
  assert(logEl.textContent.includes("X") && logEl.textContent.includes("O"),
    "1-player tic-tac-toe must place X and WOPR reply O");
  submit("quit");
  assert(logEl.textContent.includes("GAME ABORTED."), "quit must exit active 1-player game");

  const drainConsole = () => {
    while (intervals.size > 0) {
      for (const cb of Array.from(intervals.values())) cb();
    }
  };

  intervals.clear();
  submit("tic-tac-toe 0");
  drainConsole();
  assert(logEl.textContent.includes("A STRANGE GAME.") &&
    logEl.textContent.includes("THE ONLY WINNING MOVE IS NOT TO PLAY."),
    "0-player tic-tac-toe must conclude with the movie payoff");

  submit("clear");
  submit("tic-tac-toe");
  assert(logEl.textContent.includes("ONE OR TWO PLAYERS?"), "tic-tac-toe must ask for player count");
  intervals.clear();
  submit("0");
  drainConsole();
  assert(logEl.textContent.includes("THE ONLY WINNING MOVE IS NOT TO PLAY."),
    "choosing 0 after tic-tac-toe prompt must run 0-player simulation");

  submit("clear");
  submit("tic tac toe");
  intervals.clear();
  submit("0 players");
  drainConsole();
  assert(logEl.textContent.includes("THE ONLY WINNING MOVE IS NOT TO PLAY."),
    "choosing '0 players' after 'tic tac toe' must run 0-player simulation");

  submit("logout");
  assert(logEl.textContent.includes("--CONNECTION TERMINATED--") &&
    collectText(findAllByClass(consoleEl, "wopr-console-bar")[0]).includes("LOGON REQUIRED"),
    "logout must end session and return to logon prompt");

  dispatchDoc("keydown", { key: "Escape", target: inputEl });
  assert(consoleEl.hidden, "Escape from console input must close WOPR console");

  for (const ch of "joshua") dispatchDoc("keydown", { key: ch, target: body });
  assert(!consoleEl.hidden && logEl.textContent.includes("GREETINGS PROFESSOR FALKEN.") &&
    collectText(findAllByClass(consoleEl, "wopr-console-bar")[0]).includes("LOGON: JOSHUA"),
    "typing joshua in terminal mode must open and authenticate console");

  runHtml("sr_default", true);
  const restoredConsole = findAllByClass(body, "wopr-console").slice(-1)[0];
  const restoredLog = findAllByClass(restoredConsole, "wopr-console-log")[0];
  const restoredInput = findAllByClass(restoredConsole, "wopr-console-input")[0];
  assert(document.activeElement === restoredInput, "refresh must restore console input focus");
  dispatchDoc("keydown", { key: "1", target: document.activeElement });
  assert(dash.children.length === 4, "console game moves after refresh must not maximise panels");
  assert(!restoredConsole.hidden && restoredLog.textContent.includes("GREETINGS PROFESSOR FALKEN.") &&
    collectText(findAllByClass(restoredConsole, "wopr-console-bar")[0]).includes("LOGON: JOSHUA"),
    "open authenticated WOPR console must survive reload in terminal mode");

  themeButton.onclick();
  assert(restoredConsole.hidden, "leaving terminal mode must hide WOPR console");

  globalThis.setInterval = origSetInterval;
  globalThis.clearInterval = origClearInterval;
}
