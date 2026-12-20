#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <strings.h>

// Disk offsets in rezmgr2.cpp are unaligned even at the root.
namespace nolf {
// The DTX command field may fill all 128 bytes without a terminator.
inline int alphaRef(const char (&cmd)[128]){
    for(size_t i=0;i+9<sizeof(cmd) && cmd[i];++i){
        if(i && cmd[i-1]!=';' && cmd[i-1]!=' ' && cmd[i-1]!='\t')continue;
        if(strncasecmp(cmd+i,"AlphaRef",8))continue;
        size_t j=i+8;
        if(cmd[j]!=' ' && cmd[j]!='\t')continue;
        while(j<sizeof(cmd) && (cmd[j]==' ' || cmd[j]=='\t'))++j;
        int n=0;
        size_t start=j;
        while(j<sizeof(cmd) && cmd[j]>='0' && cmd[j]<='9'){
            n=10*n+(cmd[j++]-'0');
            if(n>255)return -1;
        }
        if(j>start && (j==sizeof(cmd) || !cmd[j] || cmd[j]==';' || cmd[j]==' ' || cmd[j]=='\t'))return n;
    }
    return -1;
}
inline uint32_t le(const uint8_t* p) {
    return p[0] | p[1]<<8 | p[2]<<16 | uint32_t(p[3])<<24;
}
struct Range { uint32_t pos, size; };
inline bool read(FILE* file, Range r, void* dst) {
    return !fseek(file,r.pos,SEEK_SET) && fread(dst,1,r.size,file)==r.size;
}
inline bool lookup(FILE* file, const char* path, Range& out) {
    uint8_t header[168];
    if (fseek(file,0,SEEK_END)) return false;
    long len = ftell(file);
    if (len < 168 || !read(file,{0,168},header) || header[0]!=13 ||
        header[63]!=10 || header[126]!=26 || le(header+127)!=1) return false;
    Range dir{le(header+131), le(header+135)};
    for (int depth=0; depth<32; ++depth) {
        if (dir.pos > len || dir.size > len-dir.pos || fseek(file,dir.pos,SEEK_SET)) return false;
        const char* slash = strpbrk(path,"/\\");
        const char* end = slash ? slash : strrchr(path,'.');
        if (!end || end==path) return false;
        uint32_t left = dir.size;
        bool found=false;
        while (left) {
            uint8_t rec[28];
            if (left<16 || fread(rec,1,16,file)!=16) return false;
            left-=16;
            uint32_t tag=le(rec);
            Range data{le(rec+4),le(rec+8)};
            if (tag>1 || data.pos>len || data.size>len-data.pos) return false;
            if (!tag) {
                if (left<12 || fread(rec+16,1,12,file)!=12) return false;
                left-=12;
            }
            char name[256];
            unsigned n=0;
            for (;;) {
                if (!left || n==sizeof name) return false;
                int c=fgetc(file);
                if (c==EOF) return false;
                --left;
                if (!c) break;
                name[n++]=char(c);
            }
            bool match=n==size_t(end-path) && !strncasecmp(path,name,n);
            if (tag) {
                if (match && slash) { dir=data; path=slash+1; found=true; break; }
                continue;
            }
            int ch;
            do {
                if (!left || (ch=fgetc(file))==EOF) return false;
                --left;
            } while (ch);
            uint32_t keys=le(rec+24);
            if (keys>left/4 || fseek(file,4*keys,SEEK_CUR)) return false;
            left-=4*keys;
            if (match && !slash) {
                char ext[5]={};
                uint32_t type=le(rec+20);
                for (int i=3;i>=0;--i) {ext[i]=char(type&255); type>>=8;}
                const char* first=ext;
                while (first<ext+4 && !*first) ++first;
                if (!strcasecmp(first,end+1)) {out=data; return true;}
            }
        }
        if (!found) return false;
    }
    return false;
}
struct Level { uint32_t width,height,offset,pitch; };
inline bool parse(const uint8_t* p, size_t size, Level levels[8]) {
    if (size<164 || le(p)!=0 || le(p+4)!=0xfffffffb) return false;
    unsigned w=le(p+8)&65535, h=le(p+8)>>16, count=le(p+12)&65535, format=p[26];
    if (!w || !h || w>2048 || h>2048 || !count || count>8 ||
        (format && (format<3 || format>6))) return false;
    unsigned offset=164;
    for (unsigned i=0;i<count;++i) {
        levels[i]={w,h,offset,format<4 ? 4*w : 0};
        offset+=format<4 ? w*h*4 : ((w+3)/4)*((h+3)/4)*(format==4?8:16);
        if (offset>size) return false;
        if (w>1) w/=2;
        if (h>1) h/=2;
    }
    return true;
}
}
