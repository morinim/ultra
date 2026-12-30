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

#include "kernel/gp/src/columns_info.h"
#include "utility/assert.h"
#include "utility/misc.h"

#include <algorithm>
#include <map>

namespace ultra::src
{

///
/// \param[in] csi    owner `columns_info` object
/// \param[in] name   name of the column
/// \param[in] domain domain of the column (must be a basic data type)
/// \param[in] states possible restriction to a set of values
///
columns_info::column_info::column_info(const columns_info &csi,
                                       std::string_view name,
                                       domain_t domain,
                                       const std::set<value_t> &states)
  : owner_(&csi), name_(name), domain_(domain), states_(states)
{
  Expects(basic_data_type(domain));
}

///
/// Return the column name.
///
/// \return name associated with the column
///
const std::string &columns_info::column_info::name() const noexcept
{
  return name_;
}

///
/// Set the column name.
///
/// \param[in] n new name for the column
///
void columns_info::column_info::name(const std::string &n)
{
  name_ = n;
}

///
/// Return the domain of the column.
///
/// \return domain describing the column values
///
domain_t columns_info::column_info::domain() const noexcept
{
  return domain_;
}

///
/// Set the domain of the column.
///
/// \param[in] d new domain
///
void columns_info::column_info::domain(domain_t d)
{
  Expects(basic_data_type(d));
  domain_ = d;
}

///
/// Return the set of observed states.
///
/// \return set of distinct values observed for the column
///
/// This is typically used for categorical domains.
///
const std::set<value_t> &columns_info::column_info::states() const noexcept
{
  return states_;
}

///
/// Remove all registered states for the column.
///
void columns_info::column_info::clear_states() noexcept
{
  states_.clear();
}

///
/// Register a new observed state for the column.
///
/// \param[in] s value to add to the set of states
///
void columns_info::column_info::add_state(value_t s)
{
  Expects(basic_data_type(s));
  Expects(s.index() == domain());
  states_.insert(s);
}

///
/// Computes and returns the category assigned to this column.
///
/// \note
/// This is a computed property: if the value needs to be used multiple times,
/// consider storing it in a local variable.
///
symbol::category_t columns_info::column_info::category() const
{
  return owner_ ? owner_->category(*this) : symbol::undefined_category;
}

///
/// Copy constructor.
///
/// \param[in] other another container to be used as source to initialize the
///            elements of the container with
///
/// Constructs the container with the copy of the contents of `other`.
///
columns_info::columns_info(const columns_info &other)
{
  operator=(other);
}

///
/// Constructs the object from a user provided-schema.
///
/// \param[in] schema user-provided schema for the dataframe
///
columns_info::columns_info(
  const std::vector<std::pair<std::string, domain_t>> &schema)
{
  cols_.reserve(schema.size());

  for (const auto &[name, domain] : schema)
    cols_.push_back(column_info(*this, trim(name), domain));

  settle_task_t();
}

///
/// Return the learning task inferred for the columns.
///
/// \return current task type
///
task_t columns_info::task() const noexcept
{
  return task_;
}

///
/// Finalise the learning task after schema inference.
///
/// Determines the task type based on column domains and roles.
///
void columns_info::settle_task_t()
{
  if (cols_.empty())
    return;

  switch (cols_.front().domain())
  {
  case d_string:
    // For classification tasks we use discriminant functions and the actual
    // output type is always numeric.
    cols_.front().domain(d_int);
    cols_.front().clear_states();
    task_ = task_t::classification;
    break;

  case d_void:
    task_ = task_t::unsupervised;
    break;

  default:
    task_ = task_t::regression;
  }
}

///
/// Copy assignment operator.
///
/// \param[in] other another container to use as the data source
/// \return          `*this`
///
/// Replaces the contents with a copy of the contents of other.
///
columns_info &columns_info::operator=(const columns_info &other)
{
  // A user defined copy assignment operator (and copy constructor) is required
  // because the default copy operator fails to correctly initialize
  // `column_info::owner_`.
  if (this != &other)
  {
    cols_.clear();
    cols_.reserve(other.cols_.size());

    for (auto &c : other.cols_)
      cols_.emplace_back(*this, c.name(), c.domain(), c.states());

    typing_ = other.typing_;
    task_ = other.task_;
  }

  return *this;
}

///
/// Access column metadata by index.
///
/// \param[in] i column index
/// \return      constant reference to the corresponding `column_info`
///
const columns_info::column_info &columns_info::operator[](size_type i) const
{
  return cols_[i];
}

///
/// Access column metadata by index.
///
/// \param[in] i column index
/// \return      reference to the corresponding `column_info`
///
columns_info::column_info &columns_info::operator[](size_type i)
{
  return cols_[i];
}

///
/// Returns a reference to column_info with specified column header.
///
/// \param[in] name the name of the column_info to find
/// \return         a reference to the column_info with the given column header
///
/// \exception `std::out_of_range` if the container does not contain a column
///                                with the specified name
///
const columns_info::column_info &columns_info::operator[](
  const std::string &name) const
{
  const auto it(std::ranges::find_if(
                  cols_,
                  [name](const auto &c) { return c.name() == name; }));

  if (it == cols_.end())
    throw std::out_of_range("Column name doesn't exist");

  return *it;
}

///
/// Set the data typing system used for category identification.
///
/// \param[in] t type of data typing (see `typing` for details)
///
void columns_info::data_typing(typing t) noexcept
{
  typing_ = t;
}

///
/// \return the number of columns in the container
///
columns_info::size_type columns_info::size() const noexcept
{
  return cols_.size();
}

bool columns_info::empty() const noexcept
{
  return cols_.empty();
}

columns_info::const_iterator columns_info::begin() const noexcept
{
  return cols_.begin();
}

columns_info::iterator columns_info::begin() noexcept
{
  return cols_.begin();
}

columns_info::const_iterator columns_info::end() const noexcept
{
  return cols_.end();
}

columns_info::iterator columns_info::end() noexcept
{
  return cols_.end();
}

columns_info::const_iterator columns_info::cbegin() const noexcept
{
  return cols_.cbegin();
}

columns_info::const_iterator columns_info::cend() const noexcept
{
  return cols_.cend();
}

///
/// Returns a reference to the first element in the container.
///
/// \warning
/// Calling front on an empty container causes undefined behavior.
///
const columns_info::column_info &columns_info::front() const
{
  return cols_.front();
}

columns_info::column_info &columns_info::front()
{
  return cols_.front();
}

///
/// Returns a reference to the last element in the container.
///
/// \warning
/// Calling `back` on an empty container causes undefined behavior.
///
const columns_info::column_info &columns_info::back() const
{
  return cols_.back();
}

columns_info::column_info &columns_info::back()
{
  return cols_.back();
}

///
/// Removes the last column from the container.
///
/// \warning
/// Ensure the container is not empty before calling (possible undefined
/// behavior).
///
void columns_info::pop_back()
{
  cols_.pop_back();
}

///
/// Adds a new column at the end of the column list.
///
/// \param[in] v information about the new column
///
void columns_info::push_back(const column_info &v)
{
  cols_.emplace_back(*this, v.name(), v.domain(), v.states());
}

///
/// Inserts a new column at the beginning of the list, moving existing
/// columns forward.
///
/// \param[in] v information about the new column
///
void columns_info::push_front(const column_info &v)
{
  cols_.emplace(begin(), *this, v.name(), v.domain(), v.states());
  settle_task_t();
}

///
/// Returns the domain of a column as seen by the evaluation engine.
///
/// \param[in] ci column metadata belonging to this `columns_info` object
/// \return       evaluation domain for `ci` (which may differ from the stored
///               domain)
///
/// For `task_t::regression` and `task_t::unsupervised`, as well as for all
/// input columns (index `> 0`) in `task_t::classification`, this returns
/// `ci.domain()` unchanged.
///
/// For the output column (index `0`) of a classification task, the stored
/// domain is `d_int` (encoded class labels), whereas the evaluation domain is
/// `d_double` because classification models are evolved as real-valued
/// discriminant functions. Using `d_double` here ensures that
/// `domain_of_category()` and `typing::weak` category matching treat the
/// output column as real-valued rather than integer-valued.
///
domain_t columns_info::evaluation_domain(const column_info &ci) const
{
  if (task() != task_t::classification)
    return ci.domain();

  return get_index(ci, cols_) > 0 ? ci.domain() : d_double;
}

///
/// Return the symbolic category associated with a column.
///
/// \param[in] ci column metadata
/// \return       category corresponding to the column
///
symbol::category_t columns_info::category(const column_info &ci) const
{
  if (evaluation_domain(ci) == d_void)
    return symbol::undefined_category;

  const auto target(get_index(ci, cols_));

  // This is only used when `typing_ == typing::weak`.
  std::map<domain_t, symbol::category_t> domain_cat;

  symbol::category_t id(symbol::undefined_category);
  symbol::category_t next_category(0);

  for (std::size_t i(0); i <= target; ++i)  // identifying `i`-th column
  {
    const domain_t d(evaluation_domain(cols_[i]));

    if (d == d_void)
      continue;

    if (typing_ == typing::strong || d == d_string)
      id = next_category++;
    else if (const auto it(domain_cat.find(d)); it != domain_cat.end())
      id = it->second;
    else
    {
      id = next_category++;
      domain_cat.emplace(d, id);
    }
  }

  Ensures(id != symbol::undefined_category);
  return id;
}

///
/// \return per-column category IDs (or `symbol::undefined_category` for void)
///
std::vector<symbol::category_t> columns_info::categories() const
{
  std::vector<symbol::category_t> out;
  out.reserve(cols_.size());

  // Only used when `typing_ == typing::weak`.
  std::map<domain_t, symbol::category_t> domain_cat;
  symbol::category_t next_category(0);

  for (const auto &col : cols_)
  {
    const domain_t d(evaluation_domain(col));

    if (d == d_void)
      out.push_back(symbol::undefined_category);
    else if (typing_ == typing::strong || d == d_string)
      out.push_back(next_category++);
    else if (const auto it(domain_cat.find(d)); it != domain_cat.end())
      out.push_back(it->second);
    else
    {
      const auto id(next_category++);
      domain_cat.emplace(d, id);
      out.push_back(id);
    }
  }

  return out;
}

///
/// \return evaluation domain indexed by dense non-void `symbol::category_t`
///
std::vector<domain_t> columns_info::category_domains() const
{
  std::vector<domain_t> domains;
  std::map<domain_t, symbol::category_t> domain_cat;

  for (const auto &col : cols_)
  {
    const domain_t d(evaluation_domain(col));
    if (d == d_void)
      continue;

    if (typing_ == typing::strong || d == d_string)
      domains.push_back(d);
    else if (!domain_cat.contains(d))
    {
      domain_cat.emplace(d, static_cast<symbol::category_t>(domains.size()));
      domains.push_back(d);
    }
  }

  return domains;
}

///
/// \return a set of all categories used across columns
///
std::set<symbol::category_t> columns_info::used_categories() const
{
  const auto cats(categories());
  return {cats.begin(), cats.end()};
}

///
/// Return the domain associated with a symbol category.
///
/// \param[in] target category of interest
/// \return           domain corresponding to the given category
///
domain_t columns_info::domain_of_category(symbol::category_t target) const
{
  if (target == symbol::undefined_category)
    return d_void;

  const auto domains(category_domains());
  return target < domains.size() ? domains[target] : d_void;
}

///
/// \return `true` if all columns have valid domains and consistent categories
///
bool columns_info::is_valid() const
{
  for (const auto &c : cols_)
  {
    if (!basic_data_type(c.domain()))
      return false;

    if (c.domain() == d_void && !c.states().empty())
      return false;

    if (std::ranges::any_of(c.states(),
                            [d = c.domain()](const auto &v)
                            { return v.index() != d; }))
      return false;
  }

  const auto cats(categories());
  const auto domains(category_domains());

  for (std::size_t i(0); i < cols_.size(); ++i)
    if (cats[i] != symbol::undefined_category
        && (cats[i] >= domains.size()
            || domains[cats[i]] != evaluation_domain(cols_[i])))
      return false;

  return true;
}

}  // namespace ultra
