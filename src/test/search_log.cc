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

#include "kernel/search_log.h"
#include "kernel/evolution.h"
#include "kernel/gp/individual.h"

#include "test/fixture1.h"

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

#include <array>
#include <iomanip>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

TEST_SUITE("SEARCH LOG")
{

TEST_CASE("Filenames")
{
  using namespace ultra;

  SUBCASE("Default filenames")
  {
    CHECK(fs::path(search_log::default_dynamic_file).extension() == ".txt");
    CHECK(fs::path(search_log::default_layers_file).extension() == ".txt");
    CHECK(fs::path(search_log::default_population_file).extension() == ".txt");
    CHECK(fs::path(search_log::default_summary_file).extension() == ".xml");
  }

  SUBCASE("Basename")
  {
    const std::string basename("test.csv");
    const std::string stem("test");

    const auto dyn(dynamic_from_basename(basename));
    CHECK(dyn.string().find(stem) == 0);
    CHECK(dyn.string().find(basename) == std::string::npos);
    CHECK(dyn.string().find(search_log::default_dynamic_file)
          != std::string::npos);
    CHECK(dyn.extension() == ".txt");

    const auto lys(layers_from_basename(basename));
    CHECK(lys.string().find(stem) == 0);
    CHECK(lys.string().find(basename) == std::string::npos);
    CHECK(lys.string().find(search_log::default_layers_file)
          != std::string::npos);
    CHECK(lys.extension() == ".txt");

    const auto pop(population_from_basename(basename));
    CHECK(pop.string().find(stem) == 0);
    CHECK(pop.string().find(basename) == std::string::npos);
    CHECK(pop.string().find(search_log::default_population_file)
          != std::string::npos);
    CHECK(pop.extension() == ".txt");

    const auto sum(summary_from_basename(basename));
    CHECK(sum.string().find(stem) == 0);
    CHECK(sum.string().find(basename) == std::string::npos);
    CHECK(sum.string().find(search_log::default_summary_file)
          != std::string::npos);
    CHECK(sum.extension() == ".xml");

    CHECK(summary_from_basename("/path/to/file.csv")
          == "/path/to/file.summary.xml");

    CHECK(basename_from_summary(sum) == basename);
    CHECK(basename_from_summary("/path/to/file.summary.xml")
          == "/path/to/file.csv");
  }
}

TEST_CASE_FIXTURE(fixture1, "Saving snapshots")
{
  using namespace ultra;

  prob.params.population.individuals    = 30;
  prob.params.population.init_subgroups =  4;

  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);

  evolution evo(prob, eva);

  SUBCASE("Default - No log")
  {
    const auto sum(evo.run<alps_es>());

    CHECK(!sum.best().empty());
    CHECK(eva(sum.best().ind) == doctest::Approx(sum.best().fit));

    CHECK(!fs::exists(search_log::default_dynamic_file));
    CHECK(!fs::exists(search_log::default_layers_file));
    CHECK(!fs::exists(search_log::default_population_file));
  }

  SUBCASE("Default - User specified logs")
  {
    search_log logger;
    logger.dynamic = search_log::default_dynamic_file;
    logger.layers = search_log::default_layers_file;
    logger.population = search_log::default_population_file;

    const auto sum(evo.config({.logger = &logger}).run<alps_es>());

    CHECK(!sum.best().empty());
    CHECK(eva(sum.best().ind) == doctest::Approx(sum.best().fit));

    CHECK(fs::exists(search_log::default_dynamic_file));
    CHECK(fs::exists(search_log::default_layers_file));
    CHECK(fs::exists(search_log::default_population_file));
  }

  SUBCASE("Partial logs - Layers only")
  {
    search_log logger;
    logger.dynamic = {};
    logger.layers = search_log::default_layers_file;
    logger.population = {};

    const auto sum(evo.config({.logger = &logger}).run<alps_es>());

    CHECK(!sum.best().empty());
    CHECK(eva(sum.best().ind) == doctest::Approx(sum.best().fit));

    CHECK(!fs::exists(search_log::default_dynamic_file));
    CHECK(fs::exists(search_log::default_layers_file));
    CHECK(!fs::is_empty(search_log::default_layers_file));
    CHECK(!fs::exists(search_log::default_population_file));
  }

  SUBCASE("Stream sinks")
  {
    std::ostringstream dyn, lay, pop;

    search_log logger;
    logger.dynamic = dyn;
    logger.layers = lay;
    logger.population = pop;

    const auto sum(evo.config({.logger = &logger}).run<alps_es>());

    CHECK(!sum.best().empty());
    CHECK(!dyn.str().empty());
    CHECK(!lay.str().empty());
    CHECK(!pop.str().empty());

    CHECK(!fs::exists(search_log::default_dynamic_file));
    CHECK(!fs::exists(search_log::default_layers_file));
    CHECK(!fs::exists(search_log::default_population_file));
  }

  SUBCASE("String buffer sinks")
  {
    std::string dyn, lay, pop;

    search_log logger;
    logger.dynamic = &dyn;
    logger.layers = &lay;
    logger.population = &pop;

    const auto sum(evo.config({.logger = &logger}).run<alps_es>());

    CHECK(!sum.best().empty());
    CHECK(!dyn.empty());
    CHECK(!lay.empty());
    CHECK(!pop.empty());

    CHECK(!fs::exists(search_log::default_dynamic_file));
    CHECK(!fs::exists(search_log::default_layers_file));
    CHECK(!fs::exists(search_log::default_population_file));
  }

  fs::remove(search_log::default_dynamic_file);
  fs::remove(search_log::default_layers_file);
  fs::remove(search_log::default_population_file);
}

