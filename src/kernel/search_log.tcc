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
#  error "Don't include this file directly, include the specific .h instead"
#endif

#if !defined(ULTRA_SEARCH_LOG_TCC)
#define      ULTRA_SEARCH_LOG_TCC

///
/// Formats and appends a snapshot line, managing per-sink deduplication state.
///
/// Clears `s.last_written_value` at `generation == 0` before `body` runs so a
/// new run never deduplicates against the previous one. `body` returns the
/// candidate deduplication payload, which is committed only if `write_append`
/// succeeds.
///
void search_log::write_snapshot_line(sink &s, unsigned generation, auto &&body)
{
  if (s.empty())
    return;

  std::ostringstream out;
  if (generation == 0)
  {
    s.last_written_value("");

    out << "\n\n";
  }
  out << generation;

  std::string staged(body(out));

  out << '\n';

  if (s.write_append(base_dir, out.view()))
    s.last_written_value(std::move(staged));
}

template<Individual I, Fitness F>
void search_log::save_dynamic(const ultra::summary<I, F> &sum,
                              const distribution<F> &fit_dist)
{
  write_snapshot_line(dynamic, sum.generation, [&](std::ostream &out)
  {
    std::string pending;

    const auto best(sum.best());
    if (best.ind.empty())
      out << " ?";
    else
      out << ' ' << best.fit;

    const auto length_dist(sum.az.length_dist());
    out << ' ' << fit_dist.mean()
        << ' ' << fit_dist.standard_deviation()
        << ' ' << fit_dist.entropy()
        << ' ' << static_cast<unsigned>(length_dist.mean())
        << ' ' << length_dist.standard_deviation()
        << ' ' << static_cast<unsigned>(length_dist.max());

    out << " {";
    for (bool first(true); const auto &[k, v] : sum.az.crossover_types())
    {
      if (!first)
        out << ',';

      first = false;
      out << k << ':' << v;
    }
    out << '}';

    if (best.ind.empty())
      out << " ?";
    else
    {
      {
        std::ostringstream ss;
        ss << out::in_line << best.ind;
        pending = ss.str();
      }

      if (dynamic.last_written_value() == pending)
        out << " =";
      else
        out << ' ' << std::quoted(pending);
    }

    return pending;
  });
}

template<Fitness F>
void search_log::save_population(unsigned generation,
                                 const distribution<F> &fit_dist)
{
  write_snapshot_line(population, generation, [&](std::ostream &out)
  {
    // Match the 7 significant digits of the previous `std::scientific`
    // default while keeping compact `defaultfloat` formatting.
    out << std::setprecision(7);

    const auto min_val(fit_dist.min());
    const auto max_val(fit_dist.max());
    const auto range(max_val - min_val);

    // If binning is disabled or the population already has fewer unique values
    // than the bin budget, write the exact observations.
    if (const auto &seen(fit_dist.seen());
        !population_bins || seen.size() <= population_bins || !isfinite(range))
    {
      for (const auto &[fit, freq] : fit_dist.seen())
        out << ' ' << fit << ' ' << freq;
    }
    else if (const auto step(range / static_cast<double>(population_bins));
             range > 0 && step > 0)
    {
      std::vector<std::uintmax_t> counts(population_bins, 0);

      // Distribute observations into bins.
      for (const auto &[fit, freq] : seen)
      {
        if (fit <= min_val)
          counts.front() += freq;
        else if (fit >= max_val)
          counts.back() += freq;
        else
        {
          const auto bin(static_cast<std::size_t>((fit - min_val) / step));
          counts[std::min(bin, population_bins - 1)] += freq;
        }
      }

      // Round-trip both coordinates so readers can reconstruct the midpoints.
      std::ostringstream compact;
      if constexpr (std::is_same_v<decltype(step), const double>)
      {
        compact << std::format(" @ {:L} {:L}",
                               static_cast<double>(min_val), step);
        for (const auto count : counts)
          compact << ' ' << count;
      }

      std::ostringstream pairs;
      pairs.precision(out.precision());
      for (std::size_t b(0); b < population_bins; ++b)
        if (counts[b])
        {
          const auto center(min_val + (static_cast<double>(b) + 0.5) * step);
          pairs << ' ' << center << ' ' << counts[b];
          if (!compact.view().empty()
              && compact.view().size() < pairs.view().size())
          {
            out << compact.view();
            return "";
          }
        }
      out << pairs.view();
    }
    else  // all individuals have the exact same fitness
      out << ' ' << min_val << ' ' << fit_dist.size();

    return "";
  });
}

