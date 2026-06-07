#pragma once
#include <string>
#include <vector>
#include <memory>
#include <cstdint>

#include <Poco/SharedMemory.h>

struct ShmHeader {
    uint32_t magic;
    uint32_t version;
    uint64_t data_in_offset;
    uint64_t data_in_size;
    uint64_t data_out_offset;
    uint64_t data_out_size;
    char     reserved[216];
};
static_assert(sizeof(ShmHeader) == 256);

struct ShmLayout {
    static constexpr size_t HEADER_SIZE  = 256;
    static constexpr size_t DATA_SIZE    = 8 * 1024 * 1024;
    static constexpr size_t TOTAL_SIZE   = HEADER_SIZE + 2 * DATA_SIZE;

    static size_t dataInOffset()  { return HEADER_SIZE; }
    static size_t dataInSize()    { return DATA_SIZE; }
    static size_t dataOutOffset() { return HEADER_SIZE + DATA_SIZE; }
    static size_t dataOutSize()   { return DATA_SIZE; }
};

class ShmChannel {
public:
    explicit ShmChannel(const std::string& filterName, bool create);
    ~ShmChannel();

    void writeInput(const std::vector<char>& data);
    std::vector<char> readOutput() const;

    void writeOutput(const std::vector<char>& data);
    std::vector<char> readInput() const;

    bool isValid() const;
    std::string name() const;

private:
    std::string shmName_;
    std::unique_ptr<Poco::SharedMemory> shm_;
    ShmHeader* header_ = nullptr;
    char* dataIn_ = nullptr;
    char* dataOut_ = nullptr;
};
