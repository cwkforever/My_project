#include "ThreadLocalCache.h"
#include "GlobalCache.h"
#include <cstdlib> // 用于malloc/free

namespace KamaMemPool {
    void* ThreadLocalCache::allocate(size_t size) {
        if (size == 0) {
            size = MEM_ALIGN;
        }

        // 超过小块内存上限直接用系统malloc
        if (size > MAX_SMALL_MEM) {
            return malloc(size);
        }

        size_t index = MemSizeUtil::getListIndex(size);
        size_t actualSize = (index + 1) * MEM_ALIGN;

        // 从线程本地缓存获取
        if (freeLists_[index]) {
            void* ptr = freeLists_[index];
            freeLists_[index] = *reinterpret_cast<void**>(ptr);
            --listSizes_[index];
            stats_[index].currentUsage += actualSize;
            stats_[index].allocCount++;
            return ptr;
        }

        // 本地缓存为空，从全局缓存获取
        void* newPtr = fetchFromGlobalCache(index);
        if (newPtr) {
            stats_[index].currentUsage += actualSize;
            stats_[index].allocCount++;
        }
        return newPtr;
    }

    void ThreadLocalCache::deallocate(void* ptr, size_t size) {
        if (!ptr) return;

        if (size > MAX_SMALL_MEM) {
            free(ptr);
            return;
        }

        size_t index = MemSizeUtil::getListIndex(size);
        size_t actualSize = (index + 1) * MEM_ALIGN;

        // 归还到线程本地缓存
        *reinterpret_cast<void**>(ptr) = freeLists_[index];
        freeLists_[index] = ptr;
        ++listSizes_[index];
        stats_[index].currentUsage -= actualSize;
        stats_[index].deallocCount++;

        // 判断是否需要归还到全局缓存
        if (shouldReturnToGlobal(index)) {
            returnToGlobalCache(freeLists_[index], size);
        }
    }

    bool ThreadLocalCache::shouldReturnToGlobal(size_t index) {
        // 动态阈值：根据块大小调整归还阈值
        size_t blockSize = (index + 1) * MEM_ALIGN;
        return listSizes_[index] > MemSizeUtil::getBatchThreshold(blockSize);
    }

    void* ThreadLocalCache::fetchFromGlobalCache(size_t index) {
        size_t blockSize = (index + 1) * MEM_ALIGN;
        size_t batchNum = calcBatchNum(blockSize);

        void* start = GlobalCache::getInstance().getBatch(index, batchNum);
        if (!start) return nullptr;

        listSizes_[index] += batchNum;

        // 若批量获取多个，只返回第一个，其余存入本地缓存
        if (batchNum > 1) {
            freeLists_[index] = *reinterpret_cast<void**>(start);
        } else {
            freeLists_[index] = nullptr;
        }

        return start;
    }

    void ThreadLocalCache::returnToGlobalCache(void* start, size_t size) {
        size_t index = MemSizeUtil::getListIndex(size);
        size_t batchNum = listSizes_[index];
        if (batchNum <= 1) return;

        // 保留部分块在本地，其余归还
        size_t remainNum = std::max(batchNum / 4, size_t(1));
        size_t returnNum = batchNum - remainNum;

        char* current = static_cast<char*>(start);
        char* splitPos = current;

        // 找到分割点
        for (size_t i = 0; i < remainNum - 1; ++i) {
            splitPos = reinterpret_cast<char*>(*reinterpret_cast<void**>(splitPos));
            if (!splitPos) {
                returnNum = batchNum - (i + 1);
                break;
            }
        }

        if (splitPos) {
            void* returnStart = *reinterpret_cast<void**>(splitPos);
            *reinterpret_cast<void**>(splitPos) = nullptr; // 截断链表

            freeLists_[index] = start;
            listSizes_[index] = remainNum;

            if (returnNum > 0 && returnStart) {
                GlobalCache::getInstance().returnBatch(returnStart, returnNum, index);
            }
        }
    }

    size_t ThreadLocalCache::calcBatchNum(size_t size) {
        constexpr size_t MAX_BATCH_BYTES = 4 * 1024; // 批量分配最大字节数
        size_t baseNum = 1;

        // 根据块大小调整批量数量
        if (size <= 32) baseNum = 64;
        else if (size <= 64) baseNum = 32;
        else if (size <= 128) baseNum = 16;
        else if (size <= 256) baseNum = 8;
        else if (size <= 512) baseNum = 4;
        else if (size <= 1024) baseNum = 2;

        size_t maxNum = std::max(size_t(1), MAX_BATCH_BYTES / size);
        return std::min(baseNum, maxNum);
    }

    void ThreadLocalCache::releaseAll() {
        // 线程退出时，将所有本地缓存归还全局缓存
        for (size_t i = 0; i < FREELIST_COUNT; ++i) {
            if (freeLists_[i]) {
                size_t blockSize = (i + 1) * MEM_ALIGN;
                returnToGlobalCache(freeLists_[i], blockSize);
                freeLists_[i] = nullptr;
                listSizes_[i] = 0;
            }
        }
    }
}