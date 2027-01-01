/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>
extern int sha256_vector(size_t,const unsigned char **,const size_t *,unsigned char *);
#include <openssl/pem.h>
static EVP_PKEY *key;
static int verify_ed25519(const unsigned char *b,size_t n,const unsigned char *sig){
    EVP_MD_CTX *ctx=EVP_MD_CTX_new();
    assert(ctx && EVP_DigestVerifyInit(ctx,NULL,NULL,NULL,key)==1);
    int ok=EVP_DigestVerify(ctx,sig,64,b,n)==1;
    EVP_MD_CTX_free(ctx);
    return ok;
}
#include "package.h"
static unsigned char data[LIMIT+1];
int main(int argc,char **argv){
    assert(argc==3||argc==4);
    unsigned char zero[4]={0},one[4]={0,0,0,1},two[4]={0,0,0,2};
    unsigned char a[SERIAL_SIZE],b[SERIAL_SIZE];
    assert(advance(a,zero,4,groups[0].slots,two));
    assert(!advance(b,a,sizeof a,groups[0].slots,one));
    assert(!advance(b,a,sizeof a,groups[0].slots,two));
    assert(!advance(b,a,sizeof a,ALL_SLOTS,one));
    assert(!advance(b,a,sizeof a,BIT(2),two));
    assert(advance(b,a,sizeof a,groups[1].slots,two));
    assert(word(b)==2 && word(b+4)==2 && !word(b+8));
    assert(advance(a,b,sizeof b,ALL_SLOTS,two));
    assert(!advance(b,a,sizeof a,ALL_SLOTS,two));
    FILE *pub=fopen(argv[2],"rb");assert(pub);
    key=PEM_read_PUBKEY(pub,NULL,NULL,NULL);fclose(pub);
    assert(key && EVP_PKEY_is_a(key,"ED25519"));
    FILE *f=fopen(argv[1],"rb");assert(f);
    size_t n=fread(data,1,sizeof data,f);fclose(f);
    struct package p;
    assert(unpack(data,n,&p));
    unsigned mask=ALL_SLOTS;
    if(argc==4){
        mask=0;
        for(const struct component *g=groups;g->name;g++)
            if(!strcmp(argv[3],g->name))mask=g->slots;
    }
    assert(mask && mask==selection(data));
    unsigned bodies=0;
    assert(!unpack(data,n-1,&p)&&!unpack(data,n+1,&p));
    for(unsigned i=0;i<HEADER;i++){
        data[i]^=1;assert(!unpack(data,n,&p));data[i]^=1;
    }
    for(unsigned i=0;i<COUNT;i++){

        if(!p.size[i])continue;
        bodies++;
        size_t at=p.data[i]-data;
        data[at]^=1;assert(!unpack(data,n,&p));data[at]^=1;
    }
    EVP_PKEY_free(key);
    key=EVP_PKEY_Q_keygen(NULL,NULL,"ED25519");
    assert(key && !unpack(data,n,&p));
    EVP_PKEY_free(key);
    printf("PASS Ed25519, wrong key, %u header and %u body mutations, length\n",HEADER,bodies);
}
