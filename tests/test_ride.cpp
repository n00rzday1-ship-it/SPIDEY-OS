#include <cassert>
#include "../include/ride.h"
#include "../include/survey.h"
int main() {
 assert(SURVEY_CAP==120);
 assert(boundedRssi(-200)==-127);
 assert(boundedRssi(-42)==-42);
 assert(boundedRssi(12)==0);
 assert(distanceM(0,0,0,0)==0);
 assert(fabs(distanceM(0,0,0,1)-111194.9266)<1);
 assert(distanceM(0,179.9,0,-179.9)<23000);
 assert(validPosition(0,0,5,35));
 assert(validPosition(-90,180,35,35));
 assert(!validPosition(91,0,5,35));
 assert(!validPosition(0,181,5,35));
 assert(!validPosition(0,0,-1,35));
 assert(!validPosition(0,0,36,35));
 assert(!validPosition(NAN,0,5,35));
 assert(!validPosition(0,INFINITY,5,35));
 assert(freshFix(true,300,100,3500));
 assert(!freshFix(true,3600,100,3500));
 assert(!freshFix(false,300,100,3500));
 assert(freshFix(true,20,0xfffffff0U,3500));
 assert(plausibleStep(8,1,2));
 assert(!plausibleStep(1,1,2));
 assert(!plausibleStep(46,1,2));
 assert(!plausibleStep(20,20,2));
 assert(!plausibleStep(20,0,2));
}
