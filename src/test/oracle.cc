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

#include "test/debug_datasets.h"

#include "kernel/gp/individual.h"
#include "kernel/gp/team.h"
#include "kernel/gp/primitive/integer.h"
#include "kernel/gp/primitive/real.h"
#include "kernel/gp/src/oracle.h"
#include "kernel/gp/src/problem.h"
#include "kernel/gp/src/variable.h"

#include <array>
#include <concepts>
#include <future>
#include <iterator>
#include <limits>
#include <span>
#include <sstream>

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

template<template<class> class L, ultra::Individual T>
auto make_oracle(const T &prg, const ultra::src::dataframe &data)
{
  if constexpr (std::same_as<L<T>, ultra::src::reg_oracle<T>>)
    return L<T>(prg);
  else
    return L<T>(prg, data);
}

template<template<class> class L, ultra::Individual T>
void test_serialization(ultra::src::problem &pr)
{
  using namespace ultra;

  for (unsigned cycles(256); cycles; --cycles)
  {
    const T ind(pr);
    const auto oracle1(make_oracle<L>(ind, pr.data.selected()));

    std::stringstream ss;

    REQUIRE(src::serialize::save(ss, oracle1));
    const auto oracle2(src::serialize::oracle::load<T>(ss, pr.sset));
    REQUIRE(oracle2);
    REQUIRE(oracle2->is_valid());

    for (const auto &e : pr.data.selected())
    {
      const auto out1(oracle1.name(oracle1(e.input)));
      const auto out2(oracle2->name((*oracle2)(e.input)));

      CHECK(out1 == out2);

      const auto expected(oracle1.tag(e.input));
      const auto actual(oracle2->tag(e.input));
      CHECK(actual.label == expected.label);
      CHECK(actual.sureness == doctest::Approx(expected.sureness));
    }
  }
}

template<template<class> class L>
void test_team_of_one(ultra::src::problem &pr)
{
  using namespace ultra;

  for (unsigned i(0); i < 1000; ++i)
  {
    const gp::individual ind(pr);
    const auto li(make_oracle<L>(ind, pr.data.selected()));

    const gp::team<gp::individual> t{{ind}};
    const auto lt(make_oracle<L>(t, pr.data.selected()));

    for (const auto &e : pr.data.selected())
    {
      const auto out_i(li(e.input)), out_t(lt(e.input));

      if (has_value(out_i))
      {
        const auto v1(lexical_cast<D_DOUBLE>(out_i));
        const auto v2(lexical_cast<D_DOUBLE>(out_t));

        CHECK(almost_equal(v1, v2));
      }
      else
        CHECK(!has_value(out_t));
    }
  }
}

template<template<class> class L>
void test_team(ultra::src::problem &pr)
{
  using namespace ultra;

  for (unsigned cycles(1000); cycles; --cycles)
  {
    const auto &data(pr.data.selected());
    const gp::team<gp::individual> t{
      {gp::individual(pr), gp::individual(pr), gp::individual(pr)}};
    const std::array members{
      make_oracle<L>(t[0], data), make_oracle<L>(t[1], data),
      make_oracle<L>(t[2], data)};
    const auto team(make_oracle<L>(t, data));

    for (const auto &example : data)
    {
      std::array<src::classification_result, members.size()> tags;
      for (std::size_t i(0); i < members.size(); ++i)
      {
        tags[i] = members[i].tag(example.input);
        CHECK(members[i](example.input)
              == value_t(static_cast<D_INT>(tags[i].label)));
      }

      const auto best(std::ranges::max_element(
        tags, {}, &src::classification_result::sureness));
      const auto result(team.tag(example.input));
      CHECK(result.label == best->label);
      CHECK(result.sureness == doctest::Approx(best->sureness));
      CHECK(team.name(team(example.input)) == data.class_name(best->label));
    }
  }
}

struct fixture
{
  fixture()
  {
    ultra::log::reporting_level = ultra::log::lWARNING;
    pr.params.init();
  }

  void load(const char *dataset, std::size_t count)
  {
    std::istringstream is(dataset);
    REQUIRE(pr.data.selected().read(is) == count);
    pr.setup_symbols();
    REQUIRE(pr.sset.enough_terminals());
  }

  ultra::src::problem pr {};
};

