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

#include "kernel/evaluation_context.h"

#include <concepts>
#include <memory>

#if !defined(ULTRA_VALIDATION_STRATEGY_H)
#define      ULTRA_VALIDATION_STRATEGY_H

namespace ultra
{

///
/// Interface for specific training / cross validation techniques (e.g.
/// holdout validation, dynamic subset selection...).
///
class validation_strategy
{
public:
  virtual ~validation_strategy() = default;

  /// Prepares the training environment for a run.
  ///
  /// \param[in] run zero-based run index within the current call to `run()`
  /// \return `evaluation_context::changed` if cached fitness values or
  ///         training statistics may no longer be valid,
  ///         `evaluation_context::unchanged` otherwise
  ///
  /// \note
  /// The search refreshes training statistics on the first run of each
  /// call to `run()` and whenever the evaluation context changes. Selecting
  /// the same training partition after validation preserves cached fitness.
  [[nodiscard]] virtual evaluation_context training_setup(unsigned run) = 0;

  /// Updates the training environment before a generation.
  ///
  /// \param[in] generation zero-based generation index
  /// \return `evaluation_context::changed` if the training environment has
  ///         changed, `evaluation_context::unchanged` otherwise
  ///
  /// \note
  /// During evolution, only a change triggers a refresh of training statistics
  /// and invalidation of cached fitness.
  [[nodiscard]] virtual evaluation_context shake(unsigned generation) = 0;

  /// Prepares the data structures / environment needed for validation
  ///
  /// \return `true` if a validation environment can be set up; `false`
  ///         otherwise
  ///
  /// \note
  /// Called at the end of the evolution (one time per run).
  virtual bool validation_setup(unsigned /*run*/) = 0;

  [[nodiscard]] virtual std::unique_ptr<validation_strategy> clone() const = 0;
};

///
/// A "null object" implementation of validation_strategy.
///
/// Implements the interface of a `validation_strategy` with empty body
/// methods (it's very predictable and has no side effects: it does nothing).
///
/// \see https://en.wikipedia.org/wiki/Null_Object_pattern
///
class as_is_validation final : public validation_strategy
{
public:
  [[nodiscard]] evaluation_context training_setup(unsigned) noexcept override
  { return evaluation_context::unchanged; }
  [[nodiscard]] evaluation_context shake(unsigned) noexcept override
  { return evaluation_context::unchanged; }
  [[nodiscard]] bool validation_setup(unsigned) noexcept override
  { return false; }

  [[nodiscard]] std::unique_ptr<validation_strategy> clone() const override
  {
    return std::make_unique<as_is_validation>(*this);
  }
};

template<class V> concept ValidationStrategy =
  std::derived_from<V, validation_strategy>;

}  // namespace ultra

#endif  // include guard
