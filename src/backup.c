// A bounded, portable archive. Only the dashboard owner may import or export.
// No file names from the archive are used as restore destinations.
#include "backup.h"
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define MAGIC "netBlocker-backup/1\n"
#define MANIFEST_MAX (160u*1024u)
static FILE *scratch(const char *path) {
    unlink(path);
    int fd=open(path,O_RDWR|O_CREAT|O_EXCL,0600);
    if(fd<0) return NULL;
    FILE *f=fdopen(fd,"w+b");
    if(!f) {close(fd);unlink(path);}
    return f;
}
static FILE *manifest(void) {
    FILE *f=scratch(ROOT "/.backup-manifest");
    if(f) unlink(ROOT "/.backup-manifest");
    return f;
}
static FILE *input(const char *path) {
    struct stat s;
    if(lstat(path,&s) || !S_ISREG(s.st_mode)) return NULL;
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return NULL;
    FILE *f=fdopen(fd,"rb");
    if(!f) close(fd);
    return f;
}
static bool put32(FILE *f,uint32_t n) {
    unsigned char b[]={n>>24,n>>16,n>>8,n};
    return fwrite(b,1,4,f)==4;
}
static bool get32(FILE *f,uint32_t *n) {
    unsigned char b[4];
    if(fread(b,1,4,f)!=4) return false;
    *n=(uint32_t)b[0]<<24|(uint32_t)b[1]<<16|(uint32_t)b[2]<<8|b[3];
    return true;
}
static bool store(FILE *out,FILE *src,unsigned limit,uLong *crc) {
    if(fseek(src,0,SEEK_END)) return false;
    long n=ftell(src);
    if(n<=0 || n>(long)limit || fseek(src,0,SEEK_SET) || !put32(out,(uint32_t)n)) return false;
    unsigned char buf[8192];
    while(n) {
        size_t k=(size_t)n<sizeof buf?(size_t)n:sizeof buf;
        if(fread(buf,1,k,src)!=k || fwrite(buf,1,k,out)!=k) return false;
        *crc=crc32(*crc,buf,k);
        n-=(long)k;
    }
    return true;
}
static char *load(FILE *in,unsigned limit,uLong *crc,size_t *len) {
    uint32_t n;
    if(!get32(in,&n) || !n || n>limit) return NULL;
    char *data=malloc(n+1);
    if(!data) return NULL;
    if(fread(data,1,n,in)!=n || memchr(data,0,n) || data[n-1]!='\n') {free(data);return NULL;}
    *crc=crc32(*crc,(unsigned char *)data,n);
    data[n]=0;*len=n;
    return data;
}
bool backup_export(const Config *c,bool automatic) {
    FILE *out=scratch(BACKUP_PATH ".tmp");
    if(!out) return false;
    FILE *m=manifest();
    unsigned char opt=automatic;
    uLong crc=crc32(0,&opt,1);
    Config draft=*c;
    draft.manual=draft.expires=0;
    bool ok=m && fputs(MAGIC,out)>=0 && fputc(opt,out)!=EOF &&
        write_manifest(m,&draft,c->revision) && store(out,m,MANIFEST_MAX,&crc);
    if(m) fclose(m);
    for(unsigned i=0;ok && i<c->nl;i++) {
        char path[128];cache_path(path,c->lists[i].id);
        FILE *list=input(path);
        ok=list && store(out,list,MAX_BYTES,&crc);
        if(list) fclose(list);
    }
    ok=ok && put32(out,(uint32_t)crc) && !fflush(out) && !fsync(fileno(out));
    if(fclose(out)) ok=false;
    if(ok && !rename(BACKUP_PATH ".tmp",BACKUP_PATH)) return true;
    unlink(BACKUP_PATH ".tmp");
    return false;
}
static bool unpack(FILE *in,Config *next,Config *created,bool *automatic) {
    char magic[sizeof MAGIC];
    if(!fgets(magic,sizeof magic,in) || strcmp(magic,MAGIC)) return false;
    int flag=fgetc(in);
    if(flag!=0 && flag!=1) return false;
    unsigned char opt=(unsigned char)flag;
    uLong crc=crc32(0,&opt,1);
    size_t n;
    char *data=load(in,MANIFEST_MAX,&crc,&n);
    if(!data) return false;
    FILE *m=manifest();
    bool ok=m && fwrite(data,1,n,m)==n && !fseek(m,0,SEEK_SET) &&
        read_manifest(next,m) && !next->manual;
    if(m) fclose(m);
    free(data);
    if(!ok) return false;
    for(unsigned i=0;i<next->nl;i++) {
        List original=next->lists[i];
        if(!original.remote && (strchr(original.source,'/') || strchr(original.source,'\\'))) return false;
        data=load(in,MAX_BYTES,&crc,&n);
        if(!data) return false;
        unsigned skipped=0;
        ok=import_list(created,original.source,original.remote,data,-1,&skipped);
        free(data);
        if(!ok || skipped || created->lists[i].count!=original.count) return false;
        next->lists[i].id=created->lists[i].id;
    }
    uint32_t check;
    if(!get32(in,&check) || check!=crc || fgetc(in)!=EOF || ferror(in)) return false;
    *automatic=opt;
    return true;
}
bool backup_restore(Config *current,bool *automatic) {
    FILE *in=input(BACKUP_PATH);
    if(!in) return false;
    Config next,created={.revision=current->revision};
    bool opt=false;
    bool ok=unpack(in,&next,&created,&opt);
    fclose(in);
    if(ok) {
        next.revision=current->revision;
        ok=save_config(&next);
    }
    if(!ok) {prune_cache(&created,current);return false;}
    prune_cache(current,&next);
    *automatic=opt;
    *current=next;
    return true;
}
