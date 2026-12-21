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

#include "kernel/symbol_set.h"
#include "kernel/random.h"
#include "utility/log.h"

#include <numeric>

namespace ultra
{

namespace internal
{

// ****************************** w_symbol ******************************
w_symbol::w_symbol(const symbol *s, weight_t w) : sym(s), weight(w)
{
  Expects(s);
}

bool is_terminal(const w_symbol &ws)
{
  return is<terminal>(ws.sym);
}

bool is_function(const w_symbol &ws)
{
  return is<function>(ws.sym);
}

// ****************************** sum_container  ******************************
w_symbol::weight_t sum_container::sum() const noexcept
{
  return sum_;
}

std::size_t sum_container::size() const noexcept
{
  return elems_.size();
}

// Inserts a weighted symbol in the container.
//
// \param[in] ws a weighted symbol
//
// We manage to sort the symbols in descending order (with respect to the
// weight) so the selection algorithm would run faster.
void sum_container::insert(const w_symbol &ws)
{
  const auto pos(std::ranges::upper_bound(elems_, ws.weight,
                                          std::ranges::greater{},
                                          &w_symbol::weight));
  elems_.insert(pos, ws);
  sum_ += ws.weight;
}

// Extracts a random symbol from the collection.
//
// \return a random symbol
//
// \see
// `test/speed_symbol_set.cc` compares various weighted random selection
// algorithms.
const symbol *sum_container::roulette() const
{
  Expects(sum());

  const auto slot(random::sup(sum()));

  std::size_t i(0);
  for (auto wedge(elems_[i].weight);
       wedge <= slot;
       wedge += elems_[++i].weight)
  {}

  assert(i < size());
  return elems_[i].sym;
}

/// \return `true` if the object passes the internal consistency check
bool sum_container::is_valid() const
{
  const auto check_sum(std::accumulate(elems_.begin(), elems_.end(),
                                       w_symbol::weight_t(0),
                                       [](auto sum, const auto &e)
                                       {
                                         return sum + e.weight;
                                       }));

  if (check_sum != sum())
  {
    ultraERROR("Incorrect cached sum of weights (stored: {}, correct: {})",
               sum(), check_sum);
    return false;
  }

  return std::ranges::is_sorted(elems_, std::ranges::greater{},
                                &w_symbol::weight);
}

// ****************************** collection  ******************************
void collection::insert(const w_symbol &ws)
{
  if (is_terminal(ws))
    terminals.insert(ws);
  else if (is_function(ws))
    functions.insert(ws);
}

///
/// \return `true` if the object passes the internal consistency check
///
bool collection::is_valid() const
{
  if (!functions.is_valid() || !terminals.is_valid())
    return false;

  if (!std::ranges::all_of(functions, internal::is_function))
    return false;

  if (!std::ranges::all_of(terminals, internal::is_terminal))
    return false;

  return true;
}

}  // namespace internal

///
/// Clears the current symbol set.
///
void symbol_set::clear()
{
  *this = {};
}

///
/// Adds a new symbol to the set.
///
/// \param[in] new_sym symbol to be added
/// \param[in] w       the weight of `new_sym` (`default_weight` means
///                    standard frequency, `2 * default_weight` doubles
///                    the selection probability)
/// \return            a raw pointer to the symbol just added (or `nullptr` in
///                    case of error)
///
/// A symbol with undefined category will be changed to the first free
/// category.
///
symbol *symbol_set::insert(std::unique_ptr<symbol> new_sym, weight_t w)
{
  Expects(new_sym);

  symbols_.push_back({std::move(new_sym), w});

  auto *s(symbols_.back().sym.get());

  auto category(s->category());
  if (category == symbol::undefined_category)
  {
    category = views_.size();
    s->category(category);
  }

  // Add possibly missing collections.
  if (category >= views_.size())
    views_.resize(category + 1);

  const internal::w_symbol ws(s, w);
  views_[category].insert(ws);

  return s;
}

///
/// \return number of categories in the symbol set
///
symbol::category_t symbol_set::categories() const noexcept
{
  return static_cast<symbol::category_t>(views_.size());
}

///
/// \param[in] c a category
/// \return      number of functions in category `c`
///
std::size_t symbol_set::functions(symbol::category_t c) const noexcept
{
  return c < categories() ? views_[c].functions.size() : 0;
}

///
/// \param[in] c a category
/// \return      number of terminals in category `c`
///
std::size_t symbol_set::terminals(symbol::category_t c) const noexcept
{
  return c < categories() ? views_[c].terminals.size() : 0;
}

///
/// Calculates the set of categories that need a terminal before the correct
/// representation of a SLP `gp::individual` would be possible.
///
/// \return the set of categories
///
/// Consider that:
/// - random generation of individuals may put whatever available function at
///   index `0`;
/// - input values of a function at index `0` can only be terminals.
///
/// So we want, at least, one terminal for every category used by a function.
///
std::set<symbol::category_t> symbol_set::categories_missing_terminal() const
{
  std::set<symbol::category_t> missing;

  for (const auto &e : symbols_)
    if (const auto *f = get_if<function>(e.sym.get()))
      for (const auto c : f->categories())
        if (!terminals(c))
          missing.insert(c);

  return missing;
}

///
/// \return `true` if there are enough terminals for secure individual
///         generation
///
bool symbol_set::enough_terminals() const noexcept
{
  for (const auto &e : symbols_)
    if (const auto *f = get_if<function>(e.sym.get()))
      for (const auto c : f->categories())
        if (!terminals(c))
          return false;

  return true;
}

///
/// Extracts the first terminal of a given category.
///
/// \param[in] c a category
/// \return      first terminal of category `c`
///
const terminal *symbol_set::front_terminal(symbol::category_t c) const
{
  Expects(c < categories());
  Expects(terminals(c) > 0);

  return static_cast<const terminal *>(views_[c].terminals.begin()->sym);
}

///
/// \param[in] c a category
/// \return      a random function of category `c`
///
const function *symbol_set::roulette_function(symbol::category_t c) const
{
  Expects(c < categories());
  Expects(functions(c) > 0);

  return static_cast<const function *>(views_[c].functions.roulette());
}

///
/// Extracts a **literal** terminal value.
///
/// \param[in] c a category
/// \return      a random value of category `c`
///
value_t symbol_set::roulette_terminal(symbol::category_t c) const
{
  Expects(c < categories());
  Expects(terminals(c) > 0);

  return static_cast<const terminal *>(views_[c].terminals.roulette())
         ->instance();
}

///
/// Generates a random argument for a program instruction.
///
/// \param[in] address_sup number of preceding instructions available
/// \param[in] c           required argument category
/// \param[in] p_address   probability of referencing a preceding instruction
/// \return                a random argument compatible with category `c`
///
/// The argument can be either a literal value or a reference to a preceding
/// instruction.
///
value_t symbol_set::random_argument(std::size_t address_sup,
                                    symbol::category_t c,
                                    double p_address) const
{
  Expects(c < categories());
  Expects(terminals(c) > 0);
  Expects(in_0_1(p_address));

   if (address_sup && functions(c) && random::boolean(p_address))
    return param_address(random::sup(address_sup));

  return roulette_terminal(c);
}

///
/// \param[in] s a symbol
/// \return      the weight of `s`
///
/// \pre `s` must be a symbol previously inserted into this symbol set, or
///          at least have a category valid for this set
///
symbol_set::weight_t symbol_set::weight(const symbol &s) const
{
  for (const auto &e : symbols_)
    if (e.sym.get() == &s)
      return e.weight;

  return 0;
}

///
/// \param[in] opcode numerical code used as primary key for a symbol
/// \return           a pointer to the ultra::symbol identified by `opcode`
///                   (`nullptr` if not found).
///
const symbol *symbol_set::decode(symbol::opcode_t opcode) const
{
  for (const auto &s : symbols_)
    if (s.sym->opcode() == opcode)
      return s.sym.get();

  return nullptr;
}

///
/// \param[in] dex the name of a symbol
/// \return        a pointer to the symbol identified by `dex` (0 if not found)
///
/// \attention
/// Please note that opcodes are automatically generated and fully identify
/// a symbol (they're primary keys). Conversely the name of a symbol is chosen
/// by the user, so, if you don't pay attention, different symbols may have the
/// same name.
///
const symbol *symbol_set::decode(const std::string &dex) const
{
  Expects(!dex.empty());

  for (const auto &s : symbols_)
    if (s.sym->name() == dex)
      return s.sym.get();

  return nullptr;
}

///
/// \return `true` if the object passes the internal consistency check
///
bool symbol_set::is_valid() const
{
  if (!std::ranges::all_of(views_, [](const auto &v) { return v.is_valid(); }))
    return false;

  std::size_t others(0);
  for (const auto &e : symbols_)
  {
    if (!e.sym || !e.sym->is_valid())
    {
      ultraERROR("Invalid symbol in symbol_set");
      return false;
    }

    const auto c(e.sym->category());
    if (c >= categories())
    {
      ultraERROR("Symbol {} has invalid category {}", e.sym->name(), c);
      return false;
    }

    const internal::w_symbol ws(e.sym.get(), e.weight);
    if (is<terminal>(ws.sym))
    {
      if (!std::ranges::contains(views_[c].terminals, ws))
      {
        ultraERROR("Terminal {} badly stored in category {}", e.sym->name(), c);
        return false;
      }
    }
    else if (is<function>(ws.sym))
    {
      if (!std::ranges::contains(views_[c].functions, ws))
      {
        ultraERROR("Function {} badly stored in category {}", e.sym->name(), c);
        return false;
      }
    }
    else
      ++others;
  }

  const auto indexed(std::accumulate(
                       views_.begin(), views_.end(), 0uz,
                       [](std::size_t sum, const auto &v)
                       {
                         return sum + v.functions.size() + v.terminals.size();
                       }));

  if (indexed + others != symbols_.size())
  {
    ultraERROR("Mismatch between symbols_ ({}) and views_ ({} + {})",
               symbols_.size(), indexed, others);
    return false;
  }

  if (!enough_terminals())
  {
    ultraERROR("Symbol set doesn't contain enough symbols");
    return false;
  }

  return true;
}

///
/// Prints the symbol set to an output stream.
///
/// \param[out] o  output stream
/// \param[in]  ss symbol set to be printed
/// \return        output stream including `ss`
///
/// \note
/// Useful for debugging purpose.
///
/// \related symbol_set
///
std::ostream &operator<<(std::ostream &o, const symbol_set &ss)
{
  for (const auto &s : ss.symbols_)
  {
    o << s.sym->name();

    if (const auto *f = get_if<function>(s.sym.get()))
    {
      o << '(' << f->param_category(0);
      for (std::size_t j(1); j < f->arity(); ++j)
        o << ", " << f->param_category(j);
      o << ')';
    }

    o << " -> " << s.sym->category() << " (opcode " << s.sym->opcode()
      << ", weight " << s.weight << ")\n";
  }

  return o;
}

}  // namespace ultra
