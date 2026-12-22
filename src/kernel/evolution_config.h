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

#if !defined(ULTRA_EVOLUTION_CONFIG_H)
#define      ULTRA_EVOLUTION_CONFIG_H

#include "kernel/evolution_callbacks.h"

#include <stop_token>
#include <string>

namespace ultra
{

class search_log;

///
/// Configuration callbacks for an evolutionary run.
///
/// \tparam I individual type
/// \tparam F fitness type
///
template<Individual I, Fitness F>
struct evolution_config
{
  // ---- Callback functions ----

  /// Callback function executed at the end of every generation.
  after_generation_callback_t<I, F> after_generation {};

  /// Hook invoked whenever the evolution discovers a new training-set best.
  on_new_best_callback_t<I, F> on_new_best {};

  /// Predicate for stopping the current evolution.
  ///
  /// The thread executing `run()` polls the predicate before each generation
  /// and while waiting for evolution tasks. Polling is disabled by default.
  /// A user stop leaves `stop_token` (and its `std::stop_source`) unchanged.
  ///
  /// To restore the previous behaviour of pressing `.` to stop the current run,
  /// set `user_stop` to `[] { return ultra::console.user_stop(); }`.
  user_stop_callback_t user_stop {};

  // ---- Logging, cancellation and identification ----

  /// Non-owning pointer to an optional search logger used to record population
  /// snapshots and summaries (`nullptr` disables logging).
  ///
  /// When non-null, the pointed-to `search_log` must satisfy `is_valid()` and
  /// outlive every configured run.
  search_log *logger {nullptr};

  /// External stop token for cooperative cancellation.
  std::stop_token stop_token {};

  /// Identification tag used in reporting.
  std::string tag {};
};

}  // namespace ultra

#endif  // include guard
