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

#include "kernel/de/individual.h"
#include "kernel/gp/individual.h"
#include "kernel/gp/primitive/real.h"
#include "kernel/gp/src/holdout_validation.h"
#include "kernel/gp/src/search.h"
#include "kernel/gp/src/variable.h"
#include "kernel/de/numerical_refiner.h"
#include "kernel/random.h"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

#include <atomic>
#include <limits>
#include <memory>
#include <sstream>
#include <stop_token>
#include <utility>
#include <vector>

namespace
{

struct training_probe
{
  using individual_t = ultra::gp::individual;
  using fitness_t = double;

  unsigned &preparations;
  unsigned &clears;

  void prepare_training() { ++preparations; }
  void clear() const noexcept { ++clears; }
  [[nodiscard]] double operator()(const individual_t &) const { return 0.0; }
};

class changing_validation final : public ultra::validation_strategy
{
public:
  ultra::evaluation_context training_setup(unsigned run) override
  {
    return run == 1 ? ultra::evaluation_context::changed
                    : ultra::evaluation_context::unchanged;
  }

  ultra::evaluation_context shake(unsigned generation) override
  {
    return generation == 1 ? ultra::evaluation_context::changed
                           : ultra::evaluation_context::unchanged;
  }

  bool validation_setup(unsigned) override { return false; }

  std::unique_ptr<ultra::validation_strategy> clone() const override
  { return std::make_unique<changing_validation>(*this); }
};

class initialisation_probe : public ultra::validation_strategy
{
public:
  explicit initialisation_probe(std::vector<ultra::random::engine_t> &states)
    : states_(states)
  {
  }

  ultra::evaluation_context training_setup(unsigned) override
  {
    states_.push_back(ultra::random::engine());
    return ultra::evaluation_context::unchanged;
  }

  ultra::evaluation_context shake(unsigned) noexcept override
  { return ultra::evaluation_context::unchanged; }

  bool validation_setup(unsigned) noexcept override { return false; }

  std::unique_ptr<ultra::validation_strategy> clone() const override
  { return std::make_unique<initialisation_probe>(*this); }

private:
  std::vector<ultra::random::engine_t> &states_;
};

}  // namespace

