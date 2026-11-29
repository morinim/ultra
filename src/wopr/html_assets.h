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

#if !defined(ULTRA_WOPR_HTML_ASSETS_H)
#define      ULTRA_WOPR_HTML_ASSETS_H

#include <string_view>

namespace ultra::wopr::assets
{

/// Returns the shared WOPR dashboard CSS stylesheet.
[[nodiscard]] std::string_view dashboard_css() noexcept;

/// Returns the shared WOPR dashboard controller script.
[[nodiscard]] std::string_view dashboard_js() noexcept;

/// Returns the WOPR terminal theme, cipher, and console script.
[[nodiscard]] std::string_view terminal_js() noexcept;

/// Returns the shared ECharts layout and custom-series helper script.
[[nodiscard]] std::string_view charts_js() noexcept;

/// Returns the monitor-specific dashboard script.
[[nodiscard]] std::string_view monitor_js() noexcept;

/// Returns the results/summary-specific dashboard script.
[[nodiscard]] std::string_view results_js() noexcept;

}  // namespace ultra::wopr::assets

#endif  // include guard
