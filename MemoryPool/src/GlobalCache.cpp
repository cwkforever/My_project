#include "GlobalCache.h"
#include "PageManager.h"
#include <cassert>
#include <thread>
#include <iostream>

namespace KamaMemPool {
    // 小型块默认分配的页数量
    static const size_t DEFAULT_PAGE_BATCH = 8;

    void* GlobalCache::getBatch(size_t index, size_t batchNum) {
        if (index >= FREELIST_COUNT || batchNum == 0) {
            return nullptr;
        }

        // 自旋锁加锁（短临界区高效）
        if (pthread_spin_lock(&spinLocks_[index]) != 0) {
            std::cerr << "Spin lock failed" << std::endl;
            return nullptr;
        }

        void* result = nullptr;
        try {
            result = freeLists_[index].load(std::memory_order_relaxed);
            if (!result) {
                // 全局缓存为空，从页管理器分配
                size_t blockSize = (index + 1) * MEM_ALIGN;
                result = allocFromPageManager(blockSize);
                if (!result) {
                    pthread_spin_unlock(&spinLocks_[index]);
                    return nullptr;
                }

                // 拆分页块为多个小块内存
                char* start = static_cast<char*>(result);
                size_t totalBlocks = (DEFAULT_PAGE_BATCH * PageManager::PAGE_SIZE) / blockSize;
                size_t allocBlocks = std::min(batchNum, totalBlocks);

                if (allocBlocks > 1) {
                    // 构建空闲链表
                    for (size_t i = 1; i < allocBlocks; ++i) {
                        void* current = start + (i - 1) * blockSize;
                        void* next = start + i * blockSize;
                        *reinterpret_cast<void**>(current) = next;
                    }
                    *reinterpret_cast<void**>(start + (allocBlocks - 1) * blockSize) = nullptr;
                }

                // 剩余块放回全局缓存
                if (totalBlocks > allocBlocks) {
                    void* remainStart = start + allocBlocks * blockSize;
                    for (size_t i = allocBlocks + 1; i < totalBlocks; ++i) {
                        void* current = start + (i - 1) * blockSize;
                        void* next = start + i * blockSize;
                        *reinterpret_cast<void**>(current) = next;
                    }
                    *reinterpret_cast<void**>(start + (totalBlocks - 1) * blockSize) = nullptr;
                    freeLists_[index].store(remainStart, std::memory_order_release);
                }
            } else {
                // 从全局缓存中取指定数量的块
                void* current = result;
                void* prev = nullptr;
                size_t count = 0;

                while (current && count < batchNum) {
                    prev = current;
                    current = *reinterpret_cast<void**>(current);
                    ++count;
                }

                if (prev) {
                    *reinterpret_cast<void**>(prev) = nullptr; // 截断链表
                }
                freeLists_[index].store(current, std::memory_order_release);
            }
        } catch (...) {
            pthread_spin_unlock(&spinLocks_[index]);
            throw;
        }

        pthread_spin_unlock(&spinLocks_[index]);
        return result;
    }

    void GlobalCache::returnBatch(void* start, size_t count, size_t index) {
        if (!start || index >= FREELIST_COUNT || count == 0) {
            return;
        }

        if (pthread_spin_lock(&spinLocks_[index]) != 0) {
            std::cerr << "Spin lock failed" << std::endl;
            return;
        }

        try {
            // 找到批量块的尾部
            void* end = start;
            size_t actualCount = 1;
            while (actualCount < count && *reinterpret_cast<void**>(end)) {
                end = *reinterpret_cast<void**>(end);
                ++actualCount;
            }

            // 链接到全局缓存头部
            *reinterpret_cast<void**>(end) = freeLists_[index].load(std::memory_order_relaxed);
            freeLists_[index].store(start, std::memory_order_release);
        } catch (...) {
            pthread_spin_unlock(&spinLocks_[index]);
            throw;
        }

        pthread_spin_unlock(&spinLocks_[index]);
    }

    void* GlobalCache::allocFromPageManager(size_t size) {
        size_t totalSize = MemSizeUtil::roundUp(size);
        size_t neededPages = (totalSize + PageManager::PAGE_SIZE - 1) / PageManager::PAGE_SIZE;

        // 小型内存块使用默认页数量，大型块按需分配
        if (totalSize <= DEFAULT_PAGE_BATCH * PageManager::PAGE_SIZE) {
            return PageManager::getInstance().allocatePages(DEFAULT_PAGE_BATCH);
        } else {
            return PageManager::getInstance().allocatePages(neededPages);
        }
    }
}