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

#include <cstdlib>
#include <sstream>

#include "kernel/model_measurements.h"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

TEST_SUITE("MODEL MEASUREMENTS")
{

TEST_CASE("Base")
{
  using namespace ultra;

  CHECK(model_measurements(-5.0, .8) >= model_measurements(-5.0, .8));
  CHECK(model_measurements(-5.0, .8) <= model_measurements(-5.0, .8));
  CHECK(model_measurements(-5.0, .8) > model_measurements(-10.0, .8));
  CHECK(model_measurements(-10.0, .8) < model_measurements(-5.0, .8));

  CHECK(model_measurements(fitnd{0.0, 1.0}, .8)
        > model_measurements(fitnd{0.0, 0.0}, .8));
  CHECK(model_measurements(fitnd{0.0, 1.0}, .9)
        > model_measurements(fitnd{0.0, 1.0}, .8));

  CHECK(!(model_measurements(5.0, .8) > model_measurements(4.0, .9)));
  CHECK(!(model_measurements(4.0, .9) > model_measurements(5.0, .8)));
  CHECK(!(model_measurements(5.0, .8) >= model_measurements(4.0, .9)));
  CHECK(!(model_measurements(4.0, .9) >= model_measurements(5.0, .8)));
  CHECK(!(model_measurements(5.0, .8) < model_measurements(4.0, .9)));
  CHECK(!(model_measurements(4.0, .9) < model_measurements(5.0, .8)));
  CHECK(!(model_measurements(5.0, .8) <= model_measurements(4.0, .9)));
  CHECK(!(model_measurements(4.0, .9) <= model_measurements(5.0, .8)));
  CHECK(model_measurements(4.0, .9) != model_measurements(5.0, .8));

  model_measurements<double> empty;
  CHECK(empty.empty());

  model_measurements<double> partially_empty;
  partially_empty.fitness = 8.0;
  CHECK(!partially_empty.empty());

  CHECK(model_measurements(10.0, .9) > empty);
  CHECK(partially_empty > empty);
  CHECK(model_measurements(10.0, .9) > partially_empty);
  CHECK(model_measurements(8.0, .9) > partially_empty);
  CHECK(!(model_measurements(7.0, .9) < partially_empty));
  CHECK(!(model_measurements(7.0, .9) > partially_empty));

  model_measurements<double> partially_empty2, partially_empty3;
  partially_empty2.accuracy = .75;
  partially_empty3.accuracy = .90;

  CHECK(partially_empty2 > empty);
  CHECK(partially_empty2 < partially_empty3);
}

TEST_CASE("Run ranking resolves measurements with no Pareto dominance")
{
  using namespace ultra;

  const model_measurements a(2.0, .8, -.5);
  const model_measurements b(1.0, .9, .7);
  CHECK((a <=> b) == std::partial_ordering::unordered);
  CHECK(ranks_before(a, b));
  CHECK_FALSE(ranks_before(b, a));
  CHECK_FALSE(ranks_before(a, a));
  CHECK(ranks_before(a, model_measurements(2.0, .8)));
  CHECK(ranks_before(a, model_measurements(2.0, .7, .9)));
  CHECK(ranks_before(a, model_measurements<double>{}));
}

TEST_CASE("R2 ordering")
{
  using namespace ultra;

  const model_measurements negative(-5.0, std::nullopt, -2.0);
  const model_measurements perfect(-5.0, std::nullopt, 1.0);
  CHECK(negative > model_measurements(-5.0));
  CHECK(negative < perfect);
  CHECK(perfect > negative);

  model_measurements<double> threshold;
  threshold.r2 = 1.0;
  CHECK(!threshold.empty());
  CHECK(perfect >= threshold);
  CHECK((negative <=> threshold) == std::partial_ordering::unordered);

  const model_measurements fitter(-1.0, std::nullopt, .9);
  CHECK((fitter <=> perfect) == std::partial_ordering::unordered);
  CHECK((perfect <=> fitter) == std::partial_ordering::unordered);
}

TEST_CASE("Serialization")
{
  using namespace ultra;

  std::stringstream ss;

  SUBCASE("Normal")
  {
    model_measurements m(-5.0, .8);

    CHECK(m.save(ss));

    decltype(m) m1;
    CHECK(m1.load(ss));

    CHECK(*m.fitness == doctest::Approx(*m1.fitness));
    CHECK(*m.accuracy == doctest::Approx(*m1.accuracy));
  }

  SUBCASE("R2 present then absent")
  {
    const model_measurements regression(-5.0, std::nullopt, -1.25);
    const model_measurements classification(-5.0, .8);
    REQUIRE(regression.save(ss));
    REQUIRE(classification.save(ss));

    model_measurements<double> loaded;
    REQUIRE(loaded.load(ss));
    CHECK(loaded == regression);
    REQUIRE(loaded.load(ss));
    CHECK(loaded == classification);
  }

  SUBCASE("Missing R2 value leaves measurements unchanged")
  {
    const model_measurements original(-5.0, std::nullopt, .95);
    auto loaded(original);
    ss << "0 0 1";
    CHECK(!loaded.load(ss));
    CHECK(loaded == original);
  }

  SUBCASE("Empty")
  {
    model_measurements<double> empty;
    CHECK(empty.save(ss));

    decltype(empty) m1;
    CHECK(m1.load(ss));

    CHECK(m1.empty());
  }

  SUBCASE("Partially Empty")
  {
    model_measurements<double> m1;
    m1.fitness = -5.0;

    CHECK(m1.save(ss));

    model_measurements<double> m2;
    CHECK(m2.load(ss));

    CHECK(m2.fitness.has_value());
    CHECK(*m2.fitness == doctest::Approx(-5.0));
    CHECK(!m2.accuracy.has_value());

    ss.str("");
    ss.clear();

    model_measurements<double> m3;
    m3.accuracy = .85;

    CHECK(m3.save(ss));

    model_measurements<double> m4;
    CHECK(m4.load(ss));

    CHECK(!m4.fitness.has_value());
    CHECK(m4.accuracy.has_value());
    CHECK(*m4.accuracy == doctest::Approx(.85));
  }

  SUBCASE("Load Failure Rollback")
  {
    model_measurements m(-5.0, .8);

    std::stringstream invalid_ss("1 invalid_fitness_data");
    CHECK(!m.load(invalid_ss));

    CHECK(m.fitness.has_value());
    CHECK(*m.fitness == doctest::Approx(-5.0));
    CHECK(m.accuracy.has_value());
    CHECK(*m.accuracy == doctest::Approx(.8));
  }
}

}  // TEST_SUITE("MODEL MEASUREMENTS")
