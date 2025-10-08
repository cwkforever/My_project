#include "PageManager.h"
#include <sys/mman.h> // Linux内存映射
#include <cstring>
#include <cerrno>
#include <iostream>

namespace KamaMemPool {
    void* PageManager::allocatePages(size_t numPages) {
        if (numPages == 0) return nullptr;

        std::lock_guard<std::mutex> lock(mtx_);

        // 尝试从空闲块中查找合适的页块
        auto it = freeBlocks_.find(numPages);
        if (it != freeBlocks_.end() && it->second) {
            PageBlock* block = it->second;
            it->second = block->next; // 移除当前块

            // 若链表为空，删除该键
            if (!it->second) {
                freeBlocks_.erase(it);
            }

            // 拆分大块（如果有剩余）
            if (block->pageCount > numPages) {
                PageBlock* newBlock = new PageBlock;
                newBlock->pageBase = static_cast<char*>(block->pageBase) + numPages * PAGE_SIZE;
                newBlock->pageCount = block->pageCount - numPages;
                newBlock->next = nullptr;

                // 添加到空闲块列表
                freeBlocks_[newBlock->pageCount] = newBlock;
                blockMap_[newBlock->pageBase] = newBlock;

                // 更新原块信息
                block->pageCount = numPages;
            }

            blockMap_[block->pageBase] = block;
            return block->pageBase;
        }

        // 空闲块中没有合适的，从系统分配
        void* ptr = systemAlloc(numPages);
        if (!ptr) return nullptr;

        PageBlock* newBlock = new PageBlock;
        newBlock->pageBase = ptr;
        newBlock->pageCount = numPages;
        newBlock->next = nullptr;

        blockMap_[ptr] = newBlock;
        return ptr;
    }

    void PageManager::deallocatePages(void* ptr, size_t numPages) {
        if (!ptr || numPages == 0) return;

        std::lock_guard<std::mutex> lock(mtx_);

        auto it = blockMap_.find(ptr);
        if (it == blockMap_.end()) return;

        PageBlock* block = it->second;
        blockMap_.erase(it);

        // 尝试合并相邻块（优化内存碎片）
        void* nextAddr = static_cast<char*>(block->pageBase) + block->pageCount * PAGE_SIZE;
        auto nextIt = blockMap_.find(nextAddr);
        if (nextIt != blockMap_.end()) {
            PageBlock* nextBlock = nextIt->second;

            // 从空闲列表中移除nextBlock
            bool found = false;
            auto& nextList = freeBlocks_[nextBlock->pageCount];
            if (nextList == nextBlock) {
                nextList = nextBlock->next;
                found = true;
            } else if (nextList) {
                PageBlock* prev = nextList;
                while (prev->next) {
                    if (prev->next == nextBlock) {
                        prev->next = nextBlock->next;
                        found = true;
                        break;
                    }
                    prev = prev->next;
                }
            }

            if (found) {
                block->pageCount += nextBlock->pageCount;
                blockMap_.erase(nextAddr);
                delete nextBlock;
            }
        }

        // 添加到空闲块列表
        block->next = freeBlocks_[block->pageCount];
        freeBlocks_[block->pageCount] = block;
    }

    void* PageManager::systemAlloc(size_t numPages) {
        size_t totalSize = numPages * PAGE_SIZE;

        // 使用mmap分配匿名内存（Linux特性）
        void* ptr = mmap(
            nullptr,
            totalSize,
            PROT_READ | PROT_WRITE,
            MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, // 预分配物理页
            -1,
            0
        );

        if (ptr == MAP_FAILED) {
            std::cerr << "mmap failed: " << strerror(errno) << std::endl;
            return nullptr;
        }

        // 大内存块提示使用大页（可选优化）
        if (numPages >= 256) { // 1MB及以上（4KB*256=1MB）
            madvise(ptr, totalSize, MADV_HUGEPAGE);
        }

        // 初始化内存为0
        memset(ptr, 0, totalSize);
        return ptr;
    }
}