TEST_SUITE("ORACLE")
{

TEST_CASE_FIXTURE(fixture, "reg_oracle")
{
  using namespace ultra;

  load(debug::sr, debug::SR_COUNT);

  // TEAM OF ONE INDIVIDUAL.
  test_team_of_one<src::reg_oracle>(pr);

  // TEAM OF IDENTICAL INDIVIDUALS.
  for (unsigned i(0); i < 1000; ++i)
  {
    const gp::individual ind(pr);
    const src::reg_oracle li(ind);

    const gp::team<gp::individual> t{{ind, ind, ind, ind}};
    const src::reg_oracle lt(t);

    for (const auto &e : pr.data.selected())
    {
      const auto out_i(li(e.input)), out_t(lt(e.input));

      if (has_value(out_i))
      {
        const auto v1(std::get<D_DOUBLE>(out_i));
        const auto v2(std::get<D_DOUBLE>(out_t));

        CHECK(almost_equal(v1, v2));
      }
      else
        CHECK(!has_value(out_t));
    }
  }

  // TEAM OF RANDOM INDIVIDUALS.
  for (unsigned cycles(1000); cycles; --cycles)
  {
    const gp::team<gp::individual> t{
      {gp::individual(pr), gp::individual(pr),
       gp::individual(pr), gp::individual(pr)}};
    const std::array members{
      src::reg_oracle(t[0]), src::reg_oracle(t[1]),
      src::reg_oracle(t[2]), src::reg_oracle(t[3])};
    const src::reg_oracle team(t);

    for (const auto &e : pr.data.selected())
    {
      D_DOUBLE sum(0.0);
      unsigned count(0);
      for (const auto &member : members)
        if (const auto out(member(e.input)); has_value(out))
        {
          sum += std::get<D_DOUBLE>(out);
          ++count;
        }

      CAPTURE(cycles);
      CAPTURE(count);
      const auto result(team(e.input));
      if (count)
      {
        REQUIRE(has_value(result));
        CHECK(std::get<D_DOUBLE>(result) == doctest::Approx(sum / count));
      }
      else
        CHECK(!has_value(result));
    }
  }
}

TEST_CASE_FIXTURE(fixture, "reg_oracle team with no valid predictions")
{
  using namespace ultra;

  const function *div(pr.insert<real::div>());
  const gp::individual ind({{div, {1.0, 0.0}}});
  const gp::team<gp::individual> t{{ind, ind}};
  const src::reg_oracle oracle(t);
  CHECK(!has_value(oracle({})));
}

TEST_CASE_FIXTURE(fixture, "reg_oracle serialization")
{
  using namespace ultra;

  load(debug::sr, debug::SR_COUNT);

  for (unsigned cycles(1000); cycles; --cycles)
  {
    const gp::individual ind(pr);
    const src::reg_oracle oracle1(ind);

    std::stringstream ss;

    REQUIRE(src::serialize::save(ss, oracle1));
    const auto oracle2(src::serialize::oracle::load(ss, pr.sset));
    REQUIRE(oracle2);
    REQUIRE(oracle2->is_valid());

    for (const auto &e : pr.data.selected())
    {
      const auto out1(oracle1(e.input));
      const auto out2((*oracle2)(e.input));

      if (has_value(out1))
        CHECK(std::get<D_DOUBLE>(out1)
              == doctest::Approx(std::get<D_DOUBLE>(out2)));
      else
        CHECK(!has_value(out2));
    }
  }
}

TEST_CASE_FIXTURE(fixture, "gaussian_oracle")
{
  using namespace ultra;

  load(debug::iris_full, debug::IRIS_FULL_COUNT);

  test_team_of_one<src::gaussian_oracle>(pr);

  test_team<src::gaussian_oracle>(pr);
}

TEST_CASE_FIXTURE(fixture, "gaussian_oracle serialization")
{
  using namespace ultra;

  load(debug::iris_full, debug::IRIS_FULL_COUNT);

  test_serialization<src::gaussian_oracle, gp::individual>(pr);

  test_serialization<src::gaussian_oracle, gp::team<gp::individual>>(pr);
}

TEST_CASE_FIXTURE(fixture, "gaussian_oracle missing inference fallback")
{
  using namespace ultra;

  std::istringstream is(R"(
    CLASS, X
    C0, 1.0
    C0, 2.0
    C0, 3.0
    C1, 4.0
  )");

  CHECK(pr.data.selected().read(is) == 4);
  pr.setup_symbols();

  const auto *var_x(static_cast<const src::variable *>(pr.sset.decode("X")));
  REQUIRE(var_x);

  const function *f_div(pr.insert<real::div>());
  const gp::individual ind({{f_div, {1.0, var_x}}});

  const src::gaussian_oracle oracle(ind, pr.data.selected());
  REQUIRE(oracle.is_valid());

  // Input X = 0.0 causes division by zero, returning an uncomputable result.
  const std::vector<value_t> uncomputable_input{0.0};
  const auto res(oracle.tag(uncomputable_input));

  // Missing inference fallback selects class 0 with confidence 3/4 = 0.75.
  CHECK(res.label == 0);
  CHECK(res.sureness == doctest::Approx(3.0 / 4.0));
}

TEST_CASE_FIXTURE(fixture, "gaussian_oracle output normalisation")
{
  using namespace ultra;

  std::istringstream is(R"(
    CLASS, X
    C0, -2.0
    C0, -1.0
    C1, 1.0
    C1, 2.0
    C1, 3.0
  )");
  REQUIRE(pr.data.selected().read(is) == 5);
  pr.setup_symbols();

  const auto *var_x(static_cast<const src::variable *>(pr.sset.decode("X")));
  REQUIRE(var_x);
  const function *ife(pr.insert<real::ife>());
  const gp::individual ind({{ife, {0.0, 0.0, var_x, var_x}}});
  auto &data(pr.data.selected());

  SUBCASE("Extreme finite outputs")
  {
    for (auto &ex : data)
      ex.input[0] = src::label(ex) == 0 ? -1e300 : 1e300;

    std::vector<src::classification_result> predictions;
    const src::basic_gaussian_oracle<gp::individual, true>
      oracle(ind, data, predictions);
    REQUIRE(predictions.size() == data.size());
    for (std::size_t i(0); const auto &ex : data)
    {
      const auto result(oracle.tag(ex.input));
      CHECK(result.label == src::label(ex));
      CHECK(result.sureness == doctest::Approx(1.0));
      CHECK(predictions[i].label == result.label);
      CHECK(predictions[i].sureness == doctest::Approx(result.sureness));
      ++i;
    }
  }

  SUBCASE("Non-finite outputs are missing")
  {
    data.begin()->input[0] = std::numeric_limits<double>::infinity();
    std::next(data.begin())->input[0] =
      std::numeric_limits<double>::quiet_NaN();

    std::vector<src::classification_result> predictions;
    const src::basic_gaussian_oracle<gp::individual, true>
      oracle(ind, data, predictions);
    REQUIRE(predictions.size() == data.size());
    for (const double x : {std::numeric_limits<double>::infinity(),
                          -std::numeric_limits<double>::infinity(),
                          std::numeric_limits<double>::quiet_NaN()})
    {
      const auto result(oracle.tag({x}));
      CHECK(result.label == 1);
      CHECK(result.sureness == doctest::Approx(1.0));
    }
    for (unsigned i(0); i < 2; ++i)
    {
      CHECK(predictions[i].label == 1);
      CHECK(predictions[i].sureness == doctest::Approx(1.0));
    }
  }

  SUBCASE("Zero likelihood skips an empty class")
  {
    for (auto &ex : data)
      if (src::label(ex) == 0)
        ex.input[0] = value_t{};

    const src::gaussian_oracle oracle(ind, data);
    const auto result(oracle.tag({1000.0}));
    CHECK(result.label == 1);
    CHECK(result.sureness == doctest::Approx(0.0));

    std::stringstream saved;
    REQUIRE(src::serialize::save(saved, oracle));
    const auto loaded(src::serialize::oracle::load<gp::individual>(saved,
                                                                 pr.sset));
    REQUIRE(loaded);
    CHECK(loaded->tag({1000.0}).label == 1);
    CHECK(loaded->tag({1000.0}).sureness == doctest::Approx(0.0));
  }

  SUBCASE("All classes empty")
  {
    for (auto &ex : data)
      ex.input[0] = value_t{};

    const src::gaussian_oracle oracle(ind, data);
    CHECK(oracle.tag({1.0}).sureness == doctest::Approx(0.0));
    CHECK(oracle.tag({value_t{}}).sureness == doctest::Approx(0.0));
  }
}

TEST_CASE_FIXTURE(fixture, "binary_oracle")
{
  using namespace ultra;

  load(debug::gender, debug::GENDER_COUNT);

  test_team_of_one<src::binary_oracle>(pr);

  test_team<src::binary_oracle>(pr);
}

TEST_CASE_FIXTURE(fixture, "binary_oracle serialization")
{
  using namespace ultra;

  load(debug::gender, debug::GENDER_COUNT);

  test_serialization<src::binary_oracle, gp::individual>(pr);

  test_serialization<src::binary_oracle, gp::team<gp::individual>>(pr);
}

TEST_CASE("class_oracle_adaptor")
{
  using namespace ultra;

  struct predictor
  {
    src::classification_result tag(const std::vector<value_t> &) const
    {
      return {1, 0.75};
    }
  };

  const src::class_oracle_adaptor named(predictor{},
                                       {"first class", "second class"});
  const src::class_oracle_adaptor unnamed(predictor{});

  for (const src::basic_class_oracle *oracle : {&named, &unnamed})
  {
    CHECK(oracle->is_valid());
    CHECK((*oracle)({}) == value_t(D_INT(1)));
    CHECK(oracle->tag({}).label == 1);
    CHECK(oracle->tag({}).sureness == doctest::Approx(0.75));
    CHECK(oracle->name(value_t(D_INT(-1))) == "-1");
    CHECK(oracle->name(value_t(D_INT(2))) == "2");
  }

  CHECK(named.name(value_t(D_INT(0))) == "first class");
  CHECK(named.name(value_t(D_INT(1))) == "second class");
  CHECK(named.name(value_t(0.0)) == "first class");
  CHECK(unnamed.name(value_t(D_INT(1))) == "1");

  std::ostringstream saved;
  CHECK_THROWS_AS(src::serialize::save(saved, named), std::logic_error);
}

TEST_CASE_TEMPLATE("Classification oracle names", P,
                   ultra::gp::individual,
                   ultra::gp::team<ultra::gp::individual>)
{
  using namespace ultra;

  fixture f;
  auto &pr(f.pr);
  auto &data(pr.data.selected());
  std::istringstream input(R"(
    CLASS, X
    negative class, -2.0
    negative class, -1.0
    positive class, 1.0
    positive class, 2.0
  )");
  REQUIRE(data.read(input) == 4);
  pr.setup_symbols();

  const auto *x(static_cast<const src::variable *>(pr.sset.decode("X")));
  REQUIRE(x);
  const function *add(pr.insert<real::add>());
  const gp::individual ind({{add, {x, x}}});
  const P prg([&]
  {
    if constexpr (gp::Team<P>)
      return P{{ind, ind}};
    else
      return ind;
  }());

  const auto check_names([&](const auto &oracle, bool named)
  {
    std::stringstream saved;
    REQUIRE(src::serialize::save(saved, oracle));
    const auto loaded(src::serialize::oracle::load<P>(saved, pr.sset));
    REQUIRE(loaded);
    CHECK(loaded->is_valid());

    for (src::class_t i(0); i < data.classes(); ++i)
    {
      const value_t id(static_cast<D_INT>(i));
      const auto expected(named ? data.class_name(i) : std::to_string(i));
      CHECK(oracle.name(id) == expected);
      CHECK(loaded->name(id) == expected);

      const auto text(saved.str());
      const auto pos(text.find(data.class_name(i)));
      if (named)
      {
        REQUIRE(pos != std::string::npos);
        CHECK(text.find(data.class_name(i), pos + data.class_name(i).size())
              == std::string::npos);
      }
      else
        CHECK(pos == std::string::npos);
    }

    for (const auto &example : data)
    {
      const auto expected(oracle.tag(example.input));
      const auto actual(loaded->tag(example.input));
      CHECK(actual.label == expected.label);
      CHECK(actual.sureness == doctest::Approx(expected.sureness));
    }

    for (const D_INT id : {-1, static_cast<D_INT>(data.classes())})
    {
      const auto expected(std::to_string(id));
      CHECK(oracle.name(value_t(id)) == expected);
      CHECK(loaded->name(value_t(id)) == expected);
    }

    auto truncated(saved.str());
    const auto tail_size(named ? data.class_name(data.classes() - 1).size() + 1
                               : 2);
    truncated.erase(truncated.size() - tail_size);
    std::istringstream incomplete(truncated);
    CHECK_THROWS_AS(
      static_cast<void>(src::serialize::oracle::load<P>(incomplete, pr.sset)),
      exception::data_format);
  });

  SUBCASE("Gaussian")
  {
    SUBCASE("Named")
      check_names(src::gaussian_oracle<P>(prg, data), true);
    SUBCASE("Explicit names")
      check_names(src::basic_gaussian_oracle<P, true>(
                    prg, data, {"negative class", "positive class"}), true);
    SUBCASE("Unnamed")
      check_names(src::basic_gaussian_oracle<P, true>(prg, data), false);
    SUBCASE("Borrowed")
      check_names(src::basic_gaussian_oracle<P, false>(prg, data), false);

    if constexpr (gp::Team<P>)
      SUBCASE("Cached majority-vote predictions")
      {
        using member = src::basic_gaussian_oracle<gp::individual, true>;
        const gp::individual constant({{add, {10.0, 10.0}}});
        const gp::team<gp::individual> ensemble{{ind, constant}};
        std::vector<src::classification_result> predictions;
        const src::team_class_oracle<member, src::team_composition::mv>
          oracle(ensemble, data, predictions);

        REQUIRE(predictions.size() == data.size());
        for (std::size_t i(0); const auto &example : data)
        {
          const auto expected(oracle.tag(example.input));
          CHECK(predictions[i].label == expected.label);
          CHECK(predictions[i].sureness == doctest::Approx(expected.sureness));
          ++i;
        }

        CHECK(predictions.back().label == 0);
        CHECK(predictions.back().sureness == doctest::Approx(0.5));
      }
  }

  SUBCASE("Binary")
  {
    SUBCASE("Named")
      check_names(src::binary_oracle<P>(prg, data), true);
    SUBCASE("Explicit names")
      check_names(src::basic_binary_oracle<P, true>(
                    prg, data, {"negative class", "positive class"}), true);
    SUBCASE("Unnamed")
      check_names(src::basic_binary_oracle<P, true>(prg, data), false);
    SUBCASE("Borrowed")
      check_names(src::basic_binary_oracle<P, false>(prg, data), false);
  }

  if constexpr (gp::Team<P>)
    SUBCASE("Team composition")
    {
      using member = src::basic_binary_oracle<gp::individual, true>;
      const gp::individual minority({{add, {10.0, 10.0}}});
      const gp::team<gp::individual> ensemble{{ind, ind, minority}};
      const src::team_class_oracle<member, src::team_composition::mv>
        majority(ensemble, data);
      const src::team_class_oracle<member> winner(ensemble, data);

      const std::vector<value_t> example{-1.0};
      CHECK(majority.tag(example).label == 0);
      CHECK(majority.tag(example).sureness == doctest::Approx(2.0 / 3.0));
      CHECK(winner.tag(example).label == 1);
      CHECK(winner.tag(example).sureness
            == doctest::Approx(member(minority, data).tag(example).sureness));
    }
}

TEST_CASE_FIXTURE(fixture, "Perfect binary_oracle")
{
  using namespace ultra;

  load(debug::gender_trick, debug::GENDER_TRICK_COUNT);

  const auto *easy(static_cast<const src::variable *>(
                     pr.sset.decode("EASY")));
  CHECK(easy);

  const function *f_add(pr.insert<ultra::real::add>());

  const gp::individual delphi(
    {
      {f_add, {easy, easy}}
    });

  const src::binary_oracle oracle(delphi, pr.data.selected());
  for (const auto &e : pr.data.selected())
    CHECK(oracle.tag(e.input).label == src::label(e));
}

TEST_CASE("Parallel oracles")
{
  using namespace ultra;

  src::dataframe df;

  df.set_schema({{"Y", d_int},
                 {"X1", d_int}, {"X2", d_int}, {"X3", d_int}, {"X4", d_int}});

  for (std::size_t i(0); i < 1000; ++i)
  {
    src::example ex;

    ex.input = {random::sup<D_INT>(1000), random::sup<D_INT>(1000),
                random::sup<D_INT>(1000), random::sup<D_INT>(1000)};
    ex.output = random::sup<D_INT>(1000);

    df.push_back(ex);
  }

  src::problem prob(df);
  prob.params.init();

  prob.insert<integer::add>();
  prob.insert<integer::sub>();
  prob.insert<integer::div>();
  prob.insert<integer::mul>();

  constexpr std::size_t workers(4);
  const std::span<const src::example> rows(df);

  for (unsigned cycle(0); cycle < 200; ++cycle)
  {
    const gp::individual ind(prob);
    std::vector<value_t> predictions(rows.size());
    std::array<std::future<void>, workers> futures;

    for (std::size_t start(0); start < workers; ++start)
      futures[start] = std::async(std::launch::async, [&, start]
      {
        const src::reg_oracle oracle(ind);
        for (auto i(start); i < rows.size(); i += workers)
          predictions[i] = oracle(rows[i].input);
      });

    for (auto &f : futures)
      f.get();

    const src::reg_oracle oracle(ind);
    for (std::size_t i(0); i < rows.size(); ++i)
    {
      CAPTURE(cycle);
      CAPTURE(i);
      CHECK(predictions[i] == oracle(rows[i].input));
    }
  }
}

}  // TEST_SUITE("ORACLE")
