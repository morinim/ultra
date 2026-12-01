/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2025 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#include "command_line.h"

#include "monitor.h"
#include "results.h"

#include "kernel/search_log.h"

#include "CLI11/CLI11.hpp"

#include <array>
#include <expected>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace ultra::wopr
{

namespace
{

using log_file_discovery = std::expected<fs::path, fs::path>;

// - `basename` identifies the test/run request by the user:
//   `wopr monitor /path/to/test` produces `folder = "/path/to"` and
//   `basename = "test"`. It remains empty when the user supply only a
//   directory.
// - `marker` identifies the kind of log being discovered (`dynamic.txt`,
//   `layers.txt`...).
//
// Together they're intended to match filenames such as `test.dynamic.txt`,
// `test.layers.txt`...
[[nodiscard]] log_file_discovery discover_log_file(
  const fs::path &folder, std::string_view basename, std::string_view marker)
{
  if (!basename.empty())
  {
    const auto filename(std::string(basename) + "." + std::string(marker));
    const auto path(folder / filename);
    return fs::is_regular_file(path) ? path : fs::path{};
  }

  fs::path found;
  const auto suffix("." + std::string(marker));

  for (const auto &entry : fs::directory_iterator(folder))
  {
    if (!entry.is_regular_file())
      continue;

    if (const auto filename(entry.path().filename().string());
        filename != marker && !filename.ends_with(suffix))
      continue;

    if (!found.empty())
      return std::unexpected(
        fs::path(entry.path()).replace_extension().replace_extension());

    found = entry.path();
  }

  return found;
}

[[nodiscard]] fs::path resolve_html_output(
  const std::optional<fs::path> &explicit_path,
  const fs::path &default_dir, std::string_view default_name)
{
  if (explicit_path)
    return *explicit_path;

  return (default_dir.empty() ? fs::path(default_name)
                              : default_dir / default_name).lexically_normal();
}

void add_html_option(CLI::App &app, std::optional<fs::path> &output,
                     const std::string &description)
{
  app.add_option_function<std::string>("--html",
    [&output](const std::string &value) { output.emplace(value); }, description);
}

struct monitor_cli
{
  fs::path log_object{"./"};
  fs::path dynamic_file;
  fs::path layers_file;
  fs::path population_file;
  std::optional<fs::path> html_output;
  unsigned interval{10};
  std::optional<unsigned> window;
};

struct run_cli
{
  fs::path test_input{"./"};
  fs::path ref_folder;
  std::optional<fs::path> html_output;
  rs::settings defaults;
  unsigned threads{0};
  unsigned interval{10};
  std::string threshold_str;
};

struct summary_cli
{
  fs::path dir1;
  fs::path dir2;
  std::optional<fs::path> html_output;
};

std::expected<monitor::options, std::string> finish_monitor(
  const monitor_cli &cli)
{
  using namespace ultra;

  monitor::options options;
  fs::path log_folder;
  std::string basename;

  if (fs::is_directory(cli.log_object))
    log_folder = cli.log_object;
  else
  {
    basename = cli.log_object.filename().string();

    log_folder = cli.log_object.parent_path();
    if (log_folder.empty())
      log_folder = "./";
  }

  if (!fs::is_directory(log_folder))
    return std::unexpected(log_folder.string() + " isn't a directory.");

  options.slog.base_dir = log_folder;
  options.slog.summary_file_path = "";

  options.slog.dynamic_file_path = build_path(log_folder, cli.dynamic_file);
  options.slog.layers_file_path = build_path(log_folder, cli.layers_file);
  options.slog.population_file_path =
    build_path(log_folder, cli.population_file);

  const auto discover([&](fs::path &path,
                          std::string_view marker)
                      -> std::expected<void, std::string>
  {
    if (!path.empty())
      return {};

    const auto result(discover_log_file(log_folder, basename, marker));
    if (!result)
      return std::unexpected(
        "Too many log files in folder; please choose one (e.g. `wopr monitor "
        + result.error().string() + "`).");

    path = *result;
    return {};
  });

  for (const auto &[path, marker] : {
         std::pair{&options.slog.dynamic_file_path,
                   search_log::default_dynamic_file},
         std::pair{&options.slog.layers_file_path,
                   search_log::default_layers_file},
         std::pair{&options.slog.population_file_path,
                   search_log::default_population_file}})
    if (const auto res(discover(*path, marker)); !res)
      return std::unexpected(res.error());

  const std::array log_paths =
  {
    options.slog.dynamic_file_path, options.slog.layers_file_path,
    options.slog.population_file_path
  };

  if (std::ranges::all_of(log_paths, &fs::path::empty))
    return std::unexpected("No log file available.");

  for (const auto &path : log_paths)
    if (!path.empty() && !fs::is_regular_file(path))
      return std::unexpected(
        "A configured log file (" + path.string() + ") is not available.");

  std::cout << "Dynamic file path: " << options.slog.dynamic_file_path
            << "\nLayers file path: " << options.slog.layers_file_path
            << "\nPopulation file path: " << options.slog.population_file_path
            << '\n';

  if (cli.window)
  {
    options.window = *cli.window;
    std::cout << "Monitoring window: " << options.window << '\n';
  }

  fs::path log_dir(log_folder);
  for (const auto &path : log_paths)
    if (!path.empty())
    {
      log_dir = path.parent_path();
      break;
    }

  options.html_output = resolve_html_output(cli.html_output,
                                            log_dir, "monitor.html");
  options.interval = cli.interval;
  return options;
}

std::expected<rs::summary::options, std::string> finish_summary(
  const summary_cli &cli)
{
  auto collection(
    rs::setup_collection(cli.dir1, cli.dir2, rs::exec_mode::summary));

  if (collection.empty())
    return std::unexpected("Cannot create the results collection.");

  const auto output_dir(collection.front().xml_summary.parent_path());
  return rs::summary::options{
    .collection = std::move(collection),
    .html_output = resolve_html_output(cli.html_output,
                                       output_dir, "summary.html")
  };
}

std::expected<rs::run::options, std::string> finish_run(const run_cli &cli)
{
  auto defaults(cli.defaults);

  if (!cli.threshold_str.empty())
  {
    if (const auto threshold(rs::extract_threshold(cli.threshold_str));
        threshold)
      defaults.threshold = *threshold;
    else
      return std::unexpected(threshold.error());
  }

  auto collection(
    rs::setup_collection(cli.test_input, cli.ref_folder, rs::exec_mode::run,
                         defaults));

  if (collection.empty())
    return std::unexpected("Cannot create the run collection.");

  const auto output_dir(collection.front().xml_summary.parent_path());
  return rs::run::options{
    .collection = std::move(collection),
    .threads = cli.threads,
    .html_output = resolve_html_output(cli.html_output,
                                       output_dir, "run.html"),
    .interval = cli.interval
  };
}

}  // namespace

std::expected<command, std::string> parse_args(int argc, char *argv[])
{
  CLI::App app;
  app.name("wopr");
  app.description(
R"( _       ___   ___   ___
\ \    // / \ | |_) | |_)
 \_\/\/ \_\_/ |_|   |_| \

GREETINGS PROFESSOR FALKEN.

Please enter your selection:)");

  auto fmt(std::make_shared<CLI::Formatter>());
  fmt->enable_description_formatting(false);
  app.formatter(fmt);
  app.footer("\nSHALL WE PLAY A GAME?\n");
  app.fallthrough();
  app.ignore_case();
  app.require_subcommand(1);

  monitor_cli mon;
  auto *mon_cmd(
    app.add_subcommand("monitor", "Observe a running test in real-time"));
  mon_cmd->add_option("path", mon.log_object,
                      "Directory with search log or test prefix (defaults to ./)");
  mon_cmd->add_option("--dynamic", mon.dynamic_file,
                      "Monitor dynamic log with non-default name");
  mon_cmd->add_option("--layers", mon.layers_file,
                      "Monitor layers log with non-default name");
  mon_cmd->add_option("--population", mon.population_file,
                      "Monitor population log with non-default name");
  mon_cmd->add_option(
    "--window", mon.window,
    "Restrict the monitoring window to the last <nr> generations (0 for full history)")
    ->check(CLI::Range(0u, std::numeric_limits<unsigned>::max()));
  add_html_option(*mon_cmd, mon.html_output,
                  "Write HTML monitor report to <file> (defaults to monitor.html beside logs)");
  mon_cmd->add_option("--interval", mon.interval,
                      "HTML refresh interval in seconds (0 to write once and exit)")
    ->check(CLI::Range(0u, 3600u));

  run_cli run;
  auto *run_cmd(
    app.add_subcommand("run", "Execute tests on dataset(s)"));
  run_cmd->add_option("path", run.test_input,
                      "Dataset file (.csv) or folder containing datasets (defaults to ./)");
  run_cmd->add_option(
    "--generations", run.defaults.generations,
    "Set the maximum number of generations in a run")
    ->check(CLI::Range(1u, std::numeric_limits<unsigned>::max()));
  run_cmd->add_option(
    "--runs", run.defaults.runs,
    "Perform the specified number of evolutionary runs")
    ->check(CLI::Range(1u, std::numeric_limits<unsigned>::max()));
  run_cmd->add_option(
    "-j,--threads", run.threads,
    "Set the maximum number of concurrent searches (defaults to hardware threads)")
    ->check(CLI::Range(1u, std::numeric_limits<unsigned>::max()));
  run_cmd->add_option("--reference", run.ref_folder,
                      "Specify a directory containing reference results");
  run_cmd->add_option("--threshold", run.threshold_str,
                      "Set the success threshold (accuracy ending in '%' or fitness value)");
  run_cmd->add_flag("--crn", run.defaults.common_random_numbers,
                    "Match dataset splitting and initial populations");
  add_html_option(*run_cmd, run.html_output,
                  "Write an HTML summary report to <file> (defaults to run.html in the output directory; empty disables)");
  run_cmd->add_option("--interval", run.interval,
                      "Live HTML refresh interval in seconds during the run (0 disables live updates)")
    ->check(CLI::Range(0u, 3600u));

  summary_cli sum;
  auto *sum_cmd(
    app.add_subcommand("summary",
                       "Display or compare stats for completed tests"));
  sum_cmd->add_option("dir1", sum.dir1,
                      "First directory containing completed summaries")
    ->required();
  sum_cmd->add_option("dir2", sum.dir2,
                      "Optional second directory for comparison");
  add_html_option(*sum_cmd, sum.html_output,
                  "Write an HTML summary report to <file> (defaults to summary.html in the first input directory)");

  if (argc <= 1)
    return help_command{app.help()};

  try
  {
    app.parse(argc, argv);
  }
  catch (const CLI::CallForHelp &)
  {
    return help_command{app.help()};
  }
  catch (const CLI::ParseError &e)
  {
    return std::unexpected(e.what());
  }

  if (run_cmd->parsed())
    return finish_run(run);
  if (sum_cmd->parsed())
    return finish_summary(sum);
  if (mon_cmd->parsed())
    return finish_monitor(mon);

  return help_command{app.help()};
}

}  // namespace ultra::wopr
