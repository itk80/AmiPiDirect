/* SPDX-License-Identifier: MPL-2.0 */
#include "link.h"
#include <assert.h>
int main(void){
    static struct Fifo q;
    for(unsigned i=0;i<32;i++){
        assert(!peek_frame(&q));
        for(unsigned j=0;j<64;j++){
            struct Frame *f=reserve_frame(&q);assert(f);
            f->data[1513]=j;
            commit_frame(&q,1514);
        }
        assert(!reserve_frame(&q));
        for(unsigned j=0;j<64;j++){
            struct Frame *f=peek_frame(&q);assert(f && frame_size(f)==1514 && f->data[1513]==j);
            release_frame(&q);
        }
    }
}
