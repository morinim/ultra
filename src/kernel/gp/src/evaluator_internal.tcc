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

#if !defined(ULTRA_SRC_EVALUATOR_H)
#  error "Don't include this file directly, include the specific .h instead"
#endif

#if !defined(ULTRA_SRC_EVALUATOR_INTERNAL_TCC)
#define      ULTRA_SRC_EVALUATOR_INTERNAL_TCC

template<Individual P> class rmae_error_functor;

namespace internal
{

///
/// Returns the median absolute target, or zero if no finite targets exist.
///
template<std::ranges::sized_range R>
[[nodiscard]] double median_abs_target(const R &data)
{
  std::vector<double> values;
  values.reserve(std::ranges::size(data));
  for (const auto &ex : data)
    if (const auto y(label_as<D_DOUBLE>(ex)); std::isfinite(y))
      values.push_back(std::fabs(y));

  if (values.empty())
    return 0.0;

  const auto mid(values.begin() + std::ssize(values) / 2);
  std::ranges::nth_element(values, mid);
  if (values.size() % 2)
    return *mid;

  return std::midpoint(*std::max_element(values.begin(), mid), *mid);
}

///
/// Factory for constructing per-strip example functors during evaluation.
///
/// \tparam F example functor type
///
/// Each factory provides `prepare(training_data)` and `operator()(prg)`.
/// By default, preparation does nothing and construction returns `F(prg)`.
/// Specialisations may cache training statistics during preparation and
/// pass them to each strip's functor.
///
template<class F>
struct functor_factory
{
  void prepare(const auto &) noexcept {}

  [[nodiscard]] F operator()(const auto &prg) const { return F(prg); }
};

///
/// Factory specialisation caching the training-derived offset for
/// `rmae_error_functor`.
///
/// \tparam P individual type
///
template<Individual P>
struct functor_factory<rmae_error_functor<P>>
{
  void prepare(const auto &training)
  {
    const double offset(0.02 * median_abs_target(training));
    epsilon = offset > 0.0 ? offset : rmae_error_functor<P>::default_epsilon;
  }

  [[nodiscard]] rmae_error_functor<P> operator()(const P &prg) const
  {
    return rmae_error_functor<P>(prg, epsilon);
  }

  double epsilon {rmae_error_functor<P>::default_epsilon};
};

/// Extracts the type of a single example from a dataset.
///
/// This helper metafunction determines the type of elements yielded by a
/// dataset, abstracting over the two supported dataset forms.
template<class D, bool = is_multi_dataset_v<D>> struct dataset_example_impl;

template<class D> struct dataset_example_impl<D, true>
{
  using type =
    std::remove_cvref_t<decltype(*std::declval<D>().selected().begin())>;
};

template<class D> struct dataset_example_impl<D, false>
{
  using type =
    std::remove_cvref_t<decltype(*std::declval<D>().begin())>;
};

template<class D>
using dataset_example_t = typename dataset_example_impl<D>::type;


/// Trait indicating whether a functor can expose a regression predictor through
/// `aggregate_evaluator::predictor()`.
///
/// This trait is used to selectively enable the
/// `aggregate_evaluator::predictor()` member function only for functors whose
/// semantics are compatible with regression predictors.
template<class F, class P> struct has_regression_predictor : std::false_type {};

/// Convenience variable template for `has_regression_predictor`.
template<class F, class P> inline constexpr bool has_regression_predictor_v =
  has_regression_predictor<F, P>::value;

}  // namespace internal

#endif  // include guard
