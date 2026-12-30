// SPDX-License-Identifier: GPL-2.0-or-later
// A pixel as the RDP makes it from a color of a palette and a brightness: every part
// is multiplied, then an ordered pattern of 4 x 4 pixels decides which way it is
// rounded. For the tests on a PC and the self checks. Never part of a delivered
// image.
static uint16_t tone_pixel(uint16_t color,int tone,int x,int y)
{
    static const uint8_t square[16]={0,6,1,7,4,2,5,3,3,5,2,4,7,1,6,0};
    const int turn=square[(y&3)<<2|(x&3)];
    unsigned out=color&1;
    for(int shift=1;shift<16;shift+=5){
        const int c=color>>shift&31;
        int v=((c<<3|c>>2)*tone+128)>>8;
        if((v&7)>turn)v=v>247?255:(v&0xf8)+8;
        out|=v>>3<<shift;
    }
    return out;
}
