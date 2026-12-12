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

#if !defined(ULTRA_EVOLUTION_SUMMARY_H)
#  error "Don't include this file directly, include the specific .h instead"
#endif

#if !defined(ULTRA_EVOLUTION_SUMMARY_TCC)
#define      ULTRA_EVOLUTION_SUMMARY_TCC

///
/// Resets summary information.
///
template<Individual I, Fitness F>
void summary<I, F>::clear()
{
  *this = {};
}

///
/// \return a valid starting evolution status to be used by an evolution
///         strategy
///
/// A starting evolution status is an "empty" `evolution_status` object with
/// reference to `this` object correctly set, i.e.:
/// - the callback function used to keep up to date the best individual found;
/// - the current generation.
///
template<Individual I, Fitness F>
evolution_status<I, F> summary<I, F>::starting_status()
{
  return evolution_status<I, F>(&generation,
                                [this](scored_individual<I, F> prg)
                                {
                                  update_if_better(prg);
                                });
}

///
/// Registers a callback invoked whenever a new best individual is discovered.
///
/// \param[in] f the callback to invoke on improvement. If empty, no callback
///              is invoked
/// \return      a reference to `*this` (fluent interface)
///
/// \pre This function must be called during the configuration phase, before
///      concurrent evolution begins
///
/// The callback is triggered only when `update_if_better()` observes an
/// improvement over the current best.
///
/// The callback is copied while holding the internal mutex and invoked after
/// releasing it. As a consequence, it must be thread-safe and must not assume
/// any additional synchronisation with `summary`.
///
/// \warning
/// Changing the callback while evolution is running is not supported.
///
template<Individual I, Fitness F>
summary<I, F> &summary<I, F>::on_new_best(on_new_best_callback_t f)
{
  // This lock isn't required, but the cost is negligible and it keeps the
  // implementation safe even if someone breaks the contract later.
  std::lock_guard lock(mutex_);

  Expects(elapsed == std::chrono::milliseconds(0));
  Expects(!generation);
  Expects(data_.best.empty());
  Expects(!data_.last_improvement);

  on_new_best_callback_ = std::move(f);
  return *this;
}

template<Individual I, Fitness F>
typename summary<I, F>::data summary<I, F>::data_snapshot() const
{
  std::lock_guard lock(mutex_);
  return data_;
}

///
/// Keeps updated the best individual found so far.
///
/// \param[in] prg candidate new best scored individual
/// \return        `true` if `prg` contains a new best individual
///
template<Individual I, Fitness F>
bool summary<I, F>::update_if_better(scored_individual<I, F> prg)
{
  on_new_best_callback_t callback(nullptr);
  bool improved(false);

  if (std::lock_guard lock(mutex_); prg > data_.best)
  {
    data_.best = prg;
    data_.last_improvement = generation;
    callback = on_new_best_callback_;
    improved = true;
  }

  if (callback)
    callback(prg);

  return improved;
}

///
/// Replaces the fitness associated with the best individual.
///
/// \param[in] fit fitness under the current evaluation context
///
/// This is used after the evaluation context changes and the current best
/// individual is evaluated again. The individual and last-improvement
/// generation are preserved, and the new-best callback isn't invoked.
///
template<Individual I, Fitness F>
void summary<I, F>::set_best_fitness(F fit)
{
  // The mutex protects memory access, but cannot detect an intervening change
  // of best.
  std::lock_guard lock(mutex_);
  Expects(!data_.best.empty());
  data_.best.fit = std::move(fit);
}

template<Individual I, Fitness F>
unsigned summary<I, F>::stagnation() const
{
  return generation - last_improvement();
}

///
/// \return best scored individual found so far
///
template<Individual I, Fitness F>
scored_individual<I, F> summary<I, F>::best() const
{
  return data_snapshot().best;
}

///
/// \return the best fitness found so far
///
template<Individual I, Fitness F>
F summary<I, F>::best_fitness() const
{
  std::lock_guard lock(mutex_);
  return data_.best.fit;
}

///
/// \return the generation the last improvement occurred in
///
template<Individual I, Fitness F>
unsigned summary<I, F>::last_improvement() const
{
  return data_snapshot().last_improvement;
}

///
/// Loads the object from a stream.
///
/// \param[in] in input stream
/// \param[in] p  active problem
/// \return       `true` if the object loaded correctly
///
/// \note
/// If the load operation isn't successful the current object isn't changed.
///
template<Individual I, Fitness F>
bool summary<I, F>::load(std::istream &in, const problem &p)
{
  summary tmp_summary;

  std::chrono::milliseconds tmp_elapsed;
  if (int ms; !(in >> ms))
    return false;
  else
    tmp_elapsed = std::chrono::milliseconds(ms);

  unsigned tmp_generation;
  if (!(in >> tmp_generation))
    return false;

  struct data tmp_data;

  if (!(in >> tmp_data.last_improvement))
    return false;

  if (!tmp_data.best.load(in, p))
    return false;

  elapsed = tmp_elapsed;
  generation = tmp_generation;
  data_ = tmp_data;

  return true;
}

///
/// Saves the object into a stream.
///
/// \param[out] out output stream
/// \return         `true` if summary was saved correctly
///
template<Individual I, Fitness F>
bool summary<I, F>::save(std::ostream &out) const
{
  const auto snapshot(data_snapshot());

  // Since `data_` depends on `generation`, saving `generation` before
  // `status` is very important.
  out << elapsed.count() << ' ' << generation << ' '
      << snapshot.last_improvement << '\n';

  // analyzer `az` doesn't need to be saved: it'll be recalculated at the
  // beginning of evolution.

  if (!snapshot.best.save(out))
    return false;

  return out.good();
}

#endif  // include guard