TEST_CASE_FIXTURE(fixture1, "Saving summary")
{
  using namespace std::chrono_literals;
  using namespace ultra;

  const auto fn(search_log::default_summary_file);

  struct file_guard
  {
    const char *path;
    ~file_guard()
    {
      std::error_code ec;
      fs::remove(path, ec);
    }
  } guard{fn};

  search_log logger;
  logger.summary = search_log::default_summary_file;

  bool classification(false);
  SUBCASE("Regression") {}
  SUBCASE("Classification") { classification = true; }

  random::engine().seed(1973);
  const gp::individual best_ind(prob);
  const std::array fitness {-2.0, -1.0, -3.0};
  const std::array accuracy {0.8, 0.95, 0.7};

  search_stats<gp::individual, double> stats;
  for (unsigned i(0); i < fitness.size(); ++i)
  {
    model_measurements<double> mm;
    mm.fitness = fitness[i];
    if (classification)
      mm.accuracy = accuracy[i];
    stats.update(best_ind, mm, 1000ms);
  }

  model_measurements<double> threshold;
  threshold.fitness = -1.5;
  if (classification)
    threshold.accuracy = 0.9999999;
  logger.save_summary(stats, threshold);

  CHECK(fs::exists(fn));

  tinyxml2::XMLDocument doc;
  REQUIRE(doc.LoadFile(fn) == tinyxml2::XML_SUCCESS);
  const auto *root(doc.FirstChildElement("ultra"));
  REQUIRE(root);
  const auto *summary(root->FirstChildElement("summary"));
  REQUIRE(summary);
  const auto *runs_el(summary->FirstChildElement("runs"));
  REQUIRE(runs_el);
  CHECK(runs_el->UnsignedText() == 3);
  const auto *success_el(summary->FirstChildElement("success_rate"));
  REQUIRE(success_el);
  if (classification)
    CHECK(success_el->DoubleText() == doctest::Approx(0.0));
  else
    CHECK(success_el->DoubleText() == doctest::Approx(1.0 / 3.0));
  const auto *thr_el(summary->FirstChildElement("threshold"));
  REQUIRE(thr_el);
  REQUIRE(thr_el->FirstChildElement("fitness"));
  CHECK(thr_el->FirstChildElement("fitness")->DoubleText()
        == doctest::Approx(-1.5));
  if (classification)
  {
    const auto *acc_el(thr_el->FirstChildElement("accuracy"));
    REQUIRE(acc_el);
    REQUIRE(acc_el->GetText());
    CHECK(std::string_view(acc_el->GetText()) == "0.9999999");
  }
  else
    CHECK_FALSE(thr_el->FirstChildElement("accuracy"));
  CHECK_FALSE(summary->FirstChildElement("elite"));

  const auto *measurements(summary->FirstChildElement("run_measurements"));
  REQUIRE(measurements);
  const auto *run(measurements->FirstChildElement("run"));
  for (const auto id : {1u, 0u, 2u})
  {
    REQUIRE(run);
    CHECK(run->UnsignedAttribute("id") == id);
    REQUIRE(run->FirstChildElement("fitness"));
    CHECK(run->FirstChildElement("fitness")->DoubleText()
          == doctest::Approx(fitness[id]));

    if (classification)
    {
      REQUIRE(run->FirstChildElement("accuracy"));
      CHECK(run->FirstChildElement("accuracy")->DoubleText()
            == doctest::Approx(accuracy[id]));
    }
    else
      CHECK_FALSE(run->FirstChildElement("accuracy"));

    run = run->NextSiblingElement("run");
  }
  CHECK_FALSE(run);
}

