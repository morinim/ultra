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

#include "kernel/random.h"
#include "kernel/gp/src/dataframe.h"

#include <sstream>

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "third_party/doctest/doctest.h"

class random_csv_line
{
public:
  explicit random_csv_line(const std::vector<ultra::domain_t> &format)
    : head_(format.front()), tail_(std::next(format.begin()), format.end())
  {
    Expects(format.size());
  }

  [[nodiscard]] std::string get() const
  {
    using namespace ultra;

    const auto random_field([](domain_t d)
    {
      switch (d)
      {
      case d_int:
        return std::to_string(random::between(0, 100000000));
      case d_double:
        return std::to_string(random::between(0.0, 1000.0));
      default:
      {
        const auto random_char([]
        {
          return random::element(std::string(
                                   "0123456789"
                                   "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                   "abcdefghijklmnopqrstuvwxyz"));
        });

        std::string s;
        std::generate_n(std::back_inserter(s),
                        random::between(1, 40),
                        random_char);

        return "\"" + s + "\"";
      }
      }
    });

    std::string line(random_field(head_));

    for (auto d : tail_)
      line += "," + random_field(d);

    return line;
  }

private:
  const ultra::domain_t head_;
  const std::vector<ultra::domain_t> tail_;
};

TEST_SUITE("DATAFRAME")
{

TEST_CASE("push_back / insert")
{
  using namespace ultra;
  using ultra::src::dataframe;

  dataframe d1;

  const std::size_t nr(1000);

  for (std::size_t i(0); i < nr; ++i)
  {
    src::example ex;

    ex.input = std::vector<value_t>{random::sup(1000.0),
                                    random::sup(1000.0),
                                    random::sup(1000.0)};
    ex.output = random::sup(1000.0);

    d1.push_back(ex);
  }

  CHECK(d1.size() == nr);

  dataframe d2;
  d2.insert(d2.begin(), d1.begin(), d1.end());

  CHECK(std::ranges::equal(d1, d2));
}

TEST_CASE("set_schema")
{
  using namespace ultra;
  using ultra::src::dataframe;

  dataframe d;

  d.set_schema({{"Y", d_double},
                {"X1", d_double}, {"X2", d_double}, {"X3", d_double}});

  const std::size_t nr(1000);

  for (std::size_t i(0); i < nr; ++i)
  {
    src::example ex;

    ex.output = random::sup(1000.0);
    ex.input = std::vector<value_t>{random::sup(1000.0),
                                    random::sup(1000.0),
                                    random::sup(1000.0)};

    d.push_back(ex);
  }

  CHECK(d.columns.size() == 4);
  CHECK(d.columns[0].name() == "Y");
  CHECK(d.columns[1].name() == "X1");
  CHECK(d.columns[2].name() == "X2");
  CHECK(d.columns[3].name() == "X3");
  CHECK(std::ranges::all_of(
          d.columns,
          [](const auto &c) { return c.domain() == d_double; }));

  CHECK(d.size() == nr);
  CHECK(d.task() == src::task_t::regression);
  CHECK(d.classes() == 0);
  CHECK(d.variables() == 3);
  CHECK(d.is_valid());
}

TEST_CASE("push_back registers string instances for user-provided examples")
{
  using namespace ultra;
  using ultra::src::dataframe;

  dataframe d;
  d.set_schema({{"Y", d_double},
                {"X1", d_string},
                {"X2", d_double}});

  src::example ex1;
  ex1.output = 1.0;
  ex1.input = {D_STRING("alpha"), 3.14};

  src::example ex2;
  ex2.output = 2.0;
  ex2.input = {D_STRING("beta"), 2.71};

  d.push_back(ex1, true);
  d.push_back(ex2, true);

  CHECK(d.size() == 2);
  CHECK(d.columns[1].states() == std::set<value_t>{"alpha", "beta"});
}

TEST_CASE("swap")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream is(debug::sr);
  dataframe sr(is);
  CHECK(sr.size() == debug::SR_COUNT);

  const dataframe backup(sr);
  CHECK(backup.size() == sr.size());

  dataframe empty;
  CHECK(empty.empty());

  sr.swap(empty);

  CHECK(std::ranges::equal(empty, backup));
  CHECK(empty.columns.size() == backup.columns.size());
  CHECK(sr.empty());
  CHECK(sr.columns.empty());
}

TEST_CASE("Filtering")
{
  using namespace ultra;
  using ultra::src::dataframe;

  constexpr std::size_t LINES(1000);
  std::string random_csv;
  random_csv_line line({d_int, d_string, d_int, d_double, d_double, d_string});

  for (std::size_t lines(LINES); lines; --lines)
    random_csv += line.get() + "\n";

  std::istringstream ss(random_csv);

  SUBCASE("Random dataframe")
  {
    dataframe d;
    CHECK(d.read(ss));
    CHECK(d.size() == LINES);
  }

  SUBCASE("Random dataframe / random filtering")
  {
    dataframe::params p;
    p.filter = [](auto &) { return random::boolean(); };

    dataframe d;
    d.read(ss, p);

    const auto half(LINES / 2);
    CHECK(10 * d.size() <= 11 * half);
    CHECK(9 * half <= 10 * d.size());
  }

  SUBCASE("Non-seekable stream reading")
  {
    class non_seekable_streambuf : public std::streambuf
    {
    public:
      non_seekable_streambuf(const std::string &data) : data_(data)
      {
        setg(data_.data(), data_.data(), data_.data() + data_.size());
      }

    protected:
      pos_type seekoff(off_type, std::ios_base::seekdir,
                       std::ios_base::openmode) override
      {
        return pos_type(off_type(-1));
      }

      pos_type seekpos(pos_type, std::ios_base::openmode) override
      {
        return pos_type(off_type(-1));
      }

    private:
      std::string data_;
    };

    non_seekable_streambuf buf(random_csv);
    std::istream stream(&buf);

    dataframe d;
    CHECK(d.read(stream));
    CHECK(d.size() == LINES);
  }

  SUBCASE("CSV header starting with angle bracket")
  {
    std::istringstream csv_ss("<target>,feature1,feature2\n1.0,2.0,3.0\n4.0,5.0,6.0\n");
    dataframe d;
    CHECK(d.read(csv_ss) == 2);
    CHECK(d.columns[0].name() == "<target>");
    CHECK(d.columns[1].name() == "feature1");
    CHECK(d.columns[2].name() == "feature2");
  }
}

TEST_CASE("CSV header detection compares fixed-width strings")
{
  const std::string field(35, 'x');
  const std::string row(field + "," + field + "\n");

  std::istringstream with_header("code,label\n" + row + row);
  CHECK(pocket_csv::sniffer(with_header).has_header
        == pocket_csv::dialect::HAS_HEADER);

  std::istringstream without_header(row + row + row);
  CHECK(pocket_csv::sniffer(without_header).has_header
        == pocket_csv::dialect::NO_HEADER);
}

TEST_CASE("load_csv headers")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream wine(debug::wine);

  constexpr std::size_t ncol(12);

  dataframe d;
  dataframe::params p;

  CHECK(d.columns.size() == 0);
  CHECK(d.columns.empty());

  CHECK(d.read(wine, p) == debug::WINE_COUNT);
  CHECK(d.is_valid());

  CHECK(d.columns.size() == ncol);
  CHECK(!d.columns.empty());

  CHECK(d.columns[ 0].name() ==        "fixed acidity");
  CHECK(d.columns[ 1].name() ==     "volatile acidity");
  CHECK(d.columns[ 2].name() ==          "citric acid");
  CHECK(d.columns[ 3].name() ==       "residual sugar");
  CHECK(d.columns[ 4].name() ==            "chlorides");
  CHECK(d.columns[ 5].name() ==  "free sulfur dioxide");
  CHECK(d.columns[ 6].name() == "total sulfur dioxide");
  CHECK(d.columns[ 7].name() ==              "density");
  CHECK(d.columns[ 8].name() ==                   "pH");
  CHECK(d.columns[ 9].name() ==            "sulphates");
  CHECK(d.columns[10].name() ==              "alcohol");
  CHECK(d.columns[11].name() ==              "quality");

  CHECK(d.columns.begin()->name() == d.columns[       0].name());
  CHECK(d.columns.begin()->name() ==   d.columns.front().name());
  CHECK(d.columns.back().name()   == d.columns[ncol - 1].name());

  std::size_t count(0);
  for (const auto &c: d.columns)
  {
    ++count;
    CHECK(c.domain() == (count < ncol ? d_double : d_int));
  }
  CHECK(count == ncol);

  CHECK(d.task() == src::task_t::regression);
  CHECK(d.classes() == 0);
  CHECK(d.front().input.size() == ncol - 1);

  for (const auto &e : d)
  {
    CHECK(std::holds_alternative<D_DOUBLE>(e.output));

    CHECK(std::all_of(
            e.input.begin(), std::prev(e.input.end()),
            [](auto i) { return std::holds_alternative<D_DOUBLE>(i); }));
    CHECK(std::holds_alternative<D_INT>(e.input.back()));
  }
}

TEST_CASE("load_csv output_index")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream abalone(debug::abalone);

