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
#  error "Don't include this file directly, include the specific .h instead"
#endif

#if !defined(ULTRA_EVOLUTION_TCC)
#define      ULTRA_EVOLUTION_TCC

namespace internal
{

struct progress_tracker
{
  evolution_phase run_phase {evolution_phase::evolution};

  std::atomic<unsigned> planned_steps {0};
  std::atomic<unsigned> completed_steps {0};

  timer from_start {};
  timer from_last_msg {};

  std::size_t helpers {0};

  void start_phase(evolution_phase phase, unsigned planned = 0) noexcept
  {
    run_phase = phase;
    planned_steps.store(planned, std::memory_order_relaxed);
    completed_steps.store(0, std::memory_order_relaxed);
  }

  [[nodiscard]] auto steps() const noexcept
  {
    const auto completed(completed_steps.load(std::memory_order_relaxed));
    const auto planned(planned_steps.load(std::memory_order_relaxed));
    return std::pair(std::max(planned, completed), completed);
  }
};

class refinement_schedule
{
public:
  explicit refinement_schedule(const parameters::refinement_parameters &rp)
    : rp_(rp)
  {
  }

  [[nodiscard]] bool ready(unsigned stagnation) const noexcept
  {
    return cooldown_left_ == 0 && stagnation >= rp_.stagnation_threshold;
  }

  void after_refinement_attempt(bool performed) noexcept
  {
    if (performed)
      cooldown_left_ = rp_.cooldown;
  }

  void tick() noexcept
  {
    if (cooldown_left_)
      --cooldown_left_;
  }

private:
  const parameters::refinement_parameters &rp_;

  unsigned cooldown_left_ {};
};

/// Manages a reusable pool and observes the outcome of each submitted task.
///
/// A completed batch is both pool-quiescent and cleared of its futures. Any
/// task exception is propagated only after every future in the batch has been
/// observed.
class task_group
{
public:
  /// Constructs a task group with the specified number of workers.
  ///
  /// \param[in] workers number of worker threads
  explicit task_group(std::size_t workers) : pool_(workers)
  {
    Expects(workers);
  }

  /// Submits a void task to the current batch.
  template<class F, class... Args>
  requires std::same_as<std::invoke_result_t<F, Args...>, void>
  void submit(F &&f, Args&&... args)
  {
    tasks_.push_back(pool_.submit(std::forward<F>(f),
                                  std::forward<Args>(args)...));
  }

  /// Waits for pool quiescence and propagates the first task exception.
  void wait()
  {
    pool_.wait();
    rethrow_exceptions();
  }

  /// Waits for pool quiescence or until the timeout expires.
  ///
  /// \param[in] timeout maximum time to wait
  /// \return            `true` if the batch completed; `false` on timeout
  ///
  /// A completed batch is observed and cleared before this function returns.
  /// If one or more tasks failed, the first exception is rethrown instead of
  /// returning `true`. A timed-out batch remains unchanged.
  template<class Rep, class Period>
  [[nodiscard]] bool wait_for(const std::chrono::duration<Rep, Period> &timeout)
  {
    if (!pool_.wait_for(timeout))
      return false;

    rethrow_exceptions();
    return true;
  }

private:
  void rethrow_exceptions()
  {
    std::exception_ptr first_exception;

    for (auto &task : tasks_)
      try
      {
        task.get();
      }
      catch (...)
      {
        if (!first_exception)
          first_exception = std::current_exception();
      }

    tasks_.clear();

    if (first_exception)
      std::rethrow_exception(first_exception);
  }

