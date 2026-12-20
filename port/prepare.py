"""Generate ARM versions without modifying the input source tree."""
from pathlib import Path
src = Path("upstream/nolf/src/modern/render")
out = Path("build/generated")
out.mkdir(parents=True, exist_ok=True)
main = (src/"mr_main.cpp").read_text()
a = main.index("static void mr_InitLock")
b = main.index("MRLock::MRLock",a)
main = main[:a]+"""static void mr_InitLock() {
    static const bool ready = (InitializeCriticalSection(&s_csLock), true);
    (void)ready;
}

"""+main[b:]
(out/"mr_main.cpp").write_text(main)
server = src.parents[1]/"engine/server"
stream = (server/"basestream.cpp").read_text().replace('#include "servermgr.h"', '#include "ltcodes.h"')
stream = stream.replace('if (nLen == 0)\n\t{\n\t\tpStr[0] = 0;', 'if (nLen == 0)\n\t{\n\t\tif (maxBytes) pStr[0] = 0;')
(out/"stream.cpp").write_text(stream)
