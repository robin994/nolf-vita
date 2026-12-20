#pragma once
#include "resources.hpp"
#include "ltcodes.h"
#include "basestream.h"

namespace nolf {
// The caller owns the archive. Every read seeks relative to this entry.
class EntryStream final : public CBaseStream {
    FILE* file;
    Range range;
    unsigned long cursor = 0;
    LTRESULT status = LT_OK;
public:
    EntryStream(FILE* source, Range entry) : file(source), range(entry) {}
    void Release() override { delete this; }
    LTRESULT Read(void* dst, unsigned long bytes) override {
        if (bytes > range.size-cursor || (bytes && !read(file,
              {uint32_t(range.pos+cursor),uint32_t(bytes)},dst))) {
            if (bytes) memset(dst,0,bytes);
            return status=LT_ERROR;
        }
        cursor+=bytes;
        return LT_OK;
    }
    LTRESULT SeekTo(unsigned long offset) override {
        if (offset>range.size) return status=LT_ERROR;
        cursor=offset;
        return LT_OK;
    }
    LTRESULT GetPos(unsigned long* pos) override { *pos=cursor; return LT_OK; }
    LTRESULT GetLen(unsigned long* len) override { *len=range.size; return LT_OK; }
    LTRESULT ErrorStatus() override { return status; }
    LTRESULT Write(const void*,unsigned long) override { return status=LT_ERROR; }
};
}