  constexpr std::size_t ncol(9);

  dataframe d;
  dataframe::params p;
  p.output_index = 8;

  CHECK(d.columns.size() == 0);
  CHECK(d.columns.empty());

  CHECK(d.read(abalone, p) == debug::ABALONE_COUNT);
  CHECK(d.is_valid());

  CHECK(d.columns.size() == ncol);
  CHECK(!d.columns.empty());

  CHECK(d.columns[ 0].name() ==          "rings");
  CHECK(d.columns[ 1].name() ==            "sex");
  CHECK(d.columns[ 2].name() ==         "length");
  CHECK(d.columns[ 3].name() ==       "diameter");
  CHECK(d.columns[ 4].name() ==         "height");
  CHECK(d.columns[ 5].name() ==   "whole weight");
  CHECK(d.columns[ 6].name() == "shucked weight");
  CHECK(d.columns[ 7].name() == "viscera weight");
  CHECK(d.columns[ 8].name() ==   "shell weight");

  CHECK(d.columns.begin()->name() == d.columns[       0].name());
  CHECK(d.columns.begin()->name() ==   d.columns.front().name());
  CHECK(d.columns.back().name()   == d.columns[ncol - 1].name());

  CHECK(d.columns[0].domain() == d_int);
  CHECK(d.columns[1].domain() == d_string);
  CHECK(d.columns[2].domain() == d_double);

