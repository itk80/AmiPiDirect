/* SPDX-License-Identifier: MPL-2.0
 * A signed edge links the exact installed bytes to a reviewed successor.
 * The signature covers the board family, size, source, destination and ID.
 * No disk addresses, executable commands or paths come from the file. */
#define FW_MANIFEST "RAM:DirectFW.bin"
static void fhexstr(char *dst,U8 *src,unsigned n){
    for(unsigned i=0;i<2*n;i++)dst[i]="0123456789abcdef"[(src[i/2]>>(i%2?0:4))&15];
    dst[2*n]=0;
}
static int frelease(struct bootfs *b,struct fw_target *t,char *sha,char *id,int verify){
    U8 msg[160];char from[65];
    if(!read_exact(FW_MANIFEST,msg,sizeof msg)||!mem_eq(msg,"APDFW001",8)||
       f32(msg+8)!=b->gen||!f32(msg+12)||f32(msg+12)>FMAX||
       !verify_ed25519(msg,96,msg+96))return 0;
    fhexstr(from,msg+16,32);fhexstr(sha,msg+48,32);fhexstr(id,msg+80,16);
    t->size=f32(msg+12);t->sha=sha;t->id=id;
    return verify||(fget(b,b->live,b->data)&&fdigest(b->data,fsize32(b->live),from));
}
