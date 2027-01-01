#include "platform.h"
#include <stdio.h>

void platform_notice(const char *text) {
    FILE *f=fopen("profile-notices.txt","a");
    if(f) {fprintf(f,"%s\n",text);fclose(f);}
}
