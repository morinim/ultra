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

#if !defined(ULTRA_EVOLUTION_H)
#define      ULTRA_EVOLUTION_H

#include "kernel/console_reporter.h"
#include "kernel/evolution_callbacks.h"
#include "kernel/evolution_reporting.h"
#include "kernel/evolution_strategy.h"
#include "kernel/layered_population.h"
#include "kernel/refiner.h"
#include "kernel/search_log.h"

#include "utility/thread_pool.h"
#include "utility/timer.h"

#include <atomic>
#include <future>
#include <string>
#include <utility>
#include <vector>

namespace ultra
{

namespace internal
{
struct progress_tracker;
}

///
/// The evolution class orchestrates the iterative improvement of a population
/// of candidate solutions over multiple generations.
///
/// \tparam E evaluator type used to score individuals
///
/// It is parameterised by an `Evaluator`, from which it derives:
/// - the individual representation;
/// - the fitness type;
/// - the evaluation semantics.
///
/// The evolution process is strategy-driven: the actual evolutionary operators
/// (selection, variation, replacement) are delegated to an evolution strategy
/// supplied as a template parameter to \c run().
///
/// ### Responsibilities
/// - Initialise and validate the population.
/// - Execute the evolutionary loop across generations.
/// - Dispatch parallel tasks to evolve subpopulations.
/// - Monitor progress and termination conditions.
/// - Collect summary statistics and optional logs.
/// - Invoke user-defined hooks and callbacks.
///
/// ### Concurrency model
/// Evolution supports parallel execution through a thread pool. Each
/// generation may evolve multiple subpopulations concurrently, while
/// cooperative cancellation is handled via `std::stop_source`.
///
/// ### Customisation points
/// Users can customise behaviour via:
/// - evolution strategies;
/// - per-generation callbacks;
/// - shake functions;
/// - logging facilities;
/// - user stop predicates and external stop sources.
///
/// \see layered_population
/// \see evolution_strategy
///
template<Evaluator E>
class evolution
{
public:
  using individual_t = evaluator_individual_t<E>;
  using fitness_t = evaluator_fitness_t<E>;

  using after_generation_callback_t =
    ultra::after_generation_callback_t<individual_t, fitness_t>;
  using refinement_callback_t = ultra::refinement_callback_t<E>;
  using reporter_callback_t = ultra::reporter_callback_t<fitness_t>;
  using on_new_best_callback_t =
    ultra::on_new_best_callback_t<individual_t, fitness_t>;

  // ---- Constructor ----
  explicit evolution(const problem &, E &);

  // ---- Run ----
  template<template<class> class ES>
  summary<individual_t, fitness_t> run();

  // ---- Callback and configuration methods ----
  evolution &after_generation(after_generation_callback_t);
  evolution &logger(search_log &);
  evolution &refinement(refinement_callback_t);
  evolution &reporter(reporter_callback_t);
  evolution &on_new_best(on_new_best_callback_t);
  evolution &shake_function(shake_function_callback_t);
  evolution &stop_source(std::stop_source);
  evolution &tag(const std::string &);
  evolution &user_stop(user_stop_callback_t);

  // ---- Misc ----
  [[nodiscard]] bool is_valid() const;

private:
  static constexpr std::chrono::milliseconds poll_interval {50};
  static constexpr std::chrono::seconds report_interval {2};

  // ---- Private methods ----
  template<Population P> [[nodiscard]] bool perform_refinement(
    P &, internal::progress_tracker &);
  void report(progress_event, internal::progress_tracker &,
              const fitness_t &) const;
  template<Population P> [[nodiscard]] auto refinement_tournament(const P &);

  [[nodiscard]] bool should_stop() const;

  // ---- Data members ----
  layered_population<individual_t> pop_;
  E &eva_;

  summary<individual_t, fitness_t> sum_ {};

  shake_function_callback_t shake_ {};

  after_generation_callback_t after_generation_callback_ {};
  refinement_callback_t refinement_callback_ {};
  user_stop_callback_t user_stop_callback_ {};

  mutable search_log *search_log_ {nullptr};
  std::stop_source external_stop_source_ {std::nostopstate};

  std::string tag_ {};
  reporter_callback_t reporter_ {console_reporter{}};
};

#include "kernel/evolution.tcc"
}  // namespace ultra

#endif  // include guard
