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
#  error "Don't include this file directly, include the specific .h instead"
#endif

#if !defined(ULTRA_CONSOLE_REPORTER_TCC)
#define      ULTRA_CONSOLE_REPORTER_TCC

template<Fitness F>
void console_reporter::operator()(const evolution_snapshot<F> &s) const
{
  if (log::reporting_level > log::lPAROUT)
    return;

  const std::string_view str_phase(s.phase == evolution_phase::evolution
                                   ? "evolution" : "refinement");

  const auto tag(format_tag(s.tag));

  switch (s.event)
  {
  case progress_event::status:
  {
    std::string perc;

    if (s.planned_steps)
      perc = std::to_string(std::uintmax_t(100) * s.completed_steps
                            / s.planned_steps) + "%";

    std::string line;
    if (log::reporting_level == log::lPAROUT)
    {
      static constexpr std::string_view chrs("|/-\\");

      line = std::format("{}{} {} {}",
                         tag,
                         chrs[s.elapsed.count() % chrs.size()],
                         str_phase,
                         perc);
    }
    else if (log::reporting_level <= log::lSTDOUT)
    {
      const auto seconds(
        std::max(std::chrono::duration_cast<std::chrono::seconds>(s.elapsed),
                 1s).count());

      line = std::format("{}  gen {} {} {}",
                         lexical_cast<std::string>(s.elapsed),
                         s.generation,
                         str_phase,
                         perc);

      if (s.generation)
      {
        const double gph(3600.0 * s.generation / seconds);
        line += std::format("  [{}L", s.layers);
        if (s.helpers)
          line += std::format(" x {}T", 1 + s.helpers);
        line += std::format(" | {0:.{1}f}gph]", gph, gph > 2.0 ? 0 : 1);
      }
    }

    console.status_line(line);

    break;
  }

  case progress_event::new_best:
  {
    const auto fitness(internal::streamed(s.fitness));

    ultraPAROUT("{}{:>8}{:>8}{:>12}:{:>13}", tag,
                lexical_cast<std::string>(s.elapsed), s.generation,
                str_phase, fitness);
    break;
  }

  case progress_event::completed:
    ultraINFO("Evolution completed at generation: {}. Elapsed time: {}",
              s.generation, lexical_cast<std::string>(s.elapsed));
    break;
  }
}

template<Fitness F>
void console_reporter::operator()(const search_snapshot<F> &s) const
{
  if (log::reporting_level > log::lPAROUT)
    return;

  const auto tag(format_tag(s.tag));
  static constexpr std::string_view phase_names[] {
    "TRAINING", "VALIDATION"
  };

  for (std::size_t i(0); const auto &m : s.measurements)
  {
    const auto phase(s.measurements.size() <= std::size(phase_names)
                     ? std::string(phase_names[i])
                     : "PHASE" + std::to_string(i));
    std::string accuracy;
    if (m.accuracy)
      accuracy = std::format("{:.6g}%", *m.accuracy * 100.0);

    ultraPAROUT("{}Run {} {}. Fitness: {}  Accuracy: {}",
                tag, s.run, phase, internal::streamed(*m.fitness), accuracy);
    ++i;
  }
}

#endif  // include guard
