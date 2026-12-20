#include "stream.hpp"
#include <new>
bool read_resource(FILE* file, nolf::Range range, void* dst) {
    ILTStream* stream=new(std::nothrow) nolf::EntryStream(file,range);
    if (!stream) return false;
    bool ok=stream->Read(dst,range.size)==LT_OK;
    stream->Release();
    return ok;
}
