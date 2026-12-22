/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2024 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#include "kernel/evolution.h"
#include "kernel/de/individual.h"
#include "kernel/gp/individual.h"
#include "kernel/random.h"

#include "test/fixture1.h"
#include "test/fixture4.h"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <thread>
#include <vector>

template<ultra::Evaluator E>
class cancellation_probe_strategy : public ultra::std_es<E>
{
public:
  cancellation_probe_strategy(const ultra::problem &prob, E &eva)
    : ultra::std_es<E>(prob, eva)
  {
    ++constructions;
  }

  template<ultra::Population P>
  void init(P &) const
  {
    ++initialisations;
  }

  inline static unsigned constructions {};
  inline static unsigned initialisations {};
};

TEST_SUITE("EVOLUTION")
{

TEST_CASE("Console status formatting is independent of verbosity")
{
  using namespace ultra;

  evolution_snapshot<double> s {};
  s.tag = "iris";
  s.phase = evolution_phase::refinement;
  s.generation = 3;
  s.planned_steps = 4;
  s.completed_steps = 1;

  const console_reporter standard;
  const console_reporter compact(console_reporter::mode::compact);
  revert_on_scope_exit restore(log::reporting_level);
  for (const auto level : {log::lINFO, log::lPAROUT})
  {
    log::reporting_level = level;
    CHECK(standard.status_line(s).contains("gen 3 refinement 25%"));
    CHECK(compact.status_line(s) == "[iris] | refinement 25%");
  }
}

TEST_CASE_FIXTURE(fixture1, "Reporter configuration and snapshot ownership")
{
  using namespace ultra;

  prob.params.evolution.generations = 1;
  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);
  std::vector<evolution_snapshot<double>> snapshots;
  {
    evolution evo(prob, eva);
    evo.config({.tag = "iris"})
       .reporter([](const auto &) { FAIL("Replaced reporter"); });

    SUBCASE("Replacing the reporter preserves the tag")
    {
      evo.reporter([&](const auto &s) { snapshots.push_back(s); });
    }

    SUBCASE("Clearing the reporter disables notifications")
    {
      evo.reporter({});
      CHECK(evo.run<std_es>().generation == 1);
      return;
    }

    evo.run<std_es>();
    evo.config({.tag = "wine"});
  }

  REQUIRE(!snapshots.empty());
  for (const auto &s : snapshots)
    CHECK(s.tag == "iris");
}

TEST_CASE("task_group")
{
  SUBCASE("wait propagates task exceptions")
  {
    ultra::internal::task_group tasks(2);

    tasks.submit([] { throw std::runtime_error("Task failed"); });
    tasks.submit([] {});

    CHECK_THROWS_WITH_AS(tasks.wait(), "Task failed", std::runtime_error);
  }

  SUBCASE("timed wait propagates exceptions and remains reusable")
  {
    using namespace std::chrono_literals;

    ultra::internal::task_group tasks(1);
    tasks.submit([] { throw std::runtime_error("Task failed"); });

    CHECK_THROWS_WITH_AS(static_cast<void>(tasks.wait_for(1s)), "Task failed",
                         std::runtime_error);

    tasks.submit([] {});
    CHECK(tasks.wait_for(1s));
  }
}

TEST_CASE_FIXTURE(fixture1, "Uninitialised parameters")
{
  using namespace ultra;

  prob.params.evolution.generations = 0;

  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);

  evolution evo(prob, eva);

  CHECK_THROWS_AS(evo.run<std_es>(), std::logic_error);
}

TEST_CASE_FIXTURE(fixture1,
                  "Pre-cancelled evolution doesn't initialise strategy")
{
  using namespace ultra;

  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);

  using strategy = cancellation_probe_strategy<decltype(eva)>;
  strategy::constructions = 0;
  strategy::initialisations = 0;

  std::stop_source source;
  source.request_stop();

  evolution evo(prob, eva);
  evo.reporter([](const auto &) { FAIL("Unexpected progress notification"); });
  const auto sum(
    evo.config({.stop_token = source.get_token()})
       .run<cancellation_probe_strategy>());

  CHECK(sum.generation == 0);
  CHECK(strategy::constructions == 0);
  CHECK(strategy::initialisations == 0);
}

