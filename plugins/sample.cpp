#include "engine/plugin.h"
static const EngineHostV1* host_api=nullptr;
static void tick(uint64_t index,uint32_t players){
    (void)players;
    if(index==1)host_api->log("First tick received");
}
static void stop(){host_api->log("Sample plugin stopped");}
extern "C" ENGINE_PLUGIN_EXPORT int engine_plugin_init(const EngineHostV1* host,EnginePluginV1* plugin){
    if(!host||!plugin||host->abi_version!=ENGINE_PLUGIN_ABI||!host->log)return 0;
    host_api=host;
    *plugin={ENGINE_PLUGIN_ABI,tick,stop};
    host->log("Sample plugin initialized");
    return 1;
}
