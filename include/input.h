// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stddef.h>
#include <string.h>
#include "ride.h"

// Pure validation functions shared by API and host tests.
inline bool boundedBody(size_t n,size_t maximum){return n>0&&n<=maximum;}
inline bool validFixInput(double lat,double lon,double acc,uint32_t age,double maximumAccuracy){
 return validPosition(lat,lon,acc,maximumAccuracy)&&age<=8000;
}
inline bool knownAction(const char* action){
 if(!action)return false;
 const char* const allowed[]={"reset_trip","timer_toggle","timer_reset","timer_mode","timer_duration","lap","theme","units","motion","scan_start","scan_stop","survey_start","survey_stop","reboot"};
 for(auto name:allowed)if(strcmp(name,action)==0)return true;
 return false;
}