TEST_CASE_FIXTURE(fixture1, "User stop applies only to the current evolution")
{
  using namespace ultra;

  prob.params.evolution.generations = 2;
  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);
  std::stop_source source;
  bool stop {false};

  evolution evo(prob, eva);
  evo.reporter({})
     .config({
       .after_generation = [&](const auto &, const auto &) { stop = true; },
       .user_stop = [&] { return stop; },
       .stop_token = source.get_token()
     });

  SUBCASE("A user stop leaves the external source untouched")
  {
    CHECK(evo.run<std_es>().generation == 1);
    CHECK(!source.stop_requested());
  }

  SUBCASE("An empty predicate disables user stops")
  {
    CHECK(evo.config({
            .after_generation = [&](const auto &, const auto &)
                                { stop = true; },
            .stop_token = source.get_token()
          }).run<std_es>().generation == 2);
  }
}

TEST_CASE_FIXTURE(fixture1, "ALPS evolution")
{
  using namespace ultra;

  prob.params.population.individuals    = 30;
  prob.params.population.init_subgroups =  4;

  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);

  evolution evo(prob, eva);

  const auto sum(evo.run<alps_es>());

  CHECK(!sum.best().empty());
  CHECK(eva(sum.best().ind) == doctest::Approx(sum.best().fit));
}

struct throwing_evaluator
{
  using individual_t = ultra::gp::individual;
  using fitness_t = double;

  [[nodiscard]] double operator()(const individual_t &) const
  {
    throw std::runtime_error("Evaluation failed");
  }
};

TEST_CASE_FIXTURE(fixture1, "Evolution propagates task exceptions")
{
  using namespace ultra;

  prob.params.population.individuals = 30;

  throwing_evaluator eva;
  evolution evo(prob, eva);

  CHECK_THROWS_WITH_AS(evo.run<std_es>(), "Evaluation failed",
                       std::runtime_error);
}

struct clear_counting_evaluator
{
  using individual_t = ultra::gp::individual;
  using fitness_t = double;

  std::shared_ptr<unsigned> clear_count {std::make_shared<unsigned>(0)};

  [[nodiscard]] double operator()(const individual_t &) const { return 0.0; }

  void clear() const noexcept { ++*clear_count; }
};

struct context_dependent_evaluator
{
  using individual_t = ultra::gp::individual;
  using fitness_t = double;

  [[nodiscard]] double operator()(const individual_t &) const
  {
    return fitness;
  }

  double fitness {1.0};
};

TEST_CASE_FIXTURE(fixture1, "Progress through evolution and refinement")
{
  using namespace ultra;

  prob.params.population.individuals = 30;
  prob.params.evolution.generations = 1;
  prob.params.refinement.fraction = 1.0;
  prob.params.refinement.stagnation_threshold = 0;

  context_dependent_evaluator eva;
  evolution evo(prob, eva);
  evo.refinement([](auto &, const auto &, const auto &)
                 { return std::optional<double>{2.0}; });

  const auto coordinator(std::this_thread::get_id());
  std::vector<evolution_snapshot<double>> snapshots;
  evo.config({.tag = "iris"}).reporter([&](const auto &s)
  {
    REQUIRE(std::this_thread::get_id() == coordinator);
    snapshots.push_back(s);
  });

  const auto sum(evo.run<std_es>());

  unsigned improvements(0), completions(0);
  bool refined(false);
  for (const auto &s : snapshots)
  {
    CHECK(s.tag == "iris");
    if (s.event == progress_event::status
        && s.phase == evolution_phase::refinement)
    {
      CHECK(s.planned_steps > 0);
      CHECK(s.completed_steps <= s.planned_steps);
      refined = s.completed_steps == s.planned_steps;
    }
    else if (s.event == progress_event::new_best)
    {
      ++improvements;
      CHECK(s.fitness == doctest::Approx(improvements));
      CHECK(s.phase == (improvements == 1 ? evolution_phase::evolution
                                          : evolution_phase::refinement));
    }
    else if (s.event == progress_event::completed)
      ++completions;
  }

  CHECK(refined);
  CHECK(improvements == 2);
  REQUIRE(completions == 1);
  const auto &last(snapshots.back());
  CHECK(last.event == progress_event::completed);
  CHECK(last.generation == sum.generation);
  CHECK(last.elapsed == sum.elapsed);
  CHECK(last.fitness == doctest::Approx(sum.best().fit));
}

