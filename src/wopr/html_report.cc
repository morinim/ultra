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

static void append_json(std::string &out, const side_snapshot::elite_entry &e)
{
  out.push_back('{');
  append_json_field(out, "id", e.id, false);
  append_json_field(out, "fit", e.fit);
  append_json_field(out, "acc", e.acc);
  out.push_back('}');
}

static void append_json(std::string &out, const side_snapshot &side)
{
  out.push_back('{');
  append_json_field(out, "runs", side.runs, false);
  append_json_field(out, "success_rate", side.success_rate);
  append_json_field(out, "time_per_run", side.time_per_run);
  append_json_field(out, "fit_best", side.fit_best);
  append_json_field(out, "fit_mean", side.fit_mean);
  append_json_field(out, "fit_std_dev", side.fit_std_dev);
  append_json_field(out, "elite", side.elite);
  append_json_field(out, "best_prg", side.best_prg);
  out.push_back('}');
}

static void append_json(std::string &out, const dataset_snapshot &ds)
{
  out.push_back('{');
  append_json_field(out, "name", ds.name, false);
  append_json_field(out, "capacity_runs", ds.capacity_runs);
  append_json_field(out, "has_threshold", ds.has_threshold);
  append_json_field(out, "remaining_label", ds.remaining_label);
  if (ds.status)
    append_json_field(out, "status", task_state_label(ds.status->state));
  else
    append_json_field(out, "status", nullptr);
  append_json_field(out, "error",
                    ds.status ? ds.status->error : std::string{});
  append_json_field(out, "current", ds.current);
  append_json_field(out, "reference", ds.reference);
  out.push_back('}');
}

namespace
{

[[nodiscard]] std::string build_json_payload(const results_snapshot &snapshot,
                                             bool live,
                                             unsigned refresh_seconds)
{
  std::string out;
  out.reserve(4096);

  out.push_back('{');
  append_json_field(out, "live", live, false);
  append_json_field(out, "refresh_seconds", refresh_seconds);
  append_json_field(out, "references_available",
                    snapshot.references_available);
  append_json_field(out, "show_success_rate", snapshot.show_success_rate);
  append_json_field(out, "datasets", snapshot.datasets);
  out.push_back('}');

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
