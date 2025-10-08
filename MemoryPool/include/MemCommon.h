#pragma once
#include <cstddef>
#include <atomic>
#include <array>
#include <algorithm> 

namespace KamaMemPool {
    
    constexpr size_t MEM_ALIGN = 8;                  // 内存对齐单位
    constexpr size_t MAX_SMALL_MEM = 256 * 1024;     // 小块内存上限
    constexpr size_t FREELIST_COUNT = MAX_SMALL_MEM / MEM_ALIGN; // 空闲链表数量

    
    struct BlockHeader {
        size_t blockSize;       // 块大小（原size）
        bool isInUse;           // 是否在使用（原inUse）
        BlockHeader* next;      // 下一块地址
#ifdef DEBUG
        uint32_t canary;        // 调试模式校验位
#endif
    };

    
    class MemSizeUtil {
    public:
        // 向上对齐
        static size_t roundUp(size_t bytes) {
            if (bytes == 0) return MEM_ALIGN;
            return (bytes + MEM_ALIGN - 1) & ~(MEM_ALIGN - 1);
        }

        
        static size_t getListIndex(size_t bytes) {
            bytes = std::max(bytes, MEM_ALIGN); // 确保至少为对齐单位
            return (bytes + MEM_ALIGN - 1) / MEM_ALIGN - 1;
        }

        // 计算批量分配的阈值
        static size_t getBatchThreshold(size_t size) {
            if (size <= 64) return 32;
            else if (size <= 512) return 16;
            else if (size <= 2048) return 8;
            else return 4;
        }
    };
}