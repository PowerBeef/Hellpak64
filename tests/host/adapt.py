# The bank tables are big-endian, a PC is not. The test drives the game itself.
def edit(path,*pairs):
    s=open(path).read()
    for a,b in pairs:
        assert s.count(a)==1,(path,a)
        s=s.replace(a,b)
    open(path,'w').write(s)
edit('src/fdfront.c',('void fd_loop(void){','void fd_loop_game(void){'))
s=open('src/fdindex.c').read()
a='       crc32_bytes((byte*)body,bytes)!=u32(d+12))I_Error("%s: corrupt directory");\n'
for name in('FDW2','FDW3'):s=s.replace(a%name,a%name+'    for(unsigned i=0;i<bytes/2;i++)body[i]=__builtin_bswap16(body[i]);\n')
assert '__builtin_bswap16(body[i])' in s
open('src/fdindex.c','w').write(s)
edit('src/fdindex.c',('       crc32_bytes((byte*)body,bytes)!=u32(d+8))I_Error("FDS1: corrupt directory");\n','       crc32_bytes((byte*)body,bytes)!=u32(d+8))I_Error("FDS1: corrupt directory");\n    for(unsigned i=0;i<picture_count;i++)body[i].place=__builtin_bswap32(body[i].place);\n'))
