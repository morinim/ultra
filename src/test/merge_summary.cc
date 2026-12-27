/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2026 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

#include "tinyxml2/tinyxml2.h"
#include "utility/xml_tools.h"

#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#endif


namespace fs = std::filesystem;
using tinyxml2::XMLDocument;
using tinyxml2::XMLElement;


const fs::path script {"merge_summary.py"};


// ------------------------------
// File helpers
// ------------------------------

[[nodiscard]] std::string read_all(const fs::path &p)
{
  std::ifstream in(p);
  REQUIRE_MESSAGE(in.good(), "Failed to open file: " << p.string());

  std::ostringstream oss;
  oss << in.rdbuf();
  return oss.str();
}

void write_all(const fs::path &p, const std::string &s)
{
  std::ofstream out(p);
  REQUIRE_MESSAGE(out.good(), "Failed to write file: " << p.string());

  out.write(s.data(), static_cast<std::streamsize>(s.size()));
  REQUIRE_MESSAGE(static_cast<bool>(out), "Write failed: " << p.string());
}

[[nodiscard]] fs::path make_temp_dir()
{
  const auto base(fs::temp_directory_path());

  std::random_device rd;
  std::mt19937_64 gen(rd());
  std::uniform_int_distribution<unsigned long long> dist;

  for (int i(0); i < 2000; ++i)
  {
    std::ostringstream name;
    name << "ultra_merge_summary_test_" << std::hex << dist(gen) << '_' << i;

    const auto candidate(base / name.str());

    std::error_code ec;
    if (fs::create_directory(candidate, ec))
      return candidate;

    if (ec && ec != std::errc::file_exists)
      FAIL("Unable to create a temporary directory: " << ec.message());
  }

  FAIL("Unable to create a temporary directory");
  return {};
}

int run_cli(const fs::path &a, const fs::path &b,
            const fs::path &out, const fs::path &err)
{
  std::ostringstream cmd;
  cmd << "python3 "
      << std::quoted(script.string()) << " "
      << std::quoted(a.string()) << " "
      << std::quoted(b.string()) << " "
      << std::quoted(out.string())
      << " 2> " << std::quoted(err.string());

  const int rc(std::system(cmd.str().c_str()));

#ifdef _WIN32
  return rc;
#else
  if (rc == -1) return rc;
  if (WIFEXITED(rc)) return WEXITSTATUS(rc);
  return rc;
#endif
}


// ------------------------------
// tinyxml2 navigation helpers
// ------------------------------
[[nodiscard]] XMLElement *require_child(XMLElement *parent, const char *name)
{
  REQUIRE_MESSAGE(parent != nullptr,
                  "Parent is null while looking for child: " << name);
  auto *child(parent->FirstChildElement(name));
  REQUIRE_MESSAGE(child != nullptr, "Missing element: " << name);

  return child;
}

[[nodiscard]] const char *require_text(XMLElement *el)
{
  REQUIRE_MESSAGE(el != nullptr, "Element is null while reading text");
  const char *t(el->GetText());
  REQUIRE_MESSAGE(t != nullptr, "Element has no text: " << el->Name());

  return t;
}

[[nodiscard]] long long require_ll(XMLElement *el)
{
  const char *t(require_text(el));
  char *end(nullptr);
  const long long v(std::strtoll(t, &end, 10));

  const bool valid_end(end != nullptr && *end == '\0');
  REQUIRE_MESSAGE(valid_end, "Not an integer: '" << t << "'");

  return v;
}

[[nodiscard]] double require_double(XMLElement *el)
{
  const char *t(require_text(el));
  char *end(nullptr);
  const double v(std::strtod(t, &end));

  const bool valid_end(end != nullptr && *end == '\0');
  REQUIRE_MESSAGE(valid_end, "Not a float: '" << t << "'");
  return v;
}

[[nodiscard]] std::vector<long long> read_solution_runs(XMLElement *summary)
{
  std::vector<long long> out;
  auto *solutions(require_child(summary, "solutions"));
  for (auto *r(solutions->FirstChildElement("run")); r;
       r = r->NextSiblingElement("run"))
    out.push_back(require_ll(r));
  return out;
}


