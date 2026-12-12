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

#include "kernel/evolution_callbacks.h"

#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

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

///
/// Associates an identification tag with a progress callback.
///
/// Each notification carries the configured tag. An empty callback
/// disables reporting.
///
template<Fitness F>
class evolution_reporter
{
public:
  explicit evolution_reporter(reporter_callback_t<F> f = {})
    : callback_(std::move(f))
  {
  }

  void callback(reporter_callback_t<F> f)
  {
    callback_ = std::move(f);
  }

  void tag(std::string_view t)
  {
    tag_ = t;
  }

  [[nodiscard]] explicit operator bool() const noexcept
  {
    return static_cast<bool>(callback_);
  }

  void operator()(evolution_snapshot<F> s) const
  {
    if (callback_)
    {
      s.tag = tag_;
      callback_(s);
    }
  }

private:
  reporter_callback_t<F> callback_ {};
  std::string tag_ {};
};  // class evolution_reporter

}  // namespace ultra

#endif  // include guard