TEST_CASE("Sink states and validation")
{
  using namespace ultra;

  SUBCASE("Empty and null targets")
  {
    const search_log::sink s_default;
    const search_log::sink s_null(nullptr);
    const search_log::sink s_empty_str("");
    std::string *null_buf(nullptr);
    const search_log::sink s_null_buf(null_buf);

    CHECK(s_default.empty());
    CHECK(s_null.empty());
    CHECK(s_empty_str.empty());
    CHECK(s_null_buf.empty());
    CHECK(s_default.path() == nullptr);
  }

  SUBCASE("File, stream and string buffer targets")
  {
    const search_log::sink s_file("out.txt");
    CHECK(!s_file.empty());
    REQUIRE(s_file.path());
    CHECK(*s_file.path() == "out.txt");
    CHECK(s_file.is_valid("file"));

    const search_log::sink s_dir("out/");
    CHECK(!s_dir.empty());
    CHECK(!s_dir.is_valid("dir"));

    std::ostringstream oss;
    const search_log::sink s_stream(oss);
    CHECK(!s_stream.empty());
    CHECK(s_stream.path() == nullptr);
    CHECK(s_stream.is_valid("stream"));

    oss.setstate(std::ios::badbit);
    CHECK(!s_stream.is_valid("stream"));

    std::string buf;
    const search_log::sink s_buf(&buf);
    CHECK(!s_buf.empty());
    CHECK(s_buf.path() == nullptr);
    CHECK(s_buf.is_valid("buf"));
  }
}

TEST_CASE_FIXTURE(fixture1, "Saving summary to stream and string buffer")
{
  using namespace std::chrono_literals;
  using namespace ultra;

  random::engine().seed(1973);
  const gp::individual best_ind(prob);

  search_stats<gp::individual, double> stats;
  model_measurements<double> mm;
  mm.fitness = -2.0;
  stats.update(best_ind, mm, 1000ms);

  const model_measurements<double> threshold;

  SUBCASE("Stream sink")
  {
    std::ostringstream out;
    search_log logger;
    logger.summary = out;

    logger.save_summary(stats, threshold);

    CHECK(!fs::exists(search_log::default_summary_file));
    CHECK(ultra::crc32::verify_xml_signature(out.str()));

    tinyxml2::XMLDocument doc;
    REQUIRE(doc.Parse(out.str().c_str()) == tinyxml2::XML_SUCCESS);
    const auto *runs_el(doc.FirstChildElement("ultra")
                        ->FirstChildElement("summary")
                        ->FirstChildElement("runs"));
    REQUIRE(runs_el);
    CHECK(runs_el->UnsignedText() == 1);
  }

  SUBCASE("String buffer sink replaces previous summary")
  {
    std::string out;
    search_log logger;
    logger.summary = &out;

    logger.save_summary(stats, threshold);
    CHECK(ultra::crc32::verify_xml_signature(out));

    mm.fitness = -1.0;
    stats.update(best_ind, mm, 500ms);
    logger.save_summary(stats, threshold);

    CHECK(!fs::exists(search_log::default_summary_file));
    CHECK(ultra::crc32::verify_xml_signature(out));

    tinyxml2::XMLDocument doc;
    REQUIRE(doc.Parse(out.c_str()) == tinyxml2::XML_SUCCESS);
    const auto *runs_el(doc.FirstChildElement("ultra")
                        ->FirstChildElement("summary")
                        ->FirstChildElement("runs"));
    REQUIRE(runs_el);
    CHECK(runs_el->UnsignedText() == 2);
  }
}

