#ifndef ENGINE_PLUGIN_H
#define ENGINE_PLUGIN_H
#include <stdint.h>
#ifdef _WIN32
#define ENGINE_PLUGIN_EXPORT __declspec(dllexport)
#else
#define ENGINE_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
#define ENGINE_PLUGIN_ABI 1u
typedef struct EngineHostV1 {
    uint32_t abi_version;
    void (*log)(const char* message);
} EngineHostV1;
typedef struct EnginePluginV1 {
    uint32_t abi_version;
    void (*on_tick)(uint64_t tick, uint32_t players);
    void (*on_stop)(void);
} EnginePluginV1;
typedef int (*EnginePluginInit)(const EngineHostV1* host, EnginePluginV1* plugin);
#ifdef __cplusplus
}
#endif
#endif
