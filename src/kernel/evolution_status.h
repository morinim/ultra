/**
 *  \file
 *  \brief Per-thread evolutionary state.
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2024 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#if !defined(ULTRA_EVOLUTION_STATUS_H)
#define      ULTRA_EVOLUTION_STATUS_H

#include <functional>

#include "kernel/scored_individual.h"
#include "utility/misc.h"

namespace ultra
{

///
/// Tracks the best individual found by a worker and propagates improvements.
///
/// \remark
/// Every thread has its own `evolution_status`.
///
/// \warning
/// The generation pointer and any objects referenced by the update callback
/// must outlive this object and all its copies.
///
template<Individual I, Fitness F>
class evolution_status
{
public:
  using global_update_f = std::function<void (scored_individual<I, F>)>;

  // --- Constructor and support functions ---
  evolution_status() = default;
  explicit evolution_status(const unsigned *, const global_update_f & = {});

  // --- Misc ---
  [[nodiscard]] scored_individual<I, F> best() const;
  [[nodiscard]] unsigned generation() const;
  bool update_if_better(const scored_individual<I, F> &);

  // --- Serialization ---
  [[nodiscard]] bool load(std::istream &, const problem &);
  [[nodiscard]] bool save(std::ostream &) const;

private:
  scored_individual<I, F> best_ {};

  global_update_f update_overall_best_ {};

  // Non-owning pointer to the current generation.
  const unsigned *generation_ {nullptr};
};

#include "kernel/evolution_status.tcc"

}  // namespace ultra

#endif  // include guard
