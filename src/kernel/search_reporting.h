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

#if !defined(ULTRA_SEARCH_REPORTING_H)
#define      ULTRA_SEARCH_REPORTING_H

#include "kernel/evolution_callbacks.h"
#include "kernel/evolution_reporting.h"
#include "kernel/model_measurements.h"

#include <concepts>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ultra
{

///
/// Captures the measurements for the best individual of a search run.
/// Runs are numbered from zero. Training measurements come first, followed
/// by validation measurements when available.
///
template<Fitness F>
struct search_snapshot
{
  std::string tag {};
  unsigned run;
  std::vector<model_measurements<F>> measurements;
};

///
/// Groups the callbacks for evolution progress and search run results.
///
/// The thread executing `basic_search::run()` invokes both callbacks
/// synchronously.
/// Each callback can be set independently. Leaving a callback empty disables
/// its notifications.
///
template<Fitness F>
struct search_reporter
{
  /// Constructs a reporter with both callbacks disabled.
  search_reporter() = default;

  ///
  /// Connects both callbacks to a single observer.
  ///
  /// \param[in] observer callable accepting both `const evolution_snapshot<F> &`
  ///                     and `const search_snapshot<F> &`
  ///
  /// The callbacks share ownership of the stored observer, preserving its
  /// state across runs and copies of the reporter.
  ///
  template<class R>
    requires std::invocable<R &, const evolution_snapshot<F> &>
             && std::invocable<R &, const search_snapshot<F> &>
  search_reporter(R observer)
  {
    const auto notify(
      [f = std::make_shared<R>(std::move(observer))](const auto &s)
      {
        (*f)(s);
      });

    progress = notify;
    result = notify;
  }

  /// Receives evolution events, including completion before validation.
  reporter_callback_t<F> progress {};

  /// Receives training and optional validation measurements once per run
  /// that produces a best individual.
  std::function<void(const search_snapshot<F> &)> result {};
};

}  // namespace ultra

#endif  // include guard