TEST_CASE_FIXTURE(fixture1, "Dynamic log deduplicates unchanged best individual")
{
  using namespace ultra;

  prob.params.population.individuals = 10;
  prob.params.population.init_subgroups = 1;

  layered_population<gp::individual> pop(prob);
  test_evaluator<gp::individual> eva(test_evaluator_type::realistic);

  random::engine().seed(1973);
  const gp::individual ind1(prob);
  const gp::individual ind2(prob);
  REQUIRE(ind1 != ind2);

  const auto format_quoted([](const gp::individual &ind)
  {
    std::ostringstream ss;
    ss << out::in_line << ind;
    std::ostringstream q;
    q << std::quoted(ss.str());
    return q.str();
  });

  const std::string q1(format_quoted(ind1));
  const std::string q2(format_quoted(ind2));

  const auto extract_lines([](const std::string &text)
  {
    std::vector<std::string> lines;
    std::istringstream iss(text);
    for (std::string line; std::getline(iss, line); )
      if (!line.empty())
        lines.push_back(line);
    return lines;
  });

  ultra::summary<gp::individual, double> sum;
  sum.az = analyzer<gp::individual, double>(pop, eva);

  SUBCASE("Deduplicates across generations and resets on generation 0")
  {
    std::string dyn;
    search_log logger;
    logger.dynamic = &dyn;
    logger.layers = {};
    logger.population = {};
    logger.summary = {};

    // Generation 0 with empty best individual.
    sum.generation = 0;
    logger.save_snapshot(pop, sum);

    // Generation 1: first non-empty best individual is written quoted.
    sum.generation = 1;
    sum.update_if_better({ind1, 1.0});
    logger.save_snapshot(pop, sum);

    // Generation 2: unchanged best individual emits "=".
    sum.generation = 2;
    logger.save_snapshot(pop, sum);

    // Generation 3: improved best individual is written quoted.
    sum.generation = 3;
    sum.update_if_better({ind2, 2.0});
    logger.save_snapshot(pop, sum);

    // Generation 4: unchanged best individual emits "=".
    sum.generation = 4;
    logger.save_snapshot(pop, sum);

    // New run (generation 0) resets deduplication state even if best matches.
    sum.generation = 0;
    logger.save_snapshot(pop, sum);

    const auto lines(extract_lines(dyn));
    REQUIRE(lines.size() == 6);
    CHECK(lines[0].ends_with(" ?"));
    CHECK(lines[1].ends_with(" " + q1));
    CHECK(lines[2].ends_with(" ="));
    CHECK(lines[3].ends_with(" " + q2));
    CHECK(lines[4].ends_with(" ="));
    CHECK(lines[5].ends_with(" " + q2));
  }

  SUBCASE("Cache updates only after a successful append")
  {
    struct toggle_buf : std::stringbuf
    {
      bool fail {false};

      std::streamsize xsputn(const char *s, std::streamsize n) override
      {
        return fail ? 0 : std::stringbuf::xsputn(s, n);
      }
    };

    toggle_buf buf;
    std::ostream os(&buf);

    search_log logger;
    logger.dynamic = os;
    logger.layers = {};
    logger.population = {};
    logger.summary = {};

    // Generation 0 succeeds with ind1, caching ind1.
    sum.generation = 0;
    sum.update_if_better({ind1, 1.0});
    logger.save_snapshot(pop, sum);

    // Generation 1 fails to append ind2: cache must keep ind1.
    buf.fail = true;
    sum.generation = 1;
    sum.update_if_better({ind2, 2.0});
    logger.save_snapshot(pop, sum);

    os.clear();
    buf.fail = false;

    // Generation 2 succeeds with ind2: must write ind2, not "=".
    sum.generation = 2;
    logger.save_snapshot(pop, sum);

    // Generation 3 with unchanged ind2: now emits "=".
    sum.generation = 3;
    logger.save_snapshot(pop, sum);

    const auto lines(extract_lines(buf.str()));
    REQUIRE(lines.size() == 3);
    CHECK(lines[0].ends_with(" " + q1));
    CHECK(lines[1].ends_with(" " + q2));
    CHECK(lines[2].ends_with(" ="));
  }

  SUBCASE("Replacing sink resets deduplication cache")
  {
    std::string dyn1, dyn2;
    search_log logger;
    logger.dynamic = &dyn1;
    logger.layers = {};
    logger.population = {};
    logger.summary = {};

    sum.generation = 0;
    sum.update_if_better({ind1, 1.0});
    logger.save_snapshot(pop, sum);

    sum.generation = 1;
    logger.save_snapshot(pop, sum);

    // Replacing the sink mid-run resets its deduplication cache.
    logger.dynamic = &dyn2;

    sum.generation = 2;
    logger.save_snapshot(pop, sum);

    sum.generation = 3;
    logger.save_snapshot(pop, sum);

    const auto lines1(extract_lines(dyn1));
    REQUIRE(lines1.size() == 2);
    CHECK(lines1[0].ends_with(" " + q1));
    CHECK(lines1[1].ends_with(" ="));

    const auto lines2(extract_lines(dyn2));
    REQUIRE(lines2.size() == 2);
    CHECK(lines2[0].ends_with(" " + q1));
    CHECK(lines2[1].ends_with(" ="));
  }
}

