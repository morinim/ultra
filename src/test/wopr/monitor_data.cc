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

#include "wopr/monitor_data.h"

#include "kernel/evolution.h"
#include "kernel/exceptions.h"
#include "kernel/gp/individual.h"
#include "kernel/search_log.h"

#include "test/fixture1.h"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

#include <locale>
#include <sstream>
#include <string>

TEST_SUITE("MONITOR DATA")
{

TEST_CASE("layers_line parsing")
{
  using namespace ultra::wopr;

  SUBCASE("empty line signals new run")
  {
    const layers_line ll("");
    CHECK(ll.new_run);
    CHECK(ll.empty());
    CHECK(ll.size() == 0);
  }

  SUBCASE("valid single layer")
  {
    // generation age_sup age_mean age_std_dev age_min age_max fit_mean fit_std_dev fit_min fit_max individuals
    const layers_line ll("10 5 2.5 1.75 1 4 0.95 0.05 0.8 1.0 100");
    CHECK(!ll.new_run);
    CHECK(ll.generation == 10);
    CHECK(ll.size() == 1);
    CHECK(!ll.empty());
    CHECK(ll.age_sup[0] == 5);
    CHECK(ll.age_mean[0] == doctest::Approx(2.5));
    CHECK(ll.age_min[0] == 1);
    CHECK(ll.age_max[0] == 4);
    CHECK(ll.fit_mean[0] == doctest::Approx(0.95));
    CHECK(ll.fit_std_dev[0] == doctest::Approx(0.05));
    CHECK(ll.fit_min[0] == doctest::Approx(0.8));
    CHECK(ll.fit_max[0] == doctest::Approx(1.0));
    CHECK(ll.individuals[0] == 100);
  }

  SUBCASE("valid multiple layers")
  {
    const layers_line ll(
      "0 0 1.0 0.5 1 2 0.5 0.1 0.3 0.7 50 10 2.0 0.8 1 3 0.8 0.2 0.6 0.9 60");
    CHECK(!ll.new_run);
    CHECK(ll.generation == 0);
    CHECK(ll.size() == 2);
    CHECK(ll.age_sup[0] == 0);
    CHECK(ll.individuals[0] == 50);
    CHECK(ll.age_sup[1] == 10);
    CHECK(ll.individuals[1] == 60);
  }

  SUBCASE("missing generation throws")
  {
    CHECK_THROWS_AS(layers_line("not_a_number"), ultra::exception::data_format);
  }

  SUBCASE("incomplete layer data throws")
  {
    // only 5 of 10 fields provided for layer
    CHECK_THROWS_AS(layers_line("1 5 2.5 1.0 1"), ultra::exception::data_format);
  }
}

TEST_CASE("population_line parsing")
{
  using namespace ultra::wopr;

  SUBCASE("empty line signals new run")
  {
    const population_line pl("");
    CHECK(pl.new_run);
    CHECK(pl.fit.empty());
  }

  SUBCASE("valid population line")
  {
    const population_line pl("5 0.1 10 0.2 20 0.3 30");
    CHECK(!pl.new_run);
    CHECK(pl.generation == 5);
    CHECK(pl.fit.size() == 3);
    CHECK(pl.fit[0] == doctest::Approx(0.1));
    CHECK(pl.obs[0] == 10);
    CHECK(pl.fit[2] == doctest::Approx(0.3));
    CHECK(pl.obs[2] == 30);
  }

  SUBCASE("compact bins preserve gaps")
  {
    const population_line pl("5 @ -2 0.5 10 0 30");
    CHECK(pl.generation == 5);
    CHECK(pl.fit == std::vector<double>{-1.75, -0.75});
    CHECK(pl.obs == std::vector<std::size_t>{10, 30});
  }

  SUBCASE("invalid compact bins")
  {
    for (const auto line : {"5 @ 0", "5 @ 0 0 1", "5 @ 0 -1 1", "5 @ nan 1 1",
                            "5 @ inf 1 0", "5 @ 0 inf 1", "5 @ 0 nan 1",
                            "5 @ 0 1", "5 @ 0 1 0", "5 @ 0 1 -1",
                            "5 @ 0 1 1 x"})
      CHECK_THROWS_AS(population_line{line}, ultra::exception::data_format);
  }

  SUBCASE("incomplete observations throws")
  {
    CHECK_THROWS_AS(population_line("5 0.1"), ultra::exception::data_format);
  }
}

TEST_CASE_FIXTURE(fixture1, "Compact population histogram round trip")
{
  using namespace ultra;

  random::engine().seed(1973);
  prob.params.population.individuals = 101;
  prob.params.population.init_subgroups = 1;
  layered_population<gp::individual> pop(prob);
  const gp::individual ind(prob);
  ultra::summary<gp::individual, double> sum;
  for (unsigned i(0); i <= 100; ++i)
    sum.az.add(ind, -12.5 + i * 0.125, pop.layer(0).uid());

  const auto check_round_trip([&](const std::string &prefix)
  {
    std::string log;
    search_log logger;
    logger.dynamic = {};
    logger.layers = {};
    logger.population = &log;
    logger.population_bins = 50;
    logger.save_snapshot(pop, sum);

    REQUIRE(log.starts_with(prefix));
    const wopr::population_line pl(log);
    REQUIRE(pl.fit.size() == 50);
    REQUIRE(pl.obs.size() == 50);
    for (unsigned i(0); i < 50; ++i)
    {
      CHECK(pl.fit[i] == doctest::Approx(-12.375 + i * 0.25));
      CHECK(pl.obs[i] == (i == 49 ? 3u : 2u));
    }
  });

  SUBCASE("default locale")
  {
    check_round_trip("\n\n0 @ -12.5 0.25 ");
  }

  SUBCASE("decimal comma locale")
  {
    struct comma_numpunct final : std::numpunct<char>
    {
      char do_decimal_point() const override { return ','; }
    };

    struct locale_guard
    {
      explicit locale_guard(const std::locale &loc)
        : prev(std::locale::global(loc)) {}
      ~locale_guard() { std::locale::global(prev); }

      std::locale prev;
    };

    const locale_guard guard(std::locale(std::locale::classic(),
                                         new comma_numpunct));
    check_round_trip("\n\n0 @ -12,5 0,25 ");
  }
}

TEST_CASE("dynamic_data parsing")
{
  using namespace ultra::wopr;

  SUBCASE("empty line signals new run")
  {
    const dynamic_data dd("");
    CHECK(dd.new_run);
  }

  SUBCASE("valid dynamic data line")
  {
    const dynamic_data dd(
      "1 0.9 0.5 0.1 1.75 10 2.1 25 {1: 5, 2: 10} (+ x y)");
    CHECK(!dd.new_run);
    CHECK(dd.generation == 1);
    CHECK(dd.fit_best[0] == doctest::Approx(0.9));
    CHECK(dd.fit_entropy == doctest::Approx(1.75));
    CHECK(dd.len_mean == 10);
    CHECK(dd.best_prg == "(+ x y)");
    CHECK(dd.crossover_types.size() == 2);
    CHECK(dd.crossover_types.at(1) == 5);
    CHECK(dd.crossover_types.at(2) == 10);
    CHECK(!dd.unchanged_best_prg);
  }

  SUBCASE("quoted and repeated best program markers")
  {
    const dynamic_data quoted_dd(
      "1 0.9 0.5 0.1 1.75 10 2.1 25 {1: 5} \"(+ x \\\"y\\\")\"");
    CHECK(quoted_dd.best_prg == "(+ x \"y\")");
    CHECK(!quoted_dd.unchanged_best_prg);

    const dynamic_data same_dd(
      "2 0.9 0.5 0.1 1.75 10 2.1 25 {1: 5} =");
    CHECK(same_dd.best_prg == "=");
    CHECK(same_dd.unchanged_best_prg);

    const dynamic_data quoted_eq_dd(
      "3 0.9 0.5 0.1 1.75 10 2.1 25 {1: 5} \"=\"");
    CHECK(quoted_eq_dd.best_prg == "=");
    CHECK(!quoted_eq_dd.unchanged_best_prg);
  }

  SUBCASE("malformed quoted best program throws")
  {
    CHECK_THROWS_AS(
      dynamic_data("1 0.9 0.5 0.1 1.75 10 2.1 25 {1: 5} \"unclosed"),
      ultra::exception::data_format);
    CHECK_THROWS_AS(
      dynamic_data("1 0.9 0.5 0.1 1.75 10 2.1 25 {1: 5} \"ok\" trailing"),
      ultra::exception::data_format);
  }

  SUBCASE("missing dynamic field throws")
  {
    CHECK_THROWS_AS(
      dynamic_data("1 0.9 0.5 0.1 1.75 10 2.1 {1: 5} (+ x y)"),
      ultra::exception::data_format);
  }
}

TEST_CASE("monitor_state updates histories and handles runs")
{
  using namespace ultra::wopr;

  SUBCASE("empty state does not produce runs")
  {
    monitor_state state;

    CHECK(state.dynamic_runs.empty());
    CHECK(state.population_runs.empty());
    CHECK(state.layers_runs.empty());
  }

  SUBCASE("dynamic records update and separate runs")
  {
    monitor_state state;
    state.push(dynamic_data("0 0.5 0.3 0.1 1.2 5 1.0 10 {1: 2} (x)"));
    state.push(dynamic_data("1 0.8 0.4 0.1 0.8 6 1.2 12 {1: 3} (+ x 1)"));
    state.push(dynamic_data(""));  // new run marker
    state.push(dynamic_data(""));  // consecutive blank lines collapse
    state.push(dynamic_data("0 0.6 0.2 0.05 0.5 4 0.8 8 {1: 1} (y)"));

    REQUIRE(state.dynamic_runs.size() == 2);
    CHECK(state.dynamic_runs[0].size() == 2);
    CHECK(state.dynamic_runs[0].xs[0] == 0);
    CHECK(state.dynamic_runs[0].xs[1] == 1);
    CHECK(state.dynamic_runs[0].fit_entropy[0] == doctest::Approx(1.2));
    CHECK(state.dynamic_runs[0].fit_entropy[1] == doctest::Approx(0.8));
    CHECK(state.dynamic_runs[1].size() == 1);
    CHECK(state.dynamic_runs[1].fit_entropy[0] == doctest::Approx(0.5));
    CHECK(state.dynamic_runs[1].best_prg[0] == "(y)");
  }

  SUBCASE("dynamic records skip repeated best program marker")
  {
    monitor_state state;
    state.push(dynamic_data("0 0.5 0.3 0.1 1.2 5 1.0 10 {1: 2} \"(x)\""));
    state.push(dynamic_data("1 0.5 0.3 0.1 1.1 5 1.0 10 {1: 2} ="));
    state.push(dynamic_data("2 0.5 0.3 0.1 1.0 5 1.0 10 {1: 2} ="));
    state.push(
      dynamic_data("3 0.8 0.4 0.1 0.8 6 1.2 12 {1: 3} \"(+ x 1)\""));
    state.push(dynamic_data("4 0.8 0.4 0.1 0.7 6 1.2 12 {1: 3} ="));

    REQUIRE(state.dynamic_runs.size() == 1);
    CHECK(state.dynamic_runs[0].size() == 5);
    REQUIRE(state.dynamic_runs[0].best_prg.size() == 2);
    CHECK(state.dynamic_runs[0].best_prg[0] == "(x)");
    CHECK(state.dynamic_runs[0].best_prg[1] == "(+ x 1)");
  }

  SUBCASE("population records keep latest generation and separate runs")
  {
    monitor_state state;
    state.push(population_line("0 0.1 10 0.2 20"));
    state.push(population_line("1 0.1 15 0.2 25"));
    state.push(population_line(""));  // new run
    state.push(population_line("0 0.3 30"));

    REQUIRE(state.population_runs.size() == 2);
    CHECK(state.population_runs[0].generation == 1);
    CHECK(state.population_runs[0].fit.size() == 2);
    CHECK(state.population_runs[0].obs[0] == 15);
    CHECK(state.population_runs[1].generation == 0);
    CHECK(state.population_runs[1].fit.size() == 1);
    CHECK(state.population_runs[1].obs[0] == 30);
  }

  SUBCASE("layers records keep latest generation and separate runs")
  {
    monitor_state state;
    state.push(layers_line("0 5 2.5 1.0 1 4 0.5 0.1 0.3 0.7 50"));
    state.push(layers_line("1 5 2.5 1.0 1 4 0.8 0.05 0.7 0.9 50"));
    state.push(layers_line(""));  // new run
    state.push(layers_line("0 5 2.5 1.0 1 4 0.6 0.1 0.4 0.8 50"));

    REQUIRE(state.layers_runs.size() == 2);
    CHECK(state.layers_runs[0].generation == 1);
    CHECK(state.layers_runs[0].fit_mean[0] == doctest::Approx(0.8));
    CHECK(state.layers_runs[1].generation == 0);
    CHECK(state.layers_runs[1].fit_mean[0] == doctest::Approx(0.6));
  }
}

TEST_CASE_FIXTURE(fixture1, "monitor_state parses search_log snapshots")
{
  using namespace ultra;
  using namespace ultra::wopr;

  random::engine().seed(1973);
  prob.params.population.individuals = 12;
  prob.params.population.init_subgroups = 2;
  prob.params.evolution.generations = 2;

  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);

  std::string dyn, lay, pop;
  search_log logger;
  logger.dynamic = &dyn;
  logger.layers = &lay;
  logger.population = &pop;

  (void)evolution(prob, eva).config({.logger = &logger}).run<alps_es>();

  monitor_state state;
  const auto push_lines([&](const std::string &buf, auto push_fn)
  {
    std::istringstream ss(buf);
    for (std::string line; std::getline(ss, line); )
      push_fn(line);
  });

  push_lines(dyn, [&](const std::string &l) { state.push(dynamic_data(l)); });
  push_lines(pop, [&](const std::string &l) { state.push(population_line(l)); });
  push_lines(lay, [&](const std::string &l) { state.push(layers_line(l)); });

  REQUIRE(state.dynamic_runs.size() == 1);
  CHECK(state.dynamic_runs[0].size() == 2);
  CHECK(state.dynamic_runs[0].fit_entropy.size() == 2);
  for (const double e : state.dynamic_runs[0].fit_entropy)
    CHECK(e >= 0.0);
  CHECK(!state.dynamic_runs[0].best_prg.empty());
  for (const auto &prg : state.dynamic_runs[0].best_prg)
    CHECK(prg != "=");

  REQUIRE(state.population_runs.size() == 1);
  CHECK(state.population_runs[0].generation == 1);
  CHECK(!state.population_runs[0].empty());

  REQUIRE(state.layers_runs.size() == 1);
  CHECK(state.layers_runs[0].generation == 1);
  CHECK(!state.layers_runs[0].empty());
}

}  // TEST_SUITE("MONITOR DATA")
