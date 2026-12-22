// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include <string.h>
#include "ride.h"

// Pure validation functions shared by live API and local self-test.
inline bool boundedBody(size_t n,size_t maximum){return n>0&&n<=maximum;}
inline bool validFixInput(double lat,double lon,double acc,uint32_t age,double maximumAccuracy){
 return validPosition(lat,lon,acc,maximumAccuracy)&&age<=8000;
}
inline bool knownAction(const char* action){
 if(!action)return false;
 const char* const allowed[]={"reset_trip","timer_toggle","timer_reset","timer_mode","timer_duration","lap","theme","units","motion","scan_start","scan_stop","survey_start","survey_stop","reboot","lab_mode","lab_selftest"};
 for(auto name:allowed)if(strcmp(name,action)==0)return true;
 return false;
}
constexpr unsigned LAB_TEST_COUNT=6;
inline bool labBodyBounds(){return boundedBody(1,1024)&&boundedBody(1024,1024)&&!boundedBody(0,1024)&&!boundedBody(1025,1024);}
inline bool labPositionBounds(){return validFixInput(12,77,4,0,100)&&!validFixInput(91,77,4,0,100)&&!validFixInput(12,181,4,0,100)&&!validFixInput(12,77,-1,0,100);}
inline bool labStaleFix(){return validFixInput(12,77,4,8000,100)&&!validFixInput(12,77,4,8001,100);}
inline bool labReplay(){return newFixStamp(100,101,true)&&!newFixStamp(100,100,true)&&!newFixStamp(100,99,true);}
inline bool labActionList(){return knownAction("timer_reset")&&knownAction("lab_mode")&&!knownAction("")&&!knownAction("unrecognized")&&!knownAction(nullptr);}
