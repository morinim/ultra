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

function computeSensitivity(d, { metric: requestedMetric = "acc", showRef = true } = {}) {
  const thresholds = { acc: d.threshold_accuracy, r2: d.threshold_r2, fit: d.threshold_fitness };
  const metrics = Object.keys(thresholds).filter((key) => Number.isFinite(thresholds[key]));
  if (!metrics.length) {
    return {
      available: false,
      reason: "No configured threshold is available for this dataset.",
      metrics: [],
      metric: null,
      other: null,
      configured: null,
      otherConfigured: null,
      min: null,
      max: null,
      thresholds: [],
      unavailable: [],
      curves: []
    };
  }

  const metric = metrics.includes(requestedMetric) ? requestedMetric : metrics[0];
  const scale = metric === "acc" ? 100 : 1;
  const configured = thresholds[metric] * scale;
  const other = metrics.find((key) => key !== metric);
  const otherConfigured = Number.isFinite(thresholds[other])
    ? thresholds[other] * (other === "acc" ? 100 : 1)
    : null;

  const sides = [["Current", d.current]];
  if (showRef) sides.push(["Reference", d.reference]);

  const unavailable = [];
  const rawCurves = [];
  for (const [name, side] of sides) {
    const measurements = (side && side.run_measurements) || [];
    const complete = Boolean(
      side && side.runs > 0 && measurements.length === side.runs &&
      measurements.every((m) => metrics.every((key) =>
        Number.isFinite(m[key]) || (key === "r2" && m.r2 === null)))
    );
    if (!complete) {
      unavailable.push({
        name,
        reason: !side || side.runs === 0
          ? (name === "Reference" ? "no reference." : "awaiting results.")
          : "sensitivity requires complete per-run measurements."
      });
      continue;
    }

    const values = measurements
      .filter((m) => metrics.every((key) => Number.isFinite(m[key]) &&
        (key === metric || m[key] >= thresholds[key])))
      .map((m) => m[metric] * scale)
      .sort((a, b) => a - b);

    // Lower bound retains runs exactly equal to the selected threshold.
    const countAt = (threshold) => {
      let lo = 0;
      let hi = values.length;
      while (lo < hi) {
        const mid = Math.floor((lo + hi) / 2);
        if (values[mid] < threshold) lo = mid + 1;
        else hi = mid;
      }
      return values.length - lo;
    };
    const rateAt = (threshold) => 100 * countAt(threshold) / side.runs;
    rawCurves.push({ name, runs: side.runs, values, countAt, rateAt });
  }

  if (!rawCurves.length) {
    return {
      available: false,
      reason: null,
      metrics,
      metric,
      other,
      configured,
      otherConfigured,
      min: null,
      max: null,
      thresholds: [],
      unavailable,
      curves: []
    };
  }

  const allValues = rawCurves.flatMap((c) => c.values).concat(configured);
  const lo = allValues.reduce((a, b) => Math.min(a, b));
  const hi = allValues.reduce((a, b) => Math.max(a, b));
  const padding = (hi - lo || Math.abs(configured) || 1) * 0.05;
  const min = metric === "acc" ? Math.max(0, lo - padding) : lo - padding;
  const upper = metric === "acc" ? 100 : metric === "r2" ? 1 : Infinity;
  const max = Math.min(upper, hi + padding);
  const thresholdsToPlot = Array.from(new Set([min, ...allValues, max])).sort((a, b) => a - b);

  const curves = rawCurves.map((c) => ({
    name: c.name,
    runs: c.runs,
    points: thresholdsToPlot.map((t) => [t, c.rateAt(t)]),
    configuredCount: c.countAt(configured),
    configuredRate: c.rateAt(configured),
    countAt: c.countAt,
    rateAt: c.rateAt
  }));

  return {
    available: true,
    reason: null,
    metrics,
    metric,
    other,
    configured,
    otherConfigured,
    min,
    max,
    thresholds: thresholdsToPlot,
    unavailable,
    curves
  };
}

