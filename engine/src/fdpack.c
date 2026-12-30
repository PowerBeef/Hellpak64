/* FDP1 reader. All on-cartridge offsets and lengths are big endian. The
   decoded data preserves WAD bytes except for SG01 sight rows, retaining
   little-endian WAD numbers. No machine-word access to unaligned fields. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include "fdpack.h"
#include "fdsight.h"
#ifndef FDP_HOST
#include <dragonfs.h>
#endif

enum { BLOCK = 32768 };
static unsigned char src[BLOCK] __attribute__((aligned(16)));
static unsigned char tmp[BLOCK] __attribute__((aligned(16)));
/* The word tables are byte-swapped on big-endian machines. */
static uint32_t checktab[256], check0[256], check1[256], check2[256], check3[256];
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define LSB(x) __builtin_bswap32(x)
#else
#define LSB(x) (x)
#endif
static uint32_t file_bytes;
#ifdef FDP_HOST
const char *fdpack_host_path;
static FILE *in;
#else
static int handle=-1;
#endif

static uint32_t be32(const unsigned char *a) {
    return ((uint32_t)a[0]<<24)|((uint32_t)a[1]<<16)|((uint32_t)a[2]<<8)|a[3];
}

static uint32_t update_crc(uint32_t v, const unsigned char *p, size_t n) {
    /* Slicing by four reduces the dependency chain in each checked
       read. Whole words come straight from memory, so on the console the
       running value stays byte-swapped between them. */
    while (((uintptr_t)p&3) && n) {v=(v>>8)^checktab[(v^*p++)&255];n--;}
    if (n>=4) {
        const uint32_t *q=(const uint32_t *)p;
        uint32_t w=LSB(v);
        for (;n>=4;n-=4) {
            w^=*q++;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            w=check3[w>>24]^check2[(w>>16)&255]^check1[(w>>8)&255]^check0[w&255];
#else
            w=check3[w&255]^check2[(w>>8)&255]^check1[(w>>16)&255]^check0[w>>24];
#endif
        }
        p=(const unsigned char *)q;
        v=LSB(w);
    }
    while(n--) v=(v>>8)^checktab[(v^*p++)&255];
    return v;
}

static int fetch(unsigned off, void *target, unsigned n) {
    if (off>file_bytes || n>file_bytes-off) return -1;
#ifdef FDP_HOST
    return fseek(in,off,SEEK_SET) || fread(target,1,n,in)!=n ? -1:0;
#else
    return dfs_seek(handle,off,SEEK_SET)<0 || dfs_read(target,1,n,handle)!=(int)n ? -1:0;
#endif
}

/* Raw LZ4 blocks. A match may intentionally overlap its own output. */
static int expand(const uint8_t *s, unsigned count, uint8_t *d, unsigned max) {
    unsigned ip=0,op=0;
    while(ip<count) {
        unsigned token=s[ip++],lit=token>>4,b;
        if(lit==15) {
            do { if(ip==count)return -1; b=s[ip++];lit+=b; } while(b==255);
        }
        if(lit>count-ip || lit>max-op)return -1;
        if(lit) {
            /* Constant-width unaligned copies become pairs of MIPS
               loads/stores. The next token overwrites any extra bytes.
               Never speculate beyond the input or output allocation. */
            if (lit<=8 && count-ip>=8 && max-op>=8) memcpy(d+op,s+ip,8);
            else memcpy(d+op,s+ip,lit);
            ip+=lit;
            op+=lit;
        }
        if(ip==count)return op==max ? 0:-1;
        if(count-ip<2)return -1;
        unsigned back=s[ip]+256u*s[ip+1];ip+=2;
        if(!back || back>op)return -1;
        unsigned len=4u+(token&15);
        if(len==19) {
            do { if(ip==count)return -1; b=s[ip++];len+=b; } while(b==255);
        }
        if(len>max-op)return -1;
        if (back>=8 && len<=8 && max-op>=8) memcpy(d+op,d+op-back,8);
        else if(back>=len) memcpy(d+op,d+op-back,len);
        else if(back==1) memset(d+op,d[op-1],len);
        else for(unsigned j=0;j<len;j++) d[op+j]=d[op+j-back];
        op+=len;
    }
    return op==max ? 0:-1;
}
static int fd_inverse(uint8_t *dst, const uint8_t *p, size_t n, unsigned w, unsigned k) {
    if (!dst || !p || !n || !w || w > 30 || n>65536 || n%w || k>3) return -1;
    if (k<2) {memcpy(dst,p,n);return 0;}
    if (w&1) return -1;
    size_t rows=n/w;
    for (unsigned col=0;col<w;col+=2) {
        const uint8_t *lo=p+rows*col,*hi=lo+rows;
        uint16_t sum=0;
        for (size_t i=0;i<rows;++i) {
            uint16_t v=(uint16_t)(lo[i]|((unsigned)hi[i]<<8));
            if (k==3) {
                uint16_t d=(uint16_t)((v>>1) ^ (0u-(v&1u)));
                sum=(uint16_t)(sum+d); v=sum;
            }
            dst[w*i+col]=(uint8_t)v;
            dst[w*i+col+1]=(uint8_t)(v>>8);
        }
    }
    return 0;
}