  CHECK(d.task() == src::task_t::regression);
  CHECK(d.classes() == 0);
  CHECK(d.front().input.size() == ncol - 1);

  CHECK(std::holds_alternative<D_INT>(d.front().output));
  CHECK(std::holds_alternative<D_STRING>(d.front().input[0]));
  CHECK(std::holds_alternative<D_DOUBLE>(d.front().input[1]));
}

TEST_CASE("load_csv no output_index")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream ecoli(debug::ecoli);

  constexpr std::size_t ncol(9);

  dataframe d;
  dataframe::params p;
  p.output_index = std::nullopt;

  CHECK(d.columns.size() == 0);
  CHECK(d.columns.empty());

  CHECK(d.read(ecoli, p) == debug::ECOLI_COUNT);
  CHECK(d.is_valid());

  CHECK(d.columns.size() == ncol + 1);
  CHECK(!d.columns.empty());

  CHECK(d.columns[ 0].name() ==              "");
  CHECK(d.columns[ 1].name() == "sequence name");
  CHECK(d.columns[ 2].name() ==           "mcg");
  CHECK(d.columns[ 3].name() ==           "gvh");
  CHECK(d.columns[ 4].name() ==           "lip");
  CHECK(d.columns[ 5].name() ==           "chg");
  CHECK(d.columns[ 6].name() ==           "aac");
  CHECK(d.columns[ 7].name() ==          "alm1");
  CHECK(d.columns[ 8].name() ==          "alm2");
  CHECK(d.columns[ 9].name() ==  "localization");

  CHECK(d.columns.begin()->name() == d.columns[       0].name());
  CHECK(d.columns.begin()->name() ==   d.columns.front().name());
  CHECK(d.columns.back().name()   ==     d.columns[ncol].name());

  CHECK(d.columns[0].domain() == d_void);
  CHECK(d.columns[1].domain() == d_string);
  CHECK(d.columns[2].domain() == d_double);
  CHECK(d.columns[3].domain() == d_double);
  CHECK(d.columns[4].domain() == d_double);
  CHECK(d.columns[5].domain() == d_double);
  CHECK(d.columns[6].domain() == d_double);
  CHECK(d.columns[7].domain() == d_double);
  CHECK(d.columns[8].domain() == d_double);
  CHECK(d.columns[9].domain() == d_string);

  CHECK(d.task() == src::task_t::unsupervised);
  CHECK(d.classes() == 0);

  for (const auto &e : d)
  {
    CHECK(e.input.size() == ncol);
    CHECK(!has_value(e.output));
  }
}