TEST_CASE_FIXTURE(fixture1, "Population log uses defaultfloat formatting")
{
  using namespace ultra;

  prob.params.population.individuals = 2;
  prob.params.population.init_subgroups = 1;

  layered_population<gp::individual> pop(prob);
  random::engine().seed(1973);
  const gp::individual ind(prob);
  const auto uid(pop.layer(0).uid());

  std::string pop_log;
  search_log logger;
  logger.dynamic = {};
  logger.layers = {};
  logger.population = &pop_log;
  logger.summary = {};

  ultra::summary<gp::individual, double> sum;

  SUBCASE("Exact values")
  {
    sum.az.add(ind, -1.25, uid);
    sum.az.add(ind, 0.0, uid);
    logger.save_snapshot(pop, sum);

    CHECK(pop_log == "\n\n0 -1.25 1 0 1\n");
  }

  SUBCASE("Compact bins")
  {
    logger.population_bins = 2;
    sum.az.add(ind, 0.0, uid);
    sum.az.add(ind, 1.0, uid);
    sum.az.add(ind, 2.0, uid);
    logger.save_snapshot(pop, sum);

    CHECK(pop_log == "\n\n0 @ 0 1 1 2\n");
  }

  SUBCASE("Sparse bins retain shorter midpoint pairs")
  {
    logger.population_bins = 8;
    for (unsigned i(0); i < 8; ++i)
      sum.az.add(ind, i / 10.0, uid);
    sum.az.add(ind, 8.0, uid);
    logger.save_snapshot(pop, sum);

    CHECK(pop_log == "\n\n0 0.5 8 7.5 1\n");
  }
}

}  // TEST_SUITE
