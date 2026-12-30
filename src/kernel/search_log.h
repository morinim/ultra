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

#if !defined(ULTRA_SEARCH_LOG_H)
#define      ULTRA_SEARCH_LOG_H

#include "kernel/evolution_summary.h"
#include "kernel/individual_format.h"
#include "kernel/search_stats.h"
#include "utility/xml_tools.h"

#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <iomanip>
#include <limits>
#include <memory>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>

namespace ultra
{

///
/// Collects and writes evolution snapshots and run summaries.
///
/// Each log channel (`dynamic`, `layers`, `population`, `summary`) writes to
/// a `sink` targeting a file path, a caller-owned `std::ostream`, an in-memory
/// `std::string` buffer, or nothing when disabled.
///
class search_log
{
public:
  /// Output destination for a single log channel.
  ///
  /// Represents one of four mutually exclusive targets: disabled
  /// (`std::monostate`), a filesystem path, a non-owning `std::ostream *`,
  /// or a non-owning `std::string *` buffer.
  class sink
  {
  public:
    // ---- Constructors ----
    sink() = default;

    // Prevents `sink = nullptr` from hitting `const char *` (which would be UB
    // when passed to `std::filesystem::path`).
    sink(std::nullptr_t) noexcept {}

    // File paths.
    sink(const char *p) : sink(std::filesystem::path(p)) {}
    sink(const std::string &p) : sink(std::filesystem::path(p)) {}
    sink(std::string_view p) : sink(std::filesystem::path(p)) {}
    sink(std::filesystem::path);

    // In-memory / stream targets (non-owning).
    sink(std::string *s) noexcept : target_(s ? target_t{s} : target_t{}) {}
    sink(std::ostream &os) noexcept : target_(&os) {}

    /// Checks whether logging on this sink is disabled.
    /// \return `true` if no destination is configured
    [[nodiscard]] bool empty() const noexcept
    {
      return std::holds_alternative<std::monostate>(target_);
    }

    [[nodiscard]] const std::filesystem::path *path() const noexcept;

    [[nodiscard]] bool is_valid(std::string_view) const;
    bool write_append(const std::filesystem::path &, std::string_view);
    bool write_replace(const std::filesystem::path &, std::string_view) const;

  private:
    friend class search_log;

    /// Stores the latest successfully written deduplication value.
    /// \param[in] v deduplication payload to cache
    void last_written_value(std::string v) noexcept
    {
      if (last_written_value_ != v)
        last_written_value_ = std::move(v);
    }

    /// Returns the latest successfully written deduplication value.
    /// \return cached deduplication payload
    [[nodiscard]] const std::string &last_written_value() const noexcept
    {
      return last_written_value_;
    }

    struct file_target
    {
      std::filesystem::path path {};
      std::unique_ptr<std::ofstream> owned_file {};
    };

    using target_t = std::variant<std::monostate, file_target, std::ostream *,
                                  std::string *>;

    target_t target_ {};
    std::string last_written_value_ {};
  };  // class sink

  static constexpr auto default_dynamic_file {"dynamic.txt"};
  static constexpr auto default_layers_file {"layers.txt"};
  static constexpr auto default_population_file {"population.txt"};
  static constexpr auto default_summary_file {"summary.xml"};

  template<Population P, Fitness F> void save_snapshot(
    const P &, const ultra::summary<std::ranges::range_value_t<P>, F> &);

  template<Individual I, Fitness F> void save_summary(
    const search_stats<I, F> &, const model_measurements<F> &) const;

  [[nodiscard]] bool is_valid() const;

  /// Common base directory for relative log file paths.
  /// \note
  /// An individual sink overrides this by specifying an absolute path.
  std::filesystem::path base_dir {};

  /// Output sink for per-generation evolution progress data.
  /// \note
  /// When the best individual is unchanged from the previous generation in the
  /// same run, its trailing `std::quoted` representation is replaced by `=`.
  /// An empty sink disables real-time logging.
  sink dynamic {default_dynamic_file};

  /// Output sink for ALPS layer-specific statistics.
  /// \note
  /// An empty sink disables layer logging.
  sink layers {default_layers_file};

  /// Output sink for population fitness distribution snapshots.
  /// Each generation is followed by fitness/count pairs or, when shorter,
  /// `@ minimum step count0 count1 ...` including empty bins. Bin `i` has
  /// midpoint `minimum + (i + 0.5) * step`.
  /// \note
  /// An empty sink disables population logging.
  /// \warning
  /// Enabling this log with large populations has a big performance impact.
  sink population {default_population_file};

  /// Output sink for the final CRC32-signed XML run summary.
  /// \note
  /// An empty sink disables summary logging.
  sink summary {default_summary_file};

  /// Maximum number of fitness histogram bins saved in the population log.
  /// When non-zero, populations with more unique fitness values than this limit
  /// are quantized into uniform bins before logging.
  /// Set to `0` to disable binning and keep exact unbinned fitness values.
  std::size_t population_bins {50};

private:
  void write_snapshot_line(sink &, unsigned, auto &&);

  template<Individual I, Fitness F> void save_dynamic(
    const ultra::summary<I, F> &, const distribution<F> &);
  template<Population P, Fitness F> void save_layers(
    const P &, const ultra::summary<std::ranges::range_value_t<P>, F> &);
  template<Fitness F> void save_population(unsigned, const distribution<F> &);
};  // search_log

[[nodiscard]] std::filesystem::path basename_from_summary(
  std::filesystem::path);
[[nodiscard]] std::filesystem::path dynamic_from_basename(const std::string &);
[[nodiscard]] std::filesystem::path layers_from_basename(const std::string &);
[[nodiscard]] std::filesystem::path population_from_basename(
  const std::string &);
[[nodiscard]] std::filesystem::path summary_from_basename(
  std::filesystem::path);

#include "kernel/search_log.tcc"

}  // namespace ultra

#endif  // include guard
