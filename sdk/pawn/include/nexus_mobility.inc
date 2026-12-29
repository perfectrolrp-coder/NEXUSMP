#if defined _nexus_mobility_included
    #endinput
#endif
#define _nexus_mobility_included
#include <engine_compat>
#define VEHICLE_PARAMS_UNSET (-1)
#define VEHICLE_PARAMS_OFF (0)
#define VEHICLE_PARAMS_ON (1)
native GetPlayerVehicleSeat(playerid);
native bool:NexusSetVehicleSeatCount(vehicleid,count);
native bool:SetVehicleVelocity(vehicleid,Float:x,Float:y,Float:z);
native bool:GetVehicleVelocity(vehicleid,&Float:x,&Float:y,&Float:z);
native bool:SetVehicleParamsEx(vehicleid,engine,lights,alarm,doors,bonnet,boot,objective);
native bool:GetVehicleParamsEx(vehicleid,&engine,&lights,&alarm,&doors,&bonnet,&boot,&objective);
native bool:SetVehicleNumberPlate(vehicleid,const numberplate[]);
native bool:GetVehicleNumberPlate(vehicleid,numberplate[],len=sizeof(numberplate));
native GetWeaponSlot(weaponid);
native bool:GetPlayerWeaponData(playerid,slot,&weapon,&ammo);
native bool:SetPlayerSpecialAction(playerid,actionid);
native GetPlayerSpecialAction(playerid);
