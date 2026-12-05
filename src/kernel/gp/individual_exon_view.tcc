/**
 *  \file
 *  \remark This file is part of ULTRA.
 *
 *  \copyright Copyright (C) 2025 EOS di Manlio Morini.
 *
 *  \license
 *  This Source Code Form is subject to the terms of the Mozilla Public
 *  License, v. 2.0. If a copy of the MPL was not distributed with this file,
 *  You can obtain one at http://mozilla.org/MPL/2.0/
 */

#if !defined(ULTRA_GP_INDIVIDUAL_H)
#  error "Don't include this file directly, include the specific .h instead"
#endif

#if !defined(ULTRA_GP_INDIVIDUAL_EXON_VIEW_TCC)
#define      ULTRA_GP_INDIVIDUAL_EXON_VIEW_TCC

#include "individual_iterator.tcc"

///
/// A view over the active genes (exons) of an individual.
///
/// This view exposes only the genes that are reachable from the individual's
/// output locus, following argument dependencies.
/// The view models a `std::ranges::input_range`:
/// - iteration is single-pass;
/// - copying iterators does not guarantee independent traversal;
/// - no size is known in advance.
///
/// \remark The underlying individual must outlive the view.
///
template<bool is_const>
class basic_exon_view
  : public std::ranges::view_interface<basic_exon_view<is_const>>
{
public:
  using individual_type =
    std::conditional_t<is_const, const gp::individual, gp::individual>;

  /// Iterator over active genes, with read-only access if `is_const` is true.
  using iterator = internal::basic_exon_iterator<is_const>;

  /// Sentinel marking the end of the exon traversal.
  using sentinel = std::default_sentinel_t;

  /// Constructs a view over the active genes of an individual.
  /// \param[in] ind The individual whose exons will be iterated.
  explicit basic_exon_view(individual_type &ind) noexcept
    : ind_(std::addressof(ind))
  {}

  /// \return an input iterator positioned at the first exon
  [[nodiscard]] iterator begin() const { return iterator(*ind_); }

  /// \return a sentinel representing the end of the exon range
  [[nodiscard]] sentinel end() const noexcept { return {}; }

private:
  individual_type *ind_;
};  // class basic_exon_view

using exon_view = basic_exon_view<false>;
using const_exon_view = basic_exon_view<true>;

// Just to document the contract for future maintainers.
static_assert(std::ranges::input_range<const_exon_view>);
static_assert(!std::ranges::forward_range<const_exon_view>);

#endif  // include guard
