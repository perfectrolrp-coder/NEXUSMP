#pragma once
#include <memory>
#include <optional>
#include <string>
namespace engine {
class Storage {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    Storage();
    ~Storage();
    Storage(const Storage&)=delete;
    Storage& operator=(const Storage&)=delete;
    void open(const std::string& path,const std::string& library);
    bool enabled()const{return bool(impl_);}
    bool set(const std::string& key,const std::string& value);
    std::optional<std::string> get(const std::string& key);
    bool erase(const std::string& key);
};
}