TEST_CASE("load_csv classification")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream iris(debug::iris);

  constexpr std::size_t ncol(5);

  dataframe d;
  dataframe::params p;
  p.output_index = 4;

  CHECK(d.columns.size() == 0);
  CHECK(d.columns.empty());

  CHECK(d.read(iris, p) == debug::IRIS_COUNT);
  CHECK(d.is_valid());

  CHECK(d.columns.size() == ncol);
  CHECK(!d.columns.empty());

  CHECK(d.columns[ 0].name() ==        "class");
  CHECK(d.columns[ 1].name() == "sepal length");
  CHECK(d.columns[ 2].name() ==  "sepal width");
  CHECK(d.columns[ 3].name() == "petal length");
  CHECK(d.columns[ 4].name() ==  "petal width");

  CHECK(d.columns.begin()->name() == d.columns[       0].name());
  CHECK(d.columns.begin()->name() ==   d.columns.front().name());
  CHECK(d.columns.back().name()   == d.columns[ncol - 1].name());

  std::size_t count(0);
  for (const auto &c: d.columns)
  {
    if (count == 0)
      CHECK(c.domain() == d_int);
    else
      CHECK(c.domain() == d_double);

    ++count;
  }
  CHECK(count == ncol);

  CHECK(d.task() == src::task_t::classification);
  CHECK(d.classes() == 3);
  CHECK(d.front().input.size() == ncol - 1);

  CHECK(d.class_name(0) == "Iris-setosa");
  CHECK(d.class_name(1) == "Iris-versicolor");
  CHECK(d.class_name(2) == "Iris-virginica");

  SUBCASE("push_back with D_INT label and invalid variant")
  {
    src::example ex_int;
    ex_int.output = D_INT(0);
    ex_int.input = {5.1, 3.5, 1.4, 0.2};
    d.push_back(ex_int);
    CHECK(d.size() == debug::IRIS_COUNT + 1);
    CHECK(std::get<D_INT>(std::prev(d.end())->output) == 0);

    src::example ex_invalid;
    ex_invalid.output = D_DOUBLE(3.14);
    ex_invalid.input = {5.1, 3.5, 1.4, 0.2};
    CHECK_THROWS_AS(d.push_back(ex_invalid), exception::data_format);
  }
}