///
/// Saves working / statistical information about layer status.
///
/// \param[in] pop complete evolved population
/// \param[in] sum up to date evolution summary
///
template<Population P, Fitness F>
void search_log::save_layers(
  const P &pop, const ultra::summary<std::ranges::range_value_t<P>, F> &sum)
{
  write_snapshot_line(layers, sum.generation, [&](std::ostream &out)
  {
    const auto nlayers(pop.layers());
    for (std::size_t l(0); l < nlayers; ++l)
    {
      out << ' ';

      if (const auto ma(pop.problem().params.alps.max_age(l, nlayers));
          ma == std::numeric_limits<decltype(ma)>::max())
        out << '0';
      else
        out << ma + 1;

      const auto &current_layer(pop.layer(l));

      const auto &age_dist(sum.az.age_dist(current_layer));
      const auto &fit_dist(sum.az.fit_dist(current_layer));

      out << ' ' << age_dist.mean()
          << ' ' << age_dist.standard_deviation()
          << ' ' << static_cast<unsigned>(age_dist.min())
          << ' ' << static_cast<unsigned>(age_dist.max())
          << ' ' << fit_dist.mean()
          << ' ' << fit_dist.standard_deviation()
          << ' ' << fit_dist.min()
          << ' ' << fit_dist.max()
          << ' ' << current_layer.size();
    }

    return "";
  });
}

///
/// Saves working / statistical information to the configured snapshot sinks.
///
/// Data are written in a CSV-like fashion and are partitioned in blocks
/// separated by two blank lines:
///
///     [BLOCK_1]\n\n
///     [BLOCK_2]\n\n
///     ...
///     [BLOCK_x]
///
/// where each block is a set of lines such as this:
///
///     data_1 [space] data_2 [space] ... [space] data_n
///
/// We use this format, instead of XML, because statistics are produced
/// incrementally, making it easy and fast to append new data. Additionally,
/// extracting and plotting data with GNU Plot is simple.
///
template<Population P, Fitness F>
void search_log::save_snapshot(
  const P &pop, const ultra::summary<std::ranges::range_value_t<P>, F> &sum)
{
  if (!is_valid())
    return;

  const auto fit_dist(sum.az.fit_dist());

  save_dynamic(sum, fit_dist);
  save_population(sum.generation, fit_dist);
  save_layers(pop, sum);
}

template<Individual I, Fitness F> void search_log::save_summary(
  const search_stats<I, F> &stats,
  const model_measurements<F> &threshold) const
{
  if (!is_valid() || summary.empty())
    return;

  tinyxml2::XMLPrinter doc;

  {
    xml_closer ultra_e(doc, "ultra");

    {
      xml_closer summary_e(doc, "summary");

      set_text(doc, "runs", stats.runs());
      set_text(doc, "elapsed_time", stats.elapsed.count());
      set_text(doc, "success_rate", stats.success_rate(threshold));

      if (!threshold.empty())
      {
        xml_closer threshold_e(doc, "threshold");
        if (threshold.fitness)
          set_text(doc, "fitness", *threshold.fitness);
        if (threshold.accuracy)
          set_text(doc, "accuracy", *threshold.accuracy);
        if (threshold.r2)
          set_text(doc, "r2", *threshold.r2);
      }

      {
        xml_closer distributions_e(doc, "distributions");

        {
          xml_closer fitness_e(doc, "fitness");
          set_text(doc, "mean", stats.fitness_distribution.mean());
          set_text(doc, "standard_deviation",
                   stats.fitness_distribution.standard_deviation());
        }  // fitness
      }  // distributions

      {
        xml_closer best_e(doc, "best");
        if (stats.best_measurements().fitness)
          set_text(doc, "fitness", *stats.best_measurements().fitness);
        if (stats.best_measurements().accuracy)
          set_text(doc, "accuracy", *stats.best_measurements().accuracy);
        if (stats.best_measurements().r2)
          set_text(doc, "r2", *stats.best_measurements().r2);
        set_text(doc, "run", stats.best_run());

        std::ostringstream ss;
        ss << out::in_line << stats.best_individual();
        set_text(doc, "code", ss.str());
      }  // best

      {
        xml_closer solutions_e(doc, "solutions");
        for (const auto good_runs(stats.good_runs(threshold));
             const auto &gr : good_runs)
          set_text(doc, "run", gr);
      }  // solutions

      {
        xml_closer measurements_e(doc, "run_measurements");

        for (const auto &e : stats.run_summaries())
        {
          xml_closer run_e(doc, "run");
          set_attr(doc, "id", e.run);

          if (e.best_measurements.fitness)
            set_text(doc, "fitness", *e.best_measurements.fitness);
          if (e.best_measurements.accuracy)
            set_text(doc, "accuracy", *e.best_measurements.accuracy);
          if (e.best_measurements.r2)
            set_text(doc, "r2", *e.best_measurements.r2);
        }
      }  // run_measurements
    }  // summary

    set_text(doc, "checksum", "00000000");
  }  // ultra

  const std::string base_xml(doc.CStr());
  const std::string signed_xml(ultra::crc32::embed_xml_signature(base_xml));

  summary.write_replace(base_dir, signed_xml);
}

#endif  // include guard
