#pragma once
#include "engine/network.hpp"
#include "engine/events.hpp"
#include "engine/entities.hpp"
#include "engine/streamer.hpp"
#include "engine/timers.hpp"
#include "engine/gameplay.hpp"
#include "engine/storage.hpp"
#include "engine/physics.hpp"
#include <chrono>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
namespace engine {
struct Player {
    unsigned id=0;
    std::string name, token;
    Position position;
    MotionInput motion{};
    Clock::time_point seen;
    Dimension dimension{};
    unsigned vehicleId=0;
    bool legacySpawned=false;
    int vehicleSeat=-1;
    Gameplay game{};
    unsigned joinLatencyMs=0,dynamicCheckpoint=0;
    Clock::time_point nextPickup{};
    std::uint64_t generation=0,dimensionRevision=0;
    std::optional<Clock::time_point> lastSceneCapture;
};
class World {
public:
    explicit World(unsigned capacity,unsigned streamDistance=300,unsigned chatRadius=20,bool chatAutoBroadcast=true,bool rpChatCommands=true,PhysicsSettings physics={})
        :capacity_(capacity),streamDistance_(streamDistance),chatRadius_(chatRadius),chatAutoBroadcast_(chatAutoBroadcast),rpChatCommands_(rpChatCommands),physics_(std::move(physics)),dynamic_(physics_.enabled?65535u:20000u),playersById_(capacity,nullptr){}
    using Listener=std::function<void(const PlayerEvent&)>;
    void setListener(Listener listener){listener_=std::move(listener);}
    using SpawnRequestListener=std::function<bool(unsigned)>;
    void setSpawnRequestListener(SpawnRequestListener listener){spawnRequestListener_=std::move(listener);}
    using LegacyChatListener=std::function<bool(const PlayerEvent&)>;
    void setLegacyChatListener(LegacyChatListener listener){legacyChatListener_=std::move(listener);}
    bool legacyChat(unsigned id,std::uint64_t generation,const std::string& text,bool isCommand);
    // Default RP text distribution. Explicit script messages are unaffected.
    void broadcastLocalChat(unsigned id,const std::string& text);
    bool approveLegacySpawn(unsigned id,std::uint64_t generation);
    bool completeLegacySpawn(unsigned id,std::uint64_t generation);
    Player* get(Peer peer);
    Player* getById(unsigned id);
    const Player* getById(unsigned id) const;
    Player* join(Peer peer,const std::string& name,const std::string& token,Clock::time_point now);
    bool nameInUse(const std::string& name) const;
    bool leave(Peer peer,const std::string& reason="quit");
    void expire(Clock::time_point now,unsigned timeout);
    void disconnectAll();
    bool setPosition(unsigned id,Position p,bool notify=false);
    bool setHealth(unsigned id,float value);
    bool setArmour(unsigned id,float value);
    bool setAngle(unsigned id,float value);
    bool setSkin(unsigned id,unsigned value);
    bool setColor(unsigned id,unsigned value);
    bool setScore(unsigned id,int value);
    bool giveMoney(unsigned id,int amount);
    bool resetMoney(unsigned id);
    bool setControllable(unsigned id,bool value);
    bool setSpawn(unsigned id,unsigned skin,Position pos,float angle);
    bool spawn(unsigned id,bool notify=false);
    bool giveWeapon(unsigned id,unsigned weapon,unsigned ammo);
    bool selectWeapon(unsigned id,unsigned weapon);
    bool resetWeapons(unsigned id);
    bool damage(unsigned victim,unsigned attacker,float amount,bool notify);
    bool attack(unsigned attacker,unsigned victim,Clock::time_point now);
    bool command(unsigned id,const std::string& command);
    bool message(unsigned id,const std::string& text,std::optional<unsigned> color={});
    bool showLegacyDialog(unsigned id,int dialog,unsigned style,const std::string& title,const std::string& body,const std::string& button1,const std::string& button2);
    bool legacyDialogResponse(unsigned id,unsigned serial,unsigned response,int listitem,const std::string& text);
    std::string legacyDialogPage(unsigned id,unsigned offset);
    std::string textdrawPage(unsigned id,unsigned cursor);
    unsigned createTextdraw(unsigned id,float x,float y,const std::string& text);
    bool showDialog(unsigned id,unsigned dialog,const std::string& title,const std::string& body);
    bool dialogResponse(unsigned id,unsigned serial,unsigned response,const std::string& text);
    bool setHud(unsigned id,unsigned item,float x,float y,const std::string& text);
    bool removeHud(unsigned id,unsigned item);
    std::string profile(unsigned id);
    std::string loadout(unsigned id);
    std::string visibleProfile(unsigned viewer,unsigned id);
    std::string ui(unsigned id,unsigned cursor,unsigned after);
    Storage& storage(){return storage_;}
    bool text(unsigned id,const std::string& message);
    EntityStore& entities(){return entities_;}
    const EntityStore& entities()const{return entities_;}
    bool setPlayerWorld(unsigned id,unsigned value);
    bool setPlayerInterior(unsigned id,unsigned value);
    bool setVehicleWorld(unsigned id,unsigned value);
    bool setVehicleInterior(unsigned id,unsigned value);
    bool setObjectWorld(unsigned id,unsigned value);
    bool setObjectInterior(unsigned id,unsigned value);
    bool destroyVehicle(unsigned id);
    bool respawnVehicle(unsigned id);
    void tickVehicles(Clock::time_point now);
    void tickPhysics(Clock::time_point now,float dt);
    bool physicsEnabled()const{return physics_.enabled;}
    float physicsFloor()const{return physics_.floorZ;}
    bool acceptMotion(unsigned id,int x,int y,unsigned jump,Clock::time_point now);
    std::string motionSnapshot(unsigned id)const;
    void tickStreamer();
    void tickLegacyCheckpoints();
    bool setCheckpoint(unsigned id,Position position,float radius);
    bool disableCheckpoint(unsigned id);
    bool insideCheckpoint(unsigned id);
    bool setMapIcon(unsigned id,unsigned slot,MapIcon icon);
    bool removeMapIcon(unsigned id,unsigned slot);
    bool gameText(unsigned id,const std::string& text,unsigned duration,unsigned style);
    bool gameTextAll(const std::string& text,unsigned duration,unsigned style);
    std::string checkpointPage(unsigned id);
    std::string mapIconPage(unsigned id,unsigned cursor);
    std::string gameTextPage(unsigned id,Clock::time_point now);
    bool collectDynamicPickup(unsigned id,unsigned item,Clock::time_point now);
    DynamicStore& dynamic(){return dynamic_;}
    const DynamicStore& dynamic() const{return dynamic_;}
    bool setVehiclePosition(unsigned id,Position position);
    bool setObjectPosition(unsigned id,Position position);
    bool enterVehicle(unsigned player,unsigned vehicle,bool fromClient,unsigned seat=0);
    bool setVehicleSeats(unsigned id,unsigned count);
    bool setVehicleVelocity(unsigned id,Position velocity);
    std::string vehicleDetail(unsigned viewer,unsigned id);
    std::string playerExtra(unsigned viewer,unsigned id);
    bool setVehicleParams(unsigned id,const std::array<int,7>& params);
    bool setVehiclePlate(unsigned id,const std::string& plate);
    bool getWeaponData(unsigned player,unsigned slot,unsigned& weapon,unsigned& ammo);
    bool setSpecialAction(unsigned id,unsigned action);
    void ejectVehicle(unsigned id);
    bool exitVehicle(unsigned player,bool notify=false);
    std::string view(unsigned player,unsigned cursor) const;
    unsigned count() const {return static_cast<unsigned>(players_.size());}
    unsigned capacity() const {return capacity_;}
    unsigned streamDistance() const {return streamDistance_;}
    const auto& players() const {return players_;}
private:
    void emit(PlayerEvent event){if(listener_)listener_(event);}
    unsigned capacity_,streamDistance_,chatRadius_;
    bool chatAutoBroadcast_,rpChatCommands_;
    PhysicsSettings physics_;
    std::uint64_t motionTick_=0;
    enum class ChatMode { Normal, Whisper, Shout, Action, Description };
    bool dispatchChat(unsigned id,const std::string& text,ChatMode mode);
    void distributeChat(unsigned id,const std::string& text,ChatMode mode);
    bool roleplayCommand(unsigned id,const std::string& command);
    std::uint64_t nextPlayerGeneration_=1;
    EntityStore entities_;
    DynamicStore dynamic_;
    Storage storage_;
    std::unordered_map<Peer,Player,PeerHash> players_;
    // unordered_map references remain valid across rehash; clear the slot
    // before erasing its owning node. World is noncopyable via Storage.
    std::vector<Player*> playersById_;
    Listener listener_;
    SpawnRequestListener spawnRequestListener_;
    LegacyChatListener legacyChatListener_;
};
}
