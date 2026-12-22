#include "fg_state.h"
#include <stdio.h>
#include <time.h>

int fg_state_query(struct fg_state_response *state) {
    FILE *f=fopen("sample.txt","r");
    if(!f) return -1;
    unsigned delay=0;
    int count=fscanf(f,"%u %u %15s %u",&state->classification,&state->confidence,
                     state->titleid,&delay);
    fclose(f);
    if(count!=4 || delay>3000) return -1;
    if(delay) {
        struct timespec duration={delay/1000,(long)(delay%1000)*1000000};
        nanosleep(&duration,NULL);
    }
    return 0;
}
