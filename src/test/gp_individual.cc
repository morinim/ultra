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

#include "kernel/gp/individual.h"

#include "test/fixture1.h"
#include "test/fixture2.h"
#include "test/fixture3.h"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

#include <array>
#include <bit>
#include <expected>
#include <format>
#include <future>
#include <latch>
#include <set>
#include <sstream>

namespace ultra::gp::internal
{

struct relocation_result
{
  locus root;
  locus::index_t next_index;
};

enum class relocation_error { insufficient_rows };

using relocation_result_t = std::expected<relocation_result, relocation_error>;

[[nodiscard]] relocation_result_t relocate_exons(
  const individual &, locus::index_t, matrix<gene> &);
}  // namespace ultra::gp::internal


TEST_SUITE("gp::individual")
{

TEST_CASE_FIXTURE(fixture1, "Random creation")
{
  using namespace ultra;

  // Variable length random creation.
  for (auto l(1); l < 100; ++l)
  {
    prob.params.slp.code_length = l;
    gp::individual ind(prob);

    CHECK(ind.is_valid());
    CHECK(ind.size() == l);
    CHECK(!ind.empty());
    CHECK(ind.age() == 0);

    for (locus::index_t i(0); i < ind.size(); ++i)
      for (symbol::category_t c(0); c < prob.sset.categories(); ++c)
      {
        CHECK(ind[{i, c}].category() == c);

        for (const auto &a : ind[{i, c}].args)
          if (const auto *pa(std::get_if<param_address>(&a)); pa)
            CHECK(std::to_underlying(*pa) < i);
      }
  }
}

TEST_CASE_FIXTURE(fixture2, "Random creation multicategories")
{
  using namespace ultra;

  // Variable length random creation.
  for (auto l(1); l < 100; ++l)
  {
    prob.params.slp.code_length = l;
    gp::individual ind(prob);

    CHECK(ind.is_valid());
    CHECK(ind.size() == l);
    CHECK(!ind.empty());
    CHECK(ind.age() == 0);

    for (locus::index_t i(0); i < ind.size(); ++i)
      for (symbol::category_t c(0); c < prob.sset.categories(); ++c)
        if (prob.sset.functions(c))
        {
          CHECK(ind[{i, c}].category() == c);

          for (const auto &a : ind[{i, c}].args)
            if (const auto *pa(std::get_if<param_address>(&a)); pa)
              CHECK(std::to_underlying(*pa) < i);
        }
  }
}

TEST_CASE_FIXTURE(fixture3, "Random creation full-multicategories")
{
  using namespace ultra;

  // Variable length random creation.
  for (auto l(1); l < 100; ++l)
  {
    prob.params.slp.code_length = l;
    gp::individual ind(prob);

    CHECK(ind.is_valid());
    CHECK(ind.size() == l);
    CHECK(!ind.empty());
    CHECK(ind.age() == 0);

    for (locus::index_t i(0); i < ind.size(); ++i)
      for (symbol::category_t c(0); c < prob.sset.categories(); ++c)
        if (prob.sset.functions(c))
        {
          CHECK(ind[{i, c}].category() == c);

          for (const auto &a : ind[{i, c}].args)
            if (const auto *pa(std::get_if<param_address>(&a)); pa)
              CHECK(std::to_underlying(*pa) < i);
        }
  }
}

TEST_CASE_FIXTURE(fixture1, "Construction from vector")
{
  using namespace ultra;

  gp::individual i({
                     {f_add, {3.0, 2.0}},       // [0] ADD 3.0 2.0
                     {f_add, {0_addr, 1.0}},    // [1] ADD [0] 1.0
                     {f_sub, {1_addr, 0_addr}}  // [2] SUB [1] [0]
                   });

  CHECK(i.is_valid());
  CHECK(i.size() == 3);
  CHECK(!i.empty());
  CHECK(i.age() == 0);

  CHECK(i[{0, 0}].category() == symbol::default_category);
  CHECK(i[{1, 0}].category() == symbol::default_category);
  CHECK(i[{2, 0}].category() == symbol::default_category);

  CHECK(i[{0, 0}].func == f_add);
  CHECK(i[{1, 0}].func == f_add);
  CHECK(i[{2, 0}].func == f_sub);

  CHECK(i[{2, 0}].args == gene::arg_pack{1_addr, 0_addr});
}

TEST_CASE_FIXTURE(fixture1, "Iterators")
{
  using namespace ultra;

  // Variable length random creation.
  for (auto l(1); l < 100; ++l)
  {
    prob.params.slp.code_length = l;
    gp::individual ind(prob);

    SUBCASE("Exons")
    {
      for (const auto &g : ind.cexons())
        CHECK(g.is_valid());

      auto exons(ind.cexons());
      locus previous(locus::npos());
      for (auto it(exons.begin()); it != exons.end(); ++it)
      {
        CHECK(it.locus() < previous);
        previous = it.locus();
      }
    }
  }

  SUBCASE("Empty individual")
  {
    gp::individual empty;

    CHECK(empty.cexons().begin() == empty.cexons().end());
    CHECK(empty.mutation(prob) == 0);
    CHECK(empty.is_valid());
  }
}

TEST_CASE_FIXTURE(fixture3, "Validation with cross-category nullary argument")
{
  using namespace ultra;

  struct string_nullary final : public nullary
  {
    string_nullary() : nullary("S_NULL", 1) {}
    [[nodiscard]] value_t eval() const override { return D_STRING("test"); }
  };

  auto *s_null(prob.insert<string_nullary>());

  // f_len returns category 0 (real) and takes category 1 (string)
  const gp::individual ind(
    {
      {f_len, {s_null}}  // [0,0] FLENGTH S_NULL
    });

  CHECK(ind.is_valid());
}

TEST_CASE_FIXTURE(fixture1, "Comparison")
{
  using namespace ultra;

  for (unsigned i(0); i < 2000; ++i)
  {
    gp::individual a(prob);
    CHECK(a == a);
    CHECK(distance(a, a) == 0);

    gp::individual b(a);
    CHECK(a.signature() == b.signature());
    CHECK(a == b);
    CHECK(distance(a, b) == 0);

    gp::individual c(prob);
    if (a.signature() != c.signature())
    {
      CHECK(a != c);
      CHECK(distance(a, c) > 0);
      CHECK(distance(a, c) == distance(c, a));
    }
  }
}

TEST_CASE_FIXTURE(fixture1, "Signature")
{
  using namespace ultra;

  SUBCASE("General")
  {
    gp::individual i({
                       {f_add, {3.0, 2.0}},         // [0] ADD 3.0 2.0
                       {f_add, {0_addr, 1.0}},      // [1] ADD [0] 1.0
                       {f_sub, {1_addr, 0_addr}}    // [2] SUB [1] [0]
                     });

    gp::individual eq1({
                         {f_add, {3.0, 2.0}},       // [0] ADD 3.0 2.0
                         {f_add, {4.0, 5.0}},       // [1] ADD 4.0 5.0
                         {f_add, {0_addr, 1.0}},    // [2] ADD [0] 1.0
                         {f_sub, {2_addr, 0_addr}}  // [3] SUB [2] [0]
                       });

    gp::individual eq2({
                         {f_add, {7.0, 9.0}},       // [0] ADD 7.0 9.0
                         {f_add, {3.0, 2.0}},       // [1] ADD 3.0 2.0
                         {f_add, {4.0, 5.0}},       // [2] ADD 4.0 5.0
                         {f_add, {1_addr, 1.0}},    // [3] ADD [1] 1.0
                         {f_sub, {3_addr, 1_addr}}  // [4] SUB [3] [1]
                       });

    gp::individual neq1({
                          {f_add, {3.0, 2.0}},       // [0] ADD 3.0 2.0
                          {f_add, {1.0, 0_addr}},    // [1] ADD 1.0 [0]
                          {f_sub, {1_addr, 0_addr}}  // [2] SUB [1] [0]
                        });

    gp::individual neq2({
                          {f_add, {3.0, 2.0}},       // [0] ADD 3.0 2.0
                          {f_add, {0_addr, 1.0}},    // [1] ADD [0] 1.0
                          {f_sub, {0_addr, 1_addr}}  // [2] SUB [1] [0]
                        });

    CHECK(i.signature() == eq1.signature());
    CHECK(i.signature() == eq2.signature());

    CHECK(i.signature() != neq1.signature());
    CHECK(i.signature() != neq2.signature());
  }

  SUBCASE("Opcode vs integer")
  {
    gp::individual ind_opcode({
                                {f_add, {z, z}}           // [0] ADD Z() Z()
                              });

    const D_INT val(z->opcode());
    gp::individual ind_integer({
                                 {f_add, {val, val}}  // [0] ADD val val
                               });

    CHECK(ind_opcode.signature() != ind_integer.signature());
  }

  SUBCASE("Thread-safe under concurrent access")
  {
    // Increase contention.
    const auto hc(std::thread::hardware_concurrency());
    const auto threads(std::max(1u, hc * 2));

    for (unsigned cycles(1000); cycles; --cycles)
    {
      gp::individual ind(prob);

      std::latch start(1);

      const auto task([&]
      {
        start.wait();
        return ind.signature();
      });

      std::vector<std::future<ultra::hash_t>> futures;
      futures.reserve(threads);

      for (unsigned i(0); i < threads; ++i)
        futures.push_back(std::async(std::launch::async, task));

      start.count_down();

      const auto ref(futures.front().get());
      CHECK(!ref.empty());

      for (std::size_t i = 1; i < futures.size(); ++i)
        CHECK(futures[i].get() == ref);
    }
  }
}

TEST_CASE_FIXTURE(fixture3, "Signature argument encoding")
{
  using namespace ultra;

  SUBCASE("Argument type tags")
  {
    const gp::individual first({{f_add, {D_VOID{}, 1.0}}});
    const gp::individual second({{f_add, {1.0, D_VOID{}}}});

    CHECK(first.signature() != second.signature());
  }

  SUBCASE("String length prefix")
  {
    // Without lengths, moving the tag byte between strings leaves the same
    // byte stream even when the argument tags are present.
    const D_STRING marker(1, static_cast<char>(d_string));
    const D_STRING same("same");
    const D_STRING empty;
    const gp::individual first({{s_ife, {same, same, empty, marker}},
                                {f_len, {0_addr}}});
    const gp::individual second({{s_ife, {same, same, marker, empty}},
                                 {f_len, {0_addr}}});

    CHECK(first.signature() != second.signature());
  }

  SUBCASE("Vector length prefix")
  {
    struct first_length final : function
    {
      first_length() : function("FIRST_LENGTH", 2) {}

      [[nodiscard]] value_t eval(const params &pars) const override
      {
        return static_cast<D_INT>(std::get<D_IVECTOR>(pars[0]).size());
      }
    } length;

    // Repeating the vector tag in every byte makes the payload independent
    // of byte order and ambiguous without the length prefix.
    std::array<unsigned char, sizeof(D_INT)> bytes;
    bytes.fill(static_cast<unsigned char>(d_ivector));
    const D_IVECTOR marker{std::bit_cast<D_INT>(bytes)};
    const gp::individual first({{&length, {D_IVECTOR{}, marker}}});
    const gp::individual second({{&length, {marker, D_IVECTOR{}}}});

    CHECK(first.signature() != second.signature());
  }
}

TEST_CASE_FIXTURE(fixture1, "Mutation")
{
  using namespace ultra;

  prob.params.slp.code_length = 100;

  gp::individual ind(prob);
  const gp::individual orig(ind);

  const unsigned n(4000);

  SUBCASE("Zero probability mutation")
  {
    prob.params.evolution.p_mutation = 0.0;

    for (unsigned i(0); i < n; ++i)
    {
      ind.mutation(prob);
      CHECK(ind == orig);
    }
  }

  SUBCASE("Random probability")
  {
    for (unsigned j(0); j < 10; ++j)
    {
      prob.params.evolution.p_mutation = random::between(0.1, 0.9);
      unsigned total_length(0), total_mut(0);

      for (unsigned i(0); i < n; ++i)
      {
        const gp::individual i1(ind);

        const auto mut(ind.mutation(prob));
        const auto dist(distance(i1, ind));

        CHECK(mut >= dist);

        if (i1.signature() != ind.signature())
        {
          CHECK(mut > 0);
          CHECK(dist > 0);
        }

        total_mut += mut;
        total_length += active_slots(i1);
      }

      const double perc(100.0 * total_mut / total_length);
      CHECK(perc > prob.params.evolution.p_mutation * 100.0 - 5.0);
      CHECK(perc < prob.params.evolution.p_mutation * 100.0 + 5.0);
    }
  }
}

TEST_CASE_FIXTURE(fixture1, "Importance analysis")
{
  using namespace ultra;

  SUBCASE("Shared dependencies and multiple roots")
  {
    const gp::individual ind(
      {
        {f_add, {1.0, 2.0}},          // [0]
        {f_add, {0_addr, 3.0}},       // [1] -> [0]
        {f_add, {0_addr, 1_addr}},    // [2] -> [0], [1]
        {f_add, {1_addr, 2_addr}},    // [3] -> [1], [2]
        {f_add, {4.0, 5.0}}           // [4] unrelated
      });

    const auto importance(ind.analyse_importance({{2, 0}, {3, 0}}));

    CHECK(importance(0, 0) == 5);
    CHECK(importance(1, 0) == 3);
    CHECK(importance(2, 0) == 2);
    CHECK(importance(3, 0) == 1);
    CHECK(importance(4, 0) == 0);
  }
}

TEST_CASE_FIXTURE(fixture1, "Crossover")
{
  using namespace ultra;

  prob.params.slp.code_length = 100;

  unsigned different(0);
  const unsigned n(2000);
  for (unsigned j(0); j < n; ++j)
  {
    gp::individual i1(prob), i2(prob);

    i1.inc_age(random::sup(n));
    i2.inc_age(random::sup(n));

    const auto ic(crossover(prob, i1, i2));
    CHECK(ic.is_valid());
    CHECK(ic.age() == std::max(i1.age(), i2.age()));

    if (ic != i1 && ic != i2)
      ++different;

    for (locus::index_t i(0); i < ic.size(); ++i)
      for (symbol::category_t c(0); c < ic.categories(); ++c)
      {
        const locus l{i, c};
        CHECK((ic[l] == i1[l] || ic[l] == i2[l]));
      }
  }

  CHECK(95 * n / 100 < different);
  CHECK(different < n);
}

TEST_CASE_FIXTURE(fixture1, "Crossover propagates metadata")
{
  using namespace ultra;

  prob.params.slp.code_length = 30;

  for (unsigned j(0); j < 500; ++j)
  {
    gp::individual i1(prob), i2(prob);

    i1.inc_age(random::sup(100));
    i2.inc_age(random::sup(100));

    const auto ic(crossover(prob, i1, i2));

    CHECK(ic.is_valid());
    CHECK(ic.age() == std::max(i1.age(), i2.age()));
    CHECK(!ic.signature().empty());
  }
}

TEST_CASE_FIXTURE(fixture1, "Dependency crossover preserves parental chains")
{
  using namespace ultra;

  const std::vector<gene> lhs_genome
  {
    {f_add, {1.0, 2.0}},
    {f_add, {0_addr, 3.0}},
    {f_add, {1_addr, 4.0}}
  };
  const std::vector<gene> rhs_genome
  {
    {f_add, {5.0, 6.0}},
    {f_add, {0_addr, 7.0}},
    {f_add, {1_addr, 8.0}}
  };

  const auto make_parent([](const auto &genome)
  {
    for (;;)
    {
      gp::individual parent(genome);

      if (parent.active_crossover_type() == gp::individual::dependency)
        return parent;
    }
  });

  const auto lhs(make_parent(lhs_genome));
  const auto rhs(make_parent(rhs_genome));

  unsigned from_lhs(0);
  unsigned from_rhs(0);

  constexpr unsigned trials(10000);
  for (unsigned trial(0); trial < trials; ++trial)
  {
    const auto offspring(crossover(prob, lhs, rhs));
    const bool takes_lhs(offspring[{0, 0}] == lhs[{0, 0}]);

    takes_lhs ? ++from_lhs : ++from_rhs;

    for (locus::index_t i(0); i < offspring.size(); ++i)
      CHECK(offspring[{i, 0}]
            == (takes_lhs ? lhs[{i, 0}] : rhs[{i, 0}]));
  }

  const auto difference(from_lhs > from_rhs
                        ? from_lhs - from_rhs : from_rhs - from_lhs);
  CHECK(difference < trials / 20);
}

TEST_CASE_FIXTURE(fixture1, "Repeated crossover remains valid")
{
  using namespace ultra;

  prob.params.slp.code_length = 50;

  gp::individual current(prob);

  for (unsigned i(0); i < 2000; ++i)
  {
    gp::individual other(prob);
    current = crossover(prob, current, other);

    CHECK(current.is_valid());
    CHECK(!current.signature().empty());
  }
}

TEST_CASE_FIXTURE(fixture3, "Random locus")
{
  using namespace ultra;

  for (unsigned k(0); k < 100; ++k)
  {
    std::map<locus, unsigned> exons;

    const gp::individual prg(prob);
    CHECK(prg.is_valid());

    const auto as(active_slots(prg));

    const unsigned n(10000);
    for (unsigned j(0); j < n; ++j)
      ++exons[random_locus(prg)];

    const double avg(n / as);
    for (const auto &e : exons)
    {
      CHECK(avg * 0.92 <= e.second);
      CHECK(e.second <= 1.08 * avg);
    }
  }
}

TEST_CASE_FIXTURE(fixture1, "Serialisation")
{
  using namespace ultra;

  SUBCASE("Standard save/load sequence")
  {
    for (unsigned i(0); i < 2000; ++i)
    {
      std::stringstream ss;
      gp::individual i1(prob);

      for (auto j(random::sup(10)); j; --j)
        i1.inc_age();

      CHECK(i1.save(ss));

      gp::individual i2(prob);
      CHECK(i2.load(ss, prob.sset));
      CHECK(i2.is_valid());

      CHECK(i1 == i2);
    }
  }

  SUBCASE("Empty individual")
  {
    std::stringstream ss;
    gp::individual empty;
    CHECK(empty.save(ss));

    gp::individual empty1;
    CHECK(empty1.load(ss));
    CHECK(empty1.is_valid());
    CHECK(empty1.empty());

    CHECK(empty == empty1);
  }
}

TEST_CASE_FIXTURE(fixture3,
                  "Multi-category serialization with unpopulated slots")
{
  using namespace ultra;

  // Genome with unpopulated slots (e.g. slot [0, 0] has func == nullptr)
  const gp::individual original(
    {
      {s_ife, {s1->instance(), s2->instance(), s1->instance(), s3->instance()}},
      {f_len, {0_addr}},
      {f_len, {s2->instance()}},
      {f_add, {1_addr, 2_addr}}
    });

  std::stringstream ss;
  REQUIRE(original.save(ss));

  gp::individual loaded;
  REQUIRE(loaded.load(ss, prob.sset));
  CHECK(loaded.is_valid());
  CHECK(loaded == original);
  CHECK(loaded.signature() == original.signature());
}

TEST_CASE_FIXTURE(fixture1, "gp::individual format")
{
  using namespace ultra;

  gp::individual i(
    {
      {f_add, {2.0, z}},         // [0] ADD 2.0 Z()
      {f_add, {3.0, 4.0}},       // [1] ADD 3.0 4.0
      {f_sub, {0_addr, 1_addr}}  // [2] SUB [0] [1]
    });

  const std::set<std::string> valid{"(2+Z())-(3+4)", "(2.0+Z())-(3.0+4.0)"};

  SUBCASE("c")
  {
    CHECK(valid.contains(i.format(out::c_language_f)));
  }

  SUBCASE("cpp")
  {
    CHECK(valid.contains(i.format(out::cpp_language_f)));
  }

  SUBCASE("python")
  {
    CHECK(valid.contains(i.format(out::python_language_f)));
  }

  SUBCASE("dump")
  {
    CHECK(i.format(out::dump_f)  == "[0] FADD 2 Z()\n"
                                    "[1] FADD 3 4\n"
                                    "[2] FSUB [0] [1]\n");
  }

  SUBCASE("in_line")
  {
    CHECK(i.format(out::in_line_f) == "FSUB FADD 2 Z() FADD 3 4");
  }

  SUBCASE("graphviz")
  {
    CHECK(i.format(out::graphviz_f)
          == "graph\n"
             "{\n"
             "g2_0 [label=\"FSUB\", shape=box];\n"
             "g2_0 -- g0_0 [label=0, fontcolor=lightgray];\n"
             "g2_0 -- g1_0 [label=1, fontcolor=lightgray];\n"
             "g1_0 [label=\"FADD\", shape=box];\n"
             "g1_0 -- a1_0_0 [label=0, fontcolor=lightgray];\n"
             "a1_0_0 [label=3];\n"
             "g1_0 -- a1_0_1 [label=1, fontcolor=lightgray];\n"
             "a1_0_1 [label=4];\n"
             "g0_0 [label=\"FADD\", shape=box];\n"
             "g0_0 -- a0_0_0 [label=0, fontcolor=lightgray];\n"
             "a0_0_0 [label=2];\n"
             "g0_0 -- a0_0_1 [label=1, fontcolor=lightgray];\n"
             "a0_0_1 [label=\"Z()\"];\n"
             "}");
  }

  SUBCASE("list")
  {
    CHECK(i.format(out::list_f) == "[2] FSUB [0] [1]\n"
                                   "[1] FADD 3 4\n"
                                   "[0] FADD 2 Z()\n");
  }

  SUBCASE("tree")
  {
    CHECK(i.format(out::tree_f) == "FSUB\n"
                                   "  FADD\n"
                                   "    2\n"
                                   "    Z()\n"
                                   "  FADD\n"
                                   "    3\n"
                                   "    4\n");
  }
}

TEST_CASE_FIXTURE(fixture1,
                  "gp::individual format preserves separate parentheses")
{
  using namespace ultra;

  // Leading and trailing parentheses belong to separate operand pairs.
  // Stripping them corrupts "(Z())-(Z())" into "Z())-(Z()".
  struct parenthesised_subtract final : public function
  {
    parenthesised_subtract() : function("PAREN_SUB", 2) {}

    [[nodiscard]] std::string to_string(symbol::format) const override
    {
      return "({0})-({1})";
    }

    [[nodiscard]] value_t eval(const params &pars) const override
    {
      return real::base(pars[0]) - real::base(pars[1]);
    }
  };

  const auto *f(prob.insert<parenthesised_subtract>());
  const gp::individual i({{f, {z, z}}});

  SUBCASE("c")
  {
    CHECK(i.format(out::c_language_f) == "(Z())-(Z())");
  }

  SUBCASE("cpp")
  {
    CHECK(i.format(out::cpp_language_f) == "(Z())-(Z())");
  }

  SUBCASE("python")
  {
    CHECK(i.format(out::python_language_f) == "(Z())-(Z())");
  }
}

TEST_CASE_FIXTURE(fixture1,
                  "gp::individual format strips redundant function call parens")
{
  using namespace ultra;

  const auto *f_sin(prob.insert<real::sin>());
  const gp::individual i(
    {
      {f_add, {2.0, z}},    // [0] ADD 2.0 Z()
      {f_sin, {0_addr}}     // [1] SIN [0]
    });

  const std::set<std::string> valid_c{"sin(2+Z())", "sin(2.0+Z())"};
  const std::set<std::string> valid_cpp{"std::sin(2+Z())", "std::sin(2.0+Z())"};
  const std::set<std::string> valid_py{"math.sin(2+Z())", "math.sin(2.0+Z())"};

  SUBCASE("c")
  {
    CHECK(valid_c.contains(i.format(out::c_language_f)));
  }

  SUBCASE("cpp")
  {
    CHECK(valid_cpp.contains(i.format(out::cpp_language_f)));
  }

  SUBCASE("python")
  {
    CHECK(valid_py.contains(i.format(out::python_language_f)));
  }

  SUBCASE("chained function calls")
  {
    const gp::individual i_chained(
      {
        {f_add, {2.0, z}},     // [0] ADD 2.0 Z()
        {f_cos, {0_addr}},     // [1] COS [0]
        {f_sin, {1_addr}}      // [2] SIN [1]
      });

    const std::set<std::string> chained_c{"sin(cos(2+Z()))",
                                          "sin(cos(2.0+Z()))"};
    const std::set<std::string> chained_cpp{"std::sin(std::cos(2+Z()))",
                                            "std::sin(std::cos(2.0+Z()))"};
    const std::set<std::string> chained_py{"math.sin(math.cos(2+Z()))",
                                           "math.sin(math.cos(2.0+Z()))"};

    CHECK(chained_c.contains(i_chained.format(out::c_language_f)));
    CHECK(chained_cpp.contains(i_chained.format(out::cpp_language_f)));
    CHECK(chained_py.contains(i_chained.format(out::python_language_f)));
  }

  SUBCASE("function inside operator retains operator parentheses")
  {
    const gp::individual i_op(
      {
        {f_add, {2.0, z}},            // [0] ADD 2.0 Z()
        {f_sin, {0_addr}},            // [1] SIN [0]
        {f_sub, {1_addr, 3.0}}        // [2] SUB [1] 3.0
      });

    const std::set<std::string> op_c{"sin(2+Z())-3", "sin(2.0+Z())-3.0"};
    const std::set<std::string> op_cpp{"std::sin(2+Z())-3",
                                       "std::sin(2.0+Z())-3.0"};
    const std::set<std::string> op_py{"math.sin(2+Z())-3",
                                      "math.sin(2.0+Z())-3.0"};

    CHECK(op_c.contains(i_op.format(out::c_language_f)));
    CHECK(op_cpp.contains(i_op.format(out::cpp_language_f)));
    CHECK(op_py.contains(i_op.format(out::python_language_f)));
  }
}

TEST_CASE_FIXTURE(fixture3, "gp::individual format full multicategories")
{
  using namespace ultra;

  const gp::individual i(
    {
      {s_ife, {s1->instance(), s2->instance(), s1->instance(), s3->instance()}},
      {f_len, {0_addr}},
      {f_len, {s2->instance()}},
      {f_add, {1_addr, 2_addr}}
    });

  SUBCASE("dump")
  {
    CHECK(i.format(out::dump_f)
          == "[0,0]\n"
             "[0,1] SIFE \"hello\" \"world\" \"hello\" \":-)\"\n"
             "[1,0] FLENGTH [0,1]\n"
             "[1,1]\n"
             "[2,0] FLENGTH \"world\"\n"
             "[2,1]\n"
             "[3,0] FADD [1,0] [2,0]\n"
             "[3,1]\n");
  }

  SUBCASE("in line")
  {
    CHECK(i.format(out::in_line_f)
          == "FADD FLENGTH SIFE \"hello\" \"world\" \"hello\" \":-)\" FLENGTH \"world\"");
  }

  SUBCASE("graphviz")
  {
    CHECK(i.format(out::graphviz_f)
          == "graph\n"
             "{\n"
             "g3_0 [label=\"FADD\", shape=box];\n"
             "g3_0 -- g1_0 [label=0, fontcolor=lightgray];\n"
             "g3_0 -- g2_0 [label=1, fontcolor=lightgray];\n"
             "g2_0 [label=\"FLENGTH\", shape=box];\n"
             "g2_0 -- a2_0_0 [label=0, fontcolor=lightgray];\n"
             "a2_0_0 [label=\"world\"];\n"
             "g1_0 [label=\"FLENGTH\", shape=box];\n"
             "g1_0 -- g0_1 [label=0, fontcolor=lightgray];\n"
             "g0_1 [label=\"SIFE\", shape=box];\n"
             "g0_1 -- a0_1_0 [label=0, fontcolor=lightgray];\n"
             "a0_1_0 [label=\"hello\"];\n"
             "g0_1 -- a0_1_1 [label=1, fontcolor=lightgray];\n"
             "a0_1_1 [label=\"world\"];\n"
             "g0_1 -- a0_1_2 [label=2, fontcolor=lightgray];\n"
             "a0_1_2 [label=\"hello\"];\n"
             "g0_1 -- a0_1_3 [label=3, fontcolor=lightgray];\n"
             "a0_1_3 [label=\":-)\"];\n"
             "}");
  }

  SUBCASE("list")
  {
    CHECK(i.format(out::list_f)
          == "[3,0] FADD [1,0] [2,0]\n"
             "[2,0] FLENGTH \"world\"\n"
             "[1,0] FLENGTH [0,1]\n"
             "[0,1] SIFE \"hello\" \"world\" \"hello\" \":-)\"\n");
  }

  SUBCASE("tree")
  {
    CHECK(i.format(out::tree_f) == "FADD\n"
                                   "  FLENGTH\n"
                                   "    SIFE\n"
                                   "      \"hello\"\n"
                                   "      \"world\"\n"
                                   "      \"hello\"\n"
                                   "      \":-)\"\n"
                                   "  FLENGTH\n"
                                   "    \"world\"\n");
  }
}

TEST_CASE_FIXTURE(fixture1, "gp::individual ostream integration")
{
  using namespace ultra;

  const gp::individual i(
    {
      {f_add, {2.0, z}},
      {f_add, {3.0, 4.0}},
      {f_sub, {0_addr, 1_addr}}
    });

  std::ostringstream oss;
  oss << out::tree << i;

  CHECK(oss.str() == i.format(out::tree_f));
}

TEST_CASE_FIXTURE(fixture1, "gp::individual std::format integration")
{
  using namespace ultra;

  struct formatting_probe : ultra::individual
  {
  };
  static_assert(std::formattable<formatting_probe, char>);

  const gp::individual i(
    {
      {f_add, {2.0, z}},
      {f_add, {3.0, 4.0}},
      {f_sub, {0_addr, 1_addr}}
    });

  const auto list(i.format(out::list_f));
  const auto tree(i.format(out::tree_f));
  const ultra::individual &base(i);

  CHECK(std::format("{}", i) == list);
  CHECK(std::format("{:list}", i) == list);
  CHECK(std::format("{:tree}", i) == tree);
  CHECK(std::format("{:tree}", base) == tree);

  CHECK_THROWS_AS((void)std::vformat("{:unknown}", std::make_format_args(i)),
                  std::format_error);
  CHECK_THROWS_AS((void)std::vformat("{:treejunk}", std::make_format_args(i)),
                  std::format_error);
}

TEST_CASE_FIXTURE(fixture1, "Decision vector")
{
  using namespace ultra;
  using pk = dv_param_kind;

  SUBCASE("Extraction from simple individual")
  {
    const gp::individual ind(
      {
        {f_add, {3.0, 2.0}},       // [0] ADD 3.0 2.0
        {f_add, {0_addr, 1}},      // [1] ADD [0] 1
        {f_sub, {1_addr, 0_addr}}  // [2] SUB [1] [0]
      });

    const auto dv(extract_decision_vector(ind));

    REQUIRE(dv.is_valid());
    CHECK(dv.size() == 3);
    CHECK(!dv.empty());

    CHECK(dv.values[0] == doctest::Approx(1.0));
    CHECK(dv.values[1] == doctest::Approx(3.0));
    CHECK(dv.values[2] == doctest::Approx(2.0));

    CHECK(dv.coords[0].coord.loc == locus(1, 0));
    CHECK(dv.coords[0].coord.arg_index == 1);
    CHECK(dv.coords[0].kind == pk::integer);

    CHECK(dv.coords[1].coord.loc == locus(0, 0));
    CHECK(dv.coords[1].coord.arg_index == 0);
    CHECK(dv.coords[1].kind == pk::real);

    CHECK(dv.coords[2].coord.loc == locus(0, 0));
    CHECK(dv.coords[2].coord.arg_index == 1);
    CHECK(dv.coords[2].kind == pk::real);
  }

  SUBCASE("Extraction ignores addresses")
  {
    const gp::individual ind(
      {
        {f_add, {3.0, 2.0}},         // [0]
        {f_add, {0_addr, 1.0}},      // [1]
        {f_sub, {1_addr, 0_addr}}    // [2]
      });

    const auto dv(extract_decision_vector(ind));

    REQUIRE(dv.is_valid());
    CHECK(dv.size() == 3);

    for (const auto &c : dv.coords)
      CHECK(c.kind == pk::real);
  }

  SUBCASE("Apply modified real values")
  {
    gp::individual ind(
      {
        {f_add, {3.0, 2.0}},         // [0]
        {f_add, {0_addr, 1.0}},      // [1]
        {f_sub, {1_addr, 0_addr}}    // [2]
      });

    auto dv(extract_decision_vector(ind));
    REQUIRE(dv.is_valid());
    REQUIRE(dv.size() == 3);

    dv.values[0] = 10.5;
    dv.values[1] = -4.25;
    dv.values[2] = 7.0;

    ind.apply_decision_vector(dv);

    CHECK(std::get<D_DOUBLE>(ind[{1, 0}].args[1]) == doctest::Approx(10.5));
    CHECK(std::get<D_DOUBLE>(ind[{0, 0}].args[0]) == doctest::Approx(-4.25));
    CHECK(std::get<D_DOUBLE>(ind[{0, 0}].args[1]) == doctest::Approx(7.0));
  }

  SUBCASE("Apply rounds integer values")
  {
    gp::individual ind(
      {
        {f_add, {3.0, 2.0}},       // [0]
        {f_add, {0_addr, 1}},      // [1]
        {f_sub, {1_addr, 0_addr}}  // [2]
      });

    auto dv(extract_decision_vector(ind));
    REQUIRE(dv.is_valid());
    REQUIRE(dv.size() == 3);

    dv.values[0] = 8.6;
    ind.apply_decision_vector(dv);

    CHECK(std::get<D_INT>(ind[{1, 0}].args[1]) == 9);
  }

  SUBCASE("Round trip preserves individual")
  {
    const gp::individual original(
      {
        {f_add, {3.0, 2.0}},       // [0]
        {f_add, {0_addr, 1}},      // [1]
        {f_sub, {1_addr, 0_addr}}  // [2]
      });

    gp::individual copy(original);

    const auto dv(extract_decision_vector(copy));
    REQUIRE(dv.is_valid());

    copy.apply_decision_vector(dv);

    CHECK(copy == original);
    CHECK(copy.signature() == original.signature());
  }

  SUBCASE("Applying changed decision vector updates signature")
  {
    gp::individual ind(
      {
        {f_add, {3.0, 2.0}},         // [0]
        {f_add, {0_addr, 1.0}},      // [1]
        {f_sub, {1_addr, 0_addr}}    // [2]
      });

    const auto old_sig(ind.signature());

    auto dv(extract_decision_vector(ind));
    REQUIRE(dv.is_valid());
    dv.values[0] += 1.0;

    ind.apply_decision_vector(dv);

    CHECK(ind.signature() != old_sig);
  }
}

TEST_CASE_FIXTURE(fixture1, "Relocate exons")
{
  using namespace ultra;

  SUBCASE("Hand-crafted individual")
  {
    const gp::individual from(
      {
        {f_add, {7.0, 9.0}},       // [0] intron
        {f_add, {3.0, 2.0}},       // [1] active
        {f_add, {4.0, 5.0}},       // [2] intron
        {f_add, {1_addr, 1.0}},    // [3] active
        {f_sub, {3_addr, 1_addr}}  // [4] active
      });

    matrix<gene> to(6, from.categories());

    const auto r(gp::internal::relocate_exons(from, 2, to));
    REQUIRE(r.has_value());

    CHECK(r->root == locus(4, symbol::default_category));
    CHECK(r->next_index == 5);

    CHECK(to(2, 0).func == f_add);
    CHECK(to(2, 0).args == gene::arg_pack{3.0, 2.0});

    CHECK(to(3, 0).func == f_add);
    CHECK(to(3, 0).args == gene::arg_pack{2_addr, 1.0});

    CHECK(to(4, 0).func == f_sub);
    CHECK(to(4, 0).args == gene::arg_pack{3_addr, 2_addr});
  }

  SUBCASE("Can relocate at index zero")
  {
    const gp::individual from(
      {
        {f_add, {7.0, 9.0}},       // [0] intron
        {f_add, {3.0, 2.0}},       // [1] active
        {f_add, {4.0, 5.0}},       // [2] intron
        {f_add, {1_addr, 1.0}},    // [3] active
        {f_sub, {3_addr, 1_addr}}  // [4] active
      });

    matrix<gene> to(5, from.categories());

    const auto r(gp::internal::relocate_exons(from, 0, to));
    REQUIRE(r.has_value());

    CHECK(r->root == locus(2, symbol::default_category));
    CHECK(r->next_index == 3);

    CHECK(to(0, 0).args == gene::arg_pack{3.0, 2.0});
    CHECK(to(1, 0).args == gene::arg_pack{0_addr, 1.0});
    CHECK(to(2, 0).args == gene::arg_pack{1_addr, 0_addr});
  }

  SUBCASE("Reports insufficient rows")
  {
    const gp::individual from(
      {
        {f_add, {7.0, 9.0}},       // [0] intron
        {f_add, {3.0, 2.0}},       // [1] active
        {f_add, {4.0, 5.0}},       // [2] intron
        {f_add, {1_addr, 1.0}},    // [3] active
        {f_sub, {3_addr, 1_addr}}  // [4] active
      });

    matrix<gene> to(4, from.categories());
    const auto r(gp::internal::relocate_exons(from, 2, to));

    REQUIRE(!r.has_value());
    CHECK(r.error() == gp::internal::relocation_error::insufficient_rows);

    for (const auto &g : to)
      CHECK(!g.func);
  }
}

TEST_CASE_FIXTURE(fixture3, "Relocate exons multicategory")
{
  using namespace ultra;

  const D_STRING h("hello");
  const D_STRING w("world");
  const D_STRING sm(":-)");

  const gp::individual from(
    {
      {s_ife, {h, w, sm, h}},       // [0,1] active
      {f_add, {7.0, 9.0}},          // [1,0] intron
      {s_ife, {0_addr, w, sm, h}},  // [2,1] active
      {f_len, {2_addr}},            // [3,0] active
      {f_add, {3_addr, 1.0}}        // [4,0] active root
    });

  matrix<gene> to(from.size(), from.categories());

  const auto r(gp::internal::relocate_exons(from, 0, to));
  REQUIRE(r.has_value());

  CHECK(r->root == locus(3, symbol::default_category));
  CHECK(r->next_index == 4);

  CHECK(to(0, 1).func == s_ife);
  CHECK(to(0, 1).args == gene::arg_pack{h, w, sm, h});

  CHECK(to(1, 1).func == s_ife);
  CHECK(to(1, 1).args == gene::arg_pack{0_addr, w, sm, h});

  CHECK(to(2, 0).func == f_len);
  CHECK(to(2, 0).args == gene::arg_pack{1_addr});

  CHECK(to(3, 0).func == f_add);
  CHECK(to(3, 0).args == gene::arg_pack{2_addr, 1.0});
}

// This test deliberately doesn't compute the expected relocation. It only
// says: "whatever relocation did, the copied graph is reachable, bounded,
// non-empty and acyclic".
TEST_CASE_FIXTURE(fixture3, "Relocate exons preserves valid dependency graph")
{
  using namespace ultra;

  for (unsigned k(0); k < 200; ++k)
  {
    const gp::individual from(prob);

    std::set<locus::index_t> original_active_rows;
    for (auto it(from.cexons().begin()); it != from.cexons().end(); ++it)
      original_active_rows.insert(it.locus().index);

    const locus::index_t first_index(1);
    matrix<gene> to(from.size() + first_index, from.categories());

    const auto r(gp::internal::relocate_exons(from, first_index, to));
    REQUIRE(r.has_value());

    CHECK(r->root.index < r->next_index);
    CHECK(r->root.index >= first_index);
    CHECK(r->next_index == first_index + original_active_rows.size());

    std::set<locus> reached;
    std::vector<locus> pending{r->root};

    while (!pending.empty())
    {
      const auto l(pending.back());
      pending.pop_back();

      if (!reached.insert(l).second)
        continue;

      CHECK(l.index >= first_index);
      CHECK(l.index < r->next_index);
      CHECK(l.category < to.cols());

      const auto &g(to(l));
      REQUIRE(g.func);
      CHECK(g.is_valid());
      CHECK(g.category() == l.category);

      for (const auto &arg : g.args)
        if (std::holds_alternative<D_ADDRESS>(arg))
        {
          const auto al(g.locus_of_argument(arg));

          CHECK(al.index >= first_index);
          CHECK(al.index < l.index);
          CHECK(al.category < to.cols());
          CHECK(to(al).func);

          pending.push_back(al);
        }
    }
  }
}

}  // TEST_SUITE
