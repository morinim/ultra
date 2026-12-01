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

#include "html_monitor.h"

#include "html_assets.h"
#include "html_shell.h"

#include <string>

namespace ultra::wopr
{

static void append_json(std::string &out, const dynamic_sequence &dr)
{
  json_object obj(out);
  obj.field("xs", dr.xs);
  obj.field("fit_best", dr.fit_best);
  obj.field("fit_mean", dr.fit_mean);
  obj.field("fit_std_dev", dr.fit_std_dev);
  obj.field("len_mean", dr.len_mean);
  obj.field("len_std_dev", dr.len_std_dev);
  obj.field("len_max", dr.len_max);

  obj.field("crossover_types", [&](std::string &cs)
  {
    json_object cobj(cs);
    for (const auto &[ct, nums] : dr.crossover_types)
      cobj.field("CT" + std::to_string(ct), nums);
  });

  obj.field("best_prg", dr.best_prg);
}

static void append_json(std::string &out, const population_sequence &pr)
{
  json_object obj(out);
  obj.field("generation", pr.generation);
  obj.field("fit", pr.fit);
  obj.field("obs", pr.obs);
  obj.field("fit_entropy", pr.fit_entropy);
}

static void append_json(std::string &out, const layers_line &lr)
{
  const auto matrix(build_layers_fit_matrix(lr));

  json_object obj(out);
  obj.field("generation", lr.generation);
  obj.field("rows", matrix.rows);
  obj.field("cols", matrix.cols);
  obj.field("ind_max", matrix.ind_max);
  obj.field("fit_min", matrix.fit_min);
  obj.field("fit_max", matrix.fit_max);
  obj.field("heatmap", matrix.values);
  obj.field("age_sup", lr.age_sup);
  obj.field("age_mean", lr.age_mean);
  obj.field("age_min", lr.age_min);
  obj.field("age_max", lr.age_max);
}

namespace
{

[[nodiscard]] std::string build_monitor_json(const monitor_state &state,
                                             const monitor::options &options,
                                             bool live)
{
  std::string out;
  out.reserve(4096);

  {
    json_object obj(out);
    obj.field("live", live);
    obj.field("refresh_seconds", options.interval);
    obj.field("window", options.window);
    obj.field("has_dynamic",
              !options.slog.dynamic_file_path.empty()
              || !state.dynamic_runs.empty());
    obj.field("has_population",
              !options.slog.population_file_path.empty()
              || !state.population_runs.empty());
    obj.field("has_layers",
              !options.slog.layers_file_path.empty()
              || !state.layers_runs.empty());
    obj.field("dynamic_runs", state.dynamic_runs);
    obj.field("population_runs", state.population_runs);
    obj.field("layers_runs", state.layers_runs);
  }

  return out;
}

}  // namespace

bool write_monitor_html(const std::filesystem::path &output_path,
                        const monitor_state &state,
                        const monitor::options &options,
                        bool live)
{
  const auto payload(build_monitor_json(state, options, live));
  return write_echarts_html(output_path, "WOPR Monitor", payload, {},
                            assets::monitor_js(), live);
}

}  // namespace ultra::wopr
