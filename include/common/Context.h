#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstring>
#include <cstdint>
#include <stdexcept>

class Context {
public:
    Context() = default;

    void set(const std::string& key, const std::vector<char>& data) {
        data_[key] = data;
    }

    void set(const std::string& key, const std::string& data) {
        data_[key] = std::vector<char>(data.begin(), data.end());
    }

    bool has(const std::string& key) const {
        return data_.find(key) != data_.end();
    }

    std::vector<char> getBlob(const std::string& key) const {
        auto it = data_.find(key);
        if (it == data_.end()) return {};
        return it->second;
    }

    std::string getString(const std::string& key) const {
        auto blob = getBlob(key);
        return std::string(blob.begin(), blob.end());
    }

    std::vector<std::string> keys() const {
        std::vector<std::string> result;
        for (const auto& [k, v] : data_) {
            (void)v;
            result.push_back(k);
        }
        return result;
    }

    void setError(const std::string& node, const std::string& message) {
        errors_[node] = message;
    }

    bool hasError(const std::string& node) const {
        return errors_.find(node) != errors_.end();
    }

    std::string getError(const std::string& node) const {
        auto it = errors_.find(node);
        if (it == errors_.end()) return "";
        return it->second;
    }

    std::vector<char> serialize() const {
        std::vector<char> buf;

        auto append32 = [&](uint32_t v) {
            char tmp[4];
            writeBE(tmp, v);
            buf.insert(buf.end(), tmp, tmp + 4);
        };
        auto appendStr = [&](const std::string& s) {
            append32(static_cast<uint32_t>(s.size()));
            buf.insert(buf.end(), s.begin(), s.end());
        };
        auto appendData = [&](const std::vector<char>& d) {
            append32(static_cast<uint32_t>(d.size()));
            buf.insert(buf.end(), d.begin(), d.end());
        };

        append32(static_cast<uint32_t>(data_.size()));
        for (const auto& [k, v] : data_) {
            appendStr(k);
            appendData(v);
        }

        append32(static_cast<uint32_t>(errors_.size()));
        for (const auto& [k, v] : errors_) {
            appendStr(k);
            appendStr(v);
        }

        return buf;
    }

    static Context deserialize(const std::vector<char>& data) {
        Context ctx;
        size_t pos = 0;

        auto read32 = [&]() -> uint32_t {
            if (pos + 4 > data.size()) throw std::runtime_error("Context deserialize: unexpected end");
            uint32_t v = readBE<uint32_t>(&data[pos]);
            pos += 4;
            return v;
        };
        auto readStr = [&]() -> std::string {
            uint32_t len = read32();
            if (pos + len > data.size()) throw std::runtime_error("Context deserialize: string overflow");
            std::string s(data.begin() + pos, data.begin() + pos + len);
            pos += len;
            return s;
        };
        auto readData = [&]() -> std::vector<char> {
            uint32_t len = read32();
            if (pos + len > data.size()) throw std::runtime_error("Context deserialize: data overflow");
            std::vector<char> v(data.begin() + pos, data.begin() + pos + len);
            pos += len;
            return v;
        };

        uint32_t keyCount = read32();
        for (uint32_t i = 0; i < keyCount; i++) {
            std::string k = readStr();
            ctx.data_[k] = readData();
        }

        uint32_t errCount = read32();
        for (uint32_t i = 0; i < errCount; i++) {
            std::string k = readStr();
            std::string v = readStr();
            ctx.errors_[k] = v;
        }

        return ctx;
    }

    void merge(const Context& other) {
        for (const auto& [k, v] : other.data_) {
            data_[k] = v;
        }
        for (const auto& [k, v] : other.errors_) {
            errors_[k] = v;
        }
        if (!other.trace_.empty()) {
            trace_.insert(trace_.end(), other.trace_.begin(), other.trace_.end());
        }
    }

private:
    std::map<std::string, std::vector<char>> data_;
    std::map<std::string, std::string> errors_;
    std::vector<std::string> trace_;

    template<typename T>
    static T readBE(const char* ptr) {
        T val = 0;
        for (size_t i = 0; i < sizeof(T); i++) {
            val = (val << 8) | static_cast<uint8_t>(ptr[i]);
        }
        return val;
    }

    static void writeBE(char* ptr, uint32_t val) {
        for (int i = 3; i >= 0; i--) {
            ptr[i] = static_cast<char>(val & 0xFF);
            val >>= 8;
        }
    }
};
