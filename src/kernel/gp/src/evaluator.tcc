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

#if !defined(ULTRA_SRC_EVALUATOR_H)
#  error "Don't include this file directly, include the specific .h instead"
#endif

#if !defined(ULTRA_SRC_EVALUATOR_TCC)
#define      ULTRA_SRC_EVALUATOR_TCC

namespace internal
{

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
    epsilon = offset > 0.0 ? offset : 0.01;
  }

  [[nodiscard]] rmae_error_functor<P> operator()(const P &prg) const
  {
    return rmae_error_functor<P>(prg, epsilon);
  }

  double epsilon {0.01};
};

}  // namespace internal

///
/// Constructs the evaluator bound to a dataset.
///
/// \param[in] d dataset used for fitness evaluation
///
template<EvaluationDataset D>
evaluator<D>::evaluator(D &d) noexcept : dat_(&d)
{
}

///
/// Returns the dataset currently used for evaluation.
///
/// \return reference to the active dataset
///
/// For `multi_dataset`, this returns the currently selected dataset.
/// Otherwise, it returns the dataset itself.
///
template<EvaluationDataset D>
const auto &evaluator<D>::data() const noexcept
{
  if constexpr (is_multi_dataset_v<D>)
    return dat_->selected();
  else
    return *dat_;
}

/// Returns the training data regardless of the active evaluation split.
template<EvaluationDataset D>
const auto &evaluator<D>::training_data() const noexcept
{
  if constexpr (is_multi_dataset_v<D>)
    return (*dat_)[dataset_t::training];
  else
    return *dat_;
}

///
/// Sets the number of helper threads and workload threshold for parallel
/// evaluation.
///
/// \param[in] helpers     number of helper threads; zero disables parallel
///                        evaluation
/// \param[in] min_samples minimum number of samples per thread; zero uses the
///                        default threshold
/// \return                `true` after applying the configuration
///
template<EvaluationDataset D>
bool evaluator<D>::set_parallel_evaluation(unsigned helpers,
                                           std::size_t min_samples) noexcept
{
  helpers_ = helpers;
  min_samples_ = !min_samples ? default_min_samples_per_thread : min_samples;
  return true;
}

///
/// Returns the configured number of helper threads for parallel evaluation.
///
/// \return number of helper threads
///
template<EvaluationDataset D>
unsigned evaluator<D>::parallel_helpers() const noexcept
{
  return helpers_;
}

///
/// Returns the effective minimum number of dataset examples per evaluation
/// thread, including the default selected when zero was configured.
///
/// \return minimum number of samples per thread
///
template<EvaluationDataset D>
std::size_t evaluator<D>::min_samples_per_thread() const noexcept
{
  return min_samples_;
}

///
/// Constructs the evaluator.
///
/// \param[in] d training dataset
///
template<Individual P, class F, class D, aggregation_mode A, evaluation_mode M>
requires ExampleEvaluator<F, D, P>
aggregate_evaluator<P, F, D, A, M>::aggregate_evaluator(D &d)
  : evaluator<D>(d)
{
  prepare_training();
}

/// Refreshes training statistics before workers start evaluating programs.
template<Individual P, class F, class D, aggregation_mode A, evaluation_mode M>
requires ExampleEvaluator<F, D, P>
void aggregate_evaluator<P, F, D, A, M>::prepare_training()
{
  if constexpr (requires { make_functor_.prepare(this->training_data()); })
    make_functor_.prepare(this->training_data());
}

///
/// Sets the number of helper threads and workload threshold for parallel
/// evaluation.
///
/// \param[in] n           number of helper threads; zero disables parallel
///                        evaluation
/// \param[in] min_samples minimum number of samples per thread; zero uses the
///                        default threshold
/// \return                `true` after applying the configuration
///
template<Individual P, class F, class D, aggregation_mode A, evaluation_mode M>
requires ExampleEvaluator<F, D, P>
bool aggregate_evaluator<P, F, D, A, M>::set_parallel_evaluation(
  unsigned n, std::size_t min_samples) noexcept
  requires parallel_safe_example_evaluator<F>
{
  return evaluator<D>::set_parallel_evaluation(n, min_samples);
}

