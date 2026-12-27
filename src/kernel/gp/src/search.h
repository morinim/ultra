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

#if !defined(ULTRA_SRC_SEARCH_H)
#define      ULTRA_SRC_SEARCH_H

#include "kernel/gp/src/evaluator.h"
#include "kernel/gp/src/metrics.h"
#include "kernel/gp/src/problem.h"
#include "kernel/search.h"

#include <concepts>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

namespace ultra::src
{

template<Individual P = gp::individual> class search;

enum class metric_flags : unsigned
{
  nothing    = 0x0000,

  accuracy   = 1 << 0,
  f1_score   = 1 << 1,
  r2         = 1 << 2,

  defaults   = accuracy | r2,
  everything = 0xFFFF
};

}  // namespace ultra::src

namespace ultra
{
template<> struct is_bitmask_enum<src::metric_flags> : std::true_type {};
}

namespace ultra::src
{

using ultra::operator|;
using ultra::operator|=;
using ultra::operator&;
using ultra::operator^;
using ultra::operator~;

///
/// Drives the search for solutions of symbolic regression / classification
/// tasks.
///
template<template<class> class ES, Evaluator E>
class basic_search : public ultra::basic_search<ES, E>
{
public:
  using individual_t = typename ultra::basic_search<ES, E>::individual_t;
  using fitness_t = typename ultra::basic_search<ES, E>::fitness_t;

  explicit basic_search(problem &, metric_flags = metric_flags::defaults);

  [[nodiscard]] auto predictor(const individual_t &) const;

protected:
  // ---- Template methods / customization points ----
  [[nodiscard]] model_measurements<fitness_t> calculate_metrics(
    const individual_t &) const override;

  void init(const model_measurements<fitness_t> &) override;
  void tune_parameters() override;

private:
  template<Individual> friend class search;

  [[nodiscard]] problem &prob() const noexcept;

  // ---- Private data members ----
  metric_flags requested_metrics_;  // metrics requested at construction
  metric_flags metrics_;            // effective metrics for the current run
};  // class basic_search

///
/// Thin facade over the concrete classification or regression search engine.
///
/// The engine kind is selected at construction time from the problem type.
/// Configuration calls are forwarded directly to the selected engine.
///
template<Individual P>
class search
{
public:
  // ---- Member types ----
  using individual_t = P;
  using fitness_t = double;

  using class_evaluator_t = gaussian_evaluator<P>;
  using reg_evaluator_t = rmae_evaluator<P>;

  using evolution_config_t = ultra::evolution_config<P, fitness_t>;

  // ---- Constructor ----
  explicit search(problem &, metric_flags = metric_flags::defaults);

  // ---- Run ----
  search_stats<P, fitness_t> run(unsigned = 1,
                                 const model_measurements<fitness_t> & = {});

  [[nodiscard]] std::unique_ptr<basic_oracle> predictor(const P &) const;

  // ---- Hooks ----
  search &config(evolution_config_t);
  template<class F> search &refinement(F &&);
  search &reporter(search_reporter<fitness_t>);

  template<ValidationStrategy, class... Args>
  search &validation_strategy(Args && ...);
  search &validation_strategy(const ultra::validation_strategy &);

private:
  using class_search_t = basic_search<alps_es, class_evaluator_t>;
  using reg_search_t = basic_search<alps_es, reg_evaluator_t>;
  using engine_t = std::variant<class_search_t, reg_search_t>;

  [[nodiscard]] static engine_t make_engine(problem &, metric_flags);
  [[nodiscard]] bool problem_type_unchanged() const noexcept;

  // ---- Private data members ----
  engine_t engine_;
  const problem &prob_;
  const bool classification_;  // problem type captured at construction time
};


#include "kernel/gp/src/search.tcc"

}  // namespace ultra::src

#endif  // include guard
