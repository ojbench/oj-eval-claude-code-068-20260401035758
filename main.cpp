// main.cpp
// Test driver for TLSF allocator
#include "allocator.hpp"
#include <iostream>
#include <string>
#include <map>

int main() {
    std::ios_base::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::size_t poolSize;
    std::cin >> poolSize;

    TLSFAllocator allocator(poolSize);

    int numOperations;
    std::cin >> numOperations;

    std::map<std::string, void*> allocations;

    for (int i = 0; i < numOperations; i++) {
        std::string operation;
        std::cin >> operation;

        if (operation == "allocate") {
            std::string name;
            std::size_t size;
            std::cin >> name >> size;

            void* ptr = allocator.allocate(size);

            if (ptr) {
                allocations[name] = ptr;
                std::cout << "allocate " << name << " success" << std::endl;
            } else {
                std::cout << "allocate " << name << " fail" << std::endl;
            }
        } else if (operation == "deallocate") {
            std::string name;
            std::cin >> name;

            auto it = allocations.find(name);
            if (it != allocations.end()) {
                allocator.deallocate(it->second);
                allocations.erase(it);
                std::cout << "deallocate " << name << " success" << std::endl;
            } else {
                std::cout << "deallocate " << name << " fail" << std::endl;
            }
        } else if (operation == "max") {
            std::size_t maxSize = allocator.getMaxAvailableBlockSize();
            std::cout << "max " << maxSize << std::endl;
        } else if (operation == "pool_size") {
            std::size_t size = allocator.getMemoryPoolSize();
            std::cout << "pool_size " << size << std::endl;
        }
    }

    return 0;
}
// Test update
