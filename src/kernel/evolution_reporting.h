/**
 *  \file
 *  \brief Public reporting types (evolution_snapshot, progress_event...)
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2026 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#if !defined(ULTRA_EVOLUTION_REPORTING_H)
#define      ULTRA_EVOLUTION_REPORTING_H

#include "kernel/fitness.h"

#include <chrono>
#include <cstddef>
#include <functional>
#include <string>

namespace ultra
{

enum class evolution_phase {evolution, refinement};

enum class progress_event {status, new_best, completed};

///
/// Captures the state of an evolution at a reporting event.
///
/// For `progress_event::status`, `planned_steps` and `completed_steps`
/// describe progress within the current phase. Observers should ignore
/// both counters for `progress_event::new_best` and `progress_event::completed`.
///
template<Fitness F>
struct evolution_snapshot
{
  std::string tag {};

  progress_event event;
  evolution_phase phase;

  unsigned generation;
  std::size_t layers;
  std::size_t helpers;

  unsigned planned_steps;
  unsigned completed_steps;

  std::chrono::milliseconds elapsed;
  F fitness;
};  // struct evolution_snapshot

/// Receives progress notifications from `evolution::run()`.
///
/// Notifications are delivered synchronously by the thread executing `run()`.
/// Multiple fitness improvements between observations may result in a single
/// `progress_event::new_best` notification.
///
/// \see on_new_best_callback_t for observing every accepted improvement.
template<Fitness F> using reporter_callback_t =
  std::function<void(const evolution_snapshot<F> &)>;

}  // namespace ultra

#endif  // include guard
