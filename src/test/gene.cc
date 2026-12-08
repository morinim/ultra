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
#include "kernel/gp/primitive/real.h"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

TEST_SUITE("GENE")
{

TEST_CASE("Base")
{
  using namespace ultra;

  const real::add add;

  const gene g(&add, {1.0, 2.0});
  CHECK(g.is_valid());
  const bool self_eq(g == g);
  CHECK(self_eq);
  CHECK(g.category() == add.category());

  const bool diff(g != gene(&add, {1.0, 3.0}));
  CHECK(diff);
}

TEST_CASE("Locus of argument")
{
  using namespace ultra;

  struct typed_function final : function
  {
    typed_function() : function("TYPED", symbol::default_category, {1, 2}) {}

    [[nodiscard]] value_t eval(const params &) const override { return {}; }
  };

  const typed_function f;
  const gene g(&f, {123_addr, 456_addr});

  CHECK(g.locus_of_argument(0) == locus{123, 1});
  CHECK(g.locus_of_argument(1) == locus{456, 2});
  CHECK(g.locus_of_argument(g.args[0]) == locus{123, 1});
  CHECK(g.locus_of_argument(g.args[1]) == locus{456, 2});
}

}  // TEST_SUITE("GENE")
