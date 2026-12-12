#include "../src/ModuleCommands.h"
#include <assert.h>
#include <string.h>
int main(void){
    const char *paths[]={"@executable_path/../../Tweaks","@loader_path"};
    for(int i=0;i<2;i++){
        uint8_t record[64]={0};
        unsigned length=12+((strlen(paths[i])+8)&~7u);
        record[8]=12;
        strcpy((char *)record+12,paths[i]);
        assert(length==(i==0?44:28));
        assert(LCUValidCommand(record,0x8000001cu,length,length));
        assert(!LCUValidCommand(record,0x8000001cu,length,length-1));
        assert(!LCUValidCommand(record,27,length,length));
        record[8]=4;
        assert(!LCUValidCommand(record,0x8000001cu,length,length));
        record[8]=12;
        memset(record+12,'x',length-12);
        assert(!LCUValidCommand(record,0x8000001cu,length,length));
    }
    return 0;
}
