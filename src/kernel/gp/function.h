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

#if !defined(ULTRA_FUNCTION_H)
#define      ULTRA_FUNCTION_H

#include "kernel/symbol.h"
#include "kernel/value.h"

#include <vector>

namespace ultra
{
///
/// A callable GP symbol with one or more input parameters.
///
/// In ULTRA, a `function` represents a non-terminal symbol in a genetic
/// programming "tree". Functions label internal nodes and are evaluated by
/// recursively evaluating their arguments and combining the results.
///
/// Each function has:
/// - a return category (inherited from `symbol`);
/// - a fixed arity;
/// - a category for each input parameter.
///
/// Categories are used to enforce strong typing constraints during program
/// construction, mutation, and crossover.
///
/// \note
/// Functions must satisfy the *closure property*: they must be able to
/// handle any input values that conform to their parameter categories
/// without causing undefined behaviour or runtime errors.
///
class function : public symbol
{
public:
  // ---- Member types ----

  /// Type used to describe the categories of input parameters.
  ///
  /// The size of this container defines the arity of the function.
  using param_data_types = std::vector<category_t>;

  /// Type used to describe the return category of the function.
  using return_type = category_t;

  class params;

  // ---- Constructors ----

  /// Constructs a typed function.
  ///
  /// \param[in] name string representation of the function (e.g. "ADD", "+")
  /// \param[in] r    return category of the function
  /// \param[in] par  categories of the input parameters
  ///
  /// This constructor is typically used in strongly typed GP, where both
  /// argument and return categories are explicitly specified.
  function(const std::string &name, category_t r, param_data_types par)
    : symbol(name, r), params_(std::move(par))
  {
    Ensures(is_valid());
  }

  /// Constructs an untyped function with the given arity.
  ///
  /// \param[in] name   string representation of the function
  /// \param[in] n_pars number of input parameters
  ///
  /// \remark
  /// The function and all its parameters are assigned to
  /// `symbol::default_category`. This constructor is intended for GP
  /// configurations where strong typing is not used.
  function(const std::string &name, std::size_t n_pars)
    : function(name, symbol::default_category,
               param_data_types(n_pars, symbol::default_category))
  {
  }

  // ---- Observers ----

  /// Returns the category of a specific input parameter.
  ///
  /// \param[in] i index of the input parameter
  /// \return      category of the `i`-th parameter
  [[nodiscard]] category_t param_category(std::size_t i) const noexcept
  {
    Expects(i < arity());
    return categories()[i];
  }

  /// Returns the list of input parameter categories.
  ///
  /// \return constant reference to the parameter category list
  ///
  /// \remark
  /// The size of the returned container is equal to the function arity.
  [[nodiscard]] const param_data_types &categories() const noexcept
  {
    return params_;
  }

  /// Returns the number of input parameters of the function.
  ///
  /// \return function arity
  [[nodiscard]] std::size_t arity() const noexcept
  {
    Expects(params_.size());
    return params_.size();
  }

  // ---- Algorithms ----

  /// Evaluates the function for the given parameters.
  ///
  /// \return result of the function evaluation
  ///
  /// \remark
  /// Parameters are accessed via the `params` interface, which supports
  /// lazy evaluation and optional referential transparency. Implementations
  /// should avoid fetching arguments multiple times unless necessary.
  ///
  /// \warning
  /// Implementations must not assume any particular evaluation order of
  /// parameters.
  virtual value_t eval(const params &) const = 0;

  // ---- Misc ----

  /// Returns a string representation of the function.
  ///
  /// \remark
  /// The base implementation produces a generic functional notation
  /// (e.g. `ADD({0},{1})`). Derived classes may override this method to
  /// support alternative syntaxes or formatting conventions.
  ///
  /// \note
  /// Format templates should not contain unbalanced parentheses inside
  /// comments or string literals, as program rendering checks enclosing
  /// parentheses directly on the template.
  [[nodiscard]] virtual std::string to_string(format = c_format) const override;

  [[nodiscard]] bool is_valid() const override;

private:
  const param_data_types params_;
};

///
/// Interface for accessing function arguments during evaluation.
///
/// The `params` interface abstracts argument retrieval and allows function
/// implementations to evaluate inputs lazily. This enables optimisations
/// such as short-circuiting, memoisation or selective evaluation.
///
/// Implementations may distinguish between referentially transparent
/// evaluation and opaque evaluation with side effects.
///
class function::params
{
public:
  /// Retrieves the value of an input parameter assuming referential
  /// transparency.
  ///
  /// \remark
  /// Referential transparency allows caching and other optimisations.
  /// Repeated calls with the same index must return the same value.
  [[nodiscard]] virtual value_t fetch_arg(std::size_t) const = 0;

  /// Retrieves the value of an input parameter without assuming referential
  /// transparency.
  ///
  /// \remark
  /// This method must be used when argument evaluation may produce side
  /// effects or when caching is not safe.
  virtual value_t fetch_opaque_arg(std::size_t) const = 0;

  /// Accesses a parameter using referentially transparent evaluation.
  ///
  /// \remark
  /// This operator is equivalent to calling `fetch_arg(i)`.
  [[nodiscard]] value_t operator[](std::size_t i) const { return fetch_arg(i); }

  virtual ~params() = default;
};

}  // namespace ultra

#endif  // include guard
