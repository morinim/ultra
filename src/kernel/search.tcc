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

#if !defined(ULTRA_SEARCH_H)
#  error "Don't include this file directly, include the specific .h instead"
#endif

#if !defined(ULTRA_SEARCH_TCC)
#define      ULTRA_SEARCH_TCC

///
/// \param[in] prob the problem we're working on. The lifetime of `prob`
///                 must exceed lifetime of `this` class
/// \param[in] eva  evaluator used during evolution to build the evaluator
///                 proxy
///
template<template<class> class ES, Evaluator E>
basic_search<ES, E>::basic_search(problem &prob, E eva)
  : eva_(std::move(eva), prob.params.cache.size), prob_(prob)
{
  Ensures(is_valid());
}

///
/// Tunes the parameters and loads a compatible fitness cache, if configured.
/// Called once per invocation of `run()`, before the first training setup.
///
template<template<class> class ES, Evaluator E>
void basic_search<ES, E>::init(const model_measurements<fitness_t> &)
{
  tune_parameters();

  if (!load())
    ultraINFO("Init continues without cache");
}

///
/// Sets the observer for evolution progress and run results.
/// Both snapshot types are delivered synchronously by the thread executing
/// `run()`. Use `reporter({})` to disable both or `reporter(console_reporter{})`
/// to restore console output.
///
template<template<class> class ES, Evaluator E>
basic_search<ES, E> &basic_search<ES, E>::reporter(search_reporter<fitness_t> r)
{
  reporter_ = std::move(r);
  return *this;
}

///
/// Sets a callback function used to locally refine individuals.
///
/// \param[in] f refinement backend callback
/// \return      a reference to *this* object (method chaining / fluent
///              interface)
///
template<template<class> class ES, Evaluator E>
basic_search<ES, E> &basic_search<ES, E>::refinement(refinement_callback_t f)
{
  refinement_callback_ = std::move(f);
  return *this;
}

///
/// Sets the evolution configuration.
///
/// \param[in] ec configuration settings
/// \return       reference to `*this` object (method chaining / fluent
///               interface)
///
/// Replaces any previous configuration: fields omitted in `ec` revert to
/// their defaults.
///
template<template<class> class ES, Evaluator E>
basic_search<ES, E> &basic_search<ES, E>::config(evolution_config_t ec)
{
  Expects(!ec.logger || ec.logger->is_valid());

  config_ = std::move(ec);
  return *this;
}

///
/// Tries to tune search parameters for the current problem.
///
/// General scheme:
/// - honour user specified parameters;
/// - try to derive meaningful values when possible (directly here or via
///   `ES<E>::shape()`);
/// - fall back to very general values from `parameters::init()`.
///
template<template<class> class ES, Evaluator E>
void basic_search<ES, E>::tune_parameters()
{
  auto &params(prob_.params);

  // The `shape` function modifies the default parameters with
  // strategy-specific values.
  const auto dflt(ES<E>::shape(parameters().init()));
  assert(!dflt.needs_init());

  // User specified values are constraints.
  const auto constrained(params);

  params.fill_undefined_from(dflt);

  if (!constrained.evolution.mate_zone)
    params.evolution.mate_zone =
      std::max<std::size_t>(params.population.individuals / 5, 4);

  Ensures(params.is_valid(true));
}

///
/// Executes a given number of evolutionary-runs possibly saving good runs.
///
/// \param[in] n         number of runs
/// \param[in] threshold used to identify successfully learned (matched,
///                      classified, resolved...) examples
/// \return              a summary of the search
///
template<template<class> class ES, Evaluator E>
search_stats<typename basic_search<ES, E>::individual_t,
             typename basic_search<ES, E>::fitness_t>