///
/// Computes the fitness using all training examples.
///
/// \param[in] prg program to evaluate
/// \return        fitness value (greater is better)
///
template<Individual P, class F, class D, aggregation_mode A, evaluation_mode M>
requires ExampleEvaluator<F, D, P>
double aggregate_evaluator<P, F, D, A, M>::operator()(const P &prg) const
{
  return eval_impl(prg, 1);
}

///
/// Computes a (possibly approximate) fitness value using subsampling.
///
/// \param[in] prg program to evaluate
/// \return        fitness value (exact or approximate)
///
/// For sufficiently large datasets, the program is evaluated on a subset
/// of the examples (one every `step` elements) to reduce computation time.
///
/// For smaller datasets, the full evaluation is performed, making this
/// function equivalent to operator()().
///
/// For average-based evaluators, subsampling yields an estimate of the
/// true average. For sum-based evaluators, the result is rescaled to remain
/// comparable with operator()().
///
template<Individual P, class F, class D, aggregation_mode A, evaluation_mode M>
requires ExampleEvaluator<F, D, P>
double aggregate_evaluator<P, F, D, A, M>::fast(const P &prg) const
{
  const auto n(std::ranges::distance(this->data()));
  return eval_impl(prg, n >= fast_min_examples ? fast_step : 1);
}

///
/// Builds a regression predictor associated with a program.
///
/// \param[in] prg program to transform into a predictor
/// \return        predictor object associated with `prg`
///
/// \remark
/// This member function is conditionally enabled only when the functor `F`
/// used by the evaluator is known to support regression semantics (as
/// indicated by `has_regression_predictor<F, P>`). It is not available for
/// classification or generic score-based evaluators.
///
template<Individual P, class F, class D, aggregation_mode A, evaluation_mode M>
requires ExampleEvaluator<F, D, P>
auto aggregate_evaluator<P, F, D, A, M>::predictor(const P &prg) const
  requires internal::has_regression_predictor_v<F, P>
{
  return reg_oracle<P>(prg);
}

