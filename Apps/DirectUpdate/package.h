/* SPDX-License-Identifier: MPL-2.0 */
#define COUNT 24u
#include "groups.h"
#define SIGNED_BYTES (32u+36u*COUNT)
#define HEADER (SIGNED_BYTES+64u)
#define LIMIT (32u<<20)
struct package { const unsigned char *data[COUNT]; size_t size[COUNT]; };
static unsigned word(const unsigned char *b){
    return (unsigned)b[0]<<24|(unsigned)b[1]<<16|b[2]<<8|b[3];
}
static int digest_ok(const unsigned char *p,size_t n,const unsigned char *expected){
    unsigned char hash[32];
    if(sha256_vector(1,&p,&n,hash))return 0;
    for(unsigned i=0;i<32;i++)if(hash[i]!=expected[i])return 0;
    return 1;
}
static unsigned selection(const unsigned char *b){
    unsigned mask=0;
    for(unsigned i=0;i<COUNT-1;i++){
        const unsigned char *p=b+32+36*i;
        if(word(p))mask|=BIT(i);
        else for(unsigned j=4;j<36;j++)if(p[j])return 0;
    }
    return mask;
}
#define SERIAL_SIZE (4*(COUNT-1))
/* Expand old single counters. Compare only selected slots. A common README may
 * already have the same release number after an independent docs update. */
static int advance(unsigned char *out,const unsigned char *old,size_t len,
                   unsigned slots,const unsigned char *seq){
    if((len!=4&&len!=SERIAL_SIZE)||!word(seq)||!allowed(slots))return 0;
    int newer=0;
    for(unsigned i=0;i<COUNT-1;i++){
        const unsigned char *p=old+(len==4?0:4*i);
        if(slots&BIT(i)){
            if(word(seq)<word(p))return 0;
            if(word(seq)>word(p))newer=1;
            p=seq;
        }
        for(unsigned j=0;j<4;j++)out[4*i+j]=p[j];
    }
    return newer;
}
static int signed_header(const unsigned char *b){
    for(unsigned i=0;i<8;i++)if(b[i]!="ADU4PPC4"[i])return 0;
    if(!b[8]||b[31])return 0;
    return allowed(selection(b)) && word(b+32+36*(COUNT-1))==4 && verify_ed25519(b,SIGNED_BYTES,b+SIGNED_BYTES);
}
static int unpack(const unsigned char *b,size_t n,struct package *out){
    if(n<HEADER||n>LIMIT||!signed_header(b))return 0;
    size_t pos=HEADER;
    for(unsigned i=0;i<COUNT;i++){
        const unsigned char *p=b+32+36*i;
        unsigned len=word(p);
        if(len>n-pos||(len&&!digest_ok(b+pos,len,p+4)))return 0;
        out->data[i]=b+pos;out->size[i]=len;pos+=len;
    }
    return pos==n && out->size[COUNT-1]==4 && word(out->data[COUNT-1])!=0;
}