/* Optional mode 5. src_size is actual size returned by the LZ4 block decoder,
 * not the original WAD byte count. Table entries are opaque eight-byte names. */
static int fd_names(uint8_t *dst,size_t n,const uint8_t *src,size_t src_size,unsigned w) {
    if (!dst || !src || !n || n>65536 || src_size>65536 || src_size<1 ||
          (w!=26 && w!=30) || n%w) return -1;
    const unsigned m=(w==30)?3:2;
    const size_t nr=n/w, head=1u+8u*src[0];
    if (!src[0] || head+(w-7u*m)*nr!=src_size) return -1;
    const uint8_t *planes=src+head;
    for (size_t i=0;i<nr;i++) {
        uint8_t *row=dst+i*w;
        for (unsigned j=0;j<4;j++) row[j]=planes[j*nr+i];
        for (unsigned j=4+8*m;j<w;j++) row[j]=planes[(j-8*m)*nr+i];
        for (unsigned j=0;j<m;j++) {
            unsigned idx=planes[(w-8*m+j)*nr+i];
            if (idx>=src[0])return -1;
            memcpy(row+4+j*8,src+1+idx*8,8);
        }
    }
    return 0;
}

/* Optional prefix layout for SSECTORS. Its first segment index is explicit.
 * The packer must verify the recurrence for every record before selecting it. */
static int fd_prefix(uint8_t *dst,size_t n,const uint8_t *p,size_t len) {
    if (!dst || !p || n==0 || n>32768 || n%4 || len<2 || len>32768)return -1;
    size_t rows=n/4, offset=2+(rows+1)/2;
    if (offset>len)return -1;
    unsigned q=p[0]+256u*p[1];
    for(size_t j=0;j<rows;j++) {
        unsigned m=(p[2+j/2]>>((j&1)*4))&15u;
        if(!m) {
            if(offset+2>len)return -1;
            m=p[offset]+256u*p[offset+1];offset+=2;
        }
        if(q>65535u)return -1;
        dst[4*j]=(uint8_t)m;dst[4*j+1]=(uint8_t)(m>>8);
        dst[4*j+2]=(uint8_t)q;dst[4*j+3]=(uint8_t)(q>>8);
        q+=m;
    }
    return offset==len?0:-1;
}

/* One directory is resident. Each reference has an 8-byte name, an offset
   to the first block and a decoded length. Duplicate content shares offsets. */
