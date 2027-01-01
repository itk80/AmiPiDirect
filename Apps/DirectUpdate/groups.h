/* SPDX-License-Identifier: MPL-2.0 */
/* Wire slots in package.py order. Keep dependency sets atomic. */
#define ALL_SLOTS ((1u<<(COUNT-1))-1u)
#define BIT(i) (1u<<(i))
static const struct component {const char *name;unsigned slots;} groups[]={
    {"PiMon",BIT(0)|BIT(19)},
    {"PiNet",BIT(1)|BIT(20)},
    {"Graphics",BIT(2)|BIT(4)|BIT(15)},
    {"SoftComposite",BIT(3)},
    {"AmiPiPlay",BIT(5)|BIT(6)|BIT(13)|BIT(17)},
    {"AmiPiHDD",BIT(7)|BIT(12)},
    {"PiRamTest",BIT(8)|BIT(21)},
    {"PiBench",BIT(9)|BIT(18)},
    {"GuestBench",BIT(10)|BIT(16)},
    {"amigentd",BIT(11)|BIT(22)},
    {"AmiPiDocs",ALL_SLOTS & ~((1u<<12)-1)},
    {0,0}
};
static int allowed(unsigned slots){
    if(slots==ALL_SLOTS)return 1;
    for(const struct component *g=groups;g->name;g++)if(g->slots==slots)return 1;
    return 0;
}