TEST_CASE("load_xrff classification")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream iris_xrff(R"(
<dataset name="iris">
  <header>
    <attributes>
      <attribute class="yes" name="class" type="nominal">
        <labels>
          <label>Iris-setosa</label>
          <label>Iris-versicolor</label>
          <label>Iris-virginica</label>
        </labels>
      </attribute>
      <attribute name="sepallength" type="numeric" />
      <attribute name="sepalwidth" type="numeric" />
      <attribute name="petallength" type="numeric" />
      <attribute name="petalwidth" type="numeric" />
    </attributes>
  </header>
  <body>
    <instances>
      <instance><value>Iris-setosa</value><value>5.1</value><value>3.5</value><value>1.4</value><value>0.2</value></instance>
      <instance><value>Iris-setosa</value><value>4.9</value><value>3</value><value>1.4</value><value>0.2</value></instance>
      <instance><value>Iris-setosa</value><value>4.7</value><value>3.2</value><value>1.3</value><value>0.2</value></instance>
      <instance><value>Iris-versicolor</value><value>7</value><value>3.2</value><value>4.7</value><value>1.4</value></instance>
      <instance><value>Iris-versicolor</value><value>6.4</value><value>3.2</value><value>4.5</value><value>1.5</value></instance>
      <instance><value>Iris-versicolor</value><value>6.9</value><value>3.1</value><value>4.9</value><value>1.5</value></instance>
      <instance><value>Iris-virginica</value><value>6.3</value><value>3.3</value><value>6</value><value>2.5</value></instance>
      <instance><value>Iris-virginica</value><value>5.8</value><value>2.7</value><value>5.1</value><value>1.9</value></instance>
      <instance><value>Iris-virginica</value><value>7.1</value><value>3</value><value>5.9</value><value>2.1</value></instance>
      <instance><value>Iris-virginica</value><value>6.3</value><value>2.9</value><value>5.6</value><value>1.8</value></instance>
    </instances>
  </body>
</dataset>)");

  constexpr std::size_t ncol(5);

  dataframe d;

  CHECK(d.columns.size() == 0);
  CHECK(d.columns.empty());

  CHECK(d.read(iris_xrff) == 10);
  CHECK(d.is_valid());

  CHECK(d.columns.size() == ncol);
  CHECK(!d.columns.empty());

  CHECK(d.columns[0].name() ==       "class");
  CHECK(d.columns[1].name() == "sepallength");
  CHECK(d.columns[2].name() ==  "sepalwidth");
  CHECK(d.columns[3].name() == "petallength");
  CHECK(d.columns[4].name() ==  "petalwidth");

  CHECK(d.columns.begin()->name() == d.columns[       0].name());
  CHECK(d.columns.begin()->name() ==   d.columns.front().name());
  CHECK(d.columns.back().name()   == d.columns[ncol - 1].name());

  std::size_t count(0);
  for (const auto &c: d.columns)
  {
    if (count == 0)
      CHECK(c.domain() == d_int);
    else
      CHECK(c.domain() == d_double);

    ++count;
  }
  CHECK(count == ncol);

  CHECK(d.task() == src::task_t::classification);
  CHECK(d.classes() == 3);
  CHECK(d.front().input.size() == ncol - 1);

  CHECK(d.class_name(0) == "Iris-setosa");
  CHECK(d.class_name(1) == "Iris-versicolor");
  CHECK(d.class_name(2) == "Iris-virginica");
}

TEST_CASE("operator<< stream output")
{
  using namespace ultra;
  using ultra::src::dataframe;

  SUBCASE("empty dataframe formatting")
  {
    dataframe d;
    d.set_schema({{"Y", d_double}, {"X", d_int}});

    std::ostringstream ss;
    ss << d;
    const std::string out(ss.str());

    CHECK(out.contains("| 'Y' double/0 | 'X' int/1 |"));
    CHECK(out.contains("| ------------ | --------- |"));
  }

  SUBCASE("unnamed column and basic domains")
  {
    dataframe d;
    d.set_schema({{"", d_double},
                  {"c_int", d_int},
                  {"c_string", d_string}});

    std::ostringstream ss;
    ss << d;
    const std::string out(ss.str());

    CHECK(out.contains("EMPTY double/0"));
    CHECK(out.contains("'c_int' int/1"));
    CHECK(out.contains("'c_string' string/2"));
  }

  SUBCASE("dataframe with data rows")
  {
    dataframe d;
    d.set_schema({{"Y", d_double}, {"X", d_double}});

    src::example ex;
    ex.output = 1.5;
    ex.input = {2.5};
    d.push_back(ex);

    std::ostringstream ss;
    ss << d;
    const std::string out(ss.str());

    CHECK(out.contains("1.5"));
    CHECK(out.contains("2.5"));
  }
}

