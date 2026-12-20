"""Read the object stream in a v66 LithTech world."""
from io import BytesIO
from struct import unpack,unpack_from

def objects(data):
    src=BytesIO(data)
    def val(n):
        return int.from_bytes(src.read(n),'little')
    def string():
        return src.read(val(2)).decode('latin1')
    src.seek(unpack_from('<I',data,4)[0])
    for _ in range(val(4)):
        size=val(2)
        end=src.tell()+size
        obj={'class':string()}
        for i in range(val(4)):
            key=string()
            kind=val(1)
            flags=val(4)
            buf=src.read(val(2))
            if kind==0: v=buf[2:].decode('latin1').rstrip('\0')
            elif kind in (1,2,7):v=unpack('<'+'f'*(len(buf)//4),buf)
            elif len(buf)==4:v=unpack('<f',buf)[0]
            elif len(buf)==1:v=bool(buf[0])
            else:v=buf.hex()
            obj[key]=v
        if src.tell()!=end:raise ValueError((obj['class'],src.tell(),end))
        yield obj