int fdpack_mount(int mode, lumpinfo_t **list) {
    if (!list || (unsigned)mode>=3) return -1;
#ifdef FDP_HOST
    if(in) fclose(in);
    in=fopen(fdpack_host_path,"rb");
    if(!in || fseek(in,0,SEEK_END))return -1;
    long len=ftell(in);
#else
    if(handle>=0) dfs_close(handle);
    handle=dfs_open("/games.fdp");
    if(handle<0)return -1;
    long len=dfs_size(handle);
#endif
    if(len<64 || len>63*1024*1024) return -1;
    file_bytes=(uint32_t)len;
    for(unsigned i=0;i<256;i++) {
        uint32_t v=i;
        for(int k=0;k<8;k++)v=(v>>1)^((0u-(v&1))&0xedb88320u);
        checktab[i]=v;
    }
    for (unsigned i=0; i<256; i++) {
        uint32_t v=checktab[i];
        check0[i]=LSB(v);
        v=(v>>8)^checktab[v&255]; check1[i]=LSB(v);
        v=(v>>8)^checktab[v&255]; check2[i]=LSB(v);
        v=(v>>8)^checktab[v&255]; check3[i]=LSB(v);
    }
    if(fetch(0,src,64) || memcmp(src,"FDP1",4) || be32(src+4)!=file_bytes ||
       be32(src+8)!=3 || ~update_crc(~0u,src+16,48)!=be32(src+12))return -1;
    int sg01 = memcmp(src+52,"SG01",4)==0;
    if ((!sg01 && be32(src+52)) || be32(src+56) || be32(src+60)) return -1;
    const uint8_t *mount=src+16+mode*12;
    unsigned pos=be32(mount),count=be32(mount+4),expected=be32(mount+8);
    if(pos<64 || !count || count>8192 || (pos&15) || pos>file_bytes || count*16>file_bytes-pos)return -1;
    lumpinfo_t *items=malloc(count*sizeof(*items));
    if(!items)return -1;
    uint32_t sum=~0u;
    for(unsigned i=0;i<count;) {
        unsigned nr=count-i;
        if(nr>BLOCK/16)nr=BLOCK/16;
        if(fetch(pos+i*16,src,nr*16))goto fail;
        sum=update_crc(sum,src,nr*16);
        for(unsigned j=0;j<nr;j++,i++) {
            const uint8_t *d=src+16*j;
            unsigned off=be32(d+8),n=be32(d+12);
            unsigned flags=off&15u, pos0=off&~15u;
            if(n>4*1024*1024 || (n && (pos0<64 || pos0>file_bytes-16)) || (!n && off)) goto fail;
            if (flags && (!sg01 || flags!=FD_SIGHT_TRI || memcmp(d,"REJECT\0\0",8))) goto fail;
            if (!memcmp(d,"REJECT\0\0",8)) {
                if (!i || memcmp(items[i-1].name,"SECTORS\0",8) ||
                    items[i-1].size%26 || !fd_sight_valid(items[i-1].size/26,n,flags)) goto fail;
            }
            memcpy(items[i].name,d,8);
            items[i].handle=-1;
            items[i].position=off;
            items[i].size=n;
        }
    }
    if(~sum!=expected)goto fail;
    *list=items;
    return (int)count;
fail:
    free(items);
    return -1;
}

/* The shared scratch buffers deliberately make this routine non-reentrant.
   It runs on the game thread. Audio callbacks only consume cached samples. */
int fdpack_read(const lumpinfo_t *entry, void *dest) {
    unsigned off=(unsigned)entry->position & ~FD_SIGHT_TRI, left=entry->size;
    uint8_t *out=dest;
    if(left && !out)return -1;
    while(left) {
        uint8_t h[16] __attribute__((aligned(16)));
        if(fetch(off,h,16))return -1;
        unsigned mode=h[0],w=h[1],mid=h[2]*256u+h[3],n=be32(h+4),m=be32(h+8);
        uint32_t crc=be32(h+12);
        if(!w || w>30 || !n || n>left || n>BLOCK || !m || m>BLOCK ||
           n%w || mid>BLOCK || (mode<=3 && mid))return -1;
        unsigned padded=(m+15)&~15u;
        if(fetch(off+16,src,padded))return -1;
        if(mode==0) {
            if(m!=n)return -1;
            memcpy(out,src,n);
        } else if(mode==1) {
            if(expand(src,m,out,n))return -1;
        } else if(mode==2 || mode==3) {
            if(expand(src,m,tmp,n) || fd_inverse(out,tmp,n,w,mode))return -1;
        } else if(mode==5) {
            if(expand(src,m,tmp,mid) || fd_names(out,n,tmp,mid,w))return -1;
        } else if(mode==6 && w==4) {
            if(expand(src,m,tmp,mid) || fd_prefix(out,n,tmp,mid))return -1;
        } else return -1;
        if(~update_crc(~0u,out,n)!=crc)return -1;
        off+=16+padded;
        left-=n;
        out+=n;
    }
    return 0;
}

#ifndef FDP_HOST
/* Shut the mixer down and discard the zone BEFORE unmounting. The zone's
   purgable blocks keep back pointers into the lumpcache array. */
void fdpack_unmount(void) {
    if(handle>=0) dfs_close(handle);
    handle=-1;
    file_bytes=0;
    free(lumpinfo);
    free(lumpcache);
    lumpinfo=NULL;
    lumpcache=NULL;
    numlumps=0;
}
#endif

#ifndef FDP_HOST
/* Called after mount on the main thread. Share the existing aligned input
   buffer and CRC table. The caller checks file offsets and destination size. */
int fdpack_page(int file, unsigned stored, unsigned char *dst, unsigned size, unsigned crc) {
    if (!dst || !stored || stored>size || size>BLOCK || (size&15)) return -1;
    unsigned bytes=(stored+15)&~15u;
    unsigned char *buf=stored==size ? dst : src;
    if (dfs_read(buf,1,bytes,file)!=(int)bytes) return -1;
    if (stored!=size && expand(buf,stored,dst,size)) return -1;
    return ~update_crc(~0u,dst,size)==crc ? 0 : -1;
}
#endif