TEST_CASE("erase")
{
  using namespace ultra;
  using ultra::src::dataframe;

  dataframe d;
  d.set_schema({{"Y", d_double}, {"X", d_double}});

  for (int i(0); i < 5; ++i)
  {
    src::example ex;
    ex.output = static_cast<double>(i);
    ex.input = {static_cast<double>(i * 10)};
    d.push_back(ex);
  }

  CHECK(d.size() == 5);

  const auto it(d.erase(d.begin() + 1, d.begin() + 3));
  CHECK(d.size() == 3);
  CHECK(it == d.begin() + 1);
  CHECK(std::get<D_DOUBLE>(d.front().output) == doctest::Approx(0.0));
  CHECK(std::get<D_DOUBLE>((d.begin() + 1)->output) == doctest::Approx(3.0));
  CHECK(std::get<D_DOUBLE>((d.begin() + 2)->output) == doctest::Approx(4.0));
}

TEST_CASE("front accessors")
{
  using namespace ultra;
  using ultra::src::dataframe;

  dataframe d;
  d.set_schema({{"Y", d_double}, {"X", d_double}});

  src::example ex;
  ex.output = 1.0;
  ex.input = {10.0};
  d.push_back(ex);

  SUBCASE("non-const front")
  {
    d.front().output = 2.0;
    CHECK(std::get<D_DOUBLE>(d.front().output) == doctest::Approx(2.0));
  }

  SUBCASE("const front")
  {
    const dataframe &cd(d);
    CHECK(std::get<D_DOUBLE>(cd.front().output) == doctest::Approx(1.0));
  }
}

TEST_CASE("variables on empty dataframe")
{
  using namespace ultra;
  using ultra::src::dataframe;

  const dataframe d;
  CHECK(d.empty());
  CHECK(d.variables() == 0);
  CHECK(!d);
}

TEST_CASE("class_name out of bounds")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream iris(debug::iris);
  dataframe d;
  dataframe::params p;
  p.output_index = 4;
  d.read(iris, p);

  CHECK(d.task() == src::task_t::classification);
  CHECK(d.class_name(0) == "Iris-setosa");
  CHECK(d.class_name(999) == "");
}

TEST_CASE("clone_schema and set_schema edge cases")
{
  using namespace ultra;
  using ultra::src::dataframe;

  SUBCASE("set_schema on non-empty dataframe")
  {
    dataframe d;
    d.set_schema({{"Y", d_double}, {"X", d_double}});

    src::example ex;
    ex.output = 1.0;
    ex.input = {2.0};
    d.push_back(ex);

    CHECK(!d.empty());
    CHECK(!d.set_schema({{"NewY", d_int}, {"NewX", d_int}}));
    CHECK(d.columns[0].name() == "Y");
  }

  SUBCASE("set_schema with empty schema")
  {
    dataframe d;
    CHECK(!d.set_schema({}));
    CHECK(d.columns.empty());
  }

  SUBCASE("clone_schema from classification dataframe")
  {
    std::istringstream iris(debug::iris);
    dataframe source;
    dataframe::params p;
    p.output_index = 4;
    source.read(iris, p);

    dataframe target;
    CHECK(target.clone_schema(source));
    CHECK(target.empty());
    CHECK(target.columns.size() == source.columns.size());
    CHECK(target.task() == src::task_t::classification);
    CHECK(target.classes() == source.classes());
    CHECK(target.class_name(0) == "Iris-setosa");

    SUBCASE("clone_schema on non-empty target dataframe")
    {
      src::example ex;
      ex.output = D_STRING("Iris-setosa");
      ex.input = {5.1, 3.5, 1.4, 0.2};
      target.push_back(ex);

      CHECK(!target.empty());

      dataframe d2;
      CHECK(!target.clone_schema(d2));
    }
  }
}

