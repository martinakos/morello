/*
 * tests_ocr.cpp
 *
 * The text of images in the data of the document, and the queue between threads.
 *
 * Copyright 2026 Martin Tosas <https://github.com/martinakos>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
 * MA 02110-1301, USA.
 */

#include "ct_document_model.h"
#include "ct_types.h"
#include "gtest/gtest.h"
#include <atomic>
#include <thread>

// --- OCR text field tests ---

TEST(OcrTextTest, DefaultOcrTextIsEmpty)
{
    // CtImagePng can't be constructed without a valid CtMainWin and pixbuf,
    // so we test the data model semantics via CtWidgetDesc round-trips.
    CtWidgetDesc desc(CtAnchWidgType::ImagePng);
    EXPECT_TRUE(desc.getProperty("ocr_text").empty());
}

TEST(OcrTextTest, WidgetDescPreservesOcrText)
{
    CtWidgetDesc desc(CtAnchWidgType::ImagePng);
    desc.setProperty("ocr_text", "Hello World from OCR");
    EXPECT_EQ("Hello World from OCR", desc.getProperty("ocr_text"));
}

TEST(OcrTextTest, WidgetDescEmptyOcrTextIsAbsent)
{
    CtWidgetDesc desc(CtAnchWidgType::ImagePng);
    desc.setProperty("ocr_text", "");
    EXPECT_TRUE(desc.getProperty("ocr_text").empty());
}

// --- ThreadSafeDEQueue tests ---

TEST(ThreadSafeDEQueueTest, EmptyOnConstruction)
{
    ThreadSafeDEQueue<int, 4> q;
    EXPECT_TRUE(q.empty());
    EXPECT_EQ(0u, q.size());
}

TEST(ThreadSafeDEQueueTest, PushBackAndTryPopFront)
{
    ThreadSafeDEQueue<int, 4> q;
    EXPECT_TRUE(q.push_back(10));
    EXPECT_TRUE(q.push_back(20));
    EXPECT_EQ(2u, q.size());

    auto v1 = q.try_pop_front();
    ASSERT_TRUE(v1.has_value());
    EXPECT_EQ(10, *v1);

    auto v2 = q.try_pop_front();
    ASSERT_TRUE(v2.has_value());
    EXPECT_EQ(20, *v2);

    EXPECT_TRUE(q.empty());
}

TEST(ThreadSafeDEQueueTest, TryPopFrontOnEmptyReturnsNullopt)
{
    ThreadSafeDEQueue<int, 4> q;
    EXPECT_FALSE(q.try_pop_front().has_value());
}

TEST(ThreadSafeDEQueueTest, PushBackRejectsAtCapacity)
{
    ThreadSafeDEQueue<int, 3> q;
    EXPECT_TRUE(q.push_back(1));
    EXPECT_TRUE(q.push_back(2));
    EXPECT_TRUE(q.push_back(3));
    EXPECT_FALSE(q.push_back(4));
    EXPECT_EQ(3u, q.size());
}

TEST(ThreadSafeDEQueueTest, PushFrontRejectsAtCapacity)
{
    ThreadSafeDEQueue<int, 2> q;
    EXPECT_TRUE(q.push_front(1));
    EXPECT_TRUE(q.push_front(2));
    EXPECT_FALSE(q.push_front(3));
    EXPECT_EQ(2u, q.size());
}

TEST(ThreadSafeDEQueueTest, PushFrontForceBypassesCapacity)
{
    ThreadSafeDEQueue<int, 2> q;
    EXPECT_TRUE(q.push_back(1));
    EXPECT_TRUE(q.push_back(2));
    EXPECT_TRUE(q.push_front(99, true/*force*/));
    EXPECT_EQ(3u, q.size());

    auto v = q.try_pop_front();
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(99, *v);
}

