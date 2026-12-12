#pragma once
#include <stdint.h>
// LC inserts 12-byte rpath_command + roundUp(pathLength + 1, 8).
// A pair of these commands is 8-byte aligned, even though each one is not.
static inline int LCUValidCommand(const uint8_t *p,uint32_t kind,uint32_t length,uint32_t remaining){
    if(length<8 || length>remaining)return 0;
    if(kind!=0x8000001cu)return length%8==0; // LC_RPATH
    if(length<16||length%4)return 0;
    uint32_t offset=p[8]|((uint32_t)p[9]<<8)|((uint32_t)p[10]<<16)|((uint32_t)p[11]<<24);
    if(offset<12||offset>=length)return 0;
    for(uint32_t i=offset;i<length;i++)if(!p[i])return i>offset;
    return 0;
}
