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

#include "html_report.h"

#include "html_assets.h"
#include "html_shell.h"

#include <cmath>
#include <string>
#include <string_view>
#include <utility>

namespace ultra::wopr
{

namespace
{

[[nodiscard]] const char *task_state_label(rs::task_state state) noexcept
{
  switch (state)
  {
  case rs::task_state::queued:    return "Queued";
  case rs::task_state::running:   return "Running";
  case rs::task_state::finished:  return "Finished";
  case rs::task_state::failed:    return "Failed";
  case rs::task_state::cancelled: return "Cancelled";
  }
  std::unreachable();
}

}  // namespace

static void append_json(std::string &out, const side_snapshot::run_entry &e)
{
  json_object obj(out);
  obj.field("id", e.id);
  obj.field("fit", e.fit);
  obj.field("acc", e.acc);
  // An absent key means unmeasured, JSON null represents a failed prediction.
  if (!std::isnan(e.r2))
    obj.field("r2", e.r2);
}

static void append_json(std::string &out, const side_snapshot &side)
{
  json_object obj(out);
  obj.field("runs", side.runs);
  obj.field("success_rate", side.success_rate);
  obj.field("time_per_run", side.time_per_run);
  obj.field("fit_best", side.fit_best);
  if (side.best_run)
    obj.field("best_run", *side.best_run);
  if (side.best_accuracy)
    obj.field("best_accuracy", *side.best_accuracy);
  if (side.best_r2)
    obj.field("best_r2", *side.best_r2);
  obj.field("fit_mean", side.fit_mean);
  obj.field("fit_std_dev", side.fit_std_dev);
  obj.field("run_measurements", side.run_measurements);
  obj.field("best_prg", side.best_prg);
}

static void append_json(std::string &out, const dataset_snapshot &ds)
{
  json_object obj(out);
  obj.field("name", ds.name);
  obj.field("capacity_runs", ds.capacity_runs);
  obj.field("has_threshold", ds.has_threshold);
  obj.field("threshold_fitness", ds.threshold_fitness);
  obj.field("threshold_accuracy", ds.threshold_accuracy);
  obj.field("threshold_r2", ds.threshold_r2);
  obj.field("remaining_label", ds.remaining_label);
  if (ds.status)
    obj.field("status", task_state_label(ds.status->state));
  else
    obj.field("status", nullptr);
  obj.field("error", ds.status ? ds.status->error : std::string{});
  obj.field("current", ds.current);
  obj.field("reference", ds.reference);
}

namespace
{

[[nodiscard]] std::string build_json_payload(const results_snapshot &snapshot,
                                             bool live,
                                             unsigned refresh_seconds)
{
  std::string out;
  out.reserve(4096);

  {
    json_object obj(out);
    obj.field("live", live);
    obj.field("refresh_seconds", refresh_seconds);
    obj.field("references_available", snapshot.references_available);
    obj.field("show_success_rate", snapshot.show_success_rate);
    obj.field("datasets", snapshot.datasets);
  }

  return out;
}

constexpr std::string_view results_details = R"HTML(
  <section class="panel" id="details-panel" style="min-height: 0;">
    <div class="panel-header">
      <div class="panel-title">DATASETS &amp; BEST PROGRAMS</div>
    </div>
    <div class="panel-body table-wrap" id="details-body"></div>
  </section>
)HTML";

}  // namespace

std::string render_html_report(const results_snapshot &snapshot,
                               bool live, unsigned refresh_seconds)
{
  const auto payload(build_json_payload(snapshot, live, refresh_seconds));
  return build_echarts_html("WOPR Report", payload, results_details,
                            assets::results_js());
}

bool write_html_report(const std::filesystem::path &output_path,
                       const results_snapshot &snapshot,
                       bool live, unsigned refresh_seconds)
{
  const auto payload(build_json_payload(snapshot, live, refresh_seconds));
  return write_echarts_html(output_path, "WOPR Report", payload, results_details,
                            assets::results_js(), live);
}

}  // namespace ultra::wopr
