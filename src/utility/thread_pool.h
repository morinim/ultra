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

#if !defined(ULTRA_THREAD_POOL_H)
#define      ULTRA_THREAD_POOL_H

#include <chrono>
#include <concepts>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "utility/assert.h"

namespace ultra
{

/// A simple header-only thread pool implementation.
///
/// This thread pool is inspired by:
/// - "C++ Concurrency in Action" by Anthony Williams;
/// - Jakob Progsch's simple and elegant thread pool
///   (https://github.com/progschj/ThreadPool);
/// - Paul T's performant thread pool
///   (https://github.com/DeveloperPaul123/thread-pool). We have also adapted
///   part of the test cases.
///
/// It allows scheduling tasks and retrieving results via futures (`submit`) or
/// simply executing tasks (`execute`).
///
/// \warning
/// When using a recursive approach to submit tasks, you must call the `wait`
/// member function to ensure that all tasks have been submitted before the
/// thread_pool destructor is called. Otherwise, the destructor may set the
/// non-accepting state prematurely (see the "Recursive execute calls work
/// correctly" test case).
///
class thread_pool
{
public:
  /// Constructor for the thread pool.
  ///
  /// \param[in] thread_count number of worker threads to launch. Defaults to
  ///                         the number of hardware threads available (or `1`
  ///                         if that value is not available)
  ///
  /// The constructor reserves space for the worker threads and launches each
  /// worker as a lambda that continuously waits for work on a condition
  /// variable.
  explicit thread_pool(
    std::size_t thread_count = std::jthread::hardware_concurrency())
  {
    if (!thread_count)
      thread_count = 1;  // ensure at least one thread

    workers_.reserve(thread_count);

    try
    {
      while (thread_count--)
        workers_.emplace_back([this] { worker(); });
    }
    catch (...)
    {
      // If thread creation fails, stop all threads gracefully before
      // rethrowing.
      shutdown();

      throw;
    }
  }

  /// Submits a task to the thread pool.
  ///
  /// \tparam F    type of the callable
  /// \tparam Args argument types to be forwarded to the callable
  /// \return      a future holding the result of the task
  ///
  /// \note
  /// Any exception thrown by the task is captured and rethrown when `get()` is
  /// called on the associated future.
  ///
  /// \remark
  /// Waiting on the returned future does not guarantee that the thread pool
  /// has no pending tasks. Use wait() to synchronise with the pool's
  /// completion state.
  ///
  /// \throws std::logic_error if submit is invoked after the pool is stopped.
  template<class F, class... Args>
  requires std::invocable<std::decay_t<F> &, std::decay_t<Args>...>
  auto submit(F &&f, Args&&... args)
  {
    using return_type =
      std::invoke_result_t<std::decay_t<F> &, std::decay_t<Args>...>;

#if defined(__cpp_lib_move_only_function)
    // `std::move_only_function` can store the packaged task directly.
    std::packaged_task<return_type()> task(
      [fn = std::forward<F>(f), ... as = std::forward<Args>(args)]() mutable
        -> return_type
      {
        return std::invoke(fn, std::move(as)...);
      });

    auto result(task.get_future());

    enqueue_task(std::move(task));
#else
    // `std::function` requires a copyable callable. Share ownership of the
    // move-only packaged task.
    const auto task(std::make_shared<std::packaged_task<return_type()>>(
      [fn = std::forward<F>(f), ... as = std::forward<Args>(args)]() mutable
        -> return_type
      {
        return std::invoke(fn, std::move(as)...);
      }));

    auto result(task->get_future());

    enqueue_task([task] { (*task)(); });
#endif

    return result;
  }

  /// Executes a task without returning a future.
  ///
  /// \tparam F    type of the callable
  /// \tparam Args argument types to be forwarded to the callable
  ///
  /// \note
  /// Unlike `submit`, any exception thrown by the task is not propagated
  /// to the caller and is silently discarded by the worker thread.
  ///
  /// Suitable for fire-and-forget tasks.
  ///
  /// \throws std::logic_error if execute is called after the pool is stopped.
  template<class F, class... Args>
  requires std::invocable<std::decay_t<F> &, std::decay_t<Args>...>
  void execute(F &&f, Args&&... args)
  {
#if defined(__cpp_lib_move_only_function)
    enqueue_task(
      [fn = std::forward<F>(f), ... as = std::forward<Args>(args)] mutable
      {
        std::invoke(fn, std::move(as)...);
      });
#else
    auto task(
      [fn = std::forward<F>(f), ... as = std::forward<Args>(args)] mutable
      {
        std::invoke(fn, std::move(as)...);
      });

    if constexpr (std::copy_constructible<decltype(task)>)
      enqueue_task(std::move(task));
    else
    {
      const auto packaged_task(
        std::make_shared<std::packaged_task<void()>>(std::move(task)));
      enqueue_task([packaged_task] { (*packaged_task)(); });
    }
#endif
  }

  /// Gets the number of worker threads in the pool.
  ///
  /// \return the capacity of the thread pool
  [[nodiscard]] std::size_t capacity() const noexcept {return workers_.size();}

  /// Gets the current number of tasks in the queue.
  ///
  /// \return the number of queued tasks
  [[nodiscard]] std::size_t queue_size() const
  {
    std::lock_guard l(mutex_);
    return tasks_.size();
  }

