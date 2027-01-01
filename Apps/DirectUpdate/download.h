/* SPDX-License-Identifier: MPL-2.0 */
#include "https.h"
static int read_exact(const char *path,unsigned char *out,unsigned n){
    BPTR h=d->Open(d,path,MODE_OLDFILE);
    if(!h)return 0;
    unsigned char extra;
    int ok=d->Read(d,h,out,n)==(LONG)n && d->Read(d,h,&extra,1)==0;
    d->Close(d,h);
    return ok;
}
static int verify_ed25519(const unsigned char *msg,size_t n,const unsigned char *sig){
    unsigned char raw[32];
    if(!read_exact("SYS:DirectUpdate/Trusted.pub",raw,32)){
        say("Missing trusted Ed25519 public key.",NULL);return 0;
    }
    if(!IAmiSSL && !ssl_open(0))return 0;
    EVP_PKEY *key=IAmiSSL->EVP_PKEY_new_raw_public_key(IAmiSSL,EVP_PKEY_ED25519,NULL,raw,32);
    EVP_MD_CTX *ctx=IAmiSSL->EVP_MD_CTX_new(IAmiSSL);
    int ok=key && ctx && IAmiSSL->EVP_DigestVerifyInit(IAmiSSL,ctx,NULL,NULL,NULL,key)==1 &&
        IAmiSSL->EVP_DigestVerify(IAmiSSL,ctx,sig,64,msg,n)==1;
    if(ctx)IAmiSSL->EVP_MD_CTX_free(IAmiSSL,ctx);
    if(key)IAmiSSL->EVP_PKEY_free(IAmiSSL,key);
    return ok;
}
#include "package.h"
_Static_assert(sizeof(items)/sizeof(items[0])==COUNT+2,"update catalog mismatch");
/* Optional second installation from Install-AmiPiTools uses the same signed file. */
#define DESTINATIONS (COUNT+1)
#define PACKAGE "SYS:DirectUpdate/Candidate"
#define URL "https://github.com/itk80/AmiPiDirect/releases/latest/download/"
static int token(const char **arg,const char *name){
    const char *s=*arg;
    while(*s==' ')s++;
    while(*name)if(*s++!=*name++)return 0;
    if(*s&&*s!=' '&&*s!='\n'&&*s!='\r')return 0;
    while(*s==' ')s++;
    *arg=s;return 1;
}
static void asset(char *path,size_t cap,const struct component *g){
    add(path,cap,"DirectUpdate-v4");
    if(g)add(add(path,cap,"-"),cap,g->name);
    add(path,cap,".bin");
}
static unsigned char counters[SERIAL_SIZE];
static int catalog(const unsigned char *b,const unsigned char *seq){
    unsigned char old[SERIAL_SIZE];
    const struct item *serial=items+COUNT-1;
    int live_trial=exists(TRIAL)||exists(GOOD);
    const char *path=live_trial?serial->old:serial->live;
    unsigned len=read_exact(path,old,4)?4:SERIAL_SIZE;
    if(len!=4&&!read_exact(path,old,len))return 0;
    active=selection(b);
    if(!digest_ok(seq,4,b+36+36*(COUNT-1))||!advance(counters,old,len,active,seq))return 0;
    for(unsigned i=0;i<COUNT-1;i++)mem_copy(items[i].hash,b+36+36*i,32);
    mem_copy(items[COUNT].hash,items[0].hash,32);
    EACH {
        unsigned i=p-items;
        if(i==COUNT-1)continue;
        if(i==COUNT)i=0;
        if(word(old+(len==4?0:4*i))==word(seq)&&!valid(p,live_trial?p->old:p->live))return 0;
    }
    const unsigned char *ptr=counters;
    size_t size=SERIAL_SIZE;
    return !sha256_vector(1,&ptr,&size,items[COUNT-1].hash);
}
static int reload(void){
    unsigned char b[HEADER+4];
    return read_exact(PACKAGE,b,sizeof b)&&signed_header(b)&&catalog(b,b+HEADER);
}
static int write_new(const char *path,const unsigned char *p,size_t n){
    if(exists(path))return 0;
    BPTR f=d->Open(d,path,MODE_NEWFILE);
    if(!f)return 0;
    int ok=d->Write(d,f,(void*)p,n)==(LONG)n;
    return d->Close(d,f)&&ok;
}
static int receive_package(const unsigned char *b,size_t n,int install,const struct component *g){
    struct package pack;
    if(!unpack(b,n,&pack)||selection(b)!=(g?g->slots:ALL_SLOTS)){say("Invalid Direct package",NULL);return 0;}
    say("Release ",(const char*)b+8);
    if(!catalog(b,pack.data[COUNT-1])){
        say("Not a newer release. No changes.",NULL);return 0;
    }
    if(g&&g->slots&0xfffu){
        for(unsigned i=0;i<12;i++)if((active&BIT(i))&&!exists(items[i].live)){
            say("Component not installed: ",items[i].live);return 0;
        }
    }
    int same=1;
    EACH if(p!=items+COUNT-1 && !valid(p,p->live))same=0;
    if(same){say("Installed applications already match.",NULL);return 1;}
    if(!install){say("Files differ. FETCH stages the release for next boot.",NULL);return 1;}
    if(exists(READY)||exists(TRIAL)||exists(GOOD)||exists(BACK)||exists(DONE)){
        say("Finish or archive the previous transaction first.",NULL);return 0;
    }
    if(exists(PACKAGE))return 0;
    for(const struct item *p=items;p->live;p++)
        if((enabled(p)&&!exists(p->live))||exists(p->next)||exists(p->old)||exists(p->bad))return 0;
    unsigned char candidate[HEADER+4];
    mem_copy(candidate,b,HEADER);
    mem_copy(candidate+HEADER,pack.data[COUNT-1],4);
    pack.data[COUNT-1]=counters;
    pack.size[COUNT-1]=SERIAL_SIZE;
    unsigned i=0;
    for(;i<DESTINATIONS;i++){
        unsigned source=i==COUNT?0:i;
        if(!enabled(items+i))continue;
        if(!write_new(items[i].next,pack.data[source],pack.size[source])||!valid(items+i,items[i].next))return 0;
    }
    if(!write_new(PACKAGE,candidate,sizeof candidate)||!reload()||!stage())return 0;
    say("Staged. Restart when ready.",NULL);
    return 1;
}
static int online(int install,const struct component *g){
    char url[160]=URL;asset(url,sizeof url,g);
    size_t n=0;
    unsigned char *b=ssl_open(1)?fetch(url,&n,"application/octet-stream"):NULL;

    if(!b){say("No public stable package available or download failed.",NULL);return 0;}
    int ok=receive_package(b,n,install,g);
    e->FreeVec(e,b);
    return ok;
}
/* Offline transfer from the owner's authenticated desktop. Require the
 * independently verified digest, never a key or token on the guest. */
