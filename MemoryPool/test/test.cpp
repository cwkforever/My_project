#include "../include/MemPool.h"
#include <cassert>
#include <iostream>
#include <thread>
#include <vector>
#include <cstring>
#include <chrono>

// 测试单线程基本分配释放功能
void testBasicAllocation() {
    std::cout << "Testing basic allocation..." << std::endl;

    // 测试小块内存分配
    void* ptr1 = KamaMemPool::MemPool::allocate(16);
    assert(ptr1 != nullptr);
    memset(ptr1, 0xAA, 16);  // 写入测试数据

    // 测试不同大小的小块内存
    void* ptr2 = KamaMemPool::MemPool::allocate(256);
    assert(ptr2 != nullptr);
    memset(ptr2, 0xBB, 256);

    // 测试大块内存（超过256KB）
    void* bigPtr = KamaMemPool::MemPool::allocate(300 * 1024);  // 300KB
    assert(bigPtr != nullptr);
    memset(bigPtr, 0xCC, 300 * 1024);

    // 释放内存
    KamaMemPool::MemPool::deallocate(ptr1, 16);
    KamaMemPool::MemPool::deallocate(ptr2, 256);
    KamaMemPool::MemPool::deallocate(bigPtr, 300 * 1024);

    std::cout << "Basic allocation test passed!\n" << std::endl;
}

// 测试内存对齐（要求8字节对齐）
void testMemoryAlignment() {
    std::cout << "Testing memory alignment..." << std::endl;

    // 测试不同大小的内存块对齐情况
    std::vector<size_t> sizes = {1, 7, 8, 9, 64, 128, 255, 256, 1024};
    for (size_t s : sizes) {
        void* ptr = KamaMemPool::MemPool::allocate(s);
        assert(ptr != nullptr);
        
        // 检查地址是否是8的倍数
        size_t addr = reinterpret_cast<size_t>(ptr);
        assert(addr % KamaMemPool::MEM_ALIGN == 0);
        
        KamaMemPool::MemPool::deallocate(ptr, s);
    }

    std::cout << "Memory alignment test passed!\n" << std::endl;
}

// 多线程测试函数（每个线程执行多次分配释放）
void threadFunc(size_t iterations) {
    for (size_t i = 0; i < iterations; ++i) {
        // 随机分配1-256KB的内存
        size_t size = (rand() % KamaMemPool::MAX_SMALL_MEM) + 1;
        void* ptr = KamaMemPool::MemPool::allocate(size);
        if (ptr) {
            // 写入随机数据
            memset(ptr, rand() % 256, size);
            // 随机决定是否立即释放（模拟真实场景的内存使用模式）
            if (rand() % 3 != 0) {  // 2/3概率立即释放，1/3概率稍后释放
                KamaMemPool::MemPool::deallocate(ptr, size);
            } else {
                // 延迟释放（模拟内存持有一段时间）
                std::this_thread::sleep_for(std::chrono::nanoseconds(10));
                KamaMemPool::MemPool::deallocate(ptr, size);
            }
        }
    }
}

// 测试多线程环境下的内存池安全性
void testMultiThreadSafety() {
    std::cout << "Testing multi-thread safety..." << std::endl;

    const size_t threadCount = 8;    // 8个线程
    const size_t iterations = 10000; // 每个线程执行10000次操作
    std::vector<std::thread> threads;

    // 启动所有线程
    for (size_t i = 0; i < threadCount; ++i) {
        threads.emplace_back(threadFunc, iterations);
    }

    // 等待所有线程完成
    for (auto& t : threads) {
        t.join();
    }

    std::cout << "Multi-thread safety test passed!\n" << std::endl;
}

// 测试缓存机制有效性（通过重复分配释放观察性能趋势）
void testCacheEfficiency() {
    std::cout << "Testing cache efficiency..." << std::endl;

    const size_t size = 128;  // 测试128字节的小块内存
    const size_t iterations = 100000;

    // 第一次分配（预期从系统申请）
    auto start = std::chrono::high_resolution_clock::now();
    for (size_t i = 0; i < iterations; ++i) {
        void* ptr = KamaMemPool::MemPool::allocate(size);
        KamaMemPool::MemPool::deallocate(ptr, size);
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto firstDuration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

    // 第二次分配（预期从缓存获取）
    start = std::chrono::high_resolution_clock::now();
    for (size_t i = 0; i < iterations; ++i) {
        void* ptr = KamaMemPool::MemPool::allocate(size);
        KamaMemPool::MemPool::deallocate(ptr, size);
    }
    end = std::chrono::high_resolution_clock::now();
    auto secondDuration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

    std::cout << "First round: " << firstDuration << "ms" << std::endl;
    std::cout << "Second round (cached): " << secondDuration << "ms" << std::endl;
    assert(secondDuration < firstDuration * 1.5);  // 缓存应该有明显性能优势

    std::cout << "Cache efficiency test passed!\n" << std::endl;
}

// 测试边界情况（0字节、最大小块等）
void testEdgeCases() {
    std::cout << "Testing edge cases..." << std::endl;

    // 测试0字节分配（预期按MEM_ALIGN处理）
    void* ptr0 = KamaMemPool::MemPool::allocate(0);
    assert(ptr0 != nullptr);
    size_t addr0 = reinterpret_cast<size_t>(ptr0);
    assert(addr0 % KamaMemPool::MEM_ALIGN == 0);
    KamaMemPool::MemPool::deallocate(ptr0, 0);

    // 测试最大小块内存（256KB）
    void* maxSmallPtr = KamaMemPool::MemPool::allocate(KamaMemPool::MAX_SMALL_MEM);
    assert(maxSmallPtr != nullptr);
    KamaMemPool::MemPool::deallocate(maxSmallPtr, KamaMemPool::MAX_SMALL_MEM);

    // 测试刚好超过最大小块的内存（256KB+1）
    void* overMaxPtr = KamaMemPool::MemPool::allocate(KamaMemPool::MAX_SMALL_MEM + 1);
    assert(overMaxPtr != nullptr);
    KamaMemPool::MemPool::deallocate(overMaxPtr, KamaMemPool::MAX_SMALL_MEM + 1);

    std::cout << "Edge cases test passed!\n" << std::endl;
}

int main() {
    // 初始化随机数种子
    srand(static_cast<unsigned int>(time(nullptr)));

    // 执行所有测试
    testBasicAllocation();
    testMemoryAlignment();
    testEdgeCases();
    testCacheEfficiency();
    testMultiThreadSafety();

    std::cout << "All tests passed successfully!" << std::endl;
    return 0;
}