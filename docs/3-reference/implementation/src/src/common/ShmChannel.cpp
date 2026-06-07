#include "common/ShmChannel.h"
#include <stdexcept>
#include <cstring>

static constexpr uint32_t SHM_MAGIC   = 0x504C5547;
static constexpr uint32_t SHM_VERSION = 1;

ShmChannel::ShmChannel(const std::string& filterName, bool create)
    : shmName_("/plugin_" + filterName + "_shm") {

    try {
        if (create) {
            shm_ = std::make_unique<Poco::SharedMemory>(
                shmName_, ShmLayout::TOTAL_SIZE,
                Poco::SharedMemory::AM_READ | Poco::SharedMemory::AM_WRITE,
                nullptr, true
            );
        } else {
            shm_ = std::make_unique<Poco::SharedMemory>(
                shmName_, ShmLayout::TOTAL_SIZE,
                Poco::SharedMemory::AM_READ | Poco::SharedMemory::AM_WRITE,
                nullptr, false
            );
        }
    } catch (const Poco::Exception& e) {
        throw std::runtime_error("ShmChannel " + shmName_ + ": " + e.what());
    }

    void* addr = shm_->begin();
    if (!addr) {
        throw std::runtime_error("ShmChannel " + shmName_ + ": null address");
    }

    if (create) {
        memset(addr, 0, ShmLayout::TOTAL_SIZE);
        header_ = reinterpret_cast<ShmHeader*>(addr);
        header_->magic = SHM_MAGIC;
        header_->version = SHM_VERSION;
        header_->data_in_offset = ShmLayout::dataInOffset();
        header_->data_in_size = 0;
        header_->data_out_offset = ShmLayout::dataOutOffset();
        header_->data_out_size = 0;
    } else {
        header_ = reinterpret_cast<ShmHeader*>(addr);
        if (header_->magic != SHM_MAGIC) {
            throw std::runtime_error("ShmChannel " + shmName_ + ": bad magic");
        }
    }

    dataIn_ = static_cast<char*>(addr) + header_->data_in_offset;
    dataOut_ = static_cast<char*>(addr) + header_->data_out_offset;
}

ShmChannel::~ShmChannel() = default;

void ShmChannel::writeInput(const std::vector<char>& data) {
    if (data.size() > ShmLayout::DATA_SIZE) {
        throw std::runtime_error("ShmChannel writeInput overflow: " +
            std::to_string(data.size()) + " > " + std::to_string(ShmLayout::DATA_SIZE));
    }
    memcpy(dataIn_, data.data(), data.size());
    header_->data_in_size = data.size();
}

std::vector<char> ShmChannel::readOutput() const {
    size_t sz = header_->data_out_size;
    return std::vector<char>(dataOut_, dataOut_ + sz);
}

void ShmChannel::writeOutput(const std::vector<char>& data) {
    if (data.size() > ShmLayout::DATA_SIZE) {
        throw std::runtime_error("ShmChannel writeOutput overflow: " +
            std::to_string(data.size()) + " > " + std::to_string(ShmLayout::DATA_SIZE));
    }
    memcpy(dataOut_, data.data(), data.size());
    header_->data_out_size = data.size();
}

std::vector<char> ShmChannel::readInput() const {
    size_t sz = header_->data_in_size;
    return std::vector<char>(dataIn_, dataIn_ + sz);
}

bool ShmChannel::isValid() const {
    return header_ != nullptr && header_->magic == SHM_MAGIC;
}

std::string ShmChannel::name() const {
    return shmName_;
}