(() => {
  const {
    data, state, initChart, h, makeCheckbox, makeCodeBlock,
    primaryColor, barColor, isTerminal, renderAll, start
  } = createDashboard({
    storagePrefix: "wopr-results:",
    initState: (d, s) => ({
      fitness: s.fitness === true,
      showRef: s.showRef !== undefined ? s.showRef : d.references_available,
      sensitivityDataset: s.sensitivityDataset ?? null,
      sensitivityMetric: s.sensitivityMetric || "acc"
    }),
    serializeState: (s) => ({
      fitness: s.fitness,
      showRef: s.showRef, sensitivityDataset: s.sensitivityDataset,
      sensitivityMetric: s.sensitivityMetric
    }),
    appendControls: (controls) => {
      const metric = h("select", { "aria-label": "Chart metric" });
      metric.appendChild(h("option", { value: "performance" }, "Predictive performance"));
      metric.appendChild(h("option", { value: "fitness" }, "Fitness"));
      metric.value = state.fitness ? "fitness" : "performance";
      metric.addEventListener("change", () => {
        state.fitness = metric.value === "fitness";
        renderAll();
      });
      controls.appendChild(metric);
      if (!data.references_available) return;
      controls.appendChild(makeCheckbox("reference values", state.showRef, (checked) => {
        state.showRef = checked;
        renderAll();
      }));
    },
    renderHeader: () => {
      const subtitle = document.getElementById("subtitle");
      const list = data.datasets || [];
      let running = 0;
      let queued = 0;
      let failed = 0;
      let regressions = 0;
      let doneRuns = 0;
      let totalRuns = 0;

      for (const d of list) {
        if (d.status === "Running") ++running;
        else if (d.status === "Queued") ++queued;
        else if (d.status === "Failed") ++failed;

        if (d.capacity_runs > 0) {
          totalRuns += d.capacity_runs;
          doneRuns += Math.min(d.current.runs || 0, d.capacity_runs);
        }

        if (regressionLevel(d)) ++regressions;
      }

      const parts = [`${list.length} datasets`];
      if (totalRuns > 0 && (running > 0 || queued > 0)) parts.push(`${doneRuns}/${totalRuns} runs`);
      if (running > 0) parts.push(`${running} running`);
      if (queued > 0) parts.push(`${queued} queued`);

      subtitle.innerHTML = "";
      subtitle.appendChild(document.createTextNode(parts.join(" · ")));
      if (failed > 0) {
        subtitle.appendChild(h("span", { className: "hdr-alert hdr-alert-failed" }, `${failed} FAILED`));
      }
      if (regressions > 0) {
        subtitle.appendChild(h("span", { className: "hdr-alert hdr-alert-warn" },
          `${regressions} REGRESSION${regressions > 1 ? "S" : ""}`));
      }
    },
    getCipherState: () => {
      const list = data.datasets || [];
      const active = Boolean(data.live) &&
        list.some((d) => d.status === "Running");
      if (!active) return { active: false, progress: 0 };

      let total = 0;
      let done = 0;
      for (const d of list) {
        const cap = Math.max(d.capacity_runs || 1, 1);
        total += cap;
        const terminal = d.status === "Finished" || d.status === "Failed" || d.status === "Cancelled";
        done += terminal ? cap : Math.min(d.current && d.current.runs ? d.current.runs : 0, cap);
      }
      return { active: true, progress: total > 0 ? done / total : 0 };
    },
    getPanels: (d) => [
      { key: "runs", title: "RUNS", label: "runs", render: renderRuns },
      {
        key: "metric",
        title: d.show_success_rate ? "SUCCESS RATE" : "TIME PER RUN",
        label: d.show_success_rate ? "success rate" : "time per run",
        render: d.show_success_rate ? renderSuccessRate : renderTimePerRun
      },
      { key: "fad", label: "across datasets", render: renderAcrossDatasets,
        get title() { return state.fitness ? "FITNESS ACROSS DATASETS" : "PREDICTIVE PERFORMANCE"; } },
      { key: "elite", title: "ELITE RUNS", label: "elite", render: renderElite },
      { key: "details", label: "best programs", standalone: true }
    ],
    afterRender: () => { renderSensitivity(); renderDetails(); }
  });

  const dsList = data.datasets || [];
  const labels = dsList.map((d) => d.name);

  function escapeHtml(s) {
    return String(s)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;")
      .replace(/'/g, "&#39;");
  }

  function fmtNum(v, digits = 3) {
    if (v === null || !Number.isFinite(v)) return "N/A";
    if (Math.abs(v) >= 1000 || (Math.abs(v) > 0 && Math.abs(v) < 0.001)) {
      return v.toExponential(2);
    }
    return Number(v.toFixed(digits)).toString();
  }

  const metricNames = { fit: "Fitness", acc: "Accuracy (%)", r2: "R²" };

  function fmtScore(key, value) {
    if (key !== "r2" || value < 0.99 || value >= 1) return fmtNum(value);
    if (1 - value < 1e-6) return `1−${(1 - value).toExponential(2)}`;
    return fmtNum(value, 6);
  }

  function valueOfRun(run, key) {
    if (!Number.isFinite(run[key])) return null;
    return key === "acc" ? run.acc * 100 : run[key];
  }

  function scoreLabel(run) {
    if (!run) return "";
    if (Number.isFinite(run.acc)) return `${(run.acc * 100).toFixed(2)}%`;
    if (Number.isFinite(run.r2)) return `R² ${fmtScore("r2", run.r2)}`;
    return run.r2 === null ? "R² −∞" : "";
  }

  function performance(side) {
    const runs = side.run_measurements;
    if (!side.runs || runs.length !== side.runs) return null;
    const key = runs.every((r) => Number.isFinite(r.acc)) ? "acc" : "r2";
    if (key === "r2" && !runs.every((r) => Number.isFinite(r.r2) || r.r2 === null)) return null;

    // Keep failed predictions out of descriptive statistics, but count them.
    const values = runs.map((r) => valueOfRun(r, key)).filter(Number.isFinite)
      .sort((a, b) => a - b);
    const n = values.length;
    if (!n) return { key, mean: null, sd: null, best: null, failed: side.runs };
    const mean = values.reduce((m, v, i) => m + (v - m) / (i + 1), 0);
    // Avoid squaring potentially large negative R² values directly.
    const scale = Math.sqrt(n);
    const sd = values.reduce((s, v) => Math.hypot(s, (v - mean) / scale), 0);
    const quantile = (p) => {
      const i = (n - 1) * p;
      const lo = values[Math.floor(i)];
      return lo + (values[Math.ceil(i)] - lo) * (i % 1);
    };
    return { key, mean, sd, min: values[0], best: values[n - 1], failed: side.runs - n,
      negative: values.filter((v) => v < 0).length,
      median: quantile(0.5), q1: quantile(0.25), q3: quantile(0.75) };
  }

  const scores = new Map();
  for (const d of dsList) {
    scores.set(d.current, performance(d.current));
    scores.set(d.reference, performance(d.reference));
  }

  function chartMetric(d) {
    if (state.fitness) return "fit";
    const sides = state.showRef ? [d.current, d.reference] : [d.current];
    const keys = sides.filter((s) => s.runs).map((s) => scores.get(s)?.key);
    return keys[0] && keys.every((k) => k === keys[0]) ? keys[0] : "fit";
  }

  function chartStats(side, key) {
    if (key === "fit") return { mean: side.fit_mean, sd: side.fit_std_dev, best: side.fit_best };
    return scores.get(side) || { mean: null, sd: null, best: null };
  }

  function regressionLevel(d) {
    const key = chartMetric(d);
    const cur = chartStats(d.current, key);
    const ref = chartStats(d.reference, key);
    if (!state.showRef || ref.best === null) return "";
    if (cur.failed === d.current.runs && cur.failed) return "warn-strong";
    if (cur.best === null || cur.best >= ref.best) return "";
    return cur.mean !== null && ref.mean !== null && cur.mean < ref.mean
      ? "warn-strong" : "warn-mild";
  }

  function makeBarSeries(currentData, refData, extra = {}) {
    const series = [Object.assign({
      name: "Current",
      type: "bar",
      itemStyle: { color: barColor() },
      barMaxWidth: 28,
      data: currentData
    }, extra)];

    if (state.showRef) {
      series.push(Object.assign({
        name: "Reference",
        type: "bar",
        itemStyle: { color: "#ff9f43" },
        barMaxWidth: 28,
        data: refData
      }, extra));
    }

    return series;
  }

  function makeDatasetBarOption({ grid, xAxis, yAxis, tooltipHtml, series }) {
    const n = dsList.length;
    return {
      backgroundColor: "transparent",
      tooltip: {
        trigger: "axis",
        axisPointer: { type: "shadow" },
        formatter(params) { return tooltipHtml(params[0].dataIndex); }
      },
      legend: { show: state.showRef, top: 4, textStyle: { color: "#cfd8e3" } },
      grid: grid || baseGrid({ bottom: n > 6 ? 64 : 36 }),
      xAxis: xAxis || {
        type: "category",
        data: labels,
        axisLabel: { color: "#cfd8e3", rotate: n > 6 ? 30 : 0 }
      },
      yAxis: Array.isArray(yAxis) ? yAxis : splitAxis(yAxis),
      series
    };
  }

  function renderRuns(container) {
    const box = h("div", { className: "chart-box" });
    container.appendChild(box);
    const n = dsList.length;
    if (!n) return;
    if (isTerminal()) {
      renderMissileRuns(box);
      return;
    }

    const curRuns = dsList.map((d) => d.current.runs);
    const refRuns = dsList.map((d) => d.reference.runs);
    const maxY = Math.max(
      0,
      ...dsList.map((d) => Math.max(d.capacity_runs, d.current.runs, state.showRef ? d.reference.runs : 0))
    ) + 1;
    const series = makeBarSeries(curRuns, refRuns);

    const targets = [];
    for (let i = 0; i < n; ++i) {
      if (dsList[i].capacity_runs > 1) targets.push([i, dsList[i].capacity_runs]);
    }
    if (targets.length) {
      series.push({
        name: "Target runs",
        type: "custom",
        itemStyle: { color: "#ff6666" },
        renderItem(_params, api) {
          const idx = api.value(0);
          const cap = api.value(1);
          const pt = api.coord([idx, cap]);
          const span = api.size([1, 0])[0] * 0.6;
          return {
            type: "line",
            shape: {
              x1: pt[0] - span / 2,
              y1: pt[1],
              x2: state.showRef ? pt[0] : pt[0] + span / 2,
              y2: pt[1]
            },
            style: { stroke: "#ff6666", lineWidth: 2.5 }
          };
        },
        data: targets,
        z: 10
      });
    }

    initChart(box).setOption(makeDatasetBarOption({
      yAxis: { name: "Runs", min: 0, max: maxY },
      tooltipHtml(i) {
        const d = dsList[i];
        const lines = [
          escapeHtml(d.name),
          `Current: ${d.current.runs} / ${d.capacity_runs} runs`
        ];
        if (state.showRef) lines.push(`Reference: ${d.reference.runs} runs`);
        return lines.join("<br>");
      },
      series
    }));
  }

  function renderMissileRuns(box) {
    box.style.minHeight = `${Math.max(310, dsList.length * 76 + 40)}px`;
    initChart(box).setOption({
      backgroundColor: "transparent",
      animation: false,
      grid: baseGrid({ left: 100, right: 12, top: 20, bottom: 20 }),
      tooltip: {
        trigger: "item",
        formatter(params) {
          const d = dsList[params.dataIndex];
          const lines = [escapeHtml(d.name),
            `Current: ${d.current.runs} / ${d.capacity_runs} runs`, escapeHtml(d.status)];
          if (state.showRef) lines.push(`Reference: ${d.reference.runs} runs`);
          return lines.join("<br>");
        }
      },
      xAxis: { type: "value", min: 0, max: 1, show: false },
      yAxis: {
        type: "category", data: labels, inverse: true, position: "right",
        axisLine: { show: false }, axisTick: { show: false },
        axisLabel: { color: "#cfd8e3", width: 100, overflow: "truncate" }
      },
      series: [{
        name: "Run trajectories",
        type: "custom",
        itemStyle: { color: barColor() },
        encode: { x: 0, y: 1 },
        data: dsList.map((d, i) => [
          d.capacity_runs > 0 ? Math.max(0, Math.min(1, d.current.runs / d.capacity_runs)) : 0, i
        ]),
        renderItem(_params, api) {
          const progress = api.value(0);
          const index = api.value(1);
          const d = dsList[index];
          const origin = api.coord([0, index]);
          const target = api.coord([1, index]);
          const height = Math.min(48, Math.abs(api.size([0, 1])[1]) * 0.65);
          const point = (t) => [
            origin[0] + (target[0] - origin[0]) * t,
            origin[1] + height / 2 - 4 * height * t * (1 - t)
          ];
          const path = (end) => Array.from({ length: 65 }, (_, i) => point(end * i / 64));
          const tip = point(progress);
          const angle = Math.atan2(-4 * height * (1 - 2 * progress), target[0] - origin[0]);
          const missilePoint = (x, y) => [
            tip[0] + x * Math.cos(angle) - y * Math.sin(angle),
            tip[1] + x * Math.sin(angle) + y * Math.cos(angle)
          ];
          const color = d.status === "Failed" ? "#ff6666" : barColor();
          return {
            type: "group",
            children: [
              {
                type: "polyline", shape: { points: path(1) },
                style: { stroke: color, fill: null, opacity: 0.2, lineWidth: 1, lineDash: [4, 4] }
              },
              {
                type: "polyline", shape: { points: path(progress) },
                style: { stroke: color, fill: null, lineWidth: 2, shadowColor: color, shadowBlur: 5 }
              },
              {
                type: "polygon",
                shape: { points: [missilePoint(6, 0), missilePoint(-5, -4), missilePoint(-3, 0), missilePoint(-5, 4)] },
                style: { fill: color }
              },
              {
                type: "text",
                style: {
                  x: origin[0] - 12, y: origin[1], align: "right",
                  text: `${Math.round(progress * 100)}%\n${d.current.runs}/${d.capacity_runs}`,
                  fill: color, font: "12px monospace", verticalAlign: "middle", lineHeight: 16
                }
              }
            ]
          };
        }
      }]
    });
  }

  function successRateTooltipHtml(i) {
    const d = dsList[i];
    const cur = d.current;
    const ref = d.reference;
    const lines = [escapeHtml(d.name)];
    if (!d.has_threshold) {
      lines.push("No success threshold defined");
      return lines.join("<br>");
    }
    lines.push(cur.runs
      ? `Current: ${cur.success_rate.toFixed(1)}% (${cur.runs} completed runs)`
      : "Current: awaiting results");
    if (state.showRef) {
      lines.push(ref.runs
        ? `Reference: ${ref.success_rate.toFixed(1)}% (${ref.runs} completed runs)`
        : "Reference: no reference");
      if (cur.runs && ref.runs) {
        const diff = cur.success_rate - ref.success_rate;
        lines.push(`Difference: ${diff >= 0 ? "+" : ""}${diff.toFixed(1)} percentage points`);
      }
    }
    return lines.join("<br>");
  }

  function renderSuccessRate(container) {
    if (!dsList.length) {
      container.appendChild(h("div", { className: "chart-box" }));
      return;
    }
    const controls = h("label", { className: "note" }, "Threshold sensitivity: ");
    const select = h("select", { "aria-label": "Dataset for threshold sensitivity" });
    select.appendChild(h("option", { value: "" }, "Select a dataset (or click a bar)"));
    dsList.forEach((d, i) => select.appendChild(h("option", { value: i }, d.name)));
    const selected = dsList.findIndex((d) => d.name === state.sensitivityDataset);
    select.value = selected < 0 ? "" : String(selected);
    select.addEventListener("change", () => {
      selectSensitivity(select.value === "" ? null : dsList[Number(select.value)].name);
    });
    controls.appendChild(select);
    container.appendChild(controls);
    const box = h("div", { className: "chart-box" });
    container.appendChild(box);

    const currentData = dsList.map((d) => d.has_threshold && d.current.runs ? d.current.success_rate : null);
    const refData = dsList.map((d) => d.has_threshold && d.reference.runs ? d.reference.success_rate : null);

    const chart = initChart(box);
    chart.setOption(makeDatasetBarOption({
      yAxis: { name: "Success rate", min: 0, max: 100, axisLabel: { formatter: "{value}%" } },
      tooltipHtml: successRateTooltipHtml,
      series: makeBarSeries(currentData, refData)
    }));
    chart.on("click", (params) => {
      if (params.componentType !== "series") return;
      selectSensitivity(dsList[params.dataIndex].name);
    });
  }

  function selectSensitivity(name) {
    state.sensitivityDataset = name;
    renderAll();
    if (name !== null) {
      document.getElementById("sensitivity-panel")?.scrollIntoView?.({ behavior: "smooth", block: "nearest" });
    }
  }

  function renderSensitivity() {
    const d = dsList.find((entry) => entry.name === state.sensitivityDataset);
    if (!d || !data.show_success_rate || !state.visible.metric ||
        (state.maximised && state.maximised !== "metric")) return;

    const panel = h("article", { id: "sensitivity-panel", className: "panel", style: "grid-column: 1 / -1; min-height: 0;" });
    const header = h("div", { className: "panel-header" });
    header.appendChild(h("div", { className: "panel-title" }, `${d.name} — THRESHOLD SENSITIVITY`));
    const close = h("button", { type: "button" }, "Close");
    close.addEventListener("click", () => { state.sensitivityDataset = null; renderAll(); });
    header.appendChild(close);
    panel.appendChild(header);
    const body = h("div", { className: "panel-body" });
    panel.appendChild(body);
    document.getElementById("dashboard").appendChild(panel);

    const sens = computeSensitivity(d, {
      metric: state.sensitivityMetric,
      showRef: state.showRef
    });
    if (sens.reason) {
      body.appendChild(h("p", { className: "note" }, sens.reason));
      return;
    }

    const names = { acc: "Accuracy", r2: "R²", fit: "Fitness" };
    if (sens.metrics.length > 1) {
      const label = h("label", { className: "note" }, "Vary threshold: ");
      const select = h("select", { "aria-label": "Threshold criterion" });
      for (const key of sens.metrics) select.appendChild(h("option", { value: key }, names[key]));
      select.value = sens.metric;
      select.addEventListener("change", () => { state.sensitivityMetric = select.value; renderAll(); });
      label.appendChild(select);
      body.appendChild(label);
    }

    const fixed = sens.otherConfigured !== null
      ? ` ${names[sens.other]} remains ≥ ${fmtScore(sens.other, sens.otherConfigured)}${sens.other === "acc" ? "%" : ""}.`
      : "";
    body.appendChild(h("p", { className: "note" },
      `Completed runs only. Stricter thresholds are to the right.${fixed} Viewing this curve does not change the configured threshold.`));

    for (const u of sens.unavailable) {
      body.appendChild(h("p", { className: "note" }, `${u.name}: ${u.reason}`));
    }
    if (!sens.available) return;

    const box = h("div", { className: "chart-box" });
    body.appendChild(box);
    initChart(box).setOption({
      backgroundColor: "transparent",
      animation: false,
      grid: baseGrid({ bottom: 60 }),
      legend: { top: 0, textStyle: { color: "#cfd8e3" } },
      tooltip: {
        trigger: "axis",
        formatter(params) {
          const threshold = params[0].value[0];
          const unit = sens.metric === "acc" ? "% accuracy" : sens.metric === "r2" ? " R²" : " fitness";
          return [`Threshold: ${fmtScore(sens.metric, threshold)}${unit}`,
            ...sens.curves.map((c) => `${c.name}: ${c.rateAt(threshold).toFixed(1)}% (${c.countAt(threshold)} of ${c.runs} runs)`)
          ].join("<br>");
        }
      },
      xAxis: splitAxis({ name: `${names[sens.metric]} threshold${sens.metric === "acc" ? " (%)" : ""} → stricter`,
        nameLocation: "middle", nameGap: 32, min: sens.min, max: sens.max }),
      yAxis: splitAxis({ name: "Success rate", min: 0, max: 100, axisLabel: { formatter: "{value}%" } }),
      series: sens.curves.map((c, i) => {
        const color = c.name === "Reference" ? "#ff9f43" : primaryColor();
        return {
          name: c.name, type: "line", step: "start", showSymbol: false,
          lineStyle: { color, type: c.name === "Reference" ? "dashed" : "solid" },
          itemStyle: { color },
          data: c.points,
          markPoint: { symbol: "circle", symbolSize: 9,
            label: { formatter: `${c.configuredRate.toFixed(1)}%`, position: "top" },
            data: [{ coord: [sens.configured, c.configuredRate] }] },
          markLine: i === 0 ? { symbol: "none", label: { formatter: `Configured: ${fmtScore(sens.metric, sens.configured)}${sens.metric === "acc" ? "%" : ""}` },
            data: [{ xAxis: sens.configured }] } : undefined
        };
      })
    });
  }

  function timePerRunTooltipHtml(i) {
    const d = dsList[i];
    const cur = d.current;
    const ref = d.reference;
    const lines = [escapeHtml(d.name)];
    lines.push(cur.runs && cur.time_per_run !== null
      ? `Current: ${cur.time_per_run.toFixed(3)} s/run (${cur.runs} completed runs)`
      : "Current: awaiting results");
    const remaining = Math.max(d.capacity_runs, cur.runs) - cur.runs;
    lines.push(`Runs left: ${remaining}`);
    lines.push(`Estimated time remaining: ${escapeHtml(d.remaining_label)}`);
    if (state.showRef) {
      lines.push(ref.runs && ref.time_per_run !== null
        ? `Reference: ${ref.time_per_run.toFixed(3)} s/run (${ref.runs} completed runs)`
        : "Reference: no reference");
    }
    return lines.join("<br>");
  }

  function renderTimePerRun(container) {
    container.appendChild(h("div", { className: "note" }, "Remaining times update after each completed run."));
    const box = h("div", { className: "chart-box" });
    container.appendChild(box);
    if (!dsList.length) return;

    const currentData = [];
    const refData = [];
    let hasTiming = false;
    for (const d of dsList) {
      const cv = d.current.runs && d.current.time_per_run !== null ? d.current.time_per_run : null;
      const rv = state.showRef && d.reference.runs && d.reference.time_per_run !== null ? d.reference.time_per_run : null;
      if (cv !== null || rv !== null) hasTiming = true;
      currentData.push(cv);
      refData.push(rv);
    }

    initChart(box).setOption(makeDatasetBarOption({
      grid: baseGrid({ left: 100, right: 105, bottom: 32 }),
      xAxis: splitAxis({ name: "Time per run (s)", nameLocation: "middle", nameGap: 24, min: 0, max: hasTiming ? null : 1 }),
      yAxis: [
        {
          type: "category",
          inverse: true,
          data: labels,
          axisLabel: { color: "#cfd8e3" }
        },
        {
          type: "category",
          inverse: true,
          position: "right",
          data: dsList.map((d) => d.remaining_label),
          axisLine: { show: false },
          axisTick: { show: false },
          axisLabel: { color: "#8b98a7" }
        }
      ],
      tooltipHtml: timePerRunTooltipHtml,
      series: makeBarSeries(currentData, refData, { yAxisIndex: 0, barMaxWidth: 20 })
    }));
  }

  function renderErrorBarSeries(name, xVal, stats, color) {
    const { mean, sd, best, median, q1, q3 } = stats;
    if (mean === null && best === null) return [];
    const out = [];
    if (mean !== null) {
      const s = sd || 0;
      out.push({
        name,
        type: "custom",
        encode: { x: 0, y: [1, 2] },
        renderItem: rangeRenderer({ color, cap: 5 }),
        data: [[xVal, q1 ?? mean - s, q3 ?? mean + s]],
        z: 5
      });
      out.push({
        name: name + (median === undefined ? " mean" : " median"),
        type: "scatter",
        symbol: "circle",
        symbolSize: 8,
        itemStyle: { color },
        data: [[xVal, median ?? mean]],
        z: 6
      });
    }
    if (best !== null) {
      out.push({
        name: name + " best",
        type: "scatter",
        symbol: "triangle",
        symbolSize: 9,
        itemStyle: { color },
        data: [[xVal, best]],
        z: 7
      });
    }
    return out;
  }

  function invalidPredictionLabel(count) {
    return `${count} ${count === 1 ? "run" : "runs"} with invalid predictions`;
  }

  function chartCaption(d, key) {
    if (!d.current.runs && !(state.showRef && d.reference.runs)) return d.name;
    let text = d.name + " · " + metricNames[key];
    if (key === "fit" && !state.fitness) text += " (fallback)";
    const failed = scores.get(d.current)?.failed;
    const refFailed = state.showRef && scores.get(d.reference)?.failed;
    if (failed) text += ` · ${invalidPredictionLabel(failed)}`;
    if (refFailed) text += ` · reference: ${invalidPredictionLabel(refFailed)}`;
    return text;
  }

  function performanceSummary(side) {
    const score = scores.get(side);
    if (!score) return "N/A";
    if (score.best === null) return "all runs had invalid predictions";
    return `${metricNames[score.key]} · ${fmtScore(score.key, score.mean)} ± ${fmtNum(score.sd)} · best ${fmtScore(score.key, score.best)}`;
  }

  function summaryTooltip(label, side) {
    const score = scores.get(side);
    const lines = [`${label} (${side.runs} runs) · Fitness best=${fmtNum(side.fit_best)}, mean=${fmtNum(side.fit_mean)} ± ${fmtNum(side.fit_std_dev)}`];
    if (score) {
      lines.push(performanceSummary(side));
      if (score.best !== null) {
        const fmt = (v) => fmtScore(score.key, v);
        lines.push(`Median ${fmt(score.median)} · Q1–Q3 ${fmt(score.q1)} to ${fmt(score.q3)}`);
        lines.push(`Minimum ${fmt(score.min)}` +
          (score.key === "r2" ? ` · Negative R² scores: ${score.negative}` : ""));
      }
      if (score.failed && score.best !== null) lines.push(invalidPredictionLabel(score.failed));
    }
    return lines.join("<br>");
  }

  function renderAcrossDatasets(container) {
    container.appendChild(h("div", { className: "note" },
      (state.fitness ? "Circles show means and bars span ±1 standard deviation." :
        "Circles show medians and bars span the middle 50% of scores (Q1–Q3). " +
        "Dashed lines mark configured predictive thresholds. Runs with invalid predictions are excluded. " +
        "Fitness fallback shows the mean ±1 standard deviation.") +
      " Triangles mark the best score."));
    const grid = h("div", { className: "subplots" });
    container.appendChild(grid);
    const pending = [];

    for (const d of dsList) {
      const cur = d.current;
      const ref = d.reference;
      const level = regressionLevel(d);
      const card = h("div", { className: "subplot" + (level ? " " + level : "") });
      const key = chartMetric(d);
      card.appendChild(h("div", { className: "subplot-title" }, chartCaption(d, key)));
      const box = h("div", { className: "subplot-chart" });
      card.appendChild(box);
      grid.appendChild(card);

      const refX = ref.runs + (Math.abs(cur.runs - ref.runs) < 1e-9 ? 0.1 : 0);
      const minX = state.showRef && ref.runs > 0
        ? 0.95 * Math.min(cur.runs, refX) : 0;
      const maxX = state.showRef && ref.runs > 0
        ? 1.05 * Math.max(cur.runs, refX)
        : 2 * Math.max(cur.runs, 1);

      const current = chartStats(cur, key);
      const series = renderErrorBarSeries("Current", cur.runs, current, primaryColor());
      if (state.showRef) {
        const reference = chartStats(ref, key);
        series.push(...renderErrorBarSeries("Reference", refX, reference, "#ff9f43"));
      }
      if (!series.length && current.failed) {
        box.appendChild(h("div", { className: "note" }, "all runs had invalid predictions."));
        continue;
      }

      const threshold = valueOfRun({ acc: d.threshold_accuracy, r2: d.threshold_r2 }, key);
      if (threshold !== null) {
        series.push({
          name: "Success threshold",
          type: "line",
          showSymbol: false,
          lineStyle: { type: "dashed", color: "#a6adb7" },
          data: [[minX, threshold], [maxX, threshold]]
        });
      }

      pending.push([box, {
        backgroundColor: "transparent",
        tooltip: {
          trigger: "item",
          formatter() {
            const lines = [escapeHtml(d.name), summaryTooltip("Current", cur)];
            if (state.showRef) lines.push(summaryTooltip("Reference", ref));
            if (threshold !== null) lines.push(`Threshold ≥ ${fmtScore(key, threshold)}${key === "acc" ? "%" : ""}`);
            return lines.join("<br>");
          }
        },
        grid: baseGrid({ left: state.fitness ? 48 : 16, right: 16, top: 18, bottom: 28 }),
        xAxis: splitAxis({ min: minX, max: maxX }),
        yAxis: splitAxis({ scale: true }),
        series
      }]);
    }

    for (const [box, opt] of pending) initChart(box).setOption(opt);
  }

  function eliteRuns(side, key) {
    if (key === "fit") return side.run_measurements.slice(0, 10);
    return side.run_measurements.filter((r) => Number.isFinite(r[key]))
      .sort((a, b) => b[key] - a[key]).slice(0, 10);
  }

  function renderElite(container) {
    const grid = h("div", { className: "subplots" });
    container.appendChild(grid);
    const pending = [];

    for (const d of dsList) {
      const key = chartMetric(d);
      const cur = eliteRuns(d.current, key);
      const ref = state.showRef ? eliteRuns(d.reference, key) : [];
      const rankCount = Math.max(cur.length, ref.length);

      const card = h("div", { className: "subplot" });
      const titleRow = h("div", { className: "subplot-title" });
      titleRow.appendChild(h("span", {}, chartCaption(d, key)));
      if (d.status) {
        const badge = h("span", { className: "badge badge-" + d.status }, `[${d.status}]`);
        if (d.error) badge.title = d.error;
        titleRow.appendChild(badge);
      } else if (d.has_threshold && d.current.runs > 0 && d.current.success_rate === 0) {
        titleRow.appendChild(h("span", { className: "badge badge-NoHit" }, "[NO HIT]"));
      }
      card.appendChild(titleRow);
      if (d.error) {
        card.appendChild(h("div", { className: "note", style: "color: var(--failed);" }, d.error));
      }

      const box = h("div", { className: "subplot-chart" });
      card.appendChild(box);
      grid.appendChild(card);

      if (!cur.length && !ref.length) {
        box.appendChild(h("div", { className: "note" },
          d.status === "Failed" || d.current.runs ? "No elite runs recorded." : "Awaiting elite runs."));
        continue;
      }

      const ranks = [];
      const topIds = [];
      for (let k = 0; k < rankCount; ++k) {
        ranks.push(String(k + 1));
        topIds.push(k < cur.length ? String(cur[k].id) : "");
      }

      const formatEliteLine = (label, entry) => {
        const score = scoreLabel(entry);
        return `${label} (Run ${entry.id}): Fitness ${fmtNum(entry.fit)}${score ? ` · ${score}` : ""}`;
      };

      const series = [
        {
          name: "Current",
          type: "bar",
          xAxisIndex: 0,
          itemStyle: { color: barColor() },
          data: cur.map((e) => valueOfRun(e, key))
        }
      ];
      if (state.showRef) {
        series.push({
          name: "Reference",
          type: "bar",
          xAxisIndex: 0,
          itemStyle: { color: "#ff9f43", opacity: 0.7 },
          data: ref.map((e) => valueOfRun(e, key))
        });
      }

      pending.push([box, {
        backgroundColor: "transparent",
        tooltip: {
          trigger: "axis",
          axisPointer: { type: "shadow" },
          formatter(params) {
            const k = params[0].dataIndex;
            const lines = [`${escapeHtml(d.name)} - Rank ${k + 1}`];
            if (k < cur.length) {
              lines.push(formatEliteLine("Current", cur[k]));
            }
            if (k < ref.length) {
              lines.push(formatEliteLine("Reference", ref[k]));
            }
            return lines.join("<br>");
          }
        },
        grid: baseGrid({ left: 12, right: 12, top: 26, bottom: 26 }),
        xAxis: [
          { type: "category", data: ranks, axisLabel: { color: "#cfd8e3" } },
          { type: "category", position: "top", data: topIds, axisLabel: { color: "#8b98a7", fontSize: 10 }, axisTick: { show: false } }
        ],
        yAxis: splitAxis({ scale: true, boundaryGap: ["10%", "10%"] }),
        series
      }]);
    }

    for (const [box, opt] of pending) initChart(box).setOption(opt);
  }

  function renderDetails() {
    const panel = document.getElementById("details-panel");
    panel.hidden = !state.visible.details;
    if (!state.visible.details) return;

    const body = document.getElementById("details-body");
    body.innerHTML = "";

    const tbl = h("table");
    const thead = h("thead");
    const hr = h("tr");
    const headers = [
      "Dataset",
      "Status",
      "Runs",
      data.show_success_rate ? "Success rate" : "Time / run",
      "Fitness (mean ± sd)",
      "Best fitness",
      "Performance (mean ± sd and best)",
      "Best program by fitness"
    ];
    for (const label of headers) hr.appendChild(h("th", {}, label));
    thead.appendChild(hr);
    tbl.appendChild(thead);

    const tbody = h("tbody");
    for (const d of dsList) {
      const cur = d.current;
      const ref = d.reference;
      const tr = h("tr");
      tr.appendChild(h("td", {}, d.name));
      const statusText = d.status ? d.status : (cur.runs ? "Loaded" : "Pending");
      tr.appendChild(h("td", {}, statusText + (d.error ? `: ${d.error}` : "")));
      tr.appendChild(h("td", { className: "num" }, `${cur.runs} / ${d.capacity_runs}` +
        (state.showRef ? ` (ref: ${ref.runs})` : "")));

      if (data.show_success_rate) {
        const sr = d.has_threshold && cur.runs && cur.success_rate !== null
          ? cur.success_rate.toFixed(1) + "%" : "N/A";
        tr.appendChild(h("td", { className: "num" }, sr));
      } else {
        const tpr = cur.runs && cur.time_per_run !== null
          ? cur.time_per_run.toFixed(3) + " s" : d.remaining_label;
        tr.appendChild(h("td", { className: "num" }, tpr));
      }

      tr.appendChild(h("td", { className: "num" }, cur.fit_mean !== null
        ? `${fmtNum(cur.fit_mean)} ± ${fmtNum(cur.fit_std_dev)}` : "N/A"));
      tr.appendChild(h("td", { className: "num" }, fmtNum(cur.fit_best)));
      tr.appendChild(h("td", { className: "num" }, performanceSummary(cur)));

      const prgTd = h("td");
      const appendProgram = (side) => {
        const run = side.run_measurements.find((r) => r.id === side.best_run);
        const score = scoreLabel(run) || scoreLabel({ acc: side.best_accuracy, r2: side.best_r2 });
        if (score) prgTd.appendChild(h("div", { className: "note" }, score));
        prgTd.appendChild(makeCodeBlock(side.best_prg));
      };
      if (cur.best_prg) {
        appendProgram(cur);
      } else {
        prgTd.appendChild(h("span", { className: "note" }, "N/A"));
      }
      if (state.showRef && ref.best_prg) {
        prgTd.appendChild(h("div", { className: "note", style: "margin-top:6px;" }, "Reference:"));
        appendProgram(ref);
      }
      tr.appendChild(prgTd);
      tbody.appendChild(tr);
    }
    tbl.appendChild(tbody);
    body.appendChild(tbl);
  }

  start();
})();