  ultra::thread_pool pool_;
  std::vector<std::future<void>> tasks_ {};
};

///
/// Configures parallel dataset evaluation for an evaluator.
///
/// \param[in]     allocated                   number of concurrent worker tasks
/// \param[in]     min_samples_per_eval_thread minimum number of samples per
///                                            thread
/// \param[in,out] eva                         evaluator instance to configure
/// \return                                    number of helper threads assigned,
///                                            or `0` if unsupported or disabled
///
/// Distributes surplus hardware thread capacity among the allocated tasks and
/// forwards the configuration to the evaluator if supported.
///
template<Evaluator E>
[[nodiscard]] std::size_t set_evaluator_parallelism(
  std::size_t allocated, std::size_t min_samples_per_eval_thread, E &eva)
{
  if constexpr (requires { eva.set_parallel_evaluation(0, 0); })
  {
    const auto capacity(hardware_threads());
    const auto helpers(allocated && allocated < capacity ?
                       (capacity - allocated) / allocated : 0);

    ultraDEBUG("Configure evaluator's parallelism to {}", helpers);
    if (eva.set_parallel_evaluation(helpers, min_samples_per_eval_thread))
      return helpers;
  }

  return 0;
}

}  // namespace internal

///
/// Construct an evolution object.
///
/// \param[in] prob problem definition and evolutionary parameters
/// \param[in] eva  evaluator used to compute fitness values
///
/// Initialises the population according to the supplied problem description
/// and stores a reference to the evaluator.
///
template<Evaluator E>
evolution<E>::evolution(const problem &prob, E &eva) : pop_(prob), eva_(eva)
{
  Ensures(is_valid());

  ultraDEBUG("Creating a new instance of evolution class");
}

///
/// Checks whether the generation limit has been reached or the user has
/// requested a stop. The run loop handles external cancellation separately.
///
template<Evaluator E>
bool evolution<E>::should_stop() const
{
  const auto planned_generations(pop_.problem().params.evolution.generations);
  Expects(planned_generations);

  return sum_.generation >= planned_generations
         || (user_stop_callback_ && user_stop_callback_());
}

///
/// Collects progress information, constructs an `evolution_snapshot`,
/// dispatches it to the reporter, and updates notification timing where
/// appropriate.
///
template<Evaluator E>
void evolution<E>::report(progress_event e,
                          internal::progress_tracker &pt,
                          const fitness_t &f) const
{
  if (pt.run_phase == evolution_phase::evolution)
    pt.from_last_msg.restart();

  if (!reporter_)
    return;

  const auto [planned, completed] = pt.steps();

  reporter_(
  {
    .tag = tag_,
    .event = e,
    .phase = pt.run_phase,
    .generation = sum_.generation,
    .layers = pop_.layers(),
    .helpers = pt.helpers,
    .planned_steps = planned,
    .completed_steps = completed,
    .elapsed =
      (e == progress_event::completed) ? sum_.elapsed : pt.from_start.elapsed(),
    .fitness = f
  });
}

///
/// Attaches a search logger.
///
/// \param[in] sl logger instance
/// \return       reference to *this* object (fluent interface)
///
/// When set, the logger records snapshots of the population and summary data
/// at the end of each generation.
///
/// \remark Logging is disabled by default.
///
template<Evaluator E>
evolution<E> &evolution<E>::logger(search_log &sl)
{
  search_log_ = &sl;
  return *this;
}

///
/// Sets the progress reporter.
///
/// \param[in] f progress callback. An empty callback disables reporting
/// \return      reference to `this` object (fluent interface)
///
/// By default, progress is reported through `console_reporter`.
/// Notifications are delivered synchronously by the thread executing
/// `run()`.
///
template<Evaluator E>
evolution<E> &evolution<E>::reporter(reporter_callback_t f)
{
  reporter_ = std::move(f);
  return *this;
}

template<Evaluator E>
evolution<E> &evolution<E>::refinement(refinement_callback_t f)
{
  refinement_callback_ = std::move(f);
  return *this;
}

///
/// Assigns an identification tag.
///
/// \param[in] t tag string
/// \return      reference to *this* object (fluent interface)
///
/// The tag is used in progress reporting to distinguish multiple concurrent
/// evolution instances.
///
template<Evaluator E>
evolution<E> &evolution<E>::tag(const std::string &t)
{
  tag_ = t;
  return *this;
}