///
/// Computes fitness from sampled examples.
///
/// \param[in] prg  program to evaluate
/// \param[in] step sampling step (one example every `step`)
/// \return         fitness value
///
/// Values from valid examples are averaged. Missing values incur a heuristic
/// penalty based on the ratio of missing to valid examples. A partially valid
/// program may still outrank a fully valid one. If all values are missing,
/// the function returns `std::numeric_limits<double>::lowest()`.
///
/// For opted-in functors and forward-range datasets with enough sampled
/// examples, evaluation is divided into strips across the calling thread and
/// configured helper threads.
/// Each strip constructs its own example functor. Their means are combined by
/// valid-example count before the missing-value penalty and sum scaling are
/// applied. Parallel evaluation may change floating-point rounding.
///
template<Individual P, class F, class D, aggregation_mode A, evaluation_mode M>
requires ExampleEvaluator<F, D, P>
double aggregate_evaluator<P, F, D, A, M>::eval_impl(const P &prg,
                                                     std::ptrdiff_t step) const
{
  const auto &dat(this->data());
  const auto examples(std::ranges::distance(dat));
  Expects(0 < step && step <= examples);

  const auto end(std::end(dat));
  const auto sampled_count(static_cast<std::size_t>((examples - 1) / step + 1));

  std::size_t workers(1);
  if constexpr (std::ranges::forward_range<decltype(dat)>
                && parallel_safe_example_evaluator<F>)
    if (this->parallel_helpers())
      workers = std::clamp(sampled_count / this->min_samples_per_thread(),
                           1uz, this->parallel_helpers() + 1uz);

  const auto stride(step * static_cast<std::ptrdiff_t>(workers));

  struct partial
  {
    double mean {0.0};
    std::size_t sampled {0};
    std::size_t valid {0};

    void merge(const partial &part)
    {
      sampled += part.sampled;
      if (!part.valid)
        return;

      if (valid)
        mean += (part.mean - mean)
                * (static_cast<double>(part.valid)
                   / static_cast<double>(valid + part.valid));
      else
        mean = part.mean;

      valid += part.valid;
    }
  };

  const auto evaluate_strip([&](std::size_t strip)
  {
    const F f(make_functor_(prg));  // each strip owns its oracle
    partial result;

    for (auto it(std::ranges::next(
                   std::begin(dat),
                   static_cast<std::ptrdiff_t>(strip) * step, end));
         it != end;
         std::ranges::advance(it, stride, end))
    {
      ++result.sampled;

      if (const std::optional<double> value = f(*it))
        result.mean += (*value - result.mean)
                       / static_cast<double>(++result.valid);
    }

    return result;
  });

  std::vector<std::future<partial>> futures;
  futures.reserve(workers - 1);

  for (std::size_t strip(1); strip < workers; ++strip)
    futures.push_back(std::async(std::launch::async, evaluate_strip, strip));

  partial total(evaluate_strip(0));  // caller handles the first strip

  for (auto &future : futures)
    total.merge(future.get());

  Ensures(0 < total.sampled
          && total.sampled <= static_cast<std::size_t>(examples));

  if (!total.valid)
    return std::numeric_limits<double>::lowest();

  double acc(total.mean);

  if (total.valid < total.sampled)
  {
    const auto missing_per_valid(static_cast<double>(total.sampled - total.valid)
                                 / static_cast<double>(total.valid));

    if constexpr (M == evaluation_mode::error)
      acc += missing_per_valid * (acc + 1.0);
    else
      acc -= missing_per_valid * (std::fabs(acc) + 1.0);
  }

  if constexpr (A == aggregation_mode::sum)
    acc *= static_cast<double>(examples);

  if constexpr (M == evaluation_mode::error)
    acc = -acc;

  return acc;
}

///
/// Sets up the environment for error measurement.
///
/// \param[in] prg the program to be measured
///
template<Individual P>
mae_error_functor<P>::mae_error_functor(const P &prg) : oracle_(prg)
{
}

///
/// \param[in] example current training case
/// \return            a measurement of the error of the model/program on the
///                    given training case (value in the `[0;+inf[` range)
///
template<Individual P>
std::optional<double>
mae_error_functor<P>::operator()(const example &example) const
{
  if (const auto foreseen(oracle_(example.input)); has_value(foreseen))
    return std::fabs(lexical_cast<D_DOUBLE>(foreseen)
                     - label_as<D_DOUBLE>(example));

  return std::nullopt;
}

///
/// Sets up the environment for error measurement.
///
/// \param[in] prg     the program to be measured
/// \param[in] epsilon positive offset for the denominator
///
template<Individual P>
rmae_error_functor<P>::rmae_error_functor(const P &prg, double epsilon)
  : oracle_(prg), epsilon_(epsilon)
{
  Expects(epsilon > 0.0 && std::isfinite(epsilon));
}

///
/// \param[in] example current training case
/// \return            measurement of the error of the model/program on the
///                    current training case. The value returned is in the
///                    `[0;1]` range
///
template<Individual P>
std::optional<double>
rmae_error_functor<P>::operator()(const example &example) const
{
  if (const auto foreseen(oracle_(example.input)); has_value(foreseen))
  {
    const auto approx(lexical_cast<D_DOUBLE>(foreseen));
    const auto target(label_as<D_DOUBLE>(example));

    return std::fabs(target - approx)
           / (std::fabs(approx) + std::fabs(target) + epsilon_);
  }

  return std::nullopt;
}

///
/// Sets up the environment for error measurement.
///
/// \param[in] prg the program to be measured
///
template<Individual P>
mse_error_functor<P>::mse_error_functor(const P &prg) : oracle_(prg)
{
}

