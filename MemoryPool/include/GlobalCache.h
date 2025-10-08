#pragma once
#include "MemCommon.h"
#include <pthread.h> 

namespace KamaMemPool {
    class GlobalCache {
    public:
        // 单例模式（线程安全）
        static GlobalCache& getInstance() {
            static GlobalCache instance;
            return instance;
        }

        // 线程本地缓存从全局缓存获取批量内存块
        void* getBatch(size_t index, size_t batchNum);

        // 线程本地缓存向全局缓存归还批量内存块
        void returnBatch(void* start, size_t count, size_t index);

    private:
        GlobalCache() {
            // 初始化自旋锁
            for (auto& lock : spinLocks_) {
                pthread_spin_init(&lock, PTHREAD_PROCESS_PRIVATE);
            }
            // 初始化空闲链表
            for (auto& list : freeLists_) {
                list.store(nullptr, std::memory_order_relaxed);
            }
        }

        // 禁止拷贝
        GlobalCache(const GlobalCache&) = delete;
        GlobalCache& operator=(const GlobalCache&) = delete;

        // 从页缓存分配内存
        void* allocFromPageManager(size_t size);

    private:
        std::array<std::atomic<void*>, FREELIST_COUNT> freeLists_; // 全局空闲链表
        std::array<pthread_spinlock_t, FREELIST_COUNT> spinLocks_; // 自旋锁
};
}