static int offline(const char *hex,const struct component *g){
    char path[80]="RAM:";asset(path,sizeof path,g);
    unsigned char expected[32];
    for(unsigned i=0;i<64;i++){
        unsigned c=(unsigned char)*hex++;
        if(c>='0'&&c<='9')c-='0';
        else if(c>='a'&&c<='f')c=c-'a'+10;
        else return 0;
        if(i&1)expected[i/2]|=c;else expected[i/2]=c<<4;
    }
    if(!match(hex,""))return 0;
    BPTR h=d->Open(d,path,MODE_OLDFILE);
    if(!h)return 0;
    unsigned char *data=alloc(LIMIT+1);
    LONG n=data?d->Read(d,h,data,LIMIT+1):0;
    d->Close(d,h);
    int ok=n>0&&n<=LIMIT&&digest_ok(data,n,expected)&&receive_package(data,n,1,g);
    if(data)e->FreeVec(e,data);
    return ok;
}
/* Explicitly retire an accepted/recovered trial. Preserve every file on
 * SYS:, including partially downloaded candidates. Never move a live file. */
static int archive(void){
    if(exists(READY)||exists(TRIAL)||exists(BACK))return 0;
    if(exists(GOOD)){
        if(!reload())return 0;
        EACH if(!valid(p,p->live))return 0;
    }
    char folder[64]="SYS:DirectUpdate/Backup";
    const size_t prefix=str_len(folder);
    for(unsigned i=1;i<=9999;i++){
        folder[prefix]=0;
        add_num(folder,sizeof folder,i);
        if(!exists(folder))break;
    }
    if(exists(folder))return 0;
    BPTR lock=d->CreateDir(d,folder);
    if(!lock)return 0;
    d->UnLock(d,lock);
    const char *names[DESTINATIONS*3+5]={0};
    unsigned k=0;
    EACH {names[k++]=p->old;names[k++]=p->bad;names[k++]=p->next;}
    names[k++]=GOOD;names[k++]=DONE;names[k++]=PACKAGE;
    names[k++]="SYS:DirectUpdate/Preparing";
    for(unsigned i=0;i<k;i++)if(exists(names[i])){
        char dest[128]="";
        add(add(dest,sizeof dest,folder),sizeof dest,names[i]+sizeof("SYS:DirectUpdate")-1);
        if(!move(names[i],dest))return 0;
    }
    say("Saved previous files in ",folder);
    return 1;
}
