/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2023 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#if !defined(ULTRA_GENE_H)
#define      ULTRA_GENE_H

#include "kernel/gp/locus.h"
#include "kernel/gp/function.h"
#include "utility/misc.h"

namespace ultra
{
///
/// A gene is the atomic unit of a genetic programming individual.
///
/// In ULTRA's GP engine, a gene represents a single instruction in a
/// *Straight Line Program (SLP)*. It consists of:
/// - a pointer to a function symbol (`func`);
/// - a fixed-size list of arguments (`args`) whose size equals the function
///   arity.
///
/// Arguments may be:
/// - terminals (constants, variables);
/// - addresses referring to genes at earlier loci, enforcing the acyclic,
///   feed-forward structure of SLPs.
///
/// ### Invariants
/// A `gene` is always in one of the following states:
/// - **empty gene**: `func == nullptr` and `args.empty()`;
/// - **active gene**: `func != nullptr` and `args.size() == func->arity()`.
///
/// These states are recognised by `is_valid()`; callers modifying public
/// members must preserve the invariant.
///
/// ### Ownership and lifetime
/// The `gene` class does **not** own the function it refers to. The pointed
/// `function` object is expected to be managed by a longer-lived
/// `symbol_set`.
///
/// ### Thread safety
/// `gene` is a passive value type and performs no internal synchronisation.
/// Concurrent access is safe only if no thread mutates the object.
///
/// \see gp::individual
///
struct gene
{
  // ---- Member types ----

  /// Type used to store the arguments of the function.
  using arg_pack = std::vector<value_t>;

  // ---- Constructors ----

  /// Constructs an empty (inactive) gene.
  ///
  /// The resulting gene has `func == nullptr` and no arguments. This state is
  /// valid and typically represents an unused slot in an individual's genome.
  gene() = default;

  /// Constructs an active gene.
  ///
  /// \param[in] f pointer to the function symbol
  /// \param[in] a arguments list for the function
  ///
  /// This constructor is primarily intended for debugging and hand-crafted
  /// individuals:
  ///
  ///     std::vector<gene> g
  ///     {
  ///       {f_add, {1, 2}},  // [0] ADD 1,2
  ///       {    y,     {}},  // [1] Y
  ///       {    x,     {}}   // [2] X
  ///     };
  gene(const function *f, const arg_pack &a) : func(f), args(a)
  {
    Expects(f);
    Expects(a.size() == f->arity());
  }

  // ---- Observers ----

  /// Returns the locus referenced by the `i`-th argument.
  ///
  /// \param[in] i index of the argument
  /// \return      the locus addressed by argument `i`
  ///
  /// The returned locus uses the category required by the function for the
  /// `i`-th argument.
  [[nodiscard]] locus locus_of_argument(std::size_t i) const noexcept
  {
    Expects(func);
    Expects(i < func->arity());
    Expects(std::holds_alternative<D_ADDRESS>(args[i]));

    return {static_cast<locus::index_t>(std::get<D_ADDRESS>(args[i])),
            func->param_category(i)};
  }

  /// Returns the locus referenced by an argument value.
  ///
  /// \param[in] a an argument belonging to this gene
  /// \return      the locus addressed by `a`
  ///
  /// The argument position is inferred from the argument list in order to
  /// recover the correct category.
  [[nodiscard]] locus locus_of_argument(
    const arg_pack::value_type &a) const noexcept
  {
    Expects(func);
    Expects(std::holds_alternative<D_ADDRESS>(a));

    return {
             static_cast<locus::index_t>(std::get<D_ADDRESS>(a)),
             func->param_category(get_index(a, args))
           };
  }

  /// Returns the output category of the gene.
  ///
  /// \return the category of the function represented by this gene
  [[nodiscard]] symbol::category_t category() const noexcept
  {
    Expects(func);
    return func->category();
  }

  // ---- Comparison ----

  /// Equality comparison.
  ///
  /// Two genes are equal if they reference the same function symbol  and have
  /// identical arguments.
  [[nodiscard]] bool operator==(const gene &) const noexcept = default;

  // ---- Misc ----

  [[nodiscard]] bool is_valid() const noexcept;

  // ---- Public data members ----
  const function *func {};  ///< Pointer to the function symbol
  arg_pack        args {};  ///< Arguments of the function
};

}  // namespace ultra

#endif  // include guard