///
/// Sets a per-generation shake function.
///
/// \param[in] f shake function
/// \return      reference to *this* object (fluent interface)
///
/// The shake function is invoked at the beginning of each generation and can
/// be used to dynamically alter the problem environment (e.g. data resampling,
/// noise injection...).
///
template<Evaluator E>
evolution<E> &evolution<E>::shake_function(shake_function_callback_t f)
{
  shake_ = std::move(f);
  return *this;
}

///
/// Registers a callback executed after each generation.
///
/// \param[in] f callback function
/// \return      a reference to *this* object (fluent interface)
///
template<Evaluator E>
evolution<E> &evolution<E>::after_generation(after_generation_callback_t f)
{
  after_generation_callback_ = std::move(f);
  return *this;
}

template<Evaluator E>
evolution<E> &evolution<E>::on_new_best(on_new_best_callback_t f)
{
  sum_.on_new_best(std::move(f));
  return *this;
}

///
/// Sets an external stop source.
///
/// \param[in] ss stop source
/// \return       reference to *this* object (fluent interface)
///
/// Enables cooperative cancellation of the evolutionary process from another
/// execution context.
///
template<Evaluator E>
evolution<E> &evolution<E>::stop_source(std::stop_source ss)
{
  external_stop_source_ = ss;
  return *this;
}

///
/// Sets the predicate for stopping the current evolution.
///
/// \param[in] f predicate returning `true` to stop, or empty to disable polling
/// \return      a reference to *this* object (fluent interface)
///
/// The thread executing `run()` polls the predicate before each generation
/// and while waiting for evolution tasks. Polling is disabled by default.
/// A user stop leaves the external stop source unchanged.
///
/// To restore the previous behaviour of pressing `.` to stop the current run,
/// call `evo.user_stop([] { return ultra::console.user_stop(); });`.
///
template<Evaluator E>
evolution<E> &evolution<E>::user_stop(user_stop_callback_t f)
{
  user_stop_callback_ = std::move(f);
  return *this;
}

///
/// Selects a candidate individual for refinement by tournament selection.
///
/// \param[in] ref_pop  population subgroup from which the refinement candidate
///                     is selected
/// \return             coordinate of the selected individual
///
/// A number of random individuals are sampled from the refinement population
/// and evaluated. The coordinate of the individual with the best fitness is
/// returned.
///
/// This biases numerical refinement towards promising individuals while still
/// preserving a stochastic component in the choice of candidates.
///
template<Evaluator E>
template<Population P>
auto evolution<E>::refinement_tournament(const P &ref_pop)
{
  const auto &params(pop_.problem().params);
  const auto t_size(params.refinement.tournament_size
                    ? params.refinement.tournament_size
                    : params.evolution.tournament_size);
  assert(t_size > 0);
  assert(t_size <= parameters::evolution_parameters::max_tournament_size);

  auto best_coord(random::coord(ref_pop));
  auto best_fit(eva_(ref_pop[best_coord]));

  for (std::size_t i(1); i < t_size; ++i)
  {
    const auto c(random::coord(ref_pop));
    const auto fit(eva_(ref_pop[c]));

    if (fit > best_fit)
    {
      best_coord = c;
      best_fit = fit;
    }
  }

  return best_coord;
}