TEST_CASE_FIXTURE(fixture1, "Shake function")
{
  using namespace ultra;

  prob.params.population.individuals    = 30;
  prob.params.population.init_subgroups =  4;

  SUBCASE("callback is called with the expected generation number")
  {
    test_evaluator<gp::individual> eva(test_evaluator_type::realistic);

    evolution evo(prob, eva);
    evo.shake_function([i = 0](unsigned gen) mutable
    {
      CHECK(gen == i);
      ++i;
      return evaluation_context::changed;
    });

    evo.run<std_es>();
  }

  SUBCASE("shake invalidates evaluator cache when context changes")
  {
    prob.params.evolution.generations = 3;

    clear_counting_evaluator eva;

    evolution evo(prob, eva);
    evo.shake_function([](unsigned)
    {
      return evaluation_context::changed;
    });

    evo.run<std_es>();

    CHECK(*eva.clear_count >= 3);
  }

  SUBCASE("shake doesn't invalidate evaluator cache when context is unchanged")
  {
    prob.params.evolution.generations = 3;

    clear_counting_evaluator eva;

    evolution evo(prob, eva);
    evo.shake_function([](unsigned)
    {
      return evaluation_context::unchanged;
    });

    evo.run<std_es>();

    CHECK(*eva.clear_count == 0);
  }

  SUBCASE("shake updates the stored best fitness when context changes")
  {
    prob.params.evolution.generations = 2;

    context_dependent_evaluator eva;

    evolution evo(prob, eva);
    evo.shake_function([&eva](unsigned generation)
    {
      if (generation != 1)
        return evaluation_context::unchanged;

      eva.fitness = -1.0;
      return evaluation_context::changed;
    });

    const auto sum(evo.run<std_es>());
    const auto best(sum.best());

    CHECK(!best.empty());
    CHECK(best.fit == doctest::Approx(eva(best.ind)));
    CHECK(sum.best_fitness() == doctest::Approx(best.fit));
  }
}

TEST_CASE_FIXTURE(fixture1, "After generation callback")
{
  using namespace ultra;

  prob.params.population.individuals    = 30;
  prob.params.population.init_subgroups =  4;
  prob.params.evolution.generations     =  3;

  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);

  evolution evo(prob, eva);

  unsigned call_count {0};

  evo.config({.after_generation = [&](const auto &pop, const auto &sum)
  {
    CHECK(sum.generation == call_count);
    CHECK(pop.is_valid());
    CHECK(pop.layers() == 4);
    ++call_count;
  }});

  const auto sum(evo.run<std_es>());

  CHECK(call_count == 3);
  CHECK(sum.generation == 3);
}

TEST_CASE_FIXTURE(fixture1, "Config on_new_best callback")
{
  using namespace ultra;

  random::engine().seed(42);
  prob.params.population.individuals = 30;
  prob.params.evolution.generations = 1;

  context_dependent_evaluator eva;
  evolution evo(prob, eva);

  std::atomic<unsigned> calls {0};
  bool stop {false};
  evo.reporter({}).config({
    .on_new_best = [&](const auto &) { ++calls; },
    .user_stop = [&] { return stop; }
  });

  SUBCASE("Retrying after validation fails preserves the callback")
  {
    prob.params.evolution.generations = 0;
    CHECK_THROWS_AS(evo.run<std_es>(), std::logic_error);
    prob.params.evolution.generations = 1;
    evo.run<std_es>();
    CHECK(calls > 0);
  }

  SUBCASE("Retrying after an immediate user stop preserves the callback")
  {
    stop = true;
    REQUIRE(evo.run<std_es>().generation == 0);
    stop = false;
    evo.run<std_es>();
    CHECK(calls > 0);
  }

  SUBCASE("Callback is invoked on new best")
  {
    const auto sum(evo.run<std_es>());
    CHECK(!sum.best().empty());
    CHECK(calls > 0);
  }

  SUBCASE("Reconfiguring with empty config clears callback")
  {
    evo.config({}).run<std_es>();
    CHECK(calls == 0);
  }
}

TEST_CASE_FIXTURE(fixture4, "DE evolution")
{
  using namespace ultra;

  prob.params.population.individuals    = 200;
  prob.params.population.init_subgroups =   1;

  test_evaluator<de::individual> eva(test_evaluator_type::realistic);

  evolution evo(prob, eva);

  const auto sum(evo.run<de_es>());

  CHECK(!sum.best().empty());
  CHECK(eva(sum.best().ind) == doctest::Approx(sum.best().fit));
}

}  // TEST_SUITE
