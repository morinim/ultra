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

#include "kernel/gp/gene.h"

namespace ultra
{

///
/// Checks the internal consistency of the gene.
///
/// \return `true` if the gene satisfies its invariants
///
/// This function verifies that the gene is either empty or fully initialised
/// with a matching function and argument list.
///
bool gene::is_valid() const noexcept
{
  return (func && func->arity() == args.size()) || (!func && args.empty());
}

}  // namespace ultra