  /// \return `true` if there are unfinished tasks
  ///
  /// \note
  /// This function provides a snapshot of the pool state. It must not be used
  /// for synchronisation. Use `wait()` to reliably wait for task completion.
  [[nodiscard]] bool has_pending_tasks() const
  {
    std::lock_guard lock(mutex_);
    return task_counter_;
  }

  /// Blocks until all tasks have been completed.
  ///
  /// \pre The caller must not be a worker of this pool.
  ///
  /// This function waits until the thread pool has no queued or running tasks.
  /// It provides a stronger guarantee than waiting on the futures returned by
  /// `submit()`.
  ///
  /// \note
  /// A future becoming ready only indicates that the associated task has
  /// produced its result. It does not imply that the thread pool has finished
  /// its internal bookkeeping for that task. To reliably observe a quiescent
  /// pool state (e.g. when checking `has_pending_tasks()` or during shutdown),
  /// this function must be used.
  ///
  /// \see submit()
  /// \see has_pending_tasks()
  void wait()
  {
    Expects(current_pool_ != this);

    std::unique_lock lock(mutex_);
    cv_finished_.wait(lock, [this]{ return task_counter_ == 0; });
  }

  /// Blocks until all tasks have completed or the timeout expires.
  ///
  /// \param[in] timeout maximum time to wait
  /// \return            `true` if all queued and running tasks completed before
  ///                    the timeout; `false` otherwise
  ///
  /// \pre The caller must not be a worker of this pool.
  ///
  /// This function waits until the thread pool has no queued or running tasks,
  /// using the same completion condition as `wait()`.
  ///
  /// \note
  /// The return value is based on the pool completion predicate, not merely on a
  /// condition-variable notification. Spurious wakeups are handled internally.
  ///
  /// \see wait()
  template<class Rep, class Period>
  [[nodiscard]] bool wait_for(const std::chrono::duration<Rep, Period> &timeout)
  {
    Expects(current_pool_ != this);

    std::unique_lock lock(mutex_);
    return cv_finished_.wait_for(lock, timeout,
                                 [this]{ return task_counter_ == 0; });
  }

  /// Stops accepting new tasks and wakes idle workers.
  ///
  /// Workers finish previously submitted tasks and exit when the queue
  /// is empty. This function does not wait for their termination.
  ///
  /// Repeated calls have no effect.
  void shutdown()
  {
    {
      std::lock_guard lock(mutex_);

      if (!accepting_tasks_)
        return;

      accepting_tasks_ = false;
    }

    cv_available_.notify_all();
  }

  /// Initiates shutdown and joins all worker threads.
  ///
  /// \warning
  /// The pool must not be destroyed from one of its own worker threads. In
  /// particular, a task must not release the final owning reference to its
  /// pool. Destruction joins the worker threads, and a worker cannot join
  /// itself.
  /// An example of problematic code is:
  /// \code
  /// auto pool = std::make_shared<ultra::thread_pool>(1);
  /// pool->execute([pool]() mutable
  /// {
  ///   pool.reset();  // potentially destroys the pool on its own worker
  /// });
  /// pool.reset();
  /// \endcode
  ~thread_pool() noexcept
  {
    Expects(current_pool_ != this);
    shutdown();
  }

  /// thread_pool is non-copyable.
  thread_pool(const thread_pool &) = delete;
  thread_pool &operator=(const thread_pool &) = delete;

private:
  void worker()
  {
    current_pool_ = this;

    std::unique_lock lock(mutex_);

    for (;;)
    {
      // Wait while there is no work and more tasks may arrive.
      while (tasks_.empty() && accepting_tasks_)
        cv_available_.wait(lock);

      // An empty queue now implies shutdown.
      if (tasks_.empty())
        return;

      // Destroy the callable before marking the task complete. Its
      // packaged task may own exception state observed by a waiter.
      {
        task_type task(std::move(tasks_.front()));
        tasks_.pop();

        lock.unlock();

        try
        {
          task();
        }
        catch (...)
        {
          // Intentionally swallow exceptions.
        }
      }

      lock.lock();

      if (--task_counter_ == 0)
        cv_finished_.notify_all();
    }
  }

  template<class Task> void enqueue_task(Task &&task)
  {
    {
      std::lock_guard lk(mutex_);

      if (!accepting_tasks_)
        throw std::logic_error("Task submission after shutdown");

      tasks_.emplace(std::forward<Task>(task));
      ++task_counter_;
    }

    cv_available_.notify_one();
  }

  // Protects `tasks_`, `task_counter_` and `accepting_tasks_`.
  mutable std::mutex mutex_;

  // Notifies workers when tasks arrive or shutdown begins.
  std::condition_variable cv_available_;

  // Notifies waiters when all tasks have completed.
  std::condition_variable cv_finished_;

  // Number of queued and running tasks.
  std::size_t task_counter_ {0};

  bool accepting_tasks_ {true};

#if defined(__cpp_lib_move_only_function)
  using task_type = std::move_only_function<void()>;
#else
  using task_type = std::function<void()>;
#endif
  std::queue<task_type> tasks_;

  // Declared last so workers are joined before shared state is destroyed.
  std::vector<std::jthread> workers_;

  inline static thread_local const thread_pool *current_pool_ {};
};  // class thread_pool

}  // namespace ultra

#endif // include guard