///
/// Performs refinement on a subset of the population.
///
/// \param[in,out] pt progress tracker
/// \return           `true` if at least one refinement backend invocation
///                   occurred
///
/// Performs a fraction-derived number of tournament draws, then discards
/// duplicate coordinates before refinement. Therefore each selected individual
/// is refined at most once per phase, and the number of backend invocations
/// may be lower than the draw count.
///
template<Evaluator E>
template<Population P>
bool evolution<E>::perform_refinement(P &ref_pop,
                                      internal::progress_tracker &pt)
{
  if (!ref_pop.size())
    return false;

  const auto refinement_fraction(pop_.problem().params.refinement.fraction);
  Expects(in_0_1(refinement_fraction));

  if (issmall(refinement_fraction))
    return false;

  // ********* Select refinement candidates *********
  const auto base_n(
    static_cast<std::size_t>(refinement_fraction * ref_pop.size()));
  const std::size_t n(std::max(base_n, 1uz));

  struct refinement_candidate
  {
    typename P::coord coord;
    individual_t initial;
    scored_individual<individual_t, fitness_t> refined;
  };

  std::vector<refinement_candidate> candidates;
  candidates.reserve(n);

  std::set<typename P::coord> seen;

  for (std::size_t i(0); i < n; ++i)
  {
    const auto coord(refinement_tournament(ref_pop));

    if (seen.insert(coord).second)
      candidates.push_back({coord, ref_pop[coord], {}});
  }

  if (candidates.empty())
    return false;

  // ********* Refine candidates in parallel *********
  pt.start_phase(evolution_phase::refinement,
                 static_cast<unsigned>(candidates.size()));

  const auto threads(std::min(candidates.size(), hardware_threads()));

  pt.helpers = internal::set_evaluator_parallelism(
    threads, pop_.problem().params.min_samples_per_eval_thread, eva_);

  internal::task_group tasks(threads);

  for (std::size_t i(0); i < candidates.size(); ++i)
    tasks.submit(
      [&, i]
      {
        // Suppress backend output here: the evolution loop reports refinement
        // progress and multiple backend instances may run concurrently.
        refiner optimiser(pop_.problem(), false);

        auto ind(candidates[i].initial);

        const auto fit(
          optimiser.optimise(ind, eva_, refinement_callback_));

        if (fit)
          candidates[i].refined = scored_individual(ind, *fit);

        pt.completed_steps.fetch_add(1, std::memory_order_relaxed);
      });

  unsigned last_completed(0);

  const auto report_progress([&]
  {
    const auto completed(
      pt.completed_steps.load(std::memory_order_relaxed));

    if (completed != last_completed)
    {
      report(progress_event::status, pt, sum_.best_fitness());
      last_completed = completed;
    }
  });

  if (reporter_)
  {
    while (!tasks.wait_for(poll_interval))
      report_progress();

    report_progress();
  }
  else
    tasks.wait();

  // Commit refinement results.
  for (const auto &result : candidates)
    if (!result.refined.empty())
    {
      if (sum_.update_if_better(result.refined))
        report(progress_event::new_best, pt, result.refined.fit);

      ref_pop[result.coord] = result.refined.ind;
    }

  // Restore evolution phase and population-layer parallelism.
  pt.run_phase = evolution_phase::evolution;
  pt.helpers = internal::set_evaluator_parallelism(
    pop_.layers(), pop_.problem().params.min_samples_per_eval_thread,
    eva_);

  return true;
}

