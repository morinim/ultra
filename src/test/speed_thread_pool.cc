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

#include "utility/thread_pool.h"
#include "utility/timer.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <string_view>

using namespace std::chrono_literals;

void task()
{
  std::this_thread::sleep_for(0.1s);
}

void async_based(unsigned THREADS, unsigned GENERATIONS)
{
  const auto task_completed(
    [](const auto &future)
    {
      return future.wait_for(0ms) == std::future_status::ready;
    });

  std::cout << "Starting async simulation...";
  ultra::timer t;
  for (unsigned n(GENERATIONS); n; --n)
  {
    std::vector<std::future<void>> tasks;

    for (unsigned i(0); i < THREADS; ++i)
      tasks.push_back(std::async(std::launch::async, task));

    while (!std::ranges::all_of(tasks, task_completed))
      std::this_thread::sleep_for(50ms);
  }

  const auto e_ms(t.elapsed().count());
  std::cout << " test finished. Time elapsed: " << e_ms << "ms\n";
}

void thread_pool_based(unsigned THREADS, unsigned GENERATIONS)
{
  ultra::thread_pool tp(THREADS);

  std::cout << "Starting thread pool simulation... ";
  ultra::timer t;
  for (unsigned n(GENERATIONS); n; --n)
  {
    for (unsigned i(0); i < THREADS; ++i)
      tp.execute(task);

    tp.wait();
  }

  const auto e_ms(t.elapsed().count());
  std::cout << " test finished. Time elapsed: " << e_ms << "ms\n";
}

void short_tasks(unsigned threads)
{
  ultra::thread_pool pool(threads);
  std::cout << threads << " workers (median of 5 runs)\n";

  const auto measure([](std::string_view name, unsigned count, auto run)
  {
    std::array<double, 5> samples;
    for (auto &sample : samples)
    {
      const auto start(std::chrono::steady_clock::now());
      run(count);
      const auto elapsed(std::chrono::steady_clock::now() - start);
      sample = std::chrono::duration<double, std::nano>(elapsed).count() / count;
    }

    std::ranges::sort(samples);
    std::cout << name << ' ' << samples[samples.size() / 2] << '\n';
  });

  measure("execute (ns/task)", 50000, [&](unsigned count)
  {
    while (count--)
      pool.execute([] {});
    pool.wait();
  });

  std::vector<std::future<void>> futures;
  futures.reserve(50000);
  const auto batch([&](unsigned size)
  {
    for (unsigned i(0); i < size; ++i)
      futures.push_back(pool.submit([] {}));
    pool.wait();
    for (auto &future : futures)
      future.get();
    futures.clear();
  });

  measure("submit + get (ns/task)", 50000, batch);
  measure("submit + get, one task per worker (ns/batch)", 5000,
          [&](unsigned count)
          {
            while (count--)
              batch(threads);
          });
}

int main(int argc, char **argv)
{
  const auto THREADS(
    std::max<unsigned>(2, std::thread::hardware_concurrency()));
  if (argc == 2 && std::string_view(argv[1]) == "--short")
  {
    short_tasks(1);
    short_tasks(THREADS);
    return 0;
  }

  const unsigned GENERATIONS(100);

  std::cout << "SINGLE THREAD\n";
  {
    async_based(1, GENERATIONS);
    thread_pool_based(1, GENERATIONS);
  }

  // Async-based execution.
  std::cout << "\n\nMULTIPLE THREADS (" << THREADS << ")\n";
  async_based(THREADS, GENERATIONS);
  thread_pool_based(THREADS, GENERATIONS);
}
