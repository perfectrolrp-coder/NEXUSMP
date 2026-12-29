#pragma once
#include "engine/plugin.h"
#include <string>
namespace engine {
class Module {
public:
    Module()=default;
    ~Module();
    Module(const Module&)=delete;
    Module& operator=(const Module&)=delete;
    void load(const std::string& path);
    void tick(uint64_t tick,uint32_t players) const;
    void stop();
private:
    void* handle_=nullptr;
    EnginePluginV1 plugin_{};
    EngineHostV1 host_{};
};
}
