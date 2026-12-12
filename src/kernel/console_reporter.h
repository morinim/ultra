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

class console_reporter
{
public:
  template<Fitness F> void operator()(const evolution_snapshot<F> &) const;
  template<Fitness F> void operator()(const search_snapshot<F> &) const;

private:
  static std::string format_tag(std::string_view tag)
  {
    return tag.empty() ? std::string{} : std::format("[{}] ", tag);
  }
};

#include "kernel/console_reporter.tcc"
}  // namespace ultra

#endif  // include guard
