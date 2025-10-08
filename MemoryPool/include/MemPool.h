#pragma once
#include "ThreadLocalCache.h"

namespace KamaMemPool {
    class MemPool {
    public:
        static void* allocate(size_t size) {
            return ThreadLocalCache::getInstance()->allocate(size);
        }
        static void deallocate(void* ptr, size_t size) {
            ThreadLocalCache::getInstance()->deallocate(ptr, size);
        }

        MemPool() = delete;//禁止自动生成构造函数
    };
}