basic_search<ES, E>::run(unsigned n,
                         const model_measurements<fitness_t> &threshold)
{
  init(threshold);

  shake_function_callback_t shake([this](unsigned g)
  {
    const auto context(vs_->shake(g));
    if (context == evaluation_context::changed)
      eva_.prepare_training();
    return context;
  });
  search_stats<individual_t, fitness_t> stats;

  for (unsigned r(0); r < n && !config_.stop_token.stop_requested(); ++r)
  {
    if (prob_.params.common_random_numbers)
      ultra::random::engine().seed(r + 1);  // deterministic sequence per run

    {
      const auto context(vs_->training_setup(r));
      if (context == evaluation_context::changed)
        eva_.clear();

      // Training data may have changed since evaluator construction.
      if (!r || context == evaluation_context::changed)
        eva_.prepare_training();
    }

    evolution evo(prob_, eva_);
    evo.reporter(reporter_.progress)
       .config(config_)
       .refinement(refinement_callback_)
       .shake_function(shake);

    const auto run_summary(evo.template run<ES>());

    if (const auto prg(run_summary.best().ind); !prg.empty())
    {
      search_snapshot<fitness_t> snapshot
      {
        .tag = config_.tag,
        .run = r,
        .measurements = {calculate_metrics(prg)}
      };

      if (vs_->validation_setup(r))
        snapshot.measurements.push_back(calculate_metrics(prg));

      if (reporter_.result)
        reporter_.result(snapshot);

      // Update the search statistics (possibly using the validation setup).
      stats.update(prg, snapshot.measurements.back(), run_summary.elapsed);
    }

    if (config_.logger)
      config_.logger->save_summary(stats, threshold);
  }

  return stats;
}

///
/// Calculates and stores the fitness of the best individual so far.
///
/// \param[in] prg best individual from the evolution run just finished
/// \return        measurements about the individual
///
/// Specializations of this method can calculate further / distinct
/// problem-specific metrics regarding the candidate solution.
///
/// If a validation set / simulation is available, it's used for the
/// calculations.
///
template<template<class> class ES, Evaluator E>
model_measurements<typename basic_search<ES, E>::fitness_t>
basic_search<ES, E>::calculate_metrics(const individual_t &prg) const
{
  model_measurements<fitness_t> ret;

  // `calculate_metrics` is called after an environment-switch and must not use
  // a cached value (so using `core()`).
  ret.fitness = eva_.core()(prg);

  return ret;
}

///
/// Builds and installs the validation strategy, clearing cached fitness
/// because construction may have repartitioned the data.
///
/// \param[in] args parameters for the validation strategy
/// \return         a reference to the search class (used for method chaining)
///
template<template<class> class ES, Evaluator E>
template<ValidationStrategy V, class... Args>
basic_search<ES, E> &basic_search<ES, E>::validation_strategy(Args && ...args)
{
  vs_ = std::make_unique<V>(std::forward<Args>(args)...);
  eva_.clear();
  return *this;
}

///
/// Installs a copy of the validation strategy and clears cached fitness.
///
/// \param[in] vs a validation strategy
/// \return       reference to the search class (used for method chaining)
///
template<template<class> class ES, Evaluator E>
basic_search<ES, E> &basic_search<ES, E>::validation_strategy(
  const ultra::validation_strategy &vs)
{
  vs_ = vs.clone();
  eva_.clear();
  return *this;
}

///
/// Loads the saved evaluation cache from a file (if available).
///
/// \return `true` if the object is correctly loaded
///
/// \remark
/// This restores only the proxy cache, not the complete evaluator state.
/// Cache files are trusted to be compatible with the current problem.
///
template<template<class> class ES, Evaluator E>
bool basic_search<ES, E>::load()
{
  const auto &file(prob_.params.cache.serialization_file);

  if (file.empty())
    return true;

  if (!prob_.params.cache.size)
  {
    ultraINFO("Cache size is 0; skipping cache load from {}", file.string());
    return false;
  }

  std::ifstream in(file);
  if (!in)
  {
    ultraWARNING("Cannot open cache file {}", file.string());
    return false;
  }

  if (!eva_.load_cache(in))
  {
    ultraWARNING("Cannot load cache from {}", file.string());
    return false;
  }

  ultraINFO("Loaded cache from {}", file.string());
  return true;
}

///
/// \return `true` if the object passes the internal consistency check
///
template<template<class> class ES, Evaluator E>
bool basic_search<ES, E>::is_valid() const
{
  return true;
}

#endif  // include guard
