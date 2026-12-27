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

#include "kernel/search_stats.h"
#include "kernel/gp/individual.h"

#include "test/fixture1.h"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

#include <chrono>
#include <cmath>
#include <limits>

namespace ultra::test
{

using fitness_t = double;
using individual_t = ultra::gp::individual;
using measurements_t = ultra::model_measurements<fitness_t>;

[[nodiscard]] measurements_t mm(std::optional<fitness_t> fitness,
                                std::optional<double> accuracy = std::nullopt)
{
  measurements_t m{};
  m.fitness = fitness;
  m.accuracy = accuracy;
  return m;
}

}  // namespace ultra::test


TEST_SUITE("search_stats")
{

using namespace ultra::test;
using namespace std::chrono_literals;

TEST_CASE("empty stats: success_rate is zero")
{
  ultra::search_stats<individual_t, fitness_t> s;
  CHECK(s.runs() == 0);
  CHECK(s.success_rate({}) == doctest::Approx(0.0));
  CHECK(s.good_runs({}).empty());
  CHECK(s.elapsed == 0ms);
}

TEST_CASE_FIXTURE(fixture1,
                  "update increments runs and accumulates elapsed time")
{
  ultra::search_stats<individual_t, fitness_t> s;

  const auto ind1 = ultra::gp::individual(prob);
  const auto ind2 = ultra::gp::individual(prob);

  s.update(ind1, mm(10.0), 120ms);
  s.update(ind2, mm(9.0), 30ms);

  CHECK(s.runs() == 2);
  CHECK(s.elapsed == 150ms);
}

TEST_CASE_FIXTURE(fixture1,
                  "best run is the one with best measurements ordering")
{
  ultra::search_stats<individual_t, fitness_t> s;

  s.update(ultra::gp::individual(prob), mm(1.0), 1ms);
  s.update(ultra::gp::individual(prob), mm(3.0), 1ms);
  s.update(ultra::gp::individual(prob), mm(2.0), 1ms);

  CHECK(s.runs() == 3);
  CHECK(s.best_measurements().fitness.has_value());
  CHECK(*s.best_measurements().fitness == doctest::Approx(3.0));
  CHECK(s.best_run() == 1);
}

TEST_CASE_FIXTURE(
  fixture1,
  "good runs are recorded only when threshold specifies a criterion")
{
  ultra::search_stats<individual_t, fitness_t> s;

  // Threshold with no criteria: should not tag any run as good.
  s.update(ultra::gp::individual(prob), mm(100.0), 1ms);
  s.update(ultra::gp::individual(prob), mm(0.0),   1ms);

  CHECK(s.runs() == 2);
  CHECK(s.good_runs({}).empty());
  CHECK(s.success_rate({}) == doctest::Approx(0.0));

  s.update(ultra::gp::individual(prob), mm(49.0), 1ms);  // not good
  s.update(ultra::gp::individual(prob), mm(50.0), 1ms);  // good
  s.update(ultra::gp::individual(prob), mm(60.0), 1ms);  // good

  CHECK(s.runs() == 5);

  // Now a real threshold: should start tagging good runs.
  const auto thr(mm(50.0, std::nullopt));
  const auto good_runs(s.good_runs(thr));
  CHECK(good_runs.size() == 3);
  CHECK(good_runs.contains(0));
  CHECK(good_runs.contains(3));
  CHECK(good_runs.contains(4));
  CHECK(s.success_rate(thr) == doctest::Approx(3.0 / 5.0));
}

TEST_CASE("R2 threshold can exclude the run with the highest fitness")
{
  ultra::search_stats<individual_t, fitness_t> s;
  const individual_t ind;
  s.update(ind, measurements_t(3.0, std::nullopt, .8), 1ms);
  s.update(ind, measurements_t(2.0, std::nullopt, .9), 1ms);
  s.update(ind, measurements_t(1.0), 1ms);

  measurements_t threshold;
  threshold.r2 = .9;
  const auto good(s.good_runs(threshold));
  CHECK(s.best_run() == 0);
  CHECK(good.size() == 1);
  CHECK(good.contains(1));
  CHECK(s.success_rate(threshold) == doctest::Approx(1.0 / 3.0));
}

TEST_CASE_FIXTURE(fixture1,
                  "invariant: if there is a good run, best_run is good")
{
  ultra::search_stats<individual_t, fitness_t> s;

  const auto thr(mm(10.0, std::nullopt));

  s.update(ultra::gp::individual(prob), mm(9.0), 1ms);  // not good
  CHECK(s.good_runs(thr).empty());

  s.update(ultra::gp::individual(prob), mm(10.0), 1ms);  // good
  CHECK(!s.good_runs(thr).empty());
  CHECK(s.good_runs(thr).contains(s.best_run()));

  s.update(ultra::gp::individual(prob), mm(99.0), 1ms);  // good and best
  CHECK(s.good_runs(thr).contains(s.best_run()));
  CHECK(*s.best_measurements().fitness == doctest::Approx(99.0));
}

TEST_CASE_FIXTURE(
  fixture1,
  "best ordering breaks fitness ties using secondary measurements")
{
  using namespace std::chrono_literals;

  ultra::search_stats<individual_t, fitness_t> s;

  // Same fitness for every run; accuracy should break ties.
  s.update(ultra::gp::individual(prob), mm(10.0, 0.70), 1ms);
  s.update(ultra::gp::individual(prob), mm(10.0, 0.95), 1ms);  // best
  s.update(ultra::gp::individual(prob), mm(10.0, 0.80), 1ms);

  REQUIRE(s.runs() == 3);

  // Best run must be the one with the highest accuracy among equal-fitness
  // runs.
  CHECK(s.best_run() == 1);
  REQUIRE(s.best_measurements().fitness);
  REQUIRE(s.best_measurements().accuracy);
  CHECK(*s.best_measurements().fitness == doctest::Approx(10.0));
  CHECK(*s.best_measurements().accuracy == doctest::Approx(0.95));

  // run_summaries() must preserve the full best-to-worst ordering.
  const auto runs(s.run_summaries());
  REQUIRE(runs.size() == 3);

  CHECK(runs[0].run == 1);
  CHECK(runs[1].run == 2);
  CHECK(runs[2].run == 0);

  REQUIRE(runs[0].best_measurements.fitness);
  REQUIRE(runs[1].best_measurements.fitness);
  REQUIRE(runs[2].best_measurements.fitness);
  CHECK(*runs[0].best_measurements.fitness == doctest::Approx(10.0));
  CHECK(*runs[1].best_measurements.fitness == doctest::Approx(10.0));
  CHECK(*runs[2].best_measurements.fitness == doctest::Approx(10.0));

  REQUIRE(runs[0].best_measurements.accuracy);
  REQUIRE(runs[1].best_measurements.accuracy);
  REQUIRE(runs[2].best_measurements.accuracy);
  CHECK(*runs[0].best_measurements.accuracy == doctest::Approx(0.95));
  CHECK(*runs[1].best_measurements.accuracy == doctest::Approx(0.80));
  CHECK(*runs[2].best_measurements.accuracy == doctest::Approx(0.70));

  // A higher R2 cannot compensate for lower accuracy.
  const individual_t ind;
  s.update(ind, measurements_t(10.0, 0.80, 1.0), 1ms);
  CHECK(s.best_run() == 1);
}

TEST_CASE("R2 breaks fitness ties when accuracy is absent")
{
  ultra::search_stats<individual_t, fitness_t> s;
  const individual_t ind;
  s.update(ind, measurements_t(10.0), 1ms);
  s.update(ind, measurements_t(10.0, std::nullopt, -2.0), 1ms);
  s.update(ind, measurements_t(10.0, std::nullopt, -0.5), 1ms);
  s.update(ind, measurements_t(10.0, std::nullopt, -0.5), 1ms);

  const auto runs(s.run_summaries());
  REQUIRE(runs.size() == 4);
  CHECK(s.best_run() == 2);
  CHECK(runs[0].run == 2);
  CHECK(runs[1].run == 3);
  CHECK(runs[2].run == 1);
  CHECK(runs[3].run == 0);
}

TEST_CASE_FIXTURE(fixture1, "run_summaries returns all runs ordered best-first")
{
  using namespace std::chrono_literals;

  ultra::search_stats<individual_t, fitness_t> s;
  CHECK(s.run_summaries().empty());

  s.update(ultra::gp::individual(prob), mm(-2.0, 0.8), 1ms);
  s.update(ultra::gp::individual(prob), mm(-1.0, 0.95), 1ms);
  s.update(ultra::gp::individual(prob), mm(-3.0, 0.7), 1ms);

  const auto all(s.run_summaries());
  REQUIRE(all.size() == 3);
  CHECK(all[0].run == 1);
  CHECK(all[1].run == 0);
  CHECK(all[2].run == 2);
}

}  // TEST_SUITE
