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

#if !defined(ULTRA_CONSOLE_REPORTER_H)
#define      ULTRA_CONSOLE_REPORTER_H

#include "kernel/search_reporting.h"
#include "utility/log.h"
#include "utility/misc.h"
#include "utility/term.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <iterator>
#include <string>
#include <string_view>

namespace ultra
{

///
/// Reports evolution progress and search results on the console.
///
/// Serves as the default observer for `evolution` and `basic_search`.
/// The global `log::reporting_level` controls which messages appear.
/// Compact mode includes the snapshot tag, when present, to distinguish
/// concurrent searches independently of the logging threshold.
///
class console_reporter
{
public:
  enum class mode {standard, compact};

  explicit console_reporter(mode m = mode::standard) : mode_(m) {}

  /// Formats a progress update without writing to the console.
  template<Fitness F>
  [[nodiscard]] std::string status_line(const evolution_snapshot<F> &) const;

  template<Fitness F> void operator()(const evolution_snapshot<F> &) const;

  template<Fitness F> void operator()(const search_snapshot<F> &) const;

private:
  [[nodiscard]] static std::string_view phase_name(evolution_phase phase)
  {
    return phase == evolution_phase::evolution ? "evolution" : "refinement";
  }

  [[nodiscard]] static std::string format_tag(std::string_view tag)
  {
    return tag.empty() ? std::string{} : std::format("[{}] ", tag);
  }

  mode mode_;
};

#include "kernel/console_reporter.tcc"
}  // namespace ultra

#endif  // include guard
