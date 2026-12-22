#pragma once

#include <algorithm>
#include <cstddef>
#include <exception>
#include <thread>
#include <vector>


namespace io
{
    // Splits [0, count) in contiguous ranges, given to work(begin, end) from
    // several threads, and waits for them. Without a range, work is not called.
    // An exception thrown by one of them is thrown again here.
    template<typename Work>
    void parallelFor(size_t count, Work work)
    {
        const size_t threadCount = std::min<size_t>(std::max(std::thread::hardware_concurrency(), 1u), count);

        if (threadCount == 0) {
            return;
        }

        std::vector<std::exception_ptr> exceptions(threadCount);

        const auto run = [&](size_t i) {
            try {
                work(i * count / threadCount, (i + 1) * count / threadCount);
            }
            catch (...) {
                exceptions[i] = std::current_exception();
            }
        };

        std::vector<std::thread> threads;
        threads.reserve(threadCount - 1);

        size_t started = 1;

        try {
            for (; started < threadCount; ++started) {
                threads.emplace_back(run, started);
            }
        }
        catch (const std::exception&) {
            // Out of threads: their part is done below.
        }

        run(0);

        for (size_t i = started; i < threadCount; ++i) {
            run(i);
        }

        for (std::thread& thread : threads) {
            thread.join();
        }

        for (const std::exception_ptr& exception : exceptions) {
            if (exception) {
                std::rethrow_exception(exception);
            }
        }
    }
}
