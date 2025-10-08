#pragma once
#include "MemCommon.h"
#include <pthread.h> 

namespace KamaMemPool {
    class ThreadLocalCache {
    public:
        // 线程本地单例（每个线程独立实例）
        static ThreadLocalCache* getInstance() {
            static pthread_key_t cacheKey;
            static pthread_once_t keyInit = PTHREAD_ONCE_INIT;

            // 确保key只初始化一次
            pthread_once(&keyInit, []() {
                pthread_key_create(&cacheKey, [](void* ptr) {
                    // 线程销毁时自动调用回收缓存
                    auto* cache = static_cast<ThreadLocalCache*>(ptr);
                    if (cache) {
                        cache->releaseAll();
                        delete cache;
                    }
                });
            });
            //每个线程第一次调用getInstance时cache都为空
            ThreadLocalCache* cache = static_cast<ThreadLocalCache*>(pthread_getspecific(cacheKey));
            if (!cache) {
                cache = new ThreadLocalCache;
                pthread_setspecific(cacheKey, cache);
            }
            return cache;
        }

        void* allocate(size_t size);

        void deallocate(void* ptr, size_t size);

    private:
        ThreadLocalCache() {
            freeLists_.fill(nullptr);
            listSizes_.fill(0);
            stats_.fill({0, 0, 0});
        }

        void* fetchFromGlobalCache(size_t index);

        void returnToGlobalCache(void* start, size_t size);

        size_t calcBatchNum(size_t size);

        bool shouldReturnToGlobal(size_t index);

        void releaseAll();

        // 内存分配统计信息
        struct AllocStats {
            size_t allocCount = 0;    // 分配次数
            size_t deallocCount = 0;  // 释放次数
            size_t currentUsage = 0;  // 当前使用量
        };

    private:
        std::array<void*, FREELIST_COUNT> freeLists_;    // 线程本地空闲链表
        std::array<size_t, FREELIST_COUNT> listSizes_;   // 各链表节点数量
        std::array<AllocStats, FREELIST_COUNT> stats_;   // 统计信息
    };
}