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

(() => {
  const {
    data, state, saveState, disposeCharts, initChart, h,
    makeCheckbox, primaryColor, barColor, primaryFill,
    renderAll, start
  } = createDashboard({
    storagePrefix: "wopr-monitor:",
    initState: (d, s) => ({
      window: s.window !== undefined ? Number(s.window) : d.window,
      run: s.run !== undefined ? s.run : null,
      dynTab: s.dynTab || null,
      showBest: s.showBest !== undefined ? s.showBest : true,
      showLongest: s.showLongest !== undefined ? s.showLongest : true,
      bestIdx: s.bestIdx || {}
    }),
    serializeState: (s) => ({
      window: s.window,
      run: s.run,
      dynTab: s.dynTab,
      showBest: s.showBest,
      showLongest: s.showLongest,
      bestIdx: s.bestIdx
    }),
    appendControls: (controls) => {
      const total = getTotalRuns();
      if (total > 0) {
        const picker = h("label", { className: "run-picker" });
        picker.appendChild(document.createTextNode("run:"));
        const prevBtn = h("button", { type: "button", className: "run-prev" }, "<");
        const runSel = h("select", { className: "run-select" });
        runSel.appendChild(h("option", { value: "latest" }, `Latest (${total - 1})`));
        for (let r = 0; r < total; ++r) {
          runSel.appendChild(h("option", { value: String(r) }, `Run ${r}`));
        }
        const nextBtn = h("button", { type: "button", className: "run-next" }, ">");

        const syncPicker = () => {
          const idx = selectedRunIndex();
          runSel.value = state.run === null ? "latest" : String(idx);
          prevBtn.disabled = idx <= 0;
          nextBtn.disabled = idx < 0 || idx + 1 >= total;
        };

        prevBtn.addEventListener("click", () => {
          state.run = Math.max(0, selectedRunIndex() - 1);
          syncPicker();
          renderAll();
        });
        nextBtn.addEventListener("click", () => {
          const next = selectedRunIndex() + 1;
          state.run = next >= total - 1 ? null : next;
          syncPicker();
          renderAll();
        });
        runSel.addEventListener("change", () => {
          state.run = runSel.value === "latest" ? null : Number(runSel.value);
          syncPicker();
          renderAll();
        });

        syncPicker();
        picker.appendChild(prevBtn);
        picker.appendChild(runSel);
        picker.appendChild(nextBtn);
        controls.appendChild(picker);
      }

      const winLbl = h("label");
      winLbl.appendChild(document.createTextNode("window:"));
      const winInput = h("input", { type: "number", min: "0", max: "100000", value: String(state.window) });
      winInput.style.width = "82px";
      winInput.addEventListener("change", () => {
        state.window = Math.max(0, Number(winInput.value) || 0);
        renderAll();
      });
      winLbl.appendChild(winInput);
      controls.appendChild(winLbl);
    },
    renderHeader: () => {
      const subtitle = document.getElementById("subtitle");
      const total = getTotalRuns();
      const parts = ["Monitor"];
      if (total > 0) {
        const idx = selectedRunIndex();
        parts.push(total > 1 ? `Run ${idx} (${total} runs)` : `Run ${idx}`);
      }
      if (data.live && data.refresh_seconds > 0) {
        parts.push(`refreshing every ${data.refresh_seconds}s`);
      }
      subtitle.textContent = parts.join(" · ");
    },
    getCipherState: () => {
      if (!data.live) return { active: false, progress: 0 };
      const total = getTotalRuns();
      let steps = 0;
      for (let r = 0; r < total; ++r) {
        const { dr, pr, lr, hasDyn, hasPop, hasLay } = runData(r);
        const dynSteps = hasDyn ? Math.max(dr.xs.length, (Number(dr.xs[dr.xs.length - 1]) || 0) + 1) : 0;
        const popSteps = hasPop ? (Number(pr.generation) || 0) + 1 : 0;
        const laySteps = hasLay ? (Number(lr.generation) || 0) + 1 : 0;
        steps += Math.max(dynSteps, popSteps, laySteps);
      }
      return {
        active: true,
        progress: steps > 0 ? Math.min(0.95, steps / (steps + 20)) : 0
      };
    },
    getPanels: (d) => [
      { key: "dynamic", title: "DYNAMICS", label: "Dynamic", available: d.has_dynamic, render: renderDynamic },
      { key: "population", title: "POPULATION", label: "Population", available: d.has_population, render: renderPopulation },
      { key: "layers_fit", title: "FITNESS BY LAYER", label: "Layers fit.", available: d.has_layers, render: renderLayersFit },
      { key: "layers_age", title: "AGE BY LAYER", label: "Layers age", available: d.has_layers, render: renderLayersAge }
    ]
  });

  function runData(run) {
    const dr = (data.dynamic_runs || [])[run];
    const pr = (data.population_runs || [])[run];
    const lr = (data.layers_runs || [])[run];
    return {
      dr,
      pr,
      lr,
      hasDyn: Boolean(dr && dr.xs && dr.xs.length),
      hasPop: Boolean(pr && pr.fit && pr.fit.length),
      hasLay: Boolean(lr && ((lr.heatmap && lr.heatmap.length) || (lr.age_mean && lr.age_mean.length)))
    };
  }

  function hasRunData(run) {
    const { hasDyn, hasPop, hasLay } = runData(run);
    return hasDyn || hasPop || hasLay;
  }

  function getTotalRuns() {
    let n = Math.max(
      (data.dynamic_runs || []).length,
      (data.population_runs || []).length,
      (data.layers_runs || []).length
    );
    while (n > 0 && !hasRunData(n - 1)) --n;
    return n;
  }

  function selectedRunIndex() {
    const total = getTotalRuns();
    if (!total) return -1;
    if (state.run === null || state.run === undefined) return total - 1;
    return Math.min(total - 1, Math.max(0, Number(state.run)));
  }

  function sliceWindow(arr) {
    if (!state.window || state.window <= 0 || arr.length <= state.window) return arr;
    return arr.slice(arr.length - state.window);
  }

  function makeTabbedView(container, tabSpecs, renderBody) {
    let activeTab = state.dynTab || tabSpecs[0][0];

    const tabs = h("div", { className: "tabs" });
    const content = h("div");
    const tabCharts = [];

    function drawTab() {
      disposeCharts(tabCharts);
      content.innerHTML = "";
      renderBody(activeTab, content, tabCharts, drawTab);
    }

    for (const [id, title] of tabSpecs) {
      const b = h("button", { type: "button", className: activeTab === id ? "active" : "" }, title);
      b.addEventListener("click", () => {
        activeTab = id;
        state.dynTab = id;
        for (const child of tabs.children) child.classList.remove("active");
        b.classList.add("active");
        saveState();
        drawTab();
      });
      tabs.appendChild(b);
    }

    container.appendChild(tabs);
    container.appendChild(content);
    drawTab();
  }

  function makeLineChartOption(xLabel, yLabel, series) {
    return {
      backgroundColor: "transparent",
      tooltip: { trigger: "axis" },
      legend: series.length > 1 ? { top: 4, textStyle: { color: "#cfd8e3" } } : undefined,
      grid: baseGrid({ right: 16, top: 34, bottom: 38 }),
      xAxis: splitAxis({ name: xLabel, nameLocation: "middle", nameGap: 24, scale: true }),
      yAxis: splitAxis({ name: yLabel, scale: true }),
      dataZoom: [{ type: "inside" }],
      series
    };
  }

  function makeErrorBarLineOption(xLabel, yLabel, xs, mean, sd, extraName, extraData, showExtra) {
    const errData = [];
    const meanPts = [];
    const extraPts = [];
    for (let i = 0; i < xs.length; ++i) {
      errData.push([xs[i], mean[i] - sd[i], mean[i] + sd[i]]);
      meanPts.push([xs[i], mean[i]]);
      extraPts.push([xs[i], extraData[i]]);
    }

    const series = [
      {
        name: "StdDev",
        type: "custom",
        itemStyle: { color: "#9aa8b8" },
        encode: { x: 0, y: [1, 2] },
        renderItem: rangeRenderer({ color: "#9aa8b8", lineWidth: 1, opacity: 0.7 }),
        data: errData,
        silent: true
      },
      {
        name: "Mean",
        type: "line",
        showSymbol: xs.length <= 200,
        symbol: "rect",
        symbolSize: 5,
        itemStyle: { color: primaryColor() },
        lineStyle: { color: primaryColor(), width: 2 },
        data: meanPts
      }
    ];

    if (showExtra) {
      series.push({
        name: extraName,
        type: "line",
        showSymbol: false,
        itemStyle: { color: "#66e666" },
        lineStyle: { color: "#66e666", width: 2 },
        data: extraPts
      });
    }

    return makeLineChartOption(xLabel, yLabel, series);
  }

  const dynamicErrorTabs = {
    fitness: {
      yLabel: "Fit",
      meanKey: "fit_mean",
      sdKey: "fit_std_dev",
      extraKey: "fit_best",
      extraLabel: "Best",
      stateKey: "showBest",
      showPrograms: true
    },
    length: {
      yLabel: "Length",
      meanKey: "len_mean",
      sdKey: "len_std_dev",
      extraKey: "len_max",
      extraLabel: "Longest",
      stateKey: "showLongest",
      showPrograms: false
    }
  };

  function renderDynamic(container) {
    const run = selectedRunIndex();
    const dr = (data.dynamic_runs || [])[run];
    if (!dr || !dr.xs || !dr.xs.length) {
      container.appendChild(h("div", { className: "note" }, "No dynamics data for this run."));
      return;
    }

    makeTabbedView(
      container,
      [
        ["fitness", "Fitness dynamic"],
        ["length", "Length dynamic"],
        ["crossover", "Crossover dynamics"],
        ["entropy", "Fitness entropy"]
      ],
      (activeTab, content, tabCharts, drawTab) => {
        const xs = sliceWindow(dr.xs);
        const spec = dynamicErrorTabs[activeTab];

        if (spec) {
          const bar = h("div", { className: "toolbar" });
          if (spec.showPrograms && dr.best_prg && dr.best_prg.length) {
            const sel = h("select");
            for (let k = dr.best_prg.length - 1; k >= 0; --k) {
              sel.appendChild(h("option", { value: k }, dr.best_prg[k]));
            }
            const defIdx = dr.best_prg.length - 1;
            const curIdx = state.bestIdx[run] !== undefined
              ? Math.min(defIdx, Math.max(0, state.bestIdx[run])) : defIdx;
            sel.value = String(curIdx);
            sel.addEventListener("change", () => {
              state.bestIdx[run] = Number(sel.value);
              saveState();
            });
            bar.appendChild(h("span", { className: "note" }, "Best programs:"));
            bar.appendChild(sel);
          }

          bar.appendChild(makeCheckbox(spec.extraLabel, state[spec.stateKey], (checked) => {
            state[spec.stateKey] = checked;
            saveState();
            drawTab();
          }));
          content.appendChild(bar);

          const box = h("div", { className: "chart-box" });
          content.appendChild(box);
          initChart(box, tabCharts).setOption(makeErrorBarLineOption(
            "Generation", spec.yLabel, xs,
            sliceWindow(dr[spec.meanKey]), sliceWindow(dr[spec.sdKey]),
            spec.extraLabel, sliceWindow(dr[spec.extraKey]), state[spec.stateKey]
          ));
        } else if (activeTab === "crossover") {
          const box = h("div", { className: "chart-box" });
          content.appendChild(box);
          const series = [];
          for (const [ct, nums] of Object.entries(dr.crossover_types || {})) {
            const sliced = sliceWindow(nums);
            const pts = xs.map((x, idx) => [x, sliced[idx]]);
            series.push({ name: ct, type: "line", showSymbol: false, data: pts });
          }
          initChart(box, tabCharts).setOption(
            makeLineChartOption("Generation", "Crossover spreading", series));
        } else {
          const box = h("div", { className: "chart-box" });
          content.appendChild(box);
          const ys = sliceWindow(dr.fit_entropy || []);
          const pts = xs.map((x, idx) => [x, ys[idx]]);
          initChart(box, tabCharts).setOption(
            makeLineChartOption("Generation", "Entropy", [{
              name: "Entropy",
              type: "line",
              showSymbol: false,
              itemStyle: { color: primaryColor() },
              areaStyle: { color: primaryFill(0.25) },
              data: pts
            }]));
        }
      }
    );
  }

  function renderSingleRun(container, runs, hasData, emptyMsg, makeOption) {
    const run = selectedRunIndex();
    const item = (runs || [])[run];
    if (!item || !hasData(item)) {
      container.appendChild(h("div", { className: "note" }, emptyMsg));
      return;
    }

    const box = h("div", { className: "chart-box" });
    container.appendChild(box);
    initChart(box).setOption(makeOption(item));
  }

  function renderPopulation(container) {
    renderSingleRun(
      container,
      data.population_runs,
      (pr) => pr.fit && pr.fit.length,
      "No population data for this run.",
      (pr) => ({
        backgroundColor: "transparent",
        title: chartTitle("Generation " + pr.generation),
        tooltip: { trigger: "axis" },
        grid: baseGrid({ right: 16, top: 36, bottom: 38 }),
        xAxis: splitAxis({ name: "Fitness", nameLocation: "middle", nameGap: 24, scale: true }),
        yAxis: splitAxis({ name: "Individuals", min: 0 }),
        series: [{ type: "bar", itemStyle: { color: barColor() }, data: pr.fit.map((f, idx) => [f, pr.obs[idx]]) }]
      })
    );
  }

  function renderLayerRun(container, hasData, makeOption) {
    renderSingleRun(container, data.layers_runs, hasData, "No layer data for this run.", makeOption);
  }

  function renderLayersFit(container) {
    renderLayerRun(
      container,
      (lr) => lr.heatmap && lr.heatmap.length && lr.rows && lr.cols,
      (lr) => {
        const xLabels = [];
        for (let c = 0; c < lr.cols; ++c) {
          if (c === 0) xLabels.push("1");
          else if (c + 1 === lr.cols) xLabels.push(String(lr.ind_max));
          else xLabels.push("");
        }
        const yLabels = [];
        for (let r = 0; r < lr.rows; ++r) yLabels.push("L" + r);

        const heatData = [];
        for (let r = 0; r < lr.rows; ++r) {
          for (let c = 0; c < lr.cols; ++c) {
            heatData.push([c, r, lr.heatmap[r * lr.cols + c]]);
          }
        }

        const vMin = lr.fit_min;
        const vMax = lr.fit_max > lr.fit_min ? lr.fit_max : lr.fit_min + 1e-9;

        return {
          backgroundColor: "transparent",
          title: chartTitle("Fitness by layer - Generation " + lr.generation),
          tooltip: {
            position: "top",
            formatter(p) {
              return `L${p.value[1]}: ${Number(p.value[2]).toPrecision(5)}`;
            }
          },
          grid: baseGrid({ left: 48, right: 86, top: 36, bottom: 28 }),
          xAxis: { type: "category", data: xLabels, axisTick: { show: false } },
          yAxis: { type: "category", inverse: true, data: yLabels, axisTick: { show: false } },
          visualMap: {
            min: vMin,
            max: vMax,
            calculable: true,
            orient: "vertical",
            right: 8,
            top: "center",
            inRange: { color: ["#1a0000", "#8b0000", "#e64800", "#ffae00", "#ffffcc"] },
            textStyle: { color: "#cfd8e3" }
          },
          series: [{ type: "heatmap", data: heatData }]
        };
      }
    );
  }

  function renderLayersAge(container) {
    renderLayerRun(
      container,
      (lr) => lr.age_mean && lr.age_mean.length,
      (lr) => {
        const errData = [];
        const meanPts = [];
        const markLines = [];
        for (let layer = 0; layer < lr.age_mean.length; ++layer) {
          errData.push([layer, lr.age_min[layer], lr.age_max[layer]]);
          meanPts.push([lr.age_mean[layer], layer]);
          if (lr.age_sup[layer]) {
            markLines.push({
              xAxis: lr.age_sup[layer],
              label: { formatter: `L${layer} <${lr.age_sup[layer]}`, color: "#ffd43b" }
            });
          }
        }

        return {
          backgroundColor: "transparent",
          title: chartTitle("Age by layer - Generation " + lr.generation),
          tooltip: {
            trigger: "item",
            formatter(p) {
              const layer = p.seriesType === "scatter" ? p.value[1] : p.value[0];
              return `Layer ${layer}<br>Mean: ${lr.age_mean[layer].toFixed(2)}<br>Range: [${lr.age_min[layer]}, ${lr.age_max[layer]}]`;
            }
          },
          grid: baseGrid({ top: 36, bottom: 38 }),
          xAxis: splitAxis({ name: "Age", nameLocation: "middle", nameGap: 24, scale: true }),
          yAxis: splitAxis({ name: "Layer", minInterval: 1 }),
          series: [
            {
              name: "Age range",
              type: "custom",
              encode: { x: [1, 2], y: 0 },
              renderItem: rangeRenderer({ color: primaryColor(), horizontal: true, cap: 6, lineWidth: 3, capWidth: 2 }),
              data: errData,
              markLine: markLines.length ? { symbol: "none", lineStyle: { color: "#ffd43b", type: "dashed" }, data: markLines } : undefined
            },
            {
              name: "Mean age",
              type: "scatter",
              symbolSize: 8,
              itemStyle: { color: "#ff9f43" },
              data: meanPts
            }
          ]
        };
      }
    );
  }

  start();
})();
