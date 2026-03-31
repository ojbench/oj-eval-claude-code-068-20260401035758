// allocator.hpp
// TLSF (Two-Level Segregated Fit) memory allocator interface
#ifndef TLSF_ALLOCATOR_HPP
#define TLSF_ALLOCATOR_HPP

#include <cstddef>
#include <memory>
#include <cstdint>
#include <array>

class TLSFAllocator {
public:
    // Constructor and destructor
    explicit TLSFAllocator(std::size_t memoryPoolSize);
    ~TLSFAllocator();

    // Memory allocation and deallocation interface
    void* allocate(std::size_t size);
    void deallocate(void* ptr);

    // Get TLSF internal memory pool start address
    void* getMemoryPoolStart() const;

    // Get TLSF internal memory pool size
    std::size_t getMemoryPoolSize() const;

    // Get current maximum available contiguous block size
    std::size_t getMaxAvailableBlockSize() const;

    // Disable copy and move operations
    TLSFAllocator(const TLSFAllocator&) = delete;
    TLSFAllocator& operator=(const TLSFAllocator&) = delete;
    TLSFAllocator(TLSFAllocator&&) = delete;
    TLSFAllocator& operator=(TLSFAllocator&&) = delete;

private:
    void* memoryPool; // TLSF memory pool
    std::size_t poolSize; // Total size of memory pool

    // TLSF data structure definitions
    static constexpr int FLI_BITS = 5; // First Level Index bits
    static constexpr int SLI_BITS = 4; // Second Level Index bits
    static constexpr int FLI_SIZE = (1 << FLI_BITS); // 32 first-level indices
    static constexpr int SLI_SIZE = (1 << SLI_BITS); // 16 second-level indices

    // Memory pool is divided into blocks, each with a BlockHeader
    struct BlockHeader {
        void* data; // Pointer to data block address
        std::size_t size; // Block size (including header)
        bool isFree;      // Is free
        BlockHeader* prevPhysBlock; // Previous physical block
        BlockHeader* nextPhysBlock; // Next physical block
    };

    // Free block structure inherits from BlockHeader
    struct FreeBlock : BlockHeader {
        FreeBlock* prevFree; // Previous free block in free list
        FreeBlock* nextFree; // Next free block in free list
    };

    struct TLSFIndex {
        std::array<std::array<FreeBlock*, SLI_SIZE>, FLI_SIZE> freeLists; // Two-level index table
        std::uint32_t fliBitmap; // Records which First-Level has free blocks
        std::array<std::uint16_t, FLI_SIZE> sliBitmaps; // Records Second-Level free blocks
    };

    TLSFIndex index; // TLSF index structure

    // Initialize TLSF memory management structure
    void initializeMemoryPool(std::size_t size);

    // Internal operation interfaces
    void splitBlock(FreeBlock* block, std::size_t size); // Split block
    void mergeAdjacentFreeBlocks(FreeBlock* block); // Merge adjacent free blocks during deallocate
    FreeBlock* findSuitableBlock(std::size_t size); // Find suitable block
    void insertFreeBlock(FreeBlock* block); // Insert free block
    void removeFreeBlock(FreeBlock* block); // Remove free block

    // Calculate First-Level and Second-Level indices
    void mappingFunction(std::size_t size, int& fli, int& sli);
};

#endif // TLSF_ALLOCATOR_HPP