TEST_CASE("middle d_void feature column with string predictor")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream input("target,empty,x,y\n"
                           "1.0,,2.5,red\n"
                           "2.0,,4.5,blue\n");
  dataframe d;
  CHECK(d.read(input, dataframe::params().header()) == 2);
  CHECK(d.is_valid());
  CHECK(d.variables() == 3);
  CHECK(d.front().input.size() == 3);
  CHECK(!has_value(d.front().input[0]));
  CHECK(std::get<D_DOUBLE>(d.front().input[1]) == doctest::Approx(2.5));
  CHECK(std::get<D_STRING>(d.front().input[2]) == "red");
  CHECK(d.columns[1].domain() == d_void);
  CHECK(d.columns[3].domain() == d_string);
  CHECK(d.columns[3].states() == std::set<value_t>{D_STRING("blue"),
                                                   D_STRING("red")});

  std::ostringstream ss;
  ss << d;
  CHECK(ss.str().contains("red"));
  CHECK(ss.str().contains("blue"));
}

TEST_CASE("re-reading resets schema and class map")
{
  using namespace ultra;
  using ultra::src::dataframe;

  std::istringstream initial_csv("label,x\n"
                                 "cat,1.0\n"
                                 "dog,2.0\n");
  dataframe d;
  CHECK(d.read(initial_csv, dataframe::params().header()) == 2);
  REQUIRE(d.is_valid());
  REQUIRE(d.classes() == 2);

  SUBCASE("CSV")
  {
    std::istringstream next_csv("label,x\n"
                                "red,3.0\n"
                                "blue,4.0\n");
    CHECK(d.read(next_csv, dataframe::params().header()) == 2);
    CHECK(d.is_valid());
    CHECK(d.task() == src::task_t::classification);
    CHECK(d.classes() == 2);
    CHECK(d.class_name(0) == "red");
    CHECK(d.class_name(1) == "blue");
    CHECK(d.variables() == 1);
  }

  SUBCASE("XRFF")
  {
    std::istringstream next_xrff(R"(
      <dataset name="re_read">
        <header>
          <attributes>
            <attribute name="x1" type="numeric"/>
            <attribute name="color" type="nominal">
              <labels>
                <label>red</label>
                <label>blue</label>
              </labels>
            </attribute>
            <attribute class="yes" name="label" type="nominal">
              <labels>
                <label>alpha</label>
                <label>beta</label>
              </labels>
            </attribute>
          </attributes>
        </header>
        <body>
          <instances>
            <instance><value>1.0</value><value>red</value><value>alpha</value></instance>
            <instance><value>3.0</value><value>blue</value><value>beta</value></instance>
          </instances>
        </body>
      </dataset>)");

    CHECK(d.read(next_xrff) == 2);
    CHECK(d.is_valid());
    CHECK(d.task() == src::task_t::classification);
    CHECK(d.classes() == 2);
    CHECK(d.class_name(0) == "alpha");
    CHECK(d.class_name(1) == "beta");
    CHECK(d.columns.size() == 3);
    CHECK(d.variables() == 2);
    CHECK(d.columns[0].states().empty());
    CHECK(d.columns[2].domain() == d_string);
    CHECK(d.columns[2].states() == std::set<value_t>{D_STRING("blue"),
                                                     D_STRING("red")});
  }

  SUBCASE("matrix")
  {
    const src::raw_data next_matrix =
    {
      {"label", "x"},
      {"yes", 5.0},
      {"no", 6.0}
    };

    CHECK(d.read(next_matrix) == 2);
    CHECK(d.is_valid());
    CHECK(d.task() == src::task_t::classification);
    CHECK(d.classes() == 2);
    CHECK(d.class_name(0) == "yes");
    CHECK(d.class_name(1) == "no");
    CHECK(d.variables() == 1);
  }
}

}  // TEST_SUITE
