// allocator_v2.cpp
// TLSF allocator - simpler, cleaner implementation
#include "allocator.hpp"
#include <cstring>
#include <new>
#include <algorithm>

// Bit manipulation helpers
static inline int msb_position(std::size_t x) {
    // Returns position of most significant bit (floor(log2(x)))
    if (x == 0) return -1;
    int pos = 0;
    while (x > 1) {
        x >>= 1;
        pos++;
    }
    return pos;
}

static inline int lsb_position(std::uint32_t x) {
    // Returns position of least significant set bit
    if (x == 0) return -1;
    int pos = 0;
    while ((x & 1) == 0) {
        x >>= 1;
        pos++;
    }
    return pos;
}

TLSFAllocator::TLSFAllocator(std::size_t memoryPoolSize)
    : memoryPool(nullptr), poolSize(memoryPoolSize) {
    initializeMemoryPool(memoryPoolSize);
}

TLSFAllocator::~TLSFAllocator() {
    if (memoryPool) {
        ::operator delete(memoryPool);
    }
}

void TLSFAllocator::initializeMemoryPool(std::size_t size) {
    // Allocate raw memory
    memoryPool = ::operator new(size);
    poolSize = size;

    // Initialize index structure
    index.fliBitmap = 0;
    for (int i = 0; i < FLI_SIZE; i++) {
        index.sliBitmaps[i] = 0;
        for (int j = 0; j < SLI_SIZE; j++) {
            index.freeLists[i][j] = nullptr;
        }
    }

    // Create one large free block covering entire pool
    FreeBlock* initial = reinterpret_cast<FreeBlock*>(memoryPool);
    initial->data = memoryPool;
    initial->size = size;
    initial->isFree = true;
    initial->prevPhysBlock = nullptr;
    initial->nextPhysBlock = nullptr;
    initial->prevFree = nullptr;
    initial->nextFree = nullptr;

    insertFreeBlock(initial);
}

void TLSFAllocator::mappingFunction(std::size_t size, int& fli, int& sli) {
    if (size < 256) {
        fli = 0;
        sli = static_cast<int>(size / 16);
        if (sli >= SLI_SIZE) sli = SLI_SIZE - 1;
    } else {
        fli = msb_position(size);
        if (fli >= FLI_SIZE) fli = FLI_SIZE - 1;

        std::size_t rangeSize = (1ULL << fli);
        std::size_t offset = size - rangeSize;
        sli = static_cast<int>((offset * SLI_SIZE) / rangeSize);
        if (sli >= SLI_SIZE) sli = SLI_SIZE - 1;
    }
}

void TLSFAllocator::insertFreeBlock(TLSFAllocator::FreeBlock* block) {
    int fli, sli;
    mappingFunction(block->size, fli, sli);

    // Add to head of list
    block->nextFree = index.freeLists[fli][sli];
    block->prevFree = nullptr;

    if (index.freeLists[fli][sli]) {
        index.freeLists[fli][sli]->prevFree = block;
    }

    index.freeLists[fli][sli] = block;

    // Set bits
    index.fliBitmap |= (1U << fli);
    index.sliBitmaps[fli] |= (1U << sli);
}

void TLSFAllocator::removeFreeBlock(TLSFAllocator::FreeBlock* block) {
    int fli, sli;
    mappingFunction(block->size, fli, sli);

    // Remove from list
    if (block->prevFree) {
        block->prevFree->nextFree = block->nextFree;
    } else {
        index.freeLists[fli][sli] = block->nextFree;
    }

    if (block->nextFree) {
        block->nextFree->prevFree = block->prevFree;
    }

    // Clear bits if list empty
    if (index.freeLists[fli][sli] == nullptr) {
        index.sliBitmaps[fli] &= ~(1U << sli);
        if (index.sliBitmaps[fli] == 0) {
            index.fliBitmap &= ~(1U << fli);
        }
    }
}

TLSFAllocator::FreeBlock* TLSFAllocator::findSuitableBlock(std::size_t size) {
    int fli, sli;
    mappingFunction(size, fli, sli);

    // Look in current FLI for suitable SLI
    std::uint16_t sliBitmap = index.sliBitmaps[fli] & (~0U << sli);

    if (sliBitmap == 0) {
        // Look in higher FLIs
        std::uint32_t fliBitmap = index.fliBitmap & (~0U << (fli + 1));
        if (fliBitmap == 0) {
            return nullptr;  // No memory available
        }

        fli = lsb_position(fliBitmap);
        sliBitmap = index.sliBitmaps[fli];
    }

    sli = lsb_position(sliBitmap);
    return index.freeLists[fli][sli];
}