// Verify `<checksum>XXXXXXXX</checksum>` matches CRC32 of the full XML bytes
// with checksum text replaced by "00000000" (exactly what the Python script
// does).
void check_checksum_matches(const std::string &xml_bytes)
{
  constexpr std::string_view open("<checksum>");
  constexpr std::string_view close("</checksum>");

  static auto to_hex8_upper([](auto v)
  {
    std::ostringstream oss;
    oss << std::uppercase << std::hex << std::setw(8) << std::setfill('0')
        << v;
    return oss.str();
  });

  const auto p0(xml_bytes.find(open));
  REQUIRE_MESSAGE(p0 != std::string::npos, "Missing <checksum> tag in output");

  const auto p1(xml_bytes.find(close, p0 + open.size()));
  REQUIRE_MESSAGE(p1 != std::string::npos, "Missing </checksum> tag in output");

  const auto checksum(xml_bytes.substr(p0 + open.size(),
                                       p1 - (p0 + open.size())));
  CHECK_MESSAGE(checksum.size() == ultra::crc32::checksum_length,
                "Checksum length is not valid: '" << checksum << "'");

  for (auto c : checksum)
    CHECK_MESSAGE(std::isxdigit(static_cast<unsigned char>(c)) != 0,
                  "Checksum contains non-hex digit: '" << checksum << "'");

  const std::string zeroed(ultra::crc32::replace_checksum_value(xml_bytes));

  const auto crc(ultra::crc32::calculate(zeroed));
  CHECK(to_hex8_upper(crc) == checksum);
}


// ------------------------------
// Test data builder
// ------------------------------
[[nodiscard]] std::string make_input_xml(int runs,
                                         int elapsed,
                                         double success,
                                         double mean,
                                         double stddev,
                                         double best_fitness,
                                         double best_score,
                                         int best_run,
                                         std::string_view best_code,
                                         std::initializer_list<int> solutions,
                                         std::string_view metric = "accuracy")
{
  // Inputs do not need a checksum tag; merge_summary parses only <summary>.
  std::ostringstream oss;
  oss << "<ultra>\n"
      << "  <summary>\n"
      << "    <runs>" << runs << "</runs>\n"
      << "    <elapsed_time>" << elapsed << "</elapsed_time>\n"
      << "    <success_rate>" << success << "</success_rate>\n"
      << "    <distributions>\n"
      << "      <fitness>\n"
      << "        <mean>" << mean << "</mean>\n"
      << "        <standard_deviation>" << stddev << "</standard_deviation>\n"
      << "      </fitness>\n"
      << "    </distributions>\n"
      << "    <best>\n"
      << "      <fitness>" << best_fitness << "</fitness>\n"
      << "      <" << metric << '>' << best_score << "</" << metric << ">\n"
      << "      <run>" << best_run << "</run>\n"
      << "      <code>" << best_code << "</code>\n"
      << "    </best>\n"
      << "    <solutions>\n";
  for (int s : solutions)
    oss << "      <run>" << s << "</run>\n";
  oss << "    </solutions>\n"
      << "  </summary>\n"
      << "</ultra>\n";
  return oss.str();
}

struct rm_entry
{
  int id;
  double fitness;
  double score;
};

[[nodiscard]] std::string add_run_measurements(
  std::string xml, std::initializer_list<rm_entry> runs,
  std::string_view metric = "accuracy")
{
  std::ostringstream rm;
  rm << std::setprecision(std::numeric_limits<double>::max_digits10)
     << "    <run_measurements>\n";
  for (const auto &r : runs)
    rm << "      <run id=\"" << r.id << "\"><fitness>" << r.fitness
       << "</fitness><" << metric << '>' << r.score << "</" << metric
       << "></run>\n";
  rm << "    </run_measurements>\n";

  const auto pos(xml.find("  </summary>"));
  REQUIRE(pos != std::string::npos);
  xml.insert(pos, rm.str());
  return xml;
}


