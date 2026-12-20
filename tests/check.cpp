#include "resources.hpp"
#include <cassert>
#include <vector>
int main(int argc, char** argv) {
    for(int i=1;i<argc;++i) {
        FILE* f=fopen(argv[i],"rb");
        assert(f);
        nolf::Range r{};
        if(strstr(argv[i],".REZ")) {
            bool ok=nolf::lookup(f,"menu\\Sprtex/MainMenu1.dtx",r);
            assert(ok==!strstr(argv[i],"bad"));
            if(!ok){fclose(f);continue;}
            nolf::Range missing{};
            assert(!nolf::lookup(f,"MENU/SPRTEX/MAINMENU1.WAV",missing));
        } else {
            assert(!fseek(f,0,SEEK_END));
            r.size=ftell(f);
        }
        assert(r.size>164 && r.size<24*1024*1024);
        std::vector<uint8_t> buf(r.size);
        assert(nolf::read(f,r,buf.data()));
        nolf::Level levels[8];
        assert(nolf::parse(buf.data(),r.size,levels));
        assert(!nolf::parse(buf.data(),r.size-1,levels));
        buf[12]=9;
        assert(!nolf::parse(buf.data(),r.size,levels));
        printf("%s %ux%u format %d\n",argv[i],levels[0].width,levels[0].height,buf[26]);
        fclose(f);
    }
}
