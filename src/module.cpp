#include "engine/module.hpp"
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
namespace engine {
static void logPlugin(const char* message){if(message)std::cout<<"[plugin] "<<message<<'\n';}
static void unload(void* h){
#ifdef _WIN32
    FreeLibrary(static_cast<HMODULE>(h));
#else
    dlclose(h);
#endif
}
Module::~Module(){stop();}
void Module::load(const std::string& path){
    if(path.empty())return;
    if(handle_)throw std::runtime_error("Module already loaded");
#ifdef _WIN32
    handle_=LoadLibraryA(path.c_str());
    auto init=handle_?reinterpret_cast<EnginePluginInit>(GetProcAddress(static_cast<HMODULE>(handle_),"engine_plugin_init")):nullptr;
#else
    handle_=dlopen(path.c_str(),RTLD_NOW|RTLD_LOCAL);
    auto init=handle_?reinterpret_cast<EnginePluginInit>(dlsym(handle_,"engine_plugin_init")):nullptr;
#endif
    if(!handle_)throw std::runtime_error("Cannot load module: "+path);
    host_={ENGINE_PLUGIN_ABI,logPlugin};
    if(!init||!init(&host_,&plugin_)||plugin_.abi_version!=ENGINE_PLUGIN_ABI){
        unload(handle_);handle_=nullptr;plugin_={};
        throw std::runtime_error("Module ABI/init rejected: "+path);
    }
    std::cout<<"[core] Loaded module: "<<path<<'\n';
}
void Module::tick(uint64_t ticks,uint32_t players)const{if(handle_&&plugin_.on_tick)plugin_.on_tick(ticks,players);}
void Module::stop(){
    if(handle_){if(plugin_.on_stop)plugin_.on_stop();unload(handle_);handle_=nullptr;plugin_={};}
}
}