void TLSFAllocator::splitBlock(TLSFAllocator::FreeBlock* block, std::size_t size) {
    std::size_t remainder = block->size - size;

    // Only split if remainder is large enough
    if (remainder < sizeof(FreeBlock) + 16) {
        return;
    }

    // Create new block from remainder
    char* newAddr = reinterpret_cast<char*>(block) + size;
    FreeBlock* newBlock = reinterpret_cast<FreeBlock*>(newAddr);

    newBlock->data = newAddr;
    newBlock->size = remainder;
    newBlock->isFree = true;
    newBlock->prevPhysBlock = block;
    newBlock->nextPhysBlock = block->nextPhysBlock;
    newBlock->prevFree = nullptr;
    newBlock->nextFree = nullptr;

    if (block->nextPhysBlock) {
        block->nextPhysBlock->prevPhysBlock = newBlock;
    }

    block->size = size;
    block->nextPhysBlock = newBlock;

    insertFreeBlock(newBlock);
}

void TLSFAllocator::mergeAdjacentFreeBlocks(TLSFAllocator::FreeBlock* block) {
    // This function is called on a block that's about to be freed
    // We'll handle merging in deallocate instead
}

void* TLSFAllocator::allocate(std::size_t size) {
    if (size == 0) return nullptr;

    // Calculate total size (header + user data, aligned)
    std::size_t totalSize = sizeof(BlockHeader) + size;
    totalSize = (totalSize + 15) & ~std::size_t(15);  // 16-byte align

    // Find a suitable block
    FreeBlock* block = findSuitableBlock(totalSize);
    if (!block) {
        return nullptr;  // Out of memory
    }

    // Remove from free list
    removeFreeBlock(block);

    // Split if worthwhile
    splitBlock(block, totalSize);

    // Mark allocated
    block->isFree = false;

    // Return user pointer (after header)
    return reinterpret_cast<char*>(block) + sizeof(BlockHeader);
}

void TLSFAllocator::deallocate(void* ptr) {
    if (!ptr) return;

    // Get block header
    char* blockAddr = reinterpret_cast<char*>(ptr) - sizeof(BlockHeader);
    FreeBlock* block = reinterpret_cast<FreeBlock*>(blockAddr);

    // Validate pointer
    if (blockAddr < memoryPool ||
        blockAddr >= reinterpret_cast<char*>(memoryPool) + poolSize) {
        return;
    }

    // Mark free
    block->isFree = true;

    // Merge with adjacent free blocks
    if (block->prevPhysBlock && block->prevPhysBlock->isFree) {
        FreeBlock* prev = static_cast<FreeBlock*>(block->prevPhysBlock);
        removeFreeBlock(prev);

        prev->size += block->size;
        prev->nextPhysBlock = block->nextPhysBlock;
        if (block->nextPhysBlock) {
            block->nextPhysBlock->prevPhysBlock = prev;
        }

        block = prev;
    }

    if (block->nextPhysBlock && block->nextPhysBlock->isFree) {
        FreeBlock* next = static_cast<FreeBlock*>(block->nextPhysBlock);
        removeFreeBlock(next);

        block->size += next->size;
        block->nextPhysBlock = next->nextPhysBlock;
        if (block->nextPhysBlock) {
            block->nextPhysBlock->prevPhysBlock = block;
        }
    }

    // Insert back into free list
    insertFreeBlock(block);
}

void* TLSFAllocator::getMemoryPoolStart() const {
    return memoryPool;
}

std::size_t TLSFAllocator::getMemoryPoolSize() const {
    return poolSize;
}

std::size_t TLSFAllocator::getMaxAvailableBlockSize() const {
    if (index.fliBitmap == 0) {
        return 0;
    }

    std::size_t maxSize = 0;

    // Scan all free lists
    for (int i = 0; i < FLI_SIZE; i++) {
        if (index.fliBitmap & (1U << i)) {
            for (int j = 0; j < SLI_SIZE; j++) {
                if (index.sliBitmaps[i] & (1U << j)) {
                    for (FreeBlock* b = index.freeLists[i][j]; b; b = b->nextFree) {
                        if (b->size > maxSize) {
                            maxSize = b->size;
                        }
                    }
                }
            }
        }
    }

    // Return available user space
    return (maxSize > sizeof(BlockHeader)) ? (maxSize - sizeof(BlockHeader)) : 0;
}
