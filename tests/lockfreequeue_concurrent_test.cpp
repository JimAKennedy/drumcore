//------------------------------------------------------------------------
// Copyright(c) 2025-2026 JK Digital.
// SPDX-License-Identifier: Apache-2.0
//------------------------------------------------------------------------

#include <drumcore/lockfreequeue.h>
#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>

using namespace JKDigital;

static constexpr int kItemCount = 10000;
static constexpr int kIterations = 20;

TEST(LockFreeQueueConcurrent, SPSCStress_Int) {
    LockFreeQueue<int, 64> queue;

    for (int iter = 0; iter < kIterations; ++iter) {
        queue.reset();
        std::vector<int> received;
        received.reserve(kItemCount);

        std::thread producer([&queue] {
            for (int i = 0; i < kItemCount; ++i) {
                while (!queue.push(i)) {
                    std::this_thread::yield();
                }
            }
        });

        std::thread consumer([&queue, &received] {
            int popped = 0;
            while (popped < kItemCount) {
                int val{};
                if (queue.pop(val)) {
                    received.push_back(val);
                    ++popped;
                } else {
                    std::this_thread::yield();
                }
            }
        });

        producer.join();
        consumer.join();

        ASSERT_EQ(static_cast<int>(received.size()), kItemCount) << "iteration " << iter;
        for (int i = 0; i < kItemCount; ++i) {
            ASSERT_EQ(received[static_cast<size_t>(i)], i)
                << "FIFO violation at index " << i << " iteration " << iter;
        }
        EXPECT_TRUE(queue.isEmpty());
    }
}

TEST(LockFreeQueueConcurrent, SPSCStress_Struct) {
    struct Payload {
        int sequence;
        float data;
    };

    LockFreeQueue<Payload, 32> queue;

    for (int iter = 0; iter < kIterations; ++iter) {
        queue.reset();
        std::vector<Payload> received;
        received.reserve(kItemCount);

        std::thread producer([&queue] {
            for (int i = 0; i < kItemCount; ++i) {
                Payload p{i, static_cast<float>(i) * 0.5f};
                while (!queue.push(p)) {
                    std::this_thread::yield();
                }
            }
        });

        std::thread consumer([&queue, &received] {
            int popped = 0;
            while (popped < kItemCount) {
                Payload val{};
                if (queue.pop(val)) {
                    received.push_back(val);
                    ++popped;
                } else {
                    std::this_thread::yield();
                }
            }
        });

        producer.join();
        consumer.join();

        ASSERT_EQ(static_cast<int>(received.size()), kItemCount);
        for (int i = 0; i < kItemCount; ++i) {
            ASSERT_EQ(received[static_cast<size_t>(i)].sequence, i);
            ASSERT_FLOAT_EQ(received[static_cast<size_t>(i)].data, static_cast<float>(i) * 0.5f);
        }
    }
}

TEST(LockFreeQueueConcurrent, FullQueueBackpressure) {
    LockFreeQueue<int, 4> queue;
    std::atomic<bool> consumerReady{false};
    std::atomic<int> pushFailures{0};

    static constexpr int kSmallCount = 500;

    std::thread producer([&] {
        while (!consumerReady.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
        for (int i = 0; i < kSmallCount; ++i) {
            while (!queue.push(i)) {
                pushFailures.fetch_add(1, std::memory_order_relaxed);
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&] {
        consumerReady.store(true, std::memory_order_release);
        int popped = 0;
        int prev = -1;
        while (popped < kSmallCount) {
            int val{};
            if (queue.pop(val)) {
                ASSERT_EQ(val, prev + 1) << "FIFO violation";
                prev = val;
                ++popped;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();
    EXPECT_GT(pushFailures.load(), 0) << "Tiny queue should see backpressure";
}