TEST_SUITE("src::search")
{

TEST_CASE("Search prepares training initially and on context changes")
{
  using namespace ultra;

  random::engine().seed(73);
  std::istringstream training("-2.0, -1.0\n0.0, 0.0\n2.0, 1.0\n4.0, 2.0\n");
  src::problem prob(training);
  prob.insert<real::add>();
  prob.params.evolution.generations = 2;
  prob.params.population.individuals = 10;
  prob.params.population.init_subgroups = 1;

  unsigned preparations {}, clears {};
  basic_search<std_es, training_probe> s(prob, {preparations, clears});
  std::vector<unsigned> runs_per_call {2};
  std::vector<unsigned> expected_preparations {1, 1};
  std::vector<unsigned> expected_clears {0, 0};
  SUBCASE("Unchanged training") {}
  SUBCASE("Separate calls prepare unchanged training without clearing fitness")
  {
    runs_per_call = {1, 1};
    expected_preparations = {1, 2};
  }
  SUBCASE("Installing holdout clears the cache before the first run")
  {
    s.validation_strategy<src::holdout_validation>(prob);
    CHECK(clears == 1);
    expected_clears = {1, 1};
  }
  SUBCASE("The second run and the second generation change the context")
  {
    s.validation_strategy(changing_validation{});
    CHECK(clears == 1);
    expected_preparations = {2, 4};
    expected_clears = {2, 4};
  }

  std::vector<unsigned> preparation_counts, clear_counts;
  search_reporter<double> reporter;
  reporter.result = [&](const auto &)
  {
    preparation_counts.push_back(preparations);
    clear_counts.push_back(clears);
  };
  s.reporter(reporter);
  for (const auto runs : runs_per_call)
    CHECK(s.run(runs).runs() == runs);
  CHECK(preparation_counts == expected_preparations);
  CHECK(clear_counts == expected_clears);
}

TEST_CASE_TEMPLATE("Metric selection preserves fitness and respects the problem type",
                   E, ultra::src::search<>::class_evaluator_t,
                   ultra::src::search<>::reg_evaluator_t)
{
  using namespace ultra;
  using flags = src::metric_flags;

  constexpr bool classification(std::same_as<E, src::search<>::class_evaluator_t>);

  std::istringstream training(classification
    ? "A,0.0\nB,1.0\nA,0.1\nB,0.9\n"
    : "-2.0,-1.0\n0.0,0.0\n2.0,1.0\n4.0,2.0\n");
  src::problem prob(training);
  const auto *add(prob.insert<real::add>());
  src::variable x(0, "X0");
  const gp::individual ind({{add, {&x, &x}}});

  using base = src::basic_search<std_es, E>;
  struct probe : base
  {
    using base::base;
    using base::calculate_metrics;
  };

  const auto score([&](flags metrics)
  {
    return probe(prob, metrics).calculate_metrics(ind);
  });
  const auto baseline(score(flags::nothing));
  REQUIRE(baseline.fitness.has_value());
  CHECK_FALSE(baseline.accuracy);
  CHECK_FALSE(baseline.r2);

  const auto defaults(probe(prob).calculate_metrics(ind));
  CHECK(defaults.fitness == baseline.fitness);
  CHECK(defaults.accuracy.has_value() == classification);
  CHECK(defaults.r2.has_value() == !classification);
  CHECK(score(flags::everything) == defaults);
  CHECK(score(flags::accuracy) == (classification ? defaults : baseline));
  CHECK(score(flags::r2) == (classification ? baseline : defaults));
}

TEST_CASE("Success thresholds enable disabled metrics")
{
  using namespace ultra;

  random::engine().seed(73);
  std::istringstream training;
  model_measurements<double> threshold;
  SUBCASE("Classification requires accuracy")
  {
    training.str("A,0.0\nB,1.0\nA,0.1\nB,0.9\n");
    threshold.accuracy = 0.0;
  }
  SUBCASE("Regression requires R2")
  {
    training.str("-2.0,-1.0\n0.0,0.0\n2.0,1.0\n4.0,2.0\n");
    threshold.r2 = std::numeric_limits<double>::lowest();
  }

  src::problem prob(training);
  prob.insert<real::add>();
  prob.params.evolution.generations = 1;
  prob.params.population.individuals = 10;
  prob.params.population.init_subgroups = 1;

  src::search s(prob, src::metric_flags::nothing);
  const auto stats(s.reporter({}).run(1, threshold));
  REQUIRE(stats.runs() == 1);
  const auto &m(stats.best_measurements());
  CHECK(m.accuracy.has_value() == threshold.accuracy.has_value());
  CHECK(m.r2.has_value() == threshold.r2.has_value());
  CHECK(stats.success_rate(threshold) == doctest::Approx(1.0));
}

TEST_CASE("Search reports evolution and measurements to the same observer")
{
  using namespace ultra;

  random::engine().seed(73);
  std::istringstream training("-1.0, -1.0\n1.0, 0.0\n3.0, 1.0\n5.0, 2.0\n");
  src::problem prob(training);
  prob.insert<real::add>();
  prob.params.evolution.generations = 1;
  prob.params.population.individuals = 10;
  prob.params.population.init_subgroups = 1;

  src::search s(prob);
  unsigned phases {1};
  SUBCASE("Training only") {}
  SUBCASE("Training and validation")
  {
    s.validation_strategy<src::holdout_validation>(prob);
    phases = 2;
  }
  SUBCASE("Training and polymorphic validation")
  {
    src::holdout_validation hv(prob);
    const ultra::validation_strategy &vs(hv);
    s.validation_strategy(vs);
    phases = 2;
  }

  unsigned results {0};
  s.config({.tag = "test"}).reporter([&, completed = 0u](const auto &snapshot) mutable
  {
    CHECK(snapshot.tag == "test");
    if constexpr (requires { snapshot.event; })
    {
      if (snapshot.event == progress_event::completed)
        ++completed;
    }
    else
    {
      CHECK(snapshot.run == results);
      CHECK(completed == results + 1);
      CHECK(snapshot.measurements.size() == phases);
      for (const auto &m : snapshot.measurements)
      {
        CHECK(m.fitness.has_value());
        CHECK(m.r2.has_value());
        CHECK_FALSE(m.accuracy);
      }
      ++results;
    }
  });

  const auto stats(s.run(2));
  REQUIRE(stats.runs() == 2);
  const auto dataset(phases == 2 ? src::dataset_t::validation
                                 : src::dataset_t::training);
  for (const auto &run : stats.run_summaries())
  {
    const auto predictor(s.predictor(run.best_individual));
    REQUIRE(run.best_measurements.r2);
    CHECK(*run.best_measurements.r2
          == doctest::Approx(src::metrics::r2(*predictor, prob.data[dataset])));
  }
  CHECK(results == 2);
  CHECK(s.reporter({}).config({.tag = "silent"}).run().runs() == 1);
  CHECK(results == 2);
}

TEST_CASE("User stops through the search facade apply to each run")
{
  using namespace ultra;

  std::istringstream training("-2.0, -1.0\n0.0, 0.0\n2.0, 1.0\n4.0, 2.0\n");
  src::problem prob(training);
  prob.insert<real::add>();
  prob.params.evolution.generations = 2;
  prob.params.population.individuals = 10;
  prob.params.population.init_subgroups = 1;

  unsigned generations {0};
  bool stop {false};
  const auto count_generations([&](const auto &, const auto &)
  {
    ++generations;
    stop = true;
  });

  src::search s(prob);
  s.reporter({}).config({
    .after_generation = count_generations,
    .user_stop = [&] { return std::exchange(stop, false); }
  });

  SUBCASE("Each run stops after its first generation")
  {
    CHECK(s.run(2).runs() == 2);
    CHECK(generations == 2);
  }

  SUBCASE("External cancellation stops the current run and skips later runs")
  {
    random::engine().seed(42);
    std::stop_source source;
    s.config({
      .after_generation = [&](const auto &, const auto &)
      {
        ++generations;
        source.request_stop();
      },
      .stop_token = source.get_token()
    });

    CHECK(s.run(2).runs() == 1);
    CHECK(generations == 1);
  }

  SUBCASE("Clearing the predicate restores the default")
  {
    CHECK(s.config({.after_generation = count_generations}).run(2).runs()
          == 2);
    CHECK(generations == 4);
  }
}

TEST_CASE("Common random numbers through the search facade")
{
  using namespace ultra;

  std::string data("-2.0, -1.0\n0.0, 0.0\n2.0, 1.0\n4.0, 2.0\n");
  bool classification(false);
  SUBCASE("Regression") {}
  SUBCASE("Classification")
  {
    data = "A, -1.0\nA, 0.0\nB, 1.0\nB, 2.0\n";
    classification = true;
  }

  std::vector<random::engine_t> states;
  random::engine().seed(73);

  for (unsigned i(0); i < 2; ++i)
  {
    random::engine().discard(17);

    std::istringstream training(data);
    src::problem prob(training);
    REQUIRE(prob.classification() == classification);
    prob.insert<real::add>();
    prob.insert<real::mul>();
    prob.params.common_random_numbers = true;
    prob.params.evolution.generations = 1;
    prob.params.population.individuals = 10;
    prob.params.population.init_subgroups = 1;

    src::search s(prob);
    s.validation_strategy<initialisation_probe>(states).reporter({});
    CHECK(s.run(2).runs() == 2);
  }

  REQUIRE(states.size() == 4);
  CHECK(states[0] == states[2]);
  CHECK(states[1] == states[3]);
  CHECK(states[0] != states[1]);
}

TEST_CASE("Symbolic regression - single variable")
{
  using namespace ultra;

  log::reporting_level = log::lWARNING;

  // The target function is `x + sin(x)`.
  std::istringstream training(R"(
    -9.456,-10.0
    -8.989, -8.0
    -5.721, -6.0
    -3.243, -4.0
    -2.909, -2.0
     0.000,  0.0
     2.909,  2.0
     3.243,  4.0
     5.721,  6.0
     8.989,  8.0
  )");

  // Reading input data.
  src::problem prob(training);
  CHECK(prob.variables() == 1);
  CHECK(!prob.classification());

  // Setting up symbols.
  prob.insert<real::sin>();
  prob.insert<real::cos>();
  prob.insert<real::add>();
  prob.insert<real::sub>();
  prob.insert<real::div>();
  prob.insert<real::mul>();
  CHECK(prob.ready());

  // Searching.
  src::search s(prob);
  const auto result(s.run(8));

  const auto holder(s.predictor(result.best_individual()));
  const auto &predictor(*holder);

  REQUIRE(predictor.is_valid());

  const std::vector<std::pair<double, double>> test =
  {
    {-3.2431975, -4.0},
    {-2.9092974, -2.0},
    { 0.0000000,  0.0},
    { 2.9092974,  2.0},
    { 3.2431975,  4.0}
  };

  for (const auto &[out, in] : test)
  {
    const auto v(predictor({in}));
    REQUIRE(has_value(v));
    CHECK(std::get<D_DOUBLE>(v) == doctest::Approx(out).epsilon(1e-4));
  }
}

TEST_CASE("Symbolic regression - multiple variables")
{
  using namespace ultra;

  log::reporting_level = log::lWARNING;

  // The target function is `ln(x*x + y*y)`
  std::istringstream training(R"(
    -2.079, 0.25, 0.25
    -0.693, 0.50, 0.50
     0.693, 1.00, 1.00
     0.000, 0.00, 1.00
     0.000, 1.00, 0.00
     1.609, 1.00, 2.00
     1.609, 2.00, 1.00
     2.079, 2.00, 2.00
  )");

  // Reading input data.
  src::problem prob(training);
  CHECK(prob.variables() == 2);
  CHECK(!prob.classification());

  // Setting up symbols.
  prob.insert<real::sin>();
  prob.insert<real::add>();
  prob.insert<real::sub>();
  prob.insert<real::mul>();
  prob.insert<real::ln>();
  CHECK(prob.ready().has_value());

  // Searching.
  src::search s(prob);
  const auto result(s.run(8));

  const auto holder(s.predictor(result.best_individual()));
  const auto &predictor(*holder);

  REQUIRE(predictor.is_valid());

  const std::vector<std::pair<double, std::vector<value_t>>> test =
  {
    { 2.07944, { 2.0, 2.0}},
    { 1.60944, { 2.0, 1.0}},
    { 1.60944, { 1.0, 2.0}},
    { 0.00000, { 1.0, 0.0}},
    { 0.69315, { 1.0, 1.0}}
  };

  for (const auto &[out, in] : test)
  {
    const auto v(predictor(in));
    REQUIRE(has_value(v));
    CHECK(std::get<D_DOUBLE>(v) == doctest::Approx(out).epsilon(1e-4));
  }
}

TEST_CASE("Refinement callback dispatches by problem type")
{
  using namespace ultra;

  log::reporting_level = log::lWARNING;

  SUBCASE("Regression evaluator")
  {
    std::istringstream training(R"(
      -1.0, -1.0
       0.0,  0.0
       1.0,  1.0
    )");

    src::problem prob(training);
    prob.setup_symbols();

    src::search s(prob);

    std::atomic_bool called(false);
    s.refinement([&called]<Evaluator E>(
                   gp::individual &, const E &,
                   const parameters::refinement_parameters &)
                 {
                   called = std::same_as<
                     E, evaluator_proxy<src::search<>::reg_evaluator_t>>;

                   return std::optional<double>();
                 });

    prob.params.refinement.fraction = 1.0;
    prob.params.refinement.stagnation_threshold = 0;
    prob.params.refinement.cooldown = 0;
    prob.params.evolution.generations = 1;
    prob.params.population.init_subgroups = 3;

    s.run(1);

    CHECK(called);

    called = false;
    bool after_gen_called(false);
    s.reporter({}).config({
      .after_generation = [&](const auto &, const auto &)
                          { after_gen_called = true; }
    }).run(1);

    CHECK(called);
    CHECK(after_gen_called);

    s.refinement(
      [](gp::individual &,
         const evaluator_proxy<src::search<>::class_evaluator_t> &,
         const parameters::refinement_parameters &)
      { return std::optional<double>(); });

    called = false;
    s.run(1);

    CHECK_FALSE(called);
  }

  SUBCASE("Classification evaluator")
  {
    std::istringstream training(R"(
      A, 0.0
      B, 1.0
      A, 0.1
      B, 0.9
    )");

    src::problem prob(training);
    CHECK(prob.classification());
    prob.setup_symbols();

    src::search s(prob);

    std::atomic_bool called(false);
    s.refinement([&called]<Evaluator E>(
                   gp::individual &, const E &,
                   const parameters::refinement_parameters &)
                 {
                   called = std::same_as<
                     E, evaluator_proxy<src::search<>::class_evaluator_t>>;

                   return std::optional<double>();
                 });

    prob.params.refinement.fraction = 1.0;
    prob.params.refinement.stagnation_threshold = 0;
    prob.params.refinement.cooldown = 0;
    prob.params.evolution.generations = 1;
    prob.params.population.init_subgroups = 3;

    s.run(1);

    CHECK(called);

    s.refinement(
      [](gp::individual &,
         const evaluator_proxy<src::search<>::reg_evaluator_t> &,
         const parameters::refinement_parameters &)
      { return std::optional<double>(); });

    called = false;
    s.run(1);

    CHECK_FALSE(called);
  }
}

}  // TEST_SUITE
