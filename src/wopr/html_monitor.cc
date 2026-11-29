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
  out.push_back('{');
  append_json_field(out, "xs", dr.xs, false);
  append_json_field(out, "fit_best", dr.fit_best);
  append_json_field(out, "fit_mean", dr.fit_mean);
  append_json_field(out, "fit_std_dev", dr.fit_std_dev);
  append_json_field(out, "len_mean", dr.len_mean);
  append_json_field(out, "len_std_dev", dr.len_std_dev);
  append_json_field(out, "len_max", dr.len_max);

  append_json_field(out, "crossover_types", [&](std::string &cs)
  {
    cs.push_back('{');
    bool first_ct(true);
    for (const auto &[ct, nums] : dr.crossover_types)
    {
      append_json_field(cs, "CT" + std::to_string(ct), nums, !first_ct);
      first_ct = false;
    }
    cs.push_back('}');
  });

  append_json_field(out, "best_prg", dr.best_prg);
  out.push_back('}');
}

static void append_json(std::string &out, const population_sequence &pr)
{
  out.push_back('{');
  append_json_field(out, "generation", pr.generation, false);
  append_json_field(out, "fit", pr.fit);
  append_json_field(out, "obs", pr.obs);
  append_json_field(out, "fit_entropy", pr.fit_entropy);
  out.push_back('}');
}

static void append_json(std::string &out, const layers_line &lr)
{
  const auto matrix(build_layers_fit_matrix(lr));

  out.push_back('{');
  append_json_field(out, "generation", lr.generation, false);
  append_json_field(out, "rows", matrix.rows);
  append_json_field(out, "cols", matrix.cols);
  append_json_field(out, "ind_max", matrix.ind_max);
  append_json_field(out, "fit_min", matrix.fit_min);
  append_json_field(out, "fit_max", matrix.fit_max);
  append_json_field(out, "heatmap", matrix.values);
  append_json_field(out, "age_sup", lr.age_sup);
  append_json_field(out, "age_mean", lr.age_mean);
  append_json_field(out, "age_min", lr.age_min);
  append_json_field(out, "age_max", lr.age_max);
  out.push_back('}');
}

namespace
{

[[nodiscard]] std::string build_monitor_json(const monitor_state &state,
                                             const monitor::options &options,
                                             bool live)
{
  std::string out;
  out.reserve(4096);

  out.push_back('{');
  append_json_field(out, "live", live, false);
  append_json_field(out, "refresh_seconds", options.interval);
  append_json_field(out, "window", options.window);
  append_json_field(out, "has_dynamic",
                    !options.slog.dynamic_file_path.empty()
                    || !state.dynamic_runs.empty());
  append_json_field(out, "has_population",
                    !options.slog.population_file_path.empty()
                    || !state.population_runs.empty());
  append_json_field(out, "has_layers",
                    !options.slog.layers_file_path.empty()
                    || !state.layers_runs.empty());
  append_json_field(out, "dynamic_runs", state.dynamic_runs);
  append_json_field(out, "population_runs", state.population_runs);
  append_json_field(out, "layers_runs", state.layers_runs);
  out.push_back('}');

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
