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

#include "kernel/gp/function.h"

namespace ultra
{

///
/// \return the name of the function
///
/// \warning
/// Specific functions have to specialize this method to support different
/// output formats. Format templates should avoid unbalanced parentheses
/// in comments or string literals.
///
std::string function::to_string(format) const
{
  std::string args("{0}");
  for (std::size_t i(1); i < arity(); ++i)
    args += ",{" + std::to_string(i) + "}";

  return name() + "(" + args + ")";
}

///
/// Performs an internal consistency check.
///
/// \return `true` if the function satisfies basic validity constraints
///
bool function::is_valid() const
{
  if (!arity())  // this is a function, we want some argument...
    return false;

  return symbol::is_valid();
}

}  // namespace ultra