///
/// The evolutionary core loop.
///
/// \tparam ES evolution strategy template
///
/// \return a summary describing the outcome of the evolutionary search
///
/// Runs the main evolutionary loop using the specified evolution strategy.
/// The loop proceeds generation by generation until a stop condition is met.
///
/// The evolution strategy controls how offspring are generated and inserted
/// into the population, while this class manages scheduling, monitoring,
/// logging, and coordination.
///
/// The returned summary contains partial statistics: fitness-related measures
/// are always computed, while more expensive metrics may be omitted unless
/// explicitly requested elsewhere.
///
/// \see evolution_strategy
/// \see summary
///
template<Evaluator E>
template<template<class> class ES>
summary<typename evolution<E>::individual_t,
        typename evolution<E>::fitness_t> evolution<E>::run()
{
  Expects(sum_.generation == 0);

  const auto &params(pop_.problem().params);

  if (params.needs_init())
    throw std::logic_error("Parameters still contain auto-tune values. "
                           "Call parameters::init() (or use src::search) "
                           "before evolution::run().");

  std::stop_source source;

  // An external stop request immediately requests cancellation on the local
  // source.
  std::stop_callback external_stop_callback(
    external_stop_source_.get_token(),
    [&source] { source.request_stop(); });

  if (source.stop_requested())
    return sum_;

  ES<E> strategy(pop_.problem(), eva_);

  // Last observed best (for progress reporting).
  auto progress_best(sum_.best_fitness());

  internal::progress_tracker pt;
  internal::refinement_schedule ref_sched(params.refinement);

  // Asynchronous population update: each newly generated offspring can replace
  // an individual of the current population (aka steady state population).
  // Asynchronous update permits new individual to contribute to the evolution
  // immediately and can speed up the convergence.
  const auto evolve_subpop(
    [&, stop_token = source.get_token()](auto subpop_it)
    {
      auto evolve(strategy.operations(pop_, subpop_it,
                                      sum_.starting_status()));

      // We must use `safe_size()` because other threads might migrate
      // individuals in this subpopulation.
      auto cycles(subpop_it->safe_size());

      pt.planned_steps.fetch_add(cycles, std::memory_order_relaxed);

      while (cycles--)
        if (!stop_token.stop_requested())
        {
          evolve();
          pt.completed_steps.fetch_add(1, std::memory_order_relaxed);
        }
    });

  const auto report_if_better(
    [&]()
    {
      if (const auto candidate(sum_.best_fitness()); progress_best < candidate)
      {
        progress_best = candidate;
        report(progress_event::new_best, pt, progress_best);
        return true;
      }

      return false;
    });

  ultraDEBUG("Calling evolution_strategy init method");
  strategy.init(pop_);  // strategy-specific customisation point

  internal::task_group tasks(strategy.max_parallelism(pop_));

  while (!source.stop_requested() && !should_stop())
  {
    pt.start_phase(evolution_phase::evolution);

    if (shake_ && shake_(sum_.generation) == evaluation_context::changed)
    {
      invalidate_cache_if_supported(eva_);

      if (const auto best(sum_.best()); !best.empty())
      {
        progress_best = eva_(best.ind);
        sum_.set_best_fitness(progress_best);
      }
    }

    pt.helpers = internal::set_evaluator_parallelism(
      pop_.layers(), pop_.problem().params.min_samples_per_eval_thread, eva_);

    ultraDEBUG("Launching tasks for generation {}", sum_.generation);
    const auto subpops(pop_.range_of_layers());

    for (auto l(subpops.begin()); l != subpops.end(); ++l)
      tasks.submit(evolve_subpop, l);

    ultraDEBUG("Tasks running");

    while (!tasks.wait_for(poll_interval))
    {
      if (reporter_ && pt.from_last_msg.elapsed() > report_interval
          && !report_if_better())
        report(progress_event::status, pt, progress_best);

      if (!source.stop_requested() && should_stop()) [[unlikely]]
      {
        source.request_stop();
        ultraDEBUG("Sending closing message to tasks");
      }
    }

    if (reporter_)
      report_if_better();

    if (source.stop_requested())
      break;

    if constexpr (RefinementStrategy<ES<E>, decltype(pop_)>)
    {
      if (refinement_callback_)
      {
        if (ref_sched.ready(sum_.stagnation()))
        {
          bool performed(false);

          if (auto *ref_pop = strategy.refinement_subgroup(pop_))
            performed = perform_refinement(*ref_pop, pt);

          ref_sched.after_refinement_attempt(performed);

          // `performed` only means refinement ran. It may still have updated
          // and reported `sum_`, so refresh the local progress cache.
          if (performed)
            progress_best = sum_.best_fitness();
        }
        else
          ref_sched.tick();
      }
    }

    sum_.az = analyzer(pop_, eva_);
    if (search_log_)
      search_log_->save_snapshot(pop_, sum_);

    strategy.after_generation(pop_, sum_);  // strategy-specific bookkeeping
    if (after_generation_callback_)
      after_generation_callback_(pop_, sum_);

    ++sum_.generation;
  }

  sum_.elapsed = pt.from_start.elapsed();
  report(progress_event::completed, pt, sum_.best_fitness());

  return sum_;
}

///
/// Verify internal consistency.
///
/// \return `true` if the object passes the internal consistency check
///
template<Evaluator E>
bool evolution<E>::is_valid() const
{
  return pop_.is_valid();
}

#endif  // include guard
