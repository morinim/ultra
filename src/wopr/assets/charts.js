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

function baseGrid(extra = {}) {
  return Object.assign({ left: 52, right: 20, top: 32, bottom: 42, containLabel: true }, extra);
}

function splitAxis(extra = {}) {
  return Object.assign({ type: "value", splitLine: { lineStyle: { color: "#273241" } } }, extra);
}

function chartTitle(text) {
  return { text, left: "center", textStyle: { color: "#cfd8e3", fontSize: 13 } };
}

function rangeRenderer({ color, horizontal = false, cap = 0, lineWidth = 2, capWidth = lineWidth, opacity }) {
  return (_params, api) => {
    const position = api.value(0), lo = api.value(1), hi = api.value(2);
    const pLo = api.coord(horizontal ? [lo, position] : [position, lo]);
    const pHi = api.coord(horizontal ? [hi, position] : [position, hi]);
    const line = (a, b, width) => ({
      type: "line",
      shape: { x1: a[0], y1: a[1], x2: b[0], y2: b[1] },
      style: { stroke: color, lineWidth: width, ...(opacity === undefined ? {} : { opacity }) }
    });
    const stem = line(pLo, pHi, lineWidth);
    if (!cap) return stem;
    const endCap = (p) => line(
      [p[0] - (horizontal ? 0 : cap), p[1] - (horizontal ? cap : 0)],
      [p[0] + (horizontal ? 0 : cap), p[1] + (horizontal ? cap : 0)], capWidth
    );
    return { type: "group", children: [stem, endCap(pLo), endCap(pHi)] };
  };
}