TEST_SUITE("merge_summary")
{

TEST_CASE("merges two summaries and produces a checksum-valid output")
{
  REQUIRE_MESSAGE(fs::exists(script),
                  "Script not found at: " << script.string());

  const auto tmp(make_temp_dir());
  const auto a(tmp / "a.xml");
  const auto b(tmp / "b.xml");
  const auto out(tmp / "out.xml");
  const auto err(tmp / "err.txt");

  // A: `runs=3`.
  write_all(a, make_input_xml(/*runs*/3, /*elapsed*/10,
                              /*success*/0.5,
                              /*mean*/2.0, /*std*/1.0,
                              /*best_fitness*/5.0, /*best_accuracy*/0.90,
                              /*best_run*/1, /*best_code*/"A_CODE",
                              /*solutions*/{0, 2}));

  // B: `runs=2`, best_fitness higher => should win; `best_run` offset by
  // `A.runs`.
  write_all(b, make_input_xml(/*runs*/2, /*elapsed*/7,
                              /*success*/1.0,
                              /*mean*/4.0, /*std*/2.0,
                              /*best_fitness*/6.0, /*best_accuracy*/0.95,
                              /*best_run*/0, /*best_code*/"B_CODE",
                              /*solutions*/{1}));

  const int rc(run_cli(a, b, out, err));
  CHECK_MESSAGE(rc == 0, "CLI failed; stderr:\n" << read_all(err));

  const auto xml_bytes(read_all(out));

  // Parse with tinyxml2.
  XMLDocument doc;
  const auto parse_rc(doc.Parse(xml_bytes.c_str(), xml_bytes.size()));
  REQUIRE_MESSAGE(parse_rc == tinyxml2::XML_SUCCESS,
                  "Output XML parse failed: " << doc.ErrorStr());

  auto *ultra(doc.FirstChildElement("ultra"));
  REQUIRE(ultra != nullptr);

  auto *summary(require_child(ultra, "summary"));

  // `runs`, `elapsed_time`.
  CHECK(require_ll(require_child(summary, "runs")) == 5);
  CHECK(require_ll(require_child(summary, "elapsed_time")) == 17);

  // `success_rate = (0.5*3 + 1.0*2) / 5 = 0.7`.
  CHECK(doctest::Approx(require_double(require_child(summary, "success_rate")))
        .epsilon(1e-12) == 0.7);

  // `mean = (2*3 + 4*2)/5 = 2.8`.
  {
    auto *distributions(require_child(summary, "distributions"));
    auto *fitness(require_child(distributions, "fitness"));

    CHECK(doctest::Approx(require_double(require_child(fitness, "mean")))
          .epsilon(1e-12) == 2.8);
    // std is pooled; we don't hard-code it here, but we do require it to exist
    // and be finite.
    const double sd(require_double(require_child(fitness,
                                                 "standard_deviation")));
    CHECK(std::isfinite(sd));
    CHECK(sd >= 0.0);
  }

  // `best` comes from B; run offset by 3 => 3.
  {
    auto *best(require_child(summary, "best"));
    CHECK(doctest::Approx(require_double(require_child(best, "fitness")))
          .epsilon(1e-12) == 6.0);
    CHECK(doctest::Approx(require_double(require_child(best, "accuracy")))
          .epsilon(1e-12) == 0.95);
    CHECK(require_ll(require_child(best, "run")) == 3);
    CHECK(std::string(require_text(require_child(best, "code"))) == "B_CODE");
  }

  // Solutions merged with offset for B: [0,2] + [1+3] => [0,2,4].
  {
    const auto sol(read_solution_runs(summary));
    REQUIRE(sol.size() == 3);
    CHECK(sol[0] == 0);
    CHECK(sol[1] == 2);
    CHECK(sol[2] == 4);
  }

  // checksum validates against exact output bytes
  check_checksum_matches(xml_bytes);

  [[maybe_unused]] std::error_code ec;
  fs::remove_all(tmp, ec);
}

TEST_CASE("merges run_measurements, offsets ids, and orders best-first")
{
  REQUIRE_MESSAGE(fs::exists(script),
                  "Script not found at: " << script.string());

  const auto tmp(make_temp_dir());
  const auto a(tmp / "a.xml");
  const auto b(tmp / "b.xml");
  const auto out(tmp / "out.xml");
  const auto err(tmp / "err.txt");

  write_all(a, add_run_measurements(
                 make_input_xml(2, 1, 0.0, 1.0, 0.0, 2.0, 0.8, 0, "A", {}),
                 {{0, 2.0, 0.8}, {1, 1.0, 0.5}}));
  write_all(b, add_run_measurements(
                 make_input_xml(2, 1, 0.0, 1.0, 0.0, 3.0, 0.9, 1, "B", {}),
                 {{0, 2.0, 0.95}, {1, 3.0, 0.9}}));

  const int rc(run_cli(a, b, out, err));
  CHECK_MESSAGE(rc == 0, "CLI failed; stderr:\n" << read_all(err));

  XMLDocument doc;
  REQUIRE(doc.LoadFile(out.string().c_str()) == tinyxml2::XML_SUCCESS);
  auto *summary(require_child(doc.FirstChildElement("ultra"), "summary"));
  CHECK(summary->FirstChildElement("elite") == nullptr);
  auto *rm(require_child(summary, "run_measurements"));
  auto *run(rm->FirstChildElement("run"));
  for (const int expected_id : {3, 2, 0, 1})
  {
    REQUIRE(run != nullptr);
    CHECK(run->IntAttribute("id") == expected_id);
    run = run->NextSiblingElement("run");
  }
  CHECK(run == nullptr);

  [[maybe_unused]] std::error_code ec;
  fs::remove_all(tmp, ec);
}

TEST_CASE("merged run_measurements preserve round-trip precision")
{
  REQUIRE_MESSAGE(fs::exists(script),
                  "Script not found at: " << script.string());

  const auto tmp(make_temp_dir());
  const auto a(tmp / "a.xml");
  const auto b(tmp / "b.xml");
  const auto out(tmp / "out.xml");
  const auto err(tmp / "err.txt");

  const auto with_thr([](std::string xml, const std::string &thr_block)
  {
    const auto pos(xml.find("<distributions>"));
    REQUIRE(pos != std::string::npos);
    xml.insert(pos, thr_block);
    return xml;
  });

  const std::string thr("<threshold><accuracy>0.9999999999999</accuracy>"
                        "</threshold>");
  write_all(a, with_thr(add_run_measurements(
                 make_input_xml(1, 1, 0.0, -1.0, 0.0, -1.0, 0.9999999999998,
                                0, "A", {}),
                 {{0, -1.2345678901234567, 0.9999999999998}}), thr));
  write_all(b, with_thr(add_run_measurements(
                 make_input_xml(1, 1, 0.0, -2.0, 0.0, -2.0, 0.9999999999997,
                                0, "B", {}),
                 {{0, -2.3456789012345678, 0.9999999999997}}), thr));

  const int rc(run_cli(a, b, out, err));
  CHECK_MESSAGE(rc == 0, "CLI failed; stderr:\n" << read_all(err));

  XMLDocument doc;
  REQUIRE(doc.LoadFile(out.string().c_str()) == tinyxml2::XML_SUCCESS);
  auto *summary(require_child(doc.FirstChildElement("ultra"), "summary"));
  auto *rm(require_child(summary, "run_measurements"));
  auto *r0(require_child(rm, "run"));
  auto *r1(r0->NextSiblingElement("run"));
  REQUIRE(r1 != nullptr);

  const double thr_acc(require_double(
    require_child(require_child(summary, "threshold"), "accuracy")));
  const double acc0(require_double(require_child(r0, "accuracy")));
  const double acc1(require_double(require_child(r1, "accuracy")));
  CHECK(std::bit_cast<std::uint64_t>(
          require_double(require_child(r0, "fitness")))
        == std::bit_cast<std::uint64_t>(-1.2345678901234567));
  CHECK(std::bit_cast<std::uint64_t>(acc0)
        == std::bit_cast<std::uint64_t>(0.9999999999998));
  CHECK(std::bit_cast<std::uint64_t>(
          require_double(require_child(r1, "fitness")))
        == std::bit_cast<std::uint64_t>(-2.3456789012345678));
  CHECK(std::bit_cast<std::uint64_t>(acc1)
        == std::bit_cast<std::uint64_t>(0.9999999999997));
  CHECK(acc0 < thr_acc);
  CHECK(acc1 < thr_acc);

  [[maybe_unused]] std::error_code ec;
  fs::remove_all(tmp, ec);
}

TEST_CASE("Fails cleanly on missing required nodes (exit code 2)")
{
  REQUIRE_MESSAGE(fs::exists(script),
                  "Script not found at: " << script.string());

  const auto tmp(make_temp_dir());
  const auto a(tmp / "a.xml");
  const auto b(tmp / "b.xml");
  const auto out(tmp / "out.xml");
  const auto err(tmp / "err.txt");

  // Missing <solutions> in A -> UltraParseError -> exit 2.
  const std::string bad(
      "<ultra><summary>"
      "<runs>1</runs>"
      "<elapsed_time>1</elapsed_time>"
      "<success_rate>1</success_rate>"
      "<distributions><fitness><mean>0</mean><standard_deviation>0</standard_deviation></fitness></distributions>"
      "<best><fitness>0</fitness><accuracy>1</accuracy><run>0</run><code>x</code></best>"
      "</summary></ultra>");
  write_all(a, bad);

  write_all(b, make_input_xml(1, 1, 1.0, 0.0, 0.0, 0.0, 1.0, 0, "OK", {0}));

  const int rc(run_cli(a, b, out, err));
  CHECK(rc == 2);

  const auto stderr_txt(read_all(err));
  CHECK_MESSAGE(stderr_txt.find("missing required node 'solutions'")
                != std::string::npos,
                "Unexpected stderr:\n" << stderr_txt);

  [[maybe_unused]] std::error_code ec;
  fs::remove_all(tmp, ec);
}

TEST_CASE("Fails cleanly on negative standard_deviation (exit code 2)")
{
  REQUIRE_MESSAGE(fs::exists(script),
                  "Script not found at: " << script.string());

  const auto tmp(make_temp_dir());
  const auto a(tmp / "a.xml");
  const auto b(tmp / "b.xml");
  const auto out(tmp / "out.xml");
  const auto err(tmp / "err.txt");

  // A: negative standard deviation -> should be rejected by parse_ultra_file().
  const std::string bad(
      "<ultra><summary>"
      "<runs>2</runs>"
      "<elapsed_time>1</elapsed_time>"
      "<success_rate>1</success_rate>"
      "<distributions><fitness>"
      "<mean>0</mean>"
      "<standard_deviation>-0.1</standard_deviation>"
      "</fitness></distributions>"
      "<best><fitness>0</fitness><accuracy>1</accuracy><run>0</run><code>x</code></best>"
      "<solutions><run>0</run></solutions>"
      "</summary></ultra>");

  write_all(a, bad);

  // B: valid file.
  write_all(b, make_input_xml(
    /*runs*/2, /*elapsed*/1,
    /*success*/1.0,
    /*mean*/0.0, /*stddev*/0.0,
    /*best_fitness*/0.0, /*best_accuracy*/1.0,
    /*best_run*/0, /*best_code*/"OK",
    /*solutions*/{0}));

  const int rc(run_cli(a, b, out, err));
  CHECK(rc == 2);

  const auto stderr_txt(read_all(err));
  CHECK_MESSAGE(
    stderr_txt.find("standard_deviation must be finite and non-negative")
    != std::string::npos,
    "Unexpected stderr:\n" << stderr_txt);

  [[maybe_unused]] std::error_code ec;
  fs::remove_all(tmp, ec);
}

TEST_CASE("CLI directory mode works when both inputs are directories")
{
  REQUIRE_MESSAGE(fs::exists(script),
                  "Script not found at: " << script.string());

  const auto tmp(make_temp_dir());
  const auto dir_a(tmp / "dir_a");
  const auto dir_b(tmp / "dir_b");
  const auto out_dir(tmp / "out_dir");
  const auto err(tmp / "err.txt");

  REQUIRE(fs::create_directory(dir_a));
  REQUIRE(fs::create_directory(dir_b));

  // Matching filenames should be merged.
  write_all(dir_a / "same.summary.xml",
            make_input_xml(/*runs*/2, /*elapsed*/3,
                           /*success*/0.5,
                           /*mean*/1.0, /*stddev*/0.5,
                           /*best_fitness*/2.0, /*best_accuracy*/0.8,
                           /*best_run*/1, /*best_code*/"A",
                           /*solutions*/{0}));

  write_all(dir_b / "same.summary.xml",
            make_input_xml(/*runs*/1, /*elapsed*/4,
                           /*success*/1.0,
                           /*mean*/3.0, /*stddev*/0.0,
                           /*best_fitness*/4.0, /*best_accuracy*/0.9,
                           /*best_run*/0, /*best_code*/"B",
                           /*solutions*/{0}));

  // Non-matching filenames should be copied.
  write_all(dir_a / "only_a.summary.xml",
            make_input_xml(/*runs*/1, /*elapsed*/1,
                           /*success*/1.0,
                           /*mean*/0.0, /*stddev*/0.0,
                           /*best_fitness*/1.0, /*best_accuracy*/1.0,
                           /*best_run*/0, /*best_code*/"ONLY_A",
                           /*solutions*/{0}));

  const int rc(run_cli(dir_a, dir_b, out_dir, err));
  CHECK_MESSAGE(rc == 0, "CLI failed; stderr:\n" << read_all(err));

  CHECK(fs::is_directory(out_dir));
  CHECK(fs::exists(out_dir / "same.summary.xml"));
  CHECK(fs::exists(out_dir / "only_a.summary.xml"));

  // Spot-check merged file content.
  {
    const auto xml_bytes(read_all(out_dir / "same.summary.xml"));

    XMLDocument doc;
    const auto parse_rc(doc.Parse(xml_bytes.c_str(), xml_bytes.size()));
    REQUIRE_MESSAGE(parse_rc == tinyxml2::XML_SUCCESS,
                    "Output XML parse failed: " << doc.ErrorStr());

    auto *ultra(doc.FirstChildElement("ultra"));
    REQUIRE(ultra != nullptr);

    auto *summary(require_child(ultra, "summary"));
    CHECK(require_ll(require_child(summary, "runs")) == 3);
    CHECK(require_ll(require_child(summary, "elapsed_time")) == 7);

    auto *best(require_child(summary, "best"));
    CHECK(doctest::Approx(require_double(require_child(best, "fitness")))
          .epsilon(1e-12) == 4.0);
    CHECK(require_ll(require_child(best, "run")) == 2);  // B offset by A.runs

    check_checksum_matches(xml_bytes);
  }

  [[maybe_unused]] std::error_code ec;
  fs::remove_all(tmp, ec);
}

TEST_CASE("CLI directory mode supports in-place merge into an input directory")
{
  REQUIRE_MESSAGE(fs::exists(script),
                  "Script not found at: " << script.string());

  const auto tmp(make_temp_dir());
  const auto dir_a(tmp / "dir_a");
  const auto dir_b(tmp / "dir_b");
  const auto err(tmp / "err.txt");

  REQUIRE(fs::create_directory(dir_a));
  REQUIRE(fs::create_directory(dir_b));

  write_all(dir_a / "same.summary.xml",
            make_input_xml(/*runs*/2, /*elapsed*/3,
                           /*success*/0.5,
                           /*mean*/1.0, /*stddev*/0.5,
                           /*best_fitness*/2.0, /*best_accuracy*/0.8,
                           /*best_run*/1, /*best_code*/"A",
                           /*solutions*/{0}));
  write_all(dir_b / "same.summary.xml",
            make_input_xml(/*runs*/1, /*elapsed*/4,
                           /*success*/1.0,
                           /*mean*/3.0, /*stddev*/0.0,
                           /*best_fitness*/4.0, /*best_accuracy*/0.9,
                           /*best_run*/0, /*best_code*/"B",
                           /*solutions*/{0}));

  const auto only_a_xml(make_input_xml(/*runs*/1, /*elapsed*/1,
                                       /*success*/1.0,
                                       /*mean*/0.0, /*stddev*/0.0,
                                       /*best_fitness*/1.0, /*best_accuracy*/1.0,
                                       /*best_run*/0, /*best_code*/"ONLY_A",
                                       /*solutions*/{0}));
  write_all(dir_a / "only_a.summary.xml", only_a_xml);
  write_all(dir_b / "only_b.summary.xml",
            make_input_xml(/*runs*/1, /*elapsed*/2,
                           /*success*/1.0,
                           /*mean*/0.5, /*stddev*/0.0,
                           /*best_fitness*/1.5, /*best_accuracy*/1.0,
                           /*best_run*/0, /*best_code*/"ONLY_B",
                           /*solutions*/{0}));

  const int rc(run_cli(dir_a, dir_b, dir_a, err));
  CHECK_MESSAGE(rc == 0, "CLI failed; stderr:\n" << read_all(err));
  CHECK(read_all(dir_a / "only_a.summary.xml") == only_a_xml);
  CHECK(fs::exists(dir_a / "only_b.summary.xml"));

  const auto merged_xml(read_all(dir_a / "same.summary.xml"));
  XMLDocument doc;
  REQUIRE(doc.Parse(merged_xml.c_str(), merged_xml.size())
          == tinyxml2::XML_SUCCESS);
  auto *summary(require_child(doc.FirstChildElement("ultra"), "summary"));
  CHECK(require_ll(require_child(summary, "runs")) == 3);
  check_checksum_matches(merged_xml);

  [[maybe_unused]] std::error_code ec;
  fs::remove_all(tmp, ec);
}

TEST_CASE("Thresholds must match when present in merged summaries")
{
  REQUIRE_MESSAGE(fs::exists(script),
                  "Script not found at: " << script.string());

  const auto with_threshold([](std::string xml, const std::string &thr_block)
  {
    const auto pos(xml.find("<distributions>"));
    REQUIRE(pos != std::string::npos);
    xml.insert(pos, thr_block);
    return xml;
  });

  const auto tmp(make_temp_dir());
  const auto a(tmp / "a.xml");
  const auto b(tmp / "b.xml");
  const auto out(tmp / "out.xml");
  const auto err(tmp / "err.txt");

  const auto base_a(make_input_xml(
    /*runs*/2, /*elapsed*/3, /*success*/0.5,
    /*mean*/1.0, /*stddev*/0.5,
    /*best_fitness*/2.0, /*best_accuracy*/0.8,
    /*best_run*/1, /*best_code*/"A", /*solutions*/{0}));
  const auto base_b(make_input_xml(
    /*runs*/1, /*elapsed*/4, /*success*/1.0,
    /*mean*/3.0, /*stddev*/0.0,
    /*best_fitness*/4.0, /*best_accuracy*/0.9,
    /*best_run*/0, /*best_code*/"B", /*solutions*/{0}));

  SUBCASE("R2 survives merging and breaks fitness ties")
  {
    const auto regression([&](double score, std::string_view code)
    {
      return with_threshold(add_run_measurements(
        make_input_xml(1, 1, 1.0, -1, 0, -1, score, 0, code, {0}, "r2"),
        {{0, -1, score}}, "r2"), "<threshold><r2>-1</r2></threshold>");
    });
    write_all(a, regression(-1, "A"));
    write_all(b, regression(-0.5, "B"));
    REQUIRE(run_cli(a, b, out, err) == 0);

    XMLDocument doc;
    REQUIRE(doc.LoadFile(out.string().c_str()) == tinyxml2::XML_SUCCESS);
    auto *summary(require_child(doc.FirstChildElement("ultra"), "summary"));
    auto *threshold(require_child(summary, "threshold"));
    CHECK(require_double(require_child(threshold, "r2")) == doctest::Approx(-1));
    auto *best(require_child(summary, "best"));
    CHECK_FALSE(best->FirstChildElement("accuracy"));
    CHECK(require_double(require_child(best, "r2")) == doctest::Approx(-0.5));
    CHECK(require_ll(require_child(best, "run")) == 1);
    auto *runs(require_child(summary, "run_measurements"));
    auto *first(require_child(runs, "run"));
    CHECK(first->IntAttribute("id") == 1);
    CHECK(require_double(require_child(first, "r2")) == doctest::Approx(-0.5));
  }

  SUBCASE("different R2 thresholds fail")
  {
    write_all(a, with_threshold(base_a, "<threshold><r2>0</r2></threshold>"));
    write_all(b, with_threshold(base_b, "<threshold><r2>1</r2></threshold>"));
    CHECK(run_cli(a, b, out, err) == 2);
    CHECK(read_all(err).contains("mismatched thresholds"));
  }

  SUBCASE("matching thresholds are preserved")
  {
    const std::string thr("<threshold><fitness>-1.5</fitness>"
                          "<accuracy>0.9</accuracy></threshold>");
    write_all(a, with_threshold(base_a, thr));
    write_all(b, with_threshold(base_b, thr));

    const int rc(run_cli(a, b, out, err));
    CHECK_MESSAGE(rc == 0, "CLI failed; stderr:\n" << read_all(err));

    const auto merged_xml(read_all(out));
    XMLDocument doc;
    REQUIRE(doc.Parse(merged_xml.c_str(), merged_xml.size())
            == tinyxml2::XML_SUCCESS);
    auto *summary(require_child(doc.FirstChildElement("ultra"), "summary"));
    auto *thr_el(require_child(summary, "threshold"));
    CHECK(doctest::Approx(require_double(require_child(thr_el, "fitness")))
          == -1.5);
    CHECK(doctest::Approx(require_double(require_child(thr_el, "accuracy")))
          == 0.9);
    check_checksum_matches(merged_xml);
  }

  SUBCASE("matching high-precision thresholds preserve round-trip precision")
  {
    const std::string thr("<threshold><fitness>-1.2345678901234567</fitness>"
                          "<accuracy>0.9999999999999</accuracy></threshold>");
    write_all(a, with_threshold(base_a, thr));
    write_all(b, with_threshold(base_b, thr));

    const int rc(run_cli(a, b, out, err));
    CHECK_MESSAGE(rc == 0, "CLI failed; stderr:\n" << read_all(err));

    const auto merged_xml(read_all(out));
    XMLDocument doc;
    REQUIRE(doc.Parse(merged_xml.c_str(), merged_xml.size())
            == tinyxml2::XML_SUCCESS);
    auto *summary(require_child(doc.FirstChildElement("ultra"), "summary"));
    auto *thr_el(require_child(summary, "threshold"));
    CHECK(std::bit_cast<std::uint64_t>(
            require_double(require_child(thr_el, "fitness")))
          == std::bit_cast<std::uint64_t>(-1.2345678901234567));
    CHECK(std::bit_cast<std::uint64_t>(
            require_double(require_child(thr_el, "accuracy")))
          == std::bit_cast<std::uint64_t>(0.9999999999999));
    check_checksum_matches(merged_xml);
  }

  SUBCASE("slightly different thresholds near zero or one fail")
  {
    write_all(a, with_threshold(base_a, "<threshold><fitness>-1e-13</fitness></threshold>"));
    write_all(b, with_threshold(base_b, "<threshold><fitness>0</fitness></threshold>"));

    CHECK(run_cli(a, b, out, err) == 2);
    CHECK(read_all(err).find("mismatched thresholds") != std::string::npos);

    write_all(a, with_threshold(base_a, "<threshold><accuracy>0.9999999999991</accuracy></threshold>"));
    write_all(b, with_threshold(base_b, "<threshold><accuracy>0.9999999999999</accuracy></threshold>"));

    CHECK(run_cli(a, b, out, err) == 2);
    CHECK(read_all(err).find("mismatched thresholds") != std::string::npos);
  }

  SUBCASE("different threshold values fail")
  {
    write_all(a, with_threshold(base_a, "<threshold><fitness>-1.5</fitness></threshold>"));
    write_all(b, with_threshold(base_b, "<threshold><fitness>-2.0</fitness></threshold>"));

    CHECK(run_cli(a, b, out, err) == 2);
    CHECK(read_all(err).find("mismatched thresholds") != std::string::npos);
  }

  SUBCASE("presence vs absence of threshold fails")
  {
    write_all(a, with_threshold(base_a, "<threshold><accuracy>0.9</accuracy></threshold>"));
    write_all(b, base_b);

    CHECK(run_cli(a, b, out, err) == 2);
    CHECK(read_all(err).find("mismatched thresholds") != std::string::npos);
  }

  [[maybe_unused]] std::error_code ec;
  fs::remove_all(tmp, ec);
}

}  // TEST_SUITE