///
/// \param[in] example current training case
/// \return            a measurement of the error of the model/program on the
///                    the current training case. The value returned is in the
///                    `[0;+inf[` range
///
template<Individual P>
std::optional<double>
mse_error_functor<P>::operator()(const example &example) const
{
  if (const auto foreseen(oracle_(example.input)); has_value(foreseen))
  {
    const double err(lexical_cast<D_DOUBLE>(foreseen)
                     - label_as<D_DOUBLE>(example));
    return err * err;
  }

  return std::nullopt;
}

///
/// Sets up the environment for error measurement.
///
/// \param[in] prg the program to be measured
///
template<Individual P>
count_error_functor<P>::count_error_functor(const P &prg) : oracle_(prg)
{
}

///
/// \param[in] example current training case
/// \return            a measurement of the error of the model/program on the
///                    current training case. The value returned is in the
///                    `[0;1]` range
///
template<Individual P>
double count_error_functor<P>::operator()(const example &example) const
{
  const auto foreseen(oracle_(example.input));

  if (!has_value(foreseen))
    return 1.0;

  if (!issmall(lexical_cast<D_DOUBLE>(foreseen) - label_as<D_DOUBLE>(example)))
    return 1.0;

  return 0.0;
}

///
/// Constructs the evaluator.
///
/// \param[in] d training dataset
///
template<Individual P>
gaussian_evaluator<P>::gaussian_evaluator(multi_dataset<dataframe> &d)
  : evaluator(d)
{
}

///
/// Computes the classification fitness.
///
/// \param[in] prg program to evaluate
/// \return        fitness value (greater is better, max is `0`)
///
template<Individual P>
double gaussian_evaluator<P>::operator()(const P &prg) const
{
  const auto &dat(this->data());
  Expects(dat.classes() >= 2);

  std::vector<classification_result> predictions;
  basic_gaussian_oracle<P, false> oracle(prg, dat, predictions);

  double d(0.0);
  const auto inv_scale(1.0 / static_cast<double>(dat.classes() - 1));

  for (std::size_t i(0); const auto &example : dat)
  {
    if (const auto res(predictions[i++]); res.label == label(example))
    {
      // Note:
      // * `(1.0-res.sureness)` is the sum of the errors;
      // * `(res.sureness-1.0)` is the opposite (standardized fitness);
      // * `(res.sureness-1.0)*inv_scale` is the opposite of the average error
      //   per incorrect class.
      d += (res.sureness - 1.0) * inv_scale;
    }
    else
    {
      // Note:
      // * `1.0` is the base penalty for a complete failure;
      // * `res.sureness` penalises confidence in the incorrect prediction.
      d -= 1.0 + res.sureness;
    }
  }

  return d;
}

///
/// Builds a Gaussian oracle for the given program.
///
/// \param[in] prg program to transform into an oracle
/// \return        oracle object associated with `prg`
///
template<Individual P>
auto gaussian_evaluator<P>::predictor(const P &prg) const
{
  return gaussian_oracle<P>(prg, this->data());
}

///
/// Constructs the evaluator.
///
/// \param[in] d training dataset
///
template<Individual P>
binary_evaluator<P>::binary_evaluator(multi_dataset<dataframe> &d)
  : evaluator(d)
{
}

///
/// Computes the binary classification fitness.
///
/// \param[in] prg program to evaluate
/// \return        fitness value (greater is better, max is `0`)
///
/// \pre the dataset must contain exactly two classes
///
template<Individual P>
double binary_evaluator<P>::operator()(const P &prg) const
{
  const auto &dat(this->data());
  Expects(dat.classes() == 2);
  basic_binary_oracle<P, false> oracle(prg, dat);

  double err(0.0);

  for (auto &example : dat)
    if (const auto res(oracle.tag(example.input)); res.label != label(example))
      err += 1.0 + res.sureness;

  return -err;
}

///
/// Builds a binary classification oracle.
///
/// \param[in] prg program to transform into an oracle
/// \return        oracle object associated with `prg`
///
template<Individual P>
auto binary_evaluator<P>::predictor(const P &prg) const
{
  return binary_oracle<P>(prg, this->data());
}

#endif  // include guard
