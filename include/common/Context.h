#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstdint>

class Context {
public:
    Context() = default;

    void set(const std::string& key, const std::vector<char>& data);
    void set(const std::string& key, const std::string& data);

    bool has(const std::string& key) const;
    std::vector<char> getBlob(const std::string& key) const;
    std::string getString(const std::string& key) const;

    std::vector<std::string> keys() const;

    void setError(const std::string& node, const std::string& message);
    bool hasError(const std::string& node) const;
    std::string getError(const std::string& node) const;

    std::vector<char> serialize() const;
    static Context deserialize(const std::vector<char>& data);

    void merge(const Context& other);

private:
    std::map<std::string, std::vector<char>> data_;
    std::map<std::string, std::string> errors_;
    std::vector<std::string> trace_;

    template<typename T>
    static T readBE(const char* ptr);
    static void writeBE(char* ptr, uint32_t val);
};
