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
#define      ULTRA_EVOLUTION_SUMMARY_H

#include "kernel/analyzer.h"
#include "kernel/evolution_callbacks.h"
#include "kernel/evolution_status.h"

#include <chrono>

namespace ultra
{
///
/// A summary of information about evolution (results, statistics...).
///
/// Part of the information (`status`) supports concurrent access and is keep
/// up to date while evolution is ongoing; the remaining part is calculated at
/// the end of evolution.
///
template<Individual I, Fitness F>
class summary
{
public:
  // ---- Member types ----
  using on_new_best_callback_t = ultra::on_new_best_callback_t<I, F>;

  // --- Constructor and support functions ---
  summary() = default;

  void clear();

  [[nodiscard]] evolution_status<I, F> starting_status();
  summary &on_new_best(on_new_best_callback_t);

  void set_best_fitness(F);

  // --- Concurrency aware functions ---
  bool update_if_better(scored_individual<I, F>);
  [[nodiscard]] scored_individual<I, F> best() const;
  [[nodiscard]] F best_fitness() const;
  [[nodiscard]] unsigned last_improvement() const;
  [[nodiscard]] unsigned stagnation() const;

  // --- Serialization ---
  [[nodiscard]] bool load(std::istream &, const problem &);
  [[nodiscard]] bool save(std::ostream &) const;

  // --- Data members ---
  analyzer<I, F> az {};

  /// Time elapsed from evolution beginning.
  std::chrono::milliseconds elapsed {0};

  /// Current generation. At the end of evolution contains the last generation
  /// reached.
  unsigned generation {0};

private:
  mutable ignore_copy<std::shared_mutex> mutex_ {};
  struct data
  {
    scored_individual<I, F> best {};
    unsigned last_improvement {0};
  };

  [[nodiscard]] data data_snapshot() const;

  data data_ {};

  on_new_best_callback_t on_new_best_callback_ {};
};

#include "kernel/evolution_summary.tcc"

}  // namespace ultra

#endif  // include guard
