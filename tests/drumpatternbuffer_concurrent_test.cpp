//------------------------------------------------------------------------
// Copyright(c) 2025-2026 JK Digital.
// SPDX-License-Identifier: Apache-2.0
//------------------------------------------------------------------------

#include <drumcore/drumgrid.h>
#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>

using namespace JKDigital;

static constexpr int kBarCount = 500;
static constexpr int kIterations = 10;

static DrumBar makeTaggedBar(int sequence) {
    DrumBar bar;
    bar.barIndex = sequence;
    bar.genre = DrumBar::Genre::Rock;
    bar.role = DrumBar::Role::MainGroove;
    bar.steps[0][0].velocity = static_cast<float>(sequence) * 0.001f;
    return bar;
}

TEST(DrumPatternBufferConcurrent, SPSCStress) {
    DrumPatternBuffer buffer;

    for (int iter = 0; iter < kIterations; ++iter) {
        buffer.reset();
        std::vector<int32_t> receivedIndices;
        receivedIndices.reserve(kBarCount);

        std::thread producer([&buffer] {
            for (int i = 0; i < kBarCount; ++i) {
                DrumBar bar = makeTaggedBar(i);
                while (!buffer.push(bar)) {
                    std::this_thread::yield();
                }
            }
        });

        std::thread consumer([&buffer, &receivedIndices] {
            int popped = 0;
            while (popped < kBarCount) {
                DrumBar bar;
                if (buffer.pop(bar)) {
                    receivedIndices.push_back(bar.barIndex);
                    ++popped;
                } else {
                    std::this_thread::yield();
                }
            }
        });

        producer.join();
        consumer.join();

        ASSERT_EQ(static_cast<int>(receivedIndices.size()), kBarCount) << "iteration " << iter;
        for (int i = 0; i < kBarCount; ++i) {
            ASSERT_EQ(receivedIndices[static_cast<size_t>(i)], static_cast<int32_t>(i))
                << "FIFO violation at index " << i << " iteration " << iter;
        }
        EXPECT_TRUE(buffer.isEmpty());
    }
}

TEST(DrumPatternBufferConcurrent, DataIntegrity) {
    DrumPatternBuffer buffer;

    for (int iter = 0; iter < kIterations; ++iter) {
        buffer.reset();

        std::thread producer([&buffer] {
            for (int i = 0; i < kBarCount; ++i) {
                DrumBar bar = makeTaggedBar(i);
                while (!buffer.push(bar)) {
                    std::this_thread::yield();
                }
            }
        });

        std::thread consumer([&buffer] {
            int popped = 0;
            while (popped < kBarCount) {
                DrumBar bar;
                if (buffer.pop(bar)) {
                    int seq = bar.barIndex;
                    float expectedVel = static_cast<float>(seq) * 0.001f;
                    ASSERT_FLOAT_EQ(bar.steps[0][0].velocity, expectedVel)
                        << "Data corruption at sequence " << seq;
                    ASSERT_EQ(bar.genre, DrumBar::Genre::Rock);
                    ASSERT_EQ(bar.role, DrumBar::Role::MainGroove);
                    ++popped;
                } else {
                    std::this_thread::yield();
                }
            }
        });

        producer.join();
        consumer.join();
    }
}

TEST(DrumPatternBufferConcurrent, BurstProducer) {
    DrumPatternBuffer buffer;
    static constexpr int kSmallCount = 200;

    std::thread producer([&buffer] {
        for (int i = 0; i < kSmallCount; ++i) {
            DrumBar bar = makeTaggedBar(i);
            while (!buffer.push(bar)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&buffer] {
        int popped = 0;
        int32_t prev = -1;
        while (popped < kSmallCount) {
            DrumBar bar;
            if (buffer.pop(bar)) {
                ASSERT_EQ(bar.barIndex, prev + 1) << "FIFO violation";
                prev = bar.barIndex;
                ++popped;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();
    EXPECT_TRUE(buffer.isEmpty());
}