TEST(ThreadSafeDEQueueTest, PushFrontOrderIsFILO)
{
    ThreadSafeDEQueue<int, 4> q;
    q.push_back(1);
    q.push_front(2);
    q.push_front(3);

    EXPECT_EQ(3, *q.try_pop_front());
    EXPECT_EQ(2, *q.try_pop_front());
    EXPECT_EQ(1, *q.try_pop_front());
}

TEST(ThreadSafeDEQueueTest, PeekReturnsWithoutRemoving)
{
    ThreadSafeDEQueue<int, 4> q;
    EXPECT_FALSE(q.peek().has_value());

    q.push_back(42);
    auto peeked = q.peek();
    ASSERT_TRUE(peeked.has_value());
    EXPECT_EQ(42, *peeked);
    EXPECT_EQ(1u, q.size());
}

TEST(ThreadSafeDEQueueTest, ClearEmptiesQueue)
{
    ThreadSafeDEQueue<int, 4> q;
    q.push_back(1);
    q.push_back(2);
    q.clear();
    EXPECT_TRUE(q.empty());
    EXPECT_EQ(0u, q.size());
}

TEST(ThreadSafeDEQueueTest, PopFrontBlocksUntilPush)
{
    ThreadSafeDEQueue<int, 4> q;
    int result = 0;
    std::thread consumer([&] { result = q.pop_front(); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    q.push_back(77);
    consumer.join();
    EXPECT_EQ(77, result);
}

TEST(ThreadSafeDEQueueTest, ConcurrentProducerConsumer)
{
    ThreadSafeDEQueue<int, 64> q;
    const int N = 200;
    std::vector<int> consumed;
    consumed.reserve(N);

    std::thread producer([&] {
        for (int i = 0; i < N; ++i) {
            while (not q.push_back(i)) {
                std::this_thread::yield();
            }
        }
    });

    std::thread consumer([&] {
        for (int i = 0; i < N; ++i) {
            consumed.push_back(q.pop_front());
        }
    });

    producer.join();
    consumer.join();

    ASSERT_EQ(N, static_cast<int>(consumed.size()));
    for (int i = 0; i < N; ++i) {
        EXPECT_EQ(i, consumed[i]);
    }
}

// --- CtWidgetDesc OCR property tests ---

TEST(WidgetDescOcrTest, OcrPropertiesAffectEquality)
{
    CtWidgetDesc a(CtAnchWidgType::ImagePng);
    CtWidgetDesc b(CtAnchWidgType::ImagePng);
    EXPECT_EQ(a, b);

    a.setProperty("ocr_text", "hello");
    EXPECT_FALSE(a == b);

    b.setProperty("ocr_text", "hello");
    EXPECT_EQ(a, b);
}

TEST(WidgetDescOcrTest, OcrBoxesPropertyRoundTrip)
{
    CtWidgetDesc desc(CtAnchWidgType::ImagePng);
    const std::string boxes = "300,200;0,5,10,10,290,10,290,50,10,50;5,12,10,60,290,60,290,100,10,100";
    desc.setProperty("ocr_boxes", boxes);
    EXPECT_EQ(boxes, desc.getProperty("ocr_boxes"));
}

TEST(WidgetDescOcrTest, MultipleOcrPropertiesCoexist)
{
    CtWidgetDesc desc(CtAnchWidgType::ImagePng);
    desc.setProperty("ocr_text", "Hello World");
    desc.setProperty("ocr_boxes", "100,50;0,11,0,0,100,0,100,50,0,50");
    desc.setProperty("link", "webs https://example.com");
    EXPECT_EQ("Hello World", desc.getProperty("ocr_text"));
    EXPECT_EQ("100,50;0,11,0,0,100,0,100,50,0,50", desc.getProperty("ocr_boxes"));
    EXPECT_EQ("webs https://example.com", desc.getProperty("link"));
}

TEST(WidgetDescOcrTest, OverwriteOcrText)
{
    CtWidgetDesc desc(CtAnchWidgType::ImagePng);
    desc.setProperty("ocr_text", "old text");
    desc.setProperty("ocr_text", "new text");
    EXPECT_EQ("new text", desc.getProperty("ocr_text"));
}
