#include "storage.h"
#include <errno.h>
#include <fcntl.h>
#include <openssl/evp.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

bool nb_dir(const char *path) {
    struct stat s;
    return !lstat(path,&s) && S_ISDIR(s.st_mode);
}
bool nb_absent(const char *path) {
    struct stat s;
    return lstat(path,&s) && errno==ENOENT;
}
bool nb_regular(const char *path,size_t limit,size_t *size) {
    struct stat s;
    if(lstat(path,&s) || !S_ISREG(s.st_mode) || s.st_size<0 || (uint64_t)s.st_size>limit) return false;
    *size=(size_t)s.st_size;
    return true;
}
bool nb_write(const char *path,const void *data,size_t size,mode_t mode) {
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,mode);
    if(fd<0) return false;
    const unsigned char *p=data;
    while(size) {
        ssize_t n=write(fd,p,size);
        if(n<0 && errno==EINTR) continue;
        if(n<=0) break;
        size-=(size_t)n;
        p+=n;
    }
    bool ok=!size && !fsync(fd);
    int failure=ok?0:errno;
    if(close(fd) && ok) {failure=errno;ok=false;}
    if(!ok) {unlink(path);errno=failure?failure:EIO;}
    return ok;
}
void nb_sync(const char *dir) {
    // Directory fsync is unavailable on some filesystems.
    int fd=open(dir,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if(fd>=0) {fsync(fd);close(fd);}
}
static FILE *reader(const char *path,size_t size) {
    size_t n;
    if(!nb_regular(path,size,&n) || n!=size) return NULL;
    int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if(fd<0) return NULL;
    FILE *f=fdopen(fd,"rb");
    if(!f) close(fd);
    return f;
}
bool nb_read(const char *path,void *data,size_t size) {
    FILE *f=reader(path,size);
    if(!f) return false;
    bool ok=fread(data,1,size,f)==size && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    return ok;
}
bool nb_matches(const char *path,size_t size,const unsigned char expected[32]) {
    FILE *f=reader(path,size);
    if(!f) return false;
    unsigned char buf[16384],digest[EVP_MAX_MD_SIZE];
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();
    bool ok=ctx && EVP_DigestInit_ex(ctx,EVP_sha256(),NULL)==1;
    while(ok && size) {
        size_t n=size>sizeof buf?sizeof buf:size;
        ok=fread(buf,1,n,f)==n && EVP_DigestUpdate(ctx,buf,n)==1;
        size-=n;
    }
    unsigned n=0;
    ok=ok && fgetc(f)==EOF && !ferror(f) && EVP_DigestFinal_ex(ctx,digest,&n)==1 &&
        n==32 && !memcmp(digest,expected,32);
    EVP_MD_CTX_free(ctx);
    fclose(f);
    return ok;
}

// Status files are independent of policy and title transactions. In
// particular, diagnostics must survive a filesystem that rejects fsync.
void nb_status_file(const char *path,const char *text) {
    char tmp[256];
    int n=snprintf(tmp,sizeof tmp,"%s.tmp",path);
    size_t ignored;
    if(n<=0 || (size_t)n>=sizeof tmp || !nb_dir(ROOT)) return;
    if(!nb_absent(path) && !nb_regular(path,SIZE_MAX,&ignored)) return;
    if(!nb_absent(tmp) && (!nb_regular(tmp,SIZE_MAX,&ignored) || unlink(tmp))) return;
    int fd=open(tmp,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW,0600);
    if(fd<0) return;
    size_t left=strlen(text);
    while(left) {
        ssize_t written=write(fd,text,left);
        if(written<0 && errno==EINTR) continue;
        if(written<=0) break;
        text+=written;
        left-=(size_t)written;
    }
    if(close(fd) || left || rename(tmp,path)) unlink(tmp);
}
