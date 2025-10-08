#pragma once
#include "MemCommon.h"
#include <unordered_map>
#include <mutex>

namespace KamaMemPool {
    class PageManager {
    public:
        static const size_t PAGE_SIZE = 4096; // 页大小（Linux默认4KB）

        // 单例模式
        static PageManager& getInstance() {
            static PageManager instance;
            return instance;
        }

        // 给全局缓存分配连续的页块
        void* allocatePages(size_t numPages);

        // 全局缓存释放页块
        void deallocatePages(void* ptr, size_t numPages);

    private:
        PageManager() = default;
        PageManager(const PageManager&) = delete;
        PageManager& operator=(const PageManager&) = delete;

        // 系统调用分配内存
        void* systemAlloc(size_t numPages);

        // 页块结构
        struct PageBlock {
            void* pageBase;    // 页基地址
            size_t pageCount;  // 页数量
            PageBlock* next;   // 下一个块
        };

    private:
        // 空闲页块
        std::unordered_map<size_t, PageBlock*> freeBlocks_;
        // 管理所有页块
        std::unordered_map<void*, PageBlock*> blockMap_;
        std::mutex mtx_; 
    